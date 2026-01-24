// Rotating Colored Triangle - WebGPU JS Phase 2 Demo
// Demonstrates: vertex buffers, uniform buffers, bind groups

(async function() {

const adapter = await navigator.gpu.requestAdapter();
const device = await adapter.requestDevice();
const context = canvas.getContext('webgpu');
const format = navigator.gpu.getPreferredCanvasFormat();
context.configure({ device, format });

// Vertex data: position (x,y) + color (r,g,b)
const vertices = new Float32Array([
    // x,    y,    r,   g,   b
     0.0,  0.5,  1.0, 0.0, 0.0,  // top - red
    -0.5, -0.5,  0.0, 1.0, 0.0,  // bottom left - green
     0.5, -0.5,  0.0, 0.0, 1.0,  // bottom right - blue
]);

const vertexBuffer = device.createBuffer({
    size: vertices.byteLength,
    usage: GPUBufferUsage.VERTEX | GPUBufferUsage.COPY_DST,
});
device.queue.writeBuffer(vertexBuffer, 0, vertices);

// Uniform buffer for rotation matrix (4x4 = 16 floats = 64 bytes)
const uniformBuffer = device.createBuffer({
    size: 64,
    usage: GPUBufferUsage.UNIFORM | GPUBufferUsage.COPY_DST,
});

const shader = device.createShaderModule({ code: `
    struct Uniforms {
        matrix: mat4x4f,
    }
    @group(0) @binding(0) var<uniform> uniforms: Uniforms;

    struct VertexOutput {
        @builtin(position) position: vec4f,
        @location(0) color: vec3f,
    }

    @vertex fn vs(@location(0) pos: vec2f, @location(1) color: vec3f) -> VertexOutput {
        var out: VertexOutput;
        out.position = uniforms.matrix * vec4f(pos, 0.0, 1.0);
        out.color = color;
        return out;
    }

    @fragment fn fs(@location(0) color: vec3f) -> @location(0) vec4f {
        return vec4f(color, 1.0);
    }
`});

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

const pipeline = device.createRenderPipeline({
    layout: pipelineLayout,
    vertex: {
        module: shader,
        entryPoint: 'vs',
        buffers: [{
            arrayStride: 20,  // 5 floats * 4 bytes
            attributes: [
                { format: 'float32x2', offset: 0, shaderLocation: 0 },  // position
                { format: 'float32x3', offset: 8, shaderLocation: 1 }, // color
            ]
        }]
    },
    fragment: {
        module: shader,
        entryPoint: 'fs',
        targets: [{ format }]
    }
});

const bindGroup = device.createBindGroup({
    layout: bindGroupLayout,
    entries: [{ binding: 0, resource: { buffer: uniformBuffer } }]
});

let angle = 0;

function frame() {
    angle += 0.02;
    const c = Math.cos(angle), s = Math.sin(angle);
    // Column-major 4x4 rotation matrix (rotation around Z axis)
    const matrix = new Float32Array([
        c, s, 0, 0,
       -s, c, 0, 0,
        0, 0, 1, 0,
        0, 0, 0, 1,
    ]);
    device.queue.writeBuffer(uniformBuffer, 0, matrix);

    const encoder = device.createCommandEncoder();
    const pass = encoder.beginRenderPass({
        colorAttachments: [{
            view: context.getCurrentTexture().createView(),
            clearValue: { r: 0.1, g: 0.1, b: 0.2, a: 1.0 },
            loadOp: 'clear', storeOp: 'store'
        }]
    });

    pass.setPipeline(pipeline);
    pass.setBindGroup(0, bindGroup);
    pass.setVertexBuffer(0, vertexBuffer);
    pass.draw(3);
    pass.end();

    device.queue.submit([encoder.finish()]);
    requestAnimationFrame(frame);
}

frame();

})();
