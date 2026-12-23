# Recipes

Contents: [Shaders](#shaders) · [Trails](#trails) · [Text](#text) · [Images and SVG](#images-and-svg) ·
[Sound](#sound) · [Sliders and ImGui](#sliders-and-imgui) · [Widgets](#widgets) ·
[Post-processing and HUD](#post-processing-and-hud) · [Game input](#game-input) ·
[p5.js](#p5js)

For full signatures run `mgfx docs <symbol>`, for example `mgfx docs RuntimeShader`.

## Shaders

Shaders are SkSL, not GLSL or WGSL. The entry point is `half4 main(float2 p)`, `p` is in
canvas coordinates (y down), and there are no built-in uniforms: declare and set your own.

```js
const plasma = new RuntimeShader(`
    uniform float time;
    uniform float2 size;
    half4 main(float2 p) {
        float2 uv = p / size;
        float3 c = 0.5 + 0.5 * cos(time + uv.xyx * 4.0 + float3(0, 2, 4));
        return half4(c, 1);
    }
`);                                     // compile once, outside draw()

function draw(ms) {
    plasma.setUniform("time", ms / 1000);
    plasma.setUniform("size", canvas.width, canvas.height);
    ctx.fillRectWithShader(plasma, 0, 0, canvas.width, canvas.height);
    requestAnimationFrame(draw);
}
requestAnimationFrame(draw);
```

- A compile error throws with the line. A misspelt uniform name does **not**: the value
  is silently dropped.
- Return premultiplied color: for 50% red, `half4(1, 0, 0, 1) * 0.5`.
- Porting from Shadertoy: `vec2/3/4` → `float2/3/4`, `mat2` → `float2x2`, `iTime` and
  `iResolution` → your uniforms, flip y, and give `for` loops constant bounds.
- `ctx.fillWithShader(shader, path2d)` fills a shape.

## Trails

The window clears every frame, so redraw the trail from its points. Overlapping discs give a
smooth taper; separate line segments with falling alpha show seams.

```js
function drawTrail(points, width, hue) {           // points: oldest first
    for (let i = 1; i < points.length; i++) {
        const k = i / points.length;               // 0 at the tail, 1 at the head
        ctx.fillStyle = `hsla(${hue}, 90%, 60%, ${k * k * 0.25})`;
        ctx.beginPath();
        ctx.arc(points[i].x, points[i].y, (width * k) / 2, 0, Math.PI * 2);
        ctx.fill();
    }
}
function draw(ms) {
    ctx.fillStyle = "#0b0d16";
    ctx.fillRect(0, 0, canvas.width, canvas.height);
    // Positions come from a formula, so sample the recent past directly
    const at = (s) => ({ x: canvas.width / 2 + Math.cos(s * 2) * 250, y: canvas.height / 2 + Math.sin(s * 2) * 180 });
    const points = Array.from({ length: 120 }, (_, i) => at(ms / 1000 - 1.2 * (1 - i / 119)));
    drawTrail(points, 24, 190);
    requestAnimationFrame(draw);
}
requestAnimationFrame(draw);
```

When positions come from a simulation instead, push each one onto an array and drop the old
ones. Draw the head on top, with `ctx.shadowBlur` or a radial gradient for a glow.

## Text

`ctx.fillText` is fine for one-line labels, emoji included. For bold, italic, wrapping or
mixed styles use a paragraph, painted inside an animation frame:

```js
const b = new ParagraphBuilder({ textAlign: "left", maxLines: 3, ellipsis: "…" });
b.pushStyle({ fontFamily: "Georgia", fontSize: 24, color: "#ffffff", bold: true });
b.addText("Heading ");
b.pop();
b.pushStyle({ fontSize: 16, color: "#b0b8c8" });
b.addText("body text that wraps at the layout width");
const p = b.build();
p.layout(300);
// in draw(): p.paint(x, y) with the top-left corner; it follows ctx transforms
```

Colors here are `#RRGGBB` only; with alpha it is `#AARRGGBB`, alpha **first**, and anything
else (`#fff`, `rgba()`, names) draws white. To center it on (cx, cy), use `textAlign: "center"`, then
`p.layout(w)` and `p.paint(cx - w / 2, cy - p.height / 2)`. Build it once and repaint it. Call `dispose()` on paragraphs you replace.

## Images and SVG

```js
const photo = new Image();
photo.onerror = (e) => console.error(e.message);
photo.src = "assets/photo.png";           // relative to the script
// in draw():
if (photo.complete && photo.width) ctx.drawImage(photo, 0, 0, 200, 150);

const logo = SVGImage.fromString('<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 10 10"><circle cx="5" cy="5" r="4" fill="red"/></svg>');
// in draw():
ctx.drawSVG(logo, 10, 10, 70, 70);
```

`await SVGImage.load("assets/logo.svg")` loads a file.

## Sound

Sound plays in the window only. In `render` there is no audio device: `Audio.load()` logs a
warning and gives an invalid sound, and `resume()` rejects. Guard both, as here, or the
rejection fails the render.

```js
// Sound files: short effects
const hit = Audio.load("assets/hit.wav");
if (hit?.isValid) hit.play(0.8);

// Synthesis
let ac = null;
function blip(freq) {
    if (!ac) {
        ac = new AudioContext();
        ac.resume().catch(() => {});      // rejects in `mgfx render`
    }
    const t = ac.currentTime, osc = ac.createOscillator(), gain = ac.createGain();
    osc.type = "triangle";
    osc.frequency.value = freq;
    gain.gain.setValueAtTime(0.2, t);
    gain.gain.exponentialRampToValueAtTime(0.001, t + 0.2);
    osc.connect(gain).connect(ac.destination);
    osc.start(t);
    osc.stop(t + 0.2);
}
canvas.addEventListener("mousedown", () => blip(440));
```

Available nodes: gain, oscillator, stereo panner, compressor, biquad filter, analyser,
buffer source, media stream source and AudioWorklet. There is no delay, convolver or wave
shaper node. For a visualizer, connect an `AnalyserNode` and read
`getByteFrequencyData(new Uint8Array(analyser.frequencyBinCount))` each frame.

## Sliders and ImGui

`mgfx.param()` is the quickest way to make a sketch adjustable: it adds a slider in the
window and works with `--params` presets. It holds numbers only. Names start with a
letter and have no spaces (`trailLength`), the default range is 0–1, and a default outside
the range throws. Set
`mgfx.params.visible = false` to hide the panel.

For buttons, checkboxes or menus, use ImGui. Widgets return the new value:

```js
let paused = false, shape = 0, color = [0.3, 0.8, 0.7];
setImGuiRender(() => {
    if (imgui.begin("Settings")) {
        paused = imgui.checkbox("Paused", paused);
        shape = imgui.combo("Shape", shape, ["Circle", "Square"]);
        color = imgui.colorEdit3("Color", color);   // 0..1 per channel
        if (imgui.button("Reset")) mgfx.params.reset();
    }
    imgui.end();                                    // always, even if begin() was false
});
```

## Widgets

Knobs, sliders, switches, meters and scopes drawn on the canvas. Values run 0..1.

```js
const knob = mgfx.root.createKnob({ x: 300, y: 100, w: 80, h: 80 });
knob.value = 0.7;
knob.onValueChange = (v) => console.log(v);
```

See `mgfx docs MgfxContainer` for the rest.

## Post-processing and HUD

Effects apply to the whole canvas, in the window only. Add them once, not per frame:

```js
postprocess.addEffect("bloom", { threshold: 0.6, intensity: 1.5 });
postprocess.setEffectParam("bloom", "intensity", 2);   // safe to call per frame
```

| Effect | Parameters |
|---|---|
| `bloom` | threshold, intensity |
| `vignette` | intensity, radius, softness |
| `chromatic` | amount, angle |
| `colorgrade` | saturation, contrast, brightness, gamma, temperature |
| `crt` | scanlineIntensity, curvature, chromaticAberration, vignetteIntensity, flickerIntensity, noiseIntensity |
| `filmgrain` | intensity, speed, colored |
| `pixelate` | pixelSize |

Draw a score or labels on the overlay to keep them sharp. Its colors are plain strings,
with no gradients:

```js
setOverlayRender(() => {
    overlayCtx.font = "24px sans-serif";
    overlayCtx.fillStyle = "#ffffff";
    overlayCtx.fillText(`Score ${score}`, 20, 40);
});
```

Check these with `mgfx run --headless --screenshot`, and export them with `mgfx run --video`
(take the time from a frame counter: see [cli.md](cli.md#run)).

## Game input

Track held keys rather than acting on repeats, and clear them when focus is lost:

```js
const held = new Set();
canvas.addEventListener("keydown", (e) => held.add(e.key));
canvas.addEventListener("keyup", (e) => held.delete(e.key));
canvas.addEventListener("blur", () => held.clear());
// in draw(): if (held.has("ArrowLeft")) x -= 300 * dt;   if (held.has(" ")) fire();
```

Controllers use the browser's Gamepad API, polled each frame:

```js
const pad = navigator.getGamepads().find(Boolean);
if (pad) {
    const steer = Math.abs(pad.axes[0]) > 0.15 ? pad.axes[0] : 0;
    if (pad.buttons[0].pressed) jump();       // bottom face button
}
```

Keep the game rules in plain functions and state, so `--events` and `console.log` can
verify them without a display.

## p5.js

`--p5` runs ordinary p5.js **1.x** sketches (not 2.x, not ES modules). Put the library
beside the sketch, or install it there with npm:

```sh
npm install p5@1.11.11
mgfx run sketch.js --p5
```

Use `--p5-sound` for p5.sound. p5 needs the GPU window, so check it with
`mgfx run sketch.js --p5 --headless --frames 5 --screenshot out.png --diagnostics=json`.
When packaging, `--include` the p5 library explicitly. Prefer the native API for new work,
and p5 for sketches that already exist.
