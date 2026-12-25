function check(value, message) {
    if (!value) throw Error(message);
}
function mustThrow(fn) {
    try { fn(); } catch { return; }
    throw Error("Invalid input accepted");
}
const device = await (await navigator.gpu.requestAdapter()).requestDevice();
const format = "rgba8unorm";
const create = data => new GaussianSplatRenderer(data, format);
mustThrow(() => create(new Float32Array(13)));
mustThrow(() => create(new ArrayBuffer(31)));
mustThrow(() => create(new Float32Array(14)));
const side = 65;
const output = device.createTexture({
    size: [side, side], format, usage: GPUTextureUsage.RENDER_ATTACHMENT | GPUTextureUsage.COPY_SRC
});
const read = device.createBuffer({
    size: 512 * side, usage: GPUBufferUsage.MAP_READ | GPUBufferUsage.COPY_DST
});
async function render(cloud, direction = 1, opacity = 1, distance = 1) {
    const matrix = new Float32Array([
        1,0,0,0, 0,1,0,0, 0,0,direction,distance === 1 ? 0 : 1, 0,0,0.5,distance
    ]);
    const encoder = device.createCommandEncoder();
    const pass = encoder.beginRenderPass({colorAttachments: [{
        view: output.createView(), loadOp: "clear", clearValue: [0,0,0,0], storeOp: "store"
    }]});
    cloud.draw(pass, matrix, side, side, 1, opacity);
    pass.end();
    mustThrow(() => cloud.draw(pass, matrix, side, side));
    encoder.copyTextureToBuffer({texture: output}, {buffer: read, bytesPerRow: 512}, [side,side]);
    device.queue.submit([encoder.finish()]);
    await read.mapAsync(GPUMapMode.READ);
    const bytes = new Uint8Array(read.getMappedRange()).slice();
    read.unmap();
    return (x, y, channel = 3) => bytes[(32 + y) * 512 + (32 + x) * 4 + channel];
}
device.pushErrorScope("validation");
const positions = new Float32Array([
    0,0,-0.25, 0.3,0.3,0.3, 1,0,0,0, 1,0,0,0.5,
    0,0, 0.25, 0.3,0.3,0.3, 1,0,0,0, 0,0,1,0.5,
    0,0, 2.00, 0.3,0.3,0.3, 1,0,0,0, 0,1,0,1
]);
mustThrow(() => new GaussianSplatRenderer(positions, format, "unknown"));
check(create(positions).sortMode === "cpu", "auto should prefer CPU for tiny clouds");
for (const mode of ["cpu", "gpu"]) {
    const pair = new GaussianSplatRenderer(positions, format, mode);
    check(pair.count === 3 && pair.sortMode === mode, "sort mode / count");
    for (const sign of [1, -1, -1]) {
        const pixel = await render(pair, sign);
        const red = pixel(0,0,0), blue = pixel(0,0,2);
        check((red - blue) * sign > 55 && pixel(0,0,1) === 0, "depth sort / clipping");
        check(Math.abs(pixel(0,0) - 191) <= 2, "alpha composition");
    }
}
const bytes = new ArrayBuffer(32);
new Float32Array(bytes).set([0,0,0, 0.3,0.06,0.1]);
new Uint8Array(bytes).set([255,255,255,255, 218,128,128,218], 24);
const ellipse = create(bytes);
const pixel = await render(ellipse);
check(pixel(0,10) > 130 && pixel(10,0) === 0, "rotated covariance");
check(pixel(0,0) > pixel(0,10) && pixel(0,10) > pixel(0,20), "Gaussian falloff");
check((await render(ellipse, 1, 0))(0,0) === 0, "zero opacity");
// Decode a PLY supplied as bytes. Doubling clip W halves the screen radius.
const fields = "x y z scale_0 scale_1 scale_2 rot_0 rot_1 rot_2 rot_3 f_dc_0 f_dc_1 f_dc_2 opacity";
const header = fields.split(" ").map(name => "property float " + name).join("\n");
const ply = "ply\nformat ascii 1.0\nelement vertex 1\n" + header +
    "\nend_header\n0 0 0 -1.2 -1.2 -1.2 1 0 0 0 1 1 1 7\n";
const model = create(new TextEncoder().encode(ply).buffer);
const near = await render(model, 1, 1, 2);
const far = await render(model, 1, 1, 4);
check(near(5,0) > 140 && far(5,0) < 40, "perspective divide");
ellipse.destroy();
check(ellipse.count === 0, "destroy");
const error = await device.popErrorScope();
check(!error, error?.message);
console.log("Gaussian splat tests passed");
