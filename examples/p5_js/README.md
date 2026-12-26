# p5.js on native MGFX

Run a single-file p5.js 1.x or 2.4.0 sketch with P2D or experimental WEBGL. The host uses
the actual p5.js browser build in the MGFX JavaScript engine. P2D presents a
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
it under `build/p5-tests`, and installs `p5.min.js` and `p5.sound.js` in the built
`js_canvas_scripts/p5` directory. Sketches run offline after installation.

On macOS, Windows and Linux builds with [ANGLE WebGL enabled](../three_js/README.md#experimental-webgl)
(`MGFX_ENABLE_WEBGL`, off by default), use `createCanvas(400, 300, WEBGL)` in a sketch.
Each WebGL canvas has an independent ANGLE context. This includes
`createGraphics(w, h, WEBGL)` and the replacement canvas p5 creates for
`setAttributes()`. WebGL 1 and 2 can coexist. Requesting antialiasing tries
four samples and falls back to the default configuration when unavailable.
Other context attributes are fixed. Use `pixelDensity(1)` to reduce readback
costs when presenting frames or copying canvases with `image()`.

```bash
./build/release/js_canvas_demo --p5 examples/p5_js/sketches/webgl.js
./build/release/js_canvas_demo --p5 examples/p5_js/tests/webgl_smoke.js --headless --frames 4
```

You can also launch `js_canvas_demo` without arguments. In the ImGui
**Scripts** panel, open the **Script** dropdown and choose **p5.js**
beside **WebGPU**. Select a sketch to load it with the appropriate runtime.
Hover a disabled sketch to see which dependency is missing. Use **Refresh**
after installing files while the app is running.

Move the mouse to bend the contours. Click to pause and resume. Use Ctrl+R
or Cmd+R to reload the sketch.

The [sketches](sketches/) folder also includes an interactive gallery.
Click to cycle through the three scenes or press 1, 2 or 3. Space pauses playback.

```powershell
./build/release/js_canvas_demo.exe --p5 examples/p5_js/sketches/gallery.js
```

The same folder contains the [synth](sketches/synth.js) and
[recorder](sketches/recorder.js), which use [p5.sound](#experimental-native-sound).
For the [audio comparison](sketches/compare.js), follow the
[probe instructions](../web_audio/README.md#audition-in-mgfx) to generate the WAVs
and run the copy beside them. Rerun `p5.py` after generating the two WAVs
in `build/wa` to make the comparison available in the picker.

## p5.js 2.4.0 (experimental)

Use the classic browser bundle from a p5.js 2.4.0 build. Put `lib/p5.min.js`
beside the sketch and run `mgfx run sketch.js --p5`. The installer above
continues to install 1.11.11. To check a local 2.4.0 bundle directly, run
the following from the MGFX repository root. Omit `--webgl` for builds
without ANGLE.

```sh
python3 examples/p5_js/test_startup.py build/cli/mgfx /path/to/p5.js/lib/p5.min.js --webgl
```

The check covers async global setup, a local JSON load, drawing and pixel
readback and instance resizing. With `--webgl` it also checks a WebGL scene,
context recreation, cross-canvas copies and two visible instances. The native host
disables the HTML loading overlay. On engines without Intl it provides
basic locale tag normalization to the library for translation lookup.

Use 2.x lifecycle conventions, including `await` in `async setup()` for
assets. Legacy sketches relying on `preload()` should stay on 1.11.11.
The bundled 1.x p5.sound add-on requires the old registration API and
cannot be used with 2.4.0. Use `--p5-sound` with 1.11.11 only.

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

The window starts at the size requested by `createCanvas()`. Maximizing,
restoring or dragging its edges resizes the main canvas and updates
`width` and `height`. A paused sketch redraws once. Offscreen graphics keep
their own sizes. Define `windowResized()` to manage the canvas yourself,
for example to keep a fixed aspect ratio.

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

Multiple visible canvases stack vertically in document order, aligned left.
The window fits the widest canvas and the sum of their logical heights.
Each instance keeps its canvas size during a window resize unless the sketch
changes it. Use `createGraphics()` for hidden buffers. A canvas can export
a PNG with `toDataURL()`. WebGL drawing buffers are limited to 16,777,216
pixels each.

Assets resolve relative to the sketch. Drawing and pixel operations use
CPU-backed surfaces, with a limit of 64 million (64 × 1024 × 1024) pixels
per surface or readback. Large canvases and high pixel densities can be
expensive. Use `pixelDensity(1)` to reduce the work on high-DPI displays.

The host implements a subset of browser behavior. It has no HTML layout,
iframe support or browser downloads. For p5.sound, use the
[optional LabSound build](#experimental-native-sound). Storage is
in memory for the life of the script. Hardware sensor and touch input are
not provided by this adapter. ES module sketches are outside the
supported p5 mode. Omit `--p5` for ordinary MGFX modules.

## Official gallery

After the quick start, install Pillow in your Python environment and run
the [p5.js examples](https://p5js.org/examples/) against the same executable.
Use a LabSound build for the sound category.

```powershell
python examples/p5_js/official.py build/release/js_canvas_demo.exe
./build/release/js_canvas_demo.exe --p5 build/official-p5/Angles-And-Motion-Sine-Cosine/sketch.js
```

The runner verifies the pinned English website sources and local assets,
then launches each unchanged sketch in a separate headless process. Pass
`--prepare` to fetch and verify without running sketches. Open
`build/official-p5/report.html` for screenshots, logs and links to the source.
The command exits nonzero for diagnostics, process failures, timeouts or
missing captures. A rendered result means the capture has multiple RGB
values and no detected errors or warnings. Solid frames may need input.
This check uses dummy audio and camera drivers and cannot establish
visual fidelity, interactivity or audible playback.

The host recognizes website paths starting with `/assets/` as local
to the sketch. In 1.x it also bridges a few newer conventions such as awaiting
image, font, data and sound loaders in a global async setup function.
Accessibility markup is available for p5's internal lookups only.

## Tests

```sh
./build/release/js_canvas_demo --p5 --headless --frames 5 examples/p5_js/tests/smoke.js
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

## Experimental native sound

Enable LabSound in an existing native build. The first configure downloads
pinned LabSound and libnyquist archives. SDL handles audio devices, so MGFX
skips LabSound's hardware backends. The option defaults to off.

```powershell
cmake -S . -B build/release -DMGFX_ENABLE_LABSOUND=ON
cmake --build build/release --target js_canvas_demo
python examples/p5_js/p5.py build/release/js_canvas_demo.exe --test-sound
./build/release/js_canvas_demo.exe --p5-sound examples/p5_js/sketches/synth.js
```

Hold and drag across the keys to play. Space cycles the waveform. The trace
comes from p5.FFT. For microphone recording run

```powershell
./build/release/js_canvas_demo.exe --p5-sound examples/p5_js/sketches/recorder.js
```

Click to record, then click again to stop or wait five seconds. Click to
play the take and press R to record again. The take stays in memory. The
example opens the microphone only on request, stops the track after each
take and never monitors the live signal through the speakers. Run trusted
sketches only. Scripts can request SDL capture directly subject to OS permissions.

`--test-sound` uses SDL dummy devices. It tests pitch changes, silence, buffer
loops, suspend/resume/close, input selection and track shutdown. A generated
24 kHz WAV exercises loadSound, resampling, playback position, amplitude,
recording, end events and a custom processor with a gain control.

`--p5-sound` implies `--p5` and loads the original 1.11.11 p5.sound add-on.
Use `userStartAudio()` or `getAudioContext().resume()` to start output.
Plain MGFX scripts can also use `new AudioContext()` with this build option.
Each context starts suspended. A worker renders 128-frame stereo blocks at
48 kHz into an SDL stream. Reuse nodes in long-running sketches because the
prototype retains them until the context closes or the script reloads.

The subset includes oscillators, gain automation, stereo panning, biquad
filters, compression, mono/stereo PCM buffers and analysers up to 2048 points.
Use loadSound in preload to load a file relative to the sketch. The native
decoder accepts WAV, MP3, Ogg Vorbis and FLAC bytes and converts mono or
stereo PCM to 48 kHz. Decoding large files can block the sketch.

The original p5.sound worklets drive p5.Amplitude, p5.SoundRecorder and
p5.SoundFile playback position. Each active processor runs in its own JS
engine on the render worker. Standalone scripts can load self-contained
worklet files or Blob URLs via audioWorklet.addModule. Use zero or one
input, one mono or stereo output, simple JSON messages and block-rate
parameter values. The worker can send ArrayBuffers back to the sketch.
The host polls messages on the UI event loop, which also runs Tone's clock.

This experimental implementation allocates during rendering and can glitch
under load. It lacks ES module imports in worklets, sample-accurate worklet
parameter automation, offline contexts and browser-based file downloads
(including saveSound). See the [standalone engine comparison](../web_audio/)
for the separate Rust and LabSound probes.
