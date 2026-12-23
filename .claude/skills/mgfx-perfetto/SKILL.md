---
name: mgfx-perfetto
description: Add Perfetto instrumentation to MGFX C++ code and interpret the results. Use when adding trace events, enabling tracing in a build, or finding rendering, GPU and UI bottlenecks. To just capture a trace from an existing app, use mgfx-trace.
---

# MGFX Perfetto Profiling Skill

Profile MGFX applications using Perfetto to identify performance bottlenecks in rendering, GPU operations, and UI code.

## Credits

This implementation is inspired by the excellent guide ["Using Perfetto with JUCE for DSP and UI Performance Tuning"](https://melatonin.dev/blog/using-perfetto-with-juce-for-dsp-and-ui-performance-tuning/) by Sudara at Melatonin Audio, and the [melatonin_perfetto](https://github.com/sudara/melatonin_perfetto) library.

## What is Perfetto?

Perfetto is a cross-platform performance tracing tool that captures precise microsecond/millisecond timings on a timeline. Unlike sampling profilers that aggregate data, Perfetto shows exact execution sequences and durations.

**Key advantages:**
- See exactly how many microseconds each function takes
- Track call frequency over time
- Identify outliers that cause frame drops
- Visual timeline navigation with WASD keys

## Building with Tracing Enabled

```bash
# Configure with tracing enabled
cmake --preset release -DMGFX_ENABLE_TRACING=ON

# Build
cmake --build --preset release
```

When `MGFX_ENABLE_TRACING=OFF` (default), all trace macros compile to nothing - zero overhead.

## CLI Usage

Example apps that call `args.startTracing()` and `args.stopTracing()` around `run()` have a working
`--trace` option:

```bash
# Capture trace for 100 frames
./build/release/skia_demo --trace /tmp/trace.pftrace --frames 100

# View the trace
open https://ui.perfetto.dev
# Drag and drop the .pftrace file
```

An `mgfx` command built with tracing takes the same option: `mgfx run sketch.js --trace trace.pftrace --frames 100`.
Without tracing in the build, `--trace` prints a warning and writes no file.

## Programmatic Usage

```cpp
#include "mgfx_trace.h"

int main() {
    // Method 1: Manual control
    mgfx::trace::initialize();
    mgfx::trace::startSession("output.pftrace");
    // ... run application ...
    mgfx::trace::stopSession();

    // Method 2: RAII scoped session
    {
        mgfx::trace::ScopedSession session("output.pftrace");
        // ... run application ...
    } // Automatically saves on scope exit
}
```

## Adding Custom Trace Points

Use the `MGFX_TRACE_*` macros to instrument your code. Perfetto rejects categories it doesn't know when it compiles. Use a built-in category, as here, or add
your own to `PERFETTO_DEFINE_CATEGORIES` in `mgfx_trace.h`.

```cpp
void MyWidget::render(SkCanvas* canvas) {
    // Basic scoped trace - measures entire function
    MGFX_TRACE_SCOPE("mgfx.render", "MyWidget::render");

    // ... rendering code ...
}

void processAudio(float* buffer, int numSamples) {
    MGFX_TRACE_SCOPE("mgfx.updates", "processAudio");

    // Track buffer size as a counter
    MGFX_TRACE_COUNTER("mgfx.updates", "bufferSize", numSamples);

    // ... audio processing ...
}

void handleEvent(const Event& e) {
    // Instant marker (point in time)
    MGFX_TRACE_INSTANT("mgfx.events", "mouseClick");
}
```

## Built-in Trace Categories

MGFX instruments these areas automatically:

| Category | Description |
|----------|-------------|
| `mgfx.frame` | Frame timing and main loop |
| `mgfx.render` | Per-window rendering |
| `mgfx.events` | Event processing |
| `mgfx.gpu` | WebGPU/Dawn operations |
| `mgfx.skia` | Skia Graphite rendering |
| `mgfx.postprocess` | Post-processing effects |
| `mgfx.imgui` | ImGui overlay rendering |
| `mgfx.updates` | Cross-thread update queue |

## Viewing Traces

1. Open https://ui.perfetto.dev
2. Drag and drop the `.pftrace` file
3. Navigate with:
   - **WASD** - Pan around
   - **Mouse wheel** - Zoom
   - **Click** - Select events for details

## Best Practices

1. **Profile in Release mode** - Debug builds have different performance characteristics

2. **Use appropriate granularity** - Don't trace individual iterations in tight loops

3. **Name events clearly** - Use descriptive names like "loadTexture" not "func1"

4. **Disable before shipping** - Ensure `MGFX_ENABLE_TRACING=OFF` in production

5. **Focus on application code** - Framework instrumentation is already built-in; add traces to your specific bottleneck areas

## Example: Diagnosing Frame Drops

```bash
# Capture a trace showing the frame drop
./build/release/skia_demo --trace /tmp/framedrop.pftrace --frames 500

# Open in Perfetto, look for:
# - Long "frame" spans (>16.6ms for 60fps)
# - "snapAndSubmit" taking too long
# - Unexpected "userCallback" durations
```

In ui.perfetto.dev, zoom into a slow frame to see which operation took the most time. The visual timeline makes it immediately obvious where time is being spent.

## Macro Reference

| Macro | Description |
|-------|-------------|
| `MGFX_TRACE_SCOPE(category, name)` | Scoped trace - measures duration of enclosing scope |
| `MGFX_TRACE_SCOPE_ARGS(category, name, ...)` | Scoped trace with debug arguments |
| `MGFX_TRACE_INSTANT(category, name)` | Point-in-time marker |
| `MGFX_TRACE_COUNTER(category, name, value)` | Track numeric value over time |
| `MGFX_TRACE_BEGIN(category, name)` | Manual span start |
| `MGFX_TRACE_END(category)` | Manual span end |

All macros compile to nothing when `MGFX_ENABLE_TRACING` is not defined.
