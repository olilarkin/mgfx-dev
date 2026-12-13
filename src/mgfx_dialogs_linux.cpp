#include "mgfx_dialogs.h"
#include "mgfx_dialogs_linux.h"
#include "mgfx_popup_menu.h"

#include <SDL3/SDL.h>
#include <unistd.h>

#include <atomic>
#include <cstdio>
#include <cstring>
#include <functional>
#include <string>
#include <vector>

namespace mgfx::dialogs {

//------------------------------------------------------------------------------
// Clipboard Operations
//------------------------------------------------------------------------------

// Through SDL, which talks to the Wayland or X11 clipboard. It needs SDL's
// video subsystem, which an mgfx::Context starts. On Linux the clipboard's
// contents are served by the app that set them, so they last as long as it runs.

static bool clipboardAvailable() {
    return SDL_GetCurrentVideoDriver() != nullptr;  // a video device exists
}

std::optional<std::string> getClipboardText() {
    if (!clipboardAvailable() || !SDL_HasClipboardText()) {
        return std::nullopt;
    }
    char* text = SDL_GetClipboardText();
    if (!text) return std::nullopt;
    std::string result = text;
    SDL_free(text);
    return result;
}

bool setClipboardText(std::string_view text) {
    if (!clipboardAvailable()) return false;
    if (text.empty()) {
        return SDL_ClearClipboardData();
    }
    const std::string str(text);
    return SDL_SetClipboardText(str.c_str());
}

namespace {

// file:// URI for an absolute path, percent-encoding all but unreserved characters
std::string fileUri(const std::filesystem::path& path) {
    static const char* hex = "0123456789ABCDEF";
    std::string uri = "file://";
    for (unsigned char c : path.string()) {
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
            c == '/' || c == '-' || c == '_' || c == '.' || c == '~') {
            uri += static_cast<char>(c);
        } else {
            uri += '%';
            uri += hex[c >> 4];
            uri += hex[c & 0xF];
        }
    }
    return uri;
}

// What the clipboard serves for a copied file, by MIME type
struct ClipboardFile {
    std::string uriList;      // text/uri-list
    std::string gnomeCopied;  // x-special/gnome-copied-files (GNOME Files)
    std::string text;         // the path, for pasting as text
};

const void* provideClipboardFile(void* userdata, const char* mimeType, size_t* size) {
    const auto* file = static_cast<const ClipboardFile*>(userdata);
    const std::string* data = &file->text;
    if (std::strcmp(mimeType, "text/uri-list") == 0) {
        data = &file->uriList;
    } else if (std::strcmp(mimeType, "x-special/gnome-copied-files") == 0) {
        data = &file->gnomeCopied;
    }
    *size = data->size();
    return data->data();
}

} // namespace

bool setClipboardFilePath(const std::filesystem::path& path) {
    if (!clipboardAvailable() || path.empty()) return false;
    std::error_code ec;
    const std::filesystem::path absolute = std::filesystem::absolute(path, ec);
    if (ec) return false;

    auto* file = new ClipboardFile;
    const std::string uri = fileUri(absolute);
    file->uriList = uri + "\r\n";
    file->gnomeCopied = "copy\n" + uri;
    file->text = absolute.string();

    static const char* mimeTypes[] = {
        "text/uri-list", "x-special/gnome-copied-files",
        "text/plain;charset=utf-8", "text/plain", "UTF8_STRING",
    };
    // SDL owns the data from here on, and frees it with the cleanup callback
    return SDL_SetClipboardData(provideClipboardFile,
                                [](void* userdata) { delete static_cast<ClipboardFile*>(userdata); },
                                file, mimeTypes, SDL_arraysize(mimeTypes));
}

//------------------------------------------------------------------------------
// URL Operations
//------------------------------------------------------------------------------

bool openURL(std::string_view url) {
    // SDL asks the desktop portal, or runs xdg-open with the URL as an
    // argument. Never through a shell: a quote in the URL would end the
    // quoting and run the rest as commands.
    if (url.empty()) return false;
    const std::string urlString(url);
    if (urlString.find('\0') != std::string::npos) return false;
    return SDL_OpenURL(urlString.c_str());
}

