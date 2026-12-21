// POLAR PULSE — a circular spectrum analyser: synthetic frequency bins
// (layered sines + a moving "bass" pulse) drawn as neon bars radiating
// from a central disc, mirrored top/bottom for symmetry. A rotating
// scan sweep adds a radar-like accent and the whole ring slowly turns.
// Controls: none needed; the analyser animates on its own.

// ---------------------------------------------------------------- palette ---
const PAL = {
    bg: '#0d0221',
    disc: '#1a0b38',
    discEdge: '#b967ff',
    scan: 'rgba(255, 42, 109, 0.5)',
    text: 'rgba(209, 247, 255, 0.6)',
};
// Colour ramp from cyan (low bins) through purple to pink/yellow (high).
const RAMP = [
    [1, 205, 254],
    [185, 103, 255],
    [255, 42, 109],
    [255, 211, 25],
];

function rampColor(t) {
    const f = Math.max(0, Math.min(0.999, t)) * (RAMP.length - 1);
    const i = Math.floor(f);
    const k = f - i;
    const a = RAMP[i];
    const b = RAMP[i + 1];
    const r = Math.round(a[0] + (b[0] - a[0]) * k);
    const g = Math.round(a[1] + (b[1] - a[1]) * k);
    const bl = Math.round(a[2] + (b[2] - a[2]) * k);
    return 'rgb(' + r + ',' + g + ',' + bl + ')';
}

// ------------------------------------------------------------------ setup ---
let time = 0;
let last = performance.now() / 1000;

const N_BINS = 72;             // bars around the circle
const bins = new Float32Array(N_BINS);   // smoothed levels 0..1

// Synthetic spectrum for bin i at time t (0..1): bass-heavy low bins,
// fluttering highs, plus a travelling wave that sweeps across the ring.
function spectrum(i, t) {
    const f = i / N_BINS;
    const bass = Math.pow(Math.max(0, Math.sin(t * 3.4)), 5) * Math.exp(-f * 6);
    const mid = 0.45 * (0.5 + 0.5 * Math.sin(t * 1.3 + f * 9)) * Math.exp(-Math.pow((f - 0.35) * 3, 2));
    const treble = 0.30 * (0.5 + 0.5 * Math.sin(t * 4.7 + f * 23)) * Math.exp(-Math.pow((f - 0.75) * 2.6, 2));
    const wave = 0.22 * (0.5 + 0.5 * Math.sin(f * 14 - t * 2.6));
    return Math.min(1, 0.08 + bass + mid + treble + wave);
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
    const R0 = Math.min(w, h) * 0.16;          // inner disc radius
    const RMAX = Math.min(w, h) * 0.44;        // longest bar reach

    ctx.fillStyle = PAL.bg;
    ctx.fillRect(0, 0, w, h);

    // Smooth bins toward the target (fast attack, slow release).
    for (let i = 0; i < N_BINS; i++) {
        const target = spectrum(i, time);
        const k = target > bins[i] ? 1 - Math.exp(-dt * 22) : 1 - Math.exp(-dt * 6);
        bins[i] += (target - bins[i]) * k;
    }

    const rot = time * 0.12;                   // slow whole-ring rotation
    const scanA = (time * 1.1) % (Math.PI * 2);

    // Scan sweep (behind the bars).
    ctx.strokeStyle = PAL.scan;
    ctx.lineWidth = 2;
    ctx.beginPath();
    ctx.moveTo(cx + Math.cos(scanA) * R0, cy + Math.sin(scanA) * R0);
    ctx.lineTo(cx + Math.cos(scanA) * RMAX, cy + Math.sin(scanA) * RMAX);
    ctx.stroke();

    // Bars: each bin drawn twice — mirrored across the horizontal axis —
    // so the ring reads as a symmetric analyser.
    ctx.lineCap = 'round';
    for (let i = 0; i < N_BINS; i++) {
        const a = rot + (i / N_BINS) * Math.PI * 2;
        const v = bins[i];
        const len = v * (RMAX - R0);
        const x1 = cx + Math.cos(a) * R0;
        const y1 = cy + Math.sin(a) * R0;
        const x2 = cx + Math.cos(a) * (R0 + len);
        const y2 = cy + Math.sin(a) * (R0 + len);
        ctx.strokeStyle = rampColor(i / N_BINS);
        ctx.lineWidth = Math.max(2, ((Math.PI * 2 * R0) / N_BINS) * 0.55);

        ctx.beginPath();
        ctx.moveTo(x1, y1);
        ctx.lineTo(x2, y2);
        ctx.stroke();

        // Mirrored copy (reflected across the vertical axis for a kaleido feel).
        const a2 = -a;
        ctx.globalAlpha = 0.55;
        ctx.beginPath();
        ctx.moveTo(cx + Math.cos(a2) * R0, cy + Math.sin(a2) * R0);
        ctx.lineTo(cx + Math.cos(a2) * (R0 + len), cy + Math.sin(a2) * (R0 + len));
        ctx.stroke();
        ctx.globalAlpha = 1;
    }

    // Central disc with edge glow and a pulsing core.
    const pulse = 0.5 + 0.5 * Math.sin(time * 3.4);
    const dg = ctx.createRadialGradient(cx, cy, 0, cx, cy, R0);
    dg.addColorStop(0, '#2a1052');
    dg.addColorStop(1, PAL.disc);
    ctx.fillStyle = dg;
    ctx.beginPath();
    ctx.arc(cx, cy, R0, 0, Math.PI * 2);
    ctx.fill();
    ctx.strokeStyle = PAL.discEdge;
    ctx.lineWidth = 1.5 + pulse;
    ctx.globalAlpha = 0.5 + 0.5 * pulse;
    ctx.stroke();
    ctx.globalAlpha = 1;
    ctx.fillStyle = '#ff2a6d';
    ctx.beginPath();
    ctx.arc(cx, cy, R0 * 0.18 * (0.7 + 0.6 * pulse), 0, Math.PI * 2);
    ctx.fill();

    ctx.font = '12px monospace';
    ctx.fillStyle = PAL.text;
    ctx.textAlign = 'left';
    ctx.fillText('POLAR PULSE — ' + N_BINS + '-bin radial spectrum', 14, 22);

    requestAnimationFrame(draw);
}

console.log('polar_pulse — Polar Pulse');
requestAnimationFrame(draw);