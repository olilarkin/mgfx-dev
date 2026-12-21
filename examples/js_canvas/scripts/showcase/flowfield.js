// Flow Field — particles advected through a smooth analytic vector field.
// The field is a sum of sines (no noise textures needed). Each particle
// keeps a short trail history drawn explicitly every frame, so the look is
// identical whether or not the canvas persists between frames. Wrap-around
// respawns keep the motion continuous. Autonomous, resize-safe.

const BG = '#0d1021';
const PARTICLES = 320;
const TRAIL = 8;                 // history points per particle
const SPEED = 140;               // px per second

// Palette: hue per particle, picked from a fixed set
const HUES = [186, 210, 268, 320, 42];

let t = 0;
let last = null;
let px = [];
let py = [];
let hist = [];                   // hist[i] = ring buffer of past positions
let hue = [];
let histIdx = [];
let seeded = false;
let seedW = 0, seedH = 0;

function fieldAngle(x, y, tt) {
    // Smooth pseudo-noise direction field
    return Math.sin(x * 0.0062 + tt * 0.7) * 1.8 +
           Math.cos(y * 0.0051 - tt * 0.55) * 1.8 +
           Math.sin((x + y) * 0.0028 + tt * 0.33) * 1.1;
}

function respawn(i, w, h) {
    px[i] = Math.random() * w;
    py[i] = Math.random() * h;
    hue[i] = HUES[(Math.random() * HUES.length) | 0];
    histIdx[i] = 0;
    for (let k = 0; k < TRAIL; k++) {
        hist[i][k][0] = px[i];
        hist[i][k][1] = py[i];
    }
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

    if (!seeded || w !== seedW || h !== seedH) {
        seedW = w; seedH = h;
        px = new Float32Array(PARTICLES);
        py = new Float32Array(PARTICLES);
        hue = new Uint8Array(PARTICLES);
        histIdx = new Uint8Array(PARTICLES);
        hist = [];
        for (let i = 0; i < PARTICLES; i++) {
            const buf = [];
            for (let k = 0; k < TRAIL; k++) buf.push([0, 0]);
            hist.push(buf);
            respawn(i, w, h);
        }
        seeded = true;
    }

    ctx.fillStyle = BG;
    ctx.fillRect(0, 0, w, h);

    ctx.lineWidth = 1.3;
    ctx.lineCap = 'round';
    ctx.lineJoin = 'round';

    for (let i = 0; i < PARTICLES; i++) {
        const a = fieldAngle(px[i], py[i], t);
        let nx = px[i] + Math.cos(a) * SPEED * dt;
        let ny = py[i] + Math.sin(a) * SPEED * dt;

        if (nx < 0 || nx >= w || ny < 0 || ny >= h) {
            respawn(i, w, h);
            continue; // no trail this frame after a wrap
        }
        px[i] = nx;
        py[i] = ny;

        // Record history point
        histIdx[i] = (histIdx[i] + 1) % TRAIL;
        hist[i][histIdx[i]][0] = nx;
        hist[i][histIdx[i]][1] = ny;

        // Draw the trail from oldest to newest with a fading gradient of alpha
        const hh = (hue[i] + Math.sin(t * 0.4 + i) * 12) | 0;
        for (let k = 1; k < TRAIL; k++) {
            const iOld = (histIdx[i] + TRAIL - k) % TRAIL;
            const iNew = (histIdx[i] + TRAIL - k + 1) % TRAIL;
            const fade = k / TRAIL;
            ctx.strokeStyle = 'hsla(' + hh + ',80%,' + (45 + fade * 25).toFixed(0) + '%,' + (0.12 + fade * 0.55).toFixed(2) + ')';
            ctx.beginPath();
            ctx.moveTo(hist[i][iOld][0], hist[i][iOld][1]);
            ctx.lineTo(hist[i][iNew][0], hist[i][iNew][1]);
            ctx.stroke();
        }

        // Bright head
        ctx.fillStyle = 'hsla(' + hh + ',85%,72%,0.9)';
        ctx.beginPath();
        ctx.arc(nx, ny, 1.6, 0, 6.2832);
        ctx.fill();
    }

    ctx.globalAlpha = 0.75;
    ctx.fillStyle = '#cfd8ff';
    ctx.font = '13px monospace';
    ctx.fillText('flow field — ' + PARTICLES + ' particles in a sine field', 14, h - 14);
    ctx.globalAlpha = 1;

    requestAnimationFrame(draw);
}

console.log('flowfield — particle advection');
requestAnimationFrame(draw);