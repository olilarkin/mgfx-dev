// Harmonograph — classic damped-pendulum drawing machine. Three coupled
// oscillators trace a slowly decaying curve that the machine keeps redrawing.
//
// Controls:
//   Click        — new random pendulum settings (eases into the new curve)
//   Mouse move   — nudges damping (left = fast decay, right = long trails)
//   (self-draws from the very first frame)

const TAU = Math.PI * 2;
const MAX_POINTS = 4200;      // polyline budget (< 5000 path ops)
const PTS_PER_FRAME = 14;

const BG = '#0d0b14';
const LINE = '#7dd3fc';
const GLOW = '#f472b6';

let time = 0;
let last = performance.now() / 1000;

// pendulum state: two frequencies + phases + damping per axis pair
let cur = null, target = null;
let warmed = false;
const pts = [];               // {x, y}

function randomParams() {
    return {
        f1: 1 + Math.floor(Math.random() * 3) + Math.random() * 0.01,
        f2: 2 + Math.floor(Math.random() * 3) + Math.random() * 0.01,
        f3: 1 + Math.floor(Math.random() * 2) + Math.random() * 0.01,
        f4: 2 + Math.floor(Math.random() * 2) + Math.random() * 0.01,
        p1: Math.random() * TAU,
        p2: Math.random() * TAU,
        p3: Math.random() * TAU,
        p4: Math.random() * TAU,
        d1: 0.0016 + Math.random() * 0.002,
        d2: 0.0016 + Math.random() * 0.002,
        d3: 0.0012 + Math.random() * 0.0015,
        d4: 0.0012 + Math.random() * 0.0015,
        t: 0,
    };
}

function step(p) {
    // one harmonograph sample at machine-time p.t
    const x = Math.sin(p.f1 * p.t + p.p1) * Math.exp(-p.d1 * p.t)
            + Math.sin(p.f2 * p.t + p.p2) * Math.exp(-p.d2 * p.t);
    const y = Math.sin(p.f3 * p.t + p.p3) * Math.exp(-p.d3 * p.t)
            + Math.sin(p.f4 * p.t + p.p4) * Math.exp(-p.d4 * p.t);
    p.t += 0.02;
    return { x, y, t: p.t };
}

function draw() {
    const w = canvas.width, h = canvas.height;
    const now = performance.now() / 1000;
    let dt = now - last;
    last = now;
    if (dt < 0) dt = 0;
    if (dt > 0.05) dt = 0.05;
    time += dt;

    if (!cur) { cur = randomParams(); target = cur; }

    // ease current params toward target (after a click)
    for (const k in target) {
        if (k === 't') continue;
        cur[k] += (target[k] - cur[k]) * Math.min(1, dt * 2.5);
    }

    // mouse X biases damping: left = strong damping, right = weak
    const dampScale = 0.35 + (mouseX / Math.max(1, w)) * 1.6;

    // pre-warm: fill the curve once at startup so frame 1 already shows art
    if (!warmed) {
        warmed = true;
        const s0 = Math.min(w, h) * 0.36;
        for (let i = 0; i < MAX_POINTS; i++) {
            const s = step({ ...cur, t: cur.t, d1: cur.d1 * dampScale, d2: cur.d2 * dampScale,
                             d3: cur.d3 * dampScale, d4: cur.d4 * dampScale });
            cur.t = s.t;
            pts.push({ x: w / 2 + s.x * s0 * 0.5, y: h / 2 + s.y * s0 * 0.5 });
        }
    }

    // advance the machine, append points
    const scale = Math.min(w, h) * 0.36;
    for (let i = 0; i < PTS_PER_FRAME; i++) {
        const s = step({ ...cur, t: cur.t, d1: cur.d1 * dampScale, d2: cur.d2 * dampScale,
                         d3: cur.d3 * dampScale, d4: cur.d4 * dampScale });
        cur.t = s.t;
        pts.push({ x: w / 2 + s.x * scale * 0.5, y: h / 2 + s.y * scale * 0.5 });
    }
    while (pts.length > MAX_POINTS) pts.shift();

    // --- render ---
    ctx.fillStyle = BG;
    ctx.fillRect(0, 0, w, h);

    if (pts.length > 1) {
        // glow pass
        ctx.globalAlpha = 0.25;
        ctx.strokeStyle = GLOW;
        ctx.lineWidth = 4;
        strokePts(pts);
        // main pass
        ctx.globalAlpha = 1;
        ctx.strokeStyle = LINE;
        ctx.lineWidth = 1.1;
        strokePts(pts);
    }

    drawHud(w, h);
    requestAnimationFrame(draw);
}

function strokePts(pts) {
    ctx.beginPath();
    ctx.moveTo(pts[0].x, pts[0].y);
    for (let i = 1; i < pts.length; i++) ctx.lineTo(pts[i].x, pts[i].y);
    ctx.stroke();
}

function drawHud(w, h) {
    ctx.save();
    ctx.font = 'bold 15px sans-serif';
    ctx.fillStyle = 'rgba(255,255,255,0.75)';
    ctx.fillText('HARMONOGRAPH', 16, 28);
    ctx.font = '12px monospace';
    ctx.fillStyle = 'rgba(255,255,255,0.5)';
    ctx.fillText('click: new pendulums · mouse left/right: damping', 16, h - 14);
    ctx.restore();
}

let mouseX = 0;
canvas.addEventListener('mousemove', (e) => { mouseX = e.clientX; });
canvas.addEventListener('click', () => {
    target = randomParams();
    pts.length = 0;
});

console.log('harmonograph — Harmonograph');
requestAnimationFrame(draw);