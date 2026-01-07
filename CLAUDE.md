# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Build Commands

```bash
# Using CMake Presets (recommended)
cmake --preset release        # Configure release build
cmake --build --preset release # Build

# Manual configuration (from project root)
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

## CMake Presets

The project includes `CMakePresets.json` with pre-configured build types:

| Preset | Description | Output Directory |
|--------|-------------|------------------|
| `debug` | Debug build with symbols | `build/debug/` |
| `release` | Optimized release build | `build/release/` |
| `relwithdebinfo` | Release with debug symbols | `build/relwithdebinfo/` |
| `minsizerel` | Minimum size release | `build/minsizerel/` |

```bash
# List available presets
cmake --list-presets

# Configure and build
cmake --preset minsizerel
cmake --build --preset minsizerel
```

The `minsizerel` preset enables additional size optimizations:
- Link-Time Optimization (LTO) via `CMAKE_INTERPROCEDURAL_OPTIMIZATION`
- Dead code stripping (`-Wl,-dead_strip`)
- Symbol stripping (`-Wl,-x`)

All presets use Ninja generator and ccache for fast rebuilds.

```bash
# Run examples (path varies by preset, e.g., build/release/, build/minsizerel/)
./build/release/triangle_demo      # WebGPU triangle with drag-to-move, scroll-to-zoom
./build/release/skia_demo          # Skia 2D graphics demo
./build/release/canvas_demo        # Canvas 2D API demo
./build/release/event_viewer       # Event testing/debugging
./build/release/dialogs_test       # Native dialog testing
./build/release/multiwindow_demo   # Multi-window support demo
./build/release/shader_demo        # SkSL runtime shader gallery
./build/release/lygia_demo         # LYGIA shader library demos
./build/release/paragraph_demo     # Rich text paragraph layout
./build/release/offscreen3d_demo   # 3D rendering to texture
./build/release/js_canvas_demo     # JavaScript canvas scripting
./build/release/wgpu_demo          # WebGPU example browser
```

## Architecture

MGFX is a multi-window WebGPU graphics framework using SDL3 for window management, designed for VST/AU plugins and standalone apps.

**Core Library (`src/`):**
- `mgfx.h` - Convenience header (conditionally includes Graphite-dependent headers)
- `mgfx_types.h` - Core types: `Config`, `WindowID`, callback types
- `mgfx_events.h` - Unified `Event` type for mouse, keyboard, scroll, resize, close
- `mgfx_context.h/.cpp` - `Context` class: WebGPU setup, window management, run loop
- `mgfx_window.h/.cpp` - `Window` class: per-window rendering and event handling
- `mgfx_dialogs.h` - Cross-platform native dialogs (platform implementations in `mgfx_dialogs_*.cpp/.mm`)
- `mgfx_shader.h/.cpp` - Runtime shader support (SkSL) for custom GPU effects

**Graphite-dependent modules (require `SKIA_USE_GRAPHITE=ON`):**
- `mgfx_graphite.h/.cpp` - Skia Graphite context management
- `mgfx_canvas.h/.cpp` - HTML5-like Canvas 2D API
- `mgfx_fonts.h/.cpp` - Font enumeration and management
- `mgfx_paragraph.h/.cpp` - Rich text paragraph layout (SkParagraph)
- `mgfx_svg.h/.cpp` - SVG document rendering
- `mgfx_textinput.h/.cpp` - Text input handling with IME support
- `mgfx_offscreen3d.h/.cpp` - 3D rendering to texture for hybrid 2D/3D
- `mgfx_resources.h/.cpp` - Resource loading (images, fonts)
- `mgfx_skia.h/.cpp` - Skia backend abstraction
- `mgfx_skia_graphite.h/.cpp` - Graphite-specific Skia backend
- `mgfx_skia_ganesh.h/.cpp` - Ganesh-specific Skia backend (WebGL for WASM)

**Optional modules:**
- `mgfx_js.h/.cpp` - JavaScript scripting via QuickJS (requires `MGFX_ENABLE_JS=ON`)
- `mgfx_clay.h/.cpp` - Clay UI layout library (requires `MGFX_ENABLE_CLAY=ON`)
- `mgfx_popup_menu.h/.cpp` - Native popup menu support

**Key Classes:**
- `mgfx::Context` - Owns WebGPU instance/adapter/device, manages multiple windows
- `mgfx::Window` - Individual window with its own surface, callbacks, optional ImGui
- `mgfx::dialogs::DialogContext` - Native dialogs attached to a parent window
- `mgfx::RuntimeShader` - Compiles and manages SkSL runtime shaders
- `mgfx::Canvas` - HTML5-like 2D drawing API
- `mgfx::Paragraph` - Rich text layout and rendering

**Run Modes:**
- `run()` - Blocking event loop for standalone apps (main thread, required on macOS)
- `start()`/`stop()` - Non-blocking threaded mode for plugins (vsync-driven)
- `postUpdate()` - Thread-safe queue for cross-thread updates (e.g., audio→UI)

**Examples (`examples/`):**
- `triangle/` - Basic WebGPU rendering with interaction
- `skia/` - 2D graphics using Skia
- `canvas/` - HTML5-like Canvas 2D API demo
- `shader/` - SkSL runtime shader gallery with file loading
- `lygia/` - LYGIA shader library integration
- `event_viewer/` - Debug/test all event types
- `dialogs/` - Native dialog integration
- `multiwindow/` - Multiple window management
- `paragraph/` - Rich text paragraph layout
- `offscreen3d/` - 3D rendering to texture with hybrid 2D/3D
- `js_canvas/` - JavaScript canvas scripting
- `example_browser/` - WebGPU example browser (wgpu_demo)
- `common/` - Shared example utilities

**Dependencies (git submodules in `modules/`):**
- SDL (`modules/SDL`) - SDL3 window/event handling
- sdl3webgpu - Bridge between SDL3 windows and WebGPU surfaces
- webgpu (WebGPU-distribution) - WebGPU backends (emdawnwebgpu for Emscripten, wgpu-native when SKIA_USE_GRAPHITE=OFF)
- imgui - Optional Dear ImGui integration
- glm - OpenGL Mathematics library for 3D examples
- lygia - LYGIA shader library
- choc - CHOC library (provides QuickJS integration)
- quickjs - QuickJS JavaScript engine
- clay - Clay UI layout library (optional)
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

- `MGFX_STATIC` - Static linking for VST distribution (default: OFF)
- `MGFX_ENABLE_IMGUI` - Enable Dear ImGui integration (default: ON)
- `SKIA_USE_GRAPHITE` - Use Skia Graphite GPU backend with Dawn (default: ON)
- `MGFX_ENABLE_SVG` - Enable SVG support (default: ON)
- `MGFX_ENABLE_SKPARAGRAPH` - Enable SkParagraph rich text layout (default: ON)
- `MGFX_ENABLE_JS` - Enable JavaScript support via QuickJS (default: ON)
- `MGFX_ENABLE_CLAY` - Enable Clay UI layout library (default: OFF)
- `MGFX_SKIA_BACKEND` - Skia GPU backend selection: `auto`, `graphite`, `ganesh` (default: `auto`)

## Build Notes

- Treats all warnings as errors (`-Wall -Wextra -pedantic` or `/W4`)
- C++17 required (C++20 for Clay module)
- Skia and Dawn are fetched via CMake on first build (when SKIA_USE_GRAPHITE=ON)
- For Emscripten builds, emdawnwebgpu is used from WebGPU-distribution
- Ganesh backend uses Metal on macOS/iOS, OpenGL on Windows/Linux/Emscripten

## Screenshots (IMPORTANT)

**DO NOT use OS-level screenshot APIs** (screencapture, AppleScript, etc.) for capturing MGFX examples. They are unreliable and capture wrong windows.

**Instead, use the built-in framebuffer capture:**

```bash
# Capture screenshot with built-in CLI options
./build/release/EXAMPLE --screenshot OUTPUT.jpg -q QUALITY --frames N

# Example: shader_demo at quality 50, exit after 2 frames
./build/release/shader_demo --screenshot /tmp/shader.jpg -q 50 --frames 2

# Output includes SCREENSHOT:/path/to/file.jpg for parsing
# Parse with: grep "^SCREENSHOT:" | sed 's/SCREENSHOT://'
```

**CLI options for all examples:**

| Option | Description |
|--------|-------------|
| `--screenshot <path>` | Output file (.jpg or .png) |
| `-q, --quality <1-100>` | JPEG quality (default 70) |
| `--frames <n>` | Exit after N frames (use 2-3) |
| `--width <w>` | Window width |
| `--height <h>` | Window height |

**Why this approach:**
- Captures exact GPU framebuffer content
- No window focus or timing issues
- Cross-platform (macOS, Windows, Linux)
- Small files with quality control
- Absolute path output for automation

See `.claude/skills/mgfx-screenshot/SKILL.md` for detailed usage.
