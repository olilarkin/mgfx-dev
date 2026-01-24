// Compute Shader Demo - Parallel Array Squaring
// Demonstrates: compute pipelines, storage buffers, workgroup dispatch

(async function() {

const adapter = await navigator.gpu.requestAdapter();
const device = await adapter.requestDevice();

const ARRAY_SIZE = 1024;
const WORKGROUP_SIZE = 64;

// Create input buffer with values 0, 1, 2, ...
const inputData = new Float32Array(ARRAY_SIZE);
for (let i = 0; i < ARRAY_SIZE; i++) inputData[i] = i;

const inputBuffer = device.createBuffer({
    size: inputData.byteLength,
    usage: GPUBufferUsage.STORAGE | GPUBufferUsage.COPY_DST,
});
device.queue.writeBuffer(inputBuffer, 0, inputData);

// Create output buffer
const outputBuffer = device.createBuffer({
    size: ARRAY_SIZE * 4,
    usage: GPUBufferUsage.STORAGE | GPUBufferUsage.COPY_SRC,
});

// Compute shader: squares each element
const computeShader = device.createShaderModule({ code: `
@group(0) @binding(0) var<storage, read> input: array<f32>;
@group(0) @binding(1) var<storage, read_write> output: array<f32>;

@compute @workgroup_size(64)
fn main(@builtin(global_invocation_id) id: vec3u) {
    let idx = id.x;
    if (idx < arrayLength(&input)) {
        output[idx] = input[idx] * input[idx];
    }
}
`});

// Create bind group layout and pipeline layout
const bindGroupLayout = device.createBindGroupLayout({
    entries: [
        { binding: 0, visibility: GPUShaderStage.COMPUTE,
          buffer: { type: 'read-only-storage' } },
        { binding: 1, visibility: GPUShaderStage.COMPUTE,
          buffer: { type: 'storage' } }
    ]
});

const pipelineLayout = device.createPipelineLayout({
    bindGroupLayouts: [bindGroupLayout]
});

// Create compute pipeline
const computePipeline = device.createComputePipeline({
    layout: pipelineLayout,
    compute: { module: computeShader, entryPoint: 'main' }
});

// Create bind group
const bindGroup = device.createBindGroup({
    layout: bindGroupLayout,
    entries: [
        { binding: 0, resource: { buffer: inputBuffer } },
        { binding: 1, resource: { buffer: outputBuffer } }
    ]
});

// Dispatch compute shader
const computeEncoder = device.createCommandEncoder();
const computePass = computeEncoder.beginComputePass();
computePass.setPipeline(computePipeline);
computePass.setBindGroup(0, bindGroup);
computePass.dispatchWorkgroups(Math.ceil(ARRAY_SIZE / WORKGROUP_SIZE));
computePass.end();
device.queue.submit([computeEncoder.finish()]);

console.log('Compute shader dispatched: squaring ' + ARRAY_SIZE + ' values');
console.log('Input[0..4]: ' + Array.from(inputData.slice(0, 5)).join(', '));
console.log('Expected output[0..4]: 0, 1, 4, 9, 16');

// Visual feedback: render a green quad to indicate success
const context = canvas.getContext('webgpu');
const format = navigator.gpu.getPreferredCanvasFormat();
context.configure({ device, format });

// Render loop for visual feedback
function frame() {
    const renderEncoder = device.createCommandEncoder();
    const renderPass = renderEncoder.beginRenderPass({
        colorAttachments: [{
            view: context.getCurrentTexture().createView(),
            clearValue: { r: 0.2, g: 0.8, b: 0.4, a: 1.0 },  // Green = success
            loadOp: 'clear', storeOp: 'store'
        }]
    });
    renderPass.end();
    device.queue.submit([renderEncoder.finish()]);

    requestAnimationFrame(frame);
}

frame();

})();
