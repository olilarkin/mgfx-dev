// IFS Meadow — a Barnsley-style fern grown by the chaos game: every frame a
// few hundred points are drawn by randomly applying one of four affine maps
// (rotate / shear / shrink / translate), the classic iterated function system.
// The map coefficients breathe over time, so the fern sways and re-feathers
// itself; old points slowly fade, keeping the meadow alive. Pure canvas 2D,
// no assets, well under the per-frame point budget.
//
// Controls:
//   move    pointer x shifts the colour gradient
//   wheel   points per frame (density)
//   C       palette        SPACE pause growth        H hide HUD

const TAU = Math.PI * 2;
const MODE_NAMES = ['fern', 'ember', 'frost', 'mono'];

// ---------------------------------------------------------------- palettes ---
// Each palette is a list of [r,g,b] stops from stem (bottom) to tip (top).
const PALETTES = [
    [[24, 92, 40], [86, 190, 74], [214, 232, 120]],           // fern
    [[92, 24, 12], [222, 96, 30], [250, 214, 120]],           // ember
    [[18, 44, 92], [70, 150, 220], [200, 240, 250]],          // frost
    [[30, 30, 34], [140, 140, 148], [240, 240, 244]],         // mono
];

function lerp3(a, b, t) {
    return [
        a[0] + (b[0] - a[0]) * t,
        a[1] + (b[1] - a[1]) * t,
        a[2] + (b[2] - a[2]) * t,
    ];
}

function paletteColor(stops, t) {
    // t in 0..1 across the stop list.
    const n = stops.length - 1;
    const x = Math.max(0, Math.min(0.9999, t)) * n;
    const i = Math.floor(x);
    return lerp3(stops[i], stops[i + 1], x - i);
}

// ------------------------------------------------------------ the IFS maps ---
// Each map: x' = a*x + b*y + e ; y' = c*x + d*y + f. The "breath" term
// (a small sine of time) wobbles the translation/shuffle coefficients so the
// attractor keeps reshaping instead of settling into a static picture.
function mapsAt(t) {
    const b1 = 0.04 * Math.sin(t * 0.21);
    const b2 = 0.05 * Math.sin(t * 0.17 + 1.3);
    const b3 = 0.06 * Math.sin(t * 0.13 + 2.6);
    return [
        // Stem: collapses onto the vertical axis.
        { a: 0.00, b: 0.00, e: 0.00, c: 0.00, d: 0.16, f: 0.00, w: 0.02 },
        // Main body: the big 85% contraction with a slight shear.
        { a: 0.85, b: 0.04 + b1, e: 0.00, c: -0.04 + b1, d: 0.85, f: 1.60, w: 0.38 },
        // Left frond.
        { a: 0.20, b: -0.26 + b2, e: 0.00, c: 0.23 + b2, d: 0.22, f: 1.60, w: 0.30 },
        // Right frond.
        { a: -0.15, b: 0.28 + b3, e: 0.00, c: 0.26 + b3, d: 0.24, f: 0.44, w: 0.30 },
    ];
}

// ------------------------------------------------------------------ state ---
let time = 0;
let lastNow = null;
let paused = false;
let showHud = true;
let mode = 0;
let density = 700;         // points per frame
let hueShift = 0;          // pointer-driven colour bias
let mouseX = 0, mouseY = 0, mouseIn = false;

// The chaos-game state (normalised fern coordinates) and the accumulated
// point cloud. Points are kept and redrawn every frame over an opaque
// background, so the fern grows denser and denser instead of fading away.
let px = 0, py = 0;
let started = false;
let burnIn = 0;            // discarded transient iterations
const points = [];         // {x, y, t} in normalised fern coordinates
const MAX_POINTS = 18000;

