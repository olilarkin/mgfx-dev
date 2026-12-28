# AGENTS.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Build Commands

```bash
# Initialize dependencies as described in README.md before building.
# Using Makefile (recommended - includes FetchContent caching)
make screensaver # Build the macOS or Windows JavaScript screen saver in build/screensaver
make release    # Configure and build release
make debug      # Configure and build debug (build debug builds when trying to debug crashes)
make xcframework # Build and check build/MGFX.xcframework for macOS, iOS and visionOS (XCFRAMEWORK_ARGS=--macos-only|--arm64|--zip|...)

# Using CMake Presets
cmake --preset release        # Configure release build
cmake --build --preset release # Build

# Manual configuration (from project root)
cmake -B build/manual-ninja -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build/manual-ninja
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

The version 6 presets require CMake 3.25+, Ninja and ccache.

```bash
# Run examples (path varies by preset, e.g., build/release/, build/minsizerel/)
./build/release/gaussian_splat_demo  # Orbit a procedural knot or load a 3DGS PLY or .splat file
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
# On macOS after make release CAMERA=1
./build/release/camera_demo.app/Contents/MacOS/camera_demo
./build/release/js_canvas_demo.app/Contents/MacOS/js_canvas_demo
# On other desktop platforms use the unbundled camera_demo and js_canvas_demo
./build/release/chladni_demo       # Chladni plate: GPU modal synthesis + sand simulation
./build/release/honey_demo         # WebGPU fluid simulation with a draggable honey dipper
./build/release/aether_demo        # Aether: 2M-particle choreography in ten scenes with a synthesized score
./build/release/postprocess_demo   # Post-processing effects demo
./build/release/gamepad_demo       # Game controllers: input, rumble, light bar, touchpad, motion (--virtual: no hardware needed)
./build/release/infinite_demo      # Penrose triangle and Shepard tones
./build/release/rotor_demo         # Percussion-driven mechanical sculpture
./build/release/signal_demo        # Four audiovisual studies (keys 1–4)
./build/release/vortex_demo        # Stereo-driven optical spirals
./build/cli/mgfx run examples/js_canvas/scripts/av_sync.js  # LabSound audio clock
./build/cli/mgfx run examples/js_canvas/scripts/spatial_audio.js  # Binaural sound in a room (headphones)
./examples/prism/export.ps1 -SkipFilm  # Package Prism on Windows (see examples/prism/README.md)
```

## Architecture

MGFX is a multi-window WebGPU graphics framework using SDL3 for window management, designed for plugins and standalone apps.

**Key Classes:**
- `mgfx::Context` - Owns WebGPU instance/adapter/device, manages multiple windows
- `mgfx::Window` - Individual window with its own surface, callbacks, optional ImGui
- `mgfx::dialogs::DialogContext` - Native dialogs attached to a parent window
- `mgfx::ResourceManager` - Unified resource loading with virtual paths and caching
- `mgfx::RuntimeShader` - Compiles and manages SkSL runtime shaders
- `mgfx::Canvas2D` - HTML5-like 2D drawing API
- `mgfx::Paragraph` - Rich text layout and rendering
- `mgfx::Camera` - Camera capture with WebGPU texture output
- `mgfx::PostProcessPipeline` - Chainable post-processing effects

**Use Existing Abstractions:**

When adding features, check for existing MGFX modules first:

| Need | Use |
|------|-----|
| File/folder dialogs | `mgfx::dialogs` |
| 2D graphics | `mgfx::Canvas2D` |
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
| Game controllers | `mgfx::gamepads` (`mgfx_gamepad.h`), `GamepadTracker` |
| Tilt and motion of the device | `mgfx::motion` (`mgfx_motion.h`) |

**Run Modes:**
- `run()` - Blocking event loop for standalone apps (main thread, required on macOS)
- `start()` returns immediately. In embedded mode, the host calls `pollEvents()` on the UI thread and `stop()` to join the render worker.
- **Cross-thread updates** - `postUpdate()` takes a lock and may allocate. Use a preallocated single-producer, single-consumer sender for real-time audio.

**Dependencies (git submodules in `modules/`):**
- SDL (`modules/SDL`) - SDL3 window/event handling
- sdl3webgpu - Bridge between SDL3 windows and WebGPU surfaces
- imgui - Optional Dear ImGui integration
- glm - OpenGL Mathematics library for 3D examples
- lygia - LYGIA shader library
- choc - CHOC library (file watching)
- jsengine (`modules/jsengine`) - JavaScript engine abstraction
- QuickJS (`modules/jsengine/third_party/quickjs-ng`) - Default engine, initialized recursively
- Skia - 2D graphics with Graphite GPU backend and bundled Dawn (fetched via CMake)

## Multi-Window API

```cpp
#include <mgfx/mgfx.h>

