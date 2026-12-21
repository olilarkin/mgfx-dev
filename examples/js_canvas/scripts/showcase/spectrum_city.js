// SPECTRUM CITY — a synthwave skyline whose towers pulse like an
// audio spectrum analyser: each building's height tracks a synthetic
// "music" signal (layered sines + beat envelope), with a scrolling
// perspective grid street below and a striped sun behind.
// Controls: none needed; the city animates on its own.

// ---------------------------------------------------------------- palette ---
const PAL = {
    skyTop: '#0d0221',
    skyMid: '#2a1052',
    skyLow: '#5c1e6e',
    sunTop: '#ffd319',
    sunBottom: '#ff2975',
    bldgDark: '#1a0b38',
    bldgMid: '#3d1466',
    neonCyan: '#01cdfe',
    neonPink: '#ff2a6d',
    neonPurple: '#b967ff',
    grid: '#01cdfe',
    window: '#ffd319',
};

// ------------------------------------------------------------------ setup ---
let time = 0;
let last = performance.now() / 1000;

function mulberry32(seed) {
    let a = seed >>> 0;
    return function () {
        a |= 0; a = (a + 0x6D2B79F5) | 0;
        let t = Math.imul(a ^ (a >>> 15), 1 | a);
        t = (t + Math.imul(t ^ (t >>> 7), 61 | t)) ^ t;
        return ((t ^ (t >>> 14)) >>> 0) / 4294967296;
    };
}
const rng = mulberry32(2077);

// Buildings: fixed layout, per-building musical character.
const N_BLD = 26;
const bld = [];
for (let i = 0; i < N_BLD; i++) {
    bld.push({
        w: 0.55 + rng() * 0.9,          // relative width
        gap: 0.15 + rng() * 0.35,       // gap after it
        hBase: 0.25 + rng() * 0.55,     // base height fraction
        f1: 0.6 + rng() * 1.8,          // pulse frequencies
        f2: 1.7 + rng() * 3.1,
        ph: rng() * 6.28,
        hue: rng(),                     // picks neon accent
        winCols: 2 + Math.floor(rng() * 4),
    });
}

// Synthetic spectrum value for building i at time t (0..1).
function spectrum(i, t) {
    const b = bld[i];
    const beat = Math.pow(Math.max(0, Math.sin(t * 3.6)), 6);        // kick drum
    const a = 0.5 + 0.5 * Math.sin(t * b.f1 + b.ph);
    const c = 0.5 + 0.5 * Math.sin(t * b.f2 * 1.7 + b.ph * 2.3);
    const bassBias = 1 - i / N_BLD;                                   // bass at left
    return Math.min(1, (0.30 + 0.45 * a * c + 0.55 * beat * bassBias) * (0.5 + b.hBase));
}

