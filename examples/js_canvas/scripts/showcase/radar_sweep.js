// RADAR SWEEP — a top-down surveillance radar: range rings, a rotating
// beam with a phosphor afterglow wedge, and synthetic contacts that
// flare up as the beam passes and slowly decay. Blips drift between
// sweeps like moving traffic.
// Controls: none needed; the scope animates on its own.

// ---------------------------------------------------------------- palette ---
const PAL = {
    bg: '#0d0221',
    scope: '#08131f',
    ring: 'rgba(1, 205, 254, 0.28)',
    ringDim: 'rgba(1, 205, 254, 0.12)',
    cross: 'rgba(1, 205, 254, 0.16)',
    beam: '#01cdfe',
    afterglow: 'rgba(1, 205, 254,',     // + alpha + ')'
    blip: '#ff2a6d',
    blipHot: '#ffd319',
    text: 'rgba(209, 247, 255, 0.65)',
};

// ------------------------------------------------------------------ setup ---
let time = 0;
let last = performance.now() / 1000;

const SWEEP_PERIOD = 5.0;      // seconds per revolution
const N_BLIPS = 14;

function mulberry32(seed) {
    let a = seed >>> 0;
    return function () {
        a |= 0; a = (a + 0x6D2B79F5) | 0;
        let t = Math.imul(a ^ (a >>> 15), 1 | a);
        t = (t + Math.imul(t ^ (t >>> 7), 61 | t)) ^ t;
        return ((t ^ (t >>> 14)) >>> 0) / 4294967296;
    };
}
const rng = mulberry32(9001);

const blips = [];
for (let i = 0; i < N_BLIPS; i++) {
    blips.push({
        r: 0.15 + rng() * 0.8,               // 0..1 of scope radius
        a0: rng() * Math.PI * 2,             // base angle
        drift: (rng() - 0.5) * 0.12,         // angular drift rad/s
        wob: 0.02 + rng() * 0.05,            // radial wobble amplitude
        wph: rng() * 6.28,
        heat: 0,                             // 0..1 flare from last pass
        id: 'C' + (100 + i),
    });
}

// Angular distance from the sweep line (both in 0..2PI).
function sweepDelta(a, sweep) {
    let d = sweep - a;
    d = ((d % (Math.PI * 2)) + Math.PI * 2) % (Math.PI * 2);
    return d;   // 0 = just swept, grows to 2PI until next pass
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
    const R = Math.min(w, h) * 0.42;

    ctx.fillStyle = PAL.bg;
    ctx.fillRect(0, 0, w, h);

    // Scope disc.
    ctx.fillStyle = PAL.scope;
    ctx.beginPath();
    ctx.arc(cx, cy, R, 0, Math.PI * 2);
    ctx.fill();

    // Range rings + cross hairs.
    ctx.lineWidth = 1;
    for (let i = 1; i <= 4; i++) {
        ctx.strokeStyle = i === 4 ? PAL.ring : PAL.ringDim;
        ctx.beginPath();
        ctx.arc(cx, cy, (R * i) / 4, 0, Math.PI * 2);
        ctx.stroke();
    }
    ctx.strokeStyle = PAL.cross;
    ctx.beginPath();
    ctx.moveTo(cx - R, cy); ctx.lineTo(cx + R, cy);
    ctx.moveTo(cx, cy - R); ctx.lineTo(cx, cy + R);
    ctx.stroke();

    // Sweep angle.
    const sweep = ((time / SWEEP_PERIOD) % 1) * Math.PI * 2;

    // Afterglow: wedge behind the beam, drawn as thin slices so alpha
    // steps down smoothly with age.
    const SLICES = 26;
    for (let s = 0; s < SLICES; s++) {
        const a0 = sweep - ((s + 1) * Math.PI * 2) / (SLICES * 3);
        const a1 = sweep - (s * Math.PI * 2) / (SLICES * 3);
        const alpha = 0.16 * (1 - s / SLICES);
        ctx.fillStyle = PAL.afterglow + alpha.toFixed(3) + ')';
        ctx.beginPath();
        ctx.moveTo(cx, cy);
        ctx.arc(cx, cy, R, a0, a1);
        ctx.closePath();
        ctx.fill();
    }

    // Beam line with glow.
    const bx = cx + Math.cos(sweep) * R;
    const by = cy + Math.sin(sweep) * R;
    ctx.strokeStyle = PAL.beam;
    ctx.globalAlpha = 0.25;
    ctx.lineWidth = 5;
    ctx.beginPath(); ctx.moveTo(cx, cy); ctx.lineTo(bx, by); ctx.stroke();
    ctx.globalAlpha = 1;
    ctx.lineWidth = 1.6;
    ctx.beginPath(); ctx.moveTo(cx, cy); ctx.lineTo(bx, by); ctx.stroke();

    // Blips: flare when the sweep passes (delta near 0), decay after.
    ctx.font = '10px monospace';
    for (const b of blips) {
        const ang = b.a0 + time * b.drift;
        const rr = (b.r + b.wob * Math.sin(time * 0.7 + b.wph)) * R;
        const x = cx + Math.cos(ang) * rr;
        const y = cy + Math.sin(ang) * rr;
        const delta = sweepDelta(ang, sweep);
        if (delta < 0.08) b.heat = 1;                       // beam on top
        b.heat = Math.max(0, b.heat - dt * 0.22);           // phosphor decay

        if (b.heat <= 0.01) continue;
        const hot = b.heat > 0.85;
        ctx.fillStyle = hot ? PAL.blipHot : PAL.blip;
        ctx.globalAlpha = 0.25 + 0.75 * b.heat;
        ctx.beginPath();
        ctx.arc(x, y, hot ? 4 : 2.6, 0, Math.PI * 2);
        ctx.fill();
        // Ring pulse on fresh hits.
        if (hot) {
            ctx.strokeStyle = PAL.blipHot;
            ctx.lineWidth = 1;
            ctx.beginPath();
            ctx.arc(x, y, 6 + (1 - b.heat) * 30, 0, Math.PI * 2);
            ctx.stroke();
        }
        // Label near fresh blips.
        if (b.heat > 0.5) {
            ctx.fillStyle = PAL.text;
            ctx.fillText(b.id, x + 7, y - 5);
        }
    }
    ctx.globalAlpha = 1;

    // Centre pip + caption.
    ctx.fillStyle = PAL.beam;
    ctx.beginPath();
    ctx.arc(cx, cy, 2.5, 0, Math.PI * 2);
    ctx.fill();
    ctx.font = '12px monospace';
    ctx.fillStyle = PAL.text;
    ctx.fillText('RADAR SWEEP — synthetic contacts', 14, 22);

    requestAnimationFrame(draw);
}

console.log('radar_sweep — Radar Sweep');
requestAnimationFrame(draw);