int main() {
    auto ctx = mgfx::Context::Create();
    if (!ctx) return 1;
    auto* win1 = ctx->createWindow({.title = "Main", .width = 800, .height = 600});
    auto* win2 = ctx->createWindow({.title = "Secondary", .width = 400, .height = 300});
    if (!win1 || !win2) return 1;
    win1->setRenderCallback([](WGPURenderPassEncoder) { /* render */ });
    win1->setEventCallback([](const mgfx::Event&) { /* handle */ });
    ctx->run();
}
```

For JavaScript scripting documentation, see the **mgfx-js** skill.

## Build Options

- `MGFX_STATIC` - Link MGFX statically (default OFF). See [Windows runtime and asset requirements](docs/README.md#distributing-a-windows-app).
- `MGFX_ENABLE_IMGUI` - Enable Dear ImGui integration (default: ON)
- `MGFX_ENABLE_SVG` - Enable SVG support (default: ON)
- `MGFX_ENABLE_SKPARAGRAPH` - Enable SkParagraph rich text layout (default: ON)
- `MGFX_ENABLE_JS` - Enable JavaScript support via QuickJS (default: ON)
- `MGFX_ENABLE_WEBGL` - Enable experimental WebGL for scripts (Three.js `WebGLRenderer`, p5.js `WEBGL`) via ANGLE on macOS, Windows and Linux (default: OFF, or `make release WEBGL=1`). macOS and Linux build ANGLE from source (`cmake/FetchANGLE.cmake`); see `examples/three_js/README.md`
- `MGFX_ENABLE_CAMERA` - Enable SDL3 camera capture with `make release CAMERA=1`. Native builds default to OFF. Web Make targets enable it automatically.
- `MGFX_ENABLE_SFX` - Enable simple sound effects via SDL3 audio (default: ON)
- `MGFX_ENABLE_TRACING` - Enable Perfetto tracing for performance profiling (default: OFF)
- `MGFX_ENABLE_WEBVIEW` - Enable WebView support (WKWebView on macOS; WebKitGTK on Linux when `webkit2gtk-4.1` is installed, rendered offscreen and drawn by MGFX) (default: ON)

## Build Notes

- Treats all warnings as errors (`-Wall -Wextra -pedantic` or `/W4`)
- C++20 required
- Skia and Dawn are fetched via CMake on first build

## Changelog

Add changes that users of the library or the CLI would notice to `CHANGELOG.md`, under `## Unreleased`. `scripts/publish-release.py` turns that section into the notes of the next public release, so leave out examples, CI and anything private.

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
# ../mgfx-cache/mac/   - macOS native builds (debug, release)
# ../mgfx-cache/win/   - Windows native builds (debug, release)
# ../mgfx-cache/linux/ - Linux native builds (debug, release)
# ../mgfx-cache/web/   - Emscripten builds (web-*)
# ../mgfx-cache/ios/   - iOS builds (ios-release, ios-simulator-release)

# First build downloads dependencies
make release

