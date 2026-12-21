// Cloth — a Verlet-integrated fabric sheet swaying under wind.
//
// Physics: a grid of point masses joined by structural distance constraints,
// integrated with Verlet and relaxed over a few constraint iterations per
// fixed 1/120 s sub-step. A travelling sinusoidal gust pushes the sheet;
// the left edge is pinned to a wall. The demo runs itself from frame one.
//
// Controls:
//   drag    grab the cloth and pull it (release to let it snap back)
//   space   pause / resume

console.log('cloth_sim — wind over a pinned fabric sheet');

// ---------------------------------------------------------------- palette ---

const PAL = {
    bg: '#0d1117',
    wall: '#2a3242',
    hud: '#8b96b8',
    // cloth shading ramp (dark -> light), indexed by stretch/depth
    shades: ['#1f6f8f', '#2a8fb0', '#3fb3cf', '#67d2e8', '#9ce8f5'],
    pin: '#e8b04a',
};

const COLS = 26, ROWS = 17;      // lattice size (COLS*ROWS = 442 points)
const ITER = 5;                  // constraint relaxation iterations
const H = 1 / 120;               // fixed sub-step

let px = [], py = [];            // current positions
let ox = [], oy = [];            // previous positions (Verlet)
let pinned = [];
let restX = 0, restY = 0;        // lattice rest spacing

let originX = 0, originY = 0;
let time = 0;
let paused = false;
let grabIdx = -1;
let lastTs = null;
let acc = 0;

function idx(c, r) { return r * COLS + c; }

function layout(w, h) {
    const width = Math.min(w * 0.62, 560);
    const height = Math.min(h * 0.62, 400);
    restX = width / (COLS - 1);
    restY = height / (ROWS - 1);
    originX = w * 0.16;
    originY = h * 0.18;
}

function buildLattice() {
    px.length = 0; py.length = 0; ox.length = 0; oy.length = 0; pinned.length = 0;
    for (let r = 0; r < ROWS; r++) {
        for (let c = 0; c < COLS; c++) {
            const x = originX + c * restX;
            const y = originY + r * restY;
            px.push(x); py.push(y);
            ox.push(x); oy.push(y);
            pinned.push(c === 0);   // left edge hangs on the wall
        }
    }
}

function windAt(x, y, t) {
    // travelling gust: strength varies along the sheet and in time
    const s = Math.sin(t * 1.7 + y * 0.012) * 0.5 + Math.sin(t * 0.6 - x * 0.008) * 0.5;
    return 90 + 130 * s;           // px/s^2 horizontal push
}

function substep(h, t) {
    const g = 620;                 // gravity px/s^2
    for (let i = 0; i < px.length; i++) {
        if (pinned[i] || i === grabIdx) continue;
        const vx = (px[i] - ox[i]) * 0.985;    // air drag
        const vy = (py[i] - oy[i]) * 0.985;
        ox[i] = px[i];
        oy[i] = py[i];
        px[i] += vx + windAt(px[i], py[i], t) * h * h;
        py[i] += vy + g * h * h;
    }
    // relax distance constraints
    for (let it = 0; it < ITER; it++) {
        for (let r = 0; r < ROWS; r++) {
            for (let c = 0; c < COLS; c++) {
                const i = idx(c, r);
                if (c + 1 < COLS) solveLink(i, idx(c + 1, r), restX);
                if (r + 1 < ROWS) solveLink(i, idx(c, r + 1), restY);
            }
        }
    }
    // keep the pinned edge and the grabbed point in place
    for (let r = 0; r < ROWS; r++) {
        const i = idx(0, r);
        px[i] = originX; py[i] = originY + r * restY;
        ox[i] = px[i]; oy[i] = py[i];
    }
}

