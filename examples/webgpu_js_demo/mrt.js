// Multiple Render Targets (MRT) Demo
// Renders to 3 textures simultaneously: color, normals, position
// Then displays them side by side

(async function() {

const adapter = await navigator.gpu.requestAdapter();
const device = await adapter.requestDevice();
const context = canvas.getContext('webgpu');
const format = navigator.gpu.getPreferredCanvasFormat();
context.configure({ device, format });

// Track canvas dimensions
let pixelWidth = _gpu_getCanvasWidth();
let pixelHeight = _gpu_getCanvasHeight();

// Create G-buffer textures (color, normals, position)
const gBufferFormat = 'rgba16float';
const gBufferUsage = GPUTextureUsage.RENDER_ATTACHMENT | GPUTextureUsage.TEXTURE_BINDING;

function createGBufferTextures() {
    return {
        color: device.createTexture({
            size: { width: pixelWidth, height: pixelHeight },
            format: gBufferFormat,
            usage: gBufferUsage
        }),
        normal: device.createTexture({
            size: { width: pixelWidth, height: pixelHeight },
            format: gBufferFormat,
            usage: gBufferUsage
        }),
        position: device.createTexture({
            size: { width: pixelWidth, height: pixelHeight },
            format: gBufferFormat,
            usage: gBufferUsage
        })
    };
}

let gBufferTextures = createGBufferTextures();

// G-buffer shader - outputs to 3 render targets
const gBufferShader = device.createShaderModule({ code: `
struct VSOutput {
    @builtin(position) position: vec4f,
    @location(0) worldPos: vec3f,
    @location(1) normal: vec3f,
    @location(2) color: vec3f
}

struct Uniforms {
    time: f32,
    _pad: vec3f
}
@group(0) @binding(0) var<uniform> u: Uniforms;

@vertex fn vs(@builtin(vertex_index) i: u32) -> VSOutput {
    // Simple quad with varying normals and positions
    var pos = array<vec2f, 4>(
        vec2f(-0.8, -0.8),
        vec2f(0.8, -0.8),
        vec2f(-0.8, 0.8),
        vec2f(0.8, 0.8)
    );

    var out: VSOutput;
    let p = pos[i];

    // Animate position
    let wave = sin(u.time + p.x * 3.0) * 0.1;
    out.position = vec4f(p.x, p.y + wave, 0.0, 1.0);

    // World position (for G-buffer)
    out.worldPos = vec3f(p.x, p.y + wave, 0.0);

    // Normal varies across surface
    out.normal = normalize(vec3f(
        sin(p.x * 3.14),
        sin(p.y * 3.14),
        1.0
    ));

    // Color varies across surface
    out.color = vec3f(
        0.5 + 0.5 * p.x,
        0.5 + 0.5 * p.y,
        0.8
    );

    return out;
}

struct GBufferOutput {
    @location(0) color: vec4f,
    @location(1) normal: vec4f,
    @location(2) position: vec4f
}

@fragment fn fs(in: VSOutput) -> GBufferOutput {
    var out: GBufferOutput;
    out.color = vec4f(in.color, 1.0);
    out.normal = vec4f(in.normal * 0.5 + 0.5, 1.0);  // Map [-1,1] to [0,1]
    out.position = vec4f(in.worldPos * 0.5 + 0.5, 1.0);  // Map to visible range
    return out;
}
`});

// Composite shader - displays the 3 G-buffer textures side by side
const compositeShader = device.createShaderModule({ code: `
@group(0) @binding(0) var colorTex: texture_2d<f32>;
@group(0) @binding(1) var normalTex: texture_2d<f32>;
@group(0) @binding(2) var positionTex: texture_2d<f32>;

struct CompositeParams {
    width: f32,
    height: f32,
    _pad: vec2f
}
@group(0) @binding(3) var<uniform> params: CompositeParams;

@vertex fn vs(@builtin(vertex_index) i: u32) -> @builtin(position) vec4f {
    var pos = array<vec2f, 4>(
        vec2f(-1, -1), vec2f(1, -1), vec2f(-1, 1), vec2f(1, 1)
    );
    return vec4f(pos[i], 0.0, 1.0);
}

@fragment fn fs(@builtin(position) pos: vec4f) -> @location(0) vec4f {
    let pixelCoord = vec2i(pos.xy);
    let width = i32(params.width);

    // Split screen into 3 vertical sections using textureLoad (uniform control flow)
    let section = i32(pos.x) / (width / 3);
    let localX = i32(pos.x) % (width / 3);
    let sampleCoord = vec2i(localX * 3, i32(pos.y));

    // Sample from appropriate texture based on section
    let colorSample = textureLoad(colorTex, sampleCoord, 0);
    let normalSample = textureLoad(normalTex, sampleCoord, 0);
    let positionSample = textureLoad(positionTex, sampleCoord, 0);

    // Use select for uniform control flow
    var result = colorSample;
    result = select(result, normalSample, section == 1);
    result = select(result, positionSample, section == 2);
    return result;
}
`});

// G-buffer pipeline with MRT
const gBufferBindGroupLayout = device.createBindGroupLayout({
    entries: [{
        binding: 0,
        visibility: GPUShaderStage.VERTEX,
        buffer: { type: 'uniform' }
    }]
});

const gBufferPipelineLayout = device.createPipelineLayout({
    bindGroupLayouts: [gBufferBindGroupLayout]
});

const gBufferPipeline = device.createRenderPipeline({
    layout: gBufferPipelineLayout,
    vertex: { module: gBufferShader, entryPoint: 'vs' },
    fragment: {
        module: gBufferShader,
        entryPoint: 'fs',
        targets: [
            { format: gBufferFormat },  // color
            { format: gBufferFormat },  // normal
            { format: gBufferFormat }   // position
        ]
    },
    primitive: { topology: 'triangle-strip' }
});

// Composite pipeline
const compositeBindGroupLayout = device.createBindGroupLayout({
    entries: [
        { binding: 0, visibility: GPUShaderStage.FRAGMENT, texture: { sampleType: 'unfilterable-float' } },
        { binding: 1, visibility: GPUShaderStage.FRAGMENT, texture: { sampleType: 'unfilterable-float' } },
        { binding: 2, visibility: GPUShaderStage.FRAGMENT, texture: { sampleType: 'unfilterable-float' } },
        { binding: 3, visibility: GPUShaderStage.FRAGMENT, buffer: { type: 'uniform' } }
    ]
});

const compositePipelineLayout = device.createPipelineLayout({
    bindGroupLayouts: [compositeBindGroupLayout]
});

const compositePipeline = device.createRenderPipeline({
    layout: compositePipelineLayout,
    vertex: { module: compositeShader, entryPoint: 'vs' },
    fragment: {
        module: compositeShader,
        entryPoint: 'fs',
        targets: [{ format }]
    },
    primitive: { topology: 'triangle-strip' }
});

// Uniform buffer (must be at least 32 bytes)
const uniformBuffer = device.createBuffer({
    size: 32,
    usage: GPUBufferUsage.UNIFORM | GPUBufferUsage.COPY_DST
});

// Composite params buffer
const compositeParamsBuffer = device.createBuffer({
    size: 16,
    usage: GPUBufferUsage.UNIFORM | GPUBufferUsage.COPY_DST
});

// Bind groups
const gBufferBindGroup = device.createBindGroup({
    layout: gBufferBindGroupLayout,
    entries: [{ binding: 0, resource: { buffer: uniformBuffer } }]
});

function createCompositeBindGroup() {
    return device.createBindGroup({
        layout: compositeBindGroupLayout,
        entries: [
            { binding: 0, resource: gBufferTextures.color.createView() },
            { binding: 1, resource: gBufferTextures.normal.createView() },
            { binding: 2, resource: gBufferTextures.position.createView() },
            { binding: 3, resource: { buffer: compositeParamsBuffer } }
        ]
    });
}

let compositeBindGroup = createCompositeBindGroup();

// Handle resize
canvas.addEventListener('resize', function(event) {
    pixelWidth = _gpu_getCanvasWidth();
    pixelHeight = _gpu_getCanvasHeight();

    gBufferTextures.color.destroy();
    gBufferTextures.normal.destroy();
    gBufferTextures.position.destroy();
    gBufferTextures = createGBufferTextures();
    compositeBindGroup = createCompositeBindGroup();
});

let frame = 0;

function render() {
    frame++;
    const time = frame * 0.02;

    device.queue.writeBuffer(uniformBuffer, 0, new Float32Array([time, 0, 0, 0]));
    device.queue.writeBuffer(compositeParamsBuffer, 0, new Float32Array([pixelWidth, pixelHeight, 0, 0]));

    const commandEncoder = device.createCommandEncoder();

    // Pass 1: Render to G-buffer (3 render targets)
    const gBufferPass = commandEncoder.beginRenderPass({
        colorAttachments: [
            {
                view: gBufferTextures.color.createView(),
                loadOp: 'clear',
                storeOp: 'store',
                clearValue: { r: 0, g: 0, b: 0, a: 1 }
            },
            {
                view: gBufferTextures.normal.createView(),
                loadOp: 'clear',
                storeOp: 'store',
                clearValue: { r: 0.5, g: 0.5, b: 1, a: 1 }  // Default normal pointing up
            },
            {
                view: gBufferTextures.position.createView(),
                loadOp: 'clear',
                storeOp: 'store',
                clearValue: { r: 0, g: 0, b: 0, a: 1 }
            }
        ]
    });
    gBufferPass.setPipeline(gBufferPipeline);
    gBufferPass.setBindGroup(0, gBufferBindGroup);
    gBufferPass.draw(4);
    gBufferPass.end();

    // Pass 2: Composite G-buffer to screen
    const compositePass = commandEncoder.beginRenderPass({
        colorAttachments: [{
            view: context.getCurrentTexture().createView(),
            loadOp: 'clear',
            storeOp: 'store',
            clearValue: { r: 0.1, g: 0.1, b: 0.15, a: 1 }
        }]
    });
    compositePass.setPipeline(compositePipeline);
    compositePass.setBindGroup(0, compositeBindGroup);
    compositePass.draw(4);
    compositePass.end();

    device.queue.submit([commandEncoder.finish()]);
    requestAnimationFrame(render);
}

render();

})();
