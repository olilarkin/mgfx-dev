# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Build Commands

```bash
# Using Makefile (recommended - includes FetchContent caching)
make release    # Configure and build release
make debug      # Configure and build debug (build debug builds when trying to debug crashes)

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

Build only what's needed using the target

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
- `mgfx_resources.h/.cpp` - Resource loading (images, fonts, shaders, audio, raw data)
- `mgfx_audio_decode.h/.cpp` - Audio decoding utilities (WAV, MP3, OGG)
- `mgfx_skia.h/.cpp` - Skia backend abstraction
- `mgfx_skia_graphite.h/.cpp` - Graphite-specific Skia backend
- `mgfx_postprocess.h/.cpp` - WebGPU post-processing pipeline
- `mgfx_postprocess_effects.h/.cpp` - Built-in post-processing effects

**Optional modules:**
- `mgfx_js.h/.cpp` - JavaScript scripting via QuickJS (requires `MGFX_ENABLE_JS=ON`)
- `mgfx_camera.h/.cpp` - Camera capture via SDL3 (requires `MGFX_ENABLE_CAMERA=ON`)
- `mgfx_popup_menu.h/.cpp` - Native popup menu support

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

**Examples (`examples/`):**
- `triangle/` - Basic WebGPU rendering with interaction
- `skia/` - 2D graphics using Skia
- `canvas/` - HTML5-like Canvas 2D API demo
- `shader/` - SkSL runtime shader gallery with file loading
- `backdrop_filters/` - SkImageFilters backdrop effects demo
- `lygia/` - LYGIA shader library integration
- `camera/` - Camera capture to WebGPU texture
- `event_viewer/` - Debug/test all event types
- `dialogs/` - Native dialog integration
- `multiwindow/` - Multiple window management
- `paragraph/` - Rich text paragraph layout
- `offscreen3d/` - 3D rendering to texture with hybrid 2D/3D
- `js_canvas/` - JavaScript canvas scripting
- `example_browser/` - WebGPU example browser (wgpu_demo)
- `postprocess/` - Post-processing effects with ImGui controls
- `common/` - Shared example utilities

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

### JavaScript API

For JavaScript scripting documentation (Canvas 2D, multi-window, camera capture), see the **mgfx-js** skill in `.claude/skills/mgfx-js/SKILL.md`.

Run scripts with: `./build/release/js_canvas_demo path/to/script.js`

## Plugin Integration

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

## Resource Management

MGFX provides a unified resource loading system via `ResourceManager` that supports multiple backends with a virtual path scheme.

### Virtual Path Scheme

All resource paths use the `res://` prefix, which resolves through multiple backends in order:
1. **Embedded resources** - Compiled into the executable via `mgfx_embed_resources()`
2. **macOS/iOS bundle** - Resources in the app bundle
3. **Filesystem** - Relative to basePath or current directory

```cpp
mgfx::ResourceManager resources("assets");  // basePath = "assets"

// All these work uniformly:
auto image = resources.loadImage("res://images/logo.png");
auto font = resources.loadTypeface("res://fonts/Roboto.ttf");
auto svg = resources.loadSVG("res://icons/menu.svg");
```

### Raw Data Loading

Load arbitrary binary data for custom asset types:

```cpp
// Load raw bytes (not cached)
sk_sp<SkData> data = resources.loadData("res://config/settings.bin");
if (data) {
    const void* bytes = data->data();
    size_t size = data->size();
    // Parse custom format...
}

// Load as text string
std::string json = resources.loadString("res://config/settings.json");
```

### Shader Loading with Caching

Load and compile SkSL shaders with automatic caching:

```cpp
// Load shader from resource path (cached after first compile)
auto result = resources.loadShader("res://shaders/plasma.sksl");
if (result.ok()) {
    auto& shader = *result;
    // Use shader...
}

// Specify shader type
auto colorFilter = resources.loadShader("res://shaders/grayscale.sksl",
                                         mgfx::ShaderType::ColorFilter);

// Check cache status
if (resources.isShaderCached("res://shaders/plasma.sksl")) {
    // Already compiled
}

// Hot-reload: evict and reload
resources.evictShader("res://shaders/plasma.sksl");
auto reloaded = resources.loadShader("res://shaders/plasma.sksl");
```

