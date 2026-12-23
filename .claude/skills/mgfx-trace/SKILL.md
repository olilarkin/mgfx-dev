---
name: mgfx-trace
description: Capture Perfetto traces from MGFX applications for performance profiling. Use this to analyze frame timing, GPU operations, Skia rendering, and identify performance bottlenecks.
---

# MGFX Perfetto Tracing

Captures detailed performance traces that can be analyzed at https://ui.perfetto.dev

## Prerequisites

MGFX must be built with tracing enabled:

```bash
cmake --preset release -DMGFX_ENABLE_TRACING=ON
cmake --build --preset release
```

When `MGFX_ENABLE_TRACING=OFF` (default), all trace macros compile to nothing - zero overhead.

## Basic Trace Capture

Record a session around `run()`:

```cpp
#include <mgfx/mgfx_trace.h>

{
    mgfx::trace::ScopedSession session("trace.pftrace");
    ctx->run({.maxFrames = 100});
}  // saved here
```

An example app in an MGFX checkout that calls `args.startTracing()` before `run()` and
`args.stopTracing()` after it (such as `skia_demo` or `postprocess_demo`) takes these options:

```bash
./build/release/skia_demo --trace trace.pftrace --frames 100
```

| Option | Description |
|--------|-------------|
| `-t, --trace <path>` | Output trace file (.pftrace) |
| `-f, --frames <n>` | Run for N frames then exit |

An `mgfx` command built with tracing takes the same options:

```bash
mgfx run sketch.js --trace trace.pftrace --frames 100
```

Without tracing in the build, `--trace` prints a warning and writes no file.

## Viewing Traces

1. Open https://ui.perfetto.dev in Chrome
2. Drag and drop the `.pftrace` file onto the page
3. Navigate with WASD keys, zoom with mouse wheel

## Built-in Trace Categories

| Category | Description |
|----------|-------------|
| `mgfx.frame` | Frame timing and main loop |
| `mgfx.render` | Per-window rendering |
| `mgfx.events` | Event processing |
| `mgfx.gpu` | WebGPU/Dawn operations |
| `mgfx.skia` | Skia Graphite rendering |
| `mgfx.postprocess` | Post-processing effects |
| `mgfx.imgui` | ImGui overlay |
| `mgfx.updates` | Cross-thread update queue |

## Analyzing Common Issues

### High Frame Times

Look for long slices in `mgfx.frame` category. Drill down into child categories to find the bottleneck.

### GPU Bottlenecks

Check `mgfx.gpu` for long GPU operations. Compare with `mgfx.skia` to see if Skia drawing or GPU submission is slow.

### Event Processing Delays

Check `mgfx.events` for slow event handling that might cause input lag.

## Adding Custom Trace Points

In your own code, use the trace macros. Perfetto rejects categories it doesn't know when it compiles. Use a built-in category, as here, or add
your own to `PERFETTO_DEFINE_CATEGORIES` in `mgfx_trace.h`.

```cpp
#include "mgfx_trace.h"

void myExpensiveFunction() {
    MGFX_TRACE_SCOPE("mgfx.render", "myExpensiveFunction");
    // ... code being profiled ...
}

// Point-in-time marker
MGFX_TRACE_INSTANT("mgfx.frame", "checkpoint");

// Track numeric values over time
MGFX_TRACE_COUNTER("mgfx.frame", "objectCount", count);
```

## Tips

- Record 100 frames or more for meaningful traces
- Smaller frame counts may not show patterns
- Compare traces before/after optimizations
- Look at the flame graph view for hierarchical timing
- Use the search box to find specific trace events

## File Size

Trace files can be large (10-50MB for 100 frames). Use fewer frames for quick checks, more frames for detailed analysis.
