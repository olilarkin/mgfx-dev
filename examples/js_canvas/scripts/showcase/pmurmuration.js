// MURMURATION — a starling flock: simple boids (separation, alignment,
// cohesion) inside a pooled flock that also feels a roaming "hawk" the
// birds steer away from. Trails fade behind them.
//
// Controls (optional):
//   Click        drop a hawk at the cursor (flock scatters)
//   H            hide / show the help line
// Runs by itself with no input (the hawk roams on its own).

const TAU = Math.PI * 2;

// ---------------------------------------------------------------- palette ---
const BG = [10, 12, 20];
const BIRD = [235, 240, 255];
const HAWK = [255, 120, 90];
const STEPS = 16;
function rampOf(c) {
    const out = new Array(STEPS);
    for (let i = 0; i < STEPS; i++) out[i] = 'rgba(' + c[0] + ',' + c[1] + ',' + c[2] + ',' + (i / (STEPS - 1)).toFixed(3) + ')';
    return out;
}
const BIRD_RAMP = rampOf(BIRD);
const HAWK_RAMP = rampOf(HAWK);
function aIdx(a) { const i = (a * STEPS) | 0; return i < 0 ? 0 : (i >= STEPS ? STEPS - 1 : i); }

// ------------------------------------------------------------------ state ---
let T = 0;
let lastNow = null;
let showHud = true;

const N = 320;
const bx = new Float32Array(N), by = new Float32Array(N);
const bvx = new Float32Array(N), bvy = new Float32Array(N);
const bph = new Float32Array(N);   // wing phase

// Hawk: roams on a Lissajous path unless a click pins it.
let hx = 0, hy = 0, hvx = 0, hvy = 0;
let hawkHold = 0;

function seed() {
    const w = canvas.width, h = canvas.height;
    for (let i = 0; i < N; i++) {
        bx[i] = w * (0.3 + Math.random() * 0.4);
        by[i] = h * (0.3 + Math.random() * 0.4);
        const a = Math.random() * TAU;
        bvx[i] = Math.cos(a) * 60;
        bvy[i] = Math.sin(a) * 60;
        bph[i] = Math.random() * TAU;
    }
    hx = w * 0.5; hy = h * 0.3;
}

// Neighbour search: uniform grid, rebuilt each frame into pooled arrays.
const CELL = 42;
let gw = 1, gh = 1;
let cellCount = null;   // Int32Array(gw*gh)
let cellStart = null;   // Int32Array(gw*gh+1)
let order = null;       // Int32Array(N)
const gridIdx = new Int32Array(N);

function buildGrid(w, h) {
    gw = Math.max(1, Math.ceil(w / CELL));
    gh = Math.max(1, Math.ceil(h / CELL));
    const cells = gw * gh;
    if (!cellCount || cellCount.length !== cells + 1) {
        cellCount = new Int32Array(cells + 1);
        cellStart = new Int32Array(cells + 1);
        order = new Int32Array(N);
    } else {
        cellCount.fill(0);
    }
    for (let i = 0; i < N; i++) {
        let gx = (bx[i] / CELL) | 0; if (gx < 0) gx = 0; if (gx >= gw) gx = gw - 1;
        let gy = (by[i] / CELL) | 0; if (gy < 0) gy = 0; if (gy >= gh) gy = gh - 1;
        const c = gy * gw + gx;
        gridIdx[i] = c;
        cellCount[c + 1]++;
    }
    for (let c = 0; c < cells; c++) cellStart[c + 1] = cellStart[c] + cellCount[c + 1];
    const cursor = cellCount; // reuse as write cursor
    for (let c = 0; c < cells; c++) cursor[c] = cellStart[c];
    for (let i = 0; i < N; i++) order[cursor[gridIdx[i]]++] = i;
}

