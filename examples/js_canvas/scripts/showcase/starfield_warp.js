// STARFIELD WARP — a 3D star stream rushing past the camera with
// motion-streak trails; stars accelerate outward from a vanishing point
// and respawn at the far plane. Speed breathes with a synthetic "thrust"
// signal, so the warp visibly surges and settles.
// Controls: none needed; the field animates on its own.

// ---------------------------------------------------------------- palette ---
const PAL = {
    bg: '#0d0221',
    core: 'rgba(185, 103, 255, 0.35)',
    near: '#d1f7ff',
    mid: '#01cdfe',
    far: '#b967ff',
};

// ------------------------------------------------------------------ setup ---
let time = 0;
let last = performance.now() / 1000;

const N_STARS = 320;
const Z_NEAR = 0.08;      // closest depth before respawn
const Z_FAR = 12.0;       // spawn plane

function mulberry32(seed) {
    let a = seed >>> 0;
    return function () {
        a |= 0; a = (a + 0x6D2B79F5) | 0;
        let t = Math.imul(a ^ (a >>> 15), 1 | a);
        t = (t + Math.imul(t ^ (t >>> 7), 61 | t)) ^ t;
        return ((t ^ (t >>> 14)) >>> 0) / 4294967296;
    };
}
const rng = mulberry32(31415);

const stars = [];
for (let i = 0; i < N_STARS; i++) {
    stars.push({
        x: (rng() - 0.5) * 2.4,
        y: (rng() - 0.5) * 2.4,
        z: Z_NEAR + rng() * (Z_FAR - Z_NEAR),
        tw: rng() * 6.28,          // twinkle phase
    });
}

// Synthetic thrust envelope: slow swell + occasional surge.
function thrust(t) {
    return 2.2 + 1.6 * (0.5 + 0.5 * Math.sin(t * 0.5))
              + 5.0 * Math.pow(Math.max(0, Math.sin(t * 0.23 + 1.0)), 8);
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
    const fov = Math.min(w, h) * 0.9;
    const spd = thrust(time) * dt;

    ctx.fillStyle = PAL.bg;
    ctx.fillRect(0, 0, w, h);

    // Central glow that swells with thrust.
    const glowR = fov * 0.25 * (0.6 + 0.4 * Math.sin(time * 0.5));
    const core = ctx.createRadialGradient(cx, cy, 0, cx, cy, Math.max(4, glowR));
    core.addColorStop(0, PAL.core);
    core.addColorStop(1, 'rgba(13, 2, 33, 0)');
    ctx.fillStyle = core;
    ctx.fillRect(0, 0, w, h);

    // Stars: project at current and previous depth to get the streak.
    for (const s of stars) {
        const zPrev = s.z;
        s.z -= spd * (0.35 + 0.65 * (1 - s.z / Z_FAR));   // near stars rush harder
        if (s.z < Z_NEAR) {
            s.z = Z_FAR;
            s.x = (rng() - 0.5) * 2.4;
            s.y = (rng() - 0.5) * 2.4;
        }
        const k = fov / s.z;
        const sx = cx + s.x * k;
        const sy = cy + s.y * k;
        const kp = fov / Math.max(zPrev, Z_NEAR * 0.5);
        const sxp = cx + s.x * kp;
        const syp = cy + s.y * kp;
        if (sx < -50 || sx > w + 50 || sy < -50 || sy > h + 50) continue;

        // Depth drives colour (far = purple, near = white) and brightness.
        const d = 1 - s.z / Z_FAR;                          // 0 far .. 1 near
        const tw = 0.7 + 0.3 * Math.sin(time * 6 + s.tw);
        ctx.globalAlpha = Math.min(1, 0.25 + d * 1.2) * tw;
        ctx.strokeStyle = d > 0.75 ? PAL.near : (d > 0.4 ? PAL.mid : PAL.far);
        ctx.lineWidth = 0.6 + d * 2.4;
        ctx.beginPath();
        ctx.moveTo(sxp, syp);
        ctx.lineTo(sx, sy);
        ctx.stroke();

        // Bright head on the nearest stars.
        if (d > 0.82) {
            ctx.fillStyle = PAL.near;
            ctx.beginPath();
            ctx.arc(sx, sy, 0.8 + d * 1.6, 0, Math.PI * 2);
            ctx.fill();
        }
    }
    ctx.globalAlpha = 1;

    requestAnimationFrame(draw);
}

console.log('starfield_warp — Starfield Warp');
requestAnimationFrame(draw);