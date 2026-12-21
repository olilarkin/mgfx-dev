// BONFIRE EMBERS — a night bonfire: flame particles lick upward from a log
// pile, embers detach and spiral into the dark sky, and a warm radial glow
// pulses over the whole scene. Additive compositing throughout.
//
// Controls (optional):
//   Click        stoke the fire (burst of embers + glow spike)
//   H            hide / show the help line
// Runs by itself with no input.

const TAU = Math.PI * 2;

// ---------------------------------------------------------------- palette ---
const BG = [8, 6, 14];
// Flame colour ramp: white-hot -> yellow -> orange -> red -> smoke.
const FLAME_STOPS = [
    [255, 250, 220], [255, 210, 110], [255, 140, 50],
    [220, 70, 30], [120, 40, 40],
];
const EMBER = [255, 170, 80];
const STEPS = 20;
function rampOf(c) {
    const out = new Array(STEPS);
    for (let i = 0; i < STEPS; i++) out[i] = 'rgba(' + c[0] + ',' + c[1] + ',' + c[2] + ',' + (i / (STEPS - 1)).toFixed(3) + ')';
    return out;
}
const EMBER_RAMP = rampOf(EMBER);
// Flame ramp indexed by *age fraction*: precompute a 2D lookup of strings.
const AGE_STEPS = 20;
const FLAME_RAMPS = [];
for (let a = 0; a < AGE_STEPS; a++) {
    const t = a / (AGE_STEPS - 1);              // 0 fresh .. 1 old
    const fi = t * (FLAME_STOPS.length - 1);
    const i0 = Math.min(FLAME_STOPS.length - 2, fi | 0);
    const f = fi - i0;
    const c0 = FLAME_STOPS[i0], c1 = FLAME_STOPS[i0 + 1];
    const r = (c0[0] + (c1[0] - c0[0]) * f) | 0;
    const g = (c0[1] + (c1[1] - c0[1]) * f) | 0;
    const b = (c0[2] + (c1[2] - c0[2]) * f) | 0;
    FLAME_RAMPS.push(rampOf([r, g, b]));
}
function aIdx(a) { const i = (a * STEPS) | 0; return i < 0 ? 0 : (i >= STEPS ? STEPS - 1 : i); }
function ageIdx(t) { const i = (t * AGE_STEPS) | 0; return i < 0 ? 0 : (i >= AGE_STEPS ? AGE_STEPS - 1 : i); }

// ------------------------------------------------------------------ state ---
let T = 0;
let lastNow = null;
let showHud = true;
let stoke = 0;         // click energy 0..1
let glowPulse = 0;

const NF = 700;        // flame particles
const fx = new Float32Array(NF), fy = new Float32Array(NF);
const fvx = new Float32Array(NF), fvy = new Float32Array(NF);
const flife = new Float32Array(NF), fmax = new Float32Array(NF);
const fsz = new Float32Array(NF);
let nfAlive = 0;

const NE = 300;        // embers
const ex = new Float32Array(NE), ey = new Float32Array(NE);
const evx = new Float32Array(NE), evy = new Float32Array(NE);
const elife = new Float32Array(NE), emax = new Float32Array(NE);
const esw = new Float32Array(NE);    // spiral sway phase
let neAlive = 0;

function fireBase() {
    const w = canvas.width, h = canvas.height;
    return { x: w * 0.5, y: h * 0.88, r: Math.min(w, h) * 0.09 };
}

function spawnFlame(b, boostAmt) {
    if (nfAlive >= NF) return;
    const i = nfAlive++;
    const a = Math.random() * TAU;
    const r = Math.sqrt(Math.random()) * b.r;
    fx[i] = b.x + Math.cos(a) * r;
    fy[i] = b.y + Math.sin(a) * r * 0.3;
    fvx[i] = (Math.random() - 0.5) * 30;
    fvy[i] = -(70 + Math.random() * 120) * (1 + boostAmt * 0.5);
    fmax[i] = flife[i] = 0.5 + Math.random() * 0.9;
    fsz[i] = 2 + Math.random() * 5;
}

