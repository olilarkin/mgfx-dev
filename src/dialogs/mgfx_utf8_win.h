#pragma once

#ifdef _WIN32

#include <string>
#include <string_view>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

namespace mgfx {

/// Convert UTF-8 string to Windows wide string (UTF-16)
inline std::wstring utf8_to_wide(std::string_view utf8) {
    if (utf8.empty()) return {};

    int size = MultiByteToWideChar(
        CP_UTF8, 0,
        utf8.data(), static_cast<int>(utf8.size()),
        nullptr, 0
    );

    if (size <= 0) return {};

    std::wstring result(static_cast<size_t>(size), L'\0');
    MultiByteToWideChar(
        CP_UTF8, 0,
        utf8.data(), static_cast<int>(utf8.size()),
        result.data(), size
    );

    return result;
}

/// Convert Windows wide string (UTF-16) to UTF-8 string
inline std::string wide_to_utf8(std::wstring_view wide) {
    if (wide.empty()) return {};

    int size = WideCharToMultiByte(
        CP_UTF8, 0,
        wide.data(), static_cast<int>(wide.size()),
        nullptr, 0,
        nullptr, nullptr
    );

    if (size <= 0) return {};

    std::string result(static_cast<size_t>(size), '\0');
    WideCharToMultiByte(
        CP_UTF8, 0,
        wide.data(), static_cast<int>(wide.size()),
        result.data(), size,
        nullptr, nullptr
    );

    return result;
}

/// Convert null-terminated wide string to UTF-8
inline std::string wide_to_utf8(const wchar_t* wide) {
    if (!wide || !*wide) return {};
    return wide_to_utf8(std::wstring_view(wide));
}

} // namespace mgfx

#endif // _WIN32
