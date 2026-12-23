#pragma once

// MGFX Perfetto Tracing Support
//
// Zero-overhead performance tracing using the Perfetto SDK.
// When MGFX_ENABLE_TRACING is defined, trace points are active and can be captured
// to a .pftrace file for visualization at https://ui.perfetto.dev
//
// This implementation follows the approach described in:
// https://melatonin.dev/blog/using-perfetto-with-juce-for-dsp-and-ui-performance-tuning/
//
// Usage:
//   1. Build with -DMGFX_ENABLE_TRACING=ON
//   2. Run your app with --trace output.pftrace
//   3. Open the .pftrace file at https://ui.perfetto.dev
//   4. Navigate with WASD keys, zoom with mouse wheel
//
// Or programmatically:
//   mgfx::trace::initialize();
//   mgfx::trace::startSession("output.pftrace");
//   // ... run application ...
//   mgfx::trace::stopSession();

#include "mgfx_types.h"  // for MGFX_API

#ifdef MGFX_ENABLE_TRACING

#include <perfetto.h>

// Define trace categories for different subsystems
PERFETTO_DEFINE_CATEGORIES(
    perfetto::Category("mgfx.frame")
        .SetDescription("Frame-level timing and main loop"),
    perfetto::Category("mgfx.render")
        .SetDescription("Per-window rendering operations"),
    perfetto::Category("mgfx.events")
        .SetDescription("Event processing and dispatch"),
    perfetto::Category("mgfx.gpu")
        .SetDescription("GPU operations (WebGPU/Dawn)"),
    perfetto::Category("mgfx.skia")
        .SetDescription("Skia Graphite rendering"),
    perfetto::Category("mgfx.postprocess")
        .SetDescription("Post-processing effects"),
    perfetto::Category("mgfx.imgui")
        .SetDescription("Dear ImGui rendering"),
    perfetto::Category("mgfx.updates")
        .SetDescription("Cross-thread update queue")
);

// Convenience macros for tracing
// These compile to no-ops when MGFX_ENABLE_TRACING is not defined

// Basic scoped trace (measures duration of enclosing scope)
#define MGFX_TRACE_SCOPE(category, name) \
    TRACE_EVENT(category, name)

// Scoped trace with additional debug arguments
#define MGFX_TRACE_SCOPE_ARGS(category, name, ...) \
    TRACE_EVENT(category, name, ##__VA_ARGS__)

// Instant event (point-in-time marker)
#define MGFX_TRACE_INSTANT(category, name) \
    TRACE_EVENT_INSTANT(category, name)

// Counter trace (track numeric values over time)
#define MGFX_TRACE_COUNTER(category, name, value) \
    TRACE_COUNTER(category, name, value)

// Begin/End for manual span control (use SCOPE macros when possible)
#define MGFX_TRACE_BEGIN(category, name) \
    TRACE_EVENT_BEGIN(category, name)

#define MGFX_TRACE_END(category) \
    TRACE_EVENT_END(category)

namespace mgfx {
namespace trace {

// Initialize the Perfetto tracing system
// Must be called before any tracing operations
MGFX_API void initialize();

// Start a tracing session, writing output to the specified file
// The file will be created/overwritten when stopSession() is called
MGFX_API void startSession(const char* outputPath = "mgfx_trace.pftrace");

// Stop the tracing session and write the trace to disk
MGFX_API void stopSession();

// Check if a tracing session is currently active
MGFX_API bool isSessionActive();

// RAII helper for automatic session management
class ScopedSession {
public:
    explicit ScopedSession(const char* outputPath = "mgfx_trace.pftrace") {
        initialize();
        startSession(outputPath);
    }
    ~ScopedSession() {
        stopSession();
    }

    // Non-copyable
    ScopedSession(const ScopedSession&) = delete;
    ScopedSession& operator=(const ScopedSession&) = delete;
};

} // namespace trace
} // namespace mgfx

#else // MGFX_ENABLE_TRACING not defined - provide no-op macros

#define MGFX_TRACE_SCOPE(category, name)
#define MGFX_TRACE_SCOPE_ARGS(category, name, ...)
#define MGFX_TRACE_INSTANT(category, name)
#define MGFX_TRACE_COUNTER(category, name, value)
#define MGFX_TRACE_BEGIN(category, name)
#define MGFX_TRACE_END(category)

namespace mgfx {
namespace trace {

inline void initialize() {}
inline void startSession(const char* = nullptr) {}
inline void stopSession() {}
inline bool isSessionActive() { return false; }

class ScopedSession {
public:
    explicit ScopedSession(const char* = nullptr) {}
};

} // namespace trace
} // namespace mgfx

#endif // MGFX_ENABLE_TRACING
