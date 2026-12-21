// Fluid — a particle fluid with SPH-style density pressure and viscosity,
// dammed on one side and released into the box on load.
//
// Physics: ~900 particles. Each frame builds a uniform spatial hash,
// computes a smoothed density from a poly6-style kernel, then applies
// pressure (stiffness * (density - rest)) and viscosity impulses between
// neighbours. Gravity plus floor/wall collision keeps it in the box. It is
// a toy, not a simulator: the kernel is cheap and the pressure solve is a
// single explicit pass, clamped for stability. Runs itself from frame one
// as the dam collapses.
//
// Controls:
//   drag    stir the fluid with the cursor
//   space   pause / resume
//   r       rebuild the dam

console.log('fluid_sim — SPH-lite dam break');

// ---------------------------------------------------------------- palette ---

const PAL = {
    bg: '#081018',
    hud: '#7fa8c8',
    deep: '#1273b8',
    mid: '#2fa3e0',
    fast: '#8fe3ff',
    foam: '#e8f8ff',
};

const N = 900;                   // particle count
const HR = 16;                   // interaction radius (px)
const HR2 = HR * HR;
const REST_D = 2.4;              // rest density (kernel units)
const STIFF = 260;               // pressure stiffness
const VISC = 0.10;               // viscosity coefficient
const GRAV = 900;                // px/s^2
const H = 1 / 120;               // fixed sub-step

let px = new Float32Array(N);
let py = new Float32Array(N);
let vx = new Float32Array(N);
let vy = new Float32Array(N);
let dens = new Float32Array(N);
let prs = new Float32Array(N);

let lastTs = null;
let acc = 0;
let time = 0;
let paused = false;
let stir = false, stirX = 0, stirY = 0;

// hash-grid scratch, allocated once at a generous size
let gridCounts = new Int32Array(0);
let gridStarts = new Int32Array(0);
let gridOrder = new Int32Array(N);
let gridCursor = new Int32Array(0);

function ensureGrid(w, h) {
    const cells = Math.max(1, Math.ceil(w / HR)) * Math.max(1, Math.ceil(h / HR));
    if (gridCounts.length < cells) {
        gridCounts = new Int32Array(cells);
        gridStarts = new Int32Array(cells + 1);
        gridCursor = new Int32Array(cells);
    }
}

function buildDam() {
    const w = canvas.width, h = canvas.height;
    const spacing = HR * 0.52;
    // dam: a tall block on the left third
    let i = 0;
    const cols = Math.ceil((w * 0.3) / spacing);
    const rows = Math.ceil((h * 0.72) / spacing);
    for (let r = 0; r < rows && i < N; r++) {
        for (let c = 0; c < cols && i < N; c++) {
            px[i] = w * 0.04 + c * spacing + (Math.random() - 0.5) * 2;
            py[i] = h * 0.94 - r * spacing + (Math.random() - 0.5) * 2;
            vx[i] = 0;
            vy[i] = 0;
            i++;
        }
    }
    // any particles that did not fit: scatter them as mist above
    while (i < N) {
        px[i] = Math.random() * w;
        py[i] = Math.random() * h * 0.3;
        vx[i] = 0;
        vy[i] = 0;
        i++;
    }
}