### Audio Loading

Load and decode audio files for use with `SfxEngine`:

```cpp
// Load and decode audio (WAV always supported, MP3/OGG with MGFX_ENABLE_AUDIO_CODECS)
AudioData audio = resources.loadAudio("res://sounds/click.wav");
if (audio.isValid()) {
    // audio.samples - interleaved float32 PCM
    // audio.channels - 1 (mono) or 2 (stereo)
    // audio.sampleRate - e.g., 44100
    // audio.duration - seconds
}

// Direct SfxEngine integration
mgfx::SfxEngine sfx;
auto effect = sfx.loadWAV(resources, "res://sounds/beep.wav");
sfx.play(effect.get());

// Or from pre-decoded data
auto effect2 = sfx.loadFromAudioData(audio);
```

### JavaScript API

```javascript
// Shaders from resources
const shader = RuntimeShader.fromResource('res://shaders/effect.sksl');
const filter = RuntimeShader.fromResource('res://shaders/color.sksl', 'colorFilter');

// Audio with res:// support
const sound = Audio.load('res://sounds/click.wav');
sound.play();
```

### Embedding Resources

Use CMake to embed resources into the executable:

```cmake
mgfx_embed_resources(TARGET my_app
    BASE_DIR assets
    RESOURCES
        images/logo.png
        images/logo@2x.png
        shaders/effect.sksl
        sounds/click.wav
        fonts/Roboto.ttf
)
```

Embedded resources are loaded first, enabling single-file distribution while still allowing filesystem overrides during development.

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

## Post-Processing

MGFX includes a WebGPU-based post-processing pipeline that applies full-screen effects on top of Skia canvas output.

**Built-in effects:** vignette, pixelate, chromatic aberration, color grade, CRT simulation, film grain, bloom

### C++ API

```cpp
#include "mgfx_postprocess.h"
#include "mgfx_postprocess_effects.h"

// Create and attach pipeline
auto pipeline = mgfx::PostProcessPipeline::Create(
    window->device(), window->queue(),
    window->pixelWidth(), window->pixelHeight(),
    window->surfaceFormat()
);
window->setPostProcessPipeline(pipeline.get());

// Add effects
auto bloom = mgfx::createEffect("bloom");
bloom->setFloat("threshold", 0.7f);
bloom->setFloat("intensity", 1.5f);
pipeline->addEffect(std::move(bloom));
```

### JavaScript API

```javascript
postprocess.addEffect('bloom', { threshold: 0.6, intensity: 2.0, blurPasses: 4 });
postprocess.addEffect('crt', { scanlineIntensity: 0.3, curvature: 0.02 });
postprocess.setEffectParam('bloom', 'intensity', 1.5);
postprocess.setEffectEnabled('crt', false);
postprocess.removeEffect('bloom');
postprocess.enabled = false;  // Bypass all effects
```

See [docs/POST_PROCESSING.md](docs/POST_PROCESSING.md) for full documentation.

## Camera Capture

MGFX provides camera capture via SDL3, outputting frames to WebGPU textures for rendering with Skia or raw WebGPU.

**Requirements:**
- `MGFX_ENABLE_CAMERA=ON` (default)
- macOS: App must be bundled with `NSCameraUsageDescription` in Info.plist
- Not available on Emscripten

### C++ API

```cpp
#include "mgfx_camera.h"

// Enumerate available cameras
auto cameras = mgfx::Camera::enumerate();
for (const auto& cam : cameras) {
    printf("Camera: %s (id: %llu)\n", cam.name.c_str(), cam.id);
}

// Create and open camera
mgfx::Camera camera;
camera.open();  // Opens first available camera
// Or: camera.open(cameras[0].id);  // Open specific camera

// Check permission state
switch (camera.permissionState()) {
    case mgfx::Camera::PermissionState::Pending:
        // Waiting for user to grant permission
        break;
    case mgfx::Camera::PermissionState::Approved:
        // Camera access granted
        break;
    case mgfx::Camera::PermissionState::Denied:
        // Camera access denied
        break;
}

// In render loop: update texture and use it
if (camera.updateTexture(ctx.device(), ctx.queue())) {
    // Frame available - camera.texture() returns WGPUTexture
    // camera.textureView() returns WGPUTextureView
    // camera.width(), camera.height() return frame dimensions
}

// Cleanup
camera.close();
```

