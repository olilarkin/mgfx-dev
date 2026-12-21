// Pendulum Waves — a row of pendulums whose lengths are tuned so the whole
// array cycles through travelling-wave patterns (the classic "Galileo
// pendulums" demonstration).
//
// Controls:
//   Mouse move  — tilt: horizontal position changes the phase offset
//   Click       — re-sync all pendulums to t = 0
//   (the array runs on its own from the first frame)

const TAU = Math.PI * 2;
const N = 16;

const BG = '#0a0a14';
const COL_A = '#ff6b6b';
const COL_B = '#4ecdc4';

let time = 0;                 // pendulum clock (seconds since last sync)
let last = performance.now() / 1000;
let phase = 0;                // mouse-driven phase offset

// base period and length ratio for the classic pattern:
// period of pendulum i grows so pattern repeats every ~60 s
const T0 = 8.0;               // fastest period
const TSPAN = 60.0;           // slowest period

function draw() {
    const w = canvas.width, h = canvas.height;
    const now = performance.now() / 1000;
    let dt = now - last;
    last = now;
    if (dt < 0) dt = 0;
    if (dt > 0.05) dt = 0.05;
    time += dt;

    ctx.fillStyle = BG;
    ctx.fillRect(0, 0, w, h);

    const pivotY = h * 0.14;
    const maxLen = h * 0.62;
    const marginX = w * 0.08;
    const span = w - marginX * 2;

    // support bar
    ctx.fillStyle = '#26263a';
    ctx.fillRect(marginX - 14, pivotY - 6, span + 28, 6);

    for (let i = 0; i < N; i++) {
        const f = i / (N - 1);
        const period = T0 + (TSPAN - T0) * f;
        const len = maxLen * (T0 * T0) / (period * period) * 1.0;
        const px = marginX + f * span;

        // small-angle pendulum: theta = A * cos(2pi t / T + mouse phase)
        const theta = 0.42 * Math.cos(TAU * time / period + phase * (1 + f));

        const bx = px + Math.sin(theta) * len;
        const by = pivotY + Math.cos(theta) * len;

        // rod
        ctx.strokeStyle = 'rgba(255,255,255,0.28)';
        ctx.lineWidth = 1.5;
        ctx.beginPath();
        ctx.moveTo(px, pivotY);
        ctx.lineTo(bx, by);
        ctx.stroke();

        // pivot
        ctx.fillStyle = '#3a3a55';
        ctx.beginPath();
        ctx.arc(px, pivotY, 3, 0, TAU);
        ctx.fill();

        // bob with a glow
        const g = ctx.createRadialGradient(bx, by, 1, bx, by, 16);
        const c = i % 2 === 0 ? COL_A : COL_B;
        g.addColorStop(0, c);
        g.addColorStop(1, 'rgba(0,0,0,0)');
        ctx.fillStyle = g;
        ctx.beginPath();
        ctx.arc(bx, by, 16, 0, TAU);
        ctx.fill();
        ctx.fillStyle = c;
        ctx.beginPath();
        ctx.arc(bx, by, 7, 0, TAU);
        ctx.fill();

        // faint motion trail: previous position ghost
        const thetaPrev = 0.42 * Math.cos(TAU * (time - 0.08) / period + phase * (1 + f));
        const gx = px + Math.sin(thetaPrev) * len;
        const gy = pivotY + Math.cos(thetaPrev) * len;
        ctx.strokeStyle = 'rgba(255,255,255,0.08)';
        ctx.beginPath();
        ctx.moveTo(gx, gy);
        ctx.lineTo(bx, by);
        ctx.stroke();
    }

    // cycle counter shows the pattern period
    const cycle = (time % TSPAN) / TSPAN;
    ctx.fillStyle = 'rgba(255,255,255,0.12)';
    ctx.fillRect(marginX, h - 26, span * cycle, 4);

    drawHud(w, h);
    requestAnimationFrame(draw);
}

function drawHud(w, h) {
    ctx.save();
    ctx.font = '12px monospace';
    ctx.fillStyle = 'rgba(255,255,255,0.55)';
    ctx.fillText('PENDULUM WAVES — mouse shifts phase · click re-syncs all', 14, h - 40);
    ctx.restore();
}

canvas.addEventListener('mousemove', (e) => {
    phase = (e.clientX / Math.max(1, canvas.width)) * TAU * 2;
});
canvas.addEventListener('click', () => {
    time = 0;
});

console.log('pendulum_waves — Pendulum Waves');
requestAnimationFrame(draw);