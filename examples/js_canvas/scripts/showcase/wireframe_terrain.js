// NEON TERRAIN — an endless wireframe heightfield scrolling toward the
// camera, drawn with painter's-algorithm hidden-surface removal (quads
// sorted far-to-near, dark fill occludes what is behind it).
// Controls: none needed; the terrain animates on its own.

// ---------------------------------------------------------------- palette ---
const PAL = {
    skyTop: '#0d0221',
    skyLow: '#3b1163',
    glow: 'rgba(255, 42, 109, 0.55)',
    lowFill: '#140830',
    highFill: '#3d1060',
    lowLine: '#01cdfe',
    highLine: '#ff2a6d',
};

// ------------------------------------------------------------------ setup ---
let time = 0;
let last = performance.now() / 1000;

const NX = 30;              // columns
const NZ = 22;              // rows (depth)
const Z_NEAR = 1.2;
const Z_FAR = 26.0;
const CAM_Y = 1.7;          // camera height above the plain
const TILT = 0.30;          // camera pitch (radians, looking down)
const FOV = 0.85;           // focal length as a fraction of canvas height

// Height field: a few interfering travelling waves (fully synthetic).
function height(x, z, t) {
    return 0.55 * Math.sin(x * 1.7 + t * 0.9) * Math.cos(z * 0.9 - t * 0.6)
         + 0.30 * Math.sin(x * 3.1 - z * 1.7 + t * 1.4)
         + 0.16 * Math.sin((x + z) * 4.3 + t * 2.1);
}

// Project a world point to screen space (camera at origin, pitched down).
const ct = Math.cos(TILT);
const st = Math.sin(TILT);
function project(x, y, z, w, h) {
    const ry = y - CAM_Y;                 // relative to camera height
    const zv = z * ct - ry * st;          // depth along the view axis
    const yv = ry * ct + z * st;          // up in view space
    const fov = h * FOV;
    return {
        x: w * 0.5 + (fov * x) / zv,
        y: h * 0.5 - (fov * yv) / zv,
        z: zv,
    };
}

function lerpColor(c0, c1, t) {
    // c0/c1 are [r,g,b]; t in 0..1 -> 'rgb(...)' string
    const r = Math.round(c0[0] + (c1[0] - c0[0]) * t);
    const g = Math.round(c0[1] + (c1[1] - c0[1]) * t);
    const b = Math.round(c0[2] + (c1[2] - c0[2]) * t);
    return 'rgb(' + r + ',' + g + ',' + b + ')';
}
const LOW = [1, 205, 254];
const HIGH = [255, 42, 109];
const FILL0 = [20, 8, 48];
const FILL1 = [61, 16, 96];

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

    // Sky and horizon glow.
    const sky = ctx.createLinearGradient(0, 0, 0, h * 0.5);
    sky.addColorStop(0, PAL.skyTop);
    sky.addColorStop(1, PAL.skyLow);
    ctx.fillStyle = sky;
    ctx.fillRect(0, 0, w, h);

    // Project the whole grid once per frame.
    const pts = new Array(NX * NZ);
    const heights = new Array(NX * NZ);
    let hMin = 1e9, hMax = -1e9;
    for (let iz = 0; iz < NZ; iz++) {
        const z = Z_NEAR + (Z_FAR - Z_NEAR) * (iz / (NZ - 1));
        for (let ix = 0; ix < NX; ix++) {
            const x = (ix / (NX - 1) - 0.5) * 14;
            const y = height(x, z, time);
            heights[iz * NX + ix] = y;
            if (y < hMin) hMin = y;
            if (y > hMax) hMax = y;
            pts[iz * NX + ix] = project(x, y, z, w, h);
        }
    }
    const hSpan = Math.max(0.001, hMax - hMin);

    // Build quads with a depth key, then sort far-to-near (painter's sort).
    const quads = [];
    for (let iz = 0; iz < NZ - 1; iz++) {
        for (let ix = 0; ix < NX - 1; ix++) {
            const a = pts[iz * NX + ix];
            const b = pts[iz * NX + ix + 1];
            const c = pts[(iz + 1) * NX + ix + 1];
            const d = pts[(iz + 1) * NX + ix];
            if (a.z < 0.3 || b.z < 0.3 || c.z < 0.3 || d.z < 0.3) continue;
            const hAvg = (heights[iz * NX + ix] + heights[iz * NX + ix + 1]
                        + heights[(iz + 1) * NX + ix + 1] + heights[(iz + 1) * NX + ix]) * 0.25;
            quads.push({ a, b, c, d, depth: (a.z + b.z + c.z + d.z) * 0.25, h: hAvg });
        }
    }
    quads.sort((q0, q1) => q1.depth - q0.depth);

    // Draw each quad: dark height-tinted fill (occlusion) + neon stroke.
    for (const q of quads) {
        const t01 = (q.h - hMin) / hSpan;
        ctx.beginPath();
        ctx.moveTo(q.a.x, q.a.y);
        ctx.lineTo(q.b.x, q.b.y);
        ctx.lineTo(q.c.x, q.c.y);
        ctx.lineTo(q.d.x, q.d.y);
        ctx.closePath();
        ctx.fillStyle = lerpColor(FILL0, FILL1, t01);
        ctx.fill();
        ctx.strokeStyle = lerpColor(LOW, HIGH, t01);
        ctx.lineWidth = 1;
        ctx.stroke();
    }

    requestAnimationFrame(draw);
}

console.log('wireframe_terrain — Neon Terrain');
requestAnimationFrame(draw);