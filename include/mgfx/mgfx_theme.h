#pragma once

#include <cstdint>
#include <string>
#include <string_view>

namespace mgfx {
namespace theme {

/// Color palette for a theme (ARGB format: 0xAARRGGBB)
struct Colors {
    // Core UI
    uint32_t background;
    uint32_t backgroundAlt;
    uint32_t surface;
    uint32_t surfaceAlt;

    // Text
    uint32_t text;
    uint32_t textDim;
    uint32_t textDisabled;

    // Accents
    uint32_t accent;
    uint32_t accentAlt;
    uint32_t success;
    uint32_t warning;
    uint32_t error;
    uint32_t info;

    // Controls
    uint32_t controlBg;
    uint32_t controlFg;
    uint32_t controlFrame;
    uint32_t controlHighlight;

    // Palette colors
    uint32_t red;
    uint32_t orange;
    uint32_t yellow;
    uint32_t green;
    uint32_t cyan;
    uint32_t blue;
    uint32_t purple;
    uint32_t pink;

    /// Convert ARGB uint32_t to CSS hex string "#RRGGBB"
    static std::string toCssHex(uint32_t argb) {
        char buf[8];
        snprintf(buf, sizeof(buf), "#%02X%02X%02X",
                 (argb >> 16) & 0xFF,
                 (argb >> 8) & 0xFF,
                 argb & 0xFF);
        return buf;
    }

    /// Convert ARGB uint32_t to CSS rgba string "rgba(r,g,b,a)"
    static std::string toCssRgba(uint32_t argb) {
        char buf[32];
        float alpha = ((argb >> 24) & 0xFF) / 255.0f;
        snprintf(buf, sizeof(buf), "rgba(%d,%d,%d,%.2f)",
                 (argb >> 16) & 0xFF,
                 (argb >> 8) & 0xFF,
                 argb & 0xFF,
                 alpha);
        return buf;
    }
};

/// Predefined themes
namespace themes {

constexpr Colors Dark = {
    // Core UI - neutral grays
    .background = 0xFF1a1a1a,
    .backgroundAlt = 0xFF242424,
    .surface = 0xFF2d2d2d,
    .surfaceAlt = 0xFF383838,

    // Text
    .text = 0xFFE8E8E8,
    .textDim = 0xFF9E9E9E,
    .textDisabled = 0xFF5C5C5C,

    // Accents - refined, less saturated
    .accent = 0xFF5C9CE6,       // Soft blue (primary)
    .accentAlt = 0xFF9575CD,    // Muted purple (secondary)
    .success = 0xFF66BB6A,      // Green
    .warning = 0xFFFFB74D,      // Amber
    .error = 0xFFEF5350,        // Red
    .info = 0xFF42A5F5,         // Blue

    // Controls
    .controlBg = 0xFF333333,
    .controlFg = 0xFF5C9CE6,
    .controlFrame = 0xFF505050,
    .controlHighlight = 0x1AFFFFFF,

    // Palette - balanced, not overly saturated
    .red = 0xFFEF5350,
    .orange = 0xFFFF7043,
    .yellow = 0xFFFFCA28,
    .green = 0xFF66BB6A,
    .cyan = 0xFF4DD0E1,
    .blue = 0xFF42A5F5,
    .purple = 0xFF9575CD,
    .pink = 0xFFEC407A,
};

constexpr Colors Light = {
    // Core UI
    .background = 0xFFF5F5F5,
    .backgroundAlt = 0xFFE8E8E8,
    .surface = 0xFFFFFFFF,
    .surfaceAlt = 0xFFFAFAFA,

    // Text
    .text = 0xFF1a1a1a,
    .textDim = 0xFF666666,
    .textDisabled = 0xFFAAAAAA,

    // Accents (darker versions for light bg)
    .accent = 0xFF00897B,       // Teal
    .accentAlt = 0xFF7B1FA2,    // Purple
    .success = 0xFF388E3C,      // Green
    .warning = 0xFFF57C00,      // Orange
    .error = 0xFFD32F2F,        // Red
    .info = 0xFF1976D2,         // Blue

    // Controls
    .controlBg = 0xFFE0E0E0,
    .controlFg = 0xFF1976D2,
    .controlFrame = 0xFFBDBDBD,
    .controlHighlight = 0x1A000000,

    // Palette
    .red = 0xFFD32F2F,
    .orange = 0xFFF57C00,
    .yellow = 0xFFFBC02D,
    .green = 0xFF388E3C,
    .cyan = 0xFF00897B,
    .blue = 0xFF1976D2,
    .purple = 0xFF7B1FA2,
    .pink = 0xFFC2185B,
};

} // namespace themes

/// Global current theme storage (fallback when no per-context override is active)
inline Colors& globalMutable() {
    static Colors current = themes::Dark;
    return current;
}

namespace detail {
/// Thread-local per-context theme override pointer.
/// When non-null, theme::current() returns this instead of the global theme.
/// Set automatically during Context render callbacks via ScopedOverride.
inline const Colors*& overridePtr() {
    static thread_local const Colors* ptr = nullptr;
    return ptr;
}
} // namespace detail

/// Get the current theme colors (per-context override if active, else global)
inline const Colors& current() {
    auto* override = detail::overridePtr();
    if (override) return *override;
    return globalMutable();
}

/// Set the global theme (affects all contexts without a per-context override)
inline void setTheme(const Colors& colors) {
    globalMutable() = colors;
}

/// Set global theme by name ("dark", "light")
inline bool setTheme(std::string_view name) {
    if (name == "dark") {
        setTheme(themes::Dark);
        return true;
    } else if (name == "light") {
        setTheme(themes::Light);
        return true;
    }
    return false;
}

/// RAII guard that activates a per-context theme override for its lifetime.
/// Used internally by Context during rendering to scope theme to each instance.
class ScopedOverride {
public:
    explicit ScopedOverride(const Colors* colors)
        : prev_(detail::overridePtr()) {
        detail::overridePtr() = colors;
    }
    ~ScopedOverride() {
        detail::overridePtr() = prev_;
    }
    ScopedOverride(const ScopedOverride&) = delete;
    ScopedOverride& operator=(const ScopedOverride&) = delete;
private:
    const Colors* prev_;
};

// Convenience accessors using current theme
inline uint32_t background() { return current().background; }
inline uint32_t backgroundAlt() { return current().backgroundAlt; }
inline uint32_t surface() { return current().surface; }
inline uint32_t surfaceAlt() { return current().surfaceAlt; }
inline uint32_t text() { return current().text; }
inline uint32_t textDim() { return current().textDim; }
inline uint32_t textDisabled() { return current().textDisabled; }
inline uint32_t accent() { return current().accent; }
inline uint32_t accentAlt() { return current().accentAlt; }
inline uint32_t success() { return current().success; }
inline uint32_t warning() { return current().warning; }
inline uint32_t error() { return current().error; }
inline uint32_t info() { return current().info; }

} // namespace theme
} // namespace mgfx
