// FLOW FIELD — a few thousand particles advected through a time-varying
// analytic vector field (layered sine "noise"). Each particle draws a motion
// streak along its recent velocity, additive, so the field reads as flowing
// silk.
//
// Controls (optional):
//   Hold mouse   attractor pulls the flow toward the cursor
//   C            clear trails
//   R            reseed particles
// Runs by itself with no input.

const TAU = Math.PI * 2;

// ---------------------------------------------------------------- palette ---
const BG = [6, 8, 16];
const COLORS = [
    [80, 220, 255],    // cyan
    [255, 90, 200],    // magenta
    [150, 120, 255],   // violet
    [90, 255, 190],    // mint
];

// Pre-rendered rgba strings on an alpha grid: no per-frame string churn.
const STEPS = 24;
const RAMPS = COLORS.map((c) => {
    const out = new Array(STEPS);
    for (let i = 0; i < STEPS; i++) out[i] = 'rgba(' + c[0] + ',' + c[1] + ',' + c[2] + ',' + (i / (STEPS - 1)).toFixed(3) + ')';
    return out;
});
function aIdx(a) { const i = (a * STEPS) | 0; return i < 0 ? 0 : (i >= STEPS ? STEPS - 1 : i); }

// ------------------------------------------------------------------ state ---
let T = 0;
let lastNow = null;
let mouseX = 0, mouseY = 0, mouseDown = false;
let scale = 0.004;          // field spatial frequency
let fieldSeed = Math.random() * 100;

const N = 1600;
// Pooled particle objects; fields are reassigned in place, never per frame.
const px = new Float32Array(N), py = new Float32Array(N);
const ox = new Float32Array(N), oy = new Float32Array(N);
const life = new Float32Array(N);
const col = new Uint8Array(N);
const spd = new Float32Array(N);

function reseed(i) {
    px[i] = ox[i] = Math.random() * canvas.width;
    py[i] = oy[i] = Math.random() * canvas.height;
    life[i] = 2 + Math.random() * 5;
    col[i] = (Math.random() * COLORS.length) | 0;
    spd[i] = 40 + Math.random() * 90;
}

function seedAll() {
    for (let i = 0; i < N; i++) reseed(i);
}

// Analytic pseudo-noise field: a sum of sines with cross terms. Cheap,
// smooth, deterministic, and evolves with time.
let fvX = 0, fvY = 0;
function field(x, y, t) {
    const s = fieldSeed;
    const a = Math.sin(x * scale + t * 0.35 + s) + Math.sin(y * scale * 1.7 - t * 0.22);
    const b = Math.cos(y * scale - t * 0.3 + s * 2) + Math.cos((x + y) * scale * 0.6 + t * 0.18);
    const ang = (a + b) * 1.35;
    fvX = Math.cos(ang);
    fvY = Math.sin(ang);
}

// ----------------------------------------------------------------- update ---
function step(dt) {
    const w = canvas.width, h = canvas.height;
    for (let i = 0; i < N; i++) {
        life[i] -= dt;
        if (life[i] <= 0 || px[i] < -4 || px[i] > w + 4 || py[i] < -4 || py[i] > h + 4) {
            reseed(i);
            continue;
        }
        ox[i] = px[i]; oy[i] = py[i];
        field(px[i], py[i], T);
        let vx = fvX * spd[i], vy = fvY * spd[i];
        if (mouseDown) {
            const dx = mouseX - px[i], dy = mouseY - py[i];
            const d = Math.sqrt(dx * dx + dy * dy) + 30;
            vx += (dx / d) * 26000 / d;
            vy += (dy / d) * 26000 / d;
        }
        vxv[i] = vx; vyv[i] = vy;
        px[i] += vx * dt;
        py[i] += vy * dt;
    }
}

// ----------------------------------------------------------------- render ---
// The runtime clears to transparent each frame, so trails are drawn
// explicitly: each particle leaves a streak along its recent velocity.
const vxv = new Float32Array(N), vyv = new Float32Array(N);
const TRAIL = 0.14;   // seconds of motion the streak covers

function render() {
    const w = canvas.width, h = canvas.height;
    ctx.globalCompositeOperation = 'source-over';
    ctx.globalAlpha = 1;
    ctx.fillStyle = 'rgb(' + BG[0] + ',' + BG[1] + ',' + BG[2] + ')';
    ctx.fillRect(0, 0, w, h);

    ctx.globalCompositeOperation = 'lighter';
    ctx.lineCap = 'round';
    ctx.lineWidth = 1.4;
    for (let i = 0; i < N; i++) {
        const a = Math.min(1, life[i] * 0.8) * 0.55;
        ctx.strokeStyle = RAMPS[col[i]][aIdx(a)];
        ctx.beginPath();
        ctx.moveTo(px[i] - vxv[i] * TRAIL, py[i] - vyv[i] * TRAIL);
        ctx.lineTo(px[i], py[i]);
        ctx.stroke();
    }

    if (mouseDown) {
        ctx.strokeStyle = 'rgba(255,255,255,0.35)';
        ctx.lineWidth = 1;
        ctx.beginPath();
        ctx.arc(mouseX, mouseY, 18 + 6 * Math.sin(T * 6), 0, TAU);
        ctx.stroke();
    }
    ctx.globalCompositeOperation = 'source-over';
}

// ------------------------------------------------------------------- frame ---
function frame() {
    const now = performance.now() / 1000;
    if (lastNow === null) lastNow = now;
    let dt = now - lastNow;
    lastNow = now;
    if (dt > 0.05) dt = 0.05;
    if (dt < 0) dt = 0;
    T += dt;
    step(dt);
    render();
    requestAnimationFrame(frame);
}

// ------------------------------------------------------------------ events ---
canvas.addEventListener('mousemove', (e) => { mouseX = e.clientX; mouseY = e.clientY; });
canvas.addEventListener('mousedown', () => { mouseDown = true; });
canvas.addEventListener('mouseup', () => { mouseDown = false; });
canvas.addEventListener('blur', () => { mouseDown = false; });

canvas.addEventListener('keydown', (e) => {
    const k = (e.key || '').toLowerCase();
    if (k === 'c') {
        ctx.globalCompositeOperation = 'source-over';
        ctx.globalAlpha = 1;
        ctx.fillStyle = 'rgb(' + BG[0] + ',' + BG[1] + ',' + BG[2] + ')';
        ctx.fillRect(0, 0, canvas.width, canvas.height);
    } else if (k === 'r') {
        fieldSeed = Math.random() * 100;
        seedAll();
    }
});

// ------------------------------------------------------------------- start ---
console.log('pflowfield — Silk Currents');
seedAll();
// Solid first paint so trails start from black, not the default canvas.
ctx.fillStyle = 'rgb(' + BG[0] + ',' + BG[1] + ',' + BG[2] + ')';
ctx.fillRect(0, 0, canvas.width, canvas.height);
requestAnimationFrame(frame);