# MGFX examples

These are in the development repository only: `scripts/publish-release.py` leaves
them out of the published sources. `make release` builds them into
`build/release`, and [AGENTS.md](../AGENTS.md) lists them all.

```bash
./build/release/gaussian_splat_demo  # Orbit a procedural knot or load a 3DGS PLY or .splat file
./build/release/triangle_demo      # WebGPU triangle with drag-to-move, scroll-to-zoom
./build/release/honey_demo         # Pour honey with a draggable dipper (WebGPU compute)
./build/release/skia_demo          # Skia 2D graphics demo
./build/release/event_viewer       # Event testing/debugging
./build/release/dialogs_test       # Native dialog testing
./build/release/multiwindow_demo   # Multi-window support demo
```

## Gaussian splats

Run the [native viewer](gaussian_splat/) with no arguments to see a braided
trefoil, or pass a local model. Drag to orbit, scroll to zoom and press **R**
to reset the camera. Use `--yaw` and `--pitch` in degrees and `--zoom` for
a repeatable view.

```bash
./build/release/gaussian_splat_demo --model scan.ply --pitch 180
./build/release/gaussian_splat_demo --model scan.splat --yaw 45 --zoom 1.2
./build/release/js_canvas_demo examples/webgpu_js_demo/gaussian_splat.js
```

The [JavaScript galaxy](webgpu_js_demo/gaussian_splat.js) creates its own
splats. See [the renderer guide](../docs/gaussian-splat.md) for matrix and
file conventions.

### Comparing the depth sorters

Use `--sort auto` (default), `--sort cpu` or `--sort gpu` in the viewer.
Run the native comparison offscreen with a scan or seeded synthetic data.

```bash
./build/release/gaussian_splat_demo --compare-sorts --model scan.splat --frames 72
./build/release/gaussian_splat_demo --compare-sorts --count 1000000 --frames 72
```

The comparison checks the full index order against the CPU path for three
axis directions and an all-tied case. It then warms up both backends and
times five orbits per backend, alternating which runs first. Each orbit uses
the same camera matrices, with a new direction every frame. `--frames` sets
views per orbit (default 48, minimum 2). The reported pixel dimensions include
display scaling.

The first timing covers sorting through availability of the index buffer,
including the CPU backend's upload. The second includes offscreen rendering.
Both report the median elapsed milliseconds per frame across batches and
wait for queue completion at batch boundaries. Presentation, model loading,
pipeline creation and validation readback are outside the timed interval.
See [benchmark results on Apple M5 Max](gaussian_splat/benchmark.md).

## Honey

Run `./build/release/honey_demo` and drag the dipper to draw a ribbon of honey.
Release it to resume the automatic pour. Right-drag through the pool to stir.
Press **1**, **2**, or **3** for runny, classic, or thick honey. **P** stops or
restarts the pour, **Space** pauses, **R** resets the fluid, **F** toggles
fullscreen and **Esc** quits.

The [WebGPU compute shader](honey/resources/fluid.wgsl) transfers mass and momentum
between 65,536 particles and a 3D grid at 120 steps per simulated second. The
oldest particles return to the dipper so the pour can run indefinitely. The
[renderer](honey/resources/honey.wgsl) traces a smooth surface through the density
field and uses the distance light travels through the honey to colour it.

To watch the stream break away and settle, run `./build/release/honey_demo --no-pour`.
Use `--viscosity 1`, `2` or `3` to choose the starting viscosity.

## Web examples

The [Web examples workflow](../.github/workflows/web-examples.yml) publishes the public site
from `main` using GitHub Pages with GitHub Actions as its source.

Run `make web-serve-examples` to preview locally. To stage the same files as CI, run
`make web-release` followed by
`cmake --install build/web-release --component web-examples --prefix "$PWD/build/site"`.
Each example registered with `configure_emscripten_target` is included automatically.
Run `make web-sketches` first (it needs npm) to include the TypeScript, TypeGPU and Three.js sketches,
and those of [mgfx-examples](https://github.com/olilarkin/mgfx-examples). It takes the main branch of that
repository, or a checkout given with `MGFX_EXAMPLES=path`. The site picks up a change there when the workflow
runs next: on a push to `main` here, or started by hand.

## JavaScript and TypeScript

- [Sketches](js_canvas/scripts/) for `js_canvas_demo` or `mgfx run`, such as `js_canvas/scripts/breakout.js`
- [TypeScript sketches](typescript/README.md), including [one with parameters](typescript/sketch.ts). Try it with `--params`.
- [p5.js on native MGFX](p5_js/README.md)
- [Three.js on native WebGPU](three_js/README.md), including an animated example with OrbitControls
- [TypeGPU on native WebGPU](typegpu/README.md), with eight upstream examples

After changing the runtime declarations, run `tsc -p examples/js_canvas/jsconfig.json`
and `tsc -p examples/typescript` as well as `tsc -p tests/types`.

## Tidal: MIDI and Ableton Link

[Tidal](js_canvas/scripts/midi.js) works with or without MIDI hardware.

```sh
make release ABLETON_LINK=1 MIDI=1
./build/release/js_canvas_demo examples/js_canvas/scripts/midi.js
```

Play a chord to replace the preview. Velocity sets ribbon brightness, CC 1
changes the waves and pitch bend moves them vertically. The computer keys
`A S D F G H J K` play C4 through C5. Space brings back the preview.
Press `R` to retry an unavailable MIDI input.
The keyboard also works in builds without MIDI.

Press **L** to join or leave a Link session. The four markers show the current
beat in a four-beat cycle. **−/+** changes tempo for the session. **P** toggles
transport and **Y** enables or disables sharing start/stop changes. Link's beat
timeline keeps advancing while stopped. Tidal uses the phase for motion and
the transport for the brightness pulse.

**Flashing lights** — press **T** to toggle a beat-synced strobe. It starts
off and switches off when the window loses focus. The first beat of each
four-beat cycle gets a stronger burst. Above 150 BPM the effect skips beats.
With start/stop sync enabled, the strobe waits for playback.

## Audiovisual demos

Some pieces use rapid flashes and high-contrast patterns. Start at a moderate volume.

With a native release build configured for Graphite and AudioPlayer, build all four pieces together.

```sh
cmake --build build/release --target infinite_demo rotor_demo signal_demo vortex_demo
```

Run a binary from `build/release`. Space pauses playback, F toggles fullscreen and Esc exits.

| Demo | What to look for |
| --- | --- |
| [infinite_demo](infinite/) | A ball climbs a Penrose triangle as a Shepard tone rises. |
| [rotor_demo](rotor/) | Synthesized percussion drives a machine of moving metal panels. |
| [signal_demo](signal/) | Press 1–4 to switch between four studies in sound and motion. |
| [vortex_demo](vortex/) | A stereo score twists two spirals in a 32-second loop. |

Three JavaScript demos use the [MGFX CLI](../tools/cli/README.md) with LabSound enabled.

- Run [AV Sync](js_canvas/scripts/av_sync.js) with `./build/cli/mgfx run examples/js_canvas/scripts/av_sync.js` to see how a looping audio buffer drives the visuals.
- Run [Spatial Audio](js_canvas/scripts/spatial_audio.js) with `./build/cli/mgfx run examples/js_canvas/scripts/spatial_audio.js` and headphones to move three sounds around a room.
- [Prism](prism/) combines Three.js and a synthesized score. It also requires WebGL. Follow the Windows export instructions to build the executable or render the film.

## Video

[video_demo](video) plays a movie and draws it with its aspect ratio preserved.
