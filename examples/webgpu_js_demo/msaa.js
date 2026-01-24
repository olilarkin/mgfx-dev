// MSAA Demo - Anti-aliased rendering with 4x multisampling
// Renders a rotating triangle with smooth edges

(async function() {

const adapter = await navigator.gpu.requestAdapter();
const device = await adapter.requestDevice();
const context = canvas.getContext('webgpu');
const format = navigator.gpu.getPreferredCanvasFormat();
context.configure({ device, format });

const SAMPLE_COUNT = 4;

// Track canvas dimensions
let pixelWidth = _gpu_getCanvasWidth();
let pixelHeight = _gpu_getCanvasHeight();

// Create MSAA texture (multisampled render target)
function createMsaaTexture() {
    return device.createTexture({
        size: { width: pixelWidth, height: pixelHeight },
        format: format,
        usage: GPUTextureUsage.RENDER_ATTACHMENT,
        sampleCount: SAMPLE_COUNT
    });
}

let msaaTexture = createMsaaTexture();
let msaaView = msaaTexture.createView();

// Handle resize
canvas.addEventListener('resize', function(event) {
    pixelWidth = _gpu_getCanvasWidth();
    pixelHeight = _gpu_getCanvasHeight();

    msaaTexture.destroy();
    msaaTexture = createMsaaTexture();
    msaaView = msaaTexture.createView();
});

// Shader with rotation
const shader = device.createShaderModule({ code: `
struct Uniforms {
    angle: f32,
    _pad: vec3f
}
@group(0) @binding(0) var<uniform> u: Uniforms;

@vertex fn vs(@builtin(vertex_index) i: u32) -> @builtin(position) vec4f {
    var pos = array<vec2f, 3>(
        vec2f( 0.0,  0.6),
        vec2f(-0.5, -0.4),
        vec2f( 0.5, -0.4)
    );

    // Rotate
    let c = cos(u.angle);
    let s = sin(u.angle);
    let p = pos[i];
    let rotated = vec2f(p.x * c - p.y * s, p.x * s + p.y * c);

    return vec4f(rotated, 0.0, 1.0);
}

@fragment fn fs() -> @location(0) vec4f {
    return vec4f(0.2, 0.6, 1.0, 1.0);
}
`});

// Create bind group layout
const bindGroupLayout = device.createBindGroupLayout({
    entries: [{
        binding: 0,
        visibility: GPUShaderStage.VERTEX,
        buffer: { type: 'uniform' }
    }]
});

const pipelineLayout = device.createPipelineLayout({
    bindGroupLayouts: [bindGroupLayout]
});

// Create pipeline WITH multisample
const pipeline = device.createRenderPipeline({
    layout: pipelineLayout,
    vertex: { module: shader, entryPoint: 'vs' },
    fragment: {
        module: shader,
        entryPoint: 'fs',
        targets: [{ format }]
    },
    multisample: {
        count: SAMPLE_COUNT
    }
});

// Uniform buffer (must be at least 32 bytes for WebGPU alignment)
const uniformBuffer = device.createBuffer({
    size: 32,
    usage: GPUBufferUsage.UNIFORM | GPUBufferUsage.COPY_DST
});

const bindGroup = device.createBindGroup({
    layout: bindGroupLayout,
    entries: [{ binding: 0, resource: { buffer: uniformBuffer } }]
});

let frame = 0;

function render() {
    frame++;
    const angle = frame * 0.02;

    // Update uniform
    device.queue.writeBuffer(uniformBuffer, 0, new Float32Array([angle, 0, 0, 0]));

    const commandEncoder = device.createCommandEncoder();

    // Render to MSAA texture, resolve to canvas
    const renderPass = commandEncoder.beginRenderPass({
        colorAttachments: [{
            view: msaaView,
            resolveTarget: context.getCurrentTexture().createView(),
            loadOp: 'clear',
            storeOp: 'discard',
            clearValue: { r: 0.1, g: 0.1, b: 0.15, a: 1.0 }
        }]
    });

    renderPass.setPipeline(pipeline);
    renderPass.setBindGroup(0, bindGroup);
    renderPass.draw(3);
    renderPass.end();

    device.queue.submit([commandEncoder.finish()]);
    requestAnimationFrame(render);
}

render();

})();
