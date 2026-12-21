// Soft Body — jelly blobs of point masses and springs that bounce, squash
// and wobble around the box.
//
// Physics: each blob is a ring of 22 point masses joined by structural
// springs (edges), shear springs (every third neighbour) and a weak
// internal pressure that keeps it inflated. Verlet integration with a
// fixed 1/240 s sub-step and spring force clamping for stability. Blobs
// collide with the walls and with each other (centre-distance push-out).
// They are dropped in on load and keep bouncing forever — energy is
// conserved well enough that the show never stops.
//
// Controls:
//   drag    grab a blob and fling it
//   r       re-drop the blobs

console.log('soft_body — springs, pressure and wobble');

// ---------------------------------------------------------------- palette ---

const PAL = {
    bg: '#0e0b16',
    hud: '#a08fc8',
    blobs: [
        { edge: '#ff6b9d', fill: 'rgba(255,107,157,0.28)' },
        { edge: '#4ecdc4', fill: 'rgba(78,205,196,0.28)' },
        { edge: '#ffd166', fill: 'rgba(255,209,102,0.28)' },
        { edge: '#8f7ff0', fill: 'rgba(143,127,240,0.28)' },
    ],
};

const RING = 22;                 // points per blob
const NBLOBS = 4;
const H = 1 / 240;               // fixed sub-step
const GRAV = 1000;

let blobs = [];                  // {pts:[{x,y,ox,oy}], cx, cy, col, rad}
let lastTs = null;
let acc = 0;
let grab = null;                 // {b, i}
let paused = false;

function makeBlob(cx, cy, rad, colIdx) {
    const pts = [];
    for (let i = 0; i < RING; i++) {
        const a = (i / RING) * Math.PI * 2;
        const x = cx + Math.cos(a) * rad;
        const y = cy + Math.sin(a) * rad;
        pts.push({ x, y, ox: x, oy: y });
    }
    return { pts, rad, rad0: rad, col: PAL.blobs[colIdx % PAL.blobs.length] };
}

function resetBlobs() {
    const w = canvas.width, h = canvas.height;
    blobs = [];
    const rad = Math.min(w, h) * 0.11;
    for (let i = 0; i < NBLOBS; i++) {
        const cx = w * (0.2 + 0.2 * i);
        const cy = h * (0.16 + 0.1 * (i % 2));
        blobs.push(makeBlob(cx, cy, rad * (0.85 + 0.12 * (i % 3)), i));
    }
}

const F = [0, 0, 0, 0];          // reused force scratch (2 per point)

