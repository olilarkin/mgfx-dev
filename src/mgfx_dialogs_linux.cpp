#include "mgfx_dialogs.h"

#include <cstring>

namespace mgfx::dialogs {

//------------------------------------------------------------------------------
// Clipboard Operations
//------------------------------------------------------------------------------

std::optional<std::string> getClipboardText() {
    // TODO: Implement using GTK or X11 clipboard
    return std::nullopt;
}

bool setClipboardText(std::string_view text) {
    (void)text;
    // TODO: Implement using GTK or X11 clipboard
    return false;
}

bool setClipboardFilePath(const std::filesystem::path& path) {
    (void)path;
    // TODO: Implement using GTK or X11 clipboard
    return false;
}

//------------------------------------------------------------------------------
// URL Operations
//------------------------------------------------------------------------------

bool openURL(std::string_view url) {
    // Try xdg-open as a simple fallback
    std::string command = "xdg-open '";
    command += url;
    command += "' &";
    return system(command.c_str()) == 0;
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
