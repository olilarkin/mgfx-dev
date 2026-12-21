// Apollonian Gasket — the classic fractal of mutually tangent circles.
// Seeds three equal tangent circles plus their enclosing circle, then
// repeatedly fills each curvilinear gap with the circle given by the
// complex Descartes theorem (both solutions are computed; duplicates of
// known circles are discarded). Refinement is incremental — a bounded
// number of new circles per frame — so the gasket fills in visibly.
// Autonomous, resize-safe (re-seeds when the canvas size changes).

const TAU = Math.PI * 2;
const BG = '#0b0e13';
const MAX_CIRCLES = 1300;
const MIN_R = 0.7;              // px; below this the gasket is "full"
const NEW_PER_SEC = 1000;       // gasket growth rate
const RAMP = ['#2a9d8f', '#8ab17d', '#e9c46a', '#f4a261', '#e76f51', '#9d4edd'];

let circles = [];               // { k, x, y, r, gen }  (k < 0 for enclosing)
let queue = [];                 // triples of circle indices to expand
let bounds = { cx: 0, cy: 0, r: 1 };  // enclosing circle, for filtering
let t = 0;
let last = null;
let growAccum = 0;
let seedW = 0, seedH = 0;

// --- complex Descartes -----------------------------------------------------
// A circle is stored as the Descartes triple (k, k*x, k*y) with z = x + iy.
// For a triple of mutually tangent circles the two remaining tangent circles
// are given by
//   k4  = k1 + k2 + k3 ± 2*sqrt(k1k2 + k2k3 + k3k1)
//   k4*z4 = (k1z1 + k2z2 + k3z3) ± 2*sqrt((k1z1)(k2z2) + (k2z2)(k3z3) + (k3z3)(k1z1))
// with matching signs and a complex square root.

function csqrt(re, im) {
    const mag = Math.sqrt(re * re + im * im);
    const u = Math.sqrt(Math.max(0, (mag + re) / 2));
    const v = (im >= 0 ? 1 : -1) * Math.sqrt(Math.max(0, (mag - re) / 2));
    return [u, v];
}

function descartesBoth(a, b, c) {
    // a, b, c: [k, k*x, k*y]; returns both solutions as [k, x, y]
    const k1 = a[0], k2 = b[0], k3 = c[0];
    // raw centers (the triples store k-weighted values)
    const x1 = a[1] / k1, y1 = a[2] / k1;
    const x2 = b[1] / k2, y2 = b[2] / k2;
    const x3 = c[1] / k3, y3 = c[2] / k3;
    const sReal = Math.sqrt(Math.max(0, k1 * k2 + k2 * k3 + k3 * k1));

    // pairwise products of the weighted complex numbers w_i = k_i * z_i
    const p1x = k1 * k2 * (x1 * x2 - y1 * y2);
    const p1y = k1 * k2 * (x1 * y2 + y1 * x2);
    const p2x = k2 * k3 * (x2 * x3 - y2 * y3);
    const p2y = k2 * k3 * (x2 * y3 + y2 * x3);
    const p3x = k3 * k1 * (x3 * x1 - y3 * y1);
    const p3y = k3 * k1 * (x3 * y1 + y3 * x1);
    const [sr, si] = csqrt(p1x + p2x + p3x, p1y + p2y + p3y);

    const sx = a[1] + b[1] + c[1];
    const sy = a[2] + b[2] + c[2];
    const sk = k1 + k2 + k3;

    const out = [];
    for (let s = -1; s <= 1; s += 2) {
        const k4 = sk + s * 2 * sReal;
        if (Math.abs(k4) < 1e-9) continue;
        // k4*z4 = sum ± 2*sqrt(pairwise), with sqrt(pairwise) = sr + i*si
        out.push([k4, (sx + s * 2 * sr) / k4, (sy + s * 2 * si) / k4]);
    }
    return out;
}

function addCircle(k, x, y, gen) {
    const r = 1 / Math.abs(k);
    circles.push({ k: k, x: x, y: y, r: r, gen: gen });
    return circles.length - 1;
}

function triple(idx) {
    const c = circles[idx];
    return [c.k, c.k * c.x, c.k * c.y];
}

