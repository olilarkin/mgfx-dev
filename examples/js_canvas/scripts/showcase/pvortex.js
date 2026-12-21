// VORTEX — a roaming dust devil: thousands of particles orbit a centre that
// wanders the canvas, tightening as they rise, with lightning-coloured
// static sparks crackling at the core. Additive streaks trace the spin.
//
// Controls (optional):
//   Click        pin the vortex to the cursor for a few seconds
//   Wheel        vortex strength
//   H            hide / show the help line
// Runs by itself with no input.

const TAU = Math.PI * 2;

// ---------------------------------------------------------------- palette ---
const BG = [7, 8, 18];
const DUST_COLORS = [
    [140, 200, 255],   // pale blue dust
    [190, 160, 255],   // violet
    [120, 240, 220],   // teal
    [255, 200, 140],   // rare warm grain
];
const SPARK = [240, 250, 255];
const STEPS = 20;
function rampOf(c) {
    const out = new Array(STEPS);
    for (let i = 0; i < STEPS; i++) out[i] = 'rgba(' + c[0] + ',' + c[1] + ',' + c[2] + ',' + (i / (STEPS - 1)).toFixed(3) + ')';
    return out;
}
const RAMPS = DUST_COLORS.map(rampOf);
const SPARK_RAMP = rampOf(SPARK);
function aIdx(a) { const i = (a * STEPS) | 0; return i < 0 ? 0 : (i >= STEPS ? STEPS - 1 : i); }

// ------------------------------------------------------------------ state ---
let T = 0;
let lastNow = null;
let showHud = true;
let strength = 1;        // wheel-controlled orbit speed multiplier
let pinX = 0, pinY = 0, pinT = 0;
let vcX = 0, vcY = 0;    // vortex centre (eased)

const N = 3000;
// Cylindrical coordinates around the vortex: r radius, th angle, h height 0..1.
const vr = new Float32Array(N);
const vth = new Float32Array(N);
const vh = new Float32Array(N);
const vspd = new Float32Array(N);   // angular speed factor
const vsz = new Float32Array(N);
const vcol = new Uint8Array(N);

// Sparks: tiny fast crackles near the core.
const NS = 120;
const spx = new Float32Array(NS), spy = new Float32Array(NS);
const slife = new Float32Array(NS);
let nsAlive = 0;

function resetParticle(i) {
    // Radius biased toward the outside of the funnel; height from the ground.
    vr[i] = 0.25 + Math.pow(Math.random(), 0.7) * 0.9;
    vth[i] = Math.random() * TAU;
    vh[i] = Math.random();
    vspd[i] = 0.7 + Math.random() * 0.8;
    vsz[i] = 0.8 + Math.random() * Math.random() * 2.2;
    vcol[i] = Math.random() < 0.9 ? (Math.random() * 3) | 0 : 3;
}

function seed() {
    for (let i = 0; i < N; i++) resetParticle(i);
    vcX = canvas.width * 0.5; vcY = canvas.height * 0.55;
}

// Streak buffers, allocated once (current + trail-tail screen positions).
const pxTail = new Float32Array(N), pyTail = new Float32Array(N);
const pxNow = new Float32Array(N), pyNow = new Float32Array(N);
// Look-back for the streak: the orbit angle this many seconds ago.
const TRAIL = 0.10;

