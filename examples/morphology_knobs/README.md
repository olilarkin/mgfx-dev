# Knob designer

Build and launch the desktop editor from the project root.

```sh
cmake --build build/release --target morphology_knob_demo
./build/release/morphology_knob_demo
```

The example requires Graphite. Enable ImGui for the inspector. Export commands use Skia raster and work without a display or GPU.

## Explore

- **Gallery** filters all 84 factory outlines and the current procedural shape. Scroll to page through results and click a silhouette to edit it.
- **Designer** shows the live control and 32, 48, 64 and 128 logical pixel previews when space permits. Drag vertically, use the wheel or press arrow keys. Hold Shift or Alt for fine control.
- **Compare** keeps A editable. Pin a snapshot into B or C, then edit A. Drag any sample to change all three values. A supplies the preview light direction, elevation and ambient level. Recall a snapshot to restore its saved settings.
- **Shape** controls the perimeter, skirt, grip, cap and pointer. A notch removes material. Lines, arrows and dots are detail paths. Blend interpolates the signed distances of the two solid silhouettes. Intermediate shapes have one body layer. Use the indicator or arc in **Marks** to keep the value visible. The endpoints retain their original layers.
- **Material** edits one layer at a time. Solid layers inherit the body unless overridden. Choose a negative relief for a recessed surface or use the detail shortcuts for engraving, paint and illumination. A flat body disables all material shading. Acrylic uses simulated studio reflections and transparency.
- **Light** supports dragging the lamp around the dome. Moving toward the centre increases elevation. The lamp stays fixed as the knob rotates.
- **Variations** generates repeatable combinations from a seed. Lock geometry, finishes or lighting before generating. Undo and redo cover design changes, including preset loads. Preview size, value, background and comparison slots are local to the editor.

## Reuse a design

Desktop **Presets and export** offers JSON load/save, a C++ factory on the clipboard, unrotated SVG geometry and a transparent vertical PNG filmstrip. SVG contains flat path colours. Use PNG for the rendered finishes, shadows, indicator and arc. Leave margin with Body scale for large shadows.

```sh
demo=./build/release/morphology_knob_demo
"$demo" --seed 23 --save /tmp/knob.json
"$demo" --load /tmp/knob.json --svg /tmp/knob.svg --cpp /tmp/knob.cpp
"$demo" --load /tmp/knob.json --filmstrip /tmp/strip.png --steps 101 --knob-size 128
"$demo" --morphology 43 --material 6 --value 0.65 --filmstrip /tmp/one.png --steps 1
```

Export options exit before window creation. Frames run from minimum to maximum inclusive. One frame uses the given value. Limits are 8 to 2048 pixels per frame, 1 to 512 frames and 32 megapixels total.

In C++, include `<mgfx/mgfx_knob_design.h>`. Call `mgfx::KnobDesign::fromJSON(text)`, check the result, then call `result->apply(knob)` on a `mgfx::MorphologyKnob`. Applying a design leaves the parameter value unchanged. Use `apply(knob, false)` for material-only edits.

In JavaScript, pass the saved JSON string or a partial object to `mgfx.root.createMorphologyKnob`. Use `setDesign` to replace it later. See [the linked pair example](../js_canvas/scripts/morphology_knobs.js) and [the declarations](../../types/mgfx.d.ts).

```js
const knob = mgfx.root.createMorphologyKnob({
    x: 20, y: 20, w: 160, h: 160,
    design: {
        procedural: { numTeeth: 16, capRadius: 0.7, pointer: 3, pointerInset: 0.4 },
        body: { preset: 4 }, cap: { preset: 2 }, detail: { preset: 11 },
        showArc: true
    }
});
knob.value = 0.65;
```

Version 1 uses numeric ARGB colours and zero-based morphology indices in [factory order](../../include/mgfx/mgfx_knob_morphology_enum.inc). Use −1 for procedural. Pointer IDs 0–4 are none, notch, line, dot and arrow. Finish IDs 0–11 are flat/inherit, plastic, brushed aluminium, chrome, rubber, anodized, cream, Bakelite, acrylic, knurled, grooved and illuminated. A preset initializes the material before any supplied overrides. JSON stores the design independently of its display and current parameter value.

## Verify

With `MGFX_BUILD_TESTS=ON`, build `knob_design_test` and run `ctest --test-dir build/release -R knob_design --output-on-failure`. Pass a path prefix to the test executable to save all three canvas views, for example `./build/release/knob_design_test /tmp/view-`.
