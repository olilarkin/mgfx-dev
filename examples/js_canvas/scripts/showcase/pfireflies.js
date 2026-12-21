// FIREFLIES — a dusk meadow: a warm gradient sky, silhouette grass, and a
// few hundred fireflies wandering on lazy sine paths with their own blink
// rhythms. Additive glow via 'lighter' compositing.
//
// Controls (optional):
//   Click        scatter fireflies away from the cursor
//   H            hide / show the help line
// Runs by itself with no input.

const TAU = Math.PI * 2;

// ---------------------------------------------------------------- palette ---
const SKY_TOP = [16, 18, 44];
const SKY_MID = [58, 36, 66];
const SKY_LOW = [122, 62, 58];
const GLOW = [255, 226, 120];     // firefly warm yellow
const GLOW2 = [190, 255, 140];    // occasional green firefly
const GRASS = [8, 10, 16];

const STEPS = 20;
function rampOf(c) {
    const out = new Array(STEPS);
    for (let i = 0; i < STEPS; i++) out[i] = 'rgba(' + c[0] + ',' + c[1] + ',' + c[2] + ',' + (i / (STEPS - 1)).toFixed(3) + ')';
    return out;
}
const RAMPS = [rampOf(GLOW), rampOf(GLOW2)];
function aIdx(a) { const i = (a * STEPS) | 0; return i < 0 ? 0 : (i >= STEPS ? STEPS - 1 : i); }

// ------------------------------------------------------------------ state ---
let T = 0;
let lastNow = null;
let showHud = true;
let skyGrad = null, skyW = -1, skyH = -1;

const N = 260;
const px = new Float32Array(N), py = new Float32Array(N);
const ax = new Float32Array(N), ay = new Float32Array(N);   // wander anchors
const w1 = new Float32Array(N), w2 = new Float32Array(N);   // wander speeds
const ph1 = new Float32Array(N), ph2 = new Float32Array(N); // wander phases
const bp = new Float32Array(N);   // blink phase offset
const bf = new Float32Array(N);   // blink rate
const sz = new Float32Array(N);
const col = new Uint8Array(N);

function seed() {
    const w = canvas.width, h = canvas.height;
    for (let i = 0; i < N; i++) {
        ax[i] = w * (0.05 + Math.random() * 0.9);
        ay[i] = h * (0.3 + Math.random() * 0.62);
        px[i] = ax[i] + (Math.random() - 0.5) * 60;
        py[i] = ay[i] + (Math.random() - 0.5) * 40;
        w1[i] = 0.1 + Math.random() * 0.35;
        w2[i] = 0.1 + Math.random() * 0.35;
        ph1[i] = Math.random() * TAU;
        ph2[i] = Math.random() * TAU;
        bp[i] = Math.random() * TAU;
        bf[i] = 0.5 + Math.random() * 1.6;
        sz[i] = 1.2 + Math.random() * Math.random() * 3.4;
        col[i] = Math.random() < 0.82 ? 0 : 1;
    }
}

function step(dt) {
    const w = canvas.width, h = canvas.height;
    for (let i = 0; i < N; i++) {
        // Lazy Lissajous wander around the anchor, plus slow anchor drift.
        ax[i] += Math.sin(T * 0.05 + ph1[i]) * 6 * dt;
        const x = ax[i] + Math.sin(T * w1[i] + ph1[i]) * 70 + Math.sin(T * w2[i] * 2.3 + ph2[i]) * 22;
        const y = ay[i] + Math.cos(T * w2[i] + ph2[i]) * 46 + Math.sin(T * w1[i] * 1.7) * 14;
        px[i] = x; py[i] = y;
        // Keep inside the meadow band.
        if (py[i] < h * 0.22) py[i] = h * 0.22;
        if (py[i] > h * 0.97) py[i] = h * 0.97;
        if (px[i] < 4) px[i] = 4;
        if (px[i] > w - 4) px[i] = w - 4;
    }
}

function scatter(sx, sy) {
    for (let i = 0; i < N; i++) {
        const dx = ax[i] - sx, dy = ay[i] - sy;
        const d = Math.sqrt(dx * dx + dy * dy) + 1;
        if (d < 220) {
            ax[i] += (dx / d) * (220 - d) * 0.8;
            ay[i] += (dy / d) * (220 - d) * 0.8;
        }
    }
}

