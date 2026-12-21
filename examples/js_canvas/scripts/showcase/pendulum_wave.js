// Pendulum Wave — 16 pendulums whose lengths make them complete 21..36
// swings in one minute, so the row weaves through travelling waves, snakes
// and a moment of total synchrony, then drifts apart again.
//
// Physics: each pendulum is integrated exactly as theta'' = -(g/L) sin
// theta with velocity Verlet in fixed 1/240 s sub-steps (small-angle
// theory would set the lengths; we integrate the real equation and let
// the amplitudes decide the period, which is what makes the patterns
// breathe). Starts mid-motion so the very first frame is already alive.
//
// Controls:
//   space   pause / resume
//   r       restart the minute from the top

console.log('pendulum_wave — one minute of choreography');

// ---------------------------------------------------------------- palette ---

const PAL = {
    bg: '#0a0a14',
    frame: '#2c2c44',
    string: '#5a5a80',
    hud: '#9a9ac0',
    // hue ramp across the row
    hue0: 190,                   // cyan
    hue1: 330,                   // pink
};

const NP = 16;                   // pendulums
const SWINGS_MIN = 21;           // fastest pendulum: 21 swings per minute
const SWINGS_MAX = 36;           // slowest: 36 swings per minute
const PERIOD = 60;               // one choreography minute
const AMP = 0.42;                // release amplitude (rad)
const H = 1 / 240;               // fixed sub-step

let th = new Float64Array(NP);   // angles
let om = new Float64Array(NP);
let L = new Float64Array(NP);    // lengths (px)
let pivX = new Float64Array(NP);
let pivY = 0;

let time = 0;
let paused = false;
let lastTs = null;
let acc = 0;

function pendulumColor(i) {
    const t = i / (NP - 1);
    const hue = PAL.hue0 + (PAL.hue1 - PAL.hue0) * t;
    return 'hsl(' + hue.toFixed(0) + ',72%,62%)';
}

function layout(w, h) {
    pivY = h * 0.16;
    const span = w * 0.86;
    const x0 = (w - span) * 0.5;
    // lengths: period T = 2pi sqrt(L/g) must equal PERIOD/swings,
    // so L = g (T/2pi)^2 — with g in px/s^2 scaled to the window.
    const g = h * 1.35;
    for (let i = 0; i < NP; i++) {
        pivX[i] = x0 + (i / (NP - 1)) * span;
        const swings = SWINGS_MIN + (SWINGS_MAX - SWINGS_MIN) * (i / (NP - 1));
        const T = PERIOD / swings;
        L[i] = g * Math.pow(T / (2 * Math.PI), 2);
        // keep the wave on screen: clamp and note the pattern still weaves
        const maxL = h * 0.62;
        if (L[i] > maxL) L[i] = maxL;
    }
}

function substep(h) {
    for (let i = 0; i < NP; i++) {
        const gOverL = (canvas.height * 1.35) / L[i];
        // velocity Verlet
        const a1 = -gOverL * Math.sin(th[i]);
        om[i] += a1 * h * 0.5;
        th[i] += om[i] * h;
        const a2 = -gOverL * Math.sin(th[i]);
        om[i] += a2 * h * 0.5;
    }
}

function stepPhysics(dt) {
    acc += dt;
    let guard = 0;
    while (acc >= H && guard < 40) {
        substep(H);
        acc -= H;
        guard++;
    }
    if (guard >= 40) acc = 0;
}

function restart() {
    for (let i = 0; i < NP; i++) {
        th[i] = AMP;
        om[i] = 0;
    }
    time = 0;
    acc = 0;
}

// ---------------------------------------------------------------- frame ---

function frame(ts) {
    if (lastTs === null) lastTs = ts;
    let dt = (ts - lastTs) / 1000;
    lastTs = ts;
    if (dt < 0) dt = 0;
    if (dt > 0.05) dt = 0.05;

    const w = canvas.width, h = canvas.height;
    layout(w, h);
    if (!paused) {
        time += dt;
        stepPhysics(dt);
        if (time > PERIOD) restart();     // loop the minute
    }

    ctx.fillStyle = PAL.bg;
    ctx.fillRect(0, 0, w, h);

    // top rail
    ctx.fillStyle = PAL.frame;
    ctx.fillRect(pivX[0] - 20, pivY - 6, pivX[NP - 1] - pivX[0] + 40, 6);

    const bobR = Math.max(5, Math.min(w, h) * 0.012);

    for (let i = 0; i < NP; i++) {
        const x = pivX[i] + Math.sin(th[i]) * L[i];
        const y = pivY + Math.cos(th[i]) * L[i];

        // string
        ctx.strokeStyle = PAL.string;
        ctx.lineWidth = 1;
        ctx.beginPath();
        ctx.moveTo(pivX[i], pivY);
        ctx.lineTo(x, y);
        ctx.stroke();

        // trail ghost: a faint second bob half a period behind, showing
        // the phase drift without storing history
        const gh = th[i] - om[i] * 0.25;
        const gx = pivX[i] + Math.sin(gh) * L[i];
        const gy = pivY + Math.cos(gh) * L[i];
        ctx.globalAlpha = 0.18;
        ctx.fillStyle = pendulumColor(i);
        ctx.beginPath();
        ctx.arc(gx, gy, bobR * 0.8, 0, Math.PI * 2);
        ctx.fill();
        ctx.globalAlpha = 1;

        // bob
        ctx.fillStyle = pendulumColor(i);
        ctx.beginPath();
        ctx.arc(x, y, bobR, 0, Math.PI * 2);
        ctx.fill();
    }

    // wave envelope line through the bobs
    ctx.strokeStyle = 'rgba(255,255,255,0.25)';
    ctx.lineWidth = 1.5;
    ctx.beginPath();
    for (let i = 0; i < NP; i++) {
        const x = pivX[i] + Math.sin(th[i]) * L[i];
        const y = pivY + Math.cos(th[i]) * L[i];
        if (i === 0) ctx.moveTo(x, y);
        else ctx.lineTo(x, y);
    }
    ctx.stroke();

    ctx.save();
    ctx.font = '12px monospace';
    ctx.fillStyle = PAL.hud;
    ctx.globalAlpha = 0.85;
    const t = time % PERIOD;
    ctx.fillText('pendulum wave · ' + t.toFixed(1) + 's / ' + PERIOD + 's · SPACE pause · R restart', 14, h - 14);
    ctx.restore();

    requestAnimationFrame(frame);
}

// --------------------------------------------------------------- events ---

canvas.addEventListener('keydown', (e) => {
    const k = (e.key || '').toLowerCase();
    if (k === ' ') paused = !paused;
    else if (k === 'r') restart();
});

// ---------------------------------------------------------------- start ---

layout(canvas.width, canvas.height);
restart();
// start mid-wave so the first frames are already interesting
for (let pass = 0; pass < 2; pass++) {
    for (let s = 0; s < 8 * 240; s++) substep(H);
}
requestAnimationFrame(frame);