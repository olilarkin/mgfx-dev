const device = await (await navigator.gpu.requestAdapter()).requestDevice();
function check(ok, message) {
    if (!ok) throw Error(message);
}
const usage = GPUTextureUsage.RENDER_ATTACHMENT | GPUTextureUsage.COPY_SRC;
const format = "rgba8unorm";
const red = [1, 0, 0, 1], green = [0, 1, 0, 1], blue = [0, 0, 1, 1];
function color(view, clearValue, depthSlice) {
    return {view, depthSlice, clearValue, loadOp: "clear", storeOp: "store"};
}
function depth(width) {
    const texture = device.createTexture({size: [width, 1], format: "depth24plus", usage: GPUTextureUsage.RENDER_ATTACHMENT});
    return {view: texture.createView(), depthLoadOp: "clear", depthClearValue: 1, depthStoreOp: "store"};
}

device.pushErrorScope("validation");
const volume = device.createTexture({size: [1, 1, 3], dimension: "3d", format, usage});
const view = volume.createView();
const flat = device.createTexture({size: [1, 1], format, usage});
const encoder = device.createCommandEncoder();
encoder.beginRenderPass({colorAttachments: [color(view, red, 0)]}).end();
encoder.beginRenderPass({colorAttachments: [color(view, green, 1)], depthStencilAttachment: depth(1)}).end();
encoder.beginRenderPass({colorAttachments: [color(flat.createView(), green), color(view, blue, 2)]}).end();

// Acquire both views before encoding either pass. Each must keep its own size,
// texture, and contents even when the other context is reconfigured.
const left = document.createElement("canvas");
const right = document.createElementNS(null, "canvas");
left.width = left.height = right.height = 1;
right.width = 3;
const a = left.getContext("webgpu"), b = right.getContext("webgpu");
check(a !== b && a.canvas === left && b.canvas === right, "shared canvas context");
check(a === left.getContext("webgpu"), "unstable canvas context");
a.configure({device, format, usage});
b.configure({device, format: "bgra8unorm", usage});
const first = a.getCurrentTexture();
const firstView = first.createView();
const second = b.getCurrentTexture();
const secondView = second.createView();
check(first.width === 1 && second.width === 3, "canvas size mismatch");
encoder.beginRenderPass({colorAttachments: [color(firstView, red)], depthStencilAttachment: depth(1)}).end();
encoder.beginRenderPass({colorAttachments: [color(secondView, green)], depthStencilAttachment: depth(3)}).end();
left.width = 2;
a.configure({device, format, usage});
const resized = a.getCurrentTexture();
check(resized.width === 2 && b.getCurrentTexture().width === 3, "resize affected another canvas");
encoder.beginRenderPass({colorAttachments: [color(resized.createView(), blue)], depthStencilAttachment: depth(2)}).end();

const buffer = device.createBuffer({size: 28, usage: GPUBufferUsage.MAP_READ | GPUBufferUsage.COPY_DST});
[volume, volume, volume, flat, first, second, resized].forEach((texture, i) => {
    encoder.copyTextureToBuffer({texture, origin: [0, 0, i < 3 ? i : 0]}, {buffer, offset: i * 4}, [1, 1]);
});
device.queue.submit([encoder.finish()]);
const error = await device.popErrorScope();
check(!error, error?.message);
await buffer.mapAsync(GPUMapMode.READ);
const bytes = new Uint8Array(buffer.getMappedRange());
const expected = [red, green, blue, green, red, green, blue].flat().map(x => x * 255);
check(bytes.join() === expected.join(), "attachment readback " + bytes);
buffer.unmap();

// Leave invalid descriptors to Dawn. Never silently clamp a slice or resize a depth target.
async function invalid(attachment, depthStencilAttachment) {
    device.pushErrorScope("validation");
    const enc = device.createCommandEncoder();
    enc.beginRenderPass({colorAttachments: [attachment], depthStencilAttachment}).end();
    enc.finish();
    check((await device.popErrorScope()) instanceof GPUValidationError, "missing attachment validation");
}
await invalid(color(view, red));
await invalid(color(view, red, 3));
await invalid(color(flat.createView(), red, 0));
await invalid(color(secondView, red), depth(1));
console.log("WebGPU attachment tests passed");