### Camera → Skia Integration

Convert camera texture to SkImage for Skia rendering:

```cpp
#include "include/gpu/graphite/BackendTexture.h"
#include "include/gpu/graphite/Image.h"
#include "include/gpu/graphite/dawn/DawnGraphiteTypes.h"

// After camera.updateTexture() succeeds:
auto backendTex = skgpu::graphite::BackendTextures::MakeDawn(camera.texture());
auto image = SkImages::WrapTexture(
    recorder->recorder(),
    backendTex,
    kBGRA_8888_SkColorType,
    kPremul_SkAlphaType,
    SkColorSpace::MakeSRGB()
);

// Draw to canvas
canvas->drawImage(image, x, y);
```

### JavaScript API

For JavaScript camera API, see the **mgfx-js** skill in `.claude/skills/mgfx-js/SKILL.md`.

### macOS Permissions

Camera access on macOS requires:

1. **App Bundle**: The executable must be in a `.app` bundle
2. **Info.plist**: Must contain `NSCameraUsageDescription`:

```xml
<key>NSCameraUsageDescription</key>
<string>This app requires camera access to display video.</string>
<key>NSCameraUseContinuityCameraDeviceType</key>
<true/>
```

3. **First Launch**: Launch from Finder to trigger permission dialog

The `camera_demo` and `js_canvas_demo` examples are automatically built as app bundles with camera permissions on macOS, if MGFX_ENABLE_CAMERA=ON

### Supported Pixel Formats

The camera module automatically converts these formats to BGRA for WebGPU:
- BGRA32, BGRX32 (direct copy)
- RGBA32, RGBX32 (channel swap)
- RGB24, BGR24 (add alpha)
- YUY2, UYVY (YUV 4:2:2)
- NV12 (YUV 4:2:0)

## macOS App Bundles

Certain macOS features (camera, microphone, location) require applications to be proper `.app` bundles with an `Info.plist` file. Raw executables cannot request these permissions.

**When bundling is required:**
- Camera access (`MGFX_ENABLE_CAMERA=ON`)
- Microphone access
- Any privacy-sensitive API

**CMake configuration:**

```cmake
if(APPLE AND MGFX_ENABLE_CAMERA)
    set_target_properties(my_app PROPERTIES
        MACOSX_BUNDLE TRUE
        MACOSX_BUNDLE_INFO_PLIST ${CMAKE_SOURCE_DIR}/Info.plist
    )
endif()
```

**Required Info.plist keys for camera:**

```xml
<key>NSCameraUsageDescription</key>
<string>This app requires camera access to display video.</string>
<key>NSCameraUseContinuityCameraDeviceType</key>
<true/>
```

The `js_canvas_demo` and `camera_demo` examples are automatically built as bundles when `MGFX_ENABLE_CAMERA=ON` on macOS.

See [docs/MACOS_APP_BUNDLES.md](docs/MACOS_APP_BUNDLES.md) for complete documentation including bundle structure, CMake integration, and troubleshooting.

## Build Options

- `MGFX_STATIC` - Static linking for plugin distribution (default: OFF)
- `MGFX_ENABLE_IMGUI` - Enable Dear ImGui integration (default: ON)
- `SKIA_USE_GRAPHITE` - Use Skia Graphite GPU backend with Dawn (default: ON)
- `MGFX_ENABLE_SVG` - Enable SVG support (default: ON)
- `MGFX_ENABLE_SKPARAGRAPH` - Enable SkParagraph rich text layout (default: ON)
- `MGFX_ENABLE_JS` - Enable JavaScript support via QuickJS (default: ON)
- `MGFX_ENABLE_CAMERA` - Enable camera capture via SDL3 (default: ON)
- `MGFX_ENABLE_SFX` - Enable simple sound effects via SDL3 audio (default: ON)
- `MGFX_ENABLE_AUDIO_CODECS` - Enable MP3/OGG audio decoding (default: OFF, requires dr_libs/stb)
- `MGFX_ENABLE_TRACING` - Enable Perfetto tracing for performance profiling (default: OFF)

