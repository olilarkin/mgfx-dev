// WebGPU Geometry Lab — raw WebGPU rendering straight from the script:
// a vertex buffer of animated 3D points is uploaded every frame and drawn
// through two pipelines (line-list wireframe + point-list nodes) into an
// offscreen texture, which is then additively composited onto the Canvas 2D
// scene. Shows device.createBuffer, queue.writeBuffer, setVertexBuffer and
// multiple pipelines sharing one buffer.
//
// Controls (optional):
//   1-3      shape: constellation / torus knot / cube lattice
//   SPACE    pause / resume rotation
//   click    scramble the camera angles

const TAU = Math.PI * 2;

// ------------------------------------------------------------------ state ---

let time = 0;
let lastMs = performance.now() / 1000;
let paused = false;
let shape = 0;
let camYaw = 0.6;
let camPitch = 0.35;
let camTargetYaw = 0.6;
let camTargetPitch = 0.35;
let gpuStatus = 'requesting device...';
let gpuReady = false;

const SHAPES = ['CONSTELLATION', 'TORUS KNOT', 'CUBE LATTICE'];

const offscreen = createOffscreen3DTexture(512, 512, {
    format: 'bgra8unorm', sampleCount: 1, depth: false,
});
if (!offscreen) gpuStatus = 'offscreen texture unavailable';

const WGSL = `
struct VOut {
    @builtin(position) pos: vec4f,
    @location(0) color: vec4f,
}

@vertex
fn vs_main(@location(0) position: vec3f, @location(1) color: vec3f) -> VOut {
    var o: VOut;
    o.pos = vec4f(position, 1.0);
    o.color = vec4f(color, 1.0);
    return o;
}

@fragment
fn fs_main(in: VOut) -> @location(0) vec4f {
    return in.color;
}
`;

// Vertex layout: pos (float3) + color (float3) = 24 bytes per vertex.
const STRIDE = 24;
const MAX_POINTS = 1200;

let device = null;
let linePipeline = null;
let pointPipeline = null;
let vertexBuf = null;

navigator.gpu.requestAdapter().then((a) => a.requestDevice()).then((d) => {
    device = d;
    const mod = device.createShaderModule({ code: WGSL });
    const buffers = [{
        arrayStride: STRIDE,
        attributes: [
            { shaderLocation: 0, offset: 0, format: 'float32x3' },
            { shaderLocation: 1, offset: 12, format: 'float32x3' },
        ],
    }];
    linePipeline = device.createRenderPipeline({
        vertex: { module: mod, entryPoint: 'vs_main', buffers: buffers },
        fragment: { module: mod, entryPoint: 'fs_main', targets: [{ format: 'bgra8unorm' }] },
        primitive: { topology: 'line-list' },
    });
    pointPipeline = device.createRenderPipeline({
        vertex: { module: mod, entryPoint: 'vs_main', buffers: buffers },
        fragment: { module: mod, entryPoint: 'fs_main', targets: [{ format: 'bgra8unorm' }] },
        primitive: { topology: 'point-list' },
    });
    vertexBuf = device.createBuffer({ size: MAX_POINTS * 3 * STRIDE, usage: 0x20 | 0x8 }); // VERTEX | COPY_DST
    gpuReady = true;
    gpuStatus = 'device ready';
    console.log('webgpu_geometry: pipelines compiled, vertex buffer allocated');
}).catch((e) => {
    gpuStatus = 'device error: ' + (e && e.message ? e.message : e);
    console.log('webgpu_geometry:', gpuStatus);
});

// ------------------------------------------------------------- geometry ---

// Builds the current shape into two buffers:
//   lineVerts — two vertices per wireframe edge (positions + colours)
//   nodeVerts — one vertex per point (for the point-list pass)
// Rotation + perspective are applied here so the GPU only sees clip-space
// positions; no index buffer is needed.
const lineVerts = new Float32Array(MAX_POINTS * 2 * 6);
const nodeVerts = new Float32Array(MAX_POINTS * 6);

