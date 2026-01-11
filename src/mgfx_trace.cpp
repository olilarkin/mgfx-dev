#include "mgfx_trace.h"

#ifdef MGFX_ENABLE_TRACING

#include <fstream>
#include <memory>
#include <cstdio>

// Required: Define storage for track event categories
PERFETTO_TRACK_EVENT_STATIC_STORAGE();

namespace mgfx {
namespace trace {

// Global tracing state
static std::unique_ptr<perfetto::TracingSession> g_session;
static std::string g_outputPath;
static bool g_initialized = false;

void initialize() {
    if (g_initialized) return;

    perfetto::TracingInitArgs args;
    // Use in-process backend for self-contained tracing
    args.backends = perfetto::kInProcessBackend;

    perfetto::Tracing::Initialize(args);
    perfetto::TrackEvent::Register();

    g_initialized = true;
}

void startSession(const char* outputPath) {
    if (!g_initialized) {
        fprintf(stderr, "MGFX Trace: Not initialized. Call mgfx::trace::initialize() first.\n");
        return;
    }

    if (g_session) {
        fprintf(stderr, "MGFX Trace: Session already active. Call stopSession() first.\n");
        return;
    }

    g_outputPath = outputPath ? outputPath : "mgfx_trace.pftrace";

    // Configure the trace using the simpler API
    perfetto::TraceConfig cfg;

    // Set up buffer size (32 MB should be enough for most sessions)
    cfg.add_buffers()->set_size_kb(32768);

    // Enable track_event data source
    cfg.add_data_sources()->mutable_config()->set_name("track_event");

    // Create and start the session
    g_session = perfetto::Tracing::NewTrace();
    g_session->Setup(cfg);
    g_session->StartBlocking();

    fprintf(stderr, "MGFX Trace: Session started. Output will be saved to: %s\n", g_outputPath.c_str());
}

void stopSession() {
    if (!g_session) {
        return;
    }

    // Flush any pending events
    perfetto::TrackEvent::Flush();

    // Stop the session
    g_session->StopBlocking();

    // Read the trace data
    std::vector<char> traceData(g_session->ReadTraceBlocking());

    // Write to file
    std::ofstream output(g_outputPath, std::ios::binary | std::ios::trunc);
    if (output.is_open()) {
        output.write(traceData.data(), static_cast<std::streamsize>(traceData.size()));
        output.close();
        fprintf(stderr, "MGFX Trace: Session stopped. Trace saved to: %s (%zu bytes)\n",
                g_outputPath.c_str(), traceData.size());
    } else {
        fprintf(stderr, "MGFX Trace: Failed to write trace to: %s\n", g_outputPath.c_str());
    }

    g_session.reset();
    g_outputPath.clear();
}

bool isSessionActive() {
    return g_session != nullptr;
}

} // namespace trace
} // namespace mgfx

#endif // MGFX_ENABLE_TRACING
