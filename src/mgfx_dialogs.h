#pragma once

#include "mgfx_dialogs_types.h"
#include <memory>
#include <string_view>

namespace mgfx::dialogs {

//------------------------------------------------------------------------------
// Clipboard Operations (stateless free functions)
//------------------------------------------------------------------------------

/// Get text from system clipboard
/// @return Text content or std::nullopt if clipboard empty or not text
[[nodiscard]] std::optional<std::string> getClipboardText();

/// Set text in system clipboard
/// @param text Text to copy to clipboard
/// @return true on success
bool setClipboardText(std::string_view text);

/// Set a file path in clipboard (for paste-as-file operations)
/// @param path Path to the file
/// @return true on success, false on unsupported platforms
bool setClipboardFilePath(const std::filesystem::path& path);

//------------------------------------------------------------------------------
// URL Operations (stateless)
//------------------------------------------------------------------------------

/// Open URL in system default browser
/// @param url URL to open (http://, https://, or file://)
/// @return true on success
bool openURL(std::string_view url);

//------------------------------------------------------------------------------
// Dialog Context (for dialogs needing window parent / callback storage)
//------------------------------------------------------------------------------

class DialogContext {
public:
    /// Create dialog context
    /// @param nativeWindow Platform window handle (NSView*/NSWindow* on macOS, HWND on Windows)
    ///                     Pass nullptr for standalone dialogs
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

private:
    struct Impl;
    std::unique_ptr<Impl> pImpl;
};

} // namespace mgfx::dialogs
