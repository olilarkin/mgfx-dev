#pragma once

#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace mgfx::dialogs {

// Message box button configurations (values match Win32 for efficiency)
enum class MessageBoxType {
    OK = 0,
    OKCancel = 1,
    YesNoCancel = 3,
    YesNo = 4,
    RetryCancel = 5
};

// Message box result (values match Win32)
enum class MessageBoxResult {
    None = 0,   // Async - result delivered via callback
    OK = 1,
    Cancel = 2,
    Abort = 3,
    Retry = 4,
    Ignore = 5,
    Yes = 6,
    No = 7
};

enum class FileDialogMode { Open, Save };

struct Color {
    uint8_t r = 0, g = 0, b = 0, a = 255;

    constexpr Color() = default;
    constexpr Color(uint8_t r_, uint8_t g_, uint8_t b_, uint8_t a_ = 255)
        : r(r_), g(g_), b(b_), a(a_) {}

    static constexpr Color fromRGBA(uint32_t rgba) {
        return Color(
            static_cast<uint8_t>((rgba >> 24) & 0xFF),
            static_cast<uint8_t>((rgba >> 16) & 0xFF),
            static_cast<uint8_t>((rgba >> 8) & 0xFF),
            static_cast<uint8_t>(rgba & 0xFF)
        );
    }

    static constexpr Color fromARGB(uint32_t argb) {
        return Color(
            static_cast<uint8_t>((argb >> 16) & 0xFF),
            static_cast<uint8_t>((argb >> 8) & 0xFF),
            static_cast<uint8_t>(argb & 0xFF),
            static_cast<uint8_t>((argb >> 24) & 0xFF)
        );
    }

    constexpr uint32_t toRGBA() const {
        return (static_cast<uint32_t>(r) << 24) |
               (static_cast<uint32_t>(g) << 16) |
               (static_cast<uint32_t>(b) << 8) |
               static_cast<uint32_t>(a);
    }

    constexpr uint32_t toARGB() const {
        return (static_cast<uint32_t>(a) << 24) |
               (static_cast<uint32_t>(r) << 16) |
               (static_cast<uint32_t>(g) << 8) |
               static_cast<uint32_t>(b);
    }

    constexpr bool operator==(const Color& o) const {
        return r == o.r && g == o.g && b == o.b && a == o.a;
    }

    constexpr bool operator!=(const Color& o) const {
        return !(*this == o);
    }
};

struct Rect {
    float x = 0, y = 0, width = 0, height = 0;

    constexpr Rect() = default;
    constexpr Rect(float x_, float y_, float w_, float h_)
        : x(x_), y(y_), width(w_), height(h_) {}
};

//------------------------------------------------------------------------------
// Popup Menu Types
//------------------------------------------------------------------------------

/// Flags for popup menu items (combinable via bitwise OR)
enum class MenuItemFlags : uint32_t {
    None      = 0,
    Disabled  = 1 << 0,  // Item is grayed out and not selectable
    Checked   = 1 << 1,  // Item shows a checkmark
    Separator = 1 << 2,  // Item is a separator line (text ignored)
    Title     = 1 << 3,  // Item is a non-selectable section header
};

inline constexpr MenuItemFlags operator|(MenuItemFlags a, MenuItemFlags b) {
    return static_cast<MenuItemFlags>(static_cast<uint32_t>(a) | static_cast<uint32_t>(b));
}

inline constexpr MenuItemFlags operator&(MenuItemFlags a, MenuItemFlags b) {
    return static_cast<MenuItemFlags>(static_cast<uint32_t>(a) & static_cast<uint32_t>(b));
}

inline constexpr MenuItemFlags& operator|=(MenuItemFlags& a, MenuItemFlags b) {
    return a = a | b;
}

inline constexpr MenuItemFlags& operator&=(MenuItemFlags& a, MenuItemFlags b) {
    return a = a & b;
}

inline constexpr bool hasFlag(MenuItemFlags flags, MenuItemFlags flag) {
    return (static_cast<uint32_t>(flags) & static_cast<uint32_t>(flag)) != 0;
}

/// Prefix style for menu items (inspired by IPlug2)
enum class MenuPrefix {
    None = 0,      // No prefix
    Numbers = 1,   // "1, 2, 3..."
    ZeroPad1 = 2,  // "01, 02, 03..."
    ZeroPad2 = 3,  // "001, 002, 003..."
};

// Forward declaration
class PopupMenu;

/// Result of a popup menu selection
struct MenuSelection {
    PopupMenu* menu = nullptr;  // The menu containing the selected item (may be submenu)
    int index = -1;             // Index of selected item (-1 if cancelled)
    int tag = -1;               // Tag of selected item (-1 if cancelled)

    bool hasSelection() const { return index >= 0; }
    explicit operator bool() const { return hasSelection(); }
};

//------------------------------------------------------------------------------
// Completion handler types
//------------------------------------------------------------------------------
using MessageBoxCallback = std::function<void(MessageBoxResult)>;
using FileDialogCallback = std::function<void(const std::filesystem::path& path)>;
using MultiFileDialogCallback = std::function<void(const std::vector<std::filesystem::path>& paths)>;
using ColorPickerCallback = std::function<void(const Color& color)>;
using PopupMenuCallback = std::function<void(const MenuSelection&)>;

} // namespace mgfx::dialogs
