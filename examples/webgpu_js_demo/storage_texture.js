// Storage Texture Demo - Compute shader writes directly to a texture
// Generates a procedural gradient pattern

(async function() {

const adapter = await navigator.gpu.requestAdapter();
const device = await adapter.requestDevice();
const context = canvas.getContext('webgpu');
const format = navigator.gpu.getPreferredCanvasFormat();
context.configure({ device, format });

// Track canvas dimensions
let pixelWidth = _gpu_getCanvasWidth();
let pixelHeight = _gpu_getCanvasHeight();

// Create storage texture (compute shader will write to this)
function createStorageTexture() {
    return device.createTexture({
        size: { width: pixelWidth, height: pixelHeight },
        format: 'rgba8unorm',
        usage: GPUTextureUsage.STORAGE_BINDING | GPUTextureUsage.TEXTURE_BINDING | GPUTextureUsage.COPY_SRC
    });
}

let storageTexture = createStorageTexture();

// Compute shader that generates a gradient pattern
const computeShader = device.createShaderModule({ code: `
@group(0) @binding(0) var outputTex: texture_storage_2d<rgba8unorm, write>;

struct Params {
    time: f32,
    width: f32,
    height: f32,
    _pad: f32
}
@group(0) @binding(1) var<uniform> params: Params;

@compute @workgroup_size(8, 8)
fn main(@builtin(global_invocation_id) id: vec3u) {
    let dims = vec2f(params.width, params.height);
    let uv = vec2f(f32(id.x), f32(id.y)) / dims;

    // Create animated gradient pattern
    let t = params.time;
    let r = 0.5 + 0.5 * sin(uv.x * 6.28 + t);
    let g = 0.5 + 0.5 * sin(uv.y * 6.28 + t * 1.3);
    let b = 0.5 + 0.5 * sin((uv.x + uv.y) * 3.14 + t * 0.7);

    let color = vec4f(r, g, b, 1.0);
    textureStore(outputTex, id.xy, color);
}
`});

// Render shader to display the texture (uses uniforms for dimensions)
const renderShader = device.createShaderModule({ code: `
@group(0) @binding(0) var tex: texture_2d<f32>;
@group(0) @binding(1) var texSampler: sampler;

struct RenderParams {
    width: f32,
    height: f32,
    _pad: vec2f
}
@group(0) @binding(2) var<uniform> params: RenderParams;

@vertex fn vs(@builtin(vertex_index) i: u32) -> @builtin(position) vec4f {
    var pos = array<vec2f, 4>(
        vec2f(-1, -1), vec2f(1, -1), vec2f(-1, 1), vec2f(1, 1)
    );
    return vec4f(pos[i], 0.0, 1.0);
}

@fragment fn fs(@builtin(position) pos: vec4f) -> @location(0) vec4f {
    let uv = pos.xy / vec2f(params.width, params.height);
    return textureSample(tex, texSampler, uv);
}
`});

// Compute pipeline bind group layout
const computeBindGroupLayout = device.createBindGroupLayout({
    entries: [
        {
            binding: 0,
            visibility: GPUShaderStage.COMPUTE,
            storageTexture: { access: 'write-only', format: 'rgba8unorm', viewDimension: '2d' }
        },
        {
            binding: 1,
            visibility: GPUShaderStage.COMPUTE,
            buffer: { type: 'uniform' }
        }
    ]
});

const computePipelineLayout = device.createPipelineLayout({
    bindGroupLayouts: [computeBindGroupLayout]
});

const computePipeline = device.createComputePipeline({
    layout: computePipelineLayout,
    compute: { module: computeShader, entryPoint: 'main' }
});

// Render pipeline
const renderBindGroupLayout = device.createBindGroupLayout({
    entries: [
        { binding: 0, visibility: GPUShaderStage.FRAGMENT, texture: { sampleType: 'float' } },
        { binding: 1, visibility: GPUShaderStage.FRAGMENT, sampler: { type: 'filtering' } },
        { binding: 2, visibility: GPUShaderStage.FRAGMENT, buffer: { type: 'uniform' } }
    ]
});

const renderPipelineLayout = device.createPipelineLayout({
    bindGroupLayouts: [renderBindGroupLayout]
});

const renderPipeline = device.createRenderPipeline({
    layout: renderPipelineLayout,
    vertex: { module: renderShader, entryPoint: 'vs' },
    fragment: {
        module: renderShader,
        entryPoint: 'fs',
        targets: [{ format }]
    },
    primitive: { topology: 'triangle-strip' }
});

// Uniform buffer for compute shader params
const paramsBuffer = device.createBuffer({
    size: 16,
    usage: GPUBufferUsage.UNIFORM | GPUBufferUsage.COPY_DST
});

// Uniform buffer for render shader params
const renderParamsBuffer = device.createBuffer({
    size: 16,
    usage: GPUBufferUsage.UNIFORM | GPUBufferUsage.COPY_DST
});

// Sampler for rendering
const sampler = device.createSampler({
    magFilter: 'linear',
    minFilter: 'linear'
});

// Bind groups (will be recreated on resize)
function createComputeBindGroup() {
    return device.createBindGroup({
        layout: computeBindGroupLayout,
        entries: [
            { binding: 0, resource: storageTexture.createView() },
            { binding: 1, resource: { buffer: paramsBuffer } }
        ]
    });
}

function createRenderBindGroup() {
    return device.createBindGroup({
        layout: renderBindGroupLayout,
        entries: [
            { binding: 0, resource: storageTexture.createView() },
            { binding: 1, resource: sampler },
            { binding: 2, resource: { buffer: renderParamsBuffer } }
        ]
    });
}

let computeBindGroup = createComputeBindGroup();
let renderBindGroup = createRenderBindGroup();

// Handle resize
canvas.addEventListener('resize', function(event) {
    pixelWidth = _gpu_getCanvasWidth();
    pixelHeight = _gpu_getCanvasHeight();

    storageTexture.destroy();
    storageTexture = createStorageTexture();
    computeBindGroup = createComputeBindGroup();
    renderBindGroup = createRenderBindGroup();
});

let frame = 0;

function render() {
    frame++;
    const time = frame * 0.03;

    // Update params
    device.queue.writeBuffer(paramsBuffer, 0, new Float32Array([time, pixelWidth, pixelHeight, 0]));
    device.queue.writeBuffer(renderParamsBuffer, 0, new Float32Array([pixelWidth, pixelHeight, 0, 0]));

    const commandEncoder = device.createCommandEncoder();

    // Run compute shader to generate texture
    const computePass = commandEncoder.beginComputePass();
    computePass.setPipeline(computePipeline);
    computePass.setBindGroup(0, computeBindGroup);
    computePass.dispatchWorkgroups(
        Math.ceil(pixelWidth / 8),
        Math.ceil(pixelHeight / 8)
    );
    computePass.end();

    // Render the texture to screen
    const renderPass = commandEncoder.beginRenderPass({
        colorAttachments: [{
            view: context.getCurrentTexture().createView(),
            loadOp: 'clear',
            storeOp: 'store',
            clearValue: { r: 0, g: 0, b: 0, a: 1 }
        }]
    });
    renderPass.setPipeline(renderPipeline);
    renderPass.setBindGroup(0, renderBindGroup);
    renderPass.draw(4);
    renderPass.end();

    device.queue.submit([commandEncoder.finish()]);
    requestAnimationFrame(render);
}

render();

})();
