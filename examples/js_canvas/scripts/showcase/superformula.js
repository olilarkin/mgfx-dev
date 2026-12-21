// Superformula — Gielis superformula shapes: r(θ) = (|cos(mθ/4)|^n2 +
// |sin(mθ/4)|^n3)^(-1/n1). A field of shapes morphs continuously through
// parameter space (petals, stars, squircles), stroked in a palette ramp.
// Fully autonomous, resize-safe.

const TAU = Math.PI * 2;
const BG = '#0c0f14';
const COLS = 6, ROWS = 4;
const STEPS = 96;               // path samples per shape
const MORPH_SPEED = 0.22;

const RAMP = ['#00c2cb', '#4d8bff', '#9d6bff', '#ff5fa2', '#ffb454', '#7ddf64'];

let t = 0;
let last = null;

function superR(theta, m, n1, n2, n3) {
    const a = Math.pow(Math.abs(Math.cos(m * theta / 4)), n2);
    const b = Math.pow(Math.abs(Math.sin(m * theta / 4)), n3);
    return Math.pow(a + b, -1 / n1);
}

function draw() {
    const w = canvas.width, h = canvas.height;
    const now = performance.now() / 1000;
    if (last === null) last = now;
    let dt = now - last;
    last = now;
    if (dt < 0) dt = 0;
    if (dt > 0.05) dt = 0.05;
    t += dt;

    ctx.fillStyle = BG;
    ctx.fillRect(0, 0, w, h);

    const cw = w / COLS, ch = h / ROWS;
    const base = Math.min(cw, ch) * 0.36;

    ctx.lineWidth = 1.6;
    ctx.lineJoin = 'round';

    for (let gy = 0; gy < ROWS; gy++) {
        for (let gx = 0; gx < COLS; gx++) {
            const idx = gy * COLS + gx;
            const phase = idx * 0.7;

            // Parameters drift through shape space
            const m = 3 + 5 * (0.5 + 0.5 * Math.sin(t * MORPH_SPEED + phase));
            const n1 = 0.18 + 0.5 * (0.5 + 0.5 * Math.sin(t * MORPH_SPEED * 0.8 + phase * 1.3));
            const n2 = 0.6 + 1.6 * (0.5 + 0.5 * Math.sin(t * MORPH_SPEED * 0.6 + phase * 0.7 + 2));
            const n3 = 0.6 + 1.6 * (0.5 + 0.5 * Math.sin(t * MORPH_SPEED * 0.7 + phase * 1.1 + 4));
            const spin = t * 0.3 + phase;

            const cx = (gx + 0.5) * cw;
            const cy = (gy + 0.5) * ch;

            ctx.strokeStyle = RAMP[idx % RAMP.length];
            ctx.beginPath();
            for (let i = 0; i <= STEPS; i++) {
                const th = (i / STEPS) * TAU;
                const r = superR(th, m, n1, n2, n3) * base;
                const x = cx + Math.cos(th + spin) * r;
                const y = cy + Math.sin(th + spin) * r;
                if (i === 0) ctx.moveTo(x, y);
                else ctx.lineTo(x, y);
            }
            ctx.closePath();
            ctx.stroke();

            // Soft inner glow fill
            ctx.globalAlpha = 0.10;
            ctx.fillStyle = RAMP[idx % RAMP.length];
            ctx.fill();
            ctx.globalAlpha = 1;
        }
    }

    ctx.globalAlpha = 0.75;
    ctx.fillStyle = '#cfd8ff';
    ctx.font = '13px monospace';
    ctx.fillText('superformula — ' + (COLS * ROWS) + ' shapes morphing', 14, h - 14);
    ctx.globalAlpha = 1;

    requestAnimationFrame(draw);
}

console.log('superformula — Gielis shape morphs');
requestAnimationFrame(draw);