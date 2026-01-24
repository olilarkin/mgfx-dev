// Canvas Resize Demo - Properly handling window resize
// Recreates size-dependent textures when window is resized
// Try resizing the window to see the pattern adapt!

(async function() {

const adapter = await navigator.gpu.requestAdapter();
const device = await adapter.requestDevice();
const context = canvas.getContext('webgpu');
const format = navigator.gpu.getPreferredCanvasFormat();
context.configure({ device, format });

// Track current dimensions (pixel dimensions for textures)
let pixelWidth = _gpu_getCanvasWidth();
let pixelHeight = _gpu_getCanvasHeight();

// Create size-dependent offscreen texture
function createOffscreenTexture() {
    return device.createTexture({
        size: { width: pixelWidth, height: pixelHeight },
        format: 'rgba8unorm',
        usage: GPUTextureUsage.RENDER_ATTACHMENT | GPUTextureUsage.TEXTURE_BINDING
    });
}

let offscreenTexture = createOffscreenTexture();

// Shader that renders a pattern showing pixel-level detail
const patternShader = device.createShaderModule({ code: `
struct Uniforms {
    time: f32,
    width: f32,
    height: f32,
    _pad: f32
}
@group(0) @binding(0) var<uniform> u: Uniforms;

@vertex fn vs(@builtin(vertex_index) i: u32) -> @builtin(position) vec4f {
    var pos = array<vec2f, 4>(
        vec2f(-1, -1), vec2f(1, -1), vec2f(-1, 1), vec2f(1, 1)
    );
    return vec4f(pos[i], 0.0, 1.0);
}

@fragment fn fs(@builtin(position) pos: vec4f) -> @location(0) vec4f {
    let uv = pos.xy / vec2f(u.width, u.height);

    // Grid pattern - size adapts to resolution
    let gridSize = 40.0;
    let grid = step(vec2f(0.92), fract(uv * gridSize));
    let gridLine = max(grid.x, grid.y) * 0.4;

    // Animated diagonal pattern
    let diag = sin((uv.x + uv.y) * 30.0 - u.time * 3.0) * 0.5 + 0.5;

    // Color gradient based on UV
    let r = uv.x * diag;
    let g = uv.y * diag;
    let b = 0.5 + 0.3 * sin(u.time);

    // Combine pattern with grid
    let color = vec3f(r, g, b) + gridLine;

    // White border around edges (shows exact canvas bounds)
    let borderWidth = 4.0;
    let inBorderX = pos.x < borderWidth || pos.x > u.width - borderWidth;
    let inBorderY = pos.y < borderWidth || pos.y > u.height - borderWidth;
    if (inBorderX || inBorderY) {
        return vec4f(1.0, 1.0, 1.0, 1.0);
    }

    return vec4f(color, 1.0);
}
`});

// Display shader - just blits the offscreen texture
const displayShader = device.createShaderModule({ code: `
@group(0) @binding(0) var tex: texture_2d<f32>;
@group(0) @binding(1) var texSampler: sampler;

struct Params {
    width: f32,
    height: f32,
    _pad: vec2f
}
@group(0) @binding(2) var<uniform> params: Params;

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

// Pattern pipeline
const patternBindGroupLayout = device.createBindGroupLayout({
    entries: [{
        binding: 0,
        visibility: GPUShaderStage.FRAGMENT,
        buffer: { type: 'uniform' }
    }]
});

const patternPipeline = device.createRenderPipeline({
    layout: device.createPipelineLayout({ bindGroupLayouts: [patternBindGroupLayout] }),
    vertex: { module: patternShader, entryPoint: 'vs' },
    fragment: {
        module: patternShader,
        entryPoint: 'fs',
        targets: [{ format: 'rgba8unorm' }]
    },
    primitive: { topology: 'triangle-strip' }
});

// Display pipeline
const displayBindGroupLayout = device.createBindGroupLayout({
    entries: [
        { binding: 0, visibility: GPUShaderStage.FRAGMENT, texture: { sampleType: 'float' } },
        { binding: 1, visibility: GPUShaderStage.FRAGMENT, sampler: { type: 'filtering' } },
        { binding: 2, visibility: GPUShaderStage.FRAGMENT, buffer: { type: 'uniform' } }
    ]
});

const displayPipeline = device.createRenderPipeline({
    layout: device.createPipelineLayout({ bindGroupLayouts: [displayBindGroupLayout] }),
    vertex: { module: displayShader, entryPoint: 'vs' },
    fragment: {
        module: displayShader,
        entryPoint: 'fs',
        targets: [{ format }]
    },
    primitive: { topology: 'triangle-strip' }
});

// Uniform buffers
const patternUniformBuffer = device.createBuffer({
    size: 16,
    usage: GPUBufferUsage.UNIFORM | GPUBufferUsage.COPY_DST
});

const displayParamsBuffer = device.createBuffer({
    size: 16,
    usage: GPUBufferUsage.UNIFORM | GPUBufferUsage.COPY_DST
});

// Sampler
const sampler = device.createSampler({
    magFilter: 'linear',
    minFilter: 'linear'
});

// Bind groups
const patternBindGroup = device.createBindGroup({
    layout: patternBindGroupLayout,
    entries: [{ binding: 0, resource: { buffer: patternUniformBuffer } }]
});

// Display bind group (recreated on resize)
function createDisplayBindGroup() {
    return device.createBindGroup({
        layout: displayBindGroupLayout,
        entries: [
            { binding: 0, resource: offscreenTexture.createView() },
            { binding: 1, resource: sampler },
            { binding: 2, resource: { buffer: displayParamsBuffer } }
        ]
    });
}

let displayBindGroup = createDisplayBindGroup();

// Handle resize events
canvas.addEventListener('resize', function(event) {
    console.log('Resize: ' + event.width + ' x ' + event.height + ' (logical)');

    // Get new pixel dimensions
    pixelWidth = _gpu_getCanvasWidth();
    pixelHeight = _gpu_getCanvasHeight();
    console.log('New pixel size: ' + pixelWidth + ' x ' + pixelHeight);

    // Recreate size-dependent resources
    offscreenTexture.destroy();
    offscreenTexture = createOffscreenTexture();
    displayBindGroup = createDisplayBindGroup();
});

let frame = 0;

function render() {
    frame++;
    const time = frame * 0.02;

    // Update uniforms with current dimensions
    device.queue.writeBuffer(patternUniformBuffer, 0,
        new Float32Array([time, pixelWidth, pixelHeight, 0]));
    device.queue.writeBuffer(displayParamsBuffer, 0,
        new Float32Array([pixelWidth, pixelHeight, 0, 0]));

    const commandEncoder = device.createCommandEncoder();

    // Pass 1: Render pattern to offscreen texture
    const patternPass = commandEncoder.beginRenderPass({
        colorAttachments: [{
            view: offscreenTexture.createView(),
            loadOp: 'clear',
            storeOp: 'store',
            clearValue: { r: 0, g: 0, b: 0, a: 1 }
        }]
    });
    patternPass.setPipeline(patternPipeline);
    patternPass.setBindGroup(0, patternBindGroup);
    patternPass.draw(4);
    patternPass.end();

    // Pass 2: Display to screen
    const displayPass = commandEncoder.beginRenderPass({
        colorAttachments: [{
            view: context.getCurrentTexture().createView(),
            loadOp: 'clear',
            storeOp: 'store',
            clearValue: { r: 0.1, g: 0.1, b: 0.15, a: 1 }
        }]
    });
    displayPass.setPipeline(displayPipeline);
    displayPass.setBindGroup(0, displayBindGroup);
    displayPass.draw(4);
    displayPass.end();

    device.queue.submit([commandEncoder.finish()]);
    requestAnimationFrame(render);
}

console.log('=== Resize Demo ===');
console.log('Try resizing the window!');
console.log('Initial size: ' + pixelWidth + ' x ' + pixelHeight + ' pixels');

render();

})();
