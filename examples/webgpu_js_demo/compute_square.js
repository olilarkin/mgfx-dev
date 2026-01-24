// Compute Shader Demo - Parallel Array Squaring with Readback
// Demonstrates: compute pipelines, storage buffers, buffer mapping

(async function() {

const adapter = await navigator.gpu.requestAdapter();
const device = await adapter.requestDevice();

const ARRAY_SIZE = 16;  // Small for easy verification
const WORKGROUP_SIZE = 64;

// Create input buffer with values 0, 1, 2, ...
const inputData = new Float32Array(ARRAY_SIZE);
for (let i = 0; i < ARRAY_SIZE; i++) inputData[i] = i;

const inputBuffer = device.createBuffer({
    size: inputData.byteLength,
    usage: GPUBufferUsage.STORAGE | GPUBufferUsage.COPY_DST,
});
device.queue.writeBuffer(inputBuffer, 0, inputData);

// Create output buffer (with COPY_SRC for readback)
const outputBuffer = device.createBuffer({
    size: ARRAY_SIZE * 4,
    usage: GPUBufferUsage.STORAGE | GPUBufferUsage.COPY_SRC,
});

// Create staging buffer for readback (MAP_READ)
const stagingBuffer = device.createBuffer({
    size: ARRAY_SIZE * 4,
    usage: GPUBufferUsage.MAP_READ | GPUBufferUsage.COPY_DST,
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

// Dispatch compute shader and copy to staging buffer
const encoder = device.createCommandEncoder();

const computePass = encoder.beginComputePass();
computePass.setPipeline(computePipeline);
computePass.setBindGroup(0, bindGroup);
computePass.dispatchWorkgroups(Math.ceil(ARRAY_SIZE / WORKGROUP_SIZE));
computePass.end();

// Copy output to staging buffer for readback
encoder.copyBufferToBuffer(outputBuffer, 0, stagingBuffer, 0, ARRAY_SIZE * 4);

device.queue.submit([encoder.finish()]);

// Read back results
await stagingBuffer.mapAsync(GPUMapMode.READ);
const resultData = new Float32Array(stagingBuffer.getMappedRange());

// Verify results
console.log('=== Compute Shader Verification ===');
console.log('Input:    [' + Array.from(inputData).join(', ') + ']');
console.log('Output:   [' + Array.from(resultData).join(', ') + ']');

let allCorrect = true;
for (let i = 0; i < ARRAY_SIZE; i++) {
    const expected = i * i;
    if (resultData[i] !== expected) {
        console.log('ERROR: index ' + i + ' expected ' + expected + ' got ' + resultData[i]);
        allCorrect = false;
    }
}

if (allCorrect) {
    console.log('SUCCESS: All ' + ARRAY_SIZE + ' values verified correctly!');
}

stagingBuffer.unmap();

// Visual feedback
const context = canvas.getContext('webgpu');
const format = navigator.gpu.getPreferredCanvasFormat();
context.configure({ device, format });

function frame() {
    const renderEncoder = device.createCommandEncoder();
    const renderPass = renderEncoder.beginRenderPass({
        colorAttachments: [{
            view: context.getCurrentTexture().createView(),
            clearValue: allCorrect
                ? { r: 0.2, g: 0.8, b: 0.4, a: 1.0 }   // Green = success
                : { r: 0.8, g: 0.2, b: 0.2, a: 1.0 },  // Red = failure
            loadOp: 'clear', storeOp: 'store'
        }]
    });
    renderPass.end();
    device.queue.submit([renderEncoder.finish()]);
    requestAnimationFrame(frame);
}

frame();

})();
