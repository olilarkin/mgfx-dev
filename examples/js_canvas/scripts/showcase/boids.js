// Boids — a classic flocking simulation. Separation, alignment and
// cohesion steer the flock; the cursor acts as a predator they flee from.
// Boids are drawn as oriented triangles with fading trails.
//
// Controls:
//   Mouse move  — the flock avoids the cursor
//   Click       — scatter: repel hard for a moment
//   (the flock flies on its own)

const TAU = Math.PI * 2;
const N = 160;
const BG = '#0a0f14';
const COLORS = ['#4ecdc4', '#ffe66d', '#ff6b6b', '#a78bfa'];

const PERCEPT = 62;          // neighbour radius
const SEP_DIST = 24;         // separation radius
const MAX_SPD = 150;
const MAX_FRC = 260;

let time = 0;
let last = performance.now() / 1000;
let scatter = 0;             // seconds of hard-scatter left
let firstFrame = true;
let mouseX = -1e4, mouseY = -1e4;

const birds = [];            // {x, y, vx, vy, ci, hist}

function init(w, h) {
    birds.length = 0;
    for (let i = 0; i < N; i++) {
        const a = Math.random() * TAU;
        birds.push({
            x: Math.random() * w,
            y: Math.random() * h,
            vx: Math.cos(a) * 80,
            vy: Math.sin(a) * 80,
            ci: (Math.random() * COLORS.length) | 0,
            hist: [],            // flat [x0, y0, x1, y1, ...] tail history
        });
    }
}

function limit(vx, vy, max) {
    const m = Math.sqrt(vx * vx + vy * vy);
    if (m > max && m > 0) {
        return [vx / m * max, vy / m * max];
    }
    return [vx, vy];
}

function draw() {
    const w = canvas.width, h = canvas.height;
    const now = performance.now() / 1000;
    let dt = now - last;
    last = now;
    if (dt < 0) dt = 0;
    if (dt > 0.05) dt = 0.05;
    time += dt;
    scatter = Math.max(0, scatter - dt);

    if (birds.length === 0) init(w, h);

    // --- flocking (O(n²) with n=160 is fine: 25.6k neighbour checks) ----
    for (const b of birds) {
        let sx = 0, sy = 0;        // separation
        let ax = 0, ay = 0;        // alignment
        let cx = 0, cy = 0;        // cohesion
        let n = 0;

        for (const o of birds) {
            if (o === b) continue;
            const dx = o.x - b.x, dy = o.y - b.y;
            const d2 = dx * dx + dy * dy;
            if (d2 > PERCEPT * PERCEPT) continue;
            n++;
            ax += o.vx; ay += o.vy;
            cx += o.x; cy += o.y;
            if (d2 < SEP_DIST * SEP_DIST && d2 > 0.01) {
                const d = Math.sqrt(d2);
                sx -= dx / d * (1 - d / SEP_DIST);
                sy -= dy / d * (1 - d / SEP_DIST);
            }
        }

        let fx = 0, fy = 0;
        if (n > 0) {
            // alignment: steer toward average heading
            let [avx, avy] = limit(ax / n, ay / n, MAX_SPD);
            fx += (avx - b.vx) * 0.9;
            fy += (avy - b.vy) * 0.9;
            // cohesion: steer toward centre of neighbours
            let [cvx, cvy] = limit(cx / n - b.x, cy / n - b.y, MAX_SPD);
            fx += (cvx - b.vx) * 0.55;
            fy += (cvy - b.vy) * 0.55;
        }
        // separation
        fx += sx * MAX_FRC * 1.6;
        fy += sy * MAX_FRC * 1.6;

        // cursor as predator
        const pdx = b.x - mouseX, pdy = b.y - mouseY;
        const pd2 = pdx * pdx + pdy * pdy;
        const predR = scatter > 0 ? 320 : 150;
        if (pd2 < predR * predR && pd2 > 1) {
            const pd = Math.sqrt(pd2);
            const f = (1 - pd / predR) * (scatter > 0 ? 900 : 320);
            fx += pdx / pd * f;
            fy += pdy / pd * f;
        }

        // clamp and integrate
        [fx, fy] = limit(fx, fy, MAX_FRC * 3);
        b.vx += fx * dt;
        b.vy += fy * dt;
        [b.vx, b.vy] = limit(b.vx, b.vy, MAX_SPD);
        // keep them moving
        const sp = Math.sqrt(b.vx * b.vx + b.vy * b.vy);
        if (sp < 40 && sp > 0) { b.vx = b.vx / sp * 40; b.vy = b.vy / sp * 40; }

        b.hist.push(b.x, b.y);
        while (b.hist.length > 16) b.hist.splice(0, 2);   // 8-point tail
        b.x += b.vx * dt;
        b.y += b.vy * dt;

        // wrap around edges (also break the tail so it doesn't streak)
        let wrapped = false;
        if (b.x < -12) { b.x = w + 12; wrapped = true; }
        if (b.x > w + 12) { b.x = -12; wrapped = true; }
        if (b.y < -12) { b.y = h + 12; wrapped = true; }
        if (b.y > h + 12) { b.y = -12; wrapped = true; }
        if (wrapped) b.hist.length = 0;
    }

    // --- render ---------------------------------------------------------
    // The runtime clears the canvas every frame, so trails come from the
    // per-bird history buffer drawn here on an opaque background.
    ctx.fillStyle = BG;
    ctx.fillRect(0, 0, w, h);

    for (const b of birds) {
        const ang = Math.atan2(b.vy, b.vx);
        const col = COLORS[b.ci];

        // tail polyline from history
        if (b.hist.length >= 4) {
            ctx.strokeStyle = col;
            ctx.globalAlpha = 0.45;
            ctx.lineWidth = 1.4;
            ctx.beginPath();
            ctx.moveTo(b.hist[0], b.hist[1]);
            for (let k = 2; k < b.hist.length; k += 2) ctx.lineTo(b.hist[k], b.hist[k + 1]);
            ctx.stroke();
            ctx.globalAlpha = 1;
        }

        // body: oriented triangle
        ctx.save();
        ctx.translate(b.x, b.y);
        ctx.rotate(ang);
        ctx.fillStyle = col;
        ctx.beginPath();
        ctx.moveTo(7, 0);
        ctx.lineTo(-5, 4);
        ctx.lineTo(-3, 0);
        ctx.lineTo(-5, -4);
        ctx.closePath();
        ctx.fill();
        ctx.restore();
    }

    drawHud(w, h);
    requestAnimationFrame(draw);
}

function drawHud(w, h) {
    ctx.save();
    ctx.font = '12px monospace';
    ctx.fillStyle = 'rgba(255,255,255,0.55)';
    ctx.fillText('BOIDS — cursor scatters the flock · click for a hard scatter', 14, h - 14);
    ctx.restore();
}

canvas.addEventListener('mousemove', (e) => {
    mouseX = e.clientX;
    mouseY = e.clientY;
});
canvas.addEventListener('blur', () => { mouseX = -1e4; mouseY = -1e4; });
canvas.addEventListener('click', () => {
    scatter = 0.8;
});

console.log('boids — Boids');
requestAnimationFrame(draw);