function buildFrame() {
    const t = time;
    const yaw = camYaw + t * (paused ? 0 : 0.25);
    const pitch = camPitch + (paused ? 0 : 0.1 * Math.sin(t * 0.4));
    const cy = Math.cos(yaw), sy = Math.sin(yaw);
    const cp = Math.cos(pitch), sp = Math.sin(pitch);
    const fov = 1.6;

    // World-space vertices with colour, then projected.
    const wx = new Float32Array(MAX_POINTS);
    const wy = new Float32Array(MAX_POINTS);
    const wz = new Float32Array(MAX_POINTS);
    const wc = new Float32Array(MAX_POINTS * 3);
    let n = 0;
    const edges = [];

    const addPoint = (x, y, z, r, g, b) => {
        if (n >= MAX_POINTS) return n;
        wx[n] = x; wy[n] = y; wz[n] = z;
        wc[n * 3] = r; wc[n * 3 + 1] = g; wc[n * 3 + 2] = b;
        return n++;
    };
    const addEdge = (a, b) => {
        if (a >= 0 && b >= 0 && a < n && b < n) edges.push(a, b);
    };

    if (shape === 0) {
        // Constellation: points on a sphere shell with random chords.
        const count = 220;
        for (let i = 0; i < count; i++) {
            const golden = i * 2.399963;
            const zz = 1 - (2 * i) / count;
            const rr = Math.sqrt(Math.max(0, 1 - zz * zz));
            const x = Math.cos(golden + t * 0.2) * rr;
            const y = Math.sin(golden + t * 0.2) * rr;
            const z = zz;
            const pulse = 0.6 + 0.4 * Math.sin(t * 2 + i);
            addPoint(x * 1.3, y * 1.3, z * 1.3, 0.25 * pulse, 0.7 * pulse, 1.0 * pulse);
            if (i > 3 && i % 7 === 0) addEdge(i - 3, i);
            if (i > 11 && i % 13 === 0) addEdge(i - 11, i);
        }
    } else if (shape === 1) {
        // Torus knot (p=2, q=3) polyline plus cross links.
        const count = 300;
        for (let i = 0; i < count; i++) {
            const u = (i / count) * TAU * 2 + t * 0.3;
            const p = 2, q = 3;
            const rr = 0.8 + 0.3 * Math.cos(q * u);
            const x = rr * Math.cos(p * u);
            const y = rr * Math.sin(p * u);
            const z = 0.35 * Math.sin(q * u);
            const hue = (i / count + t * 0.1) % 1;
            addPoint(x, y, z,
                0.5 + 0.5 * Math.sin(hue * TAU),
                0.5 + 0.5 * Math.sin(hue * TAU + 2.1),
                0.5 + 0.5 * Math.sin(hue * TAU + 4.2));
            if (i > 0) addEdge(i - 1, i);
            if (i % 25 === 0) addEdge(i, Math.min(count - 1, i + 40));
        }
    } else {
        // Cube lattice: 6x6x6 grid points with axis-aligned edges.
        const g = 6;
        const span = 1.5;
        const idx = (ix, iy, iz) => ix * g * g + iy * g + iz;
        for (let ix = 0; ix < g; ix++) {
            for (let iy = 0; iy < g; iy++) {
                for (let iz = 0; iz < g; iz++) {
                    const x = (ix / (g - 1) - 0.5) * 2 * span;
                    const y = (iy / (g - 1) - 0.5) * 2 * span;
                    const z = (iz / (g - 1) - 0.5) * 2 * span;
                    const wave = 0.5 + 0.5 * Math.sin(t * 1.5 + (ix + iy + iz) * 0.7);
                    addPoint(x, y, z, 0.15 + 0.5 * wave, 0.6 * wave + 0.2, 0.9 - 0.4 * wave);
                    if (ix < g - 1) addEdge(idx(ix, iy, iz), idx(ix + 1, iy, iz));
                    if (iy < g - 1) addEdge(idx(ix, iy, iz), idx(ix, iy + 1, iz));
                    if (iz < g - 1 && (ix + iy) % 2 === 0) addEdge(idx(ix, iy, iz), idx(ix, iy, iz + 1));
                }
            }
        }
    }

    // Project one world vertex into the output buffer at slot `slot`.
    const project = (i, out, o) => {
        const x = wx[i], y = wy[i], z = wz[i];
        const x1 = x * cy - z * sy;
        const z1 = x * sy + z * cy;
        const y1 = y * cp - z1 * sp;
        const z2 = y * sp + z1 * cp;
        const w = fov / (fov + z2 + 2.2);
        out[o] = x1 * w;
        out[o + 1] = y1 * w;
        out[o + 2] = 0;
        out[o + 3] = wc[i * 3];
        out[o + 4] = wc[i * 3 + 1];
        out[o + 5] = wc[i * 3 + 2];
    };

    // Node buffer: one vertex per point.
    for (let i = 0; i < n; i++) project(i, nodeVerts, i * 6);

    // Line buffer: two vertices per edge.
    let lo = 0;
    for (let e = 0; e < edges.length; e += 2) {
        project(edges[e], lineVerts, lo);
        project(edges[e + 1], lineVerts, lo + 6);
        lo += 12;
        if (lo + 12 > lineVerts.length) break;
    }
    return { nodes: n, lineCount: lo / 6, edgeCount: edges.length / 2 };
}

let lastCounts = { nodes: 0, lineCount: 0, edgeCount: 0 };