function substep(h) {
    const w = canvas.width, hgt = canvas.height;
    const margin = 4;

    for (let b = 0; b < blobs.length; b++) {
        const blob = blobs[b];
        const pts = blob.pts;
        const edge = 2 * blob.rad0 * Math.sin(Math.PI / RING);
        const shear = 2 * blob.rad0 * Math.sin(3 * Math.PI / RING);

        // accumulate forces: gravity, then per-point spring + pressure terms
        for (let i = 0; i < pts.length; i++) { F[i * 2] = 0; F[i * 2 + 1] = GRAV; }
        // perimeter area (shoelace) drives the pressure term
        let area = 0;
        for (let i = 0; i < RING; i++) {
            const p = pts[i], q = pts[(i + 1) % RING];
            area += p.x * q.y - q.x * p.y;
        }
        area = Math.abs(area) * 0.5;
        const press = Math.max(-0.6, Math.min(0.6, (blob.rad0 * blob.rad0 * Math.PI - area) / (blob.rad0 * blob.rad0 * Math.PI))) * 9000;

        for (let i = 0; i < RING; i++) {
            const p = pts[i];
            const j = (i + 1) % RING;
            const k = (i + 3) % RING;
            // edge springs
            let dx = pts[j].x - p.x, dy = pts[j].y - p.y;
            let d = Math.sqrt(dx * dx + dy * dy) || 0.0001;
            let f = 900 * (d - edge) / d;
            const fx = dx * f, fy = dy * f;
            F[i * 2] += fx; F[i * 2 + 1] += fy;
            F[j * 2] -= fx; F[j * 2 + 1] -= fy;
            // shear springs (weaker)
            dx = pts[k].x - p.x; dy = pts[k].y - p.y;
            d = Math.sqrt(dx * dx + dy * dy) || 0.0001;
            f = 220 * (d - shear) / d;
            F[i * 2] += dx * f * 0.5; F[i * 2 + 1] += dy * f * 0.5;
            F[k * 2] -= dx * f * 0.5; F[k * 2 + 1] -= dy * f * 0.5;
            // pressure: push each point along its outward normal
            const nx = p.x - (pts[(i + RING - 1) % RING].x + pts[(i + 1) % RING].x) * 0.5;
            const ny = p.y - (pts[(i + RING - 1) % RING].y + pts[(i + 1) % RING].y) * 0.5;
            const nl = Math.sqrt(nx * nx + ny * ny) || 0.0001;
            F[i * 2] += (nx / nl) * press;
            F[i * 2 + 1] += (ny / nl) * press;
        }

        // clamp forces, integrate with Verlet
        const FMAX = 30000;
        for (let i = 0; i < RING; i++) {
            if (grab && grab.b === blob && grab.i === i) continue;
            let fx = F[i * 2], fy = F[i * 2 + 1];
            const fm = Math.sqrt(fx * fx + fy * fy);
            if (fm > FMAX) { fx *= FMAX / fm; fy *= FMAX / fm; }
            const p = pts[i];
            const nx2 = p.x + (p.x - p.ox) * 0.996 + fx * h * h;
            const ny2 = p.y + (p.y - p.oy) * 0.996 + fy * h * h;
            p.ox = p.x; p.oy = p.y;
            p.x = nx2; p.y = ny2;
        }

        // walls
        for (let i = 0; i < RING; i++) {
            const p = pts[i];
            if (p.x < margin) { const v = p.x - p.ox; p.x = margin; p.ox = p.x + v * 0.5; }
            else if (p.x > w - margin) { const v = p.x - p.ox; p.x = w - margin; p.ox = p.x + v * 0.5; }
            if (p.y < margin) { const v = p.y - p.oy; p.y = margin; p.oy = p.y + v * 0.5; }
            else if (p.y > hgt - margin) { const v = p.y - p.oy; p.y = hgt - margin; p.oy = p.y + v * 0.5; }
        }
    }

    // blob-blob: soft push-out on centres
    for (let a = 0; a < blobs.length; a++) {
        for (let bIdx = a + 1; bIdx < blobs.length; bIdx++) {
            const A = blobs[a], B = blobs[bIdx];
            let cax = 0, cay = 0, cbx = 0, cby = 0;
            for (let i = 0; i < RING; i += 4) {
                cax += A.pts[i].x; cay += A.pts[i].y;
                cbx += B.pts[i].x; cby += B.pts[i].y;
            }
            const n = Math.ceil(RING / 4);
            cax /= n; cay /= n; cbx /= n; cby /= n;
            let dx = cbx - cax, dy = cby - cay;
            const d = Math.sqrt(dx * dx + dy * dy) || 0.0001;
            const minD = (A.rad0 + B.rad0) * 0.9;
            if (d < minD) {
                const push = (minD - d) / d * 0.5;
                dx *= push; dy *= push;
                for (let i = 0; i < RING; i++) {
                    A.pts[i].x -= dx; A.pts[i].y -= dy;
                    B.pts[i].x += dx; B.pts[i].y += dy;
                }
            }
        }
    }
}

function blobCentre(blob) {
    let cx = 0, cy = 0;
    for (let i = 0; i < RING; i++) { cx += blob.pts[i].x; cy += blob.pts[i].y; }
    return { x: cx / RING, y: cy / RING };
}