function substep(h) {
    const w = canvas.width, hgt = canvas.height;
    ensureGrid(w, hgt);
    const cell = HR;
    const gw = Math.max(1, Math.ceil(w / cell));
    const gh = Math.max(1, Math.ceil(hgt / cell));
    const ncells = gw * gh;
    const counts = gridCounts;
    const starts = gridStarts;
    const order = gridOrder;
    counts.fill(0, 0, ncells);

    // counting sort into the hash grid
    for (let i = 0; i < N; i++) {
        const cx = Math.min(gw - 1, Math.max(0, (px[i] / cell) | 0));
        const cy = Math.min(gh - 1, Math.max(0, (py[i] / cell) | 0));
        counts[cy * gw + cx]++;
    }
    let sum = 0;
    for (let k = 0; k < ncells; k++) { starts[k] = sum; sum += counts[k]; }
    starts[ncells] = sum;
    const cursor = gridCursor;
    cursor.set(starts.subarray(0, ncells));
    for (let i = 0; i < N; i++) {
        const cx = Math.min(gw - 1, Math.max(0, (px[i] / cell) | 0));
        const cy = Math.min(gh - 1, Math.max(0, (py[i] / cell) | 0));
        order[cursor[cy * gw + cx]++] = i;
    }

    // density + pressure
    for (let i = 0; i < N; i++) dens[i] = 0;
    for (let i = 0; i < N; i++) {
        const cx = Math.min(gw - 1, Math.max(0, (px[i] / cell) | 0));
        const cy = Math.min(gh - 1, Math.max(0, (py[i] / cell) | 0));
        let d = 0;
        for (let gy = Math.max(0, cy - 1); gy <= Math.min(gh - 1, cy + 1); gy++) {
            for (let gx = Math.max(0, cx - 1); gx <= Math.min(gw - 1, cx + 1); gx++) {
                const k = gy * gw + gx;
                for (let o = starts[k]; o < starts[k + 1]; o++) {
                    const j = order[o];
                    const dx = px[j] - px[i], dy = py[j] - py[i];
                    const r2 = dx * dx + dy * dy;
                    if (r2 < HR2) {
                        const q = 1 - r2 / HR2;
                        d += q * q;              // cheap smooth kernel
                    }
                }
            }
        }
        dens[i] = d;
        prs[i] = STIFF * (d - REST_D);
        if (prs[i] < -STIFF * REST_D * 0.5) prs[i] = -STIFF * REST_D * 0.5;  // clamp suction
    }

    // pressure + viscosity impulses
    for (let i = 0; i < N; i++) {
        const cx = Math.min(gw - 1, Math.max(0, (px[i] / cell) | 0));
        const cy = Math.min(gh - 1, Math.max(0, (py[i] / cell) | 0));
        let ax = 0, ay = 0;
        for (let gy = Math.max(0, cy - 1); gy <= Math.min(gh - 1, cy + 1); gy++) {
            for (let gx = Math.max(0, cx - 1); gx <= Math.min(gw - 1, cx + 1); gx++) {
                const k = gy * gw + gx;
                for (let o = starts[k]; o < starts[k + 1]; o++) {
                    const j = order[o];
                    if (j === i) continue;
                    const dx = px[j] - px[i], dy = py[j] - py[i];
                    const r2 = dx * dx + dy * dy;
                    if (r2 >= HR2 || r2 < 0.01) continue;
                    const r = Math.sqrt(r2);
                    const q = 1 - r / HR;
                    const nx = dx / r, ny = dy / r;
                    // pressure: push apart when dense, weakly pull when sparse
                    const pterm = (prs[i] + prs[j]) * 0.5 * q * q / (r + 4);
                    ax -= nx * pterm;
                    ay -= ny * pterm;
                    // viscosity: relax relative velocity
                    const dvx = vx[j] - vx[i], dvy = vy[j] - vy[i];
                    ax += dvx * VISC * q;
                    ay += dvy * VISC * q;
                }
            }
        }
        // clamp acceleration so one bad neighbour cannot launch a particle
        const am = Math.sqrt(ax * ax + ay * ay);
        const AMAX = 26000;
        if (am > AMAX) { ax *= AMAX / am; ay *= AMAX / am; }
        vx[i] += ax * h;
        vy[i] += (ay + GRAV) * h;
    }

    // integrate + collide with the box
    const margin = 3;
    for (let i = 0; i < N; i++) {
        // cursor stir
        if (stir) {
            const dx = px[i] - stirX, dy = py[i] - stirY;
            const d2 = dx * dx + dy * dy;
            const R = 70;
            if (d2 < R * R && d2 > 1) {
                const d = Math.sqrt(d2);
                const k = (1 - d / R) * 1400 * h;
                vx[i] += (dx / d) * k;
                vy[i] += (dy / d) * k;
            }
        }
        // velocity clamp for stability
        const sp2 = vx[i] * vx[i] + vy[i] * vy[i];
        const VMAX = 700;
        if (sp2 > VMAX * VMAX) {
            const k = VMAX / Math.sqrt(sp2);
            vx[i] *= k; vy[i] *= k;
        }
        px[i] += vx[i] * h;
        py[i] += vy[i] * h;
        if (px[i] < margin) { px[i] = margin; vx[i] *= -0.35; }
        else if (px[i] > w - margin) { px[i] = w - margin; vx[i] *= -0.35; }
        if (py[i] < margin) { py[i] = margin; vy[i] *= -0.35; }
        else if (py[i] > hgt - margin) {
            py[i] = hgt - margin;
            vy[i] *= -0.2;
            vx[i] *= 0.92;          // floor friction
        }
    }
}

function stepPhysics(dt) {
    acc += dt;
    let guard = 0;
    while (acc >= H && guard < 10) {
        substep(H);
        acc -= H;
        guard++;
    }
    if (guard >= 10) acc = 0;
}

// ---------------------------------------------------------------- frame ---

function frame(ts) {
    if (lastTs === null) lastTs = ts;
    let dt = (ts - lastTs) / 1000;
    lastTs = ts;
    if (dt < 0) dt = 0;
    if (dt > 0.05) dt = 0.05;
    time += dt;

    if (!paused) stepPhysics(dt);

    const w = canvas.width, h = canvas.height;
    ctx.fillStyle = PAL.bg;
    ctx.fillRect(0, 0, w, h);

    // particles as soft round blobs, coloured by depth then speed
    for (let i = 0; i < N; i++) {
        const depth = py[i] / Math.max(1, h);
        const spd = Math.sqrt(vx[i] * vx[i] + vy[i] * vy[i]);
        let c;
        if (spd > 320) c = PAL.foam;
        else if (spd > 150) c = PAL.fast;
        else if (depth > 0.6) c = PAL.deep;
        else c = PAL.mid;
        ctx.fillStyle = c;
        ctx.beginPath();
        ctx.arc(px[i], py[i], 4.2, 0, Math.PI * 2);
        ctx.fill();
    }

    if (stir) {
        ctx.strokeStyle = 'rgba(232,248,255,0.5)';
        ctx.lineWidth = 1.5;
        ctx.beginPath();
        ctx.arc(stirX, stirY, 70, 0, Math.PI * 2);
        ctx.stroke();
    }

    ctx.save();
    ctx.font = '12px monospace';
    ctx.fillStyle = PAL.hud;
    ctx.globalAlpha = 0.85;
    ctx.fillText(N + ' particles · drag to stir · SPACE pause · R rebuild dam', 14, h - 14);
    ctx.restore();

    requestAnimationFrame(frame);
}

// --------------------------------------------------------------- events ---

canvas.addEventListener('mousedown', (e) => { stir = true; stirX = e.clientX; stirY = e.clientY; });
canvas.addEventListener('mousemove', (e) => { stirX = e.clientX; stirY = e.clientY; });
canvas.addEventListener('mouseup', () => { stir = false; });
canvas.addEventListener('blur', () => { stir = false; });

canvas.addEventListener('keydown', (e) => {
    const k = (e.key || '').toLowerCase();
    if (k === ' ') paused = !paused;
    else if (k === 'r') buildDam();
});

// ---------------------------------------------------------------- start ---

buildDam();
requestAnimationFrame(frame);