## Performance Profiling (Perfetto)

MGFX includes optional Perfetto tracing for detailed performance analysis. When enabled, trace data can be captured to `.pftrace` files and viewed at https://ui.perfetto.dev

**Building with tracing:**

```bash
cmake --preset release -DMGFX_ENABLE_TRACING=ON
cmake --build --preset release
```

**Capturing a trace:**

```bash
# All examples support --trace flag
./build/release/skia_demo --trace /tmp/trace.pftrace -f 100

# View at https://ui.perfetto.dev (drag and drop the file)
# Navigate with WASD keys, zoom with mouse wheel
```

**Built-in trace categories:**

| Category | Description |
|----------|-------------|
| `mgfx.frame` | Frame timing and main loop |
| `mgfx.render` | Per-window rendering |
| `mgfx.events` | Event processing |
| `mgfx.gpu` | WebGPU/Dawn operations |
| `mgfx.skia` | Skia Graphite rendering |
| `mgfx.imgui` | ImGui overlay |
| `mgfx.updates` | Cross-thread update queue |

**Adding custom trace points:**

```cpp
#include "mgfx_trace.h"

void myFunction() {
    MGFX_TRACE_SCOPE("myapp.render", "myFunction");  // Measures scope duration
    // ... code ...
}

// Other macros:
MGFX_TRACE_INSTANT("category", "name");           // Point-in-time marker
MGFX_TRACE_COUNTER("category", "name", value);    // Track numeric value
```

**Example integration:**

```cpp
mgfx::ArgParser args("my_demo", "Demo");
if (!args.parse(argc, argv)) return args.help() ? 0 : 1;

args.startTracing();  // Start if --trace was specified
mgfx::Context ctx(config);
ctx.run(args.toRunOptions());
args.stopTracing();   // Save trace file
```

When `MGFX_ENABLE_TRACING=OFF` (default), all trace macros compile to nothing - zero overhead.

## Build Notes

- Treats all warnings as errors (`-Wall -Wextra -pedantic` or `/W4`)
- C++17 required (C++20 for Clay module)
- Skia and Dawn are fetched via CMake on first build (when SKIA_USE_GRAPHITE=ON)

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
| `args.positionalArgs()` | Non-flag arguments |
| `args.wasProvided("name")` | Check if arg was on command line |

**Convenience methods:**

| Method | Description |
|--------|-------------|
| `args.applyToConfig(config)` | Set config.width/height if provided |
| `args.toRunOptions()` | Convert to RunOptions for ctx.run() |
| `args.startTracing()` | Start Perfetto trace if --trace specified |
| `args.stopTracing()` | Stop trace and save file |
| `args.addWidgetArgs(...)` | Add widget screenshot args (opt-in) |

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
| `-h, --help` | Show help message |
| `-s, --screenshot <path>` | Output file (.jpg or .png) |
| `-q, --quality <1-100>` | JPEG quality (default 70) |
| `-f, --frames <n>` | Exit after N frames (use 2-3) |
| `-t, --trace <path>` | Perfetto trace output (.pftrace) |
| `-w, --width <w>` | Window width |
| `--height <h>` | Window height (no short flag to avoid `-h` conflict) |
| `--region <x,y,w,h>` | Screenshot rectangular region (all examples) |
| `-v, --video <path>` | Record video (.mp4, .webm) - requires ffmpeg |
| `--fps <n>` | Video frame rate (default: 60) |
| `--codec <codec>` | Video codec (e.g., libx264, libvpx-vp9) |
| `--bitrate <kbps>` | Video bitrate (0 = auto) |
| `--pix-fmt <fmt>` | Video pixel format (default: yuv420p) |

### Region Screenshots

The `--region` option works on **all examples** without any code changes:

```bash
# Capture a region of any example
./build/release/shader_demo -s /tmp/region.jpg --region 0,0,400,400 -f 2
./build/release/skia_demo -s /tmp/corner.jpg --region 100,100,300,300 -f 2
./build/release/offscreen3d_demo -s /tmp/logo.jpg --region 1250,0,350,200 -f 3
```

