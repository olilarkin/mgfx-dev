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

For the `mgfx` command, add the same option to the configure command of the CLI build.

When `MGFX_ENABLE_TRACING=OFF` (default), all trace macros compile to nothing - zero overhead.

## Basic Trace Capture

With an `mgfx` command built with tracing:

```bash
mgfx run sketch.js --trace trace.pftrace --frames 100
```

### Parameters

| Option | Description |
|--------|-------------|
| `-t, --trace <path>` | Output trace file (.pftrace) |
| `-f, --frames <n>` | Run for N frames then exit |

In a C++ app, record a session around `run()`:

```cpp
#include <mgfx/mgfx_trace.h>

{
    mgfx::trace::ScopedSession session("trace.pftrace");
    ctx->run({.maxFrames = 100});
}  // saved here
```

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

In your own code, use the trace macros:

```cpp
#include "mgfx_trace.h"

void myExpensiveFunction() {
    MGFX_TRACE_SCOPE("myapp.render", "myExpensiveFunction");
    // ... code being profiled ...
}

// Point-in-time marker
MGFX_TRACE_INSTANT("myapp", "checkpoint");

// Track numeric values over time
MGFX_TRACE_COUNTER("myapp", "objectCount", count);
```

## Tips

- Record 100 frames or more for meaningful traces
- Smaller frame counts may not show patterns
- Compare traces before/after optimizations
- Look at the flame graph view for hierarchical timing
- Use the search box to find specific trace events

## File Size

Trace files can be large (10-50MB for 100 frames). Use fewer frames for quick checks, more frames for detailed analysis.
