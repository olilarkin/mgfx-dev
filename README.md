# MGFX

A multi-window WebGPU graphics framework using SDL3 for window management, designed for plugins and standalone apps.

[Run the web examples](https://olilarkin.github.io/mgfx/) in a browser with WebGPU and JSPI.

## JavaScript CLI

The [MGFX CLI](cli/README.md) runs JavaScript programs and packages them as native
executables or portable project bundles. It is an opt-in desktop build.

```sh
make cli
build/cli/mgfx capabilities --json
build/cli/mgfx init my-sketch
build/cli/mgfx run my-sketch/sketch.js --watch
build/cli/mgfx run my-sketch/sketch.js --backend raster --screenshot preview.png
build/cli/mgfx compile my-sketch/sketch.js -o my-sketch/app
```

The [raster backend](cli/README.md#render-canvas2d-without-a-display) renders
Canvas2D sketches and replays input without a display or GPU.
For automation, [query the build and collect diagnostics](cli/README.md#automation)
with `mgfx capabilities --json` and `--diagnostics=json` on `run` or `compile`.

For editor completion and type checking, run `mgfx types > mgfx.d.ts` or include
[the runtime declarations](types/mgfx.d.ts) directly. `mgfx init my-sketch --ts`
starts a TypeScript project. See the
[TypeScript setup](cli/README.md#typescript-and-javascript-editors).

## Skills for coding agents

This repository has [agent skills](.claude/skills) in two plugins: `mgfx-cli`, for
writing sketches with the `mgfx` executable, and `mgfx-framework`, for building C++
apps and plugins. Install either or both.

In Claude Code:

```
/plugin marketplace add iPlug3/mgfx
/plugin install mgfx-cli@mgfx
/plugin install mgfx-framework@mgfx
```

In Codex:

```sh
codex plugin marketplace add iPlug3/mgfx
codex plugin add mgfx-cli@mgfx
codex plugin add mgfx-framework@mgfx
```

In Cursor, Gemini CLI and other agents, with the
[skills](https://github.com/vercel-labs/skills) installer (requires Node.js):

```sh
npx skills add iPlug3/mgfx                    # choose skills and agents
npx skills add iPlug3/mgfx --skill mgfx-cli   # only the CLI skill
```

Agents working in a checkout of this repository need no installation: Claude Code reads
`.claude/skills`, and others read `.agents/skills`, a symbolic link to it. On Windows,
Git only creates the link if `core.symlinks` is on.

## macOS, Windows and Linux screen savers

Run `mgfx compile cli/screensaver/sketch/main.js --screensaver -o Ribbons`
to create a [standalone screen saver](cli/README.md#screen-savers).
The CLI writes `Ribbons.saver` on macOS, `Ribbons.scr` on Windows and a
`Ribbons` executable for XScreenSaver or a Wayland idle daemon on Linux.

Run `make screensaver` to build `MGFX Sketch.saver` on macOS or
a self-contained `MGFX Sketch.scr` on Windows in `build/screensaver/`. Edit
[sketch/main.js](cli/screensaver/sketch/main.js) and run
`cmake --build build/screensaver --target screensaver` to repackage it.
The [screen saver template](cli/screensaver/README.md) covers installation,
TypeScript, rendering modes and testing without changing system settings.

## Feature Overview

### Core Framework
- **Multi-window support** - Create and manage multiple windows with independent rendering and event handling
- **WebGPU rendering** - Modern GPU API with Dawn (via Skia Graphite)
- **Dual run modes** - Blocking `run()` for standalone apps; non-blocking `start()`/`stop()` for plugins
- **Thread-safe updates** - `postUpdate()` queue for safe cross-thread communication (e.g., audio→UI)
- **HiDPI/Retina support** - Automatic display scale detection and pixel-perfect rendering

### 2D Graphics (Skia Graphite)
- **Canvas2D API** - HTML5 Canvas-compatible 2D rendering context
  - Path drawing (lines, curves, arcs, beziers, rounded rects)
  - Fill and stroke with colors, gradients, and patterns
  - Text rendering with CSS font syntax
  - Image drawing with source/destination rectangles
  - Compositing operations (source-over, multiply, screen, etc.)
  - Clipping and transformations
  - Shadow effects
- **Path2D** - Reusable path objects with SVG path data string support
- **Gradients & Patterns** - Linear/radial gradients and image patterns with transforms
- **Pixel manipulation** - ImageData for direct pixel access (getImageData/putImageData)

### Runtime Shaders (SkSL)
- **GPU shaders** - Custom effects via SkSL (Skia Shading Language)
- **Three shader types**:
  - Shader: `vec4 main(vec2 fragCoord)` - Full-screen procedural effects
  - ColorFilter: `vec4 main(vec4 inColor)` - Color adjustments and post-processing
  - Blender: `vec4 main(vec4 src, vec4 dst)` - Custom blend modes
- **Uniform support** - Float, int, vectors (2/3/4), matrices, and arrays
- **File loading** - Load `.sksl` files at runtime

### SVG Support
- **SVGDocument** - Load and render vector graphics
- **Responsive sizing** - Container size for relative dimensions
- **Canvas2D integration** - Draw SVGs directly via `drawSVG()`

### Rich Text (Skia skparagraph)
- **ParagraphBuilder** - Styled multi-line text layout
- **Text styles** - Font family, size, color, bold, italic, decorations
- **Paragraph styles** - Alignment (left/right/center/justify), line height, max lines, ellipsis
- **BiDi support** - Left-to-right and right-to-left text
- **Hit testing** - Character position from coordinates
- **Custom fonts** - Register fonts from files or resources

### Text Input Widget
- **TextInput** - Native-feel text editing
- **Selection** - Click, drag, double-click word selection
- **Keyboard shortcuts** - Ctrl+A/C/V/X/Z, arrow keys, Home/End
- **Multi-line option** - Single-line or multi-line modes
- **Styling** - Configurable colors for text, selection, cursor, placeholder

### Event System
- **Unified Event type** - Consistent handling across all input types
- **Input devices**:
  - Mouse (motion, buttons, wheel)
  - Keyboard (key up/down, text input, modifiers)
  - Touch (multi-touch with finger tracking)
  - Pen/tablet (pressure, tilt, rotation, eraser)
  - Joystick and Gamepad (axes, buttons, touchpad, sensors)
- **Window events** - Resize, move, focus, close, display scale changes
- **Application events** - Quit, background/foreground transitions, theme changes
- **Drag & drop** - File and text drop events with position

### Native Dialogs
- **File dialogs** - Open/save single file, open multiple files, select directory
- **Message boxes** - OK, OK/Cancel, Yes/No, Yes/No/Cancel, Retry/Cancel
- **Color picker** - System color chooser with live updates
- **Popup menus** - Native context menus with submenus, checkmarks, separators
- **Clipboard** - Get/set text, copy file paths
- **URL opening** - Launch URLs in system browser
- **File dragging** - Initiate drag operations from your app

### Resource Management
- **Virtual paths** - Uniform `res://` scheme across platforms
- **Image loading** - PNG, JPEG, GIF, BMP, ICO with automatic caching
- **HiDPI variants** - Auto-selection of @2x images based on display scale
- **Font loading** - TTF, OTF, TTC typeface loading
- **SVG loading** - Vector graphics from resources
- **Embedded resources** - CMake integration for bundling assets

### ImGui Integration
- **Optional Dear ImGui** - Enable with `MGFX_ENABLE_IMGUI=ON`
- **Per-window contexts** - Independent ImGui state per window
- **Event routing** - Automatic input capture detection
- **HiDPI fonts** - Automatic font rebuilding on scale changes

### JavaScript Scripting (Optional)
- **p5.js on native MGFX** - Run global and instance-mode 2D sketches with `mgfx run --p5 sketch.js`
- **Three.js on native WebGPU** - Run ES modules with the npm build of Three.js, including addons such as OrbitControls
- **TypeGPU on native WebGPU** - Compile and run shaders written in TypeScript
- **QuickJS integration** - Enable with `MGFX_ENABLE_JS=ON`
- **ES modules** - Modern JavaScript module loading
- **Canvas2D bindings** - Full Canvas API accessible from JavaScript
- **Timer support** - setTimeout, setInterval, requestAnimationFrame
- **Hot reload** - Reload scripts without restarting
- **Event dispatch** - Handle input events in JavaScript

### System Fonts
- **Font enumeration** - List all available font families
- **Style querying** - Get available weights, widths, italic variants

### Plugin Embedding
- **Native view attachment** - Embed in NSView (macOS) or HWND (Windows)
- **Non-blocking mode** - Vsync-driven render thread via `start()`/`stop()`
- **Static linking** - `MGFX_STATIC` option for self-contained plugins

## Requirements

- C++20 compiler
- CMake 3.25+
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
| `MGFX_BUILD_SCREENSAVER` | OFF | macOS and Windows screen saver template. Requires static linking, JavaScript and Graphite. |
| `MGFX_STATIC` | OFF | Static linking: self-contained apps and plugins. On Windows this gives a single `.exe`; see [Distributing a Windows App](Documentation/README.md#distributing-a-windows-app) |
| `MGFX_ENABLE_IMGUI` | ON | Enable Dear ImGui integration |
| `SKIA_USE_GRAPHITE` | ON | Use Skia Graphite GPU backend with Dawn |
| `MGFX_ENABLE_VIDEO` | OFF | [Movie playback](Documentation/video.md) on macOS, iOS, Windows and Linux: AVFoundation on Apple, libmpv elsewhere (`make release VIDEO=1`). |
| `MGFX_ENABLE_CAMERA` | OFF | Enable SDL3 camera capture. Web Make targets enable this automatically. |
| `MGFX_ENABLE_MIDI` | OFF | Native C++ MIDI device input and output via libremidi (`make release MIDI=1`). |
| `MGFX_ENABLE_LINK` | OFF | Ableton Link tempo, phase and optional start/stop sync (`make release ABLETON_LINK=1`). |

### Shared beat clock and Ableton Link

`mgfx::BeatClock` and JavaScript's `mgfx.clock` run locally at 120 BPM by
default. Network synchronization requires a native Link build and an explicit
runtime opt-in.

```js
// After the user enables Link in your UI
if (mgfx.clock.linkAvailable) mgfx.clock.setLinkEnabled(true);

// Capture once per frame. The optional second argument is display latency in ms.
const s = mgfx.clock.capture(4, 0);
const angle = 2 * Math.PI * s.phase / s.quantum;
console.log(s.bpm, s.beat, angle, s.playing, s.linkEnabled, s.peers);
```

Use `setTempo(bpm)` (20–999), `setPlaying(bool)` and `setStartStopSync(bool)`
on the control thread. Snapshots report `timeMs` and `transportTimeMs` in the
clock's monotonic time domain. Use the same quantum on peers and compare
phase in beats. Absolute beat numbers and clock origins can differ.

For a native audio callback and a scripted visualization, create the clock
once before starting audio. Keep it alive until after audio stops.

```cpp
#include <mgfx/mgfx_beat_clock.h>

auto clock = std::make_shared<mgfx::BeatClock>(120);
jsContext.setBeatClock(clock); // Before loading the script

// Audio callback, once per buffer. Supply the time of the first audible
// sample in the clock's domain, or estimate it using known output latency.
auto block = clock->captureAudio(clock->now() + outputLatency, 4);
double beat = block.beatAtFrame(frameIndex, sampleRate);

// Native render callback, once per frame
auto visual = clock->capture(clock->now() + displayLatency, 4);
```

Use microseconds for latency offsets. The host supplies latency estimates.
The clock does not change audio device timing or automatically retime existing
audio playback. Use one audio reader and one UI/control thread per clock.
`JsContext::beatClock()` returns the script's clock if the host prefers to
adopt it. `JsContext::reload()` preserves it.

CMake reuses an existing `Ableton::Link` target or fetches Link 4.1.1 and its
Asio submodule via Git. Set `FETCHCONTENT_SOURCE_DIR_ABLETON_LINK` to an
absolute checkout path with initialized submodules for offline builds.
Review [Ableton's license](https://github.com/Ableton/link/blob/Link-4.1.1/LICENSE.md)
before distributing a Link-enabled build. With `MGFX_BUILD_TESTS=ON`, run
`beat_clock_test --peers` manually to check discovery and phase agreement
between two participants. The regular tests leave networking disabled.

### MIDI for standalone apps and plugins

For a plugin UI hosted by mplug, leave `MGFX_ENABLE_MIDI` off. Include
`<mgfx/mgfx_midi.h>` and keep an `mgfx::MidiQueue` in the processor or another
object that outlives the UI. The host remains responsible for MIDI devices.
This path needs no libremidi dependency in MGFX.

```cpp
// One producer, for example the host's audio callback.
auto event = mgfx::MidiMessage::fromBytes(bytes, timestampNs);
if (event.size()) queue.push(event);  // false on overflow

// One consumer, for example the UI update callback.
queue.process([](const mgfx::MidiMessage& msg) {
    if (msg.isNoteOn()) flashKey(msg.data1, msg.data2);
});
```

For native device access, configure with `-DMGFX_ENABLE_MIDI=ON` and link
`mgfx`. CMake reuses a parent project's `libremidi::libremidi` or `libremidi`
target if defined before MGFX. Otherwise it fetches a pinned revision over
HTTPS. To use a local checkout, set `FETCHCONTENT_SOURCE_DIR_LIBREMIDI` to its
absolute path. Windows builds using the fetched library use WinMM by default.

```cpp
#include <mgfx/mgfx_midi.h>

#ifdef MGFX_HAS_MIDI
mgfx::Midi midi;  // Keep alive for the lifetime of the app.
// During setup, choose a port by inputName(i) or outputName(i).
if (midi.inputCount()) midi.openInput(0);
if (midi.outputCount() && midi.openOutput(0))
    midi.send({0xb0, 7, 100});  // Channel 1, CC 7

// During each UI update
mgfx::MidiMessage msg;
while (midi.poll(msg)) {
    if (msg.isNoteOn()) flashKey(msg.data1, msg.data2);
    if (msg.isNoteOff()) releaseKey(msg.data1);
}
#endif
```

Each session supports one input and one output. Call `refresh()` after device
changes and reselect ports by name. Input includes monotonic nanosecond
timestamps, MIDI clock and transport. Output is immediate. The queue holds
1,023 short MIDI 1.0 messages. If `dropped()` increases, reset any held-note
display in case a note-off was lost. Active sensing is filtered on input.
SysEx and MIDI 2.0 UMP are unsupported.

### Web MIDI in JavaScript

Build with `-DMGFX_ENABLE_MIDI=ON` (`make release MIDI=1`).

```js
if (navigator.requestMIDIAccess) {
    navigator.requestMIDIAccess().then(access => {
        for (const input of access.inputs.values()) {
            input.onmidimessage = ({data, timeStamp}) => {
                const [status, note, velocity] = data;
                if ((status & 0xf0) === 0x90 && velocity)
                    console.log(timeStamp, note, velocity);
            };
        }
    }).catch(console.error);
}
```

Native builds with JavaScript and MIDI enabled expose a subset of the
[Web MIDI API](https://www.w3.org/TR/webmidi/). Trusted local scripts can
access devices without a browser permission prompt. Requesting access lists
ports. Attaching a message listener or calling `output.send(bytes)` opens the
corresponding port. Ports also support explicit `open()` and `close()`.
The runtime checks for device changes once per second and emits
`statechange`. Identical port names are distinguished by enumeration order.

Messages arrive as `Uint8Array` data on the JavaScript thread. Future
`output.send(bytes, performance.now() + delayMs)` calls run on the next
script update after their deadline. Use `output.clear()` to cancel queued
messages. Timing depends on the frame rate. Reloading closes the ports.
Requests with `{sysex: true}` reject. When MIDI is off,
`navigator.requestMIDIAccess` is absent.

## Usage

### CMake integration

When embedding the checkout in a host project, link the `mgfx` target.

```cmake
cmake_minimum_required(VERSION 3.25)
project(my_app LANGUAGES C CXX)

set(MGFX_BUILD_EXAMPLES OFF CACHE BOOL "")
add_subdirectory(mgfx)

add_executable(my_app main.cpp)
target_link_libraries(my_app PRIVATE mgfx)
```

Use `#include <mgfx/mgfx.h>` or a specific header such as
`#include <mgfx/mgfx_canvas.h>`. The target also supports existing short
includes such as `#include "mgfx_canvas.h"`.

For manual builds, replace the old `src/` include path with `include/`.
Add `include/mgfx/` as well if your code uses short includes. Installed
headers have the same layout under the configured install include directory.
Optional headers depend on the enabled features.

### Standalone App

A complete `main.cpp` for the project above:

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

For independently rendered editors, call `attachEditor` once per parent view.
Let the host dispatch native input and call each context's `pollEvents()`
regularly on the host UI thread, in any order. Each editor receives its own
callbacks when polled. Stop polling, call `ctx->stop()` and release the
context before destroying its parent view.

## License

MGFX is licensed under the GNU Affero General Public License, version 3
(AGPL-3.0). Third-party code and assets keep their own licenses.