### HiDPI/Retina Displays

Region coordinates are in **physical pixels**, not logical window coordinates:

| Display | Window Size | Framebuffer Size | Scale |
|---------|-------------|------------------|-------|
| Standard | 800×600 | 800×600 | 1× |
| Retina | 800×600 | 1600×1200 | 2× |

To capture the right edge of an 800×600 window on Retina:
```bash
# Physical pixel coordinates (2× scale)
./build/release/offscreen3d_demo -s /tmp/right.jpg --region 1200,0,400,1200 -f 2
```

### Widget Screenshots

For widget applications, additional options enable widget-specific captures:

| Option | Description |
|--------|-------------|
| `--widget-tag <n>` | Screenshot widget with integer tag N |
| `--widget-name <name>` | Screenshot widget with name |
| `--list-widgets` | List all widgets with tags/names/bounds |

**Usage examples:**

```bash
# List available widgets (for agent discovery)
./build/release/widget_demo --list-widgets
# Output format: WIDGET:<tag>|<name>|<x>,<y>,<w>,<h>|<depth>

# Screenshot a specific widget by tag (auto-exits after capture)
./build/release/widget_demo -s /tmp/knob.jpg --widget-tag 42

# Screenshot a widget by name (auto-exits after capture)
./build/release/widget_demo -s /tmp/gain.jpg --widget-name "gain-knob"
```

Note: Widget screenshots with visual feedback auto-exit after capture - don't use `--frames`.

**For widget apps to support these features:**

```cpp
// Set up widget args with ArgParser
int widgetTag = -1;
std::string widgetName;
mgfx::ScreenshotRegion region;
bool listWidgets = false;

mgfx::ArgParser args("widget_demo", "Widget system demo");
args.addWidgetArgs(&widgetTag, &widgetName, &region, &listWidgets);
if (!args.parse(argc, argv)) return args.help() ? 0 : 1;

// After creating widgets, handle --list-widgets:
if (listWidgets) {
    mgfx::listWidgets(widgetContext.get());
    return 0;
}

// For widget screenshots, resolve widget bounds to region:
if (widgetTag >= 0 || !widgetName.empty()) {
    region = mgfx::getWidgetRegion(widgetContext.get(), widgetTag, widgetName);
}
screenshot.captureToFile(args.screenshot(), args.quality(), region);
```

**Widget naming for agentic use:**
```cpp
knob->setName("gain-knob");  // Enable lookup by name
knob->setTag(42);            // Enable lookup by integer tag
```

### Visual Feedback for Screenshots

When capturing widget or region screenshots, visual feedback shows users what the AI is capturing:

1. **Crosshairs phase** (~500ms): Red lines marking region bounds with pulsing corner markers
2. **Flash phase** (~150ms): Bright overlay on the region that fades out
3. **Capture**: Screenshot taken without overlay

**Integration in apps:**

```cpp
// Screenshot with visual feedback (enabled by default for regions)
Screenshot screenshot(ctx, window);

// Customize feedback settings
ScreenshotFeedback feedback;
feedback.crosshairDurationMs = 500;   // How long to show crosshairs
feedback.flashDurationMs = 150;       // Flash duration
feedback.crosshairColor = 0xFFFF0000; // Red (ARGB)
feedback.enabled = true;              // Set false to disable
screenshot.setFeedback(feedback);

// In your Skia render callback, draw the overlay:
window->setSkiaRenderCallback([&](SkCanvas* canvas) {
    // Your normal rendering...
    myWidget->draw(canvas);

    // Draw screenshot overlay on top (crosshairs/flash)
    screenshot.drawOverlay(canvas);

    // Update overlay animation state
    screenshot.updateOverlay();
});

// Trigger capture (animation starts automatically for regions)
screenshot.captureToFile(path, quality, region);
```

**Why this approach:**
- Captures exact GPU framebuffer content
- No window focus or timing issues
- Cross-platform (macOS, Windows, Linux)
- Small files with quality control
- Absolute path output for automation
- Widget discovery via `--list-widgets` for AI agents
- Visual feedback shows users what the AI is capturing

See `.claude/skills/mgfx-screenshot/SKILL.md` for detailed usage.

