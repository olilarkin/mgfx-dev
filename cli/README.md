# MGFX CLI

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

On Windows, Skia reads ICU text data directly from an embedded resource.
With WebGL enabled, the launcher reserves a private temporary directory
for each run. The first WebGL call extracts and loads `libEGL.dll` and
`libGLESv2.dll` there. Other scripts extract no runtime files. The launcher
removes the directory after the host exits. Compiled apps work the same way.

Use a fresh build directory to get the CLI defaults. These enable camera,
ANGLE WebGL and LabSound Web Audio alongside MGFX's Graphite, WebGPU, Canvas,
widgets, ImGui, gamepad, SVG, audio and text support. The first build fetches
additional dependencies. Use the repository's pinned jsengine submodule with
its QuickJS submodule initialized.

The CLI requires `MGFX_STATIC=ON` on all platforms. CMake preserves
existing cache settings, so explicitly set
`MGFX_ENABLE_CAMERA`, `MGFX_ENABLE_WEBGL` and `MGFX_ENABLE_LABSOUND` to `ON`
when reusing a build configured without them.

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
(`cli/Info.plist`) with the camera and microphone usage descriptions, so
installed and packaged copies can ask for those permissions. Video recording needs ffmpeg. For p5 sketches, pass `--p5` or
`--p5-sound` and supply the corresponding p5.js libraries beside the sketch.

## Render Canvas2D without a display

Use `--backend raster` for screenshots and scripted tests on machines without
a display server or graphics adapter. This runs the JavaScript module against
a transparent Skia bitmap, without creating an SDL window or a WebGPU device.
It works with source, bundles and compiled apps. The default `--backend gpu`
still uses an SDL window, hidden if you pass `--headless`.

From the repository root, render the example once and then move its paddle.

```sh
mgfx run examples/js_canvas/scripts/breakout.js --backend raster --screenshot start.png
echo '2 mousemove 600 580' > input.txt
mgfx run examples/js_canvas/scripts/breakout.js --backend raster --frames 2 --events input.txt --screenshot moved.png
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
  explicit includes for all dependencies. Transpile TypeScript first.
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
