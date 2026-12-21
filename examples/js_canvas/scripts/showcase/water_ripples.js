// Water Ripples — a ring-based ripple pool on a dark pond. Rain drops fall
// on their own; every drop spawns expanding, interfering rings drawn with
// additive blending, so overlapping wavefronts brighten like real water.
//
// Controls:
//   Mouse move  — paddle: moving the cursor drags ripple wakes
//   Click       — big splash at the cursor
//   (rain falls automatically from frame one)

const TAU = Math.PI * 2;
const BG = '#04070d';
const MAX_RINGS = 420;

const rings = [];    // {x, y, r, life, hue}
let rainTimer = 0;
let time = 0;
let warmed = false;
let last = performance.now() / 1000;
let lastPX = -1, lastPY = -1;

function splash(x, y, strength) {
    rings.push({ x, y, r: 2, life: 1, hue: 195 + Math.random() * 30, s: strength });
    if (rings.length > MAX_RINGS) rings.shift();
}

function draw() {
    const w = canvas.width, h = canvas.height;
    const now = performance.now() / 1000;
    let dt = now - last;
    last = now;
    if (dt < 0) dt = 0;
    if (dt > 0.05) dt = 0.05;
    time += dt;

    // ambient rain
    rainTimer -= dt;
    if (rainTimer <= 0) {
        rainTimer = 0.10 + Math.random() * 0.16;
        splash(Math.random() * w, Math.random() * h, 0.7 + Math.random() * 0.5);
    }

    // paddle wake
    if (lastPX >= 0) {
        const dx = lastPX - mouseXLast, dy = lastPY - mouseYLast;
        const sp = Math.sqrt(dx * dx + dy * dy);
        if (sp > 6) {
            const n = Math.min(3, (sp / 18) | 0);
            for (let i = 0; i < n; i++) {
                splash(lastPX - dx * (i / n), lastPY - dy * (i / n), 0.5 + Math.min(1, sp / 60));
            }
        }
    }

    // background
    ctx.fillStyle = BG;
    ctx.fillRect(0, 0, w, h);

    // pre-warm: seed the pond with rings already expanding, so frame one
    // shows a living surface instead of a bare background
    if (!warmed) {
        warmed = true;
        for (let i = 0; i < 70; i++) {
            const age = Math.random() * 1.6;
            rings.push({
                x: Math.random() * w, y: Math.random() * h,
                r: 2 + age * 130 * 0.8,
                life: 1 - age * 0.55,
                hue: 195 + Math.random() * 30,
                s: 0.7 + Math.random() * 0.5,
            });
        }
    }

    // rings, additive
    ctx.globalCompositeOperation = 'lighter';
    for (let i = rings.length - 1; i >= 0; i--) {
        const ring = rings[i];
        ring.r += dt * 130 * ring.s;
        ring.life -= dt * 0.55;
        if (ring.life <= 0 || ring.r > Math.max(w, h)) {
            rings.splice(i, 1);
            continue;
        }
        const alpha = ring.life * 0.5;
        ctx.strokeStyle = 'hsla(' + ring.hue + ', 90%, 60%, ' + alpha.toFixed(3) + ')';
        ctx.lineWidth = 1.5 + ring.life * 2;
        ctx.beginPath();
        ctx.arc(ring.x, ring.y, ring.r, 0, TAU);
        ctx.stroke();

        // inner echo ring
        if (ring.r > 26) {
            ctx.strokeStyle = 'hsla(' + (ring.hue + 20) + ', 90%, 70%, ' + (alpha * 0.4).toFixed(3) + ')';
            ctx.lineWidth = 1;
            ctx.beginPath();
            ctx.arc(ring.x, ring.y, ring.r * 0.62, 0, TAU);
            ctx.stroke();
        }
    }
    ctx.globalCompositeOperation = 'source-over';

    drawHud(w, h);
    requestAnimationFrame(draw);
}

let mouseXLast = -1, mouseYLast = -1;

function drawHud(w, h) {
    ctx.save();
    ctx.font = '12px monospace';
    ctx.fillStyle = 'rgba(180,220,255,0.55)';
    ctx.fillText('WATER RIPPLES — move to paddle · click for a splash', 14, h - 14);
    ctx.restore();
}

canvas.addEventListener('mousemove', (e) => {
    lastPX = mouseXLast; lastPY = mouseYLast;
    mouseXLast = e.clientX; mouseYLast = e.clientY;
});
canvas.addEventListener('mousedown', (e) => {
    splash(e.clientX, e.clientY, 2.2);
});
canvas.addEventListener('blur', () => { lastPX = -1; });

console.log('water_ripples — Water Ripples');
requestAnimationFrame(draw);