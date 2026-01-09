#include "mgfx_dialogs.h"
#include "mgfx_dialogs_sdl3.h"

#include <SDL3/SDL.h>

namespace mgfx::dialogs {

//------------------------------------------------------------------------------
// Clipboard file path (platform-specific - not supported on Linux via SDL3)
//------------------------------------------------------------------------------

bool setClipboardFilePath(const std::filesystem::path& path) {
    (void)path;
    // Linux clipboard file path would require X11/Wayland specific code
    // or use of a toolkit like GTK. Not currently implemented.
    return false;
}

//------------------------------------------------------------------------------
// DialogContext Implementation
//------------------------------------------------------------------------------

struct DialogContext::Impl {
    void* window = nullptr;
    SDL_Window* sdlWindow = nullptr;

    explicit Impl(void* w) : window(w) {}
};

DialogContext::DialogContext(void* nativeWindow)
    : impl_(std::make_unique<Impl>(nativeWindow)) {}

DialogContext::~DialogContext() = default;

DialogContext::DialogContext(DialogContext&&) noexcept = default;
DialogContext& DialogContext::operator=(DialogContext&&) noexcept = default;

//------------------------------------------------------------------------------
// Message Box (SDL3 - works via XDG Portal on Linux)
//------------------------------------------------------------------------------

MessageBoxResult DialogContext::showMessageBox(
    std::string_view message,
    std::string_view title,
    MessageBoxType type,
    MessageBoxCallback callback)
{
    return showMessageBoxSDL3(impl_->sdlWindow, message, title, type, callback);
}

//------------------------------------------------------------------------------
// File Dialogs (SDL3 - works via XDG Portal on Linux)
//------------------------------------------------------------------------------

std::optional<std::filesystem::path> DialogContext::promptForFile(
    FileDialogMode mode,
    std::string_view extensions,
    const std::filesystem::path& defaultPath,
    FileDialogCallback callback)
{
    return promptForFileSDL3(impl_->sdlWindow, mode, extensions, defaultPath, callback);
}

std::vector<std::filesystem::path> DialogContext::promptForFiles(
    std::string_view extensions,
    const std::filesystem::path& defaultPath,
    MultiFileDialogCallback callback)
{
    return promptForFilesSDL3(impl_->sdlWindow, extensions, defaultPath, callback);
}

std::optional<std::filesystem::path> DialogContext::promptForDirectory(
    const std::filesystem::path& defaultPath,
    FileDialogCallback callback)
{
    return promptForDirectorySDL3(impl_->sdlWindow, defaultPath, callback);
}

//------------------------------------------------------------------------------
// Color Picker (platform-specific - not implemented)
// Would require GTK or similar toolkit for native color picker
//------------------------------------------------------------------------------

bool DialogContext::showColorPicker(
    Color& color,
    std::string_view title,
    ColorPickerCallback callback)
{
    (void)color;
    (void)title;
    (void)callback;
    // TODO: Could implement using zenity --color-selection or kdialog
    return false;
}

void DialogContext::closeColorPicker() {
    // Nothing to close
}

//------------------------------------------------------------------------------
// Drag & Drop (platform-specific - not implemented)
// SDL3 supports receiving drops but not initiating them
//------------------------------------------------------------------------------

bool DialogContext::beginFileDrag(
    const std::filesystem::path& path,
    const Rect& iconBounds)
{
    (void)path;
    (void)iconBounds;
    // TODO: Implement when SDL3 adds drag initiation support.
    // SDL3 currently only supports receiving drops, not initiating them.
    return false;
}

//------------------------------------------------------------------------------
// Popup Menu (platform-specific - not implemented)
// Would require GTK or similar toolkit for native popup menus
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
    // TODO: Could implement using xdg-desktop-portal or GTK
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
    // TODO: Could implement using xdg-desktop-portal or GTK
    MenuSelection result;
    if (callback) {
        callback(result);
    }
    return result;
}

} // namespace mgfx::dialogs