// ----------------------------------------------------------------- render ---
function render() {
    const w = canvas.width, h = canvas.height;

    if (!skyGrad || skyW !== w || skyH !== h) {
        skyGrad = ctx.createLinearGradient(0, 0, 0, h);
        skyGrad.addColorStop(0, 'rgb(' + SKY_TOP[0] + ',' + SKY_TOP[1] + ',' + SKY_TOP[2] + ')');
        skyGrad.addColorStop(0.55, 'rgb(' + SKY_MID[0] + ',' + SKY_MID[1] + ',' + SKY_MID[2] + ')');
        skyGrad.addColorStop(1, 'rgb(' + SKY_LOW[0] + ',' + SKY_LOW[1] + ',' + SKY_LOW[2] + ')');
        skyW = w; skyH = h;
    }
    ctx.globalCompositeOperation = 'source-over';
    ctx.globalAlpha = 1;
    ctx.fillStyle = skyGrad;
    ctx.fillRect(0, 0, w, h);

    // Distant treeline silhouette (deterministic, no assets).
    ctx.fillStyle = 'rgba(14,12,26,0.9)';
    ctx.beginPath();
    ctx.moveTo(0, h * 0.62);
    for (let x = 0; x <= w; x += 24) {
        const t = Math.sin(x * 0.021) * 0.5 + Math.sin(x * 0.007 + 2) * 0.5;
        ctx.lineTo(x, h * 0.62 - 12 - t * 20 - Math.sin(x * 0.11) * 5);
    }
    ctx.lineTo(w, h * 0.62);
    ctx.closePath();
    ctx.fill();

    // Grass foreground: layered blades as straight segments.
    ctx.strokeStyle = 'rgb(' + GRASS[0] + ',' + GRASS[1] + ',' + GRASS[2] + ')';
    ctx.lineCap = 'round';
    for (let layer = 0; layer < 3; layer++) {
        ctx.lineWidth = 5 - layer;
        ctx.strokeStyle = 'rgba(' + (8 + layer * 4) + ',' + (10 + layer * 4) + ',' + (16 + layer * 4) + ',1)';
        const base = h - 4 - layer * 14;
        for (let x = -10; x < w + 10; x += 9) {
            const sway = Math.sin(T * 0.8 + x * 0.05 + layer) * 6;
            const hgt = 26 + ((x * 7919 + layer * 31) % 23) + layer * 10;
            ctx.beginPath();
            ctx.moveTo(x, base + 20);
            ctx.quadraticCurveTo(x + sway * 0.4, base - hgt * 0.5, x + sway, base - hgt);
            ctx.stroke();
        }
    }

    // Fireflies: soft core + halo, additive.
    ctx.globalCompositeOperation = 'lighter';
    for (let i = 0; i < N; i++) {
        // Blink: sharp pulse train, each firefly on its own rhythm.
        const b = Math.sin(T * bf[i] * TAU + bp[i]);
        const pulse = b > 0.55 ? (b - 0.55) / 0.45 : 0;
        if (pulse <= 0.01) continue;
        const a = pulse * pulse;
        const s = sz[i];
        ctx.fillStyle = RAMPS[col[i]][aIdx(a * 0.9)];
        ctx.beginPath();
        ctx.arc(px[i], py[i], s, 0, TAU);
        ctx.fill();
        ctx.fillStyle = RAMPS[col[i]][aIdx(a * 0.22)];
        ctx.beginPath();
        ctx.arc(px[i], py[i], s * 3.4, 0, TAU);
        ctx.fill();
    }
    ctx.globalCompositeOperation = 'source-over';

    if (showHud) {
        ctx.font = '12px monospace';
        ctx.fillStyle = 'rgba(255,240,220,0.65)';
        ctx.fillText('FIREFLIES — click: scatter · H: hud', 14, h - 12);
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
canvas.addEventListener('mousedown', (e) => scatter(e.clientX, e.clientY));
canvas.addEventListener('keydown', (e) => {
    if ((e.key || '').toLowerCase() === 'h') showHud = !showHud;
});

// ------------------------------------------------------------------- start ---
console.log('pfireflies — Meadow at Dusk');
seed();
requestAnimationFrame(frame);