# TypeScript sketches

From the repository root, build the CLI with `make cli` if needed. Compile the sketches with TypeScript, then run Koi pond, Spiral or The Long Way Up. For Mycelium, use the direct TypeScript command below.

```sh
npx --yes --package typescript@5.9.3 tsc -p examples/typescript
build/cli/mgfx run build/typescript/koi.js --width 960 --height 640
build/cli/mgfx run build/typescript/sketch.js
build/cli/mgfx run build/typescript/escher.js --width 1000 --height 750
```

- [Koi pond](koi.ts) uses typed fish, steering, animated Bézier paths and clipping. Click to attract the fish for five seconds, drag to move the ripple and press Space to pause or resume.
- [The Long Way Up](escher.ts) follows a red-cloaked walker around an Escher-inspired staircase. Four projected flights rise back to the starting point in a 24-second loop. Canvas2D draws the architecture and a small SkSL shader adds paper grain. Press Space to pause, R to reverse or drag horizontally to scrub.
- [Spiral](sketch.ts) is a short introduction to gradients, events and animation. Move the pointer to bend the spiral and press Space to reverse it.
- [Mycelium](mycelium/main.ts) is a slime mould of two million agents in WebGPU compute, split over several modules, with a generative score whose notes send shock waves through the colony. Type a word and the colony grows into it (Escape clears it). Drag to stir, press 1–5 to choose a scene and Tab for the sliders. It needs the GPU backend, and esbuild because it has several modules (see below).

For live editing, run the compiler with `--watch` and add `--watch` to the corresponding `mgfx run` command in another terminal. The project's [tsconfig.json](tsconfig.json) includes the native [MGFX declarations](../../types/mgfx.d.ts) and writes JavaScript to `build/typescript`.

## Run TypeScript directly

With esbuild on PATH (or set `MGFX_ESBUILD` to its executable), the CLI also
accepts the source directly. Use `tsc` separately to check types.

```sh
build/cli/mgfx run examples/typescript/koi.ts
build/cli/mgfx run examples/typescript/escher.ts --width 1000 --height 750
build/cli/mgfx render examples/typescript/koi.ts --width 960 --height 640 --duration 10 --fps 60 -o koi.mp4
```

Mycelium uses the GPU, so record it with `run`. Its `offline` parameter advances exactly 1/60 s per frame.

```sh
build/cli/mgfx run examples/typescript/mycelium/main.ts --width 1280 --height 800
echo '{"offline":1,"volume":0}' > record.json
build/cli/mgfx run examples/typescript/mycelium/main.ts --headless --width 1280 --height 800 --params record.json --frames 5400 --video mycelium.mp4 --video-scale 2
build/cli/mgfx compile examples/typescript/mycelium/main.ts -o build/mycelium
```

Movie output with `render` also requires ffmpeg. For PNG frames use `-o 'koi-{frame}.png'`.

## Render a frame without a display

```sh
build/cli/mgfx run build/typescript/koi.js --backend raster --width 960 --height 640 --frames 45 --screenshot koi.png
```

For a standalone project, see [the CLI guide](../../cli/README.md#typescript-and-javascript-editors).
