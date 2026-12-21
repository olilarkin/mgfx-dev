// SPIRAL GALAXY — a few thousand stars on logarithmic spiral arms, each on
// its own Keplerian-ish orbit (inner stars whip around, outer ones crawl).
// A warm core glow anchors the disc; the whole thing tilts and breathes.
//
// Controls (optional):
//   Wheel        tilt the disc
//   Hold mouse   slow down time for a closer look
// Runs by itself with no input.

const TAU = Math.PI * 2;

// ---------------------------------------------------------------- palette ---
const BG = [4, 5, 14];
// [r, g, b] from hot inner stars to cool outer ones.
const STAR_COLORS = [
    [255, 240, 210], [255, 220, 180], [200, 215, 255],
    [160, 190, 255], [255, 170, 140], [230, 235, 255],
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
let tilt = 0.45;            // disc squash factor
let timeScale = 1;
let slowDown = false;

const N = 2400;
const ARM_COUNT = 2;
const ARM_WIND = 3.1;       // spiral winding in radians across the radius
const rad = new Float32Array(N);      // orbit radius 0..1
const ang0 = new Float32Array(N);     // starting angle
const omg = new Float32Array(N);      // angular speed
const zz = new Float32Array(N);       // vertical scatter
const siz = new Float32Array(N);      // draw size
const col = new Uint8Array(N);        // ramp index
const bri = new Float32Array(N);      // base brightness

function seed() {
    for (let i = 0; i < N; i++) {
        // Radius biased outward a little; scatter around the arm axes.
        let r = Math.pow(Math.random(), 0.62);
        const arm = (Math.random() * ARM_COUNT) | 0;
        const scatter = (Math.random() - 0.5) * (Math.random() - 0.5) * 1.4;
        let a = arm * (TAU / ARM_COUNT) + r * ARM_WIND + scatter * (0.4 + r);
        // A bulge of random stars near the core.
        if (Math.random() < 0.18) { r *= 0.28; a = Math.random() * TAU; }
        rad[i] = r;
        ang0[i] = a;
        // Differential rotation: omega ~ r^-0.7, clamped so the core spins fast.
        omg[i] = 0.28 / Math.pow(r + 0.12, 0.7);
        zz[i] = (Math.random() - 0.5) * (Math.random() - 0.5) * 0.22 * (1.2 - r * 0.5);
        siz[i] = 0.8 + Math.random() * Math.random() * 2.6;
        // Inner stars read warm, outer stars cool.
        col[i] = r < 0.25 ? (Math.random() * 2) | 0
             : r < 0.6  ? 2 + ((Math.random() * 2) | 0)
             :            (Math.random() * RAMPS.length) | 0;
        bri[i] = 0.35 + Math.random() * 0.65;
    }
}

// ----------------------------------------------------------------- render ---
let coreGrad = null, coreW = -1, coreH = -1;

function render() {
    const w = canvas.width, h = canvas.height;
    const cx = w / 2, cy = h / 2;
    const R = Math.min(w, h) * 0.46;

    ctx.globalCompositeOperation = 'source-over';
    ctx.globalAlpha = 1;
    ctx.fillStyle = 'rgb(' + BG[0] + ',' + BG[1] + ',' + BG[2] + ')';
    ctx.fillRect(0, 0, w, h);

    // Core glow (rebuilt only when the window resizes).
    if (!coreGrad || coreW !== w || coreH !== h) {
        coreGrad = ctx.createRadialGradient(cx, cy, 0, cx, cy, R * 0.5);
        coreGrad.addColorStop(0, 'rgba(255,236,200,0.85)');
        coreGrad.addColorStop(0.25, 'rgba(255,200,150,0.28)');
        coreGrad.addColorStop(1, 'rgba(255,180,120,0)');
        coreW = w; coreH = h;
    }
    ctx.save();
    ctx.translate(cx, cy);
    ctx.scale(1, Math.max(0.12, tilt));
    ctx.translate(-cx, -cy);
    ctx.fillStyle = coreGrad;
    ctx.fillRect(0, 0, w, h);
    ctx.restore();

    // Stars.
    ctx.globalCompositeOperation = 'lighter';
    const breathe = 1 + 0.02 * Math.sin(T * 0.7);
    for (let i = 0; i < N; i++) {
        const r = rad[i] * R * breathe;
        const a = ang0[i] + T * omg[i];
        const x = cx + Math.cos(a) * r;
        const y = cy + Math.sin(a) * r * tilt + zz[i] * R;
        const tw = 0.75 + 0.25 * Math.sin(T * (1.5 + omg[i] * 4) + i);
        const s = siz[i];
        ctx.fillStyle = RAMPS[col[i]][aIdx(bri[i] * tw * 0.8)];
        if (s < 1.6) {
            ctx.fillRect(x - s / 2, y - s / 2, s, s);
        } else {
            ctx.beginPath();
            ctx.arc(x, y, s / 2, 0, TAU);
            ctx.fill();
        }
    }
    ctx.globalCompositeOperation = 'source-over';
}

// ------------------------------------------------------------------- frame ---
function frame() {
    const now = performance.now() / 1000;
    if (lastNow === null) lastNow = now;
    let dt = now - lastNow;
    lastNow = now;
    if (dt > 0.05) dt = 0.05;
    if (dt < 0) dt = 0;
    timeScale += ((slowDown ? 0.12 : 1) - timeScale) * Math.min(1, dt * 5);
    T += dt * timeScale;
    render();
    requestAnimationFrame(frame);
}

// ------------------------------------------------------------------ events ---
canvas.addEventListener('wheel', (e) => {
    tilt -= e.deltaY * 0.0006;
    if (tilt < 0.06) tilt = 0.06;
    if (tilt > 1) tilt = 1;
});
canvas.addEventListener('mousedown', () => { slowDown = true; });
canvas.addEventListener('mouseup', () => { slowDown = false; });
canvas.addEventListener('blur', () => { slowDown = false; });

// ------------------------------------------------------------------- start ---
postprocess.addEffect('bloom', { threshold: 0.55, intensity: 0.7, blurPasses: 2 });
postprocess.addEffect('vignette', { intensity: 0.4, radius: 0.9, softness: 0.6 });
console.log('pgalaxy — Andromeda, Backyard Edition');
seed();
requestAnimationFrame(frame);