// Stencil Buffer Demo - Using stencil operations for masking
// Draws a stencil mask circle, then renders content only where the mask allows

(async function() {

const adapter = await navigator.gpu.requestAdapter();
const device = await adapter.requestDevice();
const context = canvas.getContext('webgpu');
const format = navigator.gpu.getPreferredCanvasFormat();
context.configure({ device, format });

// Track canvas dimensions
let pixelWidth = _gpu_getCanvasWidth();
let pixelHeight = _gpu_getCanvasHeight();

// Create depth-stencil texture
function createDepthStencilTexture() {
    return device.createTexture({
        size: { width: pixelWidth, height: pixelHeight },
        format: 'depth24plus-stencil8',
        usage: GPUTextureUsage.RENDER_ATTACHMENT
    });
}

let depthStencilTexture = createDepthStencilTexture();

// Handle resize
canvas.addEventListener('resize', function(event) {
    pixelWidth = _gpu_getCanvasWidth();
    pixelHeight = _gpu_getCanvasHeight();

    depthStencilTexture.destroy();
    depthStencilTexture = createDepthStencilTexture();
});

// Stencil write shader - writes circle to stencil buffer
const stencilWriteShader = device.createShaderModule({ code: `
struct Uniforms {
    time: f32,
    aspect: f32,
    width: f32,
    height: f32
}
@group(0) @binding(0) var<uniform> u: Uniforms;

struct VSOutput {
    @builtin(position) position: vec4f,
}

@vertex fn vs(@builtin(vertex_index) i: u32) -> VSOutput {
    // Create a circle using triangle list (36 triangles for smooth circle)
    let segments = 36u;
    let triIndex = i / 3u;
    let vertIndex = i % 3u;

    var out: VSOutput;
    let radius = 0.4;

    if (vertIndex == 0u) {
        // Center vertex
        out.position = vec4f(0.0, 0.0, 0.0, 1.0);
    } else {
        // Edge vertices
        let segIndex = triIndex + vertIndex - 1u;
        let angle = f32(segIndex) * 3.14159 * 2.0 / f32(segments) + u.time * 0.5;
        let x = cos(angle) * radius / u.aspect;
        let y = sin(angle) * radius;
        out.position = vec4f(x, y, 0.0, 1.0);
    }

    return out;
}

@fragment fn fs() -> @location(0) vec4f {
    return vec4f(0.0);  // Color doesn't matter, only stencil write
}
`});

// Main render shader - renders an animated gradient pattern
const renderShader = device.createShaderModule({ code: `
struct Uniforms {
    time: f32,
    aspect: f32,
    width: f32,
    height: f32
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

    // Animated plasma-like pattern
    let t = u.time;
    let r = 0.5 + 0.5 * sin(uv.x * 8.0 + t);
    let g = 0.5 + 0.5 * sin(uv.y * 8.0 + t * 1.3);
    let b = 0.5 + 0.5 * cos((uv.x + uv.y) * 6.0 - t * 0.7);

    // Add some movement
    let wave = sin(uv.x * 10.0 + uv.y * 10.0 + t * 2.0) * 0.3 + 0.7;

    return vec4f(r * wave, g * wave, b * wave, 1.0);
}
`});

// Background shader
const bgShader = device.createShaderModule({ code: `
struct Uniforms {
    time: f32,
    aspect: f32,
    width: f32,
    height: f32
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
    // Subtle dark gradient for background
    let darkness = 0.12 + 0.03 * (uv.x + uv.y);
    return vec4f(darkness, darkness, darkness * 1.2, 1.0);
}
`});

// Create bind group layout and uniform buffer
const bindGroupLayout = device.createBindGroupLayout({
    entries: [{
        binding: 0,
        visibility: GPUShaderStage.VERTEX | GPUShaderStage.FRAGMENT,
        buffer: { type: 'uniform' }
    }]
});

const pipelineLayout = device.createPipelineLayout({
    bindGroupLayouts: [bindGroupLayout]
});

const uniformBuffer = device.createBuffer({
    size: 16,
    usage: GPUBufferUsage.UNIFORM | GPUBufferUsage.COPY_DST
});

const bindGroup = device.createBindGroup({
    layout: bindGroupLayout,
    entries: [{ binding: 0, resource: { buffer: uniformBuffer } }]
});

// Pipeline 1: Write to stencil (circle mask)
const stencilWritePipeline = device.createRenderPipeline({
    layout: pipelineLayout,
    vertex: { module: stencilWriteShader, entryPoint: 'vs' },
    fragment: {
        module: stencilWriteShader,
        entryPoint: 'fs',
        targets: [{
            format,
            writeMask: 0  // Don't write to color buffer
        }]
    },
    primitive: { topology: 'triangle-list' },
    depthStencil: {
        format: 'depth24plus-stencil8',
        depthWriteEnabled: false,
        depthCompare: 'always',
        stencilFront: {
            compare: 'always',
            passOp: 'replace',
            failOp: 'keep',
            depthFailOp: 'keep'
        },
        stencilBack: {
            compare: 'always',
            passOp: 'replace',
            failOp: 'keep',
            depthFailOp: 'keep'
        },
        stencilWriteMask: 0xFF,
        stencilReadMask: 0xFF
    }
});

// Pipeline 2: Render pattern where stencil == 1 (inside circle)
const renderPipeline = device.createRenderPipeline({
    layout: pipelineLayout,
    vertex: { module: renderShader, entryPoint: 'vs' },
    fragment: {
        module: renderShader,
        entryPoint: 'fs',
        targets: [{ format }]
    },
    primitive: { topology: 'triangle-strip' },
    depthStencil: {
        format: 'depth24plus-stencil8',
        depthWriteEnabled: false,
        depthCompare: 'always',
        stencilFront: {
            compare: 'equal',
            passOp: 'keep',
            failOp: 'keep',
            depthFailOp: 'keep'
        },
        stencilBack: {
            compare: 'equal',
            passOp: 'keep',
            failOp: 'keep',
            depthFailOp: 'keep'
        },
        stencilWriteMask: 0x00,
        stencilReadMask: 0xFF
    }
});

// Pipeline 3: Render background where stencil != 1 (outside circle)
const bgPipeline = device.createRenderPipeline({
    layout: pipelineLayout,
    vertex: { module: bgShader, entryPoint: 'vs' },
    fragment: {
        module: bgShader,
        entryPoint: 'fs',
        targets: [{ format }]
    },
    primitive: { topology: 'triangle-strip' },
    depthStencil: {
        format: 'depth24plus-stencil8',
        depthWriteEnabled: false,
        depthCompare: 'always',
        stencilFront: {
            compare: 'not-equal',
            passOp: 'keep',
            failOp: 'keep',
            depthFailOp: 'keep'
        },
        stencilBack: {
            compare: 'not-equal',
            passOp: 'keep',
            failOp: 'keep',
            depthFailOp: 'keep'
        },
        stencilWriteMask: 0x00,
        stencilReadMask: 0xFF
    }
});

let frame = 0;

function render() {
    frame++;
    const time = frame * 0.02;
    const aspect = pixelWidth / pixelHeight;

    device.queue.writeBuffer(uniformBuffer, 0, new Float32Array([time, aspect, pixelWidth, pixelHeight]));

    const commandEncoder = device.createCommandEncoder();
    const depthStencilView = depthStencilTexture.createView();

    const renderPass = commandEncoder.beginRenderPass({
        colorAttachments: [{
            view: context.getCurrentTexture().createView(),
            loadOp: 'clear',
            storeOp: 'store',
            clearValue: { r: 0.1, g: 0.1, b: 0.15, a: 1 }
        }],
        depthStencilAttachment: {
            view: depthStencilView,
            depthLoadOp: 'clear',
            depthStoreOp: 'store',
            depthClearValue: 1.0,
            stencilLoadOp: 'clear',
            stencilStoreOp: 'store',
            stencilClearValue: 0
        }
    });

    // Pass 1: Write circular stencil mask
    renderPass.setPipeline(stencilWritePipeline);
    renderPass.setBindGroup(0, bindGroup);
    renderPass.setStencilReference(1);
    renderPass.draw(36 * 3);  // 36 segments * 3 vertices per triangle

    // Pass 2: Draw background where stencil != 1
    renderPass.setPipeline(bgPipeline);
    renderPass.setBindGroup(0, bindGroup);
    renderPass.setStencilReference(1);
    renderPass.draw(4);

    // Pass 3: Draw animated pattern where stencil == 1
    renderPass.setPipeline(renderPipeline);
    renderPass.setBindGroup(0, bindGroup);
    renderPass.setStencilReference(1);
    renderPass.draw(4);

    renderPass.end();

    device.queue.submit([commandEncoder.finish()]);
    requestAnimationFrame(render);
}

console.log('=== Stencil Buffer Demo ===');
console.log('A rotating circular mask reveals an animated plasma pattern');

render();

})();
