// Offscreen3DTexture + Post-Processing Test
// Renders WebGPU 3D content, draws it with Canvas 2D, then applies post-processing

// Create offscreen texture
const offscreen = createOffscreen3DTexture(256, 256, {
    format: 'bgra8unorm',
    sampleCount: 1,
    depth: false
});

if (!offscreen) {
    console.error('Failed to create offscreen 3D texture');
}

// Enable post-processing with correct API
postprocess.addEffect('vignette', { intensity: 0.5 });
postprocess.addEffect('chromatic', { intensity: 0.003 });
postprocess.enabled = true;

// Get WebGPU device
navigator.gpu.requestAdapter().then(adapter => {
    return adapter.requestDevice();
}).then(device => {
    // Create shader with per-vertex colors
    const shaderCode = `
struct VertexOutput {
    @builtin(position) position: vec4f,
    @location(0) color: vec4f
}

@vertex
fn vs_main(@builtin(vertex_index) vertexIndex: u32) -> VertexOutput {
    var positions = array<vec2f, 3>(
        vec2f(0.0, 0.5),
        vec2f(-0.5, -0.5),
        vec2f(0.5, -0.5)
    );
    var colors = array<vec4f, 3>(
        vec4f(1.0, 0.0, 0.0, 1.0),  // Red
        vec4f(0.0, 1.0, 0.0, 1.0),  // Green
        vec4f(0.0, 0.0, 1.0, 1.0)   // Blue
    );
    var out: VertexOutput;
    out.position = vec4f(positions[vertexIndex], 0.0, 1.0);
    out.color = colors[vertexIndex];
    return out;
}

@fragment
fn fs_main(in: VertexOutput) -> @location(0) vec4f {
    return in.color;
}
`;

    const shaderModule = device.createShaderModule({ code: shaderCode });

    // Create pipeline
    const pipeline = device.createRenderPipeline({
        vertex: {
            module: shaderModule,
            entryPoint: 'vs_main'
        },
        fragment: {
            module: shaderModule,
            entryPoint: 'fs_main',
            targets: [{ format: 'bgra8unorm' }]
        },
        primitive: {
            topology: 'triangle-list'
        }
    });

    let angle = 0;
    let time = 0;

    function render() {
        // Clear background with gradient
        const gradient = ctx.createLinearGradient(0, 0, 0, canvas.height);
        gradient.addColorStop(0, '#1a1a3e');
        gradient.addColorStop(1, '#0a0a1e');
        ctx.fillStyle = gradient;
        ctx.fillRect(0, 0, canvas.width, canvas.height);

        // Render WebGPU triangle to offscreen texture
        const encoder = device.createCommandEncoder();
        const pass = offscreen.beginRenderPass(encoder, {
            clearColor: [0.0, 0.0, 0.0, 0.0],  // Transparent
            loadOp: 'clear',
            storeOp: 'store'
        });

        pass.setPipeline(pipeline);
        pass.draw(3);
        pass.end();

        device.queue.submit([encoder.finish()]);

        // Draw multiple copies with different transforms
        const copies = 5;
        for (let i = 0; i < copies; i++) {
            const x = canvas.width / 2 + Math.cos(angle + i * Math.PI * 2 / copies) * 150;
            const y = canvas.height / 2 + Math.sin(angle + i * Math.PI * 2 / copies) * 100;
            const size = 80 + Math.sin(time * 2 + i) * 20;

            ctx.save();
            ctx.translate(x, y);
            ctx.rotate(angle * 2 + i * 0.5);
            ctx.drawImage(offscreen, -size / 2, -size / 2, size, size);
            ctx.restore();
        }

        // Draw title
        ctx.fillStyle = 'white';
        ctx.font = '18px sans-serif';
        ctx.fillText('Offscreen3D + Post-Processing', 20, 30);
        ctx.font = '14px sans-serif';
        ctx.fillStyle = '#aaa';
        ctx.fillText('WebGPU triangles + Canvas 2D + vignette + chromatic aberration', 20, 55);

        // Update animation
        angle += 0.01;
        time += 0.016;

        requestAnimationFrame(render);
    }

    console.log('Offscreen3D + Post-Processing test started');
    render();
});
