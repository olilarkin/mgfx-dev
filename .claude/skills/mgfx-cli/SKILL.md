---
name: mgfx-cli
description: Create, run, debug, render and package JavaScript or TypeScript sketches with the `mgfx` command-line tool. Use this skill whenever someone wants to make something that runs with mgfx, such as an animation, game, visualizer, generative art, shader, audio toy, control panel or screen saver, or mentions `mgfx run`, `mgfx init`, `mgfx render`, `mgfx compile`, `mgfx test`, a `sketch.js` for mgfx, exporting a sketch to PNG, MP4 or GIF, or turning a sketch into a standalone app. Use it even if they only say "make me a sketch" in a folder containing `mgfx.d.ts`. It is for people who have the mgfx executable and need no MGFX source checkout. It is not for C++ apps or changes to MGFX itself.
---

# Writing sketches for the mgfx CLI

`mgfx` is a single executable that runs a JavaScript file in a native window. Scripts get
a Canvas 2D context, shaders, audio, input, sliders and WebGPU as globals. There is no
browser, HTML page or Node, and nothing to install or import.

The API looks like a browser's, but it is a subset. Many of the gaps are **silent**: an
unsupported color draws black and a missing canvas property does nothing. Code that would
be right in Chrome can therefore run without errors and draw the wrong thing, so look at
a rendered image before you call a sketch finished.

## Workflow

1. **Find the tool.** Run `mgfx --version`. If it is not on PATH, ask where it is (in an
   MGFX checkout, `build/cli/mgfx`). Run `mgfx capabilities --json` before relying on
   optional features: MIDI, Ableton Link, video playback, camera, WebGL and Web Audio
   vary by build.
2. **Start a project.** `mgfx init my-sketch` creates a new folder with `sketch.js`,
   `mgfx.d.ts` and `jsconfig.json`. Add `--ts` for TypeScript. It refuses an existing
   folder; there, write `sketch.js` yourself and run `mgfx types > mgfx.d.ts`.
3. **Look APIs up instead of guessing.** `mgfx types > mgfx.d.ts` writes every declaration
   for the installed version; search that file for a method or property. `mgfx docs NAME`
   prints one top-level symbol (`mgfx docs RuntimeShader`, not `docs setUniform`), without
   inherited members. If a name isn't in `mgfx.d.ts`, assume it doesn't exist.
4. **Write the sketch**, starting from the skeleton below.
5. **Check it without a window**, then open the images and look at them:
   ```sh
   mgfx render sketch.js --time 0 -o t0.png
   mgfx render sketch.js --time 2 -o t2.png
   ```
   Two times show whether it moves. `render` exits nonzero on a script error. For
   interaction, replay input (see [references/cli.md](references/cli.md)).
6. **Check it on the GPU too.** The two backends differ in ways that matter (see below),
   and the window is what the user will see:
   ```sh
   mgfx run sketch.js --headless --frames 10 --screenshot gpu.png --diagnostics=json
   ```
   Keep `--diagnostics=json`. Without it, a GPU run prints errors thrown while drawing but still exits 0.
   ImGui panels, including the param sliders, never appear in screenshots or recorded
   video. Tell the user you couldn't see them rather than hunting for a fault.
7. **Hand it over** with the command to run it. If `features.liveReload` is true, use
   `mgfx run sketch.js --live` to keep parameter values and named simulation data across
   edits. For example, `const sim = mgfx.state("sim", () => ({x: 0}))` keeps changes to
   `sim.x`. Use plain data or typed arrays and rebuild listeners and resources on load.
   For a fresh start on entry edits, use `--watch`. Use `--headless --frames N` for
   unattended checks.

## Skeleton

```js
const speed = mgfx.param("speed", { default: 1, min: 0, max: 5 }); // gives the user a slider

canvas.addEventListener("keydown", (e) => {
    if (e.key === "Escape") window.close();
});

let last = 0, t = 0;
function draw(ms) {
    const { width, height } = canvas;       // read every frame: the window can be resized
    t += Math.min((ms - last) / 1000, 0.05) * speed.value;   // no jump when speed changes
    last = ms;

    ctx.fillStyle = "#14161f";              // repaint everything, every frame
    ctx.fillRect(0, 0, width, height);

    ctx.fillStyle = "hsl(170, 60%, 55%)";
    ctx.beginPath();
    ctx.arc(width / 2 + Math.cos(t) * width * 0.25, height / 2, 40, 0, Math.PI * 2);
    ctx.fill();

    requestAnimationFrame(draw);
}
requestAnimationFrame(draw);
```

