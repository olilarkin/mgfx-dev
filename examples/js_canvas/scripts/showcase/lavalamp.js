// Lava Lamp — slow, blobby metaball-style lamps drifting and merging in a
// warm tank. Blobs are drawn as layered radial gradients with additive
// blending so overlaps glow and read as one body.
//
// Controls:
//   Mouse move  — the nearest lamp is drawn toward the cursor
//   Click       — throw a new lamp in at the cursor
//   (the tank churns on its own)

const TAU = Math.PI * 2;

const BG_TOP = '#1a0b2e';
const BG_BOT = '#2d132f';
const LAMP_COLORS = [
    [255, 94, 98],
    [255, 170, 60],
    [255, 94, 200],
    [120, 220, 255],
];

let time = 0;
let last = performance.now() / 1000;
let lamps = [];
let mouseX = -1, mouseY = -1;

function makeLamp(x, y, ci) {
    return {
        x, y,
        r: 26 + Math.random() * 40,
        ci: ci !== undefined ? ci : (Math.random() * LAMP_COLORS.length) | 0,
        vx: 0, vy: 0,
        ph: Math.random() * TAU,
        sp: 0.25 + Math.random() * 0.45,
    };
}

function seed(w, h) {
    lamps = [];
    for (let i = 0; i < 7; i++) {
        lamps.push(makeLamp(Math.random() * w, Math.random() * h));
    }
}

function draw() {
    const w = canvas.width, h = canvas.height;
    const now = performance.now() / 1000;
    let dt = now - last;
    last = now;
    if (dt < 0) dt = 0;
    if (dt > 0.05) dt = 0.05;
    time += dt;

    if (lamps.length === 0) seed(w, h);

    // --- physics: lazy convection + wander + mouse attraction ----------
    for (const L of lamps) {
        // vertical convection: heat near the bottom, cool at the top
        const heat = 1 - L.y / Math.max(1, h);
        L.vy += (0.5 - heat) * 22 * dt;             // rises when hot
        // horizontal wander
        L.vx += Math.sin(time * L.sp + L.ph) * 14 * dt;
        // mouse: nearest lamp follows the cursor
        if (mouseX >= 0) {
            const dx = mouseX - L.x, dy = mouseY - L.y;
            const d = Math.sqrt(dx * dx + dy * dy) + 1;
            if (d < 260) {
                L.vx += (dx / d) * 60 * dt;
                L.vy += (dy / d) * 60 * dt;
            }
        }
        // damping
        L.vx *= Math.pow(0.4, dt);
        L.vy *= Math.pow(0.4, dt);
        L.x += L.vx * dt * 30;
        L.y += L.vy * dt * 30;

        // soft walls
        const m = L.r;
        if (L.x < m) { L.x = m; L.vx = Math.abs(L.vx) * 0.5; }
        if (L.x > w - m) { L.x = w - m; L.vx = -Math.abs(L.vx) * 0.5; }
        if (L.y < m) { L.y = m; L.vy = Math.abs(L.vy) * 0.5; }
        if (L.y > h - m) { L.y = h - m; L.vy = -Math.abs(L.vy) * 0.5; }
    }

    // --- render ---------------------------------------------------------
    const bg = ctx.createLinearGradient(0, 0, 0, h);
    bg.addColorStop(0, BG_TOP);
    bg.addColorStop(1, BG_BOT);
    ctx.fillStyle = bg;
    ctx.fillRect(0, 0, w, h);

    ctx.globalCompositeOperation = 'lighter';
    for (const L of lamps) {
        const [r, g, b] = LAMP_COLORS[L.ci];
        const breathe = 1 + Math.sin(time * L.sp * 2 + L.ph) * 0.12;
        const R = L.r * breathe * 2.2;

        // outer glow
        const glow = ctx.createRadialGradient(L.x, L.y, R * 0.1, L.x, L.y, R);
        glow.addColorStop(0, 'rgba(' + r + ',' + g + ',' + b + ',0.30)');
        glow.addColorStop(1, 'rgba(' + r + ',' + g + ',' + b + ',0)');
        ctx.fillStyle = glow;
        ctx.beginPath();
        ctx.arc(L.x, L.y, R, 0, TAU);
        ctx.fill();

        // body
        const body = ctx.createRadialGradient(L.x, L.y - L.r * 0.25, L.r * 0.1, L.x, L.y, L.r * breathe);
        body.addColorStop(0, 'rgba(' + Math.min(255, r + 60) + ',' + Math.min(255, g + 60) + ',' + Math.min(255, b + 60) + ',0.85)');
        body.addColorStop(0.75, 'rgba(' + r + ',' + g + ',' + b + ',0.55)');
        body.addColorStop(1, 'rgba(' + r + ',' + g + ',' + b + ',0)');
        ctx.fillStyle = body;
        ctx.beginPath();
        ctx.arc(L.x, L.y, L.r * breathe, 0, TAU);
        ctx.fill();
    }
    ctx.globalCompositeOperation = 'source-over';

    drawHud(w, h);
    requestAnimationFrame(draw);
}

function drawHud(w, h) {
    ctx.save();
    ctx.font = '12px monospace';
    ctx.fillStyle = 'rgba(255,255,255,0.55)';
    ctx.fillText('LAVA LAMP — move the mouse to lure lamps · click adds one', 14, h - 14);
    ctx.restore();
}

canvas.addEventListener('mousemove', (e) => {
    mouseX = e.clientX;
    mouseY = e.clientY;
});
canvas.addEventListener('blur', () => { mouseX = -1; mouseY = -1; });
canvas.addEventListener('click', (e) => {
    if (lamps.length >= 14) lamps.shift();
    lamps.push(makeLamp(e.clientX, e.clientY));
});

console.log('lavalamp — Lava Lamp');
requestAnimationFrame(draw);