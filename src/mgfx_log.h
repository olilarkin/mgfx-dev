#pragma once

#include <cstdio>
#include <format>
#include <string_view>
#include <utility>

namespace mgfx::log {

/// Log informational message to stdout
template <typename... Args>
void info(std::format_string<Args...> fmt, Args&&... args) {
    std::fputs(std::format(fmt, std::forward<Args>(args)...).c_str(), stdout);
    std::fputc('\n', stdout);
}

/// Log warning message to stderr
template <typename... Args>
void warn(std::format_string<Args...> fmt, Args&&... args) {
    std::fputs(std::format(fmt, std::forward<Args>(args)...).c_str(), stderr);
    std::fputc('\n', stderr);
}

/// Log error message to stderr
template <typename... Args>
void error(std::format_string<Args...> fmt, Args&&... args) {
    std::fputs(std::format(fmt, std::forward<Args>(args)...).c_str(), stderr);
    std::fputc('\n', stderr);
}

/// Log debug message to stdout (can be disabled in release builds)
template <typename... Args>
void debug([[maybe_unused]] std::format_string<Args...> fmt,
           [[maybe_unused]] Args&&... args) {
#ifndef NDEBUG
    std::fputs(std::format(fmt, std::forward<Args>(args)...).c_str(), stdout);
    std::fputc('\n', stdout);
#endif
}

}  // namespace mgfx::log
