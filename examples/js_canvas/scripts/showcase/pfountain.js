// FOUNTAIN — a triple-arm water fountain in a dark plaza. Droplets are
// pooled ballistic particles; the jets pulse, and mist particles drift up
// from the basin. Mouse drag moves the fountain's aim.
//
// Controls (optional):
//   Move mouse   aim the jets (default: slow automatic sweep)
//   Click        burst — all three jets fire at full pressure
//   H            hide / show the help line
// Runs by itself with no input.

const TAU = Math.PI * 2;

// ---------------------------------------------------------------- palette ---
const BG = [8, 12, 22];
const WATER = [110, 190, 255];
const MIST = [170, 220, 255];
const BASIN = [30, 44, 70];

const STEPS = 24;
function rampOf(c) {
    const out = new Array(STEPS);
    for (let i = 0; i < STEPS; i++) out[i] = 'rgba(' + c[0] + ',' + c[1] + ',' + c[2] + ',' + (i / (STEPS - 1)).toFixed(3) + ')';
    return out;
}
const WATER_RAMP = rampOf(WATER);
const MIST_RAMP = rampOf(MIST);
function aIdx(a) { const i = (a * STEPS) | 0; return i < 0 ? 0 : (i >= STEPS ? STEPS - 1 : i); }

// ------------------------------------------------------------------ state ---
let T = 0;
let lastNow = null;
let showHud = true;
let aimX = 0.5, aimY = 0.5;      // normalized aim target
let autoAim = true;
let boost = 0;                    // click burst pressure 0..1

const N = 1800;                   // pooled droplets
const px = new Float32Array(N), py = new Float32Array(N);
const vx = new Float32Array(N), vy = new Float32Array(N);
const life = new Float32Array(N);
const maxLife = new Float32Array(N);
const sz = new Float32Array(N);
let nAlive = 0;

const NM = 220;                   // pooled mist motes
const mx = new Float32Array(NM), my = new Float32Array(NM);
const mvx = new Float32Array(NM), mvy = new Float32Array(NM);
const mlife = new Float32Array(NM);
let nmAlive = 0;

function emitter() {
    const w = canvas.width, h = canvas.height;
    return { x: w * 0.5, y: h * 0.86 };
}

function spawnDrop(ex, ey, tx, ty, spread) {
    if (nAlive >= N) return;
    const i = nAlive++;
    const dx = tx - ex, dy = ty - ey;
    const d = Math.sqrt(dx * dx + dy * dy) + 1;
    // Ballistic-ish: aim with an upward bias so the arc peaks mid-flight.
    const speed = d * (1.15 + Math.random() * 0.25) * (1 + boost * 0.4);
    const nx = dx / d, ny = dy / d;
    vx[i] = nx * speed + (Math.random() - 0.5) * spread;
    vy[i] = ny * speed - d * (0.55 + Math.random() * 0.2) + (Math.random() - 0.5) * spread;
    px[i] = ex; py[i] = ey;
    maxLife[i] = life[i] = 1.4 + Math.random() * 1.6;
    sz[i] = 1 + Math.random() * 2.2;
}

function spawnMist(ex, ey) {
    if (nmAlive >= NM) return;
    const i = nmAlive++;
    mx[i] = ex + (Math.random() - 0.5) * 40;
    my[i] = ey - Math.random() * 10;
    mvx[i] = (Math.random() - 0.5) * 14;
    mvy[i] = -8 - Math.random() * 18;
    mlife[i] = 1.6 + Math.random() * 2.2;
}

let emitAcc = 0, mistAcc = 0;

function step(dt) {
    const w = canvas.width, h = canvas.height;
    const e = emitter();

    // Return to the automatic sweep after 4s of mouse stillness.
    if (!autoAim) {
        idleT += dt;
        if (idleT > 4) autoAim = true;
    }

    // Aim: automatic sweep unless the mouse is moving things.
    let tx, ty;
    if (autoAim) {
        tx = w * (0.5 + Math.sin(T * 0.4) * 0.3);
        ty = h * (0.25 + Math.sin(T * 0.27 + 1.3) * 0.12);
    } else {
        tx = aimX * w; ty = aimY * h;
    }

    // Three jets fanning around the aim direction.
    const pressure = 1 + boost * 1.2 + Math.sin(T * 2.2) * 0.12;
    emitAcc += dt * 260 * pressure;
    const jets = 3;
    while (emitAcc >= 1) {
        emitAcc -= 1;
        const j = (Math.random() * jets) | 0;
        const off = (j - 1) * 0.16;
        const ca = Math.cos(off), sa = Math.sin(off);
        const jx = e.x + (tx - e.x) * 0.06 * ca - (ty - e.y) * 0.06 * sa;
        const jy = e.y + (tx - e.x) * 0.06 * sa + (ty - e.y) * 0.06 * ca;
        spawnDrop(jx, jy, tx + (Math.random() - 0.5) * 30, ty + (Math.random() - 0.5) * 30, 40);
    }
    mistAcc += dt * 26;
    while (mistAcc >= 1) { mistAcc -= 1; spawnMist(e.x, e.y); }
    boost = Math.max(0, boost - dt * 1.6);

    // Integrate droplets with gravity; swap-remove dead ones.
    const g = 620;
    const floor = h * 0.9;
    for (let i = 0; i < nAlive; i++) {
        life[i] -= dt;
        vy[i] += g * dt;
        px[i] += vx[i] * dt;
        py[i] += vy[i] * dt;
        if (life[i] <= 0 || py[i] > floor + 30 || px[i] < -20 || px[i] > w + 20) {
            nAlive--;
            px[i] = px[nAlive]; py[i] = py[nAlive];
            vx[i] = vx[nAlive]; vy[i] = vy[nAlive];
            life[i] = life[nAlive]; maxLife[i] = maxLife[nAlive];
            sz[i] = sz[nAlive];
            i--;
        }
    }
    for (let i = 0; i < nmAlive; i++) {
        mlife[i] -= dt;
        mx[i] += mvx[i] * dt + Math.sin(T * 2 + i) * 8 * dt;
        my[i] += mvy[i] * dt;
        if (mlife[i] <= 0) {
            nmAlive--;
            mx[i] = mx[nmAlive]; my[i] = my[nmAlive];
            mvx[i] = mvx[nmAlive]; mvy[i] = mvy[nmAlive];
            mlife[i] = mlife[nmAlive];
            i--;
        }
    }
}

