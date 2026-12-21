// WIREFRAME GLOBE — a rotating 3D wireframe Earth built from synthetic
// "continent" noise: latitude/longitude grid lines plus scattered dots
// marked as land, all projected with a tilted camera and depth-faded
// (back hemisphere drawn dimmer first — painter's style occlusion).
// Controls: none needed; the globe spins on its own.

// ---------------------------------------------------------------- palette ---
const PAL = {
    bg: '#0d0221',
    halo: 'rgba(185, 103, 255, 0.16)',
    gridFront: '#01cdfe',
    gridBack: 'rgba(1, 205, 254, 0.18)',
    landFront: '#ff2a6d',
    landBack: 'rgba(255, 42, 109, 0.16)',
    pole: '#ffd319',
};

// ------------------------------------------------------------------ setup ---
let time = 0;
let last = performance.now() / 1000;

const TILT = 0.42;                    // camera pitch, radians
const LAT_LINES = 9;                  // parallels
const LON_LINES = 18;                 // meridians
const SEG = 48;                       // segments per parallel (full circles split in two halves)

function mulberry32(seed) {
    let a = seed >>> 0;
    return function () {
        a |= 0; a = (a + 0x6D2B79F5) | 0;
        let t = Math.imul(a ^ (a >>> 15), 1 | a);
        t = (t + Math.imul(t ^ (t >>> 7), 61 | t)) ^ t;
        return ((t ^ (t >>> 14)) >>> 0) / 4294967296;
    };
}
const rng = mulberry32(4242);

// Synthetic land: smooth pseudo-noise over the sphere via summed sines.
function landNoise(lat, lon) {
    return Math.sin(lat * 3.1 + 1.2) * Math.cos(lon * 2.3 - 0.4)
         + 0.6 * Math.sin(lat * 5.7 - 2.0) * Math.sin(lon * 4.1 + 1.1)
         + 0.4 * Math.cos(lat * 8.3 + lon * 6.7);
}
// Pre-place "land dots" on a fibonacci sphere; keep the noisy ones.
const landDots = [];
{
    const N = 900;
    const golden = Math.PI * (3 - Math.sqrt(5));
    for (let i = 0; i < N; i++) {
        const y = 1 - (2 * (i + 0.5)) / N;
        const r = Math.sqrt(Math.max(0, 1 - y * y));
        const th = golden * i;
        const x = Math.cos(th) * r;
        const z = Math.sin(th) * r;
        const lat = Math.asin(y);
        const lon = Math.atan2(z, x);
        if (landNoise(lat, lon) > 0.55) landDots.push({ x, y, z });
    }
}

// Rotate around Y (spin) then tilt around X (camera), project orthographically.
const ct = Math.cos(TILT);
const st = Math.sin(TILT);
function project(px, py, pz, spin, cx, cy, R) {
    const cs = Math.cos(spin);
    const ss = Math.sin(spin);
    const rx = cs * px + ss * pz;
    const rz = -ss * px + cs * pz;
    const ry = ct * py - st * rz;
    const dz = st * py + ct * rz;       // +z = toward viewer after tilt
    return { x: cx + rx * R, y: cy - ry * R, z: dz };
}

// ------------------------------------------------------------------ frame ---
function draw() {
    const w = canvas.width;
    const h = canvas.height;
    const now = performance.now() / 1000;
    let dt = now - last;
    last = now;
    if (dt < 0) dt = 0;
    if (dt > 0.05) dt = 0.05;
    time += dt;

    const cx = w / 2;
    const cy = h / 2;
    const R = Math.min(w, h) * 0.36;
    const spin = time * 0.45;

    ctx.fillStyle = PAL.bg;
    ctx.fillRect(0, 0, w, h);

    // Soft halo behind the globe.
    const halo = ctx.createRadialGradient(cx, cy, R * 0.6, cx, cy, R * 1.5);
    halo.addColorStop(0, PAL.halo);
    halo.addColorStop(1, 'rgba(13, 2, 33, 0)');
    ctx.fillStyle = halo;
    ctx.fillRect(0, 0, w, h);

    // --- back hemisphere grid (dim, drawn first so front covers it) ---
    ctx.lineWidth = 1;
    for (let pass = 0; pass < 2; pass++) {
        const front = pass === 1;
        ctx.strokeStyle = front ? PAL.gridFront : PAL.gridBack;

        // Parallels of latitude.
        for (let li = 1; li < LAT_LINES; li++) {
            const lat = -Math.PI / 2 + (Math.PI * li) / LAT_LINES;
            const y = Math.sin(lat);
            const rr = Math.cos(lat);
            ctx.beginPath();
            let started = false;
            for (let s = 0; s <= SEG; s++) {
                const lon = (s / SEG) * Math.PI * 2;
                const p = project(rr * Math.cos(lon), y, rr * Math.sin(lon), spin, cx, cy, R);
                const isFront = p.z > 0;
                if (isFront !== front) { started = false; continue; }
                if (!started) { ctx.moveTo(p.x, p.y); started = true; }
                else ctx.lineTo(p.x, p.y);
            }
            ctx.stroke();
        }
        // Meridians of longitude (half-circles pole to pole).
        for (let lo = 0; lo < LON_LINES; lo++) {
            const lon = (lo / LON_LINES) * Math.PI * 2;
            ctx.beginPath();
            let started = false;
            for (let s = 0; s <= SEG / 2; s++) {
                const lat = -Math.PI / 2 + (Math.PI * s) / (SEG / 2);
                const p = project(Math.cos(lat) * Math.cos(lon), Math.sin(lat),
                                  Math.cos(lat) * Math.sin(lon), spin, cx, cy, R);
                const isFront = p.z > 0;
                if (isFront !== front) { started = false; continue; }
                if (!started) { ctx.moveTo(p.x, p.y); started = true; }
                else ctx.lineTo(p.x, p.y);
            }
            ctx.stroke();
        }
    }

    // --- land dots (back pass dim, front pass bright) ---
    for (let pass = 0; pass < 2; pass++) {
        const front = pass === 1;
        ctx.fillStyle = front ? PAL.landFront : PAL.landBack;
        for (const d of landDots) {
            const p = project(d.x, d.y, d.z, spin, cx, cy, R);
            if ((p.z > 0) !== front) continue;
            const r = front ? 1.8 : 1.4;
            ctx.beginPath();
            ctx.arc(p.x, p.y, r, 0, Math.PI * 2);
            ctx.fill();
        }
    }

    // --- poles ---
    for (const sy of [1, -1]) {
        const p = project(0, sy, 0, spin, cx, cy, R);
        ctx.fillStyle = PAL.pole;
        ctx.beginPath();
        ctx.arc(p.x, p.y, 3, 0, Math.PI * 2);
        ctx.fill();
    }

    // Rim highlight.
    ctx.strokeStyle = 'rgba(1, 205, 254, 0.35)';
    ctx.lineWidth = 1.5;
    ctx.beginPath();
    ctx.arc(cx, cy, R, 0, Math.PI * 2);
    ctx.stroke();

    requestAnimationFrame(draw);
}

console.log('wireframe_globe — Wireframe Globe');
requestAnimationFrame(draw);