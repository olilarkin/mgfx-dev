// A rotating spiral galaxy. Run with the WebGPU backend of mgfx.
const device = await (await navigator.gpu.requestAdapter()).requestDevice();
const surface = canvas.getContext("webgpu");
const format = navigator.gpu.getPreferredCanvasFormat();
surface.configure({ device, format });

let seed = 43;
function random() {
    seed = (Math.imul(seed, 1664525) + 1013904223) >>> 0;
    return seed / 4294967296;
}

const count = 36000;
const stars = new Float32Array(count * 14);
for (let i = 0; i < count; ++i) {
    const radius = random() ** 1.4;
    const spread = random() + random() + random() - 1.5;
    const angle = Math.PI * (i % 3) * 2 / 3 + radius * 6 + spread * 0.62;
    const height = (random() - 0.5) * (0.05 + 0.25 * Math.exp(-7 * radius));
    const dust = random() < 0.32;
    const size = dust ? 0.022 : 0.002 + 0.005 * random() ** 4;
    const warm = Math.min(1, Math.exp(-4 * radius) + random() ** 5);
    const turn = -(angle + 1.3) / 2;
    stars.set([
        radius * Math.cos(angle), height, radius * Math.sin(angle),
        size * (dust ? 2 : 1), size, size,
        Math.cos(turn), 0, Math.sin(turn), 0,
        0.30 + 0.70 * warm, 0.53 + 0.25 * warm, 1 - 0.55 * warm, dust ? 0.048 : 0.95
    ], i * 14);
}
const cloud = new GaussianSplatRenderer(stars, format);

function frame(ms) {
    const texture = surface.getCurrentTexture();
    const { width, height } = texture;
    const encoder = device.createCommandEncoder();
    const pass = encoder.beginRenderPass({colorAttachments: [{
        view: texture.createView(), loadOp: "clear", clearValue: [0.012, 0.018, 0.045, 1],
        storeOp: "store"
    }]});
    // Orthographic projection with a gentle tilt and a slow turn around Y.
    const a = ms * 0.00019, c = Math.cos(a), s = Math.sin(a);
    const tilt = 0.57 + 0.23 * Math.sin(a), u = Math.cos(tilt), v = Math.sin(tilt);
    const extent = Math.min(width * 0.91, height * 1.1);
    const x = extent / width, y = extent / height;
    cloud.draw(pass, new Float32Array([
        c*x, s*v*y,  s*u*0.4, 0,
        0,   u*y,   -v*0.4,   0,
        s*x, -c*v*y, -c*u*0.4, 0,
        0,   0,      0.5,     1
    ]), width, height);
    pass.end();
    device.queue.submit([encoder.finish()]);
    requestAnimationFrame(frame);
}
requestAnimationFrame(frame);
