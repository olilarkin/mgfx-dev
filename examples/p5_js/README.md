# p5.js on native MGFX

Run a single-file p5.js 1.x sketch with the built-in P2D renderer. The host uses
the actual p5.js browser build in the MGFX JavaScript engine. It presents a
persistent Skia raster canvas through the MGFX window each frame.

## Quick start

Build with JavaScript and Graphite enabled. From the repository root on Windows,
use a Visual Studio developer shell and a configured release build.

```powershell
cmake --build build/release --target js_canvas_demo
python examples/p5_js/p5.py build/release/js_canvas_demo.exe
./build/release/js_canvas_demo.exe --p5 examples/p5_js/sketches/contours.js
```

On Linux use `python3` and omit `.exe`. On macOS pass the executable inside
the app bundle to both commands. The installer uses only the Python standard
library. It checks the SHA-256 digest of the p5.js 1.11.11 npm archive, caches
it under `build/p5-tests`, and installs `p5.min.js` in the built
`js_canvas_scripts/p5` directory. Sketches run offline after installation.

Move the mouse to bend the contours. Click to pause and resume. Use Ctrl+R
or Cmd+R to reload the sketch.

The [sketches](sketches/) folder also includes an interactive gallery.
Click to cycle through the three scenes or press 1, 2 or 3. Space pauses playback.

```powershell
./build/release/js_canvas_demo.exe --p5 examples/p5_js/sketches/gallery.js
```

## Your own sketches

Pass the sketch file directly, without HTML or a script tag.

```sh
./build/release/js_canvas_demo --p5 path/to/sketch.js
```

The runner looks for `p5.min.js` beside the sketch, then
`node_modules/p5/lib/p5.min.js` in that same folder, then the installed copy.
For example, you can use `npm install p5@1.11.11` in the sketch directory
instead of running the Python installer. These files execute as code, so use
trusted sketch directories.

Global mode supports functions such as `preload`, `setup`, `draw`,
`mousePressed`, and `keyPressed`. Instance mode also works.

```js
new p5(p => {
    p.setup = () => p.createCanvas(480, 320);
    p.draw = () => {
        p.background(24);
        p.circle(p.mouseX, p.mouseY, 60);
    };
});
```

Use one visible canvas and `createGraphics()` for additional buffers.
Assets resolve relative to the sketch. Drawing and pixel operations use
CPU-backed surfaces, with a limit of 64 million (64 × 1024 × 1024) pixels
per surface or readback. Large canvases and high pixel densities can be
expensive. Use `pixelDensity(1)` to reduce the work on high-DPI displays.

The host implements a subset of browser behavior. It has no WebGL context,
HTML layout, iframe support, browser downloads, or p5.sound. Storage is
in memory for the life of the script. Hardware sensor and touch input are
not provided by this adapter. p5.js 2.x and ES module sketches are outside
the supported mode. Omit `--p5` for ordinary MGFX modules.

## Tests

```sh
./build/release/js_canvas_demo --p5 --headless --frames 5 examples/p5_js/smoke.js
python3 examples/p5_js/p5.py build/release/js_canvas_demo --test
python3 examples/p5_js/p5.py build/release/js_canvas_demo --test images loading text
```

The smoke sketch checks drawing in setup, noLoop, offscreen surfaces,
full ellipses, pixel edits and the first draw. Expect `P5 SMOKE PASS`.

The Python runner installs the pinned build, runs the smoke check, and
downloads the matching upstream test sources and fixtures along with Mocha
and Chai. It uses p5's own Sinon and assertion helpers. See `GROUPS` in
[p5.py](p5.py) for the selection. Each group runs in a fresh headless
MGFX process, with logs under `build/p5-tests`. The command exits nonzero
for failures or incomplete groups. Some tests intentionally exercise failed
asset requests and print errors even when the assertions pass.

The selection covers 2D drawing, images, fonts, math, input, utilities,
data and parts of I/O and lifecycle behavior. It excludes browser-only
visual comparisons and most WebGL and DOM suites. Some included suites
also create WebGL canvases in shared hooks. Hook failures can prevent
later tests from running. Other known differences include browser downloads,
JSONP, iframe isolation, extension hook ordering, and exact floating-point
comparisons in QuickJS.
