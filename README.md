# MGFX

A multi-window WebGPU graphics framework using SDL3 for window management, designed for plugins and standalone apps.

For a first build, check the [tool requirements](#requirements) and
[initialize the submodules](#building) before running the commands below.

[Run the web examples](https://olilarkin.github.io/mgfx/) in a browser with WebGPU and JSPI.
The [Web examples workflow](.github/workflows/web-examples.yml) publishes the public site
from `main` using GitHub Pages with GitHub Actions as its source. It needs the
`JSENGINE_DEPLOY_KEY` secret, a read-only deploy key for the private jsengine submodule.

Run `make web-serve-examples` to preview locally. To stage the same files as CI, run
`make web-release` followed by
`cmake --install build/web-release --component web-examples --prefix "$PWD/build/site"`.
Each example registered with `configure_emscripten_target` is included automatically.

## JavaScript CLI

The [MGFX CLI](cli/README.md) runs JavaScript programs and packages them as native
executables or portable project bundles. It is an opt-in desktop build.

```sh
make cli
build/cli/mgfx capabilities --json
build/cli/mgfx run examples/js_canvas/scripts/breakout.js --watch
build/cli/mgfx run examples/js_canvas/scripts/breakout.js --backend raster --screenshot preview.png
build/cli/mgfx compile examples/js_canvas/scripts/breakout.js -o dist/breakout
```

The [raster backend](cli/README.md#render-canvas2d-without-a-display) renders
Canvas2D sketches and replays input without a display or GPU.
For automation, [query the build and collect diagnostics](cli/README.md#automation)
with `mgfx capabilities --json` and `--diagnostics=json` on `run` or `compile`.

For editor completion and type checking, run `mgfx types > mgfx.d.ts` or include
[the runtime declarations](types/mgfx.d.ts) directly. See the
[TypeScript setup](cli/README.md#typescript-and-javascript-editors) and
[interactive sketch](examples/typescript/sketch.ts).

## macOS, Windows and Linux screen savers

Run `mgfx compile examples/screensaver/sketch/main.js --screensaver -o Ribbons`
to create a [standalone screen saver](cli/README.md#screen-savers).
The CLI writes `Ribbons.saver` on macOS, `Ribbons.scr` on Windows and a
`Ribbons` executable for XScreenSaver or a Wayland idle daemon on Linux.

Run `make screensaver` to build `MGFX Sketch.saver` on macOS or
a self-contained `MGFX Sketch.scr` on Windows in `build/screensaver/`. Edit
[sketch/main.js](examples/screensaver/sketch/main.js) and run
`cmake --build build/screensaver --target screensaver` to repackage it.
The [screen saver template](examples/screensaver/README.md) covers installation,
TypeScript, rendering modes and testing without changing system settings.

## Feature Overview

### Core Framework
- **Multi-window support** - Create and manage multiple windows with independent rendering and event handling
- **WebGPU rendering** - Modern GPU API with Dawn (via Skia Graphite)
- **Run modes** - `run()` blocks in standalone apps. In plugins, `start()` returns immediately and the host's `stop()` waits for the render thread to finish.
- **Cross-thread updates** - `postUpdate()` takes a lock and may allocate. Use a preallocated single-producer, single-consumer sender for real-time audio. See [Audio visualization](docs/audio_visualization.md).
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
- **Selection** - Click to place the caret, drag to select, or extend selection with Shift and the arrow keys
- **Keyboard shortcuts** - Ctrl/Cmd+A, arrows, Home and End. Hosts supply clipboard actions and undo.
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
- **[p5.js on native MGFX](examples/p5_js/README.md)** - Run global and instance-mode 2D sketches with `js_canvas_demo --p5 sketch.js`
- **[Three.js on native WebGPU](examples/three_js/README.md)** - Run ES modules with the npm build of Three.js, including an animated example with OrbitControls
- **[TypeGPU on native WebGPU](examples/typegpu/README.md)** - Compile TypeScript shaders and run eight upstream examples, including boids, confetti and ray marching
- **QuickJS integration** - Enable with `MGFX_ENABLE_JS=ON`
- **ES modules** - Modern JavaScript module loading
- **Canvas2D bindings** - See the [JavaScript declarations](types/mgfx.d.ts) and [WebGPU coverage](docs/webgpu-js-api.md). Canvas supports a single numeric `roundRect` radius and omits `reset`, `createConicGradient` and `getContextAttributes`.
- **Timer support** - setTimeout, setInterval, requestAnimationFrame
- **Hot reload** - Reload scripts without restarting
- **Event dispatch** - Handle input events in JavaScript

### System Fonts
- **Font enumeration** - List all available font families
- **Style querying** - Get available weights, widths, italic variants

### Plugin Embedding
- **Native view attachment** - Embed in NSView (macOS) or HWND (Windows)
- **Threaded rendering** - Call `start()`, poll events on the host UI thread and invalidate the window when content changes
- **Static linking** - `MGFX_STATIC` links MGFX into the plugin

## Requirements

- A C++20 compiler and standard library with `std::format` and `std::span`
- Git and CMake 3.25+ (required for the version 6 preset file)
- Ninja for the presets and Makefile recipes, including `make release` and `make cli`
- ccache for the presets. The Makefile detects it when available.

On macOS, install the command-line tools for Xcode and run `brew install cmake ninja ccache`.
See also [Linux setup](docs/linux-setup.md) and [Windows ARM64](docs/WINDOWS_ARM64.md).

## Building

From the repository root, choose one of the following paths. The first
configure downloads Skia unless a local build is supplied.

### Default build with JavaScript

Several submodules use GitHub SSH URLs even if you cloned MGFX over HTTPS.
Configure SSH access and ensure you can read the private `modules/jsengine`
repository. Recursive initialization also checks out its QuickJS dependency.

```bash
git submodule update --init --recursive
cmake --preset release
cmake --build --preset release
```

The release preset writes to `build/release`. For a manual build with your
default generator, use a separate directory. This path can omit Ninja and
ccache.

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

### Native C++ build without jsengine

To use only the public submodules over HTTPS, skip jsengine and turn off
JavaScript. The CLI and screen saver targets require JavaScript.

```bash
git -c url."https://github.com/".insteadOf=git@github.com: submodule update --init --recursive -- modules ':(exclude)modules/jsengine'
cmake -S . -B build/native-cpp -G Ninja -DCMAKE_BUILD_TYPE=Release -DMGFX_ENABLE_JS=OFF
cmake --build build/native-cpp
```

## Build Options

| Option | Default | Description |
|--------|---------|-------------|
| `MGFX_BUILD_SCREENSAVER` | OFF | macOS and Windows screen saver template. Requires static linking, JavaScript and Graphite. |
| `MGFX_STATIC` | OFF | Link MGFX statically. Windows apps may still need ICU data, ANGLE or libmpv DLLs and assets. See [Distributing a Windows App](Documentation/README.md#distributing-a-windows-app). |
| `MGFX_ENABLE_JS` | ON | Build JavaScript support through jsengine. Disable for the [native C++ build](#native-c-build-without-jsengine). |
| `MGFX_ENABLE_IMGUI` | ON | Enable Dear ImGui integration |
| `SKIA_USE_GRAPHITE` | ON | Use Skia Graphite GPU backend with Dawn |
| `MGFX_ENABLE_VIDEO` | OFF | [Movie playback](Documentation/video.md) on macOS, iOS, Windows and Linux: AVFoundation on Apple, libmpv elsewhere (`make release VIDEO=1`). |
| `MGFX_ENABLE_CAMERA` | OFF | Enable SDL3 camera capture. Web Make targets enable this automatically. |
| `MGFX_ENABLE_MIDI` | OFF | Native C++ MIDI device input and output via libremidi (`make release MIDI=1`). |
| `MGFX_ENABLE_LINK` | OFF | Ableton Link tempo, phase and optional start/stop sync (`make release ABLETON_LINK=1`). |

### Shared beat clock and Ableton Link

`mgfx::BeatClock` and JavaScript's `mgfx.clock` run locally at 120 BPM by
default. Network synchronization requires a native Link build and an explicit
runtime opt-in. The [Tidal example](examples/js_canvas/scripts/midi.js) works
with or without MIDI hardware.

```sh
make release ABLETON_LINK=1 MIDI=1
./build/release/js_canvas_demo examples/js_canvas/scripts/midi.js
```

Press **L** to join or leave a Link session. The four markers show the current
beat in a four-beat cycle. **−/+** changes tempo for the session. **P** toggles
transport and **Y** enables or disables sharing start/stop changes. Link's beat
timeline keeps advancing while stopped. Tidal uses the phase for motion and
the transport for the brightness pulse.

**Flashing lights** — press **T** to toggle a beat-synced strobe. It starts
off and switches off when the window loses focus. The first beat of each
four-beat cycle gets a stronger burst. Above 150 BPM the effect skips beats.
With start/stop sync enabled, the strobe waits for playback.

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

Build with `make release MIDI=1`, then run the [Tidal visual instrument](examples/js_canvas/scripts/midi.js).

```sh
./build/release/js_canvas_demo examples/js_canvas/scripts/midi.js
```

Play a chord to replace the preview. Velocity sets ribbon brightness, CC 1
changes the waves and pitch bend moves them vertically. The computer keys
`A S D F G H J K` play C4 through C5. Space brings back the preview.
Press `R` to retry an unavailable MIDI input.
The keyboard also works in builds without MIDI.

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

## Examples

These paths assume the release preset. Use `build/native-cpp` for the
C++-only build, or the generator's output directory for a manual build.

```bash
./build/release/triangle_demo      # WebGPU triangle with drag-to-move, scroll-to-zoom
./build/release/skia_demo          # Skia 2D graphics demo
./build/release/event_viewer       # Event testing/debugging
./build/release/dialogs_test       # Native dialog testing
./build/release/multiwindow_demo   # Multi-window support demo
```

### Audiovisual demos

Some pieces use rapid flashes and high-contrast patterns. Start at a moderate volume.

With a native release build configured for Graphite and AudioPlayer, build all four pieces together.

```sh
cmake --build build/release --target infinite_demo rotor_demo signal_demo vortex_demo
```

Run a binary from `build/release`. Space pauses playback, F toggles fullscreen and Esc exits.

| Demo | What to look for |
| --- | --- |
| [infinite_demo](examples/infinite/) | A ball climbs a Penrose triangle as a Shepard tone rises. |
| [rotor_demo](examples/rotor/) | Synthesized percussion drives a machine of moving metal panels. |
| [signal_demo](examples/signal/) | Press 1–4 to switch between four studies in sound and motion. |
| [vortex_demo](examples/vortex/) | A stereo score twists two spirals in a 32-second loop. |

Two JavaScript demos use the [MGFX CLI](cli/README.md) with LabSound enabled.

- Run [AV Sync](examples/js_canvas/scripts/av_sync.js) with `./build/cli/mgfx run examples/js_canvas/scripts/av_sync.js` to see how a looping audio buffer drives the visuals.
- [Prism](examples/prism/) combines Three.js and a synthesized score. It also requires WebGL. Follow the Windows export instructions to build the executable or render the film.

## Usage

### CMake integration

When embedding the checkout in a host project, link the `mgfx` target.

```cmake
set(MGFX_BUILD_EXAMPLES OFF CACHE BOOL "")
add_subdirectory(mgfx)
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

```cpp
#include <mgfx/mgfx.h>

int main() {
    auto ctx = mgfx::Context::Create();
    if (!ctx) return 1;

    auto* win = ctx->createWindow({.title = "My App", .width = 800, .height = 600});
    if (!win) return 1;
    win->setRenderCallback([](WGPURenderPassEncoder) { /* render */ });
    win->setEventCallback([](const mgfx::Event&) { /* handle events */ });

    ctx->run();  // Blocking event loop
    return 0;
}
```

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

Keep the returned context alive for the lifetime of the editor. Call
`ctx->pollEvents()` from the host UI thread and `ctx->stop()` before
destroying the parent view.

## License

MGFX provisionally lists GPLv3. This checkout contains no project-level
license file. The maintainers still need to confirm the terms and add the
corresponding license text.
