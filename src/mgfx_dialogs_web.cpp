#include "mgfx_dialogs.h"

// Emscripten/WASM stub implementation
// TODO: Implement using JavaScript interop and HTML5 APIs

namespace mgfx::dialogs {

//------------------------------------------------------------------------------
// Clipboard Operations
//------------------------------------------------------------------------------

std::optional<std::string> getClipboardText() {
    // TODO: Implement using navigator.clipboard.readText() via Emscripten
    return std::nullopt;
}

bool setClipboardText(std::string_view text) {
    (void)text;
    // TODO: Implement using navigator.clipboard.writeText() via Emscripten
    return false;
}

bool setClipboardFilePath(const std::filesystem::path& path) {
    (void)path;
    // Not supported in web environment
    return false;
}

//------------------------------------------------------------------------------
// URL Operations
//------------------------------------------------------------------------------

bool openURL(std::string_view url) {
    (void)url;
    // TODO: Implement using window.open() via Emscripten
    return false;
}

//------------------------------------------------------------------------------
// DialogContext Implementation
//------------------------------------------------------------------------------

struct DialogContext::Impl {
    void* canvas = nullptr;
    explicit Impl(void* c) : canvas(c) {}
};

DialogContext::DialogContext(void* nativeWindow)
    : pImpl(std::make_unique<Impl>(nativeWindow)) {}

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
    // TODO: Implement using JavaScript confirm()/alert() via Emscripten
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
    // TODO: Implement using HTML5 <input type="file"> via Emscripten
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
    // TODO: Implement using HTML5 <input type="file" multiple> via Emscripten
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
    // TODO: Implement using HTML5 directory picker (if available)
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
    // TODO: Implement using HTML5 <input type="color"> via Emscripten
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
    // Not supported in web environment
    return false;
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
    // TODO: Implement using custom HTML5 context menu or JavaScript library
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
    // TODO: Implement using custom HTML5 context menu or JavaScript library
    MenuSelection result;
    if (callback) {
        callback(result);
    }
    return result;
}

} // namespace mgfx::dialogs
