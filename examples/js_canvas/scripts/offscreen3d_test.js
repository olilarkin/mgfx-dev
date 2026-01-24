// Offscreen3DTexture Test
// Renders a colored triangle with WebGPU to an offscreen texture,
// then draws it to Canvas 2D with rotation.

// Create offscreen texture
const offscreen = createOffscreen3DTexture(256, 256, {
    format: 'bgra8unorm',
    sampleCount: 1,
    depth: false
});

if (!offscreen) {
    console.error('Failed to create offscreen 3D texture');
}

// Get WebGPU device
navigator.gpu.requestAdapter().then(adapter => {
    return adapter.requestDevice();
}).then(device => {
    // Create shader
    const shaderCode = `
@vertex
fn vs_main(@builtin(vertex_index) vertexIndex: u32) -> @builtin(position) vec4f {
    var positions = array<vec2f, 3>(
        vec2f(0.0, 0.5),
        vec2f(-0.5, -0.5),
        vec2f(0.5, -0.5)
    );
    return vec4f(positions[vertexIndex], 0.0, 1.0);
}

@fragment
fn fs_main() -> @location(0) vec4f {
    return vec4f(1.0, 0.5, 0.0, 1.0);  // Orange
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

    function render() {
        // Clear background
        ctx.fillStyle = '#1a1a2e';
        ctx.fillRect(0, 0, canvas.width, canvas.height);

        // Render WebGPU triangle to offscreen texture
        const encoder = device.createCommandEncoder();
        const pass = offscreen.beginRenderPass(encoder, {
            clearColor: [0.1, 0.1, 0.2, 1.0],
            loadOp: 'clear',
            storeOp: 'store'
        });

        pass.setPipeline(pipeline);
        pass.draw(3);
        pass.end();

        device.queue.submit([encoder.finish()]);

        // Draw title
        ctx.fillStyle = 'white';
        ctx.font = '18px sans-serif';
        ctx.fillText('Offscreen3DTexture Test', 20, 30);
        ctx.font = '14px sans-serif';
        ctx.fillStyle = '#888';
        ctx.fillText('WebGPU triangle rendered to offscreen texture, drawn with Canvas 2D', 20, 55);

        // Draw the offscreen texture with rotation
        const centerX = canvas.width / 2;
        const centerY = canvas.height / 2;
        const size = 200;

        ctx.save();
        ctx.translate(centerX, centerY);
        ctx.rotate(angle);
        ctx.translate(-size / 2, -size / 2);

        // Draw the offscreen 3D texture
        ctx.drawImage(offscreen, 0, 0, size, size);

        ctx.restore();

        // Draw a second copy scaled
        ctx.save();
        ctx.translate(canvas.width - 140, canvas.height - 140);
        ctx.rotate(-angle * 0.5);
        ctx.drawImage(offscreen, -50, -50, 100, 100);
        ctx.restore();

        // Update angle
        angle += 0.02;

        requestAnimationFrame(render);
    }

    console.log('Offscreen3DTexture test started');
    console.log('  Texture size:', offscreen.width, 'x', offscreen.height);
    console.log('  Sample count:', offscreen.sampleCount);

    render();
});