function renderToTexture() {
    if (!gpuReady || !device || !linePipeline || !pointPipeline || !vertexBuf || !offscreen) return false;
    try {
        lastCounts = buildFrame();
        const n = lastCounts.nodes;
        const lineFloats = lastCounts.lineCount * 6;
        device.queue.writeBuffer(vertexBuf, 0, lineVerts, 0, lineFloats);
        device.queue.writeBuffer(vertexBuf, lineFloats * 4, nodeVerts, 0, n * 6);
        const encoder = device.createCommandEncoder();
        const pass = offscreen.beginRenderPass(encoder, {
            clearColor: [0.01, 0.01, 0.03, 1.0], loadOp: 'clear', storeOp: 'store',
        });
        // Wireframe (line-list over the edge-pair buffer).
        if (lastCounts.lineCount > 0) {
            pass.setPipeline(linePipeline);
            pass.setVertexBuffer(0, vertexBuf, 0, lineFloats * 4);
            pass.draw(lastCounts.lineCount);
        }
        // Glowing nodes (point-list over the second region of the buffer).
        pass.setPipeline(pointPipeline);
        pass.setVertexBuffer(0, vertexBuf, lineFloats * 4, n * STRIDE);
        pass.draw(n);
        pass.end();
        device.queue.submit([encoder.finish()]);
        return true;
    } catch (e) {
        gpuStatus = 'render error: ' + (e && e.message ? e.message : e);
        return false;
    }
}

// ------------------------------------------------------------------ scene ---

function drawScene(w, h) {
    // Background: deep-space vertical gradient + faint stars.
    const g = ctx.createLinearGradient(0, 0, 0, h);
    g.addColorStop(0, '#05060f');
    g.addColorStop(1, '#0d0a20');
    ctx.fillStyle = g;
    ctx.fillRect(0, 0, w, h);
    ctx.fillStyle = 'rgba(255,255,255,0.5)';
    for (let i = 0; i < 60; i++) {
        const x = ((i * 137.5) % w);
        const y = ((i * 89.3) % h);
        const tw = 0.3 + 0.7 * (0.5 + 0.5 * Math.sin(time * 2 + i));
        ctx.globalAlpha = tw * 0.5;
        ctx.fillRect(x, y, 1.5, 1.5);
    }
    ctx.globalAlpha = 1;

    ctx.fillStyle = '#ffffff';
    ctx.font = 'bold 22px sans-serif';
    ctx.fillText('WebGPU Geometry Lab', 24, 40);
    ctx.font = '13px sans-serif';
    ctx.fillStyle = '#8890b0';
    ctx.fillText('vertex buffer + line-list & point-list pipelines → offscreen → additive composite',
        24, 62);

    if (!offscreen) {
        ctx.fillStyle = '#ff6b6b';
        ctx.font = '14px monospace';
        ctx.fillText('offscreen texture unavailable', 24, 92);
        return;
    }
    if (!gpuReady) {
        ctx.fillStyle = '#ffffff';
        ctx.font = 'bold 16px monospace';
        ctx.fillText(gpuStatus, 30, h / 2);
        return;
    }

    // Additive composite of the GPU output.
    const size = Math.min(w, h) * 0.78;
    ctx.save();
    ctx.globalCompositeOperation = 'lighter';
    ctx.drawImage(offscreen, w / 2 - size / 2, h / 2 - size / 2 + 14, size, size);
    ctx.restore();

    // HUD.
    ctx.font = 'bold 13px monospace';
    ctx.fillStyle = '#7de3ff';
    ctx.fillText('shape: ' + SHAPES[shape] + (paused ? '  (paused)' : ''), 24, h - 44);
    ctx.font = '12px monospace';
    ctx.fillStyle = '#666e94';
    ctx.fillText('1-3 shape · SPACE pause · click scramble camera · ' + gpuStatus +
        ' · ' + lastCounts.edgeCount + ' edges · ' + lastCounts.nodes + ' nodes', 24, h - 22);
}

// ------------------------------------------------------------------ frame ---

function draw() {
    const now = performance.now() / 1000;
    let dt = now - lastMs;
    lastMs = now;
    if (dt < 0) dt = 0;
    if (dt > 0.05) dt = 0.05;
    time += dt;

    // Ease camera toward target (click scrambles the target).
    camYaw += (camTargetYaw - camYaw) * Math.min(1, dt * 3);
    camPitch += (camTargetPitch - camPitch) * Math.min(1, dt * 3);

    renderToTexture();
    drawScene(canvas.width, canvas.height);
    requestAnimationFrame(draw);
}

// ----------------------------------------------------------------- events ---

canvas.addEventListener('keydown', (e) => {
    const k = (e.key || '').toLowerCase();
    if (k === '1' || k === '2' || k === '3') {
        shape = k.charCodeAt(0) - '1'.charCodeAt(0);
    } else if (k === ' ') {
        paused = !paused;
    }
});

canvas.addEventListener('click', () => {
    camTargetYaw = 0.6 + (Math.random() - 0.5) * 2.4;
    camTargetPitch = 0.35 + (Math.random() - 0.5) * 1.2;
});

// ------------------------------------------------------------------ start ---

console.log('webgpu_geometry_demo — WebGPU Geometry Lab');
requestAnimationFrame(draw);