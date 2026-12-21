// Flow Field — thousands of particles advected through a time-varying
// pseudo-noise field, each leaving a fading polyline tail.
//
// Controls:
//   Mouse move  — the cursor is a vortex that bends nearby particles
//   Mouse click — cycle colour palette
//   (everything self-animates with no input at all)

const TAU = Math.PI * 2;

// Palettes: solid background + trail colours
const PALETTES = [
    { bg: '#080a12', cols: ['#4ecdc4', '#ff6b6b', '#ffe66d', '#6c5ce7'] },
    { bg: '#0c0810', cols: ['#f472b6', '#38bdf8', '#a78bfa', '#fb923c'] },
    { bg: '#040c08', cols: ['#34d399', '#a3e635', '#22d3ee', '#facc15'] },
];

const N = 1100;               // particle count (well under budget)
const TAIL = 9;               // history points per particle (~10k line ops)
const parts = [];             // {x, y, ci, hist: Float32Array-ish []}

let time = 0;
let last = performance.now() / 1000;
let paletteIdx = 0;
let mouseX = -1e4, mouseY = -1e4;

// --- field ------------------------------------------------------------
// Cheap layered-sine "noise": smooth, no deps.
function fieldAngle(x, y, t) {
    const s = 0.0035;
    return Math.sin(x * s * 1.3 + t * 0.35) * 1.7
         + Math.cos(y * s * 1.7 - t * 0.27) * 1.7
         + Math.sin((x + y) * s * 0.6 + t * 0.15) * 1.2;
}

function spawn(p, w, h) {
    p.x = Math.random() * w;
    p.y = Math.random() * h;
    p.ci = (Math.random() * PALETTES[paletteIdx].cols.length) | 0;
    p.hist = [p.x, p.y];
}

// --- frame ------------------------------------------------------------
function draw() {
    const w = canvas.width, h = canvas.height;
    const now = performance.now() / 1000;
    let dt = now - last;
    last = now;
    if (dt < 0) dt = 0;
    if (dt > 0.05) dt = 0.05;
    time += dt;

    const pal = PALETTES[paletteIdx];

    ctx.fillStyle = pal.bg;
    ctx.fillRect(0, 0, w, h);

    // (re)spawn any particles the pool is missing
    while (parts.length < N) {
        const p = {};
        spawn(p, w, h);
        parts.push(p);
    }

    ctx.lineWidth = 1.3;
    ctx.lineCap = 'round';
    ctx.lineJoin = 'round';

    const speed = 90 * dt + 0.6;
    for (let i = 0; i < parts.length; i++) {
        const p = parts[i];
        const a = fieldAngle(p.x, p.y, time);

        // cursor vortex: tangential pull within a radius
        const dx = mouseX - p.x, dy = mouseY - p.y;
        const d2 = dx * dx + dy * dy;
        if (d2 < 40000) {                       // within 200px
            const d = Math.sqrt(d2) + 0.001;
            const f = (1 - d / 200) * 2.2;
            p.x += (-dy / d) * f * speed;
            p.y += (dx / d) * f * speed;
        }

        p.x += Math.cos(a) * speed;
        p.y += Math.sin(a) * speed;

        // record tail history
        p.hist.push(p.x, p.y);
        while (p.hist.length > TAIL * 2) p.hist.splice(0, 2);

        if (p.x < -10 || p.x > w + 10 || p.y < -10 || p.y > h + 10) {
            spawn(p, w, h);
            continue;
        }

        if (p.hist.length >= 4) {
            ctx.strokeStyle = pal.cols[p.ci];
            ctx.globalAlpha = 0.75;
            ctx.beginPath();
            ctx.moveTo(p.hist[0], p.hist[1]);
            for (let k = 2; k < p.hist.length; k += 2) ctx.lineTo(p.hist[k], p.hist[k + 1]);
            ctx.stroke();
        }
    }
    ctx.globalAlpha = 1;

    drawHud(w, h);
    requestAnimationFrame(draw);
}

function drawHud(w, h) {
    ctx.save();
    ctx.font = '12px monospace';
    ctx.fillStyle = 'rgba(255,255,255,0.55)';
    ctx.fillText('FLOW FIELD — move the mouse to stir, click for a new palette', 14, h - 14);
    ctx.restore();
}

// --- events -----------------------------------------------------------
canvas.addEventListener('mousemove', (e) => {
    mouseX = e.clientX;
    mouseY = e.clientY;
});

canvas.addEventListener('click', () => {
    paletteIdx = (paletteIdx + 1) % PALETTES.length;
});

// --- start ------------------------------------------------------------
console.log('flow_field — Flow Field');
requestAnimationFrame(draw);