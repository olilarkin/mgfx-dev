// Conway's Game of Life - Compute Shader Demo
// Demonstrates: compute shaders, ping-pong buffers, cellular automaton

(async function() {

const adapter = await navigator.gpu.requestAdapter();
const device = await adapter.requestDevice();

const context = canvas.getContext('webgpu');
const format = navigator.gpu.getPreferredCanvasFormat();
context.configure({ device, format });

// Grid dimensions
const GRID_WIDTH = 256;
const GRID_HEIGHT = 256;
const WORKGROUP_SIZE = 8;

// Initialize grid with random cells (~25% alive)
function initializeGrid() {
    const cells = new Uint32Array(GRID_WIDTH * GRID_HEIGHT);
    for (let i = 0; i < cells.length; i++) {
        cells[i] = Math.random() < 0.25 ? 1 : 0;
    }
    return cells;
}

// Create cell buffers (ping-pong)
const cellBuffers = [
    device.createBuffer({
        size: GRID_WIDTH * GRID_HEIGHT * 4,
        usage: GPUBufferUsage.STORAGE | GPUBufferUsage.COPY_DST,
    }),
    device.createBuffer({
        size: GRID_WIDTH * GRID_HEIGHT * 4,
        usage: GPUBufferUsage.STORAGE | GPUBufferUsage.COPY_DST,
    })
];

// Upload initial state
const initialCells = initializeGrid();
device.queue.writeBuffer(cellBuffers[0], 0, initialCells);

// Size uniform buffer
const sizeBuffer = device.createBuffer({
    size: 8,
    usage: GPUBufferUsage.UNIFORM | GPUBufferUsage.COPY_DST,
});
device.queue.writeBuffer(sizeBuffer, 0, new Uint32Array([GRID_WIDTH, GRID_HEIGHT]));

// Compute shader - Game of Life rules
const computeShader = device.createShaderModule({ code: `
@group(0) @binding(0) var<uniform> size: vec2u;
@group(0) @binding(1) var<storage, read> cellsIn: array<u32>;
@group(0) @binding(2) var<storage, read_write> cellsOut: array<u32>;

fn getCell(x: i32, y: i32) -> u32 {
    let w = i32(size.x);
    let h = i32(size.y);
    let wx = ((x % w) + w) % w;
    let wy = ((y % h) + h) % h;
    return cellsIn[u32(wy * w + wx)];
}

@compute @workgroup_size(8, 8)
fn main(@builtin(global_invocation_id) id: vec3u) {
    let x = i32(id.x);
    let y = i32(id.y);
    let w = i32(size.x);
    let h = i32(size.y);

    if (id.x >= size.x || id.y >= size.y) {
        return;
    }

    // Count live neighbors (8 directions with wrapping)
    var neighbors: u32 = 0u;
    neighbors += getCell(x - 1, y - 1);
    neighbors += getCell(x,     y - 1);
    neighbors += getCell(x + 1, y - 1);
    neighbors += getCell(x - 1, y);
    neighbors += getCell(x + 1, y);
    neighbors += getCell(x - 1, y + 1);
    neighbors += getCell(x,     y + 1);
    neighbors += getCell(x + 1, y + 1);

    let idx = u32(y * w + x);
    let alive = cellsIn[idx];

    // Conway's rules: B3/S23
    // Birth: exactly 3 neighbors
    // Survive: 2 or 3 neighbors
    if (alive == 1u) {
        cellsOut[idx] = select(0u, 1u, neighbors == 2u || neighbors == 3u);
    } else {
        cellsOut[idx] = select(0u, 1u, neighbors == 3u);
    }
}
`});

// Render shader - fullscreen quad that samples from cell buffer
const renderShader = device.createShaderModule({ code: `
@group(0) @binding(0) var<uniform> size: vec2u;
@group(0) @binding(1) var<storage, read> cells: array<u32>;

struct VertexOutput {
    @builtin(position) position: vec4f,
    @location(0) uv: vec2f,
}

@vertex
fn vs_main(@builtin(vertex_index) i: u32) -> VertexOutput {
    var pos = array<vec2f, 4>(
        vec2f(-1.0, -1.0),
        vec2f( 1.0, -1.0),
        vec2f(-1.0,  1.0),
        vec2f( 1.0,  1.0)
    );
    var output: VertexOutput;
    output.position = vec4f(pos[i], 0.0, 1.0);
    output.uv = pos[i] * 0.5 + 0.5;
    return output;
}

@fragment
fn fs_main(@location(0) uv: vec2f) -> @location(0) vec4f {
    let x = u32(uv.x * f32(size.x));
    let y = u32((1.0 - uv.y) * f32(size.y));  // Flip Y
    let idx = y * size.x + x;

    let alive = cells[idx];

    // Alive = bright green, dead = dark gray
    if (alive == 1u) {
        return vec4f(0.2, 0.9, 0.3, 1.0);
    } else {
        return vec4f(0.08, 0.08, 0.1, 1.0);
    }
}
`});

// Create bind group layouts
const computeBindGroupLayout = device.createBindGroupLayout({
    entries: [
        { binding: 0, visibility: GPUShaderStage.COMPUTE, buffer: { type: 'uniform' } },
        { binding: 1, visibility: GPUShaderStage.COMPUTE, buffer: { type: 'read-only-storage' } },
        { binding: 2, visibility: GPUShaderStage.COMPUTE, buffer: { type: 'storage' } }
    ]
});

const renderBindGroupLayout = device.createBindGroupLayout({
    entries: [
        { binding: 0, visibility: GPUShaderStage.FRAGMENT, buffer: { type: 'uniform' } },
        { binding: 1, visibility: GPUShaderStage.FRAGMENT, buffer: { type: 'read-only-storage' } }
    ]
});

// Create pipeline layouts
const computePipelineLayout = device.createPipelineLayout({
    bindGroupLayouts: [computeBindGroupLayout]
});

const renderPipelineLayout = device.createPipelineLayout({
    bindGroupLayouts: [renderBindGroupLayout]
});

// Create compute pipeline
const computePipeline = device.createComputePipeline({
    layout: computePipelineLayout,
    compute: { module: computeShader, entryPoint: 'main' }
});

// Create render pipeline
const renderPipeline = device.createRenderPipeline({
    layout: renderPipelineLayout,
    vertex: { module: renderShader, entryPoint: 'vs_main' },
    fragment: {
        module: renderShader,
        entryPoint: 'fs_main',
        targets: [{ format }]
    },
    primitive: { topology: 'triangle-strip' }
});

// Create bind groups for ping-pong
const computeBindGroups = [
    device.createBindGroup({
        layout: computeBindGroupLayout,
        entries: [
            { binding: 0, resource: { buffer: sizeBuffer } },
            { binding: 1, resource: { buffer: cellBuffers[0] } },
            { binding: 2, resource: { buffer: cellBuffers[1] } }
        ]
    }),
    device.createBindGroup({
        layout: computeBindGroupLayout,
        entries: [
            { binding: 0, resource: { buffer: sizeBuffer } },
            { binding: 1, resource: { buffer: cellBuffers[1] } },
            { binding: 2, resource: { buffer: cellBuffers[0] } }
        ]
    })
];

const renderBindGroups = [
    device.createBindGroup({
        layout: renderBindGroupLayout,
        entries: [
            { binding: 0, resource: { buffer: sizeBuffer } },
            { binding: 1, resource: { buffer: cellBuffers[0] } }
        ]
    }),
    device.createBindGroup({
        layout: renderBindGroupLayout,
        entries: [
            { binding: 0, resource: { buffer: sizeBuffer } },
            { binding: 1, resource: { buffer: cellBuffers[1] } }
        ]
    })
];

// Simulation state
let currentBuffer = 0;
let generation = 0;
let lastStepTime = 0;
const stepsPerSecond = 15;

function frame(time) {
    // Step simulation at fixed rate
    if (time - lastStepTime > 1000 / stepsPerSecond) {
        lastStepTime = time;

        // Run compute shader
        const computeEncoder = device.createCommandEncoder();
        const computePass = computeEncoder.beginComputePass();
        computePass.setPipeline(computePipeline);
        computePass.setBindGroup(0, computeBindGroups[currentBuffer]);
        computePass.dispatchWorkgroups(
            Math.ceil(GRID_WIDTH / WORKGROUP_SIZE),
            Math.ceil(GRID_HEIGHT / WORKGROUP_SIZE)
        );
        computePass.end();
        device.queue.submit([computeEncoder.finish()]);

        // Swap buffers
        currentBuffer = 1 - currentBuffer;
        generation++;
    }

    // Render current state
    const renderEncoder = device.createCommandEncoder();
    const renderPass = renderEncoder.beginRenderPass({
        colorAttachments: [{
            view: context.getCurrentTexture().createView(),
            clearValue: { r: 0.0, g: 0.0, b: 0.0, a: 1.0 },
            loadOp: 'clear',
            storeOp: 'store'
        }]
    });
    renderPass.setPipeline(renderPipeline);
    renderPass.setBindGroup(0, renderBindGroups[currentBuffer]);
    renderPass.draw(4);
    renderPass.end();
    device.queue.submit([renderEncoder.finish()]);

    requestAnimationFrame(frame);
}

console.log("Game of Life: " + GRID_WIDTH + "x" + GRID_HEIGHT + " grid");
console.log("Rules: B3/S23 (Conway's standard)");
console.log("Press Cmd+R to reload with new random state");

requestAnimationFrame(frame);

})();
