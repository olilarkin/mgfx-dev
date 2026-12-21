// Boids — Reynolds' flocking: separation, alignment and cohesion.
//
// 260 boids steer on their neighbours within a 60 px radius, wrapped
// toroidally around the window. Neighbour queries use a uniform spatial
// hash grid so the cost stays near O(n). The flock is self-running; the
// mouse acts as a predator the boids flee from.
//
// Controls:
//   move    the mouse scatters nearby boids
//   click   burst of attraction at the cursor (they dive in, then flee)
//   r       re-scatter the flock

console.log('boids_flock — separation, alignment, cohesion');

// ---------------------------------------------------------------- palette ---

const PAL = {
    bg: '#0a0e1c',
    hud: '#7f8ab0',
    boid: ['#5ad1ff', '#7ce8b2', '#ffd166', '#ff8fa3', '#c3a6ff'],
    predator: '#ff5470',
};

const N = 260;
const VIEW = 60;                 // neighbour radius
const VIEW2 = VIEW * VIEW;
const SEP = 24;                  // separation radius
const SEP2 = SEP * SEP;
const MAX_SPD = 170;
const MAX_FORCE = 420;

let bx = new Float32Array(N);
let by = new Float32Array(N);
let bvx = new Float32Array(N);
let bvy = new Float32Array(N);
let col = new Array(N);

let mouseX = -9999, mouseY = -9999, mouseIn = false;
let attractX = 0, attractY = 0, attractT = 0;   // click attraction pulse
let time = 0;
let lastTs = null;

function scatter() {
    const w = canvas.width, h = canvas.height;
    for (let i = 0; i < N; i++) {
        bx[i] = Math.random() * w;
        by[i] = Math.random() * h;
        const a = Math.random() * Math.PI * 2;
        const s = 60 + Math.random() * 90;
        bvx[i] = Math.cos(a) * s;
        bvy[i] = Math.sin(a) * s;
        col[i] = PAL.boid[i % PAL.boid.length];
    }
}

function limit(vx, vy, max) {
    const m = Math.sqrt(vx * vx + vy * vy);
    if (m > max && m > 0) {
        const k = max / m;
        return [vx * k, vy * k];
    }
    return [vx, vy];
}

// toroidal delta: shortest way across the wrapped edges
function wrapDelta(d, size) {
    const half = size * 0.5;
    if (d > half) return d - size;
    if (d < -half) return d + size;
    return d;
}

function update(dt) {
    const w = canvas.width, h = canvas.height;
    if (w < 10 || h < 10) return;

    // --- spatial hash: cell = VIEW, buckets of indices ---
    const cs = VIEW;
    const gw = Math.max(1, Math.ceil(w / cs));
    const gh = Math.max(1, Math.ceil(h / cs));
    const grid = new Array(gw * gh);
    for (let i = 0; i < N; i++) {
        const cx = Math.min(gw - 1, Math.max(0, (bx[i] / cs) | 0));
        const cy = Math.min(gh - 1, Math.max(0, (by[i] / cs) | 0));
        const k = cy * gw + cx;
        if (!grid[k]) grid[k] = [];
        grid[k].push(i);
    }

    attractT = Math.max(0, attractT - dt);

    for (let i = 0; i < N; i++) {
        let sepX = 0, sepY = 0, aliX = 0, aliY = 0, cohX = 0, cohY = 0;
        let nN = 0, nS = 0;
        const cx = Math.min(gw - 1, Math.max(0, (bx[i] / cs) | 0));
        const cy = Math.min(gh - 1, Math.max(0, (by[i] / cs) | 0));
        for (let gy = cy - 1; gy <= cy + 1; gy++) {
            for (let gx = cx - 1; gx <= cx + 1; gx++) {
                // wrapped cell lookup
                const wgx = ((gx % gw) + gw) % gw;
                const wgy = ((gy % gh) + gh) % gh;
                const bucket = grid[wgy * gw + wgx];
                if (!bucket) continue;
                for (let b = 0; b < bucket.length; b++) {
                    const j = bucket[b];
                    if (j === i) continue;
                    const dx = wrapDelta(bx[j] - bx[i], w);
                    const dy = wrapDelta(by[j] - by[i], h);
                    const d2 = dx * dx + dy * dy;
                    if (d2 > VIEW2 || d2 === 0) continue;
                    nN++;
                    aliX += bvx[j]; aliY += bvy[j];
                    cohX += dx; cohY += dy;
                    if (d2 < SEP2) {
                        const inv = 1 / Math.sqrt(d2);
                        sepX -= dx * inv * (1 - Math.sqrt(d2) / SEP);
                        sepY -= dy * inv * (1 - Math.sqrt(d2) / SEP);
                        nS++;
                    }
                }
            }
        }

        let fx = 0, fy = 0;
        if (nN > 0) {
            // alignment: steer towards mean heading
            let [ax, ay] = limit(aliX / nN - bvx[i], aliY / nN - bvy[i], MAX_FORCE);
            fx += ax * 1.0; fy += ay * 1.0;
            // cohesion: steer towards local centre (already relative coords)
            let [cx2, cy2] = limit(cohX / nN * 2.2, cohY / nN * 2.2, MAX_FORCE);
            fx += cx2 * 0.8; fy += cy2 * 0.8;
        }
        if (nS > 0) {
            let [sx, sy] = limit(sepX * MAX_SPD * 1.6, sepY * MAX_SPD * 1.6, MAX_FORCE * 1.6);
            fx += sx * 1.4; fy += sy * 1.4;
        }

        // mouse = predator (flee), click = attraction pulse (dive in)
        if (mouseIn) {
            const dx = bx[i] - mouseX, dy = by[i] - mouseY;
            const d2 = dx * dx + dy * dy;
            const R = attractT > 0 ? 260 : 130;
            if (d2 < R * R && d2 > 1) {
                const d = Math.sqrt(d2);
                const k = (attractT > 0 ? -1 : 1) * (1 - d / R) * 900;
                fx += (dx / d) * k;
                fy += (dy / d) * k;
            }
        }

        let [nvx, nvy] = limit(bvx[i] + fx * dt, bvy[i] + fy * dt, MAX_SPD);
        // keep them moving: nudge if too slow
        const spd = Math.sqrt(nvx * nvx + nvy * nvy);
        if (spd < 50 && spd > 0) { nvx *= 50 / spd; nvy *= 50 / spd; }
        bvx[i] = nvx; bvy[i] = nvy;
        bx[i] += bvx[i] * dt;
        by[i] += bvy[i] * dt;
        // toroidal wrap
        if (bx[i] < 0) bx[i] += w; else if (bx[i] >= w) bx[i] -= w;
        if (by[i] < 0) by[i] += h; else if (by[i] >= h) by[i] -= h;
    }
}

