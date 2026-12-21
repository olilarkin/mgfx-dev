// LAVA LAMPS — soft additive blobs that rise, wobble, merge in glow and sink
// back down, over a warm gradient tank. Blobs are pooled; each carries its
// own phase so the motion never repeats visibly.
//
// Controls (optional):
//   Click        inject heat (blobs speed up and brighten briefly)
//   H            hide / show the help line
// Runs by itself with no input.

const TAU = Math.PI * 2;

// ---------------------------------------------------------------- palette ---
const TANK_TOP = [26, 8, 30];
const TANK_BOT = [58, 14, 24];
const BLOB_COLORS = [
    [255, 96, 40],     // ember orange
    [255, 170, 60],    // amber
    [230, 60, 120],    // hot pink
    [255, 220, 130],   // gold
];
const STEPS = 16;
function rampOf(c) {
    const out = new Array(STEPS);
    for (let i = 0; i < STEPS; i++) out[i] = 'rgba(' + c[0] + ',' + c[1] + ',' + c[2] + ',' + (i / (STEPS - 1)).toFixed(3) + ')';
    return out;
}
const RAMPS = BLOB_COLORS.map(rampOf);
function aIdx(a) { const i = (a * STEPS) | 0; return i < 0 ? 0 : (i >= STEPS ? STEPS - 1 : i); }

// ------------------------------------------------------------------ state ---
let T = 0;
let lastNow = null;
let showHud = true;
let heat = 0;                       // click-injected heat 0..1
let tankGrad = null, tankW = -1, tankH = -1;

const N = 42;                       // blobs (each draws 3 layered circles)
const bx = new Float32Array(N);     // normalized x 0..1
const by = new Float32Array(N);     // 0 bottom .. 1 top
const br = new Float32Array(N);     // radius fraction of min(w,h)
const bspd = new Float32Array(N);   // vertical speed
const bph = new Float32Array(N);    // wobble phase
const bwf = new Float32Array(N);    // wobble rate
const bcol = new Uint8Array(N);

function seed() {
    for (let i = 0; i < N; i++) {
        bx[i] = 0.18 + Math.random() * 0.64;
        by[i] = Math.random();
        br[i] = 0.03 + Math.random() * Math.random() * 0.09;
        bspd[i] = 0.02 + Math.random() * 0.05;
        bph[i] = Math.random() * TAU;
        bwf[i] = 0.3 + Math.random() * 0.8;
        bcol[i] = (Math.random() * RAMPS.length) | 0;
    }
}

function step(dt) {
    const speedMul = 1 + heat * 1.6;
    for (let i = 0; i < N; i++) {
        // Buoyancy: blobs accelerate upward mid-tank, stall at the top.
        const lift = Math.sin(by[i] * Math.PI) * bspd[i] * speedMul;
        by[i] += lift * dt;
        if (by[i] > 0.94) by[i] = 0.94;
        if (by[i] < 0.05) by[i] = 0.05;
        // Gentle horizontal squeeze toward the centre as they rise.
        bx[i] += (0.5 - bx[i]) * lift * dt * 0.6;
    }
    heat = Math.max(0, heat - dt * 0.5);
}

// ----------------------------------------------------------------- render ---
function render() {
    const w = canvas.width, h = canvas.height;
    const mn = Math.min(w, h);

    if (!tankGrad || tankW !== w || tankH !== h) {
        tankGrad = ctx.createLinearGradient(0, 0, 0, h);
        tankGrad.addColorStop(0, 'rgb(' + TANK_TOP[0] + ',' + TANK_TOP[1] + ',' + TANK_TOP[2] + ')');
        tankGrad.addColorStop(1, 'rgb(' + TANK_BOT[0] + ',' + TANK_BOT[1] + ',' + TANK_BOT[2] + ')');
        tankW = w; tankH = h;
    }
    ctx.globalCompositeOperation = 'source-over';
    ctx.globalAlpha = 1;
    ctx.fillStyle = tankGrad;
    ctx.fillRect(0, 0, w, h);

    // Blobs: three concentric circles each (core, body, halo), additive.
    ctx.globalCompositeOperation = 'lighter';
    for (let i = 0; i < N; i++) {
        const wob = Math.sin(T * bwf[i] + bph[i]);
        const x = w * bx[i] + wob * mn * 0.03;
        const y = h * (1 - by[i]);
        const r = br[i] * mn * (1 + wob * 0.12) * (1 + heat * 0.2);
        const ramp = RAMPS[bcol[i]];
        const lift = Math.sin(by[i] * Math.PI);        // dim at the extremes

        ctx.fillStyle = ramp[aIdx(0.10 + lift * 0.10)];
        ctx.beginPath();
        ctx.arc(x, y, r * 2.1, 0, TAU);
        ctx.fill();

        ctx.fillStyle = ramp[aIdx(0.20 + lift * 0.22)];
        ctx.beginPath();
        ctx.arc(x, y, r * 1.35, 0, TAU);
        ctx.fill();

        ctx.fillStyle = ramp[aIdx(0.4 + lift * 0.3)];
        ctx.beginPath();
        ctx.arc(x, y, r * 0.8, 0, TAU);
        ctx.fill();
    }

    // Tank glass: dark rounded frame vignette.
    ctx.globalCompositeOperation = 'source-over';
    const vg = ctx.createRadialGradient(w / 2, h / 2, mn * 0.35, w / 2, h / 2, mn * 0.75);
    vg.addColorStop(0, 'rgba(0,0,0,0)');
    vg.addColorStop(1, 'rgba(0,0,0,0.55)');
    ctx.fillStyle = vg;
    ctx.fillRect(0, 0, w, h);

    if (showHud) {
        ctx.font = '12px monospace';
        ctx.fillStyle = 'rgba(255,220,200,0.6)';
        ctx.fillText('LAVA LAMPS — click: inject heat · H: hud', 14, h - 12);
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
canvas.addEventListener('mousedown', () => { heat = 1; });
canvas.addEventListener('keydown', (e) => {
    if ((e.key || '').toLowerCase() === 'h') showHud = !showHud;
});

// ------------------------------------------------------------------- start ---
postprocess.addEffect('bloom', { threshold: 0.35, intensity: 0.9, blurPasses: 3 });
console.log('plavalamp — Molten Column');
seed();
requestAnimationFrame(frame);