//------------------------------------------------------------------------------
// DialogContext Implementation
//
// Message boxes and file dialogs go through SDL (the desktop portal, else
// zenity); the color picker and text prompt run zenity or kdialog; popup menus
// are drawn by MGFX (see mgfx_popup_menu_linux.cpp). Dialogs are modal: these
// calls return when the user is done, and a callback, if given, is called
// before they return.
//
// The native window is the SDL_Window* the dialogs belong to. Without one they
// use the window with the focus, and popup menu coordinates are relative to it
// (there are no screen coordinates on Wayland).
//------------------------------------------------------------------------------

struct DialogContext::Impl {
    void* window = nullptr;
    explicit Impl(void* w) : window(w) {}
};

namespace detail {

SDL_Window* dialogParent(void* nativeWindow) {
    if (nativeWindow) return static_cast<SDL_Window*>(nativeWindow);
    if (SDL_Window* focus = SDL_GetKeyboardFocus()) return focus;
    return SDL_GetMouseFocus();
}

} // namespace detail

namespace {

// Keeps the app answering the compositor while a dialog is open; the events
// stay queued for the app
void pumpWhile(const std::function<bool()>& waiting) {
    while (waiting()) {
        SDL_PumpEvents();
        SDL_Delay(10);
    }
}

std::string findProgram(const char* name) {
    const char* path = SDL_getenv("PATH");
    if (!path) return {};
    std::string dirs = path;
    size_t start = 0;
    while (start <= dirs.size()) {
        size_t end = dirs.find(':', start);
        if (end == std::string::npos) end = dirs.size();
        std::filesystem::path candidate = std::filesystem::path(dirs.substr(start, end - start)) / name;
        std::error_code ec;
        if (end > start && std::filesystem::is_regular_file(candidate, ec) && access(candidate.c_str(), X_OK) == 0) {
            return candidate.string();
        }
        start = end + 1;
    }
    return {};
}

struct ToolResult {
    bool ran = false;
    int exitCode = -1;
    std::string output;  // stdout, without the trailing newline
};

// Runs a dialog tool (no shell: arguments are passed as they are)
ToolResult runTool(const std::vector<std::string>& args) {
    ToolResult result;
    std::vector<const char*> argv;
    for (const auto& a : args) argv.push_back(a.c_str());
    argv.push_back(nullptr);

    SDL_PropertiesID props = SDL_CreateProperties();
    SDL_SetPointerProperty(props, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, argv.data());
    SDL_SetNumberProperty(props, SDL_PROP_PROCESS_CREATE_STDOUT_NUMBER, SDL_PROCESS_STDIO_APP);
    SDL_SetNumberProperty(props, SDL_PROP_PROCESS_CREATE_STDERR_NUMBER, SDL_PROCESS_STDIO_NULL);
    SDL_Process* process = SDL_CreateProcessWithProperties(props);
    SDL_DestroyProperties(props);
    if (!process) return result;
    result.ran = true;

    SDL_IOStream* out = SDL_GetProcessOutput(process);
    char buffer[4096];
    pumpWhile([&] {
        // Drain the output as it comes (a full pipe would block the tool)
        for (;;) {
            size_t n = SDL_ReadIO(out, buffer, sizeof(buffer));
            if (n == 0) break;
            result.output.append(buffer, n);
        }
        return !SDL_WaitProcess(process, false, &result.exitCode);
    });
    for (;;) {
        size_t n = SDL_ReadIO(out, buffer, sizeof(buffer));
        if (n == 0) break;
        result.output.append(buffer, n);
    }
    SDL_DestroyProcess(process);
    while (!result.output.empty() && (result.output.back() == '\n' || result.output.back() == '\r')) {
        result.output.pop_back();
    }
    return result;
}

// zenity reads its --text as Pango markup
std::string escapeMarkup(std::string_view text) {
    std::string out;
    for (char c : text) {
        switch (c) {
            case '&': out += "&amp;"; break;
            case '<': out += "&lt;"; break;
            case '>': out += "&gt;"; break;
            default: out += c; break;
        }
    }
    return out;
}

// Waits for one of SDL's file dialogs, which report on a callback
struct FileDialogWait {
    std::atomic<bool> done{false};
    std::vector<std::filesystem::path> paths;

