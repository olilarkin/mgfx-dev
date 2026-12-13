#pragma once

/**
 * @defgroup Dialogs Native Dialogs
 * @brief Native file dialogs, message boxes, menus, and clipboard
 *
 * The Dialogs module provides cross-platform access to native OS dialogs
 * and system features including:
 * - File open/save dialogs
 * - Message boxes
 * - Color picker
 * - Popup/context menus
 * - Clipboard operations
 * - URL opening
 *
 * @see mgfx::dialogs::DialogContext
 * @see mgfx::dialogs::PopupMenu
 */

#include "mgfx_dialogs_types.h"
#include "mgfx_popup_menu.h"
#include "mgfx_types.h"  // for MGFX_API
#include <memory>
#include <string_view>

namespace mgfx::dialogs {

//------------------------------------------------------------------------------
// Clipboard Operations (stateless free functions)
//------------------------------------------------------------------------------

/// Get text from system clipboard
/// @return Text content or std::nullopt if clipboard empty or not text
[[nodiscard]] MGFX_API std::optional<std::string> getClipboardText();

/// Set text in system clipboard
/// @param text Text to copy to clipboard
/// @return true on success
MGFX_API bool setClipboardText(std::string_view text);

/// Set a file path in clipboard (for paste-as-file operations)
/// @param path Path to the file
/// @return true on success, false on unsupported platforms
MGFX_API bool setClipboardFilePath(const std::filesystem::path& path);

//------------------------------------------------------------------------------
// URL Operations (stateless)
//------------------------------------------------------------------------------

/// Open URL in system default browser
/// @param url URL to open (http://, https://, or file://)
/// @return true on success
MGFX_API bool openURL(std::string_view url);

//------------------------------------------------------------------------------
// Dialog Context (for dialogs needing window parent / callback storage)
//------------------------------------------------------------------------------

class MGFX_API DialogContext {
public:
    /// Create dialog context
    /// @param nativeWindow Platform window handle (NSView*/NSWindow* on macOS, HWND on Windows,
    ///                     SDL_Window* on Linux). Pass nullptr for standalone dialogs; on Linux
    ///                     they then belong to the focused window, and popup menu coordinates
    ///                     are relative to it. Linux needs zenity or kdialog for the color picker
    ///                     and text prompt.
    explicit DialogContext(void* nativeWindow = nullptr);
    ~DialogContext();

    // Non-copyable, movable
    DialogContext(const DialogContext&) = delete;
    DialogContext& operator=(const DialogContext&) = delete;
    DialogContext(DialogContext&&) noexcept;
    DialogContext& operator=(DialogContext&&) noexcept;

    //--------------------------------------------------------------------------
    // Message Box
    //--------------------------------------------------------------------------

    /// Show a modal message box
    /// @param message The message text
    /// @param title Window title
    /// @param type Button configuration
    /// @param callback Optional async callback (required on iOS)
    /// @return Result if synchronous, MessageBoxResult::None if async
    MessageBoxResult showMessageBox(
        std::string_view message,
        std::string_view title,
        MessageBoxType type = MessageBoxType::OK,
        MessageBoxCallback callback = nullptr
    );

    //--------------------------------------------------------------------------
    // File Dialogs
    //--------------------------------------------------------------------------

    /// Prompt user to select a single file for opening or saving
    /// @param mode Open or Save dialog
    /// @param extensions File extensions to filter, semicolon-separated (e.g., "wav;aif;mp3")
    /// @param defaultPath Default directory and/or filename
    /// @param callback Optional async callback (required on iOS)
    /// @return Selected path if synchronous and successful, nullopt otherwise
    std::optional<std::filesystem::path> promptForFile(
        FileDialogMode mode = FileDialogMode::Open,
        std::string_view extensions = "",
        const std::filesystem::path& defaultPath = {},
        FileDialogCallback callback = nullptr
    );

    /// Prompt user to select multiple files for opening
    /// @param extensions File extensions to filter, semicolon-separated (e.g., "wav;aif;mp3")
    /// @param defaultPath Default directory to start in
    /// @param callback Optional async callback (required on iOS)
    /// @return Selected paths if synchronous and successful, empty vector otherwise
    std::vector<std::filesystem::path> promptForFiles(
        std::string_view extensions = "",
        const std::filesystem::path& defaultPath = {},
        MultiFileDialogCallback callback = nullptr
    );

    /// Prompt user to select a directory
    /// @param defaultPath Default directory to start in
    /// @param callback Optional async callback (required on iOS)
    /// @return Selected directory if synchronous and successful, nullopt otherwise
    std::optional<std::filesystem::path> promptForDirectory(
        const std::filesystem::path& defaultPath = {},
        FileDialogCallback callback = nullptr
    );

    //--------------------------------------------------------------------------
    // Color Picker
    //--------------------------------------------------------------------------

    /// Show color picker dialog
    /// @param color Initial color (modified in place for sync operation)
    /// @param title Dialog title (Windows only)
    /// @param callback Async callback for color changes
    /// @return true if color was selected (sync), false if async or cancelled
    bool showColorPicker(
        Color& color,
        std::string_view title = "",
        ColorPickerCallback callback = nullptr
    );

    /// Close color picker if open (macOS - color panel stays open)
    void closeColorPicker();

    //--------------------------------------------------------------------------
    // Drag & Drop
    //--------------------------------------------------------------------------

    /// Initiate a file drag operation from this window
    /// @param path File to drag
    /// @param iconBounds Where to show the drag icon
    /// @return true if drag started successfully
    bool beginFileDrag(
        const std::filesystem::path& path,
        const Rect& iconBounds
    );

    //--------------------------------------------------------------------------
    // Text Input
    //--------------------------------------------------------------------------

    /// Show a modal text input dialog
    /// @param title Window title
    /// @param message Informative text / prompt
    /// @param defaultValue Pre-filled text in the input field
    /// @return Entered text, or std::nullopt if cancelled
    std::optional<std::string> promptForText(
        std::string_view title,
        std::string_view message,
        std::string_view defaultValue = ""
    );

    //--------------------------------------------------------------------------
    // Popup Menus
    //--------------------------------------------------------------------------

    /// Show popup menu at a position
    /// @param menu The menu to display (chosenItemIdx is set on selection)
    /// @param x X coordinate (view-relative if nativeWindow provided, otherwise screen)
    /// @param y Y coordinate (view-relative if nativeWindow provided, otherwise screen)
    /// @param callback Optional callback for selection (required on some platforms)
    /// @return Selection result (synchronous on most desktop platforms)
    /// @note Coordinates use top-left origin (SDL/ImGui convention)
    MenuSelection showPopupMenu(
        PopupMenu& menu,
        float x,
        float y,
        PopupMenuCallback callback = nullptr
    );

    /// Show popup menu anchored to a rectangle (e.g., below a button)
    /// @param menu The menu to display (chosenItemIdx is set on selection)
    /// @param anchor Rectangle to anchor the menu to (view-relative if nativeWindow provided)
    /// @param preferBelow If true, prefer showing below the anchor; if false, above
    /// @param callback Optional callback for selection
    /// @return Selection result (synchronous on most desktop platforms)
    /// @note Coordinates use top-left origin (SDL/ImGui convention)
    MenuSelection showPopupMenuAnchored(
        PopupMenu& menu,
        const Rect& anchor,
        bool preferBelow = true,
        PopupMenuCallback callback = nullptr
    );

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace mgfx::dialogs
