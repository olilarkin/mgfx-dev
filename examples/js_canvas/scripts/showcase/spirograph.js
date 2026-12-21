// Spirograph — hypotrochoid curves drawn with the classic pen-in-a-gear
// construction: x = (R-r)cos θ + d·cos(((R-r)/r)θ). Several curve presets
// cycle automatically, each traced point-by-point over a couple of seconds
// and then held while it rotates and shimmers. Autonomous, resize-safe.

const TAU = Math.PI * 2;
const BG = '#120f1d';

// Presets: {R, r, d} with R fixed relative to the viewport
const PRESETS = [
    { R: 5, r: 3, d: 5.0 },
    { R: 7, r: 3, d: 5.0 },
    { R: 8, r: 5, d: 3.2 },
    { R: 9, r: 4, d: 6.5 },
    { R: 7, r: 6, d: 3.0 },
];

const HUES = [318, 190, 45, 268, 8];
const TRACE_SECONDS = 2.4;   // time to draw one full curve
const HOLD_SECONDS = 2.2;    // time to admire it
const STEPS = 720;           // path samples per curve

let t = 0;
let last = null;
let presetIdx = 0;
let phaseT = TRACE_SECONDS * 0.55;   // start mid-trace so frame 1 has content

function draw() {
    const w = canvas.width, h = canvas.height;
    const now = performance.now() / 1000;
    if (last === null) last = now;
    let dt = now - last;
    last = now;
    if (dt < 0) dt = 0;
    if (dt > 0.05) dt = 0.05;
    t += dt;
    phaseT += dt;

    const cycle = TRACE_SECONDS + HOLD_SECONDS;
    if (phaseT >= cycle) {
        phaseT -= cycle;
        presetIdx = (presetIdx + 1) % PRESETS.length;
    }

    ctx.fillStyle = BG;
    ctx.fillRect(0, 0, w, h);

    const p = PRESETS[presetIdx];
    // Fit the curve: max reach from centre is (R-r) + d in preset units
    const maxReach = (p.R - p.r) + p.d;
    const scale = Math.min(w, h) * 0.42 / maxReach;
    const R = p.R * scale, r = p.r * scale, d = p.d * scale;
    const cx = w / 2, cy = h / 2;
    const spin = t * 0.25;

    // How much of the curve is traced this frame
    let prog = phaseT / TRACE_SECONDS;
    if (prog > 1) prog = 1;
    const n = Math.max(2, Math.floor(STEPS * prog));

    const hue = HUES[presetIdx];
    const grad = ctx.createLinearGradient(cx - R, cy - R, cx + R, cy + R);
    grad.addColorStop(0, 'hsl(' + hue + ',85%,62%)');
    grad.addColorStop(1, 'hsl(' + ((hue + 60) % 360) + ',85%,58%)');

    const turns = p.r / gcd(p.R, p.r); // full closure takes this many revolutions
    const total = TAU * turns;

    ctx.save();
    ctx.translate(cx, cy);
    ctx.rotate(spin);
    ctx.strokeStyle = grad;
    ctx.lineWidth = 1.6;
    ctx.lineJoin = 'round';

    ctx.beginPath();
    for (let i = 0; i <= n; i++) {
        const th = (i / STEPS) * total;
        const x = (R - r) * Math.cos(th) + d * Math.cos(((R - r) / r) * th);
        const y = (R - r) * Math.sin(th) - d * Math.sin(((R - r) / r) * th);
        if (i === 0) ctx.moveTo(x, y);
        else ctx.lineTo(x, y);
    }
    ctx.stroke();

    // Pen head marker while tracing
    if (prog < 1) {
        const th = (n / STEPS) * total;
        const x = (R - r) * Math.cos(th) + d * Math.cos(((R - r) / r) * th);
        const y = (R - r) * Math.sin(th) - d * Math.sin(((R - r) / r) * th);
        ctx.fillStyle = '#ffffff';
        ctx.beginPath();
        ctx.arc(x, y, 3, 0, TAU);
        ctx.fill();
    }
    ctx.restore();

    ctx.globalAlpha = 0.75;
    ctx.fillStyle = '#cfd8ff';
    ctx.font = '13px monospace';
    ctx.fillText('spirograph — hypotrochoid ' + p.R + '/' + p.r + ' · preset ' + (presetIdx + 1) + '/' + PRESETS.length, 14, h - 14);
    ctx.globalAlpha = 1;

    requestAnimationFrame(draw);
}

function gcd(a, b) {
    a = Math.abs(a); b = Math.abs(b);
    while (b) { const tmp = a % b; a = b; b = tmp; }
    return a || 1;
}

console.log('spirograph — hypotrochoid curves');
requestAnimationFrame(draw);