function solveLink(i, j, rest) {
    let dx = px[j] - px[i];
    let dy = py[j] - py[i];
    const d = Math.sqrt(dx * dx + dy * dy) || 0.0001;
    const diff = (d - rest) / d * 0.5;
    dx *= diff; dy *= diff;
    const mi = (pinned[i] || i === grabIdx) ? 0 : 1;
    const mj = (pinned[j] || j === grabIdx) ? 0 : 1;
    const tot = mi + mj;
    if (tot === 0) return;
    px[i] += dx * 2 * (mi / tot);
    py[i] += dy * 2 * (mi / tot);
    px[j] -= dx * 2 * (mj / tot);
    py[j] -= dy * 2 * (mj / tot);
}

function stepPhysics(dt, t) {
    acc += dt;
    let guard = 0;
    while (acc >= H && guard < 12) {
        substep(H, t);
        acc -= H;
        guard++;
    }
    if (guard >= 12) acc = 0;
}

// ---------------------------------------------------------------- frame ---

function frame(ts) {
    if (lastTs === null) lastTs = ts;
    let dt = (ts - lastTs) / 1000;
    lastTs = ts;
    if (dt < 0) dt = 0;
    if (dt > 0.05) dt = 0.05;
    if (!paused) {
        time += dt;
        stepPhysics(dt, time);
    }

    const w = canvas.width, h = canvas.height;
    layout(w, h);

    ctx.fillStyle = PAL.bg;
    ctx.fillRect(0, 0, w, h);

    // wall the cloth hangs from
    ctx.fillStyle = PAL.wall;
    ctx.fillRect(originX - 10, originY - 24, 10, ROWS * restY + 48);
    ctx.fillStyle = PAL.pin;
    for (let r = 0; r < ROWS; r++) ctx.fillRect(originX - 4, originY + r * restY - 2, 6, 4);

    // cloth quads, shaded by horizontal stretch (folds catch the light)
    for (let r = 0; r < ROWS - 1; r++) {
        for (let c = 0; c < COLS - 1; c++) {
            const i00 = idx(c, r), i10 = idx(c + 1, r), i01 = idx(c, r + 1), i11 = idx(c + 1, r + 1);
            const dx = px[i10] - px[i00];
            const dy = py[i10] - py[i00];
            const stretch = Math.sqrt(dx * dx + dy * dy) / restX;
            let s = Math.round((1.15 - stretch) * 6);
            if (s < 0) s = 0;
            if (s > PAL.shades.length - 1) s = PAL.shades.length - 1;
            ctx.fillStyle = PAL.shades[s];
            ctx.beginPath();
            ctx.moveTo(px[i00], py[i00]);
            ctx.lineTo(px[i10], py[i10]);
            ctx.lineTo(px[i11], py[i11]);
            ctx.lineTo(px[i01], py[i01]);
            ctx.closePath();
            ctx.fill();
        }
    }

    // HUD
    ctx.save();
    ctx.font = '12px monospace';
    ctx.fillStyle = PAL.hud;
    ctx.globalAlpha = 0.85;
    ctx.fillText('drag the cloth · SPACE pause · ' + (px.length) + ' points · ' + ITER + ' iterations', 14, h - 14);
    ctx.restore();

    requestAnimationFrame(frame);
}

// --------------------------------------------------------------- events ---

canvas.addEventListener('mousedown', (e) => {
    let best = -1, bestD = 28 * 28;
    for (let i = 0; i < px.length; i++) {
        const dx = e.clientX - px[i], dy = e.clientY - py[i];
        const d = dx * dx + dy * dy;
        if (d < bestD) { bestD = d; best = i; }
    }
    grabIdx = best;
});

canvas.addEventListener('mousemove', (e) => {
    if (grabIdx < 0) return;
    px[grabIdx] = e.clientX;
    py[grabIdx] = e.clientY;
});

canvas.addEventListener('mouseup', () => { grabIdx = -1; });
canvas.addEventListener('blur', () => { grabIdx = -1; });

canvas.addEventListener('keydown', (e) => {
    if ((e.key || '').toLowerCase() === ' ') paused = !paused;
});

// ---------------------------------------------------------------- start ---

layout(canvas.width, canvas.height);
buildLattice();
requestAnimationFrame(frame);