function stepPhysics(dt) {
    acc += dt;
    let guard = 0;
    while (acc >= H && guard < 24) {
        substep(H);
        acc -= H;
        guard++;
    }
    if (guard >= 24) acc = 0;
}

// ---------------------------------------------------------------- frame ---

function frame(ts) {
    if (lastTs === null) lastTs = ts;
    let dt = (ts - lastTs) / 1000;
    lastTs = ts;
    if (dt < 0) dt = 0;
    if (dt > 0.05) dt = 0.05;

    if (!paused) stepPhysics(dt);

    const w = canvas.width, h = canvas.height;
    ctx.fillStyle = PAL.bg;
    ctx.fillRect(0, 0, w, h);

    for (let b = 0; b < blobs.length; b++) {
        const blob = blobs[b];
        const pts = blob.pts;
        // smooth closed outline through midpoints (quadratic through pairs)
        ctx.beginPath();
        let mx = (pts[RING - 1].x + pts[0].x) * 0.5;
        let my = (pts[RING - 1].y + pts[0].y) * 0.5;
        ctx.moveTo(mx, my);
        for (let i = 0; i < RING; i++) {
            const p = pts[i], q = pts[(i + 1) % RING];
            ctx.quadraticCurveTo(p.x, p.y, (p.x + q.x) * 0.5, (p.y + q.y) * 0.5);
        }
        ctx.closePath();
        ctx.fillStyle = blob.col.fill;
        ctx.fill();
        ctx.strokeStyle = blob.col.edge;
        ctx.lineWidth = 2.5;
        ctx.stroke();

        // little highlight
        const c = blobCentre(blob);
        ctx.fillStyle = 'rgba(255,255,255,0.5)';
        ctx.beginPath();
        ctx.arc(c.x - blob.rad0 * 0.3, c.y - blob.rad0 * 0.35, blob.rad0 * 0.12, 0, Math.PI * 2);
        ctx.fill();
    }

    ctx.save();
    ctx.font = '12px monospace';
    ctx.fillStyle = PAL.hud;
    ctx.globalAlpha = 0.85;
    ctx.fillText(NBLOBS + ' soft bodies · drag to fling · SPACE pause · R re-drop', 14, h - 14);
    ctx.restore();

    requestAnimationFrame(frame);
}

// --------------------------------------------------------------- events ---

canvas.addEventListener('mousedown', (e) => {
    let best = null, bestD = 60 * 60;
    for (let b = 0; b < blobs.length; b++) {
        const c = blobCentre(blobs[b]);
        const dx = e.clientX - c.x, dy = e.clientY - c.y;
        const d = dx * dx + dy * dy;
        if (d < bestD + blobs[b].rad0 * blobs[b].rad0) { bestD = d; best = { b, i: -1, blob: blobs[b] }; }
    }
    if (best) {
        // grab the nearest ring point too, so the blob deforms while dragged
        let bi = 0, bd = 1e9;
        for (let i = 0; i < RING; i++) {
            const dx = e.clientX - best.blob.pts[i].x, dy = e.clientY - best.blob.pts[i].y;
            const d = dx * dx + dy * dy;
            if (d < bd) { bd = d; bi = i; }
        }
        best.i = bi;
        grab = best;
    }
});

canvas.addEventListener('mousemove', (e) => {
    if (!grab) return;
    const p = grab.blob.pts[grab.i];
    p.x = e.clientX;
    p.y = e.clientY;
});

canvas.addEventListener('mouseup', () => { grab = null; });
canvas.addEventListener('blur', () => { grab = null; });

canvas.addEventListener('keydown', (e) => {
    const k = (e.key || '').toLowerCase();
    if (k === ' ') paused = !paused;
    else if (k === 'r') resetBlobs();
});

// ---------------------------------------------------------------- start ---

resetBlobs();
requestAnimationFrame(frame);