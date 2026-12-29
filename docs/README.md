# MGFX Documentation {#mainpage}

A multi-window WebGPU graphics framework using SDL3 for window management, designed for plugins and standalone apps.

## Getting Started

### Quick Example

Save this as `main.cpp` alongside the [CMake project](../README.md#cmake-integration).

```cpp
#include <mgfx/mgfx.h>
#include <mgfx/mgfx_canvas.h>
#include "include/core/SkCanvas.h"

int main() {
    auto ctx = mgfx::Context::Create({.title = "Hello MGFX", .width = 800, .height = 600});
    if (!ctx) return 1;

    auto* window = ctx->windows().front();
    window->setSkiaRenderCallback([window](SkCanvas* skCanvas) {
        // Draw in logical coordinates on HiDPI displays
        skCanvas->scale(window->effectiveScale(), window->effectiveScale());
        mgfx::Canvas2D canvas(skCanvas);
        canvas.setFillStyle("#1a1a2e");
        canvas.fillRect(0, 0, window->width(), window->height());
        canvas.setFillStyle("#ffffff");
        canvas.setFont("bold 48px sans-serif");
        canvas.fillText("Hello, MGFX!", 60, 120);
    });
    window->setEventCallback([](const mgfx::Event&) { /* handle events */ });

    ctx->run();  // Blocking event loop
    return 0;
}
```

For WebGPU rendering, use `setRenderCallback()`, which passes a
`WGPURenderPassEncoder`. `createWindow()` opens more windows.

See [Gaussian splatting](gaussian-splat.md) for rendering 3DGS models in C++ or JavaScript.

### Plugin Integration

```cpp
#include <mgfx/mgfx.h>

// Pass an NSView on macOS or an HWND on Windows.
std::unique_ptr<mgfx::Context> attachEditor(void* parentView) {
    mgfx::Config config;
    config.nativeView = parentView;
    config.width = 800;
    config.height = 600;

    auto ctx = mgfx::Context::Create(config);
    if (!ctx) return nullptr;
    auto* window = ctx->windows().front();
    window->setRenderCallback([](WGPURenderPassEncoder) { /* render */ });
    ctx->start();
    return ctx;
}
```

For independent rendering and teardown, create one context per editor.
Keep the host's native event loop running and call each context's
`pollEvents()` regularly from a host UI timer. Editors sharing SDL can poll
in either order. Window events wait for the owning context's next poll.
Global events such as theme changes reach each context once. Windows in
one context share a render worker and redraw together.

On Apple platforms and Windows, embedded polling leaves native messages
for the host. Ship the matching SDL library built with MGFX when using
shared libraries on these platforms. On X11, SDL reads its own display
connection to receive input for the wrapped window.

To resize a surface from the host, pause its render worker with `stop()`,
update the view and call `Window::setSizePixels()`, then call `start()`.
When closing an editor, cancel its timer and stop and release the context
before releasing its parent view.

### Multiple macOS plugins in one host

With `MGFX_STATIC=ON`, two plugins can link the same MGFX archive. MGFX and
its bundled SDL register their private Cocoa classes on first use with a unique
name per loaded binary. Reopening an editor reuses that binary's classes.
Set `nativeView` before creating the context so SDL leaves the host's
application delegate and URL handlers alone.

Static macOS builds enable `SDL_COCOA_DYNAMIC_CLASSES` in the SDL embedding
fork. Building the archive requires Python 3.7 or newer. Plugins linking a
prebuilt XCFramework need no extra build step or custom prefix.
With `MGFX_BUILD_TESTS=ON`, run the embedding tests in a macOS desktop
session after building. The tests cover independent poll order, keyboard
focus across host windows, resizing, closing and reopening editors.
Static builds also load two plugin modules linked from the same archives.

```sh
ctest --test-dir <build> -R 'embedded_events|embedded_editors|objc_plugins' --output-on-failure
```

### Window lifetime

Create a context and its windows on the platform UI thread. The context owns
each window at a fixed address. A pointer returned by `createWindow()` or
`windowById()` is borrowed. `windows()` returns a snapshot by value. Iterators
belong to your copy, but destroying a window invalidates its pointer even in
an older snapshot. Call `windows()` again to see membership changes.

Use `mgfx::WindowRef` on the owner thread to keep a reference across frames.
It becomes null when teardown begins. For a close request from another thread,
save the window ID while the window is alive and call `ctx->requestWindowClose(id)`.
The context must outlive the request. A reference or lookup does not keep a
window alive across threads.

`Window::close()`, `Context::destroyWindow()` and native close requests all mark
a window closing immediately. Repeated requests are harmless. A native request
delivers one `WindowCloseRequested` event. Programmatic closure does not synthesize
an input event. A closing window skips subsequent render and event turns.
A window created during a render or broadcast joins the next traversal.
Closing a parent also closes its popup children, which are destroyed first.

`run()` and `runFrame()` retire closed windows after dispatch and rendering.
The standalone loop exits after the last window is removed. Recording ends
when its original target closes. In threaded hosts, call `pollEvents()` on the
owner thread to process closes. If callbacks are active, destruction waits for
a later pass. For synchronous plugin teardown, call `stop()` followed by
`flushPendingWindowDestruction()` on the owner thread. The host can create new
windows on the same context. Move a context only when stopped and outside
callbacks.

### Render scheduling and waveform loading

In threaded mode, `postUpdate()` wakes the render worker even when there are no
windows. Updates run before rendering. An update posted by a callback runs in
the next batch. Multiple invalidations before a frame coalesce. An invalidation
during a frame schedules another one. Call `stop()` on the host to join the
worker. Inside a render callback it requests a stop and returns.

Keep a `WaveformEditor` on the render thread or use it while rendering is
stopped. Its context must outlive it. A cache hit is synchronous. On a miss,
the decoder builds the cache in the background. The context delivers progress
and publishes the waveform before rendering. A progress value of 1 means the
data is available. Hosts driving `runFrame()` must keep pumping frames while
loading. In threaded hosts use `postUpdate()` for editor changes.

Unloading, replacing or destroying the editor discards queued results and
waits for the worker to finish its current decoder or file operation. Keep
these operations off the audio callback.

### Fullscreen FPS

Native examples using `ArgParser::applyToConfig` accept `--fullscreen`,
`--benchmark` and `--no-vsync`. The default FIFO mode follows display refresh.
For uncapped throughput, `--no-vsync` requests immediate presentation, which
can tear. MGFX warns and uses FIFO if the surface lacks immediate mode.
Applications can set `Config::fullscreen`, `Config::benchmark` and
`Config::vsync` directly.

Run a Release build in a visible window. Each window skips 30 successful
presents, then reports FPS over each block of 60 using a monotonic clock.
This measures successful present calls per second. The display may show fewer
frames. Keep the resolution and presentation mode the same across builds.

On macOS, fullscreen Skia windows on the main thread submit frames without
waiting for each Graphite pass to finish on the GPU. The CPU can record the
next frame while the GPU renders. MGFX still pauses during fullscreen Space
transitions and waits for GPU work before presenting around resizes.

```sh
python3 scripts/benchmark-fullscreen.py > fifo.csv
python3 scripts/benchmark-fullscreen.py --mode immediate \
    skia canvas paragraph shader lygia postprocess triangle > immediate.csv
python3 scripts/benchmark-fullscreen.py --build build/release --samples 3 skia canvas
```

By default the macOS script runs Skia, Canvas, Glass Widgets, Widget,
Widget Library, Offscreen 3D and a WebGPU triangle for comparison.
It allows extra frames for Space transitions, checks the mode and resolution
and reports total frames divided by elapsed time for the last five complete
blocks by default. Leave the demos in fullscreen until they exit.

```powershell
./build/release/canvas_demo.exe --fullscreen --benchmark --no-vsync --frames 330
./scripts/benchmark-fullscreen.ps1 -Samples 5 | Export-Csv results.csv -NoTypeInformation
```

The Windows script runs seven examples sequentially in FIFO and immediate
modes, reporting total measured frames divided by elapsed time. It checks
the requested mode and sample count. Use `-Examples skia,canvas -Modes fifo`
for a shorter run or `-Build` to select another build directory.

### Native regression tests

Configure a native Graphite build with `-DMGFX_BUILD_TESTS=ON`. The tests use
hidden SDL windows and require a working GPU adapter and window system.

```sh
cmake --build build/release --target window_lifecycle_test render_concurrency_test
ctest --test-dir build/release -R '^(window_lifecycle|render_concurrency)$' --output-on-failure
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
| @ref Optional | Optional modules (JavaScript and camera capture) |

## Topic Documentation

- [MIDI and Ableton Link](midi-and-link.md)
- [Spatial audio](spatial-audio.md)
- [Video playback](video.md)
- [JavaScript and TypeScript CLI](../tools/cli/README.md)

## Features

### Core Framework
- **Multi-window support** - Create and manage multiple windows with independent rendering
- **WebGPU rendering** - Modern GPU API with Dawn (via Skia Graphite)
- **Run modes** - `run()` blocks in standalone apps. In plugins, `start()` returns immediately and the host's `stop()` waits for the render thread to finish.
- **Cross-thread updates** - `postUpdate()` takes a lock and may allocate. Use a preallocated single-producer, single-consumer sender for real-time audio.

### 2D Graphics (Skia Graphite)
- **Canvas2D API** - Paths, images, text, clipping, transforms, shadows and compositing
- **Path2D** - Reusable path objects with SVG path data string support
- **Gradients & Patterns** - Linear/radial gradients and image patterns
- **Runtime shaders** - SkSL shaders, color filters and blenders with uniforms
- **SVG** - Load vector graphics with `SVGDocument` and draw them with `drawSVG()`
- **Rich text** - Styled paragraphs, bidirectional layout, custom fonts and hit testing
- **Resources** - Load and cache images, fonts and shaders with `res://` paths, including HiDPI images and embedded assets

### Widget System
- **Base Widget class** - Focus and animation
- **Container layouts** - FlexRow, FlexColumn, Manual positioning
- **Control widgets** - Knobs, sliders, switches, meters, text input
- **Vector, Bitmap, SVG controls** - Multiple rendering approaches
- **Dear ImGui** - Optional per-window contexts with automatic input routing and HiDPI font scaling

### JavaScript and TypeScript
- **Scripting** - QuickJS, ES modules, Canvas2D, WebGPU, input events and live reload
- **Libraries** - Run p5.js sketches with `mgfx run --p5 sketch.js` or use Three.js and TypeGPU with WebGPU
- **Packaging** - Build native executables, portable bundles and screen savers with the [CLI](../tools/cli/README.md#package)

### Event System
- **Unified Event type** - Consistent handling across all input types
- **Input devices** - Mouse, keyboard, touch, pen/tablet, gamepad
- **Motion sensors** - Acceleration, rotation rate and tilt of a MacBook, phone or tablet (`mgfx_motion.h`, or `devicemotion` in scripts)
- **Window events** - Resize, focus, close, display scale changes

### Native Integration
- **File dialogs** - Open/save files, select directories
- **Message boxes** - System alert dialogs
- **Color picker** - Native color chooser
- **Popup menus** - Native context menus
- **Clipboard and drag and drop** - Exchange text and files with other apps

## Building

The [Makefile](../Makefile) uses Ninja and automatically uses ccache when
available. On macOS, install both with `brew install ninja ccache`. The
presets require CMake 3.25+, Ninja and ccache. The manual build needs no ccache.
To build directly with CMake, choose one of the following approaches.

```bash
# With CMake Presets (recommended)
cmake --preset release
cmake --build --preset release

# Manual
cmake -B build/manual-ninja -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build/manual-ninja
```

When [linking the mgfx target](../README.md#cmake-integration), use
`#include <mgfx/mgfx.h>` or a specific header such as
`#include <mgfx/mgfx_canvas.h>`. The target also supports short includes
such as `#include "mgfx_canvas.h"`.

For manual builds, replace the old `src/` include path with `include/`.
Add `include/mgfx/` as well if your code uses short includes. Installed
headers have the same layout under the configured install include directory.
Optional headers depend on the enabled features.

## Build Options

| Option | Default | Description |
|--------|---------|-------------|
| `MGFX_BUILD_CLI` | OFF | Build the [JavaScript CLI](../tools/cli/README.md) with static linking. |
| `MGFX_BUILD_SCREENSAVER` | OFF | Build the [macOS and Windows screen saver template](../tools/cli/screensaver/README.md) with static linking, JavaScript and Graphite. |
| `MGFX_STATIC` | OFF | Link MGFX statically. See the [Windows runtime requirements](#distributing-a-windows-app) below. |
| `MGFX_ENABLE_IMGUI` | ON | Enable Dear ImGui integration |
| `MGFX_ENABLE_JS` | ON | Enable JavaScript scripting via QuickJS |
| `MGFX_ENABLE_WEBGL` | OFF | Enable experimental WebGL for scripts via ANGLE (macOS, Windows and Linux) |
| `MGFX_ENABLE_VIDEO` | OFF | [Movie playback](video.md) on macOS, iOS, Windows and Linux: AVFoundation on Apple, libmpv elsewhere (`make release VIDEO=1`). |
| `MGFX_ENABLE_CAMERA` | OFF | Enable SDL3 camera capture with `make release CAMERA=1`. Web Make targets enable it automatically. |
| `MGFX_ENABLE_MIDI` | OFF | Enable [MIDI device input and output](midi-and-link.md#midi-for-standalone-apps-and-plugins) via libremidi (`make release MIDI=1`). |
| `MGFX_ENABLE_LINK` | OFF | Enable [Ableton Link](midi-and-link.md#shared-beat-clock-and-ableton-link) for tempo, phase and optional start/stop sync (`make release ABLETON_LINK=1`). |
| `MGFX_ENABLE_WEBVIEW` | ON | Embed WKWebView on macOS, WebView2 on Windows or WebKitGTK on Linux |

### Windows WebView

CMake fetches the Microsoft WebView2 SDK from NuGet and links the loader
statically. Machines running a WebView need the Microsoft Edge WebView2
Runtime, including for static builds. Set `MGFX_ENABLE_WEBVIEW=OFF` to skip
the SDK and backend.

Open, use and close the view on the window's UI thread (COM STA). Keep the
event loop running. On Windows, `open()` starts initialization and the ready
callback fires asynchronously after the JavaScript bridge is installed.
Set the callback before opening the view. Close it before destroying its HWND.

Relative `webRoot` directories resolve beside the executable. With a web root,
`loadFile("index.html")` and `loadURL("mgfx://index.html")` use a local
WebView2 folder mapping. The navigation callback sees the configured scheme,
while the page sees `https://mgfx.local/index.html`. Use relative links inside
the page. Inline HTML can appear as a `data:text/html` URL in the navigation
callback. Restrict navigation to trusted pages when exposing native handlers.

Build and run the hidden integration test from the project root on Windows.

```powershell
cmake --build build/release --target webview_test
.\build\release\webview_test.exe
```

## Distributing a Windows App

A static app can ship as a single executable if all its assets and
non-system dependencies are embedded or linked in. Check each enabled
feature before distributing the app.

The default build is shared: it produces `mgfx.dll` and `SDL3.dll`, and copies
them next to each example. For distribution, configure with `MGFX_STATIC=ON`:

```bash
make release STATIC=1      # build/release-static/
build.bat release          # build\release\ (build.bat always builds static)

# or by hand
cmake -B build/release-static -G Ninja -DCMAKE_BUILD_TYPE=Release -DMGFX_STATIC=ON
cmake --build build/release-static
```

This links SDL3, mgfx, Skia and Dawn into the executable. The MSVC runtime is
static by default (`/MT`), so users don't need the Visual C++ Redistributable.
`dumpbin /dependents` on a static `triangle_demo.exe` lists only system DLLs
(`KERNEL32`, `USER32`, `GDI32`, `ole32`, `SHELL32`, `SETUPAPI` and so on).
Dawn loads Direct3D 12 at run time from the system as well.

The default [Windows CLI](../tools/cli/README.md) embeds ICU data and loads the
embedded ANGLE DLLs on first WebGL use. The Windows CI package also
embeds libmpv and its Vulkan loader. For other Windows apps, check the
following files when preparing the distribution.

| File | When | Why |
|------|------|-----|
| `libEGL.dll` and `libGLESv2.dll` | Scripts with `MGFX_ENABLE_WEBGL=ON` | The Windows ANGLE backend is distributed as DLLs even with static MGFX. |
| `icudtl.dat` (~10 MB) | The app uses `Paragraph`, Markdown, or Canvas `fillText` (C++ or scripts), all of which go through SkParagraph | Skia's ICU text support reads it from the exe's folder. Without it, SkParagraph stops with `fatal error: "check(fUnicode)"`. The build copies it into the build folder. |
| `libmpv-2.dll` | [Video playback](video.md) linked to shared libmpv | Include the runtime matching the import library. |
| `v8.dll` | Shared V8 with `MGFX_ENABLE_JS_V8=ON` | The static `v8_monolith.lib` build and default QuickJS need no engine DLL. |
| Assets the app loads from disk | Scripts, images, fonts not embedded | Embed them as `res://` resources (`mgfx_embed_resources`) to keep them out of the folder. |

An app that draws text only with `SkFont`/`drawString`, and doesn't use
SkParagraph, needs no `icudtl.dat`. To leave SkParagraph out of the build
entirely, set `MGFX_ENABLE_SKPARAGRAPH=OFF` and `MGFX_ENABLE_MARKDOWN=OFF`.

To check a build, run `dumpbin /nologo /dependents app.exe` from a
Developer Command Prompt. Copy the executable and the files required by
its enabled features to an empty folder and exercise each feature there.

## Generating API documentation

Run `cd docs && doxygen Doxyfile` from the repository root.
Doxygen writes HTML under `docs/html` and replaces
`docs/doxygen_warnings.txt` with diagnostics for that run.
The checked-in historical log refers to the former source layout.

## License

MGFX is licensed under the GNU Affero General Public License, version 3
(AGPL-3.0). Third-party code and assets keep their own licenses.
The notices for spatial audio are in [NOTICE.txt](../NOTICE.txt).
