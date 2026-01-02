# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Build Commands

```bash
# Configure (from project root)
cmake -B build

# Build
cmake --build build

# Run the example
./build/mygraphics
```

## Architecture

This is a WebGPU graphics library using SDL3 for window management and cross-platform input, designed for use in VST/AU plugins and standalone apps.

**Library (`src/mgfx.h`, `src/mgfx.cpp`):**
- `mgfx::Context` - Main class handling WebGPU and SDL setup
- `mgfx::Config` - Configuration including optional native view attachment
- `mgfx::Event` - Unified event type for mouse, scroll, resize, close
- `run()` - Blocking event loop for standalone apps (main thread, required on macOS)
- `start()`/`stop()` - Non-blocking threaded mode for plugins
- `postUpdate()` - Thread-safe queue for cross-thread updates (e.g., audio→UI)

**Example (`main.cpp`):**
- Triangle demo using the library with drag-to-move, scroll-to-zoom

**Dependencies (git submodules in `modules/`):**
- SDL3 - Window/event handling
- sdl3webgpu - Bridge between SDL3 windows and WebGPU surfaces
- WebGPU-distribution - Fetches wgpu-native binaries

## VST Plugin Integration

```cpp
// Attach to existing NSView (macOS) or HWND (Windows)
mgfx::Config config;
config.nativeView = parentView;
config.width = 800;
config.height = 600;

auto ctx = std::make_unique<mgfx::Context>(config);
ctx->setRenderCallback([](WGPURenderPassEncoder e) { /* render */ });
ctx->start();  // Vsync-driven thread
```

## Build Notes

- Treats all warnings as errors (`-Wall -Wextra -pedantic` or `/W4`)
- C++17 required
- WebGPU binaries are fetched by WebGPU-distribution on first build
