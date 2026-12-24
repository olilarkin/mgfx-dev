# MGFX CLI

On a Mac you can [install the CLI with Homebrew](../../README.md#install-the-cli).
To build it from source, read on.

First [install the tools and clone the submodules](../../README.md#building).
The CLI requires Ninja.

Build the desktop CLI separately with `make cli`. The output is `build/cli/mgfx`
(`mgfx.exe` on Windows). The CMake target is `mgfx_cli` because `mgfx` already
names the framework library. Normal builds leave `MGFX_BUILD_CLI` off.

```sh
cmake -S . -B build/cli -G Ninja -DCMAKE_BUILD_TYPE=Release -DMGFX_BUILD_CLI=ON -DMGFX_STATIC=ON -DMGFX_BUILD_EXAMPLES=OFF -DJSENGINE_BUILD_TESTS=OFF
cmake --build build/cli --target mgfx_cli
cmake --install build/cli --component cli --prefix build/cli-install
```

Copy just `mgfx` (Windows `mgfx.exe`) anywhere on PATH. The CLI links in
MGFX, SDL3, the JavaScript host and the p5 adapters. It starts a second
copy of itself to run a script.

The macOS, Windows and Linux CI packages also enable [video playback](../../docs/video.md),
[Ableton Link and MIDI](../../docs/midi-and-link.md). On Ubuntu 24.04
install `libmpv2` for the Linux CLI and apps it compiles. macOS uses AVFoundation.
Check the installed build with `mgfx capabilities --json`. Its `features` object
should report `videoPlayback`, `abletonLink` and `midi` as true. Network sync
stays off until the script calls `mgfx.clock.setLinkEnabled(true)`.

On Windows, Skia reads ICU text data directly from an embedded resource.
The launcher reserves a private temporary directory for embedded DLLs.
The first WebGL call extracts and loads `libEGL.dll` and `libGLESv2.dll`
there. The Windows CI build also embeds `libmpv-2.dll` and its Vulkan loader
for movie playback on systems without Vulkan installed. The launcher removes the directory after the
host exits. Compiled apps work the same way.

Use a fresh build directory to get the CLI defaults. These enable camera,
ANGLE WebGL and LabSound Web Audio alongside MGFX's Graphite, WebGPU, Canvas,
widgets, ImGui, gamepad, SVG, audio and text support. The first build fetches
additional dependencies. Use the repository's pinned jsengine submodule with
its QuickJS submodule initialized.

To include the three additional CI features locally, add
`-DMGFX_ENABLE_VIDEO=ON -DMGFX_ENABLE_LINK=ON -DMGFX_ENABLE_MIDI=ON`
to the configure command above. For a single-file Windows build supply
`-DMGFX_CLI_MPV_DLL=path/to/libmpv-2.dll` from the same SDK as the import library.
If that DLL imports `vulkan-1.dll`, also set `MGFX_CLI_VULKAN_RUNTIME` to the
extracted LunarG components directory containing `x64/vulkan-1.dll` and
`VulkanRT-License.txt`.

The CLI requires `MGFX_STATIC=ON` on all platforms. CMake preserves
existing cache settings, so explicitly set
`MGFX_ENABLE_CAMERA`, `MGFX_ENABLE_WEBGL` and `MGFX_ENABLE_LABSOUND` to `ON`
when reusing a build configured without them.

`make cli WEB=1` also builds the browser runtime and embeds it for
`compile --web`. In a CMake build, run `make web-runtime` and set
`MGFX_CLI_WEB_RUNTIME` to `build/web-lib-release/web`. It adds about 5 MB.

## TypeScript and JavaScript editors

Run `mgfx types > mgfx.d.ts` in your sketch directory. The CLI writes its
embedded copy of [mgfx.d.ts](../../types/mgfx.d.ts) to stdout. Refresh it after
upgrading the CLI. The declarations describe globals, so there is nothing to
import. No Node installation is needed to export the file or run JavaScript.

Use `mgfx run sketch.ts`, `mgfx render sketch.ts -o frame.png`, `mgfx test`
or `mgfx compile sketch.ts` with esbuild on PATH or set `MGFX_ESBUILD` to its
executable. No automatic downloads. The CLI bundles static dependencies to
ES2022, keeps resources relative to the entry, and includes a source map
in packages so runtime diagnostics point back to TypeScript. The stack field
retains generated locations. Packaged sketches run without esbuild. Use
`--live` to watch the entry and sources in the esbuild source map, or
`--watch` for just the entry. Use tsc separately for type checking.

To precompile with `tsc` as an alternative to direct execution with esbuild,
save this as `tsconfig.json` alongside `sketch.ts`.

```json
{
  "compilerOptions": {
    "target": "ES2022",
    "module": "ESNext",
    "lib": ["ES2022"],
    "types": [],
    "strict": true,
    "noEmitOnError": true,
    "outDir": "dist"
  },
  "include": ["mgfx.d.ts", "*.ts"]
}
```

Keep the native sketch in its own project. The explicit `lib` and `types`
settings prevent browser DOM and Node globals from conflicting with MGFX's
`window`, `Image`, `Audio`, timers and other built-ins.

```sh
npx --yes --package typescript@5.9.3 tsc -p .
mgfx run dist/sketch.js --backend raster --screenshot preview.png
```

With this workflow, pass the emitted `.js` file to `mgfx run` or
`mgfx compile`. Keep assets relative to that file and use `.js` extensions
for local imports.

For existing JavaScript, use the `jsconfig.json` that `mgfx init` writes
as a template. Include your `mgfx.d.ts` and sketches, enable `checkJs` and
`noEmit`, and set `moduleDetection` to `"force"` to keep sketches independent.
The editor infers event fields from the event name and offers completions
for drawing, shaders, controls, audio, input and window APIs.

The declarations cover the native host across builds. Check
`mgfx capabilities --json` for optional features and guard APIs such as
`navigator.gpu` at runtime. The WebGPU declarations cover the native subset.
WebGL contexts are opaque, and third-party libraries such as p5.js provide
their own types.

When changing bindings, update the declarations and run `tsc -p tests/types`.

## Automation

```sh
mgfx capabilities --json
mgfx run sketch.js --backend raster --frames 2 --diagnostics=json 2>diagnostics.jsonl
mgfx compile sketch.js --bundle-only --diagnostics=json -o sketch.bundle
```

`mgfx capabilities` prints a readable summary. Add `--json` for one object on
stdout. The command works without a display and does no hardware or permission
checks. Version 1 has these fields.

| Field | Meaning |
| --- | --- |
| `schemaVersion` | Integer format version, currently `1` |
| `version` | MGFX version string, as in `mgfx --version` |
| `engine` | Default JavaScript engine, one of `quickjs`, `jsc`, `v8` |
| `backends` | Values accepted by `run --backend`, currently `["gpu","raster"]` |
| `features` | Boolean flags for functionality built into this executable |

Feature keys are `canvas2d`, `webgpu`, `webgl`, `webAudio`, `camera`, `midi`,
`abletonLink`, `svg`, `paragraph`, `sfx`, `videoPlayback`, `webview`, `imgui`,
`animationExport`, `screensaver`, `visualTests`, `typescriptTranspilation`, `parameters`,
`liveReload`, `webExport`, `stdioServer`, `discovery`, `deterministicRender`, `inputReplay` and
`staticImports`. The last two indicate support for raster `--events` and
automatic discovery of static imports during `compile`.
Backend restrictions still apply. For example, WebGPU requires the GPU backend.

`run`, `compile` and compiled executables default to text diagnostics.
`--diagnostics=json` (or `--diagnostics json`) writes one JSON object per
MGFX diagnostic to stderr. Script logs, screenshot paths and packaging output
stay on stdout. A failed replay might emit this line.

```json
{"schemaVersion":1,"severity":"error","code":"input","message":"events.txt:2: invalid input or out-of-order frame (1 to 2)","file":"events.txt","line":2}
```

Use `severity` (`warning` or `error`) and `code` for routing. Codes include
`usage`, `input`, `compile`, `bundle`, `runtime`, `javascript`, `render`,
`capture`, `native` and `console`. The human-readable `message` can change.
`file`, `line`, `column`, `stack` and raster `frame` are included when
available. Positions and frames start at 1. Ignore unknown fields.

Check the exit status for success. In JSON mode an uncaught script error
fails a non-watch run, even with `--quiet`. A script calling `console.warn`
or `console.error` emits a diagnostic without failing the run. External
libraries and system tools may write their own messages to stderr.

Run the no-display checks from the repository root with
`cmake -DCLI=build/cli/mgfx -P tests/cli_diagnostics.cmake`.

## Run

```sh
mgfx --version
mgfx run --help
mgfx run src/main.js --watch --title "My sketch" --width 1280 --height 720
mgfx run src/main.js --headless --frames 60 --screenshot preview.png
mgfx run src/main.js --headless --frames 300 --video preview.mp4
```

Scripts use the same APIs as js_canvas_demo, without its launcher or script
picker. Ctrl+R or Cmd+R reloads manually. `--watch` (`-w`) watches the entry
file. `--quiet` (`-q`) suppresses stdout. Use the long options `--width` and
`--quality`. On macOS the runtime carries an embedded Info.plist
(`tools/cli/Info.plist`) with the camera and microphone usage descriptions, so
installed and packaged copies can ask for those permissions. Video recording needs ffmpeg; script time then advances by one video frame per
rendered frame, so animations keep their speed. For p5 sketches, pass `--p5` or
`--p5-sound` and supply the corresponding p5.js libraries beside the sketch.

### Live reload

Run `mgfx run sketch.js --live` and edit the sketch while the window stays open.
MGFX checks the entry, JavaScript imports resolved at load time and TypeScript
sources listed by esbuild every 250 ms. Use Cmd+R or Ctrl+R to reload manually,
including after changing an asset. Both kinds of reload keep the animation
timestamp and apply the following rules.

- `mgfx.param()` restores the current value by name before setup reads it. A
  narrower range clamps the value. New parameters use their defaults and removed
  ones disappear. Reset uses the new defaults. `--params` supplies the startup
  values and `--save-params` writes the final parameter values on exit.
- `mgfx.state(name, init)` calls the initializer once per key and returns the same
  value on repeated calls. On reload, the next sketch gets a copy of each
  requested value. Mutate fields on the returned object to save progress.
  Change the key to reset that part of the simulation, for example when the
  shape of an array changes.
- Use plain objects, arrays, numbers, strings, booleans, null, ArrayBuffers
  and typed arrays. Shared references within a key survive. Keep functions,
  native handles and class instances outside the saved data. An unsupported
  value resets that key with a warning.

Try changing the colour below after moving the speed slider. The dot should
keep its position and speed.

```js
const speed = mgfx.param("speed", {default: 1, min: 0, max: 5});
const sim = mgfx.state("orbit", () => ({angle: 0, last: 0}));

function draw(ms) {
    sim.angle += Math.min((ms - sim.last) / 1000, 0.05) * speed.value;
    sim.last = ms;
    ctx.fillStyle = "#112233";
    ctx.fillRect(0, 0, canvas.width, canvas.height);
    ctx.fillStyle = "#ffcc66";
    ctx.beginPath();
    ctx.arc(canvas.width / 2 + 100 * Math.cos(sim.angle),
            canvas.height / 2 + 100 * Math.sin(sim.angle), 10, 0, 2 * Math.PI);
    ctx.fill();
    requestAnimationFrame(draw);
}
requestAnimationFrame(draw);
```

Each edit runs in a fresh JavaScript context. Recreate listeners, timers and
graphics resources during setup. After a successful startup, syntax errors,
build errors and uncaught exceptions during setup or the first frame bring
back the previous sketch. After an edit passes the first frame, the CLI prints
`Reloaded: <path>` on stdout unless `--quiet` is set. Use `--diagnostics=json`
to read errors on stderr.
Later exceptions and external effects such as resizing a window are outside
this rollback. Copying large simulations or running esbuild can pause rendering.

Live reload requires a source file and the GPU runner. `--watch` still resets
the sketch when its entry changes. Without `--live`, `mgfx.state()` retains
values only within the current JS context. State lives in memory and is
discarded on exit.

## PixiJS

Install the tested version with `npm install --save-exact pixi.js@8.24.0`.
Save this as `main.js` and run `mgfx run main.js`. The same import works in
TypeScript with esbuild. No HTML page or extra command-line flag is needed.

```js
import { Application, Graphics } from 'pixi.js';

const app = new Application();
await app.init({ resizeTo: window, background: 0x132142 });
const star = app.stage.addChild(new Graphics().star(0, 0, 5, 48).fill(0xffcf60));
app.ticker.add(ticker => {
    star.position.set(app.screen.width / 2, app.screen.height / 2);
    star.rotation += 0.02 * ticker.deltaTime;
});
```

MGFX looks for `node_modules/pixi.js` beside the entry file and in its parent
directories. Import from `'pixi.js'` so MGFX can connect Pixi's renderer, text
canvases, events and asset loader to the native window. The window already
displays `app.canvas`. Use `Assets.load('art/fleet.json')` for a local sprite
atlas, with its PNG relative to the JSON file.

- `Application` and `autoDetectRenderer` prefer WebGPU. To require WebGL 2
  in an ANGLE build, pass `preference: ['webgl']` to `app.init`.
- `mgfx render` and `mgfx run --backend raster` use Pixi's Canvas renderer.
  Use `app.render()` after setting up the scene for a still at time zero.
  GPU-specific effects need a GPU run.
- The default QuickJS CLI packages the Pixi distribution and license for a
  static import. Keep the installed package under `--root` and include files
  loaded at runtime, e.g. `mgfx compile main.js --include art -o game`.

This adapter targets PixiJS 8 games with a single display canvas. Browser
layout, HTML video, workers and compressed texture detection are unavailable.
The MGFX source tree includes a playable game in `examples/pixi_js`.

## Render Canvas2D without a display

Use `--backend raster` for screenshots and scripted tests on machines without
a display server or graphics adapter. This runs the JavaScript module against
a transparent Skia bitmap, without creating an SDL window or a WebGPU device.
It works with source, bundles and compiled apps. The default `--backend gpu`
still uses an SDL window, hidden if you pass `--headless`.

This sketch draws a square at the mouse. Render it once and then move the mouse.

```sh
echo "addEventListener('mousemove', e => ctx.fillRect(e.clientX - 20, e.clientY - 20, 40, 40));" > square.js
mgfx run square.js --backend raster --screenshot start.png
echo '2 mousemove 600 580' > input.txt
mgfx run square.js --backend raster --frames 2 --events input.txt --screenshot moved.png
```

- The bitmap is fixed at 800 × 600 physical pixels by default. Set `--width`
  and `--height` to change it. The pixel ratio is 1. Window resize requests
  have no effect. Pixels and Canvas2D state persist between frames.
- The runner executes one frame by default. Use `--frames N` to run a finite
  sequence. Frame 1 starts at 0 ms. `--fps` (default 60) sets the step for
  animation timestamps, `performance.now()` and JS timers without sleeping.
  This does not virtualise `Date.now()`, randomness, audio or external I/O.
- `--screenshot` writes the last frame unless you specify `--screenshot-frame N`.
  If you omit `--frames`, the runner stops at the requested frame. PNG preserves
  transparency. JPEG accepts `--quality`. Use `--region x,y,w,h` to crop.
  Omit the output path to run script assertions only.
- Canvas2D widgets and overlays render after animation callbacks. Use the GPU
  backend for WebGPU, WebGL, GPU post-processing, p5, native windows, ImGui,
  video recording or watch mode.

### Simulated input

`--events path` reads a whitespace-separated text file. List events in frame
order within the requested run. Blank lines and lines starting with `#` are
ignored. Events on the same frame run in file order before timers and animation
callbacks. Coordinates are canvas pixels from the top left.

```text
1 mousemove 30 40
2 mousedown 30 40 0
3 mousemove 80 40
4 mouseup 80 40 0
4 wheel 80 40 0 -1
5 keydown ArrowRight
6 keyup ArrowRight
```

Mouse buttons use 0 for left, 1 for middle and 2 for right. A release also
generates a click. Wheel arguments are x, y, deltaX and deltaY. Keys can be
single printable ASCII characters or `Space`, `Enter`, `Escape`, `Tab`,
`Backspace`, `ArrowLeft`, `ArrowRight`, `ArrowUp` and `ArrowDown`.
Malformed input, script exceptions and capture failures return a nonzero exit
status. Run the display-independent tests with
`cmake -DCLI=build/cli/mgfx -P tests/cli_raster.cmake`.

## Package

```sh
mgfx compile src/main.js --include src/assets --include src/data.json --out dist/game
mgfx compile src/main.js --root src --include src/assets --bundle-only -o dist/game.bundle
mgfx run dist/game.bundle --headless --frames 2 --screenshot check.png
```

- The default output is the entry filename without its extension, with `.exe`
  on Windows or `.bundle` for data-only packages. `--out`, `--output` and
  `-o` are equivalent. Existing output files are replaced.
- Input and include paths are relative to the working directory. `--root`
  defaults to that directory. It bounds the files that can be packaged and
  determines the paths stored in the bundle. Keep assets relative to the
  script as you would during development.
- The default QuickJS build follows static imports and re-exports without
  executing the program. Include dynamically loaded modules, p5 libraries
  and assets explicitly. Alternate engine builds without QuickJS require
  explicit includes for JavaScript dependencies. TypeScript entries use esbuild.
- `compile` warns when a script has the path of an existing file in quotes, such as
  `Audio.load('sounds/shoot.wav')`, and the file is not included. It cannot see
  paths that a script puts together at run time.
- A standalone executable contains the host, runtime files and project for
  the build platform. At launch it extracts them to a private temporary
  folder, waits for the host to exit and removes the folder. Store persistent
  data outside it. Native system dependencies still apply. The appended
  payload expects an unsigned executable. For signed distribution, including
  macOS app packaging, use a separate `.bundle` with a compatible MGFX runtime.
  On macOS the payload invalidates the linker's ad-hoc signature for
  `codesign --verify`. The executable runs on the Mac that built it, but
  Gatekeeper rejects a downloaded copy until its quarantine attribute is
  removed (`xattr -d com.apple.quarantine <file>`).
- A bundle contains JavaScript source and assets in MGFX's own format.
  Only run trusted programs. Compiling packages source without encrypting it.

Run the end-to-end test from the repository root with
`cmake -DCLI=build/cli/mgfx -P tests/cli.cmake`. On Windows use
`cmake -DCLI=build/cli/mgfx.exe -DWEBGL=ON -P tests/cli.cmake` to include
WebGL pixel readback from a script and a compiled app.
It needs a graphics adapter and compares headless captures from source,
a bundle and an independently launched executable.

### Web pages

```sh
mgfx compile sketch.ts --include assets -o sketch.html   # one file, about 6 MB
mgfx compile sketch.ts --include assets --web -o site    # a folder for a web server
```

An output ending in `.html`, or `--web` without `-o`, gives a single file with
the runtime and the project inside. It also opens straight from disk. Any other
`--web` output is a folder with `index.html`, `mgfx.js`, `mgfx.wasm` and
`project/`. Prefer it for hosting: browsers cache the runtime and compile it as
it downloads, and the server can compress it. An existing folder must be empty
or an earlier export, whose files are replaced.

- Files are collected as for other outputs, so `--include` what the script loads.
- The browser needs WebGPU. Hosted pages need HTTPS, except on localhost.
- Web Audio runs on the browser's own `AudioContext`, worklets and microphone
  included. Browsers keep it silent, with `currentTime` at 0, until the first
  click or key press, even though `resume()` has already returned.
- WebGL, video playback, MIDI, Ableton Link, webviews, native dialogs, extra
  windows, `--p5` and `--params` are not available in the page.
- Script errors appear at the bottom of the page. For TypeScript they give
  positions in the generated JavaScript.

### UPX compression on Windows

Add `--upx` to produce a smaller, directly runnable `.exe` or `.scr`.
Set `MGFX_UPX` to the path of a trusted `upx.exe`, place it beside
`mgfx.exe`, or put it on PATH. Only the build machine needs UPX.

```powershell
mgfx compile sketch.js --upx -o Sketch.exe
mgfx compile sketch.js --screensaver --upx -o Ribbons.scr
```

MGFX compresses the native launcher with `--lzma -9`, checks it with
`upx -t`, then appends the project and replaces the destination. Assets
retain their original size. If compression or verification fails, the
command fails and leaves any existing output intact. Compression is opt-in
and cannot be combined with `--bundle-only`. Set `MGFX_UPX` when running
the CLI integration tests to exercise both packed formats.

### Screen savers

Run the same command on macOS, Windows or Linux to build a native screen saver.

```sh
mgfx compile tools/cli/screensaver/sketch/main.js --screensaver -o Ribbons
```

The CLI writes `Ribbons.saver` on macOS, `Ribbons.scr` on Windows and an
executable named `Ribbons` on Linux. Without `-o`, it uses the entry filename without its extension. Specifying
the native extension also selects screen saver mode, for example
`mgfx compile sketch.ts -o Spiral.saver --backend gpu`
on macOS or `-o Spiral.scr` on Windows. Linux has no saver extension, so
`--screensaver` is always needed there.

Use the usual `--root` and `--include`
options for assets. Static JavaScript imports and TypeScript work as in
other compiled apps. The default `--backend auto` tries GPU rendering and
falls back to raster if the surface is unavailable. Use `gpu` or `raster`
to select one explicitly. Screen savers require the native runtime, so
`--bundle-only` cannot be combined with this output.

Check `features.screensaver` in `mgfx capabilities --json` for availability.
Screen savers leave ImGui disabled, so parameter panels and ImGui render
callbacks stay off even when the CLI supports them in regular apps.

**macOS** — Export runs the sketch to generate both thumbnail sizes. Use
trusted sketches in a graphical session. The CLI embeds the host, copies
the project into the bundle, and signs it ad hoc for local use. Copy the
whole `.saver` to `~/Library/Screen Savers/` and select it in System Settings.
Distribution requires separate signing and notarization.

**Windows** — Copy just the unsigned `.scr` to its destination. The default CLI includes
ICU text data and the runtime. The saver extracts project files into a
temporary folder and removes them on normal exit. As with other compiled
apps, signing after packaging would move the bundle footer.
Press a key or move the mouse to exit full screen. Right-click the file
and choose **Install** to use it in Windows. Windows supplies the preview
parent with `/p HWND` and opens settings with `/c`. See the
[screen saver example](screensaver/README.md) for the CMake
template, p5 modes and macOS builds.

**Linux** — The saver is a single executable that behaves like an
[XScreenSaver](https://www.jwz.org/xscreensaver/) hack. `-root` draws into
the window named by `$XSCREENSAVER_WINDOW`, or the X11 root window, and
`-window-id ID` into any X11 window. These need an X11 session or XWayland.
Started with no option, it opens a full-screen window of its own, on Wayland
or X11, and exits on a key press, click or mouse movement. `-window` opens a
normal resizable window for testing. `--help` lists the options, and other
options are ignored with a warning. The saver extracts project files into a
temporary folder and removes them when it exits normally or receives
SIGTERM, SIGINT or SIGHUP, which is how XScreenSaver stops a hack. libX11
is loaded only for `-root` and `-window-id`. Errors go to stderr with an
`MGFXSaver:` prefix.

For XScreenSaver, install the file, for example with
`install -m 755 Ribbons ~/.local/bin/`, and add a line to the `programs:`
list in `~/.xscreensaver`:

```
programs:                                   \
              "Ribbons"  ~/.local/bin/Ribbons -root  \n\
```

For a Wayland idle daemon, run the saver with no options, for example in
`~/.config/hypr/hypridle.conf`:

```
listener {
    timeout = 300
    on-timeout = ~/.local/bin/Ribbons
}
```

GNOME and KDE Plasma can't run third-party screen savers. Lockers that set
`$XSCREENSAVER_WINDOW`, such as xsecurelock with `XSECURELOCK_SAVER`, can
run the saver with no options.

## Reproducible frames

```sh
mgfx render sketch.js --width 960 --height 640 --seed 42 --time 2.5 -o frame.png
mgfx render game.bundle --frames 60 --fps 30 --events input.txt -o replay.png
```

`render` runs the raster backend from frame one. It defaults to an 800 × 600
image, 60 fps, one frame and seed 0. Use a 32-bit unsigned `--seed` to
control `Math.random()`. The virtual clock starts at the Unix epoch and
drives timers, animation callbacks, `performance.now()` and `Date.now()`.
`--time` in seconds includes a final partial step when necessary. At 60 fps,
`--time 1` renders 61 frames including time zero. Use either time or frame count.
Use the same build, fonts, timezone and input files for reproducible results.
External I/O, audio and device state remain live. Ordinary `run` is unchanged.

### Animation export

Run `mgfx render sketch.js --duration 10 --fps 60 -o clip.mp4` to advance a single
raster session 600 times from t=0. The end time is exclusive. Use either
`--duration` (rounded up to a frame) or `--frames`. Seed and input replay work
as for stills. Use `-o 'img-{frame}.png'` for six-digit PNGs starting at 000001.
MP4 (H.264, padded to even dimensions) and GIF stream RGBA to ffmpeg on PATH.
These require an encoder installed separately. GIF timing has 10 ms precision.
A failed render can leave a partial sequence but does not replace a movie.

### Visual regression tests

`mgfx test sketch.js --reference expected.png --diff diff.png --json`
uses the same seed, size, clock and event options as still rendering. A pixel
fails if any unpremultiplied RGBA channel differs by more than `--tolerance`
(0–255). `--max-different-pixels` allows a count of failing pixels. Both default
to zero. The optional red-on-black mask is written for equal sizes only.
A mismatch exits 1. JSON metrics are null on a size mismatch. Script exceptions
(including thrown assertions) and I/O failures exit 1 with diagnostics on stderr
and no comparison result. Sketch logs go to stderr in JSON mode.

### Parameters and presets

Declare `const speed = mgfx.param("speed", {default: 1, min: 0, max: 5})`
during setup and read `speed.value` each frame. The default range is 0–1.
The windowed ImGui host draws sliders automatically. Set `mgfx.params.visible`
to false to hide them. Assign `speed.value` or call `mgfx.params.apply({speed: 2})`
to automate the sketch. `list()` returns descriptors, `values()` returns the
current preset and `reset()` restores defaults.

Use `--params input.json` with `run`, `render` or `test`. A JSON object such
as `{"speed": 2}` supplies initial values, including during setup. Unknown
names and out-of-range values fail. `--save-params output.json` writes the
final values.

### Persistent raster session

`mgfx serve --stdio` reads one JSON-RPC 2.0 object per line. Use named params
and integer or string IDs. Notifications omit id. Batches are unsupported.
Only run trusted local sketches. The process has the caller's file access.
Read logs and diagnostics from stderr separately.

```json
{"jsonrpc":"2.0","id":1,"method":"load","params":{"path":"sketch.ts","seed":42}}
{"jsonrpc":"2.0","id":2,"method":"set","params":{"values":{"speed":2}}}
{"jsonrpc":"2.0","id":3,"method":"input","params":{"event":"mousedown 100 80 0"}}
{"jsonrpc":"2.0","id":4,"method":"step","params":{"frames":2}}
{"jsonrpc":"2.0","id":5,"method":"capture","params":{"path":"frame.png"}}
{"jsonrpc":"2.0","id":6,"method":"inspect"}
{"jsonrpc":"2.0","id":7,"method":"shutdown"}
```

`load` accepts JS, TypeScript or a bundle, with optional width, height, fps,
seed and preset path. It replaces the existing session. `reload` starts it
again from disk. `input` queues an event without a frame number for the next
`step` (default one frame, limit 10000). `capture` writes the current PNG
without advancing. `inspect` returns timing, parameters and optional state from
`mgfx.inspect = () => ({...})`. `errors` returns the latest structured diagnostic
or null since load. Reload after a script exception. EOF also stops the server.

### Start a project and look up APIs

```sh
mgfx init my-sketch
cd my-sketch
# Add your drawing code to sketch.js
mgfx render sketch.js --time 1 -o preview.png
mgfx docs RuntimeShader --json
```

`init` creates a new directory with `sketch.js`, `mgfx.d.ts` and `jsconfig.json`.
Use `mgfx init my-sketch --ts` (or `--typescript`) for `sketch.ts`, `mgfx.d.ts`
and `tsconfig.json`. Run it with `mgfx run sketch.ts` from the new directory
with [esbuild available](#typescript-and-javascript-editors). Both variants
refuse existing directories.

The starter animates red, green and blue waves beside the mgfx wordmark.
Press Escape to quit. Edit `draw(ms)`, where `ms` is the frame timestamp in milliseconds.

`docs` lists top-level symbols
in the embedded declarations. Pass an exact name for the full declaration,
including overloads. For example, `mgfx docs CanvasRenderingContext2D`
shows the drawing API available on `ctx`. `docs` accepts `--json` and works offline.