// ----------------------------------------------------------------- render ---
function render() {
    const w = canvas.width, h = canvas.height;
    const e = emitter();

    ctx.globalCompositeOperation = 'source-over';
    ctx.globalAlpha = 1;
    ctx.fillStyle = 'rgb(' + BG[0] + ',' + BG[1] + ',' + BG[2] + ')';
    ctx.fillRect(0, 0, w, h);

    // Plaza floor + basin.
    ctx.fillStyle = 'rgba(16,22,38,1)';
    ctx.fillRect(0, h * 0.9, w, h * 0.1);
    ctx.fillStyle = 'rgb(' + BASIN + ')';
    ctx.beginPath();
    ctx.ellipse(e.x, e.y + 6, 52, 12, 0, 0, TAU);
    ctx.fill();
    ctx.fillStyle = 'rgba(60,110,170,0.5)';
    ctx.beginPath();
    ctx.ellipse(e.x, e.y + 4, 40, 8, 0, 0, TAU);
    ctx.fill();

    ctx.globalCompositeOperation = 'lighter';
    ctx.lineCap = 'round';

    // Mist first (behind droplets).
    for (let i = 0; i < nmAlive; i++) {
        const f = mlife[i] / 2.4;
        ctx.fillStyle = MIST_RAMP[aIdx(Math.min(1, f) * 0.14)];
        ctx.beginPath();
        ctx.arc(mx[i], my[i], 7 + (1 - f) * 12, 0, TAU);
        ctx.fill();
    }

    // Droplets as short velocity streaks.
    ctx.lineWidth = 1.6;
    for (let i = 0; i < nAlive; i++) {
        const f = life[i] / maxLife[i];
        ctx.strokeStyle = WATER_RAMP[aIdx(Math.min(1, f * 1.4) * 0.8)];
        ctx.beginPath();
        ctx.moveTo(px[i] - vx[i] * 0.016, py[i] - vy[i] * 0.016);
        ctx.lineTo(px[i], py[i]);
        ctx.stroke();
    }
    ctx.globalCompositeOperation = 'source-over';

    // Nozzle glow.
    ctx.fillStyle = 'rgba(140,200,255,' + (0.5 + boost * 0.4).toFixed(2) + ')';
    ctx.beginPath();
    ctx.arc(e.x, e.y, 5 + boost * 4, 0, TAU);
    ctx.fill();

    if (showHud) {
        ctx.font = '12px monospace';
        ctx.fillStyle = 'rgba(200,225,255,0.65)';
        ctx.fillText('FOUNTAIN — move: aim · click: burst · H: hud', 14, h - 12);
    }
}

// ------------------------------------------------------------------- frame ---
let warmed = false;
function frame() {
    const now = performance.now() / 1000;
    if (lastNow === null) lastNow = now;
    let dt = now - lastNow;
    lastNow = now;
    if (dt > 0.05) dt = 0.05;
    if (dt < 0) dt = 0;
    T += dt;
    // Pre-warm on the first real frame so the jets are already arcing.
    if (!warmed) {
        warmed = true;
        for (let i = 0; i < 240; i++) step(1 / 60);
    }
    step(dt);
    render();
    requestAnimationFrame(frame);
}

// ------------------------------------------------------------------ events ---
let idleT = 0;   // seconds of mouse stillness; after 4s resume auto sweep
canvas.addEventListener('mousemove', (e) => {
    aimX = e.clientX / Math.max(1, canvas.width);
    aimY = e.clientY / Math.max(1, canvas.height);
    autoAim = false;
    idleT = 0;
});
canvas.addEventListener('mousedown', () => { boost = 1; });
canvas.addEventListener('keydown', (e) => {
    if ((e.key || '').toLowerCase() === 'h') showHud = !showHud;
});

// ------------------------------------------------------------------- start ---
console.log('pfountain — Plaza Fountain Nocturne');
requestAnimationFrame(frame);