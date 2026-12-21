// LISSAJOUS LAB — a phosphor oscilloscope drawing harmonograph curves:
// three damped pendulums per trace, leaving glowing trails that decay.
// The frequency ratios slowly drift, so the figure morphs through family
// of patterns without ever exactly repeating.
// Controls: none needed; the scope animates on its own.

// ---------------------------------------------------------------- palette ---
const PAL = {
    bg: '#0d0221',
    grid: 'rgba(1, 205, 254, 0.10)',
    gridMid: 'rgba(1, 205, 254, 0.20)',
    traceA: '#01cdfe',
    traceB: '#ff2a6d',
    traceC: '#ffd319',
    glow: 'rgba(185, 103, 255, 0.5)',
    text: 'rgba(209, 247, 255, 0.6)',
};

// ------------------------------------------------------------------ setup ---
let time = 0;
let last = performance.now() / 1000;

// Ring buffer of recent points per trace; older points fade out.
const TRAIL = 420;
const traces = [
    { pts: [], col: PAL.traceA, p: [1.00, 1.41, 2.01, 2.72], damp: 0.16 },
    { pts: [], col: PAL.traceB, p: [1.13, 1.97, 2.89, 3.53], damp: 0.13 },
    { pts: [], col: PAL.traceC, p: [0.87, 1.63, 2.47, 3.19], damp: 0.19 },
];

// Harmonograph point: sum of four damped pendulums on each axis.
function harmPoint(t, tr, R) {
    const p = tr.p;
    const e1 = Math.exp(-tr.damp * t * 0.35);
    const e2 = Math.exp(-tr.damp * t * 0.27);
    const x = (Math.sin(t * p[0] + 0.4) * e1 + Math.sin(t * p[2]) * e2 * 0.7) * R * 0.62;
    const y = (Math.sin(t * p[1] + 1.1) * e1 + Math.sin(t * p[3]) * e2 * 0.7) * R * 0.62;
    return { x, y };
}

// ------------------------------------------------------------------ frame ---
function draw() {
    const w = canvas.width;
    const h = canvas.height;
    const now = performance.now() / 1000;
    let dt = now - last;
    last = now;
    if (dt < 0) dt = 0;
    if (dt > 0.05) dt = 0.05;
    time += dt;

    const cx = w / 2;
    const cy = h / 2;
    const R = Math.min(w, h) * 0.5;

    ctx.fillStyle = PAL.bg;
    ctx.fillRect(0, 0, w, h);

    // Scope graticule.
    ctx.lineWidth = 1;
    const step = Math.min(w, h) / 10;
    ctx.strokeStyle = PAL.grid;
    ctx.beginPath();
    for (let gx = cx % step; gx < w; gx += step) { ctx.moveTo(gx, 0); ctx.lineTo(gx, h); }
    for (let gy = cy % step; gy < h; gy += step) { ctx.moveTo(0, gy); ctx.lineTo(w, gy); }
    ctx.stroke();
    ctx.strokeStyle = PAL.gridMid;
    ctx.beginPath();
    ctx.moveTo(cx, 0); ctx.lineTo(cx, h);
    ctx.moveTo(0, cy); ctx.lineTo(w, cy);
    ctx.stroke();

    // Advance each trace by a few substeps (the ratios drift slowly).
    const drift = time * 0.013;
    for (let ti = 0; ti < traces.length; ti++) {
        const tr = traces[ti];
        const base = time * 2.4 + ti * 2.1;
        // Shift pendulum phases with drift so the figure morphs.
        const saved = tr.p.slice();
        tr.p[0] = saved[0] + drift * (0.5 + ti * 0.3);
        tr.p[2] = saved[2] - drift * (0.7 + ti * 0.2);
        for (let s = 0; s < 6; s++) {
            const t = base + s * 0.016;
            const pt = harmPoint(t, tr, R);
            tr.pts.push({ x: cx + pt.x, y: cy + pt.y, t: time });
        }
        tr.p[0] = saved[0];
        tr.p[2] = saved[2];
        while (tr.pts.length > TRAIL) tr.pts.shift();
    }

    // Draw trails: oldest segments dimmest.
    ctx.lineCap = 'round';
    ctx.lineJoin = 'round';
    for (const tr of traces) {
        const n = tr.pts.length;
        for (let i = 1; i < n; i++) {
            const a = tr.pts[i - 1];
            const b = tr.pts[i];
            const age = i / n;                       // 0 old .. 1 fresh
            ctx.globalAlpha = 0.05 + 0.85 * age * age;
            ctx.strokeStyle = tr.col;
            ctx.lineWidth = 0.8 + 1.6 * age;
            ctx.beginPath();
            ctx.moveTo(a.x, a.y);
            ctx.lineTo(b.x, b.y);
            ctx.stroke();
        }
        // Bright head.
        if (n > 0) {
            const head = tr.pts[n - 1];
            ctx.globalAlpha = 1;
            ctx.fillStyle = tr.col;
            ctx.beginPath();
            ctx.arc(head.x, head.y, 2.6, 0, Math.PI * 2);
            ctx.fill();
        }
    }
    ctx.globalAlpha = 1;

    // Caption.
    ctx.font = '12px monospace';
    ctx.fillStyle = PAL.text;
    ctx.fillText('LISSAJOUS LAB — harmonograph, ratios drifting', 14, 22);

    requestAnimationFrame(draw);
}

console.log('lissajous_lab — Lissajous Lab');
requestAnimationFrame(draw);