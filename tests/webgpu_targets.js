function check(ok, message) {
    if (!ok) throw Error(message);
}
const adapter = await navigator.gpu.requestAdapter({featureLevel: "compatibility"});
const unsupported = await adapter.requestDevice({requiredFeatures: ["missing-feature"]}).catch(e => e);
check(unsupported instanceof TypeError, "unsupported device feature accepted");
const plain = await adapter.requestDevice();
check(plain.features.has("core-features-and-limits"), "expected a core WebGPU device");
check(!plain.features.has("float32-filterable"), "optional feature was not requested");
const device = await adapter.requestDevice({requiredFeatures: [...adapter.features]});
for (const name of adapter.features) check(device.features.has(name), name);

device.pushErrorScope("validation");
// Interpolate the midpoint between two texels. Fall back to normalized data
// when float filtering is unavailable on the shared device.
const floats = device.features.has("float32-filterable");
const input = device.createTexture({
    size: [2, 1], format: floats ? "r32float" : "r8unorm",
    usage: GPUTextureUsage.TEXTURE_BINDING | GPUTextureUsage.COPY_DST
});
const data = floats ? new Float32Array([0, 1]) : new Uint8Array([0, 255]);
device.queue.writeTexture({texture: input}, data, {bytesPerRow: data.byteLength}, [2, 1]);
const module = device.createShaderModule({code: `
    @group(0) @binding(0) var s: sampler;
    @group(0) @binding(1) var t: texture_2d<f32>;
    @vertex fn vs(@builtin(vertex_index) i: u32) -> @builtin(position) vec4f {
        let p = array(vec2f(-1, -1), vec2f(3, -1), vec2f(-1, 3));
        return vec4f(p[i], 0, 1);
    }
    struct Outputs {
        @location(0) color: vec4f,
        @location(1) value: f32,
        @location(2) masked: vec4f,
    }
    @fragment fn fs() -> Outputs {
        let x = textureSample(t, s, vec2f(0.5)).r;
        return Outputs(vec4f(1, 0, 0, x), x, vec4f(1));
    }
`});
const format = "rgba8unorm";
const blend = {color: {srcFactor: "src-alpha", dstFactor: "one-minus-src-alpha"}, alpha: {}};
const targets = [{format, blend}, {format: "r8unorm"}, {format, writeMask: 0}];
const descriptor = {layout: "auto", vertex: {module}, fragment: {module, targets}};
const pipeline = device.createRenderPipeline(descriptor);
const group = device.createBindGroup({layout: pipeline.getBindGroupLayout(0), entries: [
    {binding: 0, resource: device.createSampler({minFilter: "linear", magFilter: "linear"})},
    {binding: 1, resource: input.createView()}
]});
const outputs = targets.map(({format}) => device.createTexture({
    size: [1, 1], format, usage: GPUTextureUsage.RENDER_ATTACHMENT | GPUTextureUsage.COPY_SRC
}));
const encoder = device.createCommandEncoder();
const pass = encoder.beginRenderPass({colorAttachments: outputs.map(texture => ({
    view: texture.createView(), loadOp: "clear", clearValue: [0, 0, 1, 1], storeOp: "store"
}))});
pass.setPipeline(pipeline);
pass.setBindGroup(0, group);
pass.draw(3);
pass.end();
const buffer = device.createBuffer({size: 12, usage: GPUBufferUsage.MAP_READ | GPUBufferUsage.COPY_DST});
outputs.forEach((texture, i) => encoder.copyTextureToBuffer({texture}, {buffer, offset: 4 * i}, [1, 1]));
device.queue.submit([encoder.finish()]);
const error = await device.popErrorScope();
check(error === null, error?.message);
await buffer.mapAsync(GPUMapMode.READ);
const bytes = new Uint8Array(buffer.getMappedRange());
const half = v => Math.abs(v - 127.5) <= 1;
check(half(bytes[0]) && bytes[1] === 0 && half(bytes[2]) && half(bytes[3]), "color blend " + bytes);
check(half(bytes[4]), "scalar output " + bytes);
check(bytes.slice(8).join() === "0,0,255,255", "zero write mask " + bytes);
buffer.unmap();

// Do not hide genuinely invalid sampler or blend combinations.
device.pushErrorScope("validation");
const badLayout = device.createBindGroupLayout({entries: [
    {binding: 0, visibility: GPUShaderStage.FRAGMENT, sampler: {type: "filtering"}},
    {binding: 1, visibility: GPUShaderStage.FRAGMENT, texture: {sampleType: "unfilterable-float"}}
]});
device.createRenderPipeline({...descriptor, layout: device.createPipelineLayout({bindGroupLayouts: [badLayout]})});
check((await device.popErrorScope()) instanceof GPUValidationError, "invalid filtering accepted");
device.pushErrorScope("validation");
targets[1].blend = blend;
device.createRenderPipeline(descriptor);
check((await device.popErrorScope()) instanceof GPUValidationError, "missing source alpha accepted");
console.log("WebGPU color targets passed");
