// Lissajous — interactive Lissajous curve playground. A bright pen traces
// x = A sin(a t + δ), y = B sin(b t) while the ratio (a:b) drifts through
// harmonics; the trail decays like phosphor.
//
// Controls:
//   Mouse X     — frequency ratio a (steers live)
//   Mouse Y     — phase drift speed
//   Click       — cycle integer ratio pairs
//   (curves animate on their own with no input)

const TAU = Math.PI * 2;
const BG = '#05060c';
const RATIOS = [[3, 2], [5, 4], [1, 1], [5, 3], [7, 4], [4, 3], [8, 5], [2, 1], [7, 5], [9, 8]];

let time = 0;
let last = performance.now() / 1000;
let firstFrame = true;
let ratioIdx = 0;
let a = 3, b = 2;
let delta = 0;
let mouseX = -1, mouseY = -1;

const TRAIL = 1400;
const trail = [];   // {x, y}

function draw() {
    const w = canvas.width, h = canvas.height;
    const now = performance.now() / 1000;
    let dt = now - last;
    last = now;
    if (dt < 0) dt = 0;
    if (dt > 0.05) dt = 0.05;
    time += dt;

    // mouse steering (only while the pointer is over the canvas)
    if (mouseX >= 0) {
        a = 1 + (mouseX / Math.max(1, w)) * 9;
        delta += dt * (0.2 + (1 - mouseY / Math.max(1, h)) * 2.2);
    } else {
        // idle: gently drift the phase so the figure breathes
        delta += dt * 0.5;
    }

    const A = w * 0.38, B = h * 0.38;
    const t = time * 1.6;
    const x = w / 2 + A * Math.sin(a * t + delta);
    const y = h / 2 + B * Math.sin(b * t);

    trail.push({ x, y });
    while (trail.length > TRAIL) trail.shift();

    // background (opaque; the trail array carries the phosphor history)
    ctx.fillStyle = BG;
    ctx.fillRect(0, 0, w, h);

    // trail in coloured chunks
    if (trail.length > 1) {
        ctx.lineWidth = 1.7;
        ctx.lineCap = 'round';
        const chunks = 30;
        const chunk = Math.max(1, (trail.length / chunks) | 0);
        for (let c = 0; c < chunks; c++) {
            const i0 = c * chunk;
            const i1 = Math.min(trail.length - 1, i0 + chunk);
            if (i0 >= trail.length - 1) break;
            const fade = 0.1 + 0.9 * (c / chunks);
            ctx.globalAlpha = fade;
            ctx.strokeStyle = 'hsl(' + ((190 + c * 4 + time * 12) % 360) + ', 90%, ' + (45 + fade * 20) + '%)';
            ctx.beginPath();
            ctx.moveTo(trail[i0].x, trail[i0].y);
            for (let i = i0 + 1; i <= i1; i++) ctx.lineTo(trail[i].x, trail[i].y);
            ctx.stroke();
        }
        ctx.globalAlpha = 1;

        // pen head
        ctx.fillStyle = '#ffffff';
        ctx.beginPath();
        ctx.arc(x, y, 3.2, 0, TAU);
        ctx.fill();
    }

    drawHud(w, h);
    requestAnimationFrame(draw);
}

function drawHud(w, h) {
    ctx.save();
    ctx.font = 'bold 15px sans-serif';
    ctx.fillStyle = 'rgba(255,255,255,0.72)';
    ctx.fillText('LISSAJOUS  ' + a.toFixed(2) + ' : ' + b.toFixed(2), 16, 28);
    ctx.font = '12px monospace';
    ctx.fillStyle = 'rgba(255,255,255,0.5)';
    ctx.fillText('mouse X: freq a · mouse Y: phase speed · click: ratio preset', 16, h - 14);
    ctx.restore();
}

canvas.addEventListener('mousemove', (e) => {
    mouseX = e.clientX;
    mouseY = e.clientY;
});
canvas.addEventListener('blur', () => { mouseX = -1; mouseY = -1; });
canvas.addEventListener('click', () => {
    ratioIdx = (ratioIdx + 1) % RATIOS.length;
    a = RATIOS[ratioIdx][0];
    b = RATIOS[ratioIdx][1];
    mouseX = -1;   // hand control back to the presets until the mouse moves
});

console.log('lissajous — Lissajous');
// pre-warm: fill the trail buffer so the figure is complete on frame one
(function () {
    const w = 900, h = 700;
    const A = w * 0.38, B = h * 0.38;
    for (let i = 0; i < TRAIL; i++) {
        const t = i * 0.02;
        trail.push({
            x: w / 2 + A * Math.sin(a * t + delta),
            y: h / 2 + B * Math.sin(b * t),
        });
    }
    time = TRAIL * 0.02;
})();
requestAnimationFrame(draw);