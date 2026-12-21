// Ripple Tank — the 2D wave equation on a grid, with dropping pebbles,
// two interfering sources and reflective walls.
//
// Physics: a height field u on a cell grid, integrated with the classic
// leapfrog scheme  u' = u + (u'+ laplacian(u) * c) * damp, which is the
// discretised wave equation. Sources pulse automatically so ripples are
// always on screen and interfere; clicks drop a pebble. The field is
// rendered as shaded cells (crest = light, trough = dark).
//
// Controls:
//   click   drop a pebble at the cursor
//   space   pause / resume

console.log('ripple_tank — the wave equation, live');

// ---------------------------------------------------------------- palette ---

const PAL = {
    bg: '#04121e',
    hud: '#6fa8c8',
    // shading: deep trough -> calm -> bright crest
    deep: [6, 40, 70],
    calm: [10, 70, 110],
    crest: [140, 230, 255],
};

const CELL = 6;                  // px per simulation cell
const C = 0.28;                  // wave speed coefficient (stable < 0.5)
const DAMP = 0.996;              // per-step damping

let gw = 0, gh = 0;
let u = null, up = null;         // current / previous height fields
let sources = [];
let time = 0;
let paused = false;
let lastTs = null;
let acc = 0;
const STEP = 1 / 60;             // fixed field step

function resetField() {
    gw = Math.max(8, Math.ceil(canvas.width / CELL));
    gh = Math.max(8, Math.ceil(canvas.height / CELL));
    u = new Float32Array(gw * gh);
    up = new Float32Array(gw * gh);
    sources = [
        { x: 0.28, y: 0.4, period: 1.1, phase: 0 },
        { x: 0.72, y: 0.6, period: 1.1, phase: Math.PI },   // anti-phase: interference
    ];
}

function resizeIfNeeded() {
    const nw = Math.max(8, Math.ceil(canvas.width / CELL));
    const nh = Math.max(8, Math.ceil(canvas.height / CELL));
    if (nw === gw && nh === gh) return;
    const ou = u, opu = up, ogw = gw, ogh = gh;
    resetField();
    if (ou) {
        const cw = Math.min(ogw, gw), ch = Math.min(ogh, gh);
        for (let y = 0; y < ch; y++) {
            for (let x = 0; x < cw; x++) {
                u[y * gw + x] = ou[y * ogw + x];
                up[y * gw + x] = opu[y * ogw + x];
            }
        }
    }
}

function dropPebble(cx, cy, amp) {
    const gx = (cx / CELL) | 0, gy = (cy / CELL) | 0;
    const R = 3;
    for (let y = gy - R; y <= gy + R; y++) {
        for (let x = gx - R; x <= gx + R; x++) {
            if (x < 1 || y < 1 || x >= gw - 1 || y >= gh - 1) continue;
            const d = Math.sqrt((x - gx) * (x - gx) + (y - gy) * (y - gy));
            if (d <= R) u[y * gw + x] += amp * (1 - d / (R + 1));
        }
    }
}

function stepField() {
    // automatic sources: pulse each on its own period
    for (let s = 0; s < sources.length; s++) {
        const src = sources[s];
        const v = Math.sin(time * (Math.PI * 2 / src.period) + src.phase);
        if (v > 0.96) dropPebble(src.x * canvas.width, src.y * canvas.height, 2.6);
    }

    // leapfrog wave step; borders reflect by copying the neighbour
    for (let y = 1; y < gh - 1; y++) {
        const row = y * gw;
        for (let x = 1; x < gw - 1; x++) {
            const i = row + x;
            const lap = u[i - 1] + u[i + 1] + u[i - gw] + u[i + gw] - 4 * u[i];
            up[i] = (u[i] + lap * C) * DAMP;
        }
    }
    // reflective edges
    for (let x = 0; x < gw; x++) {
        up[x] = up[gw + x];
        up[(gh - 1) * gw + x] = up[(gh - 2) * gw + x];
    }
    for (let y = 0; y < gh; y++) {
        up[y * gw] = up[y * gw + 1];
        up[y * gw + gw - 1] = up[y * gw + gw - 2];
    }
    const t = u; u = up; up = t;
}

function stepPhysics(dt) {
    acc += dt;
    let guard = 0;
    while (acc >= STEP && guard < 6) {
        stepField();
        time += STEP;
        acc -= STEP;
        guard++;
    }
    if (guard >= 6) acc = 0;
}

// ---------------------------------------------------------------- frame ---

function frame(ts) {
    if (lastTs === null) lastTs = ts;
    let dt = (ts - lastTs) / 1000;
    lastTs = ts;
    if (dt < 0) dt = 0;
    if (dt > 0.05) dt = 0.05;

    resizeIfNeeded();
    if (!paused) stepPhysics(dt);

    const w = canvas.width, h = canvas.height;
    ctx.fillStyle = PAL.bg;
    ctx.fillRect(0, 0, w, h);

    // shade each cell by its height
    for (let y = 0; y < gh; y++) {
        for (let x = 0; x < gw; x++) {
            const v = u[y * gw + x];
            if (v > -0.02 && v < 0.02) continue;    // calm water: skip
            let t = v * 0.9;
            if (t > 1) t = 1;
            if (t < -1) t = -1;
            let r, g, b;
            if (t >= 0) {
                r = PAL.calm[0] + (PAL.crest[0] - PAL.calm[0]) * t;
                g = PAL.calm[1] + (PAL.crest[1] - PAL.calm[1]) * t;
                b = PAL.calm[2] + (PAL.crest[2] - PAL.calm[2]) * t;
            } else {
                const k = -t;
                r = PAL.calm[0] + (PAL.deep[0] - PAL.calm[0]) * k;
                g = PAL.calm[1] + (PAL.deep[1] - PAL.calm[1]) * k;
                b = PAL.calm[2] + (PAL.deep[2] - PAL.calm[2]) * k;
            }
            ctx.fillStyle = 'rgb(' + (r | 0) + ',' + (g | 0) + ',' + (b | 0) + ')';
            ctx.fillRect(x * CELL, y * CELL, CELL, CELL);
        }
    }

    ctx.save();
    ctx.font = '12px monospace';
    ctx.fillStyle = PAL.hud;
    ctx.globalAlpha = 0.85;
    ctx.fillText('two interfering sources · click drops a pebble · SPACE pause · ' + gw + 'x' + gh + ' cells', 14, h - 14);
    ctx.restore();

    requestAnimationFrame(frame);
}

// --------------------------------------------------------------- events ---

canvas.addEventListener('mousedown', (e) => {
    dropPebble(e.clientX, e.clientY, 6);
});

canvas.addEventListener('keydown', (e) => {
    if ((e.key || '').toLowerCase() === ' ') paused = !paused;
});

// ---------------------------------------------------------------- start ---

resetField();
// seed a few pebbles so the first frame already shows ripples
dropPebble(canvas.width * 0.3, canvas.height * 0.35, 6);
dropPebble(canvas.width * 0.65, canvas.height * 0.55, 6);
dropPebble(canvas.width * 0.5, canvas.height * 0.75, 5);
requestAnimationFrame(frame);