- Draw, set `ctx` state and call `measureText()` inside `requestAnimationFrame`, not at the
  top level of the script. In the window, top-level drawing and state are lost and
  `measureText()` returns undefined.
- Set the font, colors and transform you need in every frame, for the reason below.
- Take motion from `ms`, not a fixed step per frame, so speed is the same at any refresh
  rate and in exported video. Cap the difference between frames, because the first frames
  can take long. For an exact loop, skip the accumulator and compute the position from `ms`.
- Coordinates are logical pixels, and `canvas.width` is too. Don't multiply by
  `devicePixelRatio`; HiDPI is handled for you.
- The default size is 800 × 600. Set it with `--width`/`--height`, or from the script with
  `window.width = 960` (windowed only; `render` takes its size from the flags alone).

## The two backends

| | `mgfx render`, `test`, `run --backend raster` | `mgfx run` (GPU window) |
|---|---|---|
| Needs a display/GPU | No | Yes, even with `--headless` |
| **Pixels between frames** | **Kept** | **Cleared** |
| **`ctx` state between frames** (font, fill, transform...) | **Kept** | **Reset to defaults** |
| Clock | Virtual and repeatable | Real time |
| Canvas 2D, SkSL shaders, SVG, images, widgets, overlay | Yes | Yes |
| GPU window only: post-processing, ImGui, param sliders, WebGPU, WebGL, p5, extra windows, sound | No | Yes |

The two bold rows catch people out, because the sketch looks right in `render` and wrong in
the window. Setting `ctx.font` once at startup gives tiny default text. The classic trail
effect, painting a translucent rectangle over the previous frame, shows no trails; redraw
recent positions each frame instead (see Trails in the recipes).

In `render`, ImGui and post-processing calls are ignored rather than failing, so a
passing render says nothing about them. There is no audio device there
either, so `audioContext.resume()` rejects, and an unhandled rejection fails the render.
Write `ac.resume().catch(() => {})`.

## Where it differs from a browser

| Don't rely on | What happens | Do this |
|---|---|---|
| `hsl(200 80% 50%)`, `oklch()`, most named colors (`tomato`, `gold`, `brown`...) | Draws **black** | Hex, `rgb()`/`rgba()`, or `hsl()`/`hsla()` **with commas** |
| `ctx.filter`, `letterSpacing` | Ignored | A shader, `postprocess`, or `TextStyle` in a `Paragraph` |
| `fill("evenodd")`, `path.fillType` when filling | Always nonzero, so holes fill in | Draw the inner contour in the opposite direction; for rings use a thick `stroke()` |
| `roundRect(..., [a, b, c, d])` | Square corners | One radius for all corners |
| `bold`/`italic` in `ctx.font` with `fillText` | Regular weight | `ParagraphBuilder` with `bold: true` |
| `monospace`, `serif`, font lists (`Menlo, monospace`) | Default sans font | One real installed family; see `FontManager.enumerateFamilies()` |
| `measureText()` font metrics | No font bounding box | Use `width` and `actualBoundingBoxLeft/Right/Ascent/Descent` on `ctx` |
| `getImageData`, `putImageData`, `createConicGradient`, `isPointInPath` | Throws | `loadImageData(path)` for reading image files, shaders for pixels, `Path2D.contains(x, y)` for hit tests |
| Offscreen 2D canvas (`OffscreenCanvas`, `createElement("canvas").getContext("2d")`) | Null or throws | Redraw each frame, or use a shader |
| `event.offsetX`, `event.code` | Undefined | `clientX`/`clientY`, `event.key` (Space is `" "`) |
| `localStorage`, `alert`, `Worker`, `WebSocket`, `structuredClone`, `Intl`, `crypto`, `require`, `process` | Not defined | Plain JavaScript. Scripts have no way to save data files |
| `import data from "./x.json"` | Syntax error | `await (await fetch("x.json")).json()` |

The safe named colors are black, white, red, green, blue, yellow, cyan, aqua, magenta,
fuchsia, orange, purple, pink, gray/grey, silver, maroon, olive, lime, teal, navy and
transparent.

ES modules, top-level `await`, `setTimeout`, promises and `fetch` of local files work.
Image, `fetch` and import paths are relative to the **script**, not the current folder.

## Going further

- [references/cli.md](references/cli.md): every command, with options. Read it to export
  video or GIF, replay input, write visual tests, use presets, or package an app, bundle
  or screen saver.
- [references/recipes.md](references/recipes.md): tested code for shaders, trails, text,
  images, sound, sliders, widgets, post-processing, game input and p5.js. Read the matching
  section before using one of those features.