function spawnEmber(b, boostAmt) {
    if (neAlive >= NE) return;
    const i = neAlive++;
    ex[i] = b.x + (Math.random() - 0.5) * b.r * 1.4;
    ey[i] = b.y - Math.random() * 10;
    evx[i] = (Math.random() - 0.5) * 60 * (1 + boostAmt);
    evy[i] = -(120 + Math.random() * 200) * (1 + boostAmt * 0.8);
    emax[i] = elife[i] = 1.5 + Math.random() * 2.5;
    esw[i] = Math.random() * TAU;
}

let flameAcc = 0, emberAcc = 0;

function step(dt) {
    const b = fireBase();
    stoke = Math.max(0, stoke - dt * 0.8);
    glowPulse = Math.max(0, glowPulse - dt * 2);

    const rate = 300 * (1 + Math.sin(T * 7.3) * 0.15 + stoke * 1.5);
    flameAcc += dt * rate;
    while (flameAcc >= 1) { flameAcc -= 1; spawnFlame(b, stoke); }
    emberAcc += dt * (14 + stoke * 90);
    while (emberAcc >= 1) { emberAcc -= 1; spawnEmber(b, stoke); }

    for (let i = 0; i < nfAlive; i++) {
        flife[i] -= dt;
        if (flife[i] <= 0) {
            nfAlive--;
            fx[i] = fx[nfAlive]; fy[i] = fy[nfAlive];
            fvx[i] = fvx[nfAlive]; fvy[i] = fvy[nfAlive];
            flife[i] = flife[nfAlive]; fmax[i] = fmax[nfAlive];
            fsz[i] = fsz[nfAlive];
            i--;
            continue;
        }
        // Turbulent sway + buoyant acceleration.
        fvx[i] += Math.sin(T * 9 + fy[i] * 0.05 + i) * 60 * dt;
        fvy[i] -= 90 * dt;
        fx[i] += fvx[i] * dt;
        fy[i] += fvy[i] * dt;
    }

    const w = canvas.width;
    for (let i = 0; i < neAlive; i++) {
        elife[i] -= dt;
        if (elife[i] <= 0 || ey[i] < -10 || ex[i] < -10 || ex[i] > w + 10) {
            neAlive--;
            ex[i] = ex[neAlive]; ey[i] = ey[neAlive];
            evx[i] = evx[neAlive]; evy[i] = evy[neAlive];
            elife[i] = elife[neAlive]; emax[i] = emax[neAlive];
            esw[i] = esw[neAlive];
            i--;
            continue;
        }
        evy[i] -= 30 * dt;                       // hot air keeps lifting them
        evx[i] += Math.sin(T * 2 + esw[i]) * 40 * dt;   // spiral sway
        ex[i] += evx[i] * dt;
        ey[i] += evy[i] * dt;
    }
}

// ----------------------------------------------------------------- render ---
let glowGrad = null, glowW = -1, glowH = -1;

