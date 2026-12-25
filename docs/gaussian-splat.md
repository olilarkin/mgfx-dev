# Gaussian splatting

MGFX draws a static 3D Gaussian cloud in a WebGPU render pass. It supports
perspective and orthographic cameras. The renderer follows the projection and
opacity filtering in [Gaussian Splat Lite](https://github.com/WilliamLiu-1997/Gaussian-Splat-Lite).
It uses MGFX's own WebGPU device and needs no Three.js or browser runtime.

## JavaScript

Use a GPU build of `mgfx run`. The following sketch reads a local model centered
at the origin with coordinates roughly between −1 and 1. Adjust the matrix for
other coordinates.

```js
const device = await (await navigator.gpu.requestAdapter()).requestDevice();
const surface = canvas.getContext("webgpu");
const format = navigator.gpu.getPreferredCanvasFormat();
surface.configure({ device, format });
const bytes = await (await fetch("model.ply")).arrayBuffer();
const cloud = new GaussianSplatRenderer(bytes, format);

function frame() {
    const texture = surface.getCurrentTexture();
    const { width, height } = texture;
    const encoder = device.createCommandEncoder();
    const pass = encoder.beginRenderPass({colorAttachments: [{
        view: texture.createView(), loadOp: "clear", clearValue: [0, 0, 0, 1], storeOp: "store"
    }]});
    const size = Math.min(width, height) * 0.9;
    const matrix = new Float32Array([
        size / width, 0, 0, 0,
        0, size / height, 0, 0,
        0, 0, -0.4, 0,
        0, 0, 0.5, 1
    ]);
    cloud.draw(pass, matrix, width, height);
    pass.end();
    device.queue.submit([encoder.finish()]);
    requestAnimationFrame(frame);
}
requestAnimationFrame(frame);
```

The constructor takes an `ArrayBuffer` of file bytes or a `Float32Array` of
procedural data. The optional target format defaults to the preferred canvas
format. Each procedural splat has 14 floats in this order.

| Fields | Meaning |
| --- | --- |
| x, y, z | Center in model space |
| sx, sy, sz | Nonnegative standard deviations along local axes |
| w, x, y, z | Orientation quaternion, normalized at upload |
| r, g, b, a | Straight color and opacity from 0 to 1 |

The renderer copies the data. Read `cloud.count` for the number of splats.
Use `cloud.draw(pass, matrix, width, height, scale, opacity)` to change the
size or transparency of the entire cloud. Both multipliers default to 1.
Scale is nonnegative and opacity is in [0, 1]. Call `cloud.destroy()` to drop
the model when done. Invalid input throws an error.

## C++

Include `<mgfx/mgfx_gaussian_splat.h>`. Call `mgfx::decodeGaussianSplats(bytes,
format, error)` with a byte span and `mgfx::GaussianSplatFormat::Ply` or
`mgfx::GaussianSplatFormat::Splat`. The result is a vector of
`mgfx::GaussianSplat`. You can also construct the vector directly.

```cpp
std::string error;
auto renderer = mgfx::GaussianSplatRenderer::Create(
    window->device(), window->surfaceFormat(), model, error);
if (!renderer) throw std::runtime_error(error);

window->setRenderCallback([&](WGPURenderPassEncoder pass) {
    renderer->draw(pass, modelToClip, window->pixelWidth(), window->pixelHeight());
});
```

Keep the renderer and matrix alive while the callback is installed. Release the
renderer before destroying the device. Decoding returns an empty vector and
creation returns a null pointer on failure. Both populate the error string.

## Rendering and file conventions

- Supply a column-major model-to-clip matrix with WebGPU depth from 0 at the
  near plane to 1 at the far plane. Width and height are physical pixels.
  Use one single-sampled blendable color attachment with no depth attachment.
- The CPU sorts centers back to front using a stable radix sort. Only a change
  in the matrix's depth direction requires a new sort. The GPU projects the
  rotated ellipsoids, compensates for subpixel filtering and blends premultiplied
  fragments. One model uses 48 bytes per splat in a single storage binding,
  plus 4 bytes per sorted index. The device's storage binding limit applies.
- Submit the command buffer before drawing a different view with the same
  renderer. Sorting is per renderer. Combine overlapping models in one array
  when their splats must interleave.
- Standard 3DGS PLY 1.0 supports ASCII and binary little-endian data. The first
  element must be `vertex`, with float properties `x/y/z`, `scale_0..2` (log),
  `rot_0..3` (wxyz), `opacity` (logit), and `f_dc_0..2` (base color). Extra
  scalar properties are skipped, including higher spherical harmonics.
- A raw `.splat` record contains six little-endian floats (position and linear
  scales), four RGBA bytes and four wxyz bytes centered at 128. Coordinates
  retain the source orientation.
- Compressed PLY, SPZ, SOG, RAD, streamed levels of detail and view-dependent
  color are unsupported. The renderer requires WebGPU and does not run with
  the CPU raster backend.