    static void SDLCALL callback(void* userdata, const char* const* files, int /*filter*/) {
        auto* self = static_cast<FileDialogWait*>(userdata);
        if (files) {
            for (const char* const* f = files; *f; ++f) self->paths.emplace_back(*f);
        } else {
            SDL_Log("File dialog: %s", SDL_GetError());
        }
        self->done = true;
    }

    void wait() {
        pumpWhile([this] { return !done.load(); });
    }
};

// "wav;aif;mp3" -> one SDL filter
struct Filters {
    std::string pattern;
    SDL_DialogFileFilter filter{};
    explicit Filters(std::string_view extensions) {
        for (char c : extensions) {
            if (c != '.' && c != ' ' && c != '*') pattern += c;
        }
        filter.name = "Supported files";
        filter.pattern = pattern.c_str();
    }
    const SDL_DialogFileFilter* data() const { return pattern.empty() ? nullptr : &filter; }
    int count() const { return pattern.empty() ? 0 : 1; }
};

// SDL takes what follows the last '/' as a file name: give folders a trailing one
std::string defaultLocation(const std::filesystem::path& path) {
    if (path.empty()) return {};
    std::string location = path.string();
    std::error_code ec;
    if (location.back() != '/' && std::filesystem::is_directory(path, ec)) location += '/';
    return location;
}

} // namespace

DialogContext::DialogContext(void* nativeWindow)
    : impl_(std::make_unique<Impl>(nativeWindow)) {}

DialogContext::~DialogContext() = default;

DialogContext::DialogContext(DialogContext&&) noexcept = default;
DialogContext& DialogContext::operator=(DialogContext&&) noexcept = default;

//------------------------------------------------------------------------------
// Message Box
//------------------------------------------------------------------------------

MessageBoxResult DialogContext::showMessageBox(
    std::string_view message,
    std::string_view title,
    MessageBoxType type,
    MessageBoxCallback callback)
{
    struct Button { MessageBoxResult result; const char* text; };
    std::vector<Button> buttons;
    switch (type) {
        case MessageBoxType::OK: buttons = {{MessageBoxResult::OK, "OK"}}; break;
        case MessageBoxType::OKCancel: buttons = {{MessageBoxResult::OK, "OK"}, {MessageBoxResult::Cancel, "Cancel"}}; break;
        case MessageBoxType::YesNo: buttons = {{MessageBoxResult::Yes, "Yes"}, {MessageBoxResult::No, "No"}}; break;
        case MessageBoxType::YesNoCancel:
            buttons = {{MessageBoxResult::Yes, "Yes"}, {MessageBoxResult::No, "No"}, {MessageBoxResult::Cancel, "Cancel"}};
            break;
        case MessageBoxType::RetryCancel: buttons = {{MessageBoxResult::Retry, "Retry"}, {MessageBoxResult::Cancel, "Cancel"}}; break;
    }

    // Enter picks the first button; Escape picks Cancel, else No, else the only button
    const MessageBoxResult escapeResult = buttons.size() == 1 ? buttons[0].result
        : type == MessageBoxType::YesNo ? MessageBoxResult::No : MessageBoxResult::Cancel;
    std::vector<SDL_MessageBoxButtonData> sdlButtons;
    for (size_t i = 0; i < buttons.size(); ++i) {
        SDL_MessageBoxButtonData b{};
        b.buttonID = static_cast<int>(buttons[i].result);
        b.text = buttons[i].text;
        if (i == 0) b.flags |= SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT;
        if (buttons[i].result == escapeResult) b.flags |= SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT;
        sdlButtons.push_back(b);
    }

    const std::string titleStr(title), messageStr(message);
    SDL_MessageBoxData data{};
    data.flags = SDL_MESSAGEBOX_INFORMATION | SDL_MESSAGEBOX_BUTTONS_LEFT_TO_RIGHT;
    data.window = detail::dialogParent(impl_->window);
    data.title = titleStr.c_str();
    data.message = messageStr.c_str();
    data.numbuttons = static_cast<int>(sdlButtons.size());
    data.buttons = sdlButtons.data();

    // Closing the box without a choice counts as Escape
    MessageBoxResult result = escapeResult;

    // On Wayland with zenity installed, SDL shows zenity's box. Otherwise SDL
    // would use its own X11 box, which under XWayland can end up off screen,
    // so MGFX draws one: a modal window over the parent.
    const char* driver = SDL_GetCurrentVideoDriver();
    const bool useSdl = driver && std::strcmp(driver, "wayland") == 0 && !findProgram("zenity").empty();
    int buttonID = -1;
    if (useSdl && SDL_ShowMessageBox(&data, &buttonID)) {
        if (buttonID >= 0) result = static_cast<MessageBoxResult>(buttonID);
    } else {
        std::vector<detail::MessageBoxButton> labels;
        int escapeIndex = 0;
        for (size_t i = 0; i < buttons.size(); ++i) {
            labels.push_back({buttons[i].text});
            if (buttons[i].result == escapeResult) escapeIndex = static_cast<int>(i);
        }
        const int chosen = detail::runMessageBox(data.window, titleStr, messageStr, labels, escapeIndex);
        if (chosen >= 0) result = buttons[static_cast<size_t>(chosen)].result;
    }

    if (callback) {
        callback(result);
        return MessageBoxResult::None;
    }
    return result;
}