function accent(hue) {
    if (hue < 0.34) return PAL.neonCyan;
    if (hue < 0.67) return PAL.neonPink;
    return PAL.neonPurple;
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

    const horizonY = h * 0.52;

    // Sky.
    const sky = ctx.createLinearGradient(0, 0, 0, horizonY);
    sky.addColorStop(0, PAL.skyTop);
    sky.addColorStop(0.7, PAL.skyMid);
    sky.addColorStop(1, PAL.skyLow);
    ctx.fillStyle = sky;
    ctx.fillRect(0, 0, w, horizonY + 1);

    // Striped sun, gently bobbing.
    const sunR = Math.min(w, h) * 0.22;
    const sunCy = horizonY - sunR * 0.35 + Math.sin(time * 0.5) * 4;
    const sg = ctx.createLinearGradient(0, sunCy - sunR, 0, sunCy + sunR);
    sg.addColorStop(0, PAL.sunTop);
    sg.addColorStop(1, PAL.sunBottom);
    ctx.save();
    ctx.beginPath();
    ctx.arc(w * 0.5, sunCy, sunR, 0, Math.PI * 2);
    ctx.clip();
    ctx.fillStyle = sg;
    ctx.fillRect(w * 0.5 - sunR, sunCy - sunR, sunR * 2, sunR * 2);
    ctx.fillStyle = PAL.skyMid;
    let yy = sunCy + sunR * 0.1;
    let band = 1.5;
    let gap = 9;
    while (yy < sunCy + sunR) {
        ctx.fillRect(w * 0.5 - sunR, yy, sunR * 2, band);
        yy += band + gap;
        band += 1.5;
        gap = Math.max(3, gap - 0.4);
    }
    ctx.restore();

    // Skyline: buildings rise from the horizon.
    const maxH = horizonY * 0.85;
    let totalUnits = 0;
    for (const b of bld) totalUnits += b.w + b.gap;
    const unit = (w * 1.02) / totalUnits;
    let x = -unit * 0.5;

    for (let i = 0; i < N_BLD; i++) {
        const b = bld[i];
        const bw = b.w * unit;
        const amp = spectrum(i, time);
        const bh = (0.18 + 0.82 * amp) * maxH * (0.45 + b.hBase * 0.55);
        const top = horizonY - bh;
        const col = accent(b.hue);

        // Body: dark gradient with a neon top edge.
        const bg = ctx.createLinearGradient(0, top, 0, horizonY);
        bg.addColorStop(0, PAL.bldgMid);
        bg.addColorStop(1, PAL.bldgDark);
        ctx.fillStyle = bg;
        ctx.fillRect(x, top, bw, bh);

        // Neon cap + side edges.
        ctx.fillStyle = col;
        ctx.fillRect(x, top - 2, bw, 2.5);
        ctx.globalAlpha = 0.5;
        ctx.fillRect(x, top, 1.5, bh);
        ctx.fillRect(x + bw - 1.5, top, 1.5, bh);
        ctx.globalAlpha = 1;

        // Windows: a few lit rows that flicker with the signal.
        const cols = b.winCols;
        const cw = bw / (cols * 2 + 1);
        const rows = Math.max(2, Math.floor(bh / (cw * 2.6)));
        ctx.fillStyle = PAL.window;
        for (let r = 0; r < rows; r++) {
            for (let c = 0; c < cols; c++) {
                const lit = Math.sin(time * (1 + (r * 7 + c * 13) % 5) + i * 3.1 + r * 1.7 + c) > 0.1 - amp * 0.6;
                if (!lit) continue;
                const wx = x + cw * (1 + c * 2);
                const wy = top + cw * 1.4 + r * cw * 2.6;
                if (wy > horizonY - cw) continue;
                ctx.globalAlpha = 0.75;
                ctx.fillRect(wx, wy, cw, cw * 1.3);
            }
        }
        ctx.globalAlpha = 1;

        x += (b.w + b.gap) * unit;
    }

    // Ground: dark base + scrolling perspective grid.
    ctx.fillStyle = '#0d0221';
    ctx.fillRect(0, horizonY, w, h - horizonY);
    const vpx = w / 2;
    ctx.strokeStyle = PAL.grid;
    // Vertical fan.
    ctx.globalAlpha = 0.55;
    ctx.lineWidth = 1;
    ctx.beginPath();
    for (let j = -12; j <= 12; j++) {
        ctx.moveTo(vpx, horizonY);
        ctx.lineTo(vpx + j * (w / 11) * 1.05, h);
    }
    ctx.stroke();
    // Horizontal rows scrolling toward the viewer, seamless on wrap.
    const N = 14;
    const frac = (time * 0.5) % 1;
    for (let i = 0; i <= N; i++) {
        const p = (i + frac) / N;
        const y = horizonY + (h - horizonY) * Math.pow(p, 2.4);
        ctx.globalAlpha = 0.2 + 0.8 * p;
        ctx.lineWidth = 0.6 + p * 1.6;
        ctx.beginPath();
        ctx.moveTo(0, y);
        ctx.lineTo(w, y);
        ctx.stroke();
    }
    ctx.globalAlpha = 1;

    // Horizon glow line over everything at the skyline base.
    ctx.fillStyle = PAL.neonPink;
    ctx.globalAlpha = 0.85;
    ctx.fillRect(0, horizonY - 1, w, 2);
    ctx.globalAlpha = 1;

    requestAnimationFrame(draw);
}

console.log('spectrum_city — Spectrum City');
requestAnimationFrame(draw);