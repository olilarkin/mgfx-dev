# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Build Commands

```bash
# Using Makefile (recommended - includes FetchContent caching)
make release    # Configure and build release
make debug      # Configure and build debug (build debug builds when trying to debug crashes)

# JavaScript engine backend (default is QuickJS; use V8 for the high-performance JIT)
make v8release  # Release build with the V8 backend (logs "[JS] Engine: V8")
make v8debug    # Debug build with the V8 backend
make release V8=1   # Equivalent flag form; works on debug/release targets

# Using CMake Presets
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
./build/release/backdrop_demo      # SkImageFilters backdrop effects
./build/release/lygia_demo         # LYGIA shader library demos
./build/release/paragraph_demo     # Rich text paragraph layout
./build/release/offscreen3d_demo   # 3D rendering to texture
./build/release/js_canvas_demo     # JavaScript canvas scripting
./build/release/wgpu_demo          # WebGPU example browser
./build/release/camera_demo        # Camera capture to WebGPU texture
./build/release/postprocess_demo   # Post-processing effects demo
```

## Architecture

MGFX is a multi-window WebGPU graphics framework using SDL3 for window management, designed for plugins and standalone apps.

**Key Classes:**
- `mgfx::Context` - Owns WebGPU instance/adapter/device, manages multiple windows
- `mgfx::Window` - Individual window with its own surface, callbacks, optional ImGui
- `mgfx::dialogs::DialogContext` - Native dialogs attached to a parent window
- `mgfx::ResourceManager` - Unified resource loading with virtual paths and caching
- `mgfx::RuntimeShader` - Compiles and manages SkSL runtime shaders
- `mgfx::Canvas` - HTML5-like 2D drawing API
- `mgfx::Paragraph` - Rich text layout and rendering
- `mgfx::Camera` - Camera capture with WebGPU texture output
- `mgfx::PostProcessPipeline` - Chainable post-processing effects

**Use Existing Abstractions:**

When adding features, check for existing MGFX modules first:

| Need | Use |
|------|-----|
| File/folder dialogs | `mgfx::dialogs` |
| 2D graphics | `mgfx::Canvas` |
| Rich text | `mgfx::Paragraph` |
| Custom shaders | `mgfx::RuntimeShader` or `ResourceManager::loadShader()` |
| Camera capture | `mgfx::Camera` |
| Post-processing | `mgfx::PostProcessPipeline` |
| JavaScript scripting | `mgfx_js` module |
| SVG rendering | `mgfx::SVGDocument` |
| Font management | `mgfx::Fonts` |
| Popup menus | `mgfx::PopupMenu` |
| Image/font/audio loading | `mgfx::ResourceManager` |
| Raw binary data | `ResourceManager::loadData()` |
| Audio playback | `mgfx::AudioPlayer` |
| Sound effects | `mgfx::SfxEngine` |

**Run Modes:**
- `run()` - Blocking event loop for standalone apps (main thread, required on macOS)
- `start()`/`stop()` - Non-blocking threaded mode for plugins (vsync-driven)
- `postUpdate()` - Thread-safe queue for cross-thread updates (e.g., audio→UI)

**Dependencies (git submodules in `modules/`):**
- SDL (`modules/SDL`) - SDL3 window/event handling
- sdl3webgpu - Bridge between SDL3 windows and WebGPU surfaces
- imgui - Optional Dear ImGui integration
- glm - OpenGL Mathematics library for 3D examples
- lygia - LYGIA shader library
- choc - CHOC library (provides QuickJS integration)
- quickjs - QuickJS JavaScript engine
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

For JavaScript scripting documentation, see the **mgfx-js** skill.

## Build Options

- `MGFX_STATIC` - Static linking for plugin distribution (default: OFF)
- `MGFX_ENABLE_IMGUI` - Enable Dear ImGui integration (default: ON)
- `SKIA_USE_GRAPHITE` - Use Skia Graphite GPU backend with Dawn (default: ON)
- `MGFX_ENABLE_SVG` - Enable SVG support (default: ON)
- `MGFX_ENABLE_SKPARAGRAPH` - Enable SkParagraph rich text layout (default: ON)
- `MGFX_ENABLE_JS` - Enable JavaScript support via jsengine (default: ON)
- `MGFX_ENABLE_JS_V8` - Use the V8 JavaScript engine backend instead of QuickJS (default: OFF; see `make v8release`)
- `MGFX_ENABLE_JS_JSC` - Use the JavaScriptCore backend (Apple platforms only) (default: OFF)
- `MGFX_ENABLE_CAMERA` - Enable camera capture via SDL3 (default: ON)
- `MGFX_ENABLE_SFX` - Enable simple sound effects via SDL3 audio (default: ON)
- `MGFX_ENABLE_TRACING` - Enable Perfetto tracing for performance profiling (default: OFF)
- `MGFX_ENABLE_WEBVIEW` - Enable WebView support (WKWebView on macOS) (default: ON)

## Build Notes

- Treats all warnings as errors (`-Wall -Wextra -pedantic` or `/W4`)
- C++20 required
- Skia and Dawn are fetched via CMake on first build (when SKIA_USE_GRAPHITE=ON)

## Skia Text Rendering

**Important:** Default `SkFont` objects won't render text without a platform font manager. Use `mgfx::getFontManager()` from `mgfx_fonts.h`:

