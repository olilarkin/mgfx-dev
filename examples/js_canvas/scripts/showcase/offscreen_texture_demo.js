// Offscreen Texture Demo — a WebGPU render pass draws an animated shader
// scene into a createOffscreen3DTexture, and the resulting texture is
// composited into the Canvas 2D world with drawImage: rotated cards, a
// tiled strip and a live mirror. Shows the WebGPU -> Canvas 2D bridge with
// several composition styles, all self-animating.
//
// Controls (optional):
//   1-3      switch the WebGPU shader scene (plasma / rings / waves)
//   SPACE    pause / resume
//   click    cycle the composition layout

const TAU = Math.PI * 2;

// ------------------------------------------------------------------ state ---

let time = 0;
let lastMs = performance.now() / 1000;
let paused = false;
let shaderScene = 0;
let layout = 0;
let gpuReady = false;
let gpuStatus = 'requesting device...';

const SCENES = ['PLASMA', 'RINGS', 'WAVES'];

const offscreen = createOffscreen3DTexture(256, 256, {
    format: 'bgra8unorm', sampleCount: 1, depth: false,
});
if (!offscreen) gpuStatus = 'offscreen texture unavailable';

// WGSL for the three scenes; `uTime` and `uScene` come from a uniform.
const WGSL = `
struct U { time: f32, scene: f32 }
struct VOut { @builtin(position) pos: vec4f, @location(0) uv: vec2f }

@vertex
fn vs_main(@builtin(vertex_index) vi: u32) -> VOut {
    var p = array<vec2f, 3>(vec2f(-1.0, -1.0), vec2f(3.0, -1.0), vec2f(-1.0, 3.0));
    var o: VOut;
    o.pos = vec4f(p[vi], 0.0, 1.0);
    o.uv = p[vi] * 0.5 + 0.5;
    return o;
}

@group(0) @binding(0) var<uniform> u: U;

@fragment
fn fs_main(in: VOut) -> @location(0) vec4f {
    let p = in.uv * 2.0 - 1.0;
    var col = vec3f(0.02, 0.03, 0.08);
    if (u.scene < 0.5) {
        // plasma
        var v = sin(p.x * 5.0 + u.time);
        v += sin((p.y * 5.0 + u.time) * 0.7);
        v += sin((p.x * 5.0 + p.y * 5.0 + u.time) * 0.5);
        v += sin(length(p * 4.0) * 2.0 - u.time * 1.4);
        col = 0.5 + 0.5 * vec3f(sin(v * 1.2 + u.time), sin(v * 1.2 + 2.1), sin(v * 1.2 + 4.2));
    } else if (u.scene < 1.5) {
        // rings
        let r = length(p);
        let rings = sin(r * 18.0 - u.time * 3.0);
        let mask = smoothstep(0.0, 0.15, rings);
        col = mix(vec3(0.03, 0.05, 0.12), vec3(0.1, 0.85, 1.0), mask);
        col += vec3(1.0, 0.3, 0.6) * smoothstep(0.9, 0.0, r) * (0.5 + 0.5 * sin(u.time * 2.0));
    } else {
        // waves
        let w1 = sin(p.x * 8.0 + u.time * 2.0) * 0.15;
        let w2 = sin(p.x * 3.0 - u.time) * 0.25;
        let band = smoothstep(0.06, 0.0, abs(p.y - w1)) + smoothstep(0.04, 0.0, abs(p.y - w2 - 0.3));
        col = vec3(0.05, 0.9, 0.6) * band + vec3(0.9, 0.6, 0.1) * smoothstep(0.05, 0.0, abs(p.y + w2 - 0.4));
        col += vec3(0.02, 0.03, 0.06);
    }
    return vec4f(col, 1.0);
}
`;

let device = null;
let pipeline = null;
let uniformBuf = null;
let bindGroup = null;

navigator.gpu.requestAdapter().then((adapter) => adapter.requestDevice()).then((d) => {
    device = d;
    const mod = device.createShaderModule({ code: WGSL });
    const layoutObj = device.createBindGroupLayout({
        entries: [{ binding: 0, visibility: 0x3, buffer: { type: 'uniform' } }],
    });
    const playout = device.createPipelineLayout({ bindGroupLayouts: [layoutObj] });
    pipeline = device.createRenderPipeline({
        layout: playout,
        vertex: { module: mod, entryPoint: 'vs_main' },
        fragment: { module: mod, entryPoint: 'fs_main', targets: [{ format: 'bgra8unorm' }] },
        primitive: { topology: 'triangle-list' },
    });
    uniformBuf = device.createBuffer({ size: 32, usage: 0x40 | 0x8 });  // UNIFORM | COPY_DST
    bindGroup = device.createBindGroup({
        layout: layoutObj,
        entries: [{ binding: 0, resource: { buffer: uniformBuf } }],
    });
    gpuReady = true;
    gpuStatus = 'device ready';
    console.log('offscreen3d: WebGPU device ready, pipeline compiled');
}).catch((e) => {
    gpuStatus = 'device error: ' + (e && e.message ? e.message : e);
    console.log('offscreen3d:', gpuStatus);
});

// Render the WGSL scene into the offscreen texture for this frame.
function renderToTexture() {
    if (!gpuReady || !device || !pipeline || !bindGroup) return false;
    try {
        device.queue.writeBuffer(uniformBuf, 0, new Float32Array([time, shaderScene]));
        const encoder = device.createCommandEncoder();
        const pass = offscreen.beginRenderPass(encoder, {
            clearColor: [0.02, 0.03, 0.08, 1.0], loadOp: 'clear', storeOp: 'store',
        });
        pass.setPipeline(pipeline);
        pass.setBindGroup(0, bindGroup);
        pass.draw(3);
        pass.end();
        device.queue.submit([encoder.finish()]);
        return true;
    } catch (e) {
        gpuStatus = 'render error: ' + (e && e.message ? e.message : e);
        return false;
    }
}

