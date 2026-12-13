#pragma once

#include <chrono>
#include <cstdio>
#include <format>
#include <string_view>
#include <utility>

namespace mgfx::log {

/// Enable or disable timestamps on log messages (default: disabled)
inline bool& timestampsEnabled() {
    static bool enabled = false;
    return enabled;
}

inline void enableTimestamps(bool enable = true) { timestampsEnabled() = enable; }

namespace detail {
inline std::string timestamp() {
    if (!timestampsEnabled()) return "";
    auto now = std::chrono::system_clock::now();
    auto time = std::chrono::system_clock::to_time_t(now);
    auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                  now.time_since_epoch()) %
              1000;
    std::tm tm;
#ifdef _WIN32
    localtime_s(&tm, &time);
#else
    localtime_r(&time, &tm);
#endif
    return std::format("[{:02}:{:02}:{:02}.{:03}] ", tm.tm_hour, tm.tm_min,
                       tm.tm_sec, ms.count());
}
}  // namespace detail

/// Log informational message to stdout
template <typename... Args>
void info(std::format_string<Args...> fmt, Args&&... args) {
    std::fputs(detail::timestamp().c_str(), stdout);
    std::fputs(std::format(fmt, std::forward<Args>(args)...).c_str(), stdout);
    std::fputc('\n', stdout);
}

/// Log warning message to stderr
template <typename... Args>
void warn(std::format_string<Args...> fmt, Args&&... args) {
    std::fputs(detail::timestamp().c_str(), stderr);
    std::fputs(std::format(fmt, std::forward<Args>(args)...).c_str(), stderr);
    std::fputc('\n', stderr);
}

/// Log error message to stderr
template <typename... Args>
void error(std::format_string<Args...> fmt, Args&&... args) {
    std::fputs(detail::timestamp().c_str(), stderr);
    std::fputs(std::format(fmt, std::forward<Args>(args)...).c_str(), stderr);
    std::fputc('\n', stderr);
}

/// Log debug message to stdout (can be disabled in release builds)
template <typename... Args>
void debug([[maybe_unused]] std::format_string<Args...> fmt,
           [[maybe_unused]] Args&&... args) {
#ifndef NDEBUG
    std::fputs(detail::timestamp().c_str(), stdout);
    std::fputs(std::format(fmt, std::forward<Args>(args)...).c_str(), stdout);
    std::fputc('\n', stdout);
#endif
}

}  // namespace mgfx::log
