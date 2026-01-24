// Blending Demo - Overlapping transparent quads with alpha blending
(async function main() {
    const adapter = await navigator.gpu.requestAdapter();
    const device = await adapter.requestDevice();

    const context = canvas.getContext('webgpu');
    const format = navigator.gpu.getPreferredCanvasFormat();
    context.configure({ device, format });

    const shader = device.createShaderModule({ code: `
struct Uniforms {
    color: vec4f,
    offset: vec2f,
    _pad: vec2f
}
@group(0) @binding(0) var<uniform> u: Uniforms;

@vertex fn vs(@builtin(vertex_index) i: u32) -> @builtin(position) vec4f {
    var pos = array<vec2f, 4>(
        vec2f(-0.4, -0.4),
        vec2f(0.4, -0.4),
        vec2f(-0.4, 0.4),
        vec2f(0.4, 0.4)
    );
    return vec4f(pos[i] + u.offset, 0.0, 1.0);
}

@fragment fn fs() -> @location(0) vec4f {
    return u.color;
}
`});

    // Create explicit bind group layout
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

    const pipeline = device.createRenderPipeline({
        layout: pipelineLayout,
        vertex: { module: shader, entryPoint: 'vs' },
        fragment: {
            module: shader,
            entryPoint: 'fs',
            targets: [{
                format,
                blend: {
                    color: { operation: 'add', srcFactor: 'src-alpha', dstFactor: 'one-minus-src-alpha' },
                    alpha: { operation: 'add', srcFactor: 'one', dstFactor: 'one-minus-src-alpha' }
                }
            }]
        },
        primitive: { topology: 'triangle-strip' }
    });

    // Create uniform buffers for 3 colored quads
    const quads = [
        { color: [1.0, 0.0, 0.0, 0.6], offset: [-0.25, 0.2] },   // Red, semi-transparent
        { color: [0.0, 1.0, 0.0, 0.6], offset: [0.0, -0.1] },    // Green, semi-transparent
        { color: [0.0, 0.0, 1.0, 0.6], offset: [0.25, 0.2] }     // Blue, semi-transparent
    ];

    const uniformBuffers = [];
    const bindGroups = [];

    for (const quad of quads) {
        const uniformBuffer = device.createBuffer({
            size: 32, // vec4f color + vec2f offset + vec2f padding
            usage: GPUBufferUsage.UNIFORM | GPUBufferUsage.COPY_DST
        });

        const uniformData = new Float32Array([
            ...quad.color,
            ...quad.offset,
            0, 0 // padding
        ]);
        device.queue.writeBuffer(uniformBuffer, 0, uniformData);

        const bindGroup = device.createBindGroup({
            layout: bindGroupLayout,
            entries: [{ binding: 0, resource: { buffer: uniformBuffer } }]
        });

        uniformBuffers.push(uniformBuffer);
        bindGroups.push(bindGroup);
    }

    let frame = 0;

    function render() {
        frame++;

        // Animate quad positions
        const time = frame * 0.02;
        const animatedQuads = [
            { color: [1.0, 0.0, 0.0, 0.6], offset: [-0.25 + Math.sin(time) * 0.1, 0.2 + Math.cos(time) * 0.1] },
            { color: [0.0, 1.0, 0.0, 0.6], offset: [Math.cos(time * 0.7) * 0.15, -0.1 + Math.sin(time * 0.7) * 0.1] },
            { color: [0.0, 0.0, 1.0, 0.6], offset: [0.25 + Math.sin(time * 1.3) * 0.1, 0.2 + Math.cos(time * 1.3) * 0.1] }
        ];

        // Update uniform buffers
        for (let i = 0; i < animatedQuads.length; i++) {
            const quad = animatedQuads[i];
            const uniformData = new Float32Array([
                ...quad.color,
                ...quad.offset,
                0, 0
            ]);
            device.queue.writeBuffer(uniformBuffers[i], 0, uniformData);
        }

        const commandEncoder = device.createCommandEncoder();
        const textureView = context.getCurrentTexture().createView();

        const renderPass = commandEncoder.beginRenderPass({
            colorAttachments: [{
                view: textureView,
                loadOp: 'clear',
                storeOp: 'store',
                clearValue: { r: 0.1, g: 0.1, b: 0.15, a: 1.0 }
            }]
        });

        renderPass.setPipeline(pipeline);

        // Draw quads in order (back to front for correct blending)
        for (let i = 0; i < bindGroups.length; i++) {
            renderPass.setBindGroup(0, bindGroups[i]);
            renderPass.draw(4);
        }

        renderPass.end();
        device.queue.submit([commandEncoder.finish()]);

        requestAnimationFrame(render);
    }

    render();
})().catch(err => console.error('Blending Demo Error:', err));
