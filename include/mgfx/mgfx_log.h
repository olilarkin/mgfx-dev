#pragma once

#include <chrono>
#include <cstdio>
#include <format>
#include <string>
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

// A standalone host can install a diagnostic sink before starting its threads.
// Keep stdout (info, debug and script output) independent of diagnostics.
using DiagnosticSink = void (*)(std::string_view severity, std::string_view code, std::string_view message);
inline DiagnosticSink diagnosticSink = nullptr;

inline void diagnostic(std::string_view severity, std::string_view code, const std::string& message) {
    if (diagnosticSink) {
        diagnosticSink(severity, code, message);
        return;
    }
    std::fputs(detail::timestamp().c_str(), stderr);
    std::fputs(message.c_str(), stderr);
    std::fputc('\n', stderr);
}

/// Log warning message to stderr
template <typename... Args>
void warn(std::format_string<Args...> fmt, Args&&... args) {
    diagnostic("warning", "native", std::format(fmt, std::forward<Args>(args)...));
}

/// Log error message to stderr
template <typename... Args>
void error(std::format_string<Args...> fmt, Args&&... args) {
    diagnostic("error", "native", std::format(fmt, std::forward<Args>(args)...));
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
