# MGFX

A multi-window WebGPU graphics framework using SDL3 for window management, designed for VST/AU plugins and standalone apps.

## Features

- Multi-window support with per-window rendering and event handling
- WebGPU-based rendering (Dawn backend via Skia, or wgpu-native)
- Skia 2D graphics integration with Graphite GPU backend
- Optional Dear ImGui integration
- Cross-platform native dialogs (file picker, message box, color picker)
- VST/AU plugin embedding support

## Requirements

- C++17 compiler
- CMake 3.11+
- Ninja (optional, recommended)
- ccache (optional, for faster rebuilds)

## Building

```bash
# Basic build
cmake -B build
cmake --build build

# With Ninja (faster)
cmake -B build -G Ninja
cmake --build build

# With Ninja + ccache (fastest rebuilds)
cmake -B build -G Ninja -DCMAKE_C_COMPILER_LAUNCHER=ccache -DCMAKE_CXX_COMPILER_LAUNCHER=ccache
cmake --build build
```

On macOS, install dependencies with:
```bash
brew install ninja ccache
```

## Build Options

| Option | Default | Description |
|--------|---------|-------------|
| `MGFX_STATIC` | OFF | Static linking for VST distribution |
| `MGFX_ENABLE_IMGUI` | ON | Enable Dear ImGui integration |
| `SKIA_USE_GRAPHITE` | ON | Use Skia Graphite GPU backend with Dawn |

## Examples

```bash
./build/triangle_demo      # WebGPU triangle with drag-to-move, scroll-to-zoom
./build/skia_demo          # Skia 2D graphics demo
./build/event_viewer       # Event testing/debugging
./build/dialogs_test       # Native dialog testing
./build/multiwindow_demo   # Multi-window support demo
```

## Usage

### Standalone App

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

### VST Plugin Integration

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

## License

MIT
