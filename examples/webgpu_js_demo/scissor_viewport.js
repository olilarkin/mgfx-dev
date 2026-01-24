// Scissor and Viewport Demo
// Demonstrates setScissorRect and setViewport for clipping and viewport transforms

(async function() {

const adapter = await navigator.gpu.requestAdapter();
const device = await adapter.requestDevice();
const context = canvas.getContext('webgpu');
const format = navigator.gpu.getPreferredCanvasFormat();
context.configure({ device, format });

let pixelWidth = _gpu_getCanvasWidth();
let pixelHeight = _gpu_getCanvasHeight();

// Handle resize
canvas.addEventListener('resize', function(event) {
    pixelWidth = _gpu_getCanvasWidth();
    pixelHeight = _gpu_getCanvasHeight();
});

// Simple shader that fills with a color
const shader = device.createShaderModule({ code: `
struct Uniforms {
    color: vec4f
}
@group(0) @binding(0) var<uniform> u: Uniforms;

@vertex fn vs(@builtin(vertex_index) i: u32) -> @builtin(position) vec4f {
    var pos = array<vec2f, 4>(
        vec2f(-1, -1), vec2f(1, -1), vec2f(-1, 1), vec2f(1, 1)
    );
    return vec4f(pos[i], 0.0, 1.0);
}

@fragment fn fs() -> @location(0) vec4f {
    return u.color;
}
`});

const bindGroupLayout = device.createBindGroupLayout({
    entries: [{
        binding: 0,
        visibility: GPUShaderStage.FRAGMENT,
        buffer: { type: 'uniform' }
    }]
});

const pipeline = device.createRenderPipeline({
    layout: device.createPipelineLayout({ bindGroupLayouts: [bindGroupLayout] }),
    vertex: { module: shader, entryPoint: 'vs' },
    fragment: {
        module: shader,
        entryPoint: 'fs',
        targets: [{ format }]
    },
    primitive: { topology: 'triangle-strip' }
});

// Create uniform buffers for different colors
function createColorBuffer(r, g, b, a) {
    const buffer = device.createBuffer({
        size: 16,
        usage: GPUBufferUsage.UNIFORM | GPUBufferUsage.COPY_DST
    });
    device.queue.writeBuffer(buffer, 0, new Float32Array([r, g, b, a]));
    return buffer;
}

const redBuffer = createColorBuffer(1, 0.2, 0.2, 1);
const greenBuffer = createColorBuffer(0.2, 1, 0.2, 1);
const blueBuffer = createColorBuffer(0.2, 0.4, 1, 1);
const yellowBuffer = createColorBuffer(1, 0.9, 0.2, 1);

const redBindGroup = device.createBindGroup({
    layout: bindGroupLayout,
    entries: [{ binding: 0, resource: { buffer: redBuffer } }]
});
const greenBindGroup = device.createBindGroup({
    layout: bindGroupLayout,
    entries: [{ binding: 0, resource: { buffer: greenBuffer } }]
});
const blueBindGroup = device.createBindGroup({
    layout: bindGroupLayout,
    entries: [{ binding: 0, resource: { buffer: blueBuffer } }]
});
const yellowBindGroup = device.createBindGroup({
    layout: bindGroupLayout,
    entries: [{ binding: 0, resource: { buffer: yellowBuffer } }]
});

let frame = 0;

function render() {
    frame++;

    const commandEncoder = device.createCommandEncoder();
    const renderPass = commandEncoder.beginRenderPass({
        colorAttachments: [{
            view: context.getCurrentTexture().createView(),
            loadOp: 'clear',
            storeOp: 'store',
            clearValue: { r: 0.1, g: 0.1, b: 0.15, a: 1 }
        }]
    });

    renderPass.setPipeline(pipeline);

    // Animate scissor position
    const t = frame * 0.02;
    const animX = Math.sin(t) * 50;
    const animY = Math.cos(t * 0.7) * 30;

    // Quadrant 1: Top-left - Scissor clipping demo
    // Draw a full-screen red quad, but scissor clips it to a rectangle
    const scissorW = Math.floor(pixelWidth / 3);
    const scissorH = Math.floor(pixelHeight / 3);
    const scissorX = Math.floor(pixelWidth * 0.1 + animX);
    const scissorY = Math.floor(pixelHeight * 0.1 + animY);

    renderPass.setScissorRect(scissorX, scissorY, scissorW, scissorH);
    renderPass.setBindGroup(0, redBindGroup);
    renderPass.draw(4);

    // Quadrant 2: Top-right - Another scissor region
    const scissorX2 = Math.floor(pixelWidth * 0.55 - animX);
    const scissorY2 = Math.floor(pixelHeight * 0.1 - animY);

    renderPass.setScissorRect(scissorX2, scissorY2, scissorW, scissorH);
    renderPass.setBindGroup(0, greenBindGroup);
    renderPass.draw(4);

    // Quadrant 3: Bottom-left - Viewport demo
    // Reset scissor to full canvas
    renderPass.setScissorRect(0, 0, pixelWidth, pixelHeight);

    // Set viewport to bottom-left quarter
    const vpW = pixelWidth / 3;
    const vpH = pixelHeight / 3;
    renderPass.setViewport(
        pixelWidth * 0.1 + animX * 0.5,
        pixelHeight * 0.55 + animY * 0.5,
        vpW, vpH, 0, 1
    );
    renderPass.setBindGroup(0, blueBindGroup);
    renderPass.draw(4);

    // Quadrant 4: Bottom-right - Another viewport
    renderPass.setViewport(
        pixelWidth * 0.55 - animX * 0.5,
        pixelHeight * 0.55 - animY * 0.5,
        vpW, vpH, 0, 1
    );
    renderPass.setBindGroup(0, yellowBindGroup);
    renderPass.draw(4);

    renderPass.end();
    device.queue.submit([commandEncoder.finish()]);
    requestAnimationFrame(render);
}

console.log('=== Scissor & Viewport Demo ===');
console.log('Top row: Scissor clipping (red, green)');
console.log('Bottom row: Viewport transforms (blue, yellow)');

render();

})();
