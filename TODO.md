# TODO

## Skia Graphite: full-screen MSAA pass triggered by any path

`GraphiteContext::Create()` in `src/graphics/mgfx_graphite.cpp` uses default
`skgpu::graphite::ContextOptions`, i.e. `fInternalMultisampleCount = k4` and
`fMinimumPathSizeForMSAA = 0`. As a result, a single general path anywhere in a
frame (polygon fill, multi-segment stroke, `arc()`, or text large enough to be
drawn as paths, roughly >256 device px) sends the whole frame through a
full-screen 4x MSAA pass.

Measured on an M1 Pro at 3456x2234 device px (`js_canvas_demo`, 120 Hz):

- A script drawing one 40 px triangle goes from 8.3 ms to ~16.5 ms per frame.
- The cost is fixed per frame and scales with window pixels, not with how much
  is drawn, so it only shows up in large / fullscreen Retina windows
  (no penalty at 640x400).
- Not affected: 2-point line strokes (any width or cap), `fillRect` under any
  affine transform, text up to ~120 logical px.

Options to evaluate:

- Set `fMinimumPathSizeForMSAA` so small paths avoid MSAA (keep it below
  `fGlyphsAsPathsFontSize`, per the Skia header comment).
- Set `fInternalMultisampleCount = k1` to disable internal MSAA entirely.
- Look at `fInternalMSAATileSize` to bound the MSAA texture size.

Trade-offs seen in a quick experiment: both of the first two options remove the
penalty for the one-triangle case, but large paths are then rasterised on the
CPU at draw time (a path-heavy canvas script only improved from ~22 ms to
~17 ms, with script-side draw time roughly tripling), and anti-aliasing
changes for every MGFX app. Needs a visual quality check across the examples
(widgets, SVG, canvas demos) before changing the default; possibly expose it as
a `Config` / `ContextOptions` setting instead.

Workaround in the meantime: `examples/js_canvas/scripts/alpaca_tunnel.js` draws
everything as line segments and skewed rect slices to stay on the fast path.