function step(dt) {
    const w = canvas.width, h = canvas.height;
    buildGrid(w, h);

    // Hawk drifts around the canvas on its own, or eases to a click pin.
    if (hawkHold > 0) {
        hawkHold -= dt;
    } else {
        const tx = w * (0.5 + Math.sin(T * 0.31) * 0.36);
        const ty = h * (0.45 + Math.cos(T * 0.23 + 1) * 0.3);
        hx += (tx - hx) * Math.min(1, dt * 0.8);
        hy += (ty - hy) * Math.min(1, dt * 0.8);
    }

    const R = 40, R2 = R * R;         // neighbour radius
    const SEP = 16, SEP2 = SEP * SEP; // separation radius
    const MAXV = 150, MAXF = 320;
    const hawkR = 150, hawkR2 = hawkR * hawkR;

    for (let i = 0; i < N; i++) {
        let cx = 0, cy = 0, axx = 0, ay2 = 0, n = 0;   // cohesion/alignment sums
        let sepx = 0, sepy = 0;

        const c = gridIdx[i];
        const gx = c % gw, gy = (c / gw) | 0;
        for (let oy = -1; oy <= 1; oy++) {
            const yy = gy + oy;
            if (yy < 0 || yy >= gh) continue;
            for (let ox = -1; ox <= 1; ox++) {
                const xx = gx + ox;
                if (xx < 0 || xx >= gw) continue;
                const cc = yy * gw + xx;
                const s = cellStart[cc], e = cellStart[cc + 1];
                for (let k = s; k < e; k++) {
                    const j = order[k];
                    if (j === i) continue;
                    const dx = bx[j] - bx[i], dy = by[j] - by[i];
                    const d2 = dx * dx + dy * dy;
                    if (d2 > R2) continue;
                    cx += bx[j]; cy += by[j];
                    axx += bvx[j]; ay2 += bvy[j];
                    n++;
                    if (d2 < SEP2 && d2 > 0.01) {
                        const inv = 1 / d2;
                        sepx -= dx * inv * SEP * SEP;
                        sepy -= dy * inv * SEP * SEP;
                    }
                }
            }
        }

        let fx = 0, fy = 0;
        if (n > 0) {
            // Alignment
            fx += (axx / n - bvx[i]) * 1.4;
            fy += (ay2 / n - bvy[i]) * 1.4;
            // Cohesion
            fx += (cx / n - bx[i]) * 1.1;
            fy += (cy / n - by[i]) * 1.1;
            // Separation
            fx += sepx * 2.4;
            fy += sepy * 2.4;
        }

        // Hawk avoidance.
        {
            const dx = bx[i] - hx, dy = by[i] - hy;
            const d2 = dx * dx + dy * dy;
            if (d2 < hawkR2 && d2 > 0.01) {
                const d = Math.sqrt(d2);
                const f = (1 - d / hawkR) * 900;
                fx += (dx / d) * f;
                fy += (dy / d) * f;
            }
        }

        // Soft walls.
        const m = 60;
        if (bx[i] < m) fx += (m - bx[i]) * 6;
        if (bx[i] > w - m) fx -= (bx[i] - (w - m)) * 6;
        if (by[i] < m) fy += (m - by[i]) * 6;
        if (by[i] > h - m) fy -= (by[i] - (h - m)) * 6;

        // Clamp force, integrate.
        const fm = Math.sqrt(fx * fx + fy * fy);
        if (fm > MAXF) { fx = fx / fm * MAXF; fy = fy / fm * MAXF; }
        bvx[i] += fx * dt;
        bvy[i] += fy * dt;
        const vm = Math.sqrt(bvx[i] * bvx[i] + bvy[i] * bvy[i]);
        if (vm > MAXV) { bvx[i] = bvx[i] / vm * MAXV; bvy[i] = bvy[i] / vm * MAXV; }
        bx[i] += bvx[i] * dt;
        by[i] += bvy[i] * dt;
        bph[i] += dt * (6 + vm * 0.05);
    }
}