## Offline Video Recording

Record high-quality videos offline by capturing framebuffers and piping them to ffmpeg. Videos are recorded without ImGui overlays for clean output.

**Requirements:**
- `ffmpeg` must be installed and in PATH
- Use `--frames` to specify recording duration

**Basic usage:**

```bash
# Record 5 seconds at 60fps (300 frames)
./build/release/shader_demo --video /tmp/output.mp4 --frames 300

# Record at custom frame rate
./build/release/canvas_demo --video /tmp/anim.mp4 --fps 30 --frames 150

# Output includes VIDEO:/path/to/file.mp4 for parsing
# Parse with: grep "^VIDEO:" | sed 's/VIDEO://'
```

**CLI options for video recording:**

| Option | Description |
|--------|-------------|
| `-v, --video <path>` | Output video path (.mp4, .webm, .mkv) |
| `--fps <n>` | Frame rate (default: 60) |
| `--codec <codec>` | Video codec (e.g., libx264, libx265, libvpx-vp9) |
| `--bitrate <kbps>` | Video bitrate in kbps (0 = auto/CRF mode) |
| `--pix-fmt <fmt>` | Output pixel format (default: yuv420p) |

**Codec auto-detection:**

| Extension | Default Codec |
|-----------|---------------|
| `.mp4`, `.m4v`, `.mkv`, `.mov` | libx264 |
| `.webm` | libvpx-vp9 |

**Examples:**

```bash
# High quality H.264 video
./build/release/lygia_demo --video /tmp/demo.mp4 --frames 600

# WebM for web compatibility
./build/release/shader_demo --video /tmp/demo.webm --fps 30 --frames 300

# Custom codec and bitrate
./build/release/canvas_demo --video /tmp/demo.mp4 --codec libx265 --bitrate 5000 --frames 300

# Specific window size for video
./build/release/triangle_demo --video /tmp/demo.mp4 -w 1920 --height 1080 --frames 600
```

**Notes:**
- Videos are recorded at the window's framebuffer resolution (respects HiDPI/Retina)
- ImGui is automatically disabled during recording for clean output
- Recording stops when `--frames` count is reached or app exits
- Uses CRF 18 for H.264/H.265 quality (visually lossless) when bitrate is not specified
- ffmpeg stderr is suppressed in release builds (visible in debug builds)

### How Offline Rendering Works

Video recording uses **true offline rendering** - frames are rendered as fast as the GPU can produce them, not locked to the display's refresh rate.

**Architecture:**

```
┌─────────────────┐     ┌──────────────┐     ┌─────────────┐
│  GPU Renders    │────▶│  Framebuffer │────▶│   ffmpeg    │
│  (no vsync)     │     │   Capture    │     │   (stdin)   │
└─────────────────┘     └──────────────┘     └─────────────┘
         │                                          │
         │ as fast as possible                      │
         ▼                                          ▼
   Window::setSkipPresent(true)              Output .mp4/.webm
```

**Key mechanisms:**

1. **Vsync disabled** - `wgpuSurfacePresent()` is skipped during recording, so frames render without waiting for display refresh
2. **Deterministic capture** - Every frame is captured via `PostRenderCallback` before (skipped) present
3. **Direct pipe to ffmpeg** - Raw BGRA pixels are written to ffmpeg's stdin, no intermediate files

### Frame Rate and Timing

The `--fps` flag controls the **output video's playback rate**, not the rendering speed:

| What | Behavior |
|------|----------|
| **Rendering** | As fast as GPU allows (typically 80-200+ fps) |
| **Frame capture** | Every rendered frame is captured |
| **`--fps` flag** | Sets ffmpeg's input/output frame rate |
| **Video duration** | `frames ÷ fps` seconds |

**Calculating recording parameters:**

```bash
# For a 5-second video:
# At 60fps:  --frames 300  --fps 60   (5 seconds, standard)
# At 30fps:  --frames 150  --fps 30   (5 seconds, cinematic)
# At 120fps: --frames 600  --fps 120  (5 seconds, smooth)

# For a 10-second video at 60fps:
# --frames 600 --fps 60
```

### High Frame Rate Recording (120fps+)

