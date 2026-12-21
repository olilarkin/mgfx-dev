// STARFIELD WARP — a 3D starfield flying "into" the screen with perspective
// projection. Stars stretch into streaks as speed climbs; the vanishing point
// drifts on its own and the mouse can steer it.
//
// Controls (optional):
//   Move mouse   steer the vanishing point
//   Wheel        cruise speed
//   Space        warp burst (speed spike that decays)
//   H            hide / show the help line
// Runs by itself with no input.

const TAU = Math.PI * 2;

// ---------------------------------------------------------------- palette ---
const BG = [3, 4, 12];
const STAR_COLORS = [
    [255, 255, 255], [180, 210, 255], [255, 220, 180],
    [160, 255, 240], [255, 180, 220],
];
const STEPS = 16;
function rampOf(c) {
    const out = new Array(STEPS);
    for (let i = 0; i < STEPS; i++) out[i] = 'rgba(' + c[0] + ',' + c[1] + ',' + c[2] + ',' + (i / (STEPS - 1)).toFixed(3) + ')';
    return out;
}
const RAMPS = STAR_COLORS.map(rampOf);
function aIdx(a) { const i = (a * STEPS) | 0; return i < 0 ? 0 : (i >= STEPS ? STEPS - 1 : i); }

// ------------------------------------------------------------------ state ---
let T = 0;
let lastNow = null;
let showHud = true;
let baseSpeed = 0.55;      // z units per second (normalized depth)
let warp = 0;              // extra speed from bursts, decays
let vpX = 0.5, vpY = 0.5;  // vanishing point (normalized)
let steerX = 0.5, steerY = 0.5;
let hasMouse = false;

const N = 1400;
const sx = new Float32Array(N), sy = new Float32Array(N); // world x/y in [-1,1]
const sz = new Float32Array(N);                            // depth 0..1 (1 near)
const scol = new Uint8Array(N);
const sbri = new Float32Array(N);

function reset(i, far) {
    const a = Math.random() * TAU;
    const r = 0.15 + Math.random() * 1.1;
    sx[i] = Math.cos(a) * r;
    sy[i] = Math.sin(a) * r;
    sz[i] = far ? 0.9 + Math.random() * 0.1 : 0.02 + Math.random() * 0.2;
    scol[i] = (Math.random() * RAMPS.length) | 0;
    sbri[i] = 0.4 + Math.random() * 0.6;
}

function seed() {
    for (let i = 0; i < N; i++) {
        reset(i, false);
        sz[i] = Math.random();     // uniform depth at start
    }
}

// ----------------------------------------------------------------- update ---
function step(dt) {
    // Vanishing point eases toward the mouse (or a lazy Lissajous drift).
    let tx = steerX, ty = steerY;
    if (!hasMouse) {
        tx = 0.5 + Math.sin(T * 0.23) * 0.16;
        ty = 0.5 + Math.cos(T * 0.17 + 2) * 0.12;
    }
    vpX += (tx - vpX) * Math.min(1, dt * 2.2);
    vpY += (ty - vpY) * Math.min(1, dt * 2.2);

    warp = Math.max(0, warp - dt * 1.4);
    const speed = baseSpeed + warp;
    for (let i = 0; i < N; i++) {
        sz[i] -= speed * dt * (0.35 + sz[i] * 1.4);
        if (sz[i] <= 0.015) reset(i, true);
    }
}

// ----------------------------------------------------------------- render ---
function render() {
    const w = canvas.width, h = canvas.height;
    const cx = vpX * w, cy = vpY * h;
    const fov = Math.min(w, h) * 0.9;

    ctx.globalCompositeOperation = 'source-over';
    ctx.globalAlpha = 1;
    ctx.fillStyle = 'rgb(' + BG[0] + ',' + BG[1] + ',' + BG[2] + ')';
    ctx.fillRect(0, 0, w, h);

    // Soft nebula wash around the vanishing point.
    const g = ctx.createRadialGradient(cx, cy, 0, cx, cy, Math.min(w, h) * 0.7);
    g.addColorStop(0, 'rgba(60,50,110,0.30)');
    g.addColorStop(0.5, 'rgba(30,26,64,0.14)');
    g.addColorStop(1, 'rgba(0,0,0,0)');
    ctx.fillStyle = g;
    ctx.fillRect(0, 0, w, h);

    ctx.globalCompositeOperation = 'lighter';
    ctx.lineCap = 'round';
    const speed = baseSpeed + warp;
    for (let i = 0; i < N; i++) {
        const z = sz[i];
        const k = fov / z;
        const x = cx + sx[i] * k;
        const y = cy + sy[i] * k;
        if (x < -60 || x > w + 60 || y < -60 || y > h + 60) continue;
        // Streak tail: same star slightly further back in time.
        const zt = z + speed * 0.05 * (0.35 + z * 1.4);
        const kt = fov / zt;
        const xt = cx + sx[i] * kt;
        const yt = cy + sy[i] * kt;
        const depth = 1 - z;                       // 0 near .. 1 far
        const a = sbri[i] * (0.25 + (1 - depth) * 0.75);
        ctx.strokeStyle = RAMPS[scol[i]][aIdx(a)];
        ctx.lineWidth = Math.max(0.6, (1 - depth) * 2.6);
        ctx.beginPath();
        ctx.moveTo(xt, yt);
        ctx.lineTo(x, y);
        ctx.stroke();
    }
    ctx.globalCompositeOperation = 'source-over';

    if (showHud) {
        ctx.font = '12px monospace';
        ctx.fillStyle = 'rgba(210,220,255,0.65)';
        ctx.fillText('STARFIELD — mouse: steer · wheel: speed · space: warp · H: hud', 14, h - 12);
    }
}

// ------------------------------------------------------------------- frame ---
function frame() {
    const now = performance.now() / 1000;
    if (lastNow === null) lastNow = now;
    let dt = now - lastNow;
    lastNow = now;
    if (dt > 0.05) dt = 0.05;
    if (dt < 0) dt = 0;
    T += dt;
    step(dt);
    render();
    requestAnimationFrame(frame);
}

// ------------------------------------------------------------------ events ---
canvas.addEventListener('mousemove', (e) => {
    steerX = e.clientX / Math.max(1, canvas.width);
    steerY = e.clientY / Math.max(1, canvas.height);
    hasMouse = true;
});
canvas.addEventListener('wheel', (e) => {
    baseSpeed -= e.deltaY * 0.0006;
    if (baseSpeed < 0.1) baseSpeed = 0.1;
    if (baseSpeed > 2.4) baseSpeed = 2.4;
});
canvas.addEventListener('keydown', (e) => {
    const k = (e.key || '').toLowerCase();
    if (k === ' ') warp = 2.2;
    else if (k === 'h') showHud = !showHud;
});

// ------------------------------------------------------------------- start ---
console.log('pstarfield — Faster Than Light');
seed();
requestAnimationFrame(frame);