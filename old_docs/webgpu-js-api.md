# MGFX WebGPU JavaScript API Reference

This document describes the WebGPU JavaScript bindings available in MGFX's `js_canvas_demo` and related JavaScript-enabled applications.

## Browser Compatibility

The MGFX WebGPU JS API closely follows the [W3C WebGPU specification](https://www.w3.org/TR/webgpu/), with some differences due to the native implementation. Code written for MGFX can often run in browsers with minimal changes, and vice versa.

### Compatibility Matrix

| Feature | Browser WebGPU | MGFX WebGPU | Notes |
|---------|---------------|-------------|-------|
| `navigator.gpu.requestAdapter()` | ✅ | ✅ | Returns shared Dawn adapter |
| `adapter.requestDevice()` | ✅ | ✅ | Returns shared Dawn device |
| `canvas.getContext('webgpu')` | ✅ | ✅ | |
| Render pipelines | ✅ | ✅ | Full vertex buffer support |
| Compute pipelines | ✅ | ✅ | Full storage buffer support |
| Depth/stencil | ✅ | ✅ | All compare/stencil ops |
| MSAA | ✅ | ✅ | 1x and 4x sample counts |
| Multiple render targets | ✅ | ✅ | |
| Texture sampling | ✅ | ✅ | |
| Storage textures | ✅ | ✅ | |
| Buffer mapping | ✅ | ✅ | mapAsync/getMappedRange/unmap |
| `device.createTextureFromImage()` | ❌ | ✅ | MGFX extension |
| `Offscreen3DTexture` | ❌ | ✅ | MGFX extension for Skia integration |
| Query sets | ✅ | ❌ | Not implemented |
| Indirect draw/dispatch | ✅ | ❌ | Not implemented |
| Render bundles | ✅ | Partial | Records and replays JavaScript commands. Indirect draws are unsupported. |
| `requestAnimationFrame` | ✅ | ✅ | Callbacks run when the MGFX host advances a frame. |

### Key Differences from Browser WebGPU

1. **Shared Device**: MGFX uses a single shared WebGPU device (Dawn) for the entire application. The `requestAdapter()` and `requestDevice()` calls return handles to this shared instance.

2. **Buffer mapping** returns a Promise on both platforms. Native builds complete the mapping synchronously. Emscripten builds poll for completion. Await `buffer.mapAsync()` before reading the mapped range.

3. **Device limits**: MGFX exposes `maxTextureDimension2D`, `maxComputeWorkgroupsPerDimension` and `maxUniformBufferBindingSize` on the adapter and device.

4. **MGFX Extensions**: Additional APIs for Skia integration (`Offscreen3DTexture`) and convenience functions (`createTextureFromImage`).

5. **Canvas Integration**: When `canvas.getContext('webgpu')` is called, Skia/Canvas2D rendering is disabled for that frame to avoid command buffer conflicts.

---

## Asset loading

Native JavaScript can load binary resources without converting them to arrays of numbers.

```js
const controller = new AbortController();
const request = new Request('res://textures/paint.png', { signal: controller.signal });
const response = await fetch(request);
if (!response.ok) throw new Error(`Asset load failed (${response.status})`);
const image = await createImageBitmap(await response.blob());
const size = [image.width, image.height];
const texture = device.createTexture({
    size, format: 'rgba8unorm',
    usage: GPUTextureUsage.TEXTURE_BINDING | GPUTextureUsage.COPY_DST
});
device.queue.copyExternalImageToTexture({source: image}, {texture}, size);
image.close();
```

- `fetch` accepts a string, URL or Request for GET or HEAD. Relative paths and `res://` use the host's ResourceManager. Local reads run on the script thread. A missing file returns 404. Transport errors and aborts reject the promise.
- HTTP(S) uses WinHTTP on Windows and libcurl when found by CMake on other native platforms. Transport workers hand complete responses back through the JS timer pump. An embedding host must keep calling `processTimers()`. Cancellation rejects the promise and requests worker shutdown. A pending native read can take until its timeout to stop.
- Use `response.headers`, `ok`, `status`, `statusText` and `url` to inspect results. Consume a body once with `arrayBuffer()`, `bytes()`, `blob()`, `text()` or `json()`. Clone a buffered response before consumption to read twice. The reader and ProgressEvent support used by Three.js FileLoader delivers the completed buffer as one chunk. There is no incremental network streaming.
- UTF-8 TextEncoder and TextDecoder, atob/btoa, Blob, data URLs, URL.createObjectURL and URL.revokeObjectURL support inline and embedded assets. Object URLs are scoped to one JS context. Revoke them after use. Skia decodes supported raster formats for Image and ImageBitmap. Bitmap resizing, cropping and browser color-management options are outside this subset.
- Run trusted scripts only. This is native resource access with the host's file and network permissions. There is no browser origin sandbox, CORS enforcement, cookie jar or browser HTTP cache. Request bodies and upload methods are unsupported by the transport.

For a full loader example see [Three.js on MGFX](../examples/three_js/README.md).

For TypeScript shaders see [TypeGPU on MGFX](../examples/typegpu/README.md).
The document canvas supports `ResizeObserver` with logical and device-pixel sizes.
Render and compute pipelines can omit `entryPoint` when the shader has one entry
for that stage. Stencil-only passes can use `stencil8`, an empty color attachment
list and a pipeline without a fragment stage. Buffers expose `mapState`.

## Quick Start

```javascript
// Get WebGPU device
const adapter = await navigator.gpu.requestAdapter();
const device = await adapter.requestDevice();

// Configure canvas for WebGPU rendering
const context = canvas.getContext('webgpu');
const format = navigator.gpu.getPreferredCanvasFormat();
context.configure({ device, format });

// Create shader
const shader = device.createShaderModule({
    code: `
        @vertex fn vs(@builtin(vertex_index) i: u32) -> @builtin(position) vec4f {
            var pos = array<vec2f, 3>(
                vec2f(0.0, 0.5), vec2f(-0.5, -0.5), vec2f(0.5, -0.5)
            );
            return vec4f(pos[i], 0.0, 1.0);
        }
        @fragment fn fs() -> @location(0) vec4f {
            return vec4f(1.0, 0.5, 0.0, 1.0);
        }
    `
});

// Create pipeline
const pipeline = device.createRenderPipeline({
    vertex: { module: shader, entryPoint: 'vs' },
    fragment: { module: shader, entryPoint: 'fs', targets: [{ format }] },
    primitive: { topology: 'triangle-list' }
});

// Render loop
function frame() {
    const encoder = device.createCommandEncoder();
    const pass = encoder.beginRenderPass({
        colorAttachments: [{
            view: context.getCurrentTexture().createView(),
            clearValue: { r: 0.1, g: 0.1, b: 0.2, a: 1.0 },
            loadOp: 'clear',
            storeOp: 'store'
        }]
    });
    pass.setPipeline(pipeline);
    pass.draw(3);
    pass.end();
    device.queue.submit([encoder.finish()]);
    requestAnimationFrame(frame);
}
frame();
```

---

## Constants

### GPUBufferUsage

```javascript
GPUBufferUsage.MAP_READ      // 0x0001 - Buffer can be mapped for reading
GPUBufferUsage.MAP_WRITE     // 0x0002 - Buffer can be mapped for writing
GPUBufferUsage.COPY_SRC      // 0x0004 - Buffer can be source of copy
GPUBufferUsage.COPY_DST      // 0x0008 - Buffer can be destination of copy
GPUBufferUsage.INDEX         // 0x0010 - Buffer can be used as index buffer
GPUBufferUsage.VERTEX        // 0x0020 - Buffer can be used as vertex buffer
GPUBufferUsage.UNIFORM       // 0x0040 - Buffer can be used as uniform buffer
GPUBufferUsage.STORAGE       // 0x0080 - Buffer can be used as storage buffer
GPUBufferUsage.INDIRECT      // 0x0100 - Buffer can be used for indirect commands
GPUBufferUsage.QUERY_RESOLVE // 0x0200 - Buffer can receive query results
```

### GPUTextureUsage

```javascript
GPUTextureUsage.COPY_SRC          // 0x01 - Texture can be source of copy
GPUTextureUsage.COPY_DST          // 0x02 - Texture can be destination of copy
GPUTextureUsage.TEXTURE_BINDING   // 0x04 - Texture can be bound for sampling
GPUTextureUsage.STORAGE_BINDING   // 0x08 - Texture can be bound as storage
GPUTextureUsage.RENDER_ATTACHMENT // 0x10 - Texture can be render target
```

### GPUShaderStage

```javascript
GPUShaderStage.VERTEX   // 0x1 - Vertex shader stage
GPUShaderStage.FRAGMENT // 0x2 - Fragment shader stage
GPUShaderStage.COMPUTE  // 0x4 - Compute shader stage
```

### GPUMapMode

```javascript
GPUMapMode.READ  // 0x0001 - Map buffer for reading
GPUMapMode.WRITE // 0x0002 - Map buffer for writing
```

### GPUColorWrite

```javascript
GPUColorWrite.RED   // 0x1
GPUColorWrite.GREEN // 0x2
GPUColorWrite.BLUE  // 0x4
GPUColorWrite.ALPHA // 0x8
GPUColorWrite.ALL   // 0xF
```

---

## Core Classes

### navigator.gpu

Entry point for WebGPU.

```javascript
// Request adapter (returns Promise)
const adapter = await navigator.gpu.requestAdapter();

// Get preferred canvas format (typically 'bgra8unorm')
const format = navigator.gpu.getPreferredCanvasFormat();
```

### GPUAdapter

Represents the GPU adapter.

```javascript
// Request device (returns Promise)
const device = await adapter.requestDevice();
```

### GPUDevice

The main interface for creating GPU resources.

#### Creating Shader Modules

```javascript
const shader = device.createShaderModule({
    code: `
        @vertex fn vs() -> @builtin(position) vec4f { ... }
        @fragment fn fs() -> @location(0) vec4f { ... }
    `
});
```

#### Creating Buffers

```javascript
const buffer = device.createBuffer({
    size: 1024,                                    // Size in bytes
    usage: GPUBufferUsage.VERTEX | GPUBufferUsage.COPY_DST,
    mappedAtCreation: false                        // Optional
});

// Write data to buffer
device.queue.writeBuffer(buffer, 0, new Float32Array([...]));
```

#### Creating Textures

```javascript
const texture = device.createTexture({
    size: { width: 512, height: 512 },
    // Or: size: [512, 512]
    format: 'rgba8unorm',
    usage: GPUTextureUsage.TEXTURE_BINDING | GPUTextureUsage.COPY_DST,
    sampleCount: 1  // 1 or 4 for MSAA
});

// Create view
const view = texture.createView();

// Write pixel data
device.queue.writeTexture(
    { texture },
    pixelData,                    // Uint8Array or similar
    { bytesPerRow: width * 4 },
    { width, height }
);
```

**MGFX Extension - Load texture from file:**

```javascript
// Convenience method (not in browser WebGPU)
const texture = device.createTextureFromImage('res://textures/wood.png');
```

#### Creating Samplers

```javascript
const sampler = device.createSampler({
    addressModeU: 'repeat',        // 'clamp-to-edge', 'repeat', 'mirror-repeat'
    addressModeV: 'repeat',
    magFilter: 'linear',           // 'nearest', 'linear'
    minFilter: 'linear',
    mipmapFilter: 'linear'
});
```

#### Creating Render Pipelines

**Simple pipeline (no vertex buffers):**

```javascript
const pipeline = device.createRenderPipeline({
    vertex: {
        module: shader,
        entryPoint: 'vs_main'
    },
    fragment: {
        module: shader,
        entryPoint: 'fs_main',
        targets: [{ format: 'bgra8unorm' }]
    },
    primitive: {
        topology: 'triangle-list'  // 'point-list', 'line-list', 'triangle-list', etc.
    }
});
```

**Pipeline with vertex buffers:**

```javascript
const pipeline = device.createRenderPipeline({
    layout: pipelineLayout,  // Or 'auto' for automatic layout
    vertex: {
        module: shader,
        entryPoint: 'vs',
        buffers: [{
            arrayStride: 24,  // Bytes per vertex
            attributes: [
                { format: 'float32x3', offset: 0, shaderLocation: 0 },   // position
                { format: 'float32x3', offset: 12, shaderLocation: 1 }  // color
            ]
        }]
    },
    fragment: {
        module: shader,
        entryPoint: 'fs',
        targets: [{ format }]
    },
    primitive: {
        topology: 'triangle-list',
        cullMode: 'back'  // 'none', 'front', 'back'
    },
    depthStencil: {
        format: 'depth24plus',
        depthWriteEnabled: true,
        depthCompare: 'less'  // 'never', 'less', 'equal', 'less-equal', etc.
    },
    multisample: {
        count: 4  // For MSAA
    }
});
```

**Pipeline with blending:**

```javascript
const pipeline = device.createRenderPipeline({
    // ... vertex, primitive
    fragment: {
        module: shader,
        entryPoint: 'fs',
        targets: [{
            format,
            blend: {
                color: {
                    srcFactor: 'src-alpha',
                    dstFactor: 'one-minus-src-alpha',
                    operation: 'add'
                },
                alpha: {
                    srcFactor: 'one',
                    dstFactor: 'one-minus-src-alpha',
                    operation: 'add'
                }
            }
        }]
    }
});
```

#### Creating Compute Pipelines

```javascript
const computePipeline = device.createComputePipeline({
    layout: 'auto',
    compute: {
        module: computeShader,
        entryPoint: 'main'
    }
});
```

#### Creating Bind Group Layouts and Bind Groups

```javascript
// Create layout
const bindGroupLayout = device.createBindGroupLayout({
    entries: [
        {
            binding: 0,
            visibility: GPUShaderStage.VERTEX | GPUShaderStage.FRAGMENT,
            buffer: { type: 'uniform' }
        },
        {
            binding: 1,
            visibility: GPUShaderStage.FRAGMENT,
            texture: { sampleType: 'float' }
        },
        {
            binding: 2,
            visibility: GPUShaderStage.FRAGMENT,
            sampler: {}
        }
    ]
});

// Create pipeline layout
const pipelineLayout = device.createPipelineLayout({
    bindGroupLayouts: [bindGroupLayout]
});

// Create bind group
const bindGroup = device.createBindGroup({
    layout: bindGroupLayout,
    entries: [
        { binding: 0, resource: { buffer: uniformBuffer } },
        { binding: 1, resource: textureView },
        { binding: 2, resource: sampler }
    ]
});

// Or use auto-generated layout from pipeline
const bindGroup = device.createBindGroup({
    layout: pipeline.getBindGroupLayout(0),
    entries: [...]
});
```

#### Creating Command Encoders

```javascript
const encoder = device.createCommandEncoder();
```

### GPUQueue

Accessed via `device.queue`.

```javascript
// Submit command buffers
device.queue.submit([commandBuffer1, commandBuffer2]);

// Write to buffer
device.queue.writeBuffer(buffer, offset, data);

// Write to texture
device.queue.writeTexture(
    { texture, mipLevel: 0 },
    data,
    { bytesPerRow: width * 4 },
    { width, height }
);
```

### GPUCommandEncoder

Creates command buffers.

```javascript
const encoder = device.createCommandEncoder();

// Begin render pass
const pass = encoder.beginRenderPass({
    colorAttachments: [{
        view: textureView,
        clearValue: { r: 0, g: 0, b: 0, a: 1 },
        loadOp: 'clear',    // 'clear' or 'load'
        storeOp: 'store'    // 'store' or 'discard'
    }],
    depthStencilAttachment: {  // Optional
        view: depthView,
        depthClearValue: 1.0,
        depthLoadOp: 'clear',
        depthStoreOp: 'store'
    }
});

// Begin compute pass
const computePass = encoder.beginComputePass();

// Copy buffer to buffer
encoder.copyBufferToBuffer(src, srcOffset, dst, dstOffset, size);

// Finish and get command buffer
const commandBuffer = encoder.finish();
```

### GPURenderPassEncoder

Encodes render commands.

```javascript
pass.setPipeline(pipeline);
pass.setBindGroup(0, bindGroup);
pass.setVertexBuffer(0, vertexBuffer);
pass.setIndexBuffer(indexBuffer, 'uint16');  // or 'uint32'

// Drawing
pass.draw(vertexCount, instanceCount, firstVertex, firstInstance);
pass.drawIndexed(indexCount, instanceCount, firstIndex, baseVertex, firstInstance);

// Dynamic state
pass.setViewport(x, y, width, height, minDepth, maxDepth);
pass.setScissorRect(x, y, width, height);
pass.setStencilReference(ref);

// End pass
pass.end();
```

### GPUComputePassEncoder

Encodes compute commands.

```javascript
computePass.setPipeline(computePipeline);
computePass.setBindGroup(0, bindGroup);
computePass.dispatchWorkgroups(x, y, z);
computePass.end();
```

### GPUBuffer

GPU buffer resource.

```javascript
// Properties
buffer.size  // Size in bytes

// Mapping (for readback)
await buffer.mapAsync(GPUMapMode.READ);
const data = new Float32Array(buffer.getMappedRange());
// ... use data ...
buffer.unmap();

// Cleanup
buffer.destroy();
```

### GPUTexture

GPU texture resource.

```javascript
// Properties
texture.width
texture.height
texture.format

// Create view
const view = texture.createView();

// Cleanup
texture.destroy();
```

### GPUCanvasContext

Canvas WebGPU context.

```javascript
const context = canvas.getContext('webgpu');

// Configure
context.configure({
    device,
    format: 'bgra8unorm'
});

// Get current swapchain texture
const texture = context.getCurrentTexture();
const view = texture.createView();

// Get preferred format
const format = context.getPreferredFormat();
```

---

## MGFX Extensions

### Offscreen3DTexture

Renders WebGPU 3D content to an offscreen texture that can be drawn to Canvas 2D.

```javascript
// Create offscreen render target
const offscreen = createOffscreen3DTexture(256, 256, {
    format: 'bgra8unorm',  // Default
    sampleCount: 1,        // 1 or 4 for MSAA
    depth: true            // Include depth buffer
});

// Properties
offscreen.width
offscreen.height
offscreen.sampleCount

// Get texture view for manual render pass setup
const colorView = offscreen.getColorView();

// Convenience: begin render pass with proper setup
const encoder = device.createCommandEncoder();
const pass = offscreen.beginRenderPass(encoder, {
    clearColor: [0, 0, 0, 1],
    loadOp: 'clear',
    storeOp: 'store'
});
pass.setPipeline(pipeline);
pass.draw(3);
pass.end();
device.queue.submit([encoder.finish()]);

// Draw to Canvas 2D (automatically updates SkImage)
ctx.drawImage(offscreen, x, y);
ctx.drawImage(offscreen, x, y, width, height);
ctx.drawImage(offscreen, sx, sy, sw, sh, dx, dy, dw, dh);

// Resize
offscreen.resize(newWidth, newHeight);

// Cleanup
offscreen.destroy();
```

### loadImageData

Load image files for use with WebGPU textures.

```javascript
const imageData = loadImageData('res://textures/brick.png');
// Returns: { width, height, data: Uint8Array }

// Upload to texture
device.queue.writeTexture(
    { texture },
    imageData.data,
    { bytesPerRow: imageData.width * 4 },
    { width: imageData.width, height: imageData.height }
);
```

### Canvas Pixel Dimensions

Get actual pixel dimensions (accounting for Retina/HiDPI):

```javascript
const pixelWidth = _gpu_getCanvasWidth();
const pixelHeight = _gpu_getCanvasHeight();
```

---

## Common Patterns

### Uniform Buffer Updates

```javascript
const uniformBuffer = device.createBuffer({
    size: 64,  // 4x4 matrix
    usage: GPUBufferUsage.UNIFORM | GPUBufferUsage.COPY_DST
});

function frame() {
    const matrix = computeMVPMatrix();
    device.queue.writeBuffer(uniformBuffer, 0, matrix);
    // ... render ...
}
```

### Depth Buffer Setup

```javascript
const depthTexture = device.createTexture({
    size: { width: pixelWidth, height: pixelHeight },
    format: 'depth24plus',
    usage: GPUTextureUsage.RENDER_ATTACHMENT
});
const depthView = depthTexture.createView();

// In render pass:
encoder.beginRenderPass({
    colorAttachments: [...],
    depthStencilAttachment: {
        view: depthView,
        depthClearValue: 1.0,
        depthLoadOp: 'clear',
        depthStoreOp: 'store'
    }
});
```

### MSAA (Multisample Anti-Aliasing)

```javascript
// Create MSAA texture
const msaaTexture = device.createTexture({
    size: { width, height },
    format,
    usage: GPUTextureUsage.RENDER_ATTACHMENT,
    sampleCount: 4
});

// Create resolve texture (the final output)
const resolveTexture = device.createTexture({
    size: { width, height },
    format,
    usage: GPUTextureUsage.RENDER_ATTACHMENT | GPUTextureUsage.TEXTURE_BINDING
});

// Pipeline must match sample count
const pipeline = device.createRenderPipeline({
    // ...
    multisample: { count: 4 }
});

// Render pass resolves MSAA to final texture
encoder.beginRenderPass({
    colorAttachments: [{
        view: msaaTexture.createView(),
        resolveTarget: resolveTexture.createView(),
        loadOp: 'clear',
        storeOp: 'discard'  // MSAA texture can be discarded after resolve
    }]
});
```

### Compute Shader Readback

```javascript
// Output buffer
const outputBuffer = device.createBuffer({
    size: dataSize,
    usage: GPUBufferUsage.STORAGE | GPUBufferUsage.COPY_SRC
});

// Staging buffer for readback
const stagingBuffer = device.createBuffer({
    size: dataSize,
    usage: GPUBufferUsage.MAP_READ | GPUBufferUsage.COPY_DST
});

// After compute dispatch:
encoder.copyBufferToBuffer(outputBuffer, 0, stagingBuffer, 0, dataSize);
device.queue.submit([encoder.finish()]);

// Read results
await stagingBuffer.mapAsync(GPUMapMode.READ);
const results = new Float32Array(stagingBuffer.getMappedRange());
console.log(results);
stagingBuffer.unmap();
```

---

## WGSL Shader Language

MGFX uses WGSL (WebGPU Shading Language). Key syntax:

```wgsl
// Types
vec2f, vec3f, vec4f     // Float vectors
vec2i, vec3i, vec4i     // Signed integer vectors
vec2u, vec3u, vec4u     // Unsigned integer vectors
mat2x2f, mat3x3f, mat4x4f  // Matrices
f32, i32, u32           // Scalars

// Attributes
@vertex fn vs_main() -> @builtin(position) vec4f { }
@fragment fn fs_main() -> @location(0) vec4f { }
@compute @workgroup_size(64) fn main() { }

// Bindings
@group(0) @binding(0) var<uniform> uniforms: MyStruct;
@group(0) @binding(1) var myTexture: texture_2d<f32>;
@group(0) @binding(2) var mySampler: sampler;
@group(0) @binding(3) var<storage, read_write> data: array<f32>;

// Vertex input
struct VertexInput {
    @location(0) position: vec3f,
    @location(1) uv: vec2f,
}

// Built-ins
@builtin(vertex_index) vertexIndex: u32
@builtin(instance_index) instanceIndex: u32
@builtin(position) position: vec4f
@builtin(front_facing) frontFacing: bool
@builtin(global_invocation_id) id: vec3u
```

---

## Example Scripts

See `examples/webgpu_js_demo/` for complete examples:

| File | Description |
|------|-------------|
| `triangle.js` | Basic triangle rendering |
| `rotating_triangle.js` | Animated triangle with uniforms |
| `spinning_cube.js` | 3D cube with vertex buffers and depth |
| `textured_cube.js` | Textured 3D rendering |
| `compute_square.js` | Compute shader with buffer readback |
| `game_of_life.js` | Compute-based cellular automaton |
| `blending.js` | Alpha blending modes |
| `msaa.js` | Multisample anti-aliasing |
| `stencil.js` | Stencil buffer operations |
| `mrt.js` | Multiple render targets |

See `examples/js_canvas/scripts/` for Canvas 2D + WebGPU integration:

| File | Description |
|------|-------------|
| `offscreen3d_test.js` | Basic Offscreen3DTexture usage |
| `offscreen3d_postprocess_test.js` | WebGPU + Canvas 2D + post-processing |

---

## Running WebGPU Scripts

These commands assume a default native release build with JavaScript.
On macOS with camera or LabSound enabled, use
`./build/release/js_canvas_demo.app/Contents/MacOS/js_canvas_demo`
for the script commands.

```bash
# Run JavaScript examples from the repository root
./build/release/js_canvas_demo examples/webgpu_js_demo/spinning_cube.js
./build/release/js_canvas_demo examples/js_canvas/scripts/offscreen3d_test.js

# Capture a JavaScript frame
./build/release/js_canvas_demo examples/webgpu_js_demo/triangle.js --headless --screenshot output.png --frames 1

# The separate C++ example browser takes a display name
./build/release/wgpu_demo -e "Spinning Cube"
```
