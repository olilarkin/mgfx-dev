# TypeScript sketches

From the repository root, build the CLI with `make cli` if needed. Compile the sketches with TypeScript, then run any of them.

```sh
npx --yes --package typescript@5.9.3 tsc -p examples/typescript
build/cli/mgfx run build/typescript/koi.js --width 960 --height 640
build/cli/mgfx run build/typescript/sketch.js
build/cli/mgfx run build/typescript/escher.js --width 1000 --height 750
```

- [Koi pond](koi.ts) uses typed fish, steering, animated Bézier paths and clipping. Click to attract the fish for five seconds, drag to move the ripple and press Space to pause or resume.
- [The Long Way Up](escher.ts) follows a red-cloaked walker around an Escher-inspired staircase. Four projected flights rise back to the starting point in a 24-second loop. Canvas2D draws the architecture and a small SkSL shader adds paper grain. Press Space to pause, R to reverse or drag horizontally to scrub.
- [Spiral](sketch.ts) is a short introduction to gradients, events and animation. Move the pointer to bend the spiral and press Space to reverse it.

For live editing, run the compiler with `--watch` and add `--watch` to the corresponding `mgfx run` command in another terminal. The project's [tsconfig.json](tsconfig.json) includes the native [MGFX declarations](../../types/mgfx.d.ts) and writes JavaScript to `build/typescript`.

## Run TypeScript directly

With esbuild on PATH (or set `MGFX_ESBUILD` to its executable), the CLI also
accepts the source directly. Use `tsc` separately to check types.

```sh
build/cli/mgfx run examples/typescript/koi.ts
build/cli/mgfx run examples/typescript/escher.ts --width 1000 --height 750
build/cli/mgfx render examples/typescript/koi.ts --width 960 --height 640 --duration 10 --fps 60 -o koi.mp4
```

Movie output requires ffmpeg. For PNG frames use `-o 'koi-{frame}.png'`.

## Render a frame without a display

```sh
build/cli/mgfx run build/typescript/koi.js --backend raster --width 960 --height 640 --frames 45 --screenshot koi.png
```

For a standalone project, see [the CLI guide](../../cli/README.md#typescript-and-javascript-editors).