// ------------------------------------------------------------------ scene ---

function drawFallback(w, h) {
    // Shown until the GPU device arrives (or if WebGPU is unavailable).
    const g = ctx.createLinearGradient(0, 0, w, h);
    g.addColorStop(0, '#101a3a');
    g.addColorStop(1, '#3a1030');
    ctx.fillStyle = g;
    ctx.fillRect(0, 0, w, h);
    ctx.fillStyle = '#ffffff';
    ctx.font = 'bold 18px monospace';
    ctx.fillText(gpuStatus, 30, h / 2);
}

function drawCard(x, y, size, rot, label) {
    ctx.save();
    ctx.translate(x, y);
    ctx.rotate(rot);
    ctx.shadowColor = 'rgba(0,0,0,0.6)';
    ctx.shadowBlur = 18;
    ctx.drawImage(offscreen, -size / 2, -size / 2, size, size);
    ctx.shadowBlur = 0;
    ctx.strokeStyle = 'rgba(255,255,255,0.35)';
    ctx.lineWidth = 2;
    ctx.strokeRect(-size / 2, -size / 2, size, size);
    if (label) {
        ctx.fillStyle = 'rgba(0,0,0,0.6)';
        ctx.fillRect(-size / 2, size / 2 - 22, size, 22);
        ctx.fillStyle = '#ffffff';
        ctx.font = 'bold 12px monospace';
        ctx.textAlign = 'center';
        ctx.fillText(label, 0, size / 2 - 7);
        ctx.textAlign = 'left';
    }
    ctx.restore();
}

function drawScene(w, h) {
    ctx.fillStyle = '#0a0c16';
    ctx.fillRect(0, 0, w, h);

    ctx.fillStyle = '#ffffff';
    ctx.font = 'bold 22px sans-serif';
    ctx.fillText('Offscreen Texture — WebGPU into Canvas 2D', 24, 40);
    ctx.font = '13px sans-serif';
    ctx.fillStyle = '#8890b0';
    ctx.fillText('createOffscreen3DTexture + beginRenderPass + drawImage · scene: ' +
        SCENES[shaderScene] + ' · ' + gpuStatus, 24, 62);

    if (!offscreen) {
        ctx.fillStyle = '#ff6b6b';
        ctx.font = '14px monospace';
        ctx.fillText('offscreen texture creation failed', 24, 90);
        return;
    }
    if (!gpuReady) {
        drawFallback(w, h);
        return;
    }

    if (layout === 0) {
        // Three rotated cards in a row.
        const size = Math.min(w / 3.6, 220);
        for (let i = 0; i < 3; i++) {
            const x = w * (0.2 + i * 0.3);
            const y = h * 0.5;
            const rot = Math.sin(time * 0.6 + i * 1.4) * 0.22;
            drawCard(x, y, size, rot, 'CARD ' + (i + 1));
        }
    } else if (layout === 1) {
        // Tiled strip scrolling horizontally.
        const tile = 110;
        const stripY = h * 0.5 - tile / 2;
        const off = (time * 60) % tile;
        ctx.save();
        ctx.beginPath();
        ctx.rect(20, stripY - 10, w - 40, tile + 20);
        ctx.clip();
        for (let x = 20 - off; x < w; x += tile) {
            ctx.drawImage(offscreen, x, stripY, tile - 6, tile);
        }
        ctx.restore();
        // Big mirrored card above.
        drawCard(w * 0.5, h * 0.22, 150, Math.sin(time * 0.4) * 0.1, 'MIRROR');
    } else {
        // One big card with a rotating ring of small copies.
        const big = Math.min(w, h) * 0.42;
        drawCard(w * 0.5, h * 0.52, big, Math.sin(time * 0.3) * 0.06, 'MAIN');
        const n = 6;
        for (let i = 0; i < n; i++) {
            const a = time * 0.5 + (i / n) * TAU;
            const rx = w * 0.5 + Math.cos(a) * Math.min(w, h) * 0.36;
            const ry = h * 0.52 + Math.sin(a) * Math.min(w, h) * 0.34;
            drawCard(rx, ry, 64, a, null);
        }
    }

    ctx.font = '12px monospace';
    ctx.fillStyle = '#666e94';
    ctx.fillText('1-3 shader scene · SPACE pause · click cycles layout (' + (layout + 1) + '/3)', 24, h - 20);
}

// ------------------------------------------------------------------ frame ---

function draw() {
    const now = performance.now() / 1000;
    let dt = now - lastMs;
    lastMs = now;
    if (dt < 0) dt = 0;
    if (dt > 0.05) dt = 0.05;
    if (!paused) time += dt;

    renderToTexture();
    drawScene(canvas.width, canvas.height);
    requestAnimationFrame(draw);
}

// ----------------------------------------------------------------- events ---

canvas.addEventListener('keydown', (e) => {
    const k = (e.key || '').toLowerCase();
    if (k === '1' || k === '2' || k === '3') {
        shaderScene = k.charCodeAt(0) - '1'.charCodeAt(0);
    } else if (k === ' ') {
        paused = !paused;
    }
});

canvas.addEventListener('click', () => {
    layout = (layout + 1) % 3;
});

// ------------------------------------------------------------------ start ---

console.log('offscreen_texture_demo — Offscreen 3D Texture compositing');
requestAnimationFrame(draw);