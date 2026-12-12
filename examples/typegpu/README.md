# TypeGPU on native MGFX

Build `js_canvas_demo` with JavaScript and Graphite enabled. From the repository
root, use Node 24 and npm to build the examples.

```sh
npm ci --prefix examples/typegpu
npm run build --prefix examples/typegpu
./build/release/js_canvas_demo examples/typegpu/dist/rendering/trippy-raymarching.js --width 700 --height 700
```

Move the pointer over the ray-marched scene. For the other examples, replace
`rendering/trippy-raymarching.js` with a path below. A square window works best
for examples that force a square drawing buffer.

| Script under `dist/` | What to try |
| --- | --- |
| `simple/triangle.js` | Resize the window to redraw the gradient triangle |
| `simple/square.js` | Indexed drawing with interpolated vertex colors |
| `simple/gradient-tiles.js` | Change the horizontal and vertical tile counts |
| `simple/stencil.js` | Watch a rotating triangle clipped by a stencil mask |
| `rendering/trippy-raymarching.js` | Move the pointer or adjust sphere spacing |
| `rendering/xor-dev-centrifuge-2.js` | Adjust the tunnel depth and zoom |
| `simulation/boids.js` | Press 1 to randomize, 2–6 for presets and 7–0 for palettes |
| `simulation/confetti.js` | Press 1 to launch more confetti |

The MGFX controls adapter initializes the examples with the documentation
site's defaults. Up and Down select a numeric slider, Left and Right change
it, and the terminal prints the value. Buttons use the number row. Color
and vector controls keep their initial values.

## Build your own script

Start with [the triangle](upstream/simple/triangle/index.ts). Pass the entry
file relative to `examples/typegpu` or use an absolute path.

```sh
npm run build --prefix examples/typegpu -- upstream/simple/triangle/index.ts
./build/release/js_canvas_demo examples/typegpu/dist/custom.js
```

The esbuild plugin `unplugin-typegpu` transforms shader functions, including
`'use gpu'` directives, and bundles TypeGPU into an ES module. MGFX runs that
file in QuickJS using the native Dawn device. Rebuild after edits and press
Ctrl+R (Cmd+R on macOS) to reload. The build skips TypeScript type checking.
Scripts that depend on the docs site's assets, HTML or extra browser APIs
may require adaptation.

## Verification and source

`npm test --prefix examples/typegpu` rebuilds all eight examples, renders 30
frames each headlessly and checks for runtime errors and solid-color output.
The test prints the screenshot directory. Set `MGFX_JS_CANVAS` to an absolute
executable path to test a different build.

The eight `index.ts` files are from [Software Mansion's TypeGPU examples](https://github.com/software-mansion/TypeGPU/tree/0f0111dd20edd09634dfdc3fe5a900f72ca0ff92/apps/typegpu-docs/src/examples)
under the [MIT license](upstream/LICENSE). The local
[`defineControls.ts`](upstream/common/defineControls.ts) supplies the host controls.