function step(dt) {
    const w = canvas.width, h = canvas.height;
    const mn = Math.min(w, h);

    // Vortex centre: pinned to a click, else a lazy roam.
    let tx, ty;
    if (pinT > 0) {
        pinT -= dt;
        tx = pinX; ty = pinY;
    } else {
        tx = w * (0.5 + Math.sin(T * 0.19) * 0.26);
        ty = h * (0.55 + Math.cos(T * 0.13 + 1) * 0.16);
    }
    vcX += (tx - vcX) * Math.min(1, dt * 3);
    vcY += (ty - vcY) * Math.min(1, dt * 3);

    const R = mn * 0.34;      // funnel base radius
    const H = mn * 0.8;       // column height

    // Integrate every particle once.
    for (let i = 0; i < N; i++) {
        // Orbit: inner particles spin faster.
        const spin = (2.6 / (vr[i] + 0.25)) * vspd[i] * strength;
        vth[i] += spin * dt;
        // Rise, faster in the core; recycle at the top.
        vh[i] += dt * (0.1 + 0.22 * (1.1 - vr[i])) * strength;
        if (vh[i] > 1) { resetParticle(i); vh[i] = 0; vr[i] = 0.9 + Math.random() * 0.3; }

        // Funnel shape: radius shrinks with height (a dust devil narrows up).
        const funnel = 0.35 + 0.65 * (1 - vh[i]) * (0.6 + vr[i] * 0.55);
        const wob = Math.sin(T * 1.7 + vh[i] * 9) * 0.05 * mn;
        const rr = vr[i] * R * funnel;
        pxNow[i] = vcX + Math.cos(vth[i]) * rr + wob * (1 - vh[i]);
        pyNow[i] = vcY + H * 0.45 - vh[i] * H + Math.sin(vth[i]) * rr * 0.22;
        // Streak tail: where the particle was TRAIL seconds ago (analytic,
        // so it stays smooth even at low frame rates).
        const thOld = vth[i] - spin * TRAIL;
        const hOld = Math.max(0, vh[i] - (0.1 + 0.22 * (1.1 - vr[i])) * strength * TRAIL);
        const funnelO = 0.35 + 0.65 * (1 - hOld) * (0.6 + vr[i] * 0.55);
        const rrO = vr[i] * R * funnelO;
        pxTail[i] = vcX + Math.cos(thOld) * rrO;
        pyTail[i] = vcY + H * 0.45 - hOld * H + Math.sin(thOld) * rrO * 0.22;
    }

    // Sparks near the core.
    for (let i = 0; i < nsAlive; i++) {
        slife[i] -= dt;
        if (slife[i] <= 0) {
            nsAlive--;
            spx[i] = spx[nsAlive]; spy[i] = spy[nsAlive]; slife[i] = slife[nsAlive];
            i--;
        } else {
            spx[i] += Math.sin(T * 20 + i) * 60 * dt;
            spy[i] += Math.cos(T * 17 + i * 2) * 60 * dt;
        }
    }
    if (nsAlive < NS && Math.random() < dt * 40) {
        const i = nsAlive++;
        const a = Math.random() * TAU, r = Math.random() * mn * 0.06;
        spx[i] = vcX + Math.cos(a) * r;
        spy[i] = vcY + mn * 0.3 - Math.random() * mn * 0.1;
        slife[i] = 0.1 + Math.random() * 0.25;
    }
}

// ----------------------------------------------------------------- render ---
function render() {
    const w = canvas.width, h = canvas.height;
    const mn = Math.min(w, h);

    ctx.globalCompositeOperation = 'source-over';
    ctx.globalAlpha = 1;
    ctx.fillStyle = 'rgb(' + BG[0] + ',' + BG[1] + ',' + BG[2] + ')';
    ctx.fillRect(0, 0, w, h);

    ctx.globalCompositeOperation = 'lighter';
    ctx.lineCap = 'round';

    // Dust streaks from the analytic tail back to the current position.
    for (let i = 0; i < N; i++) {
        const hh = vh[i];
        const a = (0.55 - hh * 0.3) * (0.35 + vsz[i] * 0.25);
        ctx.strokeStyle = RAMPS[vcol[i]][aIdx(a)];
        ctx.lineWidth = vsz[i];
        ctx.beginPath();
        ctx.moveTo(pxTail[i], pyTail[i]);
        ctx.lineTo(pxNow[i], pyNow[i]);
        ctx.stroke();
    }

    // Core glow.
    const pulse = 0.6 + 0.4 * Math.sin(T * 9.7) * Math.sin(T * 3.1);
    const g = ctx.createRadialGradient(vcX, vcY + mn * 0.28, 0, vcX, vcY + mn * 0.28, mn * 0.16);
    g.addColorStop(0, 'rgba(200,230,255,' + (0.35 * pulse).toFixed(3) + ')');
    g.addColorStop(1, 'rgba(120,160,255,0)');
    ctx.fillStyle = g;
    ctx.fillRect(vcX - mn * 0.2, vcY + mn * 0.08, mn * 0.4, mn * 0.4);

    // Sparks.
    ctx.lineWidth = 1;
    for (let i = 0; i < nsAlive; i++) {
        ctx.strokeStyle = SPARK_RAMP[aIdx((slife[i] / 0.35) * 0.9)];
        ctx.beginPath();
        ctx.moveTo(spx[i], spy[i]);
        ctx.lineTo(spx[i] + (Math.random() - 0.5) * 6, spy[i] + (Math.random() - 0.5) * 6);
        ctx.stroke();
    }

    ctx.globalCompositeOperation = 'source-over';
    if (showHud) {
        ctx.font = '12px monospace';
        ctx.fillStyle = 'rgba(200,225,255,0.65)';
        ctx.fillText('VORTEX — click: pin · wheel: strength · H: hud', 14, h - 12);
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
canvas.addEventListener('mousedown', (e) => {
    pinX = e.clientX; pinY = e.clientY; pinT = 3;
});
canvas.addEventListener('wheel', (e) => {
    strength -= e.deltaY * 0.001;
    if (strength < 0.2) strength = 0.2;
    if (strength > 3) strength = 3;
});
canvas.addEventListener('keydown', (e) => {
    if ((e.key || '').toLowerCase() === 'h') showHud = !showHud;
});

// ------------------------------------------------------------------- start ---
console.log('pvortex — Dust Devil');
seed();
requestAnimationFrame(frame);