// ------------------------------------------------------------------ render --
function frame() {
    const now = performance.now() / 1000;
    if (lastNow === null) lastNow = now;
    let dt = now - lastNow;
    lastNow = now;
    dt = Math.max(0, Math.min(0.05, dt));
    if (!paused) time += dt;

    const w = canvas.width, h = canvas.height;

    // Opaque night backdrop every frame.
    ctx.fillStyle = '#080a0e';
    ctx.fillRect(0, 0, w, h);

    if (!paused) {
        const maps = mapsAt(time);
        // Normalised cumulative weights for map choice.
        let total = 0;
        for (const m of maps) total += m.w;

        const n = Math.min(2000, Math.max(100, Math.round(density)));
        for (let i = 0; i < n; i++) {
            // Pick a map by weight.
            let r = Math.random() * total;
            let m = maps[0];
            for (const mm of maps) {
                r -= mm.w;
                if (r <= 0) { m = mm; break; }
            }
            const nx = m.a * px + m.b * py + m.e;
            const ny = m.c * px + m.d * py + m.f;
            px = nx; py = ny;
            if (!started) { px = 0; py = 0; started = true; }
            if (burnIn < 24) { burnIn++; continue; }   // let the orbit settle
            if (points.length < MAX_POINTS) {
                points.push({ x: px, y: py, t: py / 10 });
            }
        }
    }

    // Redraw the whole cloud: colour by height with the pointer bias.
    const stops = PALETTES[mode];
    for (let i = 0; i < points.length; i++) {
        const pt = points[i];
        const sx = w / 2 + pt.x * Math.min(w / 5.6, canvas.height / 10.6) * 0.92;
        const sy = canvas.height * 0.97 - pt.y * Math.min(w / 5.6, canvas.height / 10.6) * 0.92;
        if (sx < -2 || sx > w + 2 || sy < -2 || sy > canvas.height + 2) continue;
        let t = (pt.t + hueShift * 0.35) % 1;
        if (t < 0) t += 1;
        const col = paletteColor(stops, t);
        ctx.fillStyle = 'rgb(' + (col[0] | 0) + ',' + (col[1] | 0) + ',' + (col[2] | 0) + ')';
        ctx.fillRect(sx, sy, 1.8, 1.8);
    }

    if (showHud) drawHud(w, h);
    requestAnimationFrame(frame);
}

// -------------------------------------------------------------------- hud ---
let chipRect = null;

function drawHud(w, h) {
    ctx.save();
    ctx.font = 'bold 13px monospace';
    const title = 'IFS MEADOW';
    const tw = ctx.measureText(title).width;
    ctx.globalAlpha = 0.55;
    ctx.fillStyle = '#000';
    ctx.fillRect(10, 10, tw + 20, 26);
    ctx.fillRect(w - 130, 10, 120, 26);
    ctx.globalAlpha = 1;
    ctx.fillStyle = '#fff';
    ctx.fillText(title, 20, 28);
    ctx.fillStyle = '#8ee6ff';
    ctx.fillText('palette: ' + MODE_NAMES[mode], w - 122, 28);
    chipRect = { x: w - 130, y: 10, w: 120, h: 26 };

    ctx.font = '11px monospace';
    ctx.fillStyle = '#aaa';
    ctx.globalAlpha = 0.85;
    ctx.fillText(density + ' points/frame · chaos game over 4 affine maps', 20, h - 30);
    ctx.fillText('move tints · wheel density · C palette · SPACE pause · H hud', 20, h - 14);
    ctx.restore();
}

// ----------------------------------------------------------------- events ---
canvas.addEventListener('mousedown', (e) => {
    if (chipRect && e.clientX >= chipRect.x && e.clientX <= chipRect.x + chipRect.w &&
        e.clientY >= chipRect.y && e.clientY <= chipRect.y + chipRect.h) {
        mode = (mode + 1) % MODE_NAMES.length;
        return;
    }
});
canvas.addEventListener('mousemove', (e) => {
    mouseX = e.clientX; mouseY = e.clientY; mouseIn = true;
    hueShift = mouseIn ? mouseX / canvas.width : 0;
});
canvas.addEventListener('mouseleave', () => { mouseIn = false; });
canvas.addEventListener('wheel', (e) => {
    density *= Math.exp(-e.deltaY * 0.0015);
    density = Math.max(100, Math.min(2000, density));
});
canvas.addEventListener('keydown', (e) => {
    const k = (e.key || '').toLowerCase();
    if (k === 'c') mode = (mode + 1) % MODE_NAMES.length;
    else if (k === ' ') paused = !paused;
    else if (k === 'h') showHud = !showHud;
});

// ------------------------------------------------------------------ start ---
console.log('ifs_canopy — IFS Meadow');
// Paint the initial backdrop so frame 1 is not blank before points land.
requestAnimationFrame(frame);