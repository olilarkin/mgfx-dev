# MGFX Documentation {#mainpage}

A multi-window WebGPU graphics framework using SDL3 for window management, designed for plugins and standalone apps.

## Getting Started

### Quick Example

```cpp
#include <mgfx/mgfx.h>

int main() {
    mgfx::Context ctx;

    auto* win = ctx.createWindow({.title = "My App", .width = 800, .height = 600});
    win->setRenderCallback([](WGPURenderPassEncoder e) { /* render */ });
    win->setEventCallback([](const mgfx::Event& e) { /* handle events */ });

    ctx.run();  // Blocking event loop
    return 0;
}
```

### Plugin Integration

```cpp
// Attach to existing NSView (macOS) or HWND (Windows)
mgfx::Config config;
config.nativeView = parentView;
config.width = 800;
config.height = 600;

auto ctx = std::make_unique<mgfx::Context>(config);
ctx->setRenderCallback([](WGPURenderPassEncoder e) { /* render */ });
ctx->start();  // Vsync-driven thread (non-blocking)
```

## API Modules

The MGFX API is organized into the following modules:

| Module | Description |
|--------|-------------|
| @ref Core | Core framework classes (Context, Window, Config) |
| @ref Events | Unified event system for input and window events |
| @ref Graphics | 2D graphics with Canvas2D API and runtime shaders |
| @ref Widgets | Widget system for building UIs |
| @ref Text | Text rendering and input |
| @ref Resources | Resource management (images, fonts, SVG) |
| @ref Dialogs | Native file dialogs, message boxes, menus |
| @ref Optional | Optional modules (JavaScript, Camera, Clay) |

## Topic Documentation

- @ref widgets.md "Widget System Guide"
- @ref widget_controls.md "Widget Controls Reference"
- @ref resources.md "Resource Management"
- @ref SKIA_BACKENDS.md "Skia Backends (Graphite vs Ganesh)"

## Features

### Core Framework
- **Multi-window support** - Create and manage multiple windows with independent rendering
- **WebGPU rendering** - Modern GPU API with Dawn (via Skia Graphite) or wgpu-native backends
- **Dual run modes** - Blocking `run()` for standalone apps; non-blocking `start()`/`stop()` for plugins
- **Thread-safe updates** - `postUpdate()` queue for safe cross-thread communication

### 2D Graphics (Skia Graphite)
- **Canvas2D API** - HTML5 Canvas-compatible 2D rendering context
- **Path2D** - Reusable path objects with SVG path data string support
- **Gradients & Patterns** - Linear/radial gradients and image patterns
- **Runtime Shaders** - Custom GPU effects via SkSL (Skia Shading Language)

### Widget System
- **Base Widget class** - Focus, animation, accessibility support
- **Container layouts** - FlexRow, FlexColumn, Manual positioning
- **Control widgets** - Knobs, sliders, switches, meters, text input
- **Vector, Bitmap, SVG controls** - Multiple rendering approaches

### Event System
- **Unified Event type** - Consistent handling across all input types
- **Input devices** - Mouse, keyboard, touch, pen/tablet, gamepad
- **Window events** - Resize, focus, close, display scale changes

### Native Integration
- **File dialogs** - Open/save files, select directories
- **Message boxes** - System alert dialogs
- **Color picker** - Native color chooser
- **Popup menus** - Native context menus

## Building

```bash
# With CMake Presets (recommended)
cmake --preset release
cmake --build --preset release

# Manual
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

## Build Options

| Option | Default | Description |
|--------|---------|-------------|
| `MGFX_STATIC` | OFF | Static linking for plugin distribution |
| `MGFX_ENABLE_IMGUI` | ON | Enable Dear ImGui integration |
| `SKIA_USE_GRAPHITE` | ON | Use Skia Graphite GPU backend with Dawn |
| `MGFX_ENABLE_JS` | ON | Enable JavaScript scripting via QuickJS |
| `MGFX_ENABLE_CAMERA` | ON | Enable camera capture via SDL3 |

## License

TBC - GPLv3 for now
