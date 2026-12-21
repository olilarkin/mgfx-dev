// SUNSET DRIVE — synthwave horizon: scrolling neon perspective grid, a
// striped sun setting behind jagged mountains, twinkling stars.
// Controls: H toggles the help caption. Everything animates on its own.

// ---------------------------------------------------------------- palette ---
const PAL = {
    skyTop: '#0d0221',
    skyMid: '#2a1052',
    skyLow: '#5c1e6e',
    horizon: '#ff2a6d',
    sunTop: '#ffd319',
    sunBottom: '#ff2975',
    stripe: '#160a33',
    ridgeFar: '#241040',
    ridgeNear: '#160a30',
    grid: '#01cdfe',
    gridGlow: 'rgba(1, 205, 254, 0.30)',
    star: '#d1f7ff',
};

// --------------------------------------------------------------- setup ------
let time = 0;
let last = performance.now() / 1000;
let showHelp = true;

// Deterministic star field (seeded, so it is identical every run).
function mulberry32(seed) {
    let a = seed >>> 0;
    return function () {
        a |= 0; a = (a + 0x6D2B79F5) | 0;
        let t = Math.imul(a ^ (a >>> 15), 1 | a);
        t = (t + Math.imul(t ^ (t >>> 7), 61 | t)) ^ t;
        return ((t ^ (t >>> 14)) >>> 0) / 4294967296;
    };
}
const rng = mulberry32(1984);
const stars = [];
for (let i = 0; i < 90; i++) {
    stars.push({ x: rng(), y: rng() * 0.5, r: 0.6 + rng() * 1.4, ph: rng() * 6.28, sp: 0.5 + rng() * 2 });
}
// Mountain ridge profiles: zig-zag heights in 0..1, generated once.
function makeRidge(n, seed) {
    const r = mulberry32(seed);
    const pts = [];
    for (let i = 0; i <= n; i++) pts.push(r());
    return pts;
}
const ridgeFar = makeRidge(16, 7);
const ridgeNear = makeRidge(11, 21);

// ---------------------------------------------------------------- helpers ---
function drawRidge(pts, horizonY, amp, color, w) {
    ctx.fillStyle = color;
    ctx.beginPath();
    ctx.moveTo(0, horizonY + 2);
    for (let i = 0; i < pts.length; i++) {
        const x = (i / (pts.length - 1)) * w;
        const y = horizonY - pts[i] * amp;
        ctx.lineTo(x, y);
    }
    ctx.lineTo(w, horizonY + 2);
    ctx.closePath();
    ctx.fill();
}

function drawSun(cx, cy, r, t) {
    // Vertical gold-to-pink gradient disc...
    const g = ctx.createLinearGradient(0, cy - r, 0, cy + r);
    g.addColorStop(0, PAL.sunTop);
    g.addColorStop(1, PAL.sunBottom);
    ctx.save();
    ctx.beginPath();
    ctx.arc(cx, cy, r, 0, Math.PI * 2);
    ctx.clip();
    ctx.fillStyle = g;
    ctx.fillRect(cx - r, cy - r, r * 2, r * 2);
    // ...crossed by horizontal stripes that widen toward the bottom.
    ctx.fillStyle = PAL.stripe;
    let y = cy + r * 0.05;
    let band = 1.5;
    let gap = 10;
    while (y < cy + r) {
        ctx.fillRect(cx - r, y, r * 2, band);
        y += band + gap;
        band += 1.6;
        gap = Math.max(3, gap - 0.5);
    }
    ctx.restore();
}

function drawGrid(horizonY, w, h, t) {
    const vpx = w / 2;
    // Vertical fan: lines radiating from the vanishing point.
    ctx.lineWidth = 1;
    const nV = 15;
    for (let pass = 0; pass < 2; pass++) {
        ctx.strokeStyle = pass === 0 ? PAL.gridGlow : PAL.grid;
        ctx.lineWidth = pass === 0 ? 3.5 : 1.2;
        ctx.beginPath();
        for (let j = -nV; j <= nV; j++) {
            const xb = vpx + j * (w / (nV - 1)) * 1.05;
            ctx.moveTo(vpx, horizonY);
            ctx.lineTo(xb, h);
        }
        ctx.stroke();
    }
    // Horizontal rows: perspective spacing (p^2.6) scrolling toward viewer.
    // When the scroll fraction wraps, every row lands on its neighbour's old
    // spot, so the motion is seamless.
    const N = 18;
    const frac = (t * 0.55) % 1;
    for (let pass = 0; pass < 2; pass++) {
        ctx.strokeStyle = pass === 0 ? PAL.gridGlow : PAL.grid;
        for (let i = 0; i <= N; i++) {
            const p = (i + frac) / N;
            const y = horizonY + (h - horizonY) * Math.pow(p, 2.6);
            ctx.lineWidth = (pass === 0 ? 3.5 : 1.2) * (0.4 + p);
            ctx.globalAlpha = 0.25 + 0.75 * p;
            ctx.beginPath();
            ctx.moveTo(0, y);
            ctx.lineTo(w, y);
            ctx.stroke();
        }
    }
    ctx.globalAlpha = 1;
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

    const horizonY = h * 0.55;

    // Sky.
    const sky = ctx.createLinearGradient(0, 0, 0, horizonY);
    sky.addColorStop(0, PAL.skyTop);
    sky.addColorStop(0.65, PAL.skyMid);
    sky.addColorStop(1, PAL.skyLow);
    ctx.fillStyle = sky;
    ctx.fillRect(0, 0, w, horizonY + 1);

    // Stars (twinkle above the horizon only).
    ctx.fillStyle = PAL.star;
    for (const s of stars) {
        const a = 0.35 + 0.65 * (0.5 + 0.5 * Math.sin(time * s.sp + s.ph));
        ctx.globalAlpha = a * (1 - s.y * 1.4);
        if (ctx.globalAlpha <= 0) continue;
        ctx.beginPath();
        ctx.arc(s.x * w, s.y * h, s.r, 0, Math.PI * 2);
        ctx.fill();
    }
    ctx.globalAlpha = 1;

    // Sun sits on the horizon, slightly right of centre.
    const sunR = Math.min(w, h) * 0.26;
    drawSun(w * 0.5, horizonY - sunR * 0.25, sunR, time);

    // Mountain ridges overlap the sun's lower half.
    drawRidge(ridgeFar, horizonY, h * 0.10, PAL.ridgeFar, w);
    drawRidge(ridgeNear, horizonY, h * 0.06, PAL.ridgeNear, w);

    // Horizon glow line.
    ctx.fillStyle = PAL.horizon;
    ctx.globalAlpha = 0.8;
    ctx.fillRect(0, horizonY - 1, w, 2);
    ctx.globalAlpha = 1;

    // Ground base + grid.
    ctx.fillStyle = '#0d0221';
    ctx.fillRect(0, horizonY, w, h - horizonY);
    drawGrid(horizonY, w, h, time);

    if (showHelp) {
        ctx.font = '12px monospace';
        ctx.fillStyle = 'rgba(209, 247, 255, 0.75)';
        ctx.fillText('SUNSET DRIVE — H toggles this caption', 14, h - 14);
    }

    requestAnimationFrame(draw);
}

canvas.addEventListener('keydown', (e) => {
    if ((e.key || '').toLowerCase() === 'h') showHelp = !showHelp;
});

console.log('synthwave_grid — Sunset Drive');
requestAnimationFrame(draw);