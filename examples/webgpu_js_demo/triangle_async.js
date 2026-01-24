// WebGPU JavaScript Triangle Demo (Async version)
// Tests Promise resolution with async/await

console.log("WebGPU Triangle Demo (async) starting...");

(async function main() {
    console.log("Requesting adapter...");
    const adapter = await navigator.gpu.requestAdapter();
    console.log("Got adapter:", adapter);

    console.log("Requesting device...");
    const device = await adapter.requestDevice();
    console.log("Got device:", device);

    // Configure canvas context
    const context = canvas.getContext('webgpu');
    const format = navigator.gpu.getPreferredCanvasFormat();
    console.log("Format:", format);
    context.configure({ device, format });

    // Create shader module
    const shader = device.createShaderModule({
        code: `
            @vertex fn vs(@builtin(vertex_index) i: u32) -> @builtin(position) vec4f {
                var pos = array<vec2f, 3>(
                    vec2f( 0.0,  0.5),
                    vec2f(-0.5, -0.5),
                    vec2f( 0.5, -0.5)
                );
                return vec4f(pos[i], 0.0, 1.0);
            }

            @fragment fn fs() -> @location(0) vec4f {
                return vec4f(0.0, 1.0, 0.0, 1.0);  // GREEN to distinguish from sync version
            }
        `
    });

    // Create render pipeline
    const pipeline = device.createRenderPipeline({
        layout: 'auto',
        vertex: { module: shader, entryPoint: 'vs' },
        fragment: { module: shader, entryPoint: 'fs', targets: [{ format }] }
    });

    console.log("Pipeline created, starting render loop...");

    // Render loop
    function frame() {
        const encoder = device.createCommandEncoder();
        const pass = encoder.beginRenderPass({
            colorAttachments: [{
                view: context.getCurrentTexture().createView(),
                clearValue: { r: 0.2, g: 0.0, b: 0.3, a: 1.0 },  // Purple background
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
})().catch(err => console.error('WebGPU Error:', err));