//------------------------------------------------------------------------------
// File Dialogs
//------------------------------------------------------------------------------

std::optional<std::filesystem::path> DialogContext::promptForFile(
    FileDialogMode mode,
    std::string_view extensions,
    const std::filesystem::path& defaultPath,
    FileDialogCallback callback)
{
    Filters filters(extensions);
    const std::string location = defaultLocation(defaultPath);
    FileDialogWait wait;
    SDL_Window* parent = detail::dialogParent(impl_->window);
    if (mode == FileDialogMode::Save) {
        SDL_ShowSaveFileDialog(FileDialogWait::callback, &wait, parent, filters.data(), filters.count(),
                               location.empty() ? nullptr : location.c_str());
    } else {
        SDL_ShowOpenFileDialog(FileDialogWait::callback, &wait, parent, filters.data(), filters.count(),
                               location.empty() ? nullptr : location.c_str(), false);
    }
    wait.wait();

    std::optional<std::filesystem::path> result;
    if (!wait.paths.empty()) result = wait.paths.front();
    if (callback) {
        if (result) callback(*result);
        return std::nullopt;
    }
    return result;
}

std::vector<std::filesystem::path> DialogContext::promptForFiles(
    std::string_view extensions,
    const std::filesystem::path& defaultPath,
    MultiFileDialogCallback callback)
{
    Filters filters(extensions);
    const std::string location = defaultLocation(defaultPath);
    FileDialogWait wait;
    SDL_ShowOpenFileDialog(FileDialogWait::callback, &wait, detail::dialogParent(impl_->window),
                           filters.data(), filters.count(), location.empty() ? nullptr : location.c_str(), true);
    wait.wait();

    if (callback) {
        if (!wait.paths.empty()) callback(wait.paths);
        return {};
    }
    return wait.paths;
}

std::optional<std::filesystem::path> DialogContext::promptForDirectory(
    const std::filesystem::path& defaultPath,
    FileDialogCallback callback)
{
    const std::string location = defaultLocation(defaultPath);
    FileDialogWait wait;
    SDL_ShowOpenFolderDialog(FileDialogWait::callback, &wait, detail::dialogParent(impl_->window),
                             location.empty() ? nullptr : location.c_str(), false);
    wait.wait();

    std::optional<std::filesystem::path> result;
    if (!wait.paths.empty()) result = wait.paths.front();
    if (callback) {
        if (result) callback(*result);
        return std::nullopt;
    }
    return result;
}

//------------------------------------------------------------------------------
// Color Picker
//------------------------------------------------------------------------------

bool DialogContext::showColorPicker(
    Color& color,
    std::string_view title,
    ColorPickerCallback callback)
{
    char hex[8];
    std::snprintf(hex, sizeof(hex), "#%02x%02x%02x", color.r, color.g, color.b);
    const std::string titleStr = title.empty() ? std::string("Choose a Color") : std::string(title);

    std::optional<Color> chosen;
    if (std::string zenity = findProgram("zenity"); !zenity.empty()) {
        char rgb[32];
        std::snprintf(rgb, sizeof(rgb), "rgb(%d,%d,%d)", color.r, color.g, color.b);
        ToolResult r = runTool({zenity, "--color-selection", "--title=" + titleStr, std::string("--color=") + rgb});
        int cr = 0, cg = 0, cb = 0;
        // "rgb(r,g,b)", or "rgba(r,g,b,a)" with a translucent color
        if (r.exitCode == 0 && (std::sscanf(r.output.c_str(), "rgb(%d,%d,%d)", &cr, &cg, &cb) == 3 ||
                                std::sscanf(r.output.c_str(), "rgba(%d,%d,%d", &cr, &cg, &cb) == 3)) {
            chosen = Color(static_cast<uint8_t>(cr), static_cast<uint8_t>(cg), static_cast<uint8_t>(cb), color.a);
        }
    } else if (std::string kdialog = findProgram("kdialog"); !kdialog.empty()) {
        ToolResult r = runTool({kdialog, "--title", titleStr, "--getcolor", "--default", hex});
        unsigned cr = 0, cg = 0, cb = 0;
        if (r.exitCode == 0 && std::sscanf(r.output.c_str(), "#%02x%02x%02x", &cr, &cg, &cb) == 3) {
            chosen = Color(static_cast<uint8_t>(cr), static_cast<uint8_t>(cg), static_cast<uint8_t>(cb), color.a);
        }
    } else {
        SDL_Log("Color picker: install zenity or kdialog");
    }

    if (!chosen) return false;
    color = *chosen;
    if (callback) {
        callback(color);
        return false;
    }
    return true;
}

void DialogContext::closeColorPicker() {
    // The picker is modal: it is closed by the time showColorPicker() returns
}

//------------------------------------------------------------------------------
// Drag & Drop
//------------------------------------------------------------------------------

bool DialogContext::beginFileDrag(
    const std::filesystem::path& path,
    const Rect& iconBounds)
{
    (void)path;
    (void)iconBounds;
    // TODO: Implement when SDL3 adds drag initiation support.
    return false;
}

//------------------------------------------------------------------------------
// Text Input
//------------------------------------------------------------------------------

std::optional<std::string> DialogContext::promptForText(
    std::string_view title,
    std::string_view message,
    std::string_view defaultValue)
{
    const std::string titleStr(title), messageStr(message), valueStr(defaultValue);
    ToolResult r;
    if (std::string zenity = findProgram("zenity"); !zenity.empty()) {
        r = runTool({zenity, "--entry", "--title=" + titleStr, "--text=" + escapeMarkup(messageStr),
                     "--entry-text=" + valueStr});
    } else if (std::string kdialog = findProgram("kdialog"); !kdialog.empty()) {
        r = runTool({kdialog, "--title", titleStr, "--inputbox", messageStr, valueStr});
    } else {
        SDL_Log("Text prompt: install zenity or kdialog");
        return std::nullopt;
    }
    if (!r.ran || r.exitCode != 0) return std::nullopt;
    return r.output;
}

//------------------------------------------------------------------------------
// Popup Menus
//------------------------------------------------------------------------------

MenuSelection DialogContext::showPopupMenu(
    PopupMenu& menu,
    float x,
    float y,
    PopupMenuCallback callback)
{
    MenuSelection result = detail::runPopupMenu(detail::dialogParent(impl_->window), menu, Rect(x, y, 0, 0), true);
    if (callback) callback(result);
    return result;
}

MenuSelection DialogContext::showPopupMenuAnchored(
    PopupMenu& menu,
    const Rect& anchor,
    bool preferBelow,
    PopupMenuCallback callback)
{
    MenuSelection result = detail::runPopupMenu(detail::dialogParent(impl_->window), menu, anchor, preferBelow);
    if (callback) callback(result);
    return result;
}

} // namespace mgfx::dialogs