function render() {
    const w = canvas.width, h = canvas.height;
    const b = fireBase();

    ctx.globalCompositeOperation = 'source-over';
    ctx.globalAlpha = 1;
    ctx.fillStyle = 'rgb(' + BG[0] + ',' + BG[1] + ',' + BG[2] + ')';
    ctx.fillRect(0, 0, w, h);

    // Ground line.
    ctx.fillStyle = 'rgba(20,14,24,1)';
    ctx.fillRect(0, h * 0.92, w, h * 0.08);

    // Logs (a few crossed dark rects with warm rims).
    ctx.save();
    ctx.translate(b.x, b.y + 8);
    for (let k = -1; k <= 1; k++) {
        ctx.save();
        ctx.rotate(k * 0.35);
        ctx.fillStyle = 'rgba(30,18,14,1)';
        ctx.fillRect(-b.r * 1.5, -6, b.r * 3, 12);
        ctx.fillStyle = 'rgba(120,50,20,0.6)';
        ctx.fillRect(-b.r * 1.5, -6, b.r * 3, 2);
        ctx.restore();
    }
    ctx.restore();

    ctx.globalCompositeOperation = 'lighter';

    // Warm glow pulsing over the scene.
    const pulse = 0.75 + 0.25 * Math.sin(T * 5.1) * Math.sin(T * 2.3) + stoke * 0.5 + glowPulse * 0.6;
    if (!glowGrad || glowW !== w || glowH !== h) {
        glowGrad = ctx.createRadialGradient(w / 2, h * 0.88, 0, w / 2, h * 0.88, Math.min(w, h) * 0.7);
        glowGrad.addColorStop(0, 'rgba(255,140,60,0.5)');
        glowGrad.addColorStop(0.4, 'rgba(200,70,30,0.16)');
        glowGrad.addColorStop(1, 'rgba(120,30,20,0)');
        glowW = w; glowH = h;
    }
    ctx.globalAlpha = Math.min(1, pulse);
    ctx.fillStyle = glowGrad;
    ctx.fillRect(0, 0, w, h);
    ctx.globalAlpha = 1;

    // Flame particles: colour follows age via precomputed ramps.
    for (let i = 0; i < nfAlive; i++) {
        const t = 1 - flife[i] / fmax[i];        // 0 fresh .. 1 dying
        const fade = flife[i] / fmax[i];
        ctx.fillStyle = FLAME_RAMPS[ageIdx(t)][aIdx(fade * 0.75)];
        const s = fsz[i] * (1 - t * 0.4);
        ctx.beginPath();
        ctx.arc(fx[i], fy[i], s, 0, TAU);
        ctx.fill();
    }

    // Embers: bright pinpoints with flicker.
    for (let i = 0; i < neAlive; i++) {
        const f = elife[i] / emax[i];
        const flick = 0.5 + 0.5 * Math.sin(T * 14 + esw[i] * 7);
        ctx.fillStyle = EMBER_RAMP[aIdx(f * flick * 0.9)];
        ctx.beginPath();
        ctx.arc(ex[i], ey[i], 1.4, 0, TAU);
        ctx.fill();
    }

    ctx.globalCompositeOperation = 'source-over';
    if (showHud) {
        ctx.font = '12px monospace';
        ctx.fillStyle = 'rgba(255,210,170,0.65)';
        ctx.fillText('BONFIRE — click: stoke · H: hud', 14, h - 12);
    }
}

// ------------------------------------------------------------------- frame ---
let warmed = false;
function frame() {
    const now = performance.now() / 1000;
    if (lastNow === null) lastNow = now;
    let dt = now - lastNow;
    lastNow = now;
    if (dt > 0.05) dt = 0.05;
    if (dt < 0) dt = 0;
    T += dt;
    // Pre-warm on the first real frame so the fire is already roaring.
    if (!warmed) {
        warmed = true;
        for (let i = 0; i < 240; i++) step(1 / 60);
    }
    step(dt);
    render();
    requestAnimationFrame(frame);
}

// ------------------------------------------------------------------ events ---
canvas.addEventListener('mousedown', () => {
    stoke = 1;
    glowPulse = 1;
    const b = fireBase();
    for (let i = 0; i < 60; i++) spawnEmber(b, 1.6);
    for (let i = 0; i < 80; i++) spawnFlame(b, 1.2);
});
canvas.addEventListener('keydown', (e) => {
    if ((e.key || '').toLowerCase() === 'h') showHud = !showHud;
});

// ------------------------------------------------------------------- start ---
postprocess.addEffect('bloom', { threshold: 0.35, intensity: 0.8, blurPasses: 3 });
console.log('pbonfire — embers over the dune');
requestAnimationFrame(frame);