# Subsequent builds reuse the cache
make debug
make ios-release
```

Platform separation is required because Skia binaries differ per platform.

## Web Builds (Emscripten)

MGFX runs in the browser on Skia Graphite over the browser's WebGPU (skia-builder's `graphite` wasm variant, with emdawnwebgpu in place of Dawn).

```bash
make web-runtime   # build/web-lib-release/web/: mgfx.js + mgfx.wasm, a host page and a demo project
make web-serve     # the same, then serve it at http://127.0.0.1:8000
make web-release   # the example apps as well (build/web-release/*.html, with an index.html)
make web-serve-examples  # the same, then serve them at http://127.0.0.1:8000
```

- **Serving**: the serve targets use `tools/wasm/serve.py`, which is `python3 -m http.server` plus `Cache-Control: no-cache`. Without that header a browser goes on using its own copy of a file for a while (the older the file, the longer), and a reload after a rebuild shows the old runtime or an old script. `tools/wasm/index.html` also fetches the project's files with `cache: 'no-cache'`, for other servers.
- **Emscripten version**: the Skia archives only link with the Emscripten release they were built with (`wasm-graphite/metadata.json` in the archive; `cmake/FetchSkia.cmake` checks it). The make targets keep that release in `../mgfx-cache/web/emsdk` (`WEB_EMSCRIPTEN_VERSION` in the Makefile) and do not use the `emcc` on `PATH`.
- **Browser runtime** (`tools/wasm/mgfx_web.cpp`, target `mgfx_web`): an Embind module, `MgfxModule()`, that runs the scripts `js_canvas_demo` runs, on a `<canvas>`. Its API: `init(width, height, canvasSelector)`, `run()`/`stop()`, `writeFile(path, data)`/`removeFile(path)` for the project's files, `loadModule(path)`, `loadScript(code, filename)`, `reload()`, `resize(width, height)`, `setErrorCallback(fn)`, `setWindowSizeCallback(fn)`, `shutdown()`. `tools/wasm/index.html` is a minimal host for it. Key events are taken from the canvas while it has the focus, so the page around it keeps its keyboard.
- **Scripts that size their window** (`window.width = ...`): the canvas's drawing buffer takes that size, so the page has to give the canvas a box of the same shape or the drawing is stretched. The runtime tells its page through `setWindowSizeCallback` (see `tools/wasm/index.html`); the example pages do it in `cmake/shell.html`.
- **No Asyncify**: `tools/wasm/mgfx_pre.js` has the GPU adapter and device ready before the module runs, and the host drives the frames (`Context::runFrame()`). The example apps, which block in `Context::run()`, are linked with `-sJSPI` instead and need a browser that has it.
- **Example pages**: `configure_emscripten_target(<target>)` gives an example a page and lists it in the index. The examples for native-only features (webviews, popup and transparent windows) have none. A page cannot read the server's folders, so files an example reads at run time are packaged with `mgfx_web_embed(<target> <file or folder> <path in the module>)`.
- **Waiting inside a frame**: a JSPI build can block on a GPU future (`wgpuInstanceWaitAny` with a timeout), but the browser takes the frame's canvas texture back during any wait. Do such work before the frame, in a `Context::postUpdate()` callback (see `examples/chladni/main.cpp`), not in a render callback.
- **Stack**: web builds link with a 1 MB stack (`-sSTACK_SIZE`). Emscripten's 64 KB default is overrun by examples written for the native platforms, and an optimized build then corrupts static data silently.
- **Not on the web**: `--screenshot`, `--video` and frame capture (they wait for the GPU), system fonts (the default fonts are embedded, see `MGFX_WEB_FONTS`; scripts can register their own), colour emoji, native dialogs and webviews.
- **Symbols and emoji**: text layout (`Paragraph`, and so `fillText` in scripts) takes a character that the font in use lacks from two more sets of embedded fonts. `MGFX_WEB_FALLBACK_FONTS` is `tools/wasm/fonts/DejaVuSans-Symbols.ttf`, the symbol blocks of DejaVu Sans (arrows, shapes, box drawing, dingbats, mathematical operators; 252 KB), made by `tools/wasm/fonts/make_symbol_font.py`. `MGFX_WEB_EMOJI_FONTS` is Noto Emoji (880 KB), which draws emoji in the text's colour; there are no colour emoji. A character that is an emoji by default comes from the emoji font; one that is a symbol by default (`▶ ❤ ☀ ⚠`) comes from the symbol font if it has it, even where the text asks for the emoji form with U+FE0F, which a font manager is not shown. Either variable can be set to nothing to leave its font out. Text drawn with a single `SkFont` (`drawString`, `strokeText`) has no fallback, on any platform.
- **Game controllers**: SDL's browser backend reads the Gamepad API (standard mapping, rumble through `vibrationActuator`). A browser only shows a controller once one of its buttons is pressed with the page open. Example pages take command-line arguments from the address: `gamepad_demo.html?arg=--virtual`.
- **Web Audio**: scripts get the same classes as in LabSound builds (`src/js/mgfx_js_webaudio_api.h`), over the browser's own `AudioContext` (`src/js/mgfx_js_webaudio_web.cpp`). It stays silent until the user clicks or presses a key. `ResonanceAudio` runs the same renderer as native (LabSound's `ResonanceScene`) in an AudioWorklet, from a module of its own: `resonance_audio.wasm` (`tools/wasm/resonance_audio.cpp`, `cmake/ResonanceAudioWeb.cmake`; no generated JavaScript, needs WebAssembly SIMD). It and the filters of the larger profiles, `resonance_ambient.bin` and `resonance_reverberant.bin`, are fetched from beside `mgfx.js` when a script creates a scene, so deploy them with it, and `resonance_audio.NOTICE.txt` (a copy of `NOTICE.txt`: their licenses require it). A page with everything inside passes them in `Module.mgfxFiles`.
- **Pages from the CLI**: `make cli WEB=1` embeds the runtime and `tools/wasm/page.html` in `mgfx`, for `mgfx compile sketch.ts -o sketch.html` (see `tools/cli/README.md`).
- **Camera**: the web make targets configure with `-DMGFX_ENABLE_CAMERA=ON` (`WEB_CMAKE_ARGS` in the Makefile), which gives `camera_demo` and `CameraCapture` in scripts. It goes through SDL's browser backend: the browser asks for permission, there is one device ("Web browser's camera"), and each frame is copied out of a hidden 2D canvas before the upload.
- Everything is compiled with `-fwasm-exceptions -sSUPPORT_LONGJMP=wasm`, like the Skia archive.

## Game Controllers

`mgfx_gamepad.h`, on every backend (XInput/WGI/raw input, GameController/IOKit on macOS and iOS, evdev on Linux, the Gamepad API on the web):

```cpp
// Poll, from any thread (e.g. a render callback)
for (auto id : mgfx::gamepads::connected()) {
    auto pad = mgfx::gamepads::state(id);          // buttons[], axes[] (sticks -1..1, triggers 0..1)
    auto move = pad.leftStick(0.15f);              // radial dead zone
    if (pad.button(mgfx::GamepadButton::South)) mgfx::gamepads::rumble(id, 0.5f, 0.5f, 100);
}
// Edges: mgfx::GamepadTracker t; t.update() once per frame; t.pressed(id, GamepadButton::East)
```

- A Context opens controllers as they connect; `Gamepad*`/`Joystick*` events go to every window and the global callback. Support starts after the first frame is on screen (`gamepads::available()`).
- Also: `info()` (name, type, vendor/product, battery, capabilities), `setLED()`, `setPlayerIndex()`, `rumbleTriggers()`, touchpad, gyro/accelerometer (`setSensorEnabled()`/`sensorData()`), SDL_GameControllerDB mappings (`addMappings()`), button labels per controller (`buttonDisplayName()`).
- Input only arrives while an app window has focus, unless `ContextOptions::gamepadBackgroundInput` / `Context::setGamepadBackgroundInput(true)`; headless (hidden-window) contexts get it regardless.
- Plugin mode leaves controllers off unless `ContextOptions{.pluginMode = true, .enableGamepads = true}`.
- Testing without hardware: `gamepads::attachVirtualGamepad()`, `setVirtualButton/Axis/Touch()`, `sendVirtualSensor()`, `virtualOutput()` (rumble/LED it was asked for).
- ImGui gamepad navigation: `Config::imguiGamepadNavigation`.
- JavaScript: `navigator.getGamepads()` and `gamepadconnected`/`gamepaddisconnected` as in browsers (see the **mgfx-js** skill).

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

    auto ctx = mgfx::Context::Create(config);
    if (!ctx) return 1;
    // ... set up callbacks ...
    ctx->run(args.toRunOptions());  // Handles --frames, --screenshot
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
| `args.toRunOptions()` | Convert to RunOptions for `ctx->run()` |
| `args.startTracing()` | Start Perfetto trace if --trace specified |
| `args.stopTracing()` | Stop trace and save file |

For screenshots from scripts and C++ code, see the **mgfx-screenshot** skill.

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
| [**mgfx-compress**](.claude/skills/mgfx-compress/SKILL.md) | Compress standalone Windows executables with UPX, package MGFX releases, compare Brotli, ZIP and 7z |
| **mgfx-js** | JavaScript canvas scripting, multi-window JS API, camera from JS |
| **mgfx-screenshot** | Screenshots, region capture, `FrameCapture` API |
| **mgfx-video** | Offline video recording, ffmpeg integration, Retina scaling, codec options |
| **mgfx-trace** | Performance profiling with Perfetto, trace capture |
| **mgfx-resources** | Resource loading (`res://`), embedding assets, audio/image loading |
| **mgfx-camera** | Camera capture, webcam integration, Skia texture conversion |
| **mgfx-shaders** | SkSL runtime shaders, uniforms, shader types |
| **mgfx-postprocess** | Post-processing effects (bloom, vignette, CRT, etc.) |
| **mgfx-macos** | macOS app bundles, Info.plist, camera/microphone permissions |
| **mgfx-plugins** | Plugin mode, embedding in host apps, NSView/HWND attachment |
| **mgfx-webview** | WebView embedding, SubView positioning, JS↔C++ communication, transparency |
