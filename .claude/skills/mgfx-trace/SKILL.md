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

Run any MGFX example with `--trace`:

```bash
./build/release/EXAMPLE_NAME --trace OUTPUT.pftrace --frames N
```

### Parameters

| Option | Description |
|--------|-------------|
| `-t, --trace <path>` | Output trace file (.pftrace) |
| `-f, --frames <n>` | Run for N frames then exit |

## Quick Examples

```bash
# Capture 100 frames of shader_demo
./build/release/shader_demo --trace /tmp/trace.pftrace --frames 100

# Capture skia_demo performance
./build/release/skia_demo --trace /tmp/skia.pftrace --frames 50

# Capture widget rendering
./build/release/widget_demo --trace /tmp/widgets.pftrace --frames 100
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

## Example Integration

```cpp
#include "example_app.h"

int main(int argc, char* argv[]) {
    mgfx::ArgParser args("my_demo", "Demo");
    if (!args.parse(argc, argv)) return args.help() ? 0 : 1;

    args.startTracing();  // Start if --trace was specified

    mgfx::Config config;
    config.title = "My Demo";
    args.applyToConfig(config);

    mgfx::Context ctx(config);
    // ... setup ...
    ctx.run(args.toRunOptions());

    args.stopTracing();  // Save trace file
    return 0;
}
```

## Tips

- Use `--frames 100` or more for meaningful traces
- Smaller frame counts may not show patterns
- Compare traces before/after optimizations
- Look at the flame graph view for hierarchical timing
- Use the search box to find specific trace events

## File Size

Trace files can be large (10-50MB for 100 frames). Use fewer frames for quick checks, more frames for detailed analysis.
