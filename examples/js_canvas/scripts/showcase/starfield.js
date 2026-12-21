// Starfield — a 3D warp starfield. Stars stream past the camera with
// perspective streaks; speed and steering respond to the mouse, and the
// field keeps warping on its own.
//
// Controls:
//   Mouse X/Y   — steer the vanishing point
//   Wheel       — warp speed
//   Click       — hyperspace burst
//   (constant warp from the first frame)

const TAU = Math.PI * 2;
const N = 700;                    // stars (point budget far under 20k)
const BG = '#020208';

const stars = [];                 // {x, y, z} in camera space
let time = 0;
let last = performance.now() / 1000;
let speed = 0.55;                 // base warp speed
let burst = 0;                    // extra speed from clicks, decays
let cx = 0, cy = 0;               // steering target (normalized -1..1)
let scx = 0, scy = 0;             // smoothed steering
let firstFrame = true;

function initStars() {
    stars.length = 0;
    for (let i = 0; i < N; i++) stars.push(resetStar({}, true));
}

function resetStar(s, anywhere) {
    s.x = (Math.random() * 2 - 1) * 1.1;
    s.y = (Math.random() * 2 - 1) * 1.1;
    s.z = anywhere ? 0.12 + Math.random() * 0.88 : 1.0;
    return s;
}

function draw() {
    const w = canvas.width, h = canvas.height;
    const now = performance.now() / 1000;
    let dt = now - last;
    last = now;
    if (dt < 0) dt = 0;
    if (dt > 0.05) dt = 0.05;
    time += dt;

    if (stars.length === 0) initStars();

    burst *= Math.pow(0.12, dt);           // burst decays quickly
    scx += (cx - scx) * Math.min(1, dt * 3);
    scy += (cy - scy) * Math.min(1, dt * 3);

    const v = speed + burst;
    const focal = Math.min(w, h) * 0.6;

    ctx.fillStyle = BG;
    ctx.fillRect(0, 0, w, h);

    ctx.lineCap = 'round';
    for (const s of stars) {
        s.z -= v * dt;
        if (s.z <= 0.02) { resetStar(s, false); continue; }

        // project
        const k = focal / s.z;
        const px = w / 2 + (s.x - scx * 0.6) * k;
        const py = h / 2 + (s.y - scy * 0.6) * k;

        // previous position (slightly further) for the streak
        const z2 = s.z + v * dt * 1.6;
        const k2 = focal / z2;
        const qx = w / 2 + (s.x - scx * 0.6) * k2;
        const qy = h / 2 + (s.y - scy * 0.6) * k2;

        if (px < -50 || px > w + 50 || py < -50 || py > h + 50) continue;

        const depth = 1 - s.z;             // 0 far .. 1 near
        const size = 0.5 + depth * 2.4;
        const alpha = 0.25 + depth * 0.75;
        const hue = 200 + depth * 60;

        ctx.strokeStyle = 'hsla(' + hue + ', 80%, ' + (60 + depth * 30) + '%, ' + alpha.toFixed(3) + ')';
        ctx.lineWidth = size;
        ctx.beginPath();
        ctx.moveTo(qx, qy);
        ctx.lineTo(px, py);
        ctx.stroke();
    }

    drawHud(w, h);
    requestAnimationFrame(draw);
}

function drawHud(w, h) {
    ctx.save();
    ctx.font = '12px monospace';
    ctx.fillStyle = 'rgba(160,200,255,0.55)';
    ctx.fillText('STARFIELD — mouse steers · wheel: warp ×' + speed.toFixed(2) + ' · click: burst', 14, h - 14);
    ctx.restore();
}

canvas.addEventListener('mousemove', (e) => {
    cx = (e.clientX / Math.max(1, canvas.width)) * 2 - 1;
    cy = (e.clientY / Math.max(1, canvas.height)) * 2 - 1;
});
canvas.addEventListener('wheel', (e) => {
    speed = Math.max(0.1, Math.min(3.0, speed + (e.deltaY > 0 ? -0.15 : 0.15)));
});
canvas.addEventListener('click', () => {
    burst = 4.0;
});

console.log('starfield — Starfield');
initStars();
ctx.fillStyle = BG;
ctx.fillRect(0, 0, canvas.width, canvas.height);
requestAnimationFrame(draw);