Record at frame rates higher than your display's refresh rate:

```bash
# 120fps for smooth slow-motion or high-refresh displays
./build/release/js_canvas_demo scripts/kaleidoscope.js \
    --video /tmp/smooth.mp4 --fps 120 --frames 600

# 240fps for extreme slow-motion (plays back at 4x slow-mo on 60fps display)
./build/release/shader_demo \
    --video /tmp/slowmo.mp4 --fps 240 --frames 1200
```

**Performance example (Apple M1):**

| Frames | FPS | Duration | Render Time | Speed |
|--------|-----|----------|-------------|-------|
| 300 | 60 | 5s | ~4.8s | 1.04x realtime |
| 600 | 120 | 5s | ~7.0s | 0.71x realtime |
| 1200 | 240 | 5s | ~14s | 0.36x realtime |

### Resolution and HiDPI

Videos are recorded at the **framebuffer resolution**, which respects HiDPI/Retina scaling:

| Window Size | Display | Framebuffer | Video Resolution |
|-------------|---------|-------------|------------------|
| 800×600 | Standard | 800×600 | 800×600 |
| 800×600 | Retina 2× | 1600×1200 | 1600×1200 |
| 1920×1080 | Retina 2× | 3840×2160 | 3840×2160 (4K) |

**Control resolution explicitly:**

```bash
# Force specific window size (framebuffer will be 2x on Retina)
./build/release/shader_demo --video /tmp/hd.mp4 -w 1920 --height 1080 --frames 300

# For exact 1080p on Retina, use half the logical size
./build/release/shader_demo --video /tmp/1080p.mp4 -w 960 --height 540 --frames 300
```

### Codec and Quality Options

**H.264 (libx264)** - Best compatibility:
```bash
# Default quality (CRF 18, visually lossless)
--video output.mp4

# Lower quality, smaller file (CRF is inverse: higher = worse)
--video output.mp4 --bitrate 2000

# Highest quality
--video output.mp4 --bitrate 10000
```

**H.265/HEVC (libx265)** - Better compression, less compatible:
```bash
--video output.mp4 --codec libx265 --bitrate 3000
```

**VP9 (libvpx-vp9)** - Web/WebM format:
```bash
--video output.webm  # Auto-selects VP9
# or explicitly:
--video output.mkv --codec libvpx-vp9
```

### Integration with Animation Time

For time-based animations, the shader/script receives incrementing time values each frame. At 120fps, you get twice as many time samples as 60fps, resulting in smoother motion:

```javascript
// In JS canvas scripts, requestAnimationFrame is called each frame
// Time advances based on frame count, not wall-clock time
function draw(time) {
    // time increases each frame regardless of actual render speed
    const angle = time * 0.001;
    // ...
}
```

### Programmatic Video Recording

Use the `VideoRecorder` class directly for custom recording logic:

```cpp
#include "example_app.h"

mgfx::VideoRecorder recorder;
mgfx::VideoRecorder::Settings settings;
settings.outputPath = "/tmp/custom.mp4";
settings.width = 1920;
settings.height = 1080;
settings.fps = 60;
settings.codec = "libx264";

recorder.start(settings);

// In your render loop:
window->setPostRenderCallback([&](WGPUTexture texture, int w, int h) {
    // Capture and write frame...
    recorder.writeFrame(pixels, w, h, rowBytes);
});

// When done:
recorder.stop();
```

### Troubleshooting

**"Failed to start ffmpeg"**
- Ensure ffmpeg is installed: `which ffmpeg`
- Check it's in PATH: `ffmpeg -version`

**Video plays too fast/slow**
- The `--fps` flag must match your intended playback rate
- Duration = frames ÷ fps

**Choppy video**
- This shouldn't happen with offline rendering (every frame is captured)
- Check if ffmpeg is the bottleneck (try `--codec libx264 --preset ultrafast`)

**Large file sizes**
- Use `--bitrate` to limit bitrate: `--bitrate 2000` (2 Mbps)
- Try H.265: `--codec libx265` (50% smaller, same quality)

**Colors look wrong**
- Default pixel format `yuv420p` is most compatible
- For exact colors: `--pix-fmt yuv444p` (larger files, less compatible)
