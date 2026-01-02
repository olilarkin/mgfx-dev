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

// Completion handler types
using MessageBoxCallback = std::function<void(MessageBoxResult)>;
using FileDialogCallback = std::function<void(const std::filesystem::path& path)>;
using MultiFileDialogCallback = std::function<void(const std::vector<std::filesystem::path>& paths)>;
using ColorPickerCallback = std::function<void(const Color& color)>;

} // namespace mgfx::dialogs
