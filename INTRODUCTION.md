# MGFX: A Modern Creative Coding Framework

## Origins

MGFX began life as the next-generation graphics backend for [iPlug3](https://iplug2.github.io/), the latest incarnation of a mature audio plugin framework that has been in development for over a decade. The original goal was simple: create a modern, GPU-accelerated rendering layer for audio plugin interfaces that could take advantage of contemporary graphics APIs while remaining cross-platform and embeddable.

What emerged was something far more ambitious. As the architecture crystallized around WebGPU, Skia Graphite, and a clean multi-window abstraction, it became clear that MGFX had grown beyond its origins into a general-purpose creative coding framework—one equally suited to making games, interactive audiovisual artworks, and of course, beautiful audio plugin interfaces.

## What MGFX Is

MGFX is a **multi-window WebGPU graphics framework** built on SDL3. It provides:

- **Immediate and retained-mode 2D graphics** via an HTML5 Canvas-compatible API powered by Skia Graphite
- **Direct WebGPU access** for 3D rendering, compute shaders, and custom GPU pipelines
- **A complete widget system** with 36+ controls designed for audio plugin UIs
- **JavaScript scripting** with a [Canvas2D subset](types/mgfx.d.ts) and WebGPU bindings
- **Native OS integration** including file dialogs, popup menus, color pickers, and clipboard access
- **Plugin embedding** capabilities for hosting inside DAWs and other applications

It runs on macOS, Windows, and Linux, with iOS and visionOS support in development.

## The Technology Stack

### WebGPU & Dawn

MGFX uses **WebGPU** for graphics and compute. Native builds use Google's **Dawn** implementation to access Vulkan, Metal and D3D12. WebAssembly builds use Emscripten's Emdawnwebgpu port to reach the browser's WebGPU implementation.

This choice provides:
- A future-proof graphics abstraction that will only grow in adoption
- Excellent performance with explicit resource management
- Compute shader support for GPU-accelerated DSP and parallel algorithms
- A familiar API for anyone who has worked with modern graphics programming

### Skia Graphite

For 2D rendering, MGFX uses **Skia Graphite**, Google's next-generation GPU-accelerated 2D rendering backend. Graphite replaces Skia's older Ganesh backend with a modern architecture designed specifically for WebGPU and similar explicit APIs.

Skia provides:
- Antialiased vector graphics with subpixel precision
- Rich text rendering with full Unicode support
- SVG loading and rendering
- Image processing and effects
- Path operations (union, intersection, difference)
- PDF and picture serialization

### SDL3

Window management and platform abstraction come from **SDL3**, the latest major version of the Simple DirectMedia Layer. SDL3 handles:
- Window creation and management (including multiple windows)
- Unified event handling (keyboard, mouse, touch, pen, gamepad)
- HiDPI/Retina display support
- Audio device enumeration
- Clipboard and drag-and-drop

### QuickJS

JavaScript scripting is powered by **QuickJS**, a small, fast, embeddable JavaScript engine that supports modern ES2020+ features including:
- ES modules with `import`/`export`
- Async/await and Promises
- Classes, arrow functions, destructuring
- BigInt, optional chaining, nullish coalescing

## Core Capabilities

### Multi-Window Architecture

Unlike many frameworks that assume a single window, MGFX was designed from the ground up for multiple windows. Each window has:
- Its own WebGPU surface and render target
- Independent event callbacks
- Optional Dear ImGui context
- Separate display scale handling

This makes MGFX ideal for tools that need inspector windows, floating palettes, or multi-monitor workflows.

### Two Run Modes

MGFX supports two distinct operating modes:

1. **Standalone mode** uses `ctx->run()` to run a blocking event loop on the main thread.

2. **Plugin mode** uses `ctx->start()` to start a render worker and return immediately. The host calls `ctx->pollEvents()` on its UI thread and `ctx->stop()` to join the worker before teardown.

### Canvas2D API

The primary 2D drawing interface is `mgfx::Canvas2D`, which closely mirrors the HTML5 Canvas API:

```cpp
mgfx::Canvas2D ctx(canvas);

// Paths and shapes
ctx.beginPath();
ctx.roundRect(10, 10, 100, 50, 8);
ctx.setFillStyle("#3498db");
ctx.fill();

// Gradients
auto gradient = ctx.createLinearGradient(0, 0, 0, 100);
gradient.addColorStop(0, "#e74c3c");
gradient.addColorStop(1, "#9b59b6");
ctx.setFillStyle(gradient);

// Text with CSS font syntax
ctx.setFont("600 24px 'SF Pro Display'");
ctx.fillText("Hello, MGFX", 50, 80);

// Images
ctx.drawImage(image, 100, 100, 200, 150);

// Transformations
ctx.save();
ctx.translate(400, 300);
ctx.rotate(0.5);
ctx.scale(2, 2);
ctx.drawImage(sprite, -25, -25, 50, 50);
ctx.restore();
```

This API is available in both C++ and JavaScript, making it easy to prototype in JS and port to C++ for production.

### WebGPU Rendering

For 3D graphics, compute shaders, or custom rendering pipelines, you have direct WebGPU access:

```cpp
window->setRenderCallback([](WGPURenderPassEncoder encoder) {
    wgpuRenderPassEncoderSetPipeline(encoder, pipeline);
    wgpuRenderPassEncoderSetBindGroup(encoder, 0, bindGroup, 0, nullptr);
    wgpuRenderPassEncoderSetVertexBuffer(encoder, 0, vertexBuffer, 0, size);
    wgpuRenderPassEncoderDraw(encoder, vertexCount, 1, 0, 0);
});
```

The JavaScript API follows the W3C WebGPU specification closely, meaning examples from the web often work with minimal modification:

```javascript
const encoder = device.createCommandEncoder();
const pass = encoder.beginRenderPass({
    colorAttachments: [{
        view: context.getCurrentTexture().createView(),
        clearValue: { r: 0.1, g: 0.1, b: 0.2, a: 1.0 },
        loadOp: 'clear',
        storeOp: 'store'
    }]
});
pass.setPipeline(pipeline);
pass.draw(3);
pass.end();
device.queue.submit([encoder.finish()]);
```

### Runtime Shaders

MGFX supports three types of SkSL (Skia Shading Language) shaders that run on the GPU:

- **Shader**: Procedural texture generators (`vec4 main(vec2 fragCoord)`)
- **ColorFilter**: Color transformations (`vec4 main(vec4 inColor)`)
- **Blender**: Custom blend modes (`vec4 main(vec4 src, vec4 dst)`)

Include `<mgfx/mgfx.h>` and Skia's `include/core/SkCanvas.h`,
`include/core/SkPaint.h` and `include/core/SkShader.h` for this example.
The shader should declare `time` as a float and `resolution` as a float2.

```cpp
// In a Skia render callback, using the application's ResourceManager
auto result = resourceManager.loadShader("res://shaders/plasma.sksl");
if (result.ok()) {
    mgfx::UniformData uniforms;
    uniforms.set("time", currentTime);
    uniforms.set("resolution", float(width), float(height));
    SkPaint paint;
    paint.setShader((*result).makeShader(uniforms));
    canvas->drawRect(bounds, paint);
}
```

### Widget System

The widget system provides a complete toolkit for building audio plugin interfaces:

- **Knobs, sliders, and switches** with customizable graphics
- **Meters and level indicators** with peak hold
- **Text input** with click and drag selection, navigation and select-all. The host supplies clipboard actions and undo.
- **Rich text** with styled paragraphs and emoji
- **Buttons, toggles, and radio groups**
- **Popup menus** using native OS controls

The layout system uses an iPlug2-inspired `Rect` class with intuitive subdivision:

```cpp
mgfx::Rect bounds = mgfx::Rect::xywh(0, 0, 800, 600);
mgfx::Rect content = bounds.padded(20);           // Inset by 20px
mgfx::Rect header = content.fromTop(60);          // Top 60px
mgfx::Rect sidebar = content.fromLeft(200);       // Left 200px
mgfx::Rect cell = content.gridCell(3, 4, 1, 2);   // 3x4 grid, row 1, col 2
```

### Resource Management

Use `res://` virtual paths for application assets. Include Skia's
`include/core/SkTypeface.h` and `include/core/SkData.h` when retaining
the typeface and data results in this example.

```cpp
// Images (with automatic @2x HiDPI variant selection)
auto icon = resourceManager.loadScaledImage("res://icons/play.png", window->effectiveScale());

// Fonts
auto font = resourceManager.loadTypeface("res://fonts/Inter-Regular.ttf");

// Shaders
auto shader = resourceManager.loadShader("res://shaders/glow.sksl");

// SVG
auto logo = resourceManager.loadSVG("res://images/logo.svg");

// Raw data
auto data = resourceManager.loadData("res://presets/default.json");
```

The manager caches images, fonts, SVGs and shaders. Raw data is loaded
on demand. Assets can be embedded in the binary at build time.

### Native Dialogs

For desktop dialogs, include `<mgfx/mgfx_dialogs.h>` and pass the platform
window handle to `DialogContext`. Each call below illustrates a separate
action. On iOS, file selection requires a callback.

```cpp
mgfx::dialogs::DialogContext dialogs(nativeWindow);
auto path = dialogs.promptForFile(mgfx::dialogs::FileDialogMode::Open, "wav;aiff;mp3");

auto result = dialogs.showMessageBox("Save before closing?", "Save Changes?",
                                     mgfx::dialogs::MessageBoxType::YesNoCancel);

mgfx::dialogs::Color color{255, 128, 0};
bool picked = dialogs.showColorPicker(color, "Accent color");

mgfx::dialogs::PopupMenu menu;
menu.addItem("Cut");
menu.addItem("Copy");
menu.addItem("Paste");
auto selection = dialogs.showPopupMenu(menu, x, y);
```

### JavaScript Scripting

The [JavaScript API](types/mgfx.d.ts) includes drawing, timers and event
handling. Save this sketch as `pointer.js` and run it with
`build/cli/mgfx run pointer.js` after [building the CLI](tools/cli/README.md).

```javascript
let x = canvas.width / 2;
let y = canvas.height / 2;
canvas.addEventListener('mousemove', event => {
    x = event.clientX;
    y = event.clientY;
});

function draw() {
    ctx.fillStyle = '#1a1a2e';
    ctx.fillRect(0, 0, canvas.width, canvas.height);
    ctx.fillStyle = '#2ecc71';
    ctx.fillRect(x - 10, y - 10, 20, 20);
    requestAnimationFrame(draw);
}
requestAnimationFrame(draw);
```

For GPU rendering, use `navigator.gpu` and `canvas.getContext('webgpu')`.
Scripts support hot-reloading for rapid iteration during development.

## Design Philosophy

### Built for Agentic AI

MGFX was designed in 2026 with AI-assisted development as a first-class concern. This manifests in several ways:

1. **Documentation** includes the [README](README.md), [framework documentation](docs/README.md) and inline API comments.

2. **Consistent patterns**: APIs follow predictable patterns (callbacks, virtual paths, builder-style configuration) that are easy for AI tools to understand and generate.

3. **Self-describing errors**: Compilation and runtime errors include context that helps identify the source of problems.

4. **Command-line tooling**: All examples support consistent CLI arguments (`--width`, `--height`, `--screenshot`, `--headless`) suitable for automated testing and CI pipelines.

### Cross-Platform First

Every feature is designed to work identically across macOS, Windows, and Linux. Platform-specific code is isolated behind clean abstractions, and the build system handles platform differences automatically.

### Embeddable

Unlike frameworks that assume they own the process, MGFX is designed to be embedded:

- Non-blocking render thread mode for plugin hosts
- Clean attach/detach from native views (NSView, HWND)
- No global state that conflicts with host applications
- Static linking option for self-contained distribution

### Performance-Conscious

- **Scheduling** - Threaded mode waits for queued updates or invalidation. The standalone loop normally draws each iteration. See [Render scheduling](docs/README.md#render-scheduling-and-waveform-loading).
- **Rendering backends** - Skia Graphite provides GPU acceleration. The CLI also offers raster rendering.
- **Efficient caching**: Resources, font metrics, and shader compilations are cached
- **Profiling support**: Perfetto tracing integration for performance analysis

## Use Cases

### Audio Plugin Interfaces

MGFX's origins in iPlug3 mean it excels at building DAW plugin UIs:

- High-performance 2D graphics that don't block the audio thread
- Complete widget toolkit with knobs, sliders, meters, and waveform displays
- Native look-and-feel dialogs for file loading and presets
- Embedding in plugin hosts via NSView/HWND attachment
- [Preallocated senders](include/mgfx/mgfx_sender.h) for passing data from the audio callback to the UI

### Interactive Audiovisual Art

The combination of 2D graphics, 3D rendering, shader effects, and audio makes MGFX ideal for:

- Generative art and creative coding
- Live visual performances
- Music visualizers
- Interactive installations

### Games and Simulations

With multi-window support, full input device handling, and efficient rendering:

- 2D and 3D games
- Level editors with multiple viewports
- Simulation and visualization tools
- Educational software

### Rapid Prototyping

JavaScript scripting with hot-reload enables fast iteration:

- Explore visual ideas quickly in JS, then port to C++ for production
- Test shader effects interactively
- Build proof-of-concept UIs before committing to full implementation

## Getting Started

### Prerequisites

- C++20 compiler and standard library with `std::format` (Clang 15+, GCC 13+, MSVC 2022+)
- CMake 3.25+
- Ninja and Make
- Git (for submodule dependencies)
- ccache (optional, used by the Makefile when available)

### Building

```bash
# Clone with submodules
git clone --recursive https://github.com/olilarkin/mgfx.git
cd mgfx

# Build (first build fetches Skia, may take a few minutes)
make release
```

The [README](README.md#usage) shows how to use it from your own CMake project.

### Hello World

```cpp
#include <mgfx/mgfx.h>
#include <mgfx/mgfx_canvas.h>
#include "include/core/SkCanvas.h"

int main() {
    auto ctx = mgfx::Context::Create({.title = "Hello MGFX", .width = 800, .height = 600});
    if (!ctx) return 1;
    auto* window = ctx->windows().front();

    window->setSkiaRenderCallback([window](SkCanvas* canvas) {
        // Draw in logical coordinates on HiDPI displays
        canvas->scale(window->effectiveScale(), window->effectiveScale());
        mgfx::Canvas2D c(canvas);
        c.setFillStyle("#1a1a2e");
        c.fillRect(0, 0, window->width(), window->height());
        c.setFont("bold 48px sans-serif");
        c.setFillStyle("#ffffff");
        c.fillText("Hello, MGFX!", 280, 320);
    });

    ctx->run();
}
```

## Summary

MGFX represents a new approach to creative coding frameworks—one that embraces modern GPU APIs, provides both low-level access and high-level convenience, supports multiple programming paradigms (C++ and JavaScript), and is designed from the ground up for embedding, automation, and AI-assisted development.

Whether you're building the next great audio plugin, an interactive art installation, or simply exploring creative code, MGFX provides the tools to bring your vision to life.
