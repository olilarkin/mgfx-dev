# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Build Commands

```bash
# Configure (from project root)
cmake -B build

# With Ninja (faster)
cmake -B build -G Ninja

# With Ninja + ccache (fastest rebuilds)
cmake -B build -G Ninja -DCMAKE_C_COMPILER_LAUNCHER=ccache -DCMAKE_CXX_COMPILER_LAUNCHER=ccache

# Build all examples
cmake --build build

# Run examples
./build/triangle_demo      # WebGPU triangle with drag-to-move, scroll-to-zoom
./build/skia_demo          # Skia 2D graphics demo
./build/event_viewer       # Event testing/debugging
./build/dialogs_test       # Native dialog testing
./build/multiwindow_demo   # Multi-window support demo
./build/shader_demo        # SkSL runtime shader gallery
```

## Architecture

MGFX is a multi-window WebGPU graphics framework using SDL3 for window management, designed for VST/AU plugins and standalone apps.

**Core Library (`src/`):**
- `mgfx.h` - Convenience header that includes all public headers
- `mgfx_types.h` - Core types: `Config`, `WindowID`, callback types
- `mgfx_events.h` - Unified `Event` type for mouse, keyboard, scroll, resize, close
- `mgfx_context.h/.cpp` - `Context` class: WebGPU setup, window management, run loop
- `mgfx_window.h/.cpp` - `Window` class: per-window rendering and event handling
- `mgfx_dialogs.h` - Cross-platform native dialogs (file picker, message box, color picker)
- `mgfx_shader.h/.cpp` - Runtime shader support (SkSL) for custom GPU effects

**Key Classes:**
- `mgfx::Context` - Owns WebGPU instance/adapter/device, manages multiple windows
- `mgfx::Window` - Individual window with its own surface, callbacks, optional ImGui
- `mgfx::dialogs::DialogContext` - Native dialogs attached to a parent window
- `mgfx::RuntimeShader` - Compiles and manages SkSL runtime shaders

**Run Modes:**
- `run()` - Blocking event loop for standalone apps (main thread, required on macOS)
- `start()`/`stop()` - Non-blocking threaded mode for plugins (vsync-driven)
- `postUpdate()` - Thread-safe queue for cross-thread updates (e.g., audio→UI)

**Examples (`examples/`):**
- `triangle/` - Basic WebGPU rendering with interaction
- `skia/` - 2D graphics using Skia
- `shader/` - SkSL runtime shader gallery with file loading
- `event_viewer/` - Debug/test all event types
- `dialogs/` - Native dialog integration
- `multiwindow/` - Multiple window management

**Dependencies (git submodules in `modules/`):**
- SDL3 - Window/event handling
- sdl3webgpu - Bridge between SDL3 windows and WebGPU surfaces
- WebGPU-distribution - WebGPU backends (emdawnwebgpu for Emscripten, wgpu-native when SKIA_USE_GRAPHITE=OFF)
- imgui - Optional Dear ImGui integration
- Skia - 2D graphics with Graphite GPU backend and bundled Dawn (fetched via CMake)

## Multi-Window API

```cpp
mgfx::Context ctx;

// Create windows
auto* win1 = ctx.createWindow({.title = "Main", .width = 800, .height = 600});
auto* win2 = ctx.createWindow({.title = "Secondary", .width = 400, .height = 300});

// Per-window callbacks
win1->setRenderCallback([](WGPURenderPassEncoder e) { /* render */ });
win1->setEventCallback([](const mgfx::Event& e) { /* handle */ });

ctx.run();
```

## VST Plugin Integration

```cpp
// Attach to existing NSView (macOS) or HWND (Windows)
mgfx::Config config;
config.nativeView = parentView;
config.width = 800;
config.height = 600;

auto ctx = std::make_unique<mgfx::Context>(config);
auto* window = ctx->windows()[0];
window->setRenderCallback([](WGPURenderPassEncoder e) { /* render */ });
ctx->start();  // Vsync-driven thread
```

## Runtime Shaders (SkSL)

MGFX supports custom GPU shaders via SkSL (Skia Shading Language). SkSL has GLSL-like syntax and compiles to native GPU code (WGSL/Metal/SPIR-V).

**Three shader types:**

| Type | Entry Point | Use Case |
|------|-------------|----------|
| Shader | `vec4 main(vec2 fragCoord)` | Full-screen effects, procedural graphics |
| ColorFilter | `vec4 main(vec4 inColor)` | Post-processing, color adjustments |
| Blender | `vec4 main(vec4 src, vec4 dst)` | Custom blend modes |

**Basic usage:**

```cpp
// Compile shader from string
const char* sksl = R"(
    uniform float2 iResolution;
    uniform float iTime;

    vec4 main(vec2 fragCoord) {
        vec2 uv = fragCoord / iResolution;
        vec3 col = 0.5 + 0.5 * cos(iTime + uv.xyx + vec3(0, 2, 4));
        return vec4(col, 1.0);
    }
)";

auto result = mgfx::RuntimeShader::MakeShader(sksl);
if (!result.ok()) {
    printf("Error: %s\n", result.error.c_str());
    return;
}

// Set uniforms and render
mgfx::UniformData uniforms;
uniforms.set("iResolution", width, height);
uniforms.set("iTime", time);

SkPaint paint;
paint.setShader(result->makeShader(uniforms));
canvas->drawRect(SkRect::MakeWH(width, height), paint);
```

**Load from file:**

```cpp
auto result = mgfx::RuntimeShader::MakeShaderFromFile("shaders/plasma.sksl");
```

**Supported uniform types:** `float`, `float2`, `float3`, `float4`, `float2x2`, `float3x3`, `float4x4`, `int`, `int2`, `int3`, `int4`, and arrays.

## Build Options

- `MGFX_STATIC` - Static linking for VST distribution
- `MGFX_ENABLE_IMGUI` - Enable Dear ImGui integration (default: ON)
- `SKIA_USE_GRAPHITE` - Use Skia Graphite GPU backend with Dawn (default: ON)

## Build Notes

- Treats all warnings as errors (`-Wall -Wextra -pedantic` or `/W4`)
- C++17 required
- Skia and Dawn are fetched via CMake on first build (when SKIA_USE_GRAPHITE=ON)
- For Emscripten builds, emdawnwebgpu is used from WebGPU-distribution
