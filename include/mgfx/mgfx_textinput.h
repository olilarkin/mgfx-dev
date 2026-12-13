#pragma once

/**
 * @ingroup Text
 * @file mgfx_textinput.h
 * @brief Text input widget with selection and keyboard handling
 */

#include <cstdint>
#include <string>
#include <memory>
#include <functional>

class SkCanvas;
class SkFont;

namespace mgfx {

/// Key modifier flags for text input events
enum class KeyModifiers : uint32_t {
    None = 0,
    Shift = 1 << 0,
    Ctrl = 1 << 1,
    Alt = 1 << 2,
    Meta = 1 << 3,  // Cmd on macOS, Win on Windows
};

inline KeyModifiers operator|(KeyModifiers a, KeyModifiers b) {
    return static_cast<KeyModifiers>(static_cast<uint32_t>(a) | static_cast<uint32_t>(b));
}
inline bool operator&(KeyModifiers a, KeyModifiers b) {
    return (static_cast<uint32_t>(a) & static_cast<uint32_t>(b)) != 0;
}

/// Key codes for special keys
enum class KeyCode {
    Unknown = 0,
    Backspace,
    Delete,
    Tab,
    Return,
    Escape,
    Left,
    Right,
    Up,
    Down,
    Home,
    End,
    PageUp,
    PageDown,
    A, C, V, X, Z,  // For Ctrl+A/C/V/X/Z shortcuts
};

/// Text input widget using texteditor module (based on Skia's skplaintexteditor)
class TextInput {
public:
    struct Options {
        bool multiline;                   ///< Allow multiple lines
        std::string fontFamily;           ///< Font family (empty = default sans-serif)
        float fontSize;                   ///< Font size in points
        float width;                      ///< Width in pixels
        std::string placeholder;          ///< Placeholder text when empty
        uint32_t textColor;               ///< Text color (ARGB)
        uint32_t backgroundColor;         ///< Background color (ARGB)
        uint32_t selectionColor;          ///< Selection highlight color (ARGB)
        uint32_t cursorColor;             ///< Cursor color (ARGB)
        uint32_t placeholderColor;        ///< Placeholder text color (ARGB)

        Options() :
            multiline(false),
            fontFamily(""),
            fontSize(16.0f),
            width(200.0f),
            placeholder(""),
            textColor(0xFF000000),
            backgroundColor(0xFFFFFFFF),
            selectionColor(0xFFB9D1FF),
            cursorColor(0xFFFF0000),
            placeholderColor(0xFF888888) {}
    };

    explicit TextInput(const Options& options = Options());
    ~TextInput();

    // Non-copyable, movable
    TextInput(const TextInput&) = delete;
    TextInput& operator=(const TextInput&) = delete;
    TextInput(TextInput&&) noexcept;
    TextInput& operator=(TextInput&&) noexcept;

    // Text access
    std::string text() const;
    void setText(const std::string& text);

    // Cursor and selection
    size_t cursorPosition() const;
    void setCursorPosition(size_t pos);
    bool hasSelection() const;
    std::string selectedText() const;
    void selectAll();
    void clearSelection();

    // Event handling - returns true if event was consumed
    bool onMouseDown(float x, float y);
    bool onMouseDrag(float x, float y);
    bool onMouseUp(float x, float y);
    bool onKeyDown(KeyCode key, KeyModifiers mods);
    bool onTextInput(const std::string& utf8);

    // Rendering - paints at (0,0), use canvas translate for positioning
    void paint(SkCanvas* canvas);

    // Focus management
    bool isFocused() const;
    void setFocused(bool focused);

    // Configuration
    void setFont(const std::string& family, float size);
    void setWidth(float width);
    void setColors(uint32_t text, uint32_t selection, uint32_t cursor);

    // Dimensions
    float width() const;
    float height() const;

    // Change callback - called when text changes
    using ChangeCallback = std::function<void(const std::string& newText)>;
    void setOnChange(ChangeCallback callback);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace mgfx