```cpp
#include "include/core/SkFont.h"
#include "include/core/SkFontMgr.h"
#include "include/core/SkFontStyle.h"
#include "mgfx_fonts.h"

// Create font with system default typeface
auto fontMgr = mgfx::getFontManager();
SkFont font(fontMgr->matchFamilyStyle(nullptr, SkFontStyle::Normal()), 14);

// Or match a specific family
SkFont monoFont(fontMgr->matchFamilyStyle("Menlo", SkFontStyle::Normal()), 12);
```

The `getFontManager()` function returns a cached platform-specific font manager (CoreText on macOS, DirectWrite on Windows). Without this, `canvas->drawString()` will silently fail to render.

## FetchContent Caching

The Makefile automatically caches all FetchContent downloads (Skia, cmark, etc.) in platform-specific subdirectories under `../mgfx-cache/`. This is shared across git worktrees.

```bash
# Cache structure:
# ../mgfx-cache/mac/   - macOS builds (debug, release)
# ../mgfx-cache/ios/   - iOS builds (ios-release, ios-simulator-release)

# First build downloads dependencies
make release

# Subsequent builds reuse the cache
make debug
make ios-release
```

Platform separation is required because Skia binaries differ per platform.

## Command-Line Arguments (ArgParser)

All examples use `mgfx::ArgParser` for consistent CLI handling. Standard arguments (help, screenshot, width, height, frames, quality) are built-in; custom arguments can be added per-example.

**Basic example:**

```cpp
#include "example_app.h"

int main(int argc, char* argv[]) {
    mgfx::ArgParser args("my_demo", "Demo description");
    if (!args.parse(argc, argv)) return args.help() ? 0 : 1;

    mgfx::Config config;
    config.title = "My Demo";
    config.width = 800;
    config.height = 600;
    args.applyToConfig(config);  // Apply --width/--height if provided

    mgfx::Context ctx(config);
    // ... set up callbacks ...
    ctx.run(args.toRunOptions());  // Handles --frames, --screenshot
    return 0;
}
```

**Adding custom arguments:**

```cpp
mgfx::ArgParser args("wgpu_demo", "WebGPU example browser");
std::string exampleName;
bool verbose = false;

args.addString("example", 'e', "Select example by name", &exampleName);
args.addFlag("verbose", 'v', "Enable verbose output", &verbose);

if (!args.parse(argc, argv)) return args.help() ? 0 : 1;
// exampleName and verbose are now populated
```

**Standard accessors:**

| Method | Description |
|--------|-------------|
| `args.width()` | Window width (0 if not set) |
| `args.height()` | Window height (0 if not set) |
| `args.frames()` | Max frames (0 = unlimited) |
| `args.quality()` | JPEG quality (default 70) |
| `args.screenshot()` | Screenshot output path |
| `args.trace()` | Trace output path |
| `args.help()` | True if --help was passed |
| `args.headless()` | True if --headless was passed |
| `args.positionalArgs()` | Non-flag arguments |
| `args.wasProvided("name")` | Check if arg was on command line |

**Convenience methods:**

| Method | Description |
|--------|-------------|
| `args.applyToConfig(config)` | Set config.width/height if provided |
| `args.toRunOptions()` | Convert to RunOptions for ctx.run() |
| `args.startTracing()` | Start Perfetto trace if --trace specified |
| `args.stopTracing()` | Stop trace and save file |

For widget screenshot arguments and visual feedback, see the **mgfx-screenshot** skill.

**Headless Mode (CI/Testing):**

Run examples with a hidden window for automated testing and CI pipelines:

```bash
# Headless screenshot capture
./build/release/triangle_demo --headless --screenshot /tmp/test.png --frames 2

# Headless video recording
./build/release/shader_demo --headless --video /tmp/demo.mp4 --frames 300

# Headless video with Retina scaling (outputs at half resolution for correct playback size)
./build/release/lygia_demo --headless --video /tmp/demo.mp4 --video-scale 2 --frames 300
```

The `--headless` flag sets `config.hidden = true`, creating an invisible window suitable for batch processing.

## Skills Reference

Specialized documentation is available via skills. Use these when working on specific features:

| Skill | Use For |
|-------|---------|
| **mgfx-examples** | Scaffold new example apps, file templates, CMake registration |
| **mgfx-js** | JavaScript canvas scripting, multi-window JS API, camera from JS |
| **mgfx-screenshot** | Screenshots, region capture, widget screenshots, visual feedback |
| **mgfx-video** | Offline video recording, ffmpeg integration, Retina scaling, codec options |
| **mgfx-trace** | Performance profiling with Perfetto, trace capture |
| **mgfx-resources** | Resource loading (`res://`), embedding assets, audio/image loading |
| **mgfx-camera** | Camera capture, webcam integration, Skia texture conversion |
| **mgfx-shaders** | SkSL runtime shaders, uniforms, shader types |
| **mgfx-postprocess** | Post-processing effects (bloom, vignette, CRT, etc.) |
| **mgfx-macos** | macOS app bundles, Info.plist, camera/microphone permissions |
| **mgfx-plugins** | Plugin mode, embedding in host apps, NSView/HWND attachment |
| **mgfx-webview** | WebView embedding, SubView positioning, JS↔C++ communication, transparency |