function seedGasket(w, h) {
    circles = [];
    queue = [];
    const R = Math.min(w, h) * 0.44;
    const cx = w / 2, cy = h / 2;
    // Three equal mutually tangent circles: radius r, centers on a circle of
    // radius 2r/sqrt(3) around the centroid.
    const r = R * 0.40;
    const k0 = 1 / r;
    const d = (2 * r) / Math.sqrt(3);
    const idx = [];
    for (let i = 0; i < 3; i++) {
        const a = -TAU / 4 + (i * TAU) / 3;
        idx.push(addCircle(k0, cx + Math.cos(a) * d, cy + Math.sin(a) * d, 0));
    }
    // Enclosing circle: k = 3k0 - 2*sqrt(3)*k0 < 0, concentric by symmetry
    const kOut = k0 * (3 - 2 * Math.sqrt(3));
    idx.push(addCircle(kOut, cx, cy, 0));
    bounds = { cx: cx, cy: cy, r: 1 / Math.abs(kOut) };

    // Expand all four triples; duplicates are rejected below
    queue.push([idx[0], idx[1], idx[2]]);
    queue.push([idx[3], idx[0], idx[1]]);
    queue.push([idx[1], idx[2], idx[0]]);
    queue.push([idx[2], idx[0], idx[1]]);
}

function isInside(x, y, r) {
    const dx = x - bounds.cx, dy = y - bounds.cy;
    return Math.sqrt(dx * dx + dy * dy) + r <= bounds.r + 0.5;
}

function isDuplicate(x, y, r) {
    for (let i = 0; i < circles.length; i++) {
        const c = circles[i];
        const dx = x - c.x, dy = y - c.y;
        if (dx * dx + dy * dy < 0.09 * (r + c.r) * (r + c.r) &&
            Math.abs(r - c.r) < 0.35 * (r + c.r) + 0.05) {
            return true;
        }
    }
    return false;
}

function expandOne() {
    while (queue.length > 0) {
        const g = queue.pop();
        const sols = descartesBoth(triple(g[0]), triple(g[1]), triple(g[2]));
        let added = false;
        for (let s = 0; s < sols.length; s++) {
            const k = sols[s][0], x = sols[s][1], y = sols[s][2];
            const r = 1 / Math.abs(k);
            if (r < MIN_R || r > 1e6) continue;
            if (!isInside(x, y, r)) continue;   // keep only gap circles inside
            if (isDuplicate(x, y, r)) continue;
            const ni = addCircle(k, x, y, circles.length);
            queue.push([g[0], g[1], ni]);
            queue.push([g[0], g[2], ni]);
            queue.push([g[1], g[2], ni]);
            added = true;
        }
        if (added) return true;
    }
    return false;
}

function draw() {
    const w = canvas.width, h = canvas.height;
    const now = performance.now() / 1000;
    if (last === null) last = now;
    let dt = now - last;
    last = now;
    if (dt < 0) dt = 0;
    if (dt > 0.05) dt = 0.05;
    t += dt;

    if (w !== seedW || h !== seedH) {
        seedW = w; seedH = h;
        seedGasket(w, h);
    }

    growAccum += dt * NEW_PER_SEC;
    while (growAccum >= 1 && circles.length < MAX_CIRCLES) {
        growAccum -= 1;
        if (!expandOne()) break;
    }

    ctx.fillStyle = BG;
    ctx.fillRect(0, 0, w, h);

    let maxGen = 0;
    for (let i = 0; i < circles.length; i++) {
        const c = circles[i];
        if (c.r < MIN_R) continue;
        // Colour by relative size: big circles dark, small ones bright
        const frac = Math.min(1, Math.log(c.r / MIN_R) / 6);
        const col = RAMP[Math.min(RAMP.length - 1, Math.floor((1 - frac) * RAMP.length))];
        ctx.strokeStyle = col;
        ctx.lineWidth = c.r < 2 ? 0.7 : 1.1;
        ctx.beginPath();
        ctx.arc(c.x, c.y, c.r, 0, TAU);
        ctx.stroke();
        if (i > maxGen) maxGen = i;
    }

    ctx.globalAlpha = 0.75;
    ctx.fillStyle = '#cfd8ff';
    ctx.font = '13px monospace';
    ctx.fillText('apollonian gasket — ' + circles.length + ' circles', 14, h - 14);
    ctx.globalAlpha = 1;

    requestAnimationFrame(draw);
}

console.log('apollonian — Descartes circle gasket');
requestAnimationFrame(draw);