// ---------------------------------------------------------------- frame ---

function frame(ts) {
    if (lastTs === null) lastTs = ts;
    let dt = (ts - lastTs) / 1000;
    lastTs = ts;
    if (dt < 0) dt = 0;
    if (dt > 0.05) dt = 0.05;
    time += dt;

    const w = canvas.width, h = canvas.height;
    update(dt);

    ctx.fillStyle = PAL.bg;
    ctx.fillRect(0, 0, w, h);

    // boids as little triangles pointing along their velocity
    for (let i = 0; i < N; i++) {
        const a = Math.atan2(bvy[i], bvx[i]);
        const ca = Math.cos(a), sa = Math.sin(a);
        const x = bx[i], y = by[i];
        ctx.fillStyle = col[i];
        ctx.beginPath();
        ctx.moveTo(x + ca * 7, y + sa * 7);
        ctx.lineTo(x - ca * 5 - sa * 3.6, y - sa * 5 + ca * 3.6);
        ctx.lineTo(x - ca * 5 + sa * 3.6, y - sa * 5 - ca * 3.6);
        ctx.closePath();
        ctx.fill();
    }

    // predator ring at the cursor
    if (mouseIn) {
        ctx.strokeStyle = attractT > 0 ? '#5ad1ff' : PAL.predator;
        ctx.lineWidth = 1.5;
        ctx.globalAlpha = 0.7;
        ctx.beginPath();
        ctx.arc(mouseX, mouseY, attractT > 0 ? 260 : 130, 0, Math.PI * 2);
        ctx.stroke();
        ctx.globalAlpha = 1;
    }

    ctx.save();
    ctx.font = '12px monospace';
    ctx.fillStyle = PAL.hud;
    ctx.globalAlpha = 0.85;
    ctx.fillText(N + ' boids · mouse scatters · click attracts · R re-scatter', 14, h - 14);
    ctx.restore();

    requestAnimationFrame(frame);
}

// --------------------------------------------------------------- events ---

canvas.addEventListener('mousemove', (e) => {
    mouseX = e.clientX; mouseY = e.clientY; mouseIn = true;
});
canvas.addEventListener('mousedown', (e) => {
    attractX = e.clientX; attractY = e.clientY; attractT = 0.9;
});
canvas.addEventListener('mouseleave', () => { mouseIn = false; });
canvas.addEventListener('keydown', (e) => {
    if ((e.key || '').toLowerCase() === 'r') scatter();
});

// ---------------------------------------------------------------- start ---

scatter();
requestAnimationFrame(frame);