// ----------------------------------------------------------------- render ---
// The runtime clears to transparent each frame, so trails are drawn
// explicitly as short streaks along each bird's velocity.
function render() {
    const w = canvas.width, h = canvas.height;
    ctx.globalCompositeOperation = 'source-over';
    ctx.globalAlpha = 1;
    ctx.fillStyle = 'rgb(' + BG[0] + ',' + BG[1] + ',' + BG[2] + ')';
    ctx.fillRect(0, 0, w, h);

    // Fading trails behind each bird.
    ctx.lineCap = 'round';
    ctx.lineWidth = 1.2;
    for (let i = 0; i < N; i++) {
        const v = Math.sqrt(bvx[i] * bvx[i] + bvy[i] * bvy[i]) + 0.001;
        const tx = bx[i] - (bvx[i] / v) * 14;
        const ty = by[i] - (bvy[i] / v) * 14;
        ctx.strokeStyle = BIRD_RAMP[aIdx(0.3)];
        ctx.beginPath();
        ctx.moveTo(tx, ty);
        ctx.lineTo(bx[i], by[i]);
        ctx.stroke();
    }

    // Birds: little V shapes oriented along velocity, wing flap via phase.
    ctx.lineWidth = 1.6;
    for (let i = 0; i < N; i++) {
        const v = Math.sqrt(bvx[i] * bvx[i] + bvy[i] * bvy[i]) + 0.001;
        const a = Math.atan2(bvy[i], bvx[i]);
        const flap = Math.sin(bph[i]) * 2.2;
        const x = bx[i], y = by[i];
        const ca = Math.cos(a), sa = Math.sin(a);
        ctx.strokeStyle = BIRD_RAMP[aIdx(0.75)];
        ctx.beginPath();
        // left wing
        ctx.moveTo(x - ca * 3 - sa * (3 + flap), y - sa * 3 + ca * (3 + flap));
        ctx.lineTo(x, y);
        // right wing
        ctx.lineTo(x - ca * 3 + sa * (3 + flap), y - sa * 3 - ca * (3 + flap));
        ctx.stroke();
    }

    // Hawk: bigger warm wedge + threat ring.
    {
        const a = Math.atan2(hvy, hvx);
        ctx.strokeStyle = HAWK_RAMP[aIdx(0.9)];
        ctx.lineWidth = 3;
        ctx.beginPath();
        ctx.moveTo(hx - Math.cos(a) * 8 - Math.sin(a) * 7, hy - Math.sin(a) * 8 + Math.cos(a) * 7);
        ctx.lineTo(hx + Math.cos(a) * 6, hy + Math.sin(a) * 6);
        ctx.lineTo(hx - Math.cos(a) * 8 + Math.sin(a) * 7, hy - Math.sin(a) * 8 - Math.cos(a) * 7);
        ctx.stroke();
        ctx.strokeStyle = HAWK_RAMP[aIdx(0.18)];
        ctx.lineWidth = 1;
        ctx.beginPath();
        ctx.arc(hx, hy, 150, 0, TAU);
        ctx.stroke();
    }

    ctx.globalCompositeOperation = 'source-over';
    if (showHud) {
        ctx.font = '12px monospace';
        ctx.fillStyle = 'rgba(220,228,255,0.65)';
        ctx.fillText('MURMURATION — click: drop hawk · H: hud', 14, h - 12);
    }
}

// ------------------------------------------------------------------- frame ---
function frame() {
    const now = performance.now() / 1000;
    if (lastNow === null) lastNow = now;
    let dt = now - lastNow;
    lastNow = now;
    if (dt > 0.05) dt = 0.05;
    if (dt < 0) dt = 0;
    T += dt;
    step(dt);
    render();
    requestAnimationFrame(frame);
}

// ------------------------------------------------------------------ events ---
canvas.addEventListener('mousedown', (e) => {
    hx = e.clientX; hy = e.clientY;
    hawkHold = 2.5;
});
canvas.addEventListener('keydown', (e) => {
    if ((e.key || '').toLowerCase() === 'h') showHud = !showHud;
});

// ------------------------------------------------------------------- start ---
console.log('pmurmuration — Starlings Over the Estuary');
seed();
requestAnimationFrame(frame);