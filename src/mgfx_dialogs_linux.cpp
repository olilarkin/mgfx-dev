#include "mgfx_dialogs.h"

#include <SDL3/SDL.h>

#include <cstring>
#include <string>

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
//------------------------------------------------------------------------------

struct DialogContext::Impl {
    void* window = nullptr;
    explicit Impl(void* w) : window(w) {}
};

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
    (void)message;
    (void)title;
    (void)type;
    // TODO: Implement using GTK dialog or zenity/kdialog
    if (callback) {
        callback(MessageBoxResult::Cancel);
    }
    return MessageBoxResult::Cancel;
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
    (void)mode;
    (void)extensions;
    (void)defaultPath;
    // TODO: Implement using GTK file chooser or zenity/kdialog
    if (callback) {
        callback({});
    }
    return std::nullopt;
}

std::vector<std::filesystem::path> DialogContext::promptForFiles(
    std::string_view extensions,
    const std::filesystem::path& defaultPath,
    MultiFileDialogCallback callback)
{
    (void)extensions;
    (void)defaultPath;
    // TODO: Implement using GTK file chooser or zenity/kdialog
    if (callback) {
        callback({});
    }
    return {};
}

std::optional<std::filesystem::path> DialogContext::promptForDirectory(
    const std::filesystem::path& defaultPath,
    FileDialogCallback callback)
{
    (void)defaultPath;
    // TODO: Implement using GTK file chooser or zenity/kdialog
    if (callback) {
        callback({});
    }
    return std::nullopt;
}

//------------------------------------------------------------------------------
// Color Picker
//------------------------------------------------------------------------------

bool DialogContext::showColorPicker(
    Color& color,
    std::string_view title,
    ColorPickerCallback callback)
{
    (void)color;
    (void)title;
    (void)callback;
    // TODO: Implement using GTK color chooser or zenity/kdialog
    return false;
}

void DialogContext::closeColorPicker() {
    // Nothing to close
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
    // SDL3 currently only supports receiving drops, not initiating them.
    // GTK3 dlopen approach was removed due to event loop conflicts and
    // Wayland compatibility issues.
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
    (void)title;
    (void)message;
    (void)defaultValue;
    // TODO: Implement using zenity/kdialog. Until then behave as if the user
    // cancelled.
    return std::nullopt;
}

//------------------------------------------------------------------------------
// Popup Menu
//------------------------------------------------------------------------------

MenuSelection DialogContext::showPopupMenu(
    PopupMenu& menu,
    float x,
    float y,
    PopupMenuCallback callback)
{
    (void)menu;
    (void)x;
    (void)y;
    // TODO: Implement using GTK menu or xdg-desktop-portal
    MenuSelection result;
    if (callback) {
        callback(result);
    }
    return result;
}

MenuSelection DialogContext::showPopupMenuAnchored(
    PopupMenu& menu,
    const Rect& anchor,
    bool preferBelow,
    PopupMenuCallback callback)
{
    (void)menu;
    (void)anchor;
    (void)preferBelow;
    // TODO: Implement using GTK menu or xdg-desktop-portal
    MenuSelection result;
    if (callback) {
        callback(result);
    }
    return result;
}

} // namespace mgfx::dialogs
