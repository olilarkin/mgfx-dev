// FIREWORKS — rockets launch from the ground on their own timer, climb with a
// spark trail, then burst into gravity-driven shells of coloured stars.
// Everything is procedural; no assets, no audio.
//
// Controls (optional):
//   Click        launch a rocket toward the cursor
//   Space        five-rocket volley
//   H            hide / show the help line
// The show runs by itself with no input at all.

const TAU = Math.PI * 2;

// ---------------------------------------------------------------- palette ---
// Deep night sky plus firework shells, as [r,g,b] triples.
const BG = [7, 9, 24];
const SHELL_COLORS = [
    [255, 214, 130],  // gold
    [120, 220, 255],  // ice blue
    [255, 110, 190],  // magenta
    [150, 255, 160],  // lime
    [255, 150, 90],   // orange
    [235, 240, 255],  // silver white
];

// Pre-rendered rgba strings on a fixed alpha grid: no string churn per frame.
const STEPS = 32;
function rampOf(r, g, b) {
    const out = new Array(STEPS);
    for (let i = 0; i < STEPS; i++) out[i] = 'rgba(' + r + ',' + g + ',' + b + ',' + (i / (STEPS - 1)).toFixed(3) + ')';
    return out;
}
const RAMPS = SHELL_COLORS.map((c) => rampOf(c[0], c[1], c[2]));
const WHITE = rampOf(255, 250, 235);
function rampIndex(c) { return (Math.random() * RAMPS.length) | 0; }
function aIdx(a) { const i = (a * STEPS) | 0; return i < 0 ? 0 : (i >= STEPS ? STEPS - 1 : i); }

// ------------------------------------------------------------------ state ---
let T = 0;
let lastNow = null;
let showHud = true;
let nextLaunch = 0.15;

// Pooled objects, swap-removed when dead — no per-frame allocation.
const rockets = [];
const sparks = [];
const MAX_SPARKS = 2600;

function launch(tx, ty) {
    const w = canvas.width, h = canvas.height;
    const x = tx === undefined ? w * (0.15 + Math.random() * 0.7) : tx;
    const targetY = ty === undefined ? h * (0.16 + Math.random() * 0.38) : ty;
    rockets.push({
        x: x, y: h - 6, px: x, py: h - 6,
        vx: (Math.random() - 0.5) * 40,
        vy: -Math.sqrt(2 * 620 * (h - 6 - targetY)) - 60,
        ramp: RAMPS[rampIndex()],
        sparkT: 0,
    });
}

function explode(r) {
    const n = 90 + (Math.random() * 60) | 0;
    const speed = 150 + Math.random() * 190;
    const crackle = Math.random() < 0.35;
    for (let i = 0; i < n && sparks.length < MAX_SPARKS; i++) {
        const a = (i / n) * TAU + Math.random() * 0.2;
        const v = speed * (0.55 + Math.random() * 0.5);
        sparks.push({
            x: r.x, y: r.y, px: r.x, py: r.y,
            vx: Math.cos(a) * v, vy: Math.sin(a) * v,
            life: 1.5 + Math.random() * 1.5, max: 0,
            ramp: r.ramp, size: 2 + Math.random() * 1.8,
            tw: 8 + Math.random() * 18, crackle: crackle && i % 3 === 0,
        });
        sparks[sparks.length - 1].max = sparks[sparks.length - 1].life;
    }
    // A few bright white stragglers for the crackle effect.
    if (crackle) {
        for (let i = 0; i < 12 && sparks.length < MAX_SPARKS; i++) {
            const a = Math.random() * TAU, v = speed * Math.random();
            sparks.push({
                x: r.x, y: r.y, px: r.x, py: r.y,
                vx: Math.cos(a) * v, vy: Math.sin(a) * v,
                life: 0.4 + Math.random() * 0.5, max: 0.9,
                ramp: WHITE, size: 1.2, tw: 30, crackle: true,
            });
        }
    }
}

function step(dt) {
    // Auto launcher keeps the show going forever.
    nextLaunch -= dt;
    if (nextLaunch <= 0) {
        launch();
        if (Math.random() < 0.3) launch();
        nextLaunch = 0.28 + Math.random() * 0.5;
    }

    for (let i = rockets.length - 1; i >= 0; i--) {
        const r = rockets[i];
        r.px = r.x; r.py = r.y;
        r.vy += 620 * dt;
        r.x += r.vx * dt;
        r.y += r.vy * dt;
        // Trail sparks while climbing.
        r.sparkT -= dt;
        if (r.sparkT <= 0 && sparks.length < MAX_SPARKS) {
            r.sparkT = 0.02;
            sparks.push({
                x: r.x, y: r.y, px: r.x, py: r.y + 2,
                vx: (Math.random() - 0.5) * 24, vy: 30 + Math.random() * 40,
                life: 0.25 + Math.random() * 0.2, max: 0.45,
                ramp: WHITE, size: 1, tw: 0, crackle: false,
            });
        }
        if (r.vy >= -30) {           // apex reached: burst
            explode(r);
            rockets[i] = rockets[rockets.length - 1];
            rockets.pop();
        }
    }

    for (let i = sparks.length - 1; i >= 0; i--) {
        const p = sparks[i];
        p.life -= dt;
        if (p.life <= 0) {
            sparks[i] = sparks[sparks.length - 1];
            sparks.pop();
            continue;
        }
        p.px = p.x; p.py = p.y;
        const drag = p.crackle ? 0.9 : 0.985;
        p.vx *= drag; p.vy = p.vy * drag + 150 * dt;
        p.x += p.vx * dt;
        p.y += p.vy * dt;
    }
}

// ---------------------------------------------------------------- render ----
function render() {
    const w = canvas.width, h = canvas.height;
    ctx.globalCompositeOperation = 'source-over';
    ctx.globalAlpha = 1;
    ctx.fillStyle = 'rgb(' + BG[0] + ',' + BG[1] + ',' + BG[2] + ')';
    ctx.fillRect(0, 0, w, h);

    // Faint horizon glow so the ground line is not pure void.
    ctx.fillStyle = 'rgba(40,34,70,0.5)';
    ctx.fillRect(0, h - 3, w, 3);

    ctx.globalCompositeOperation = 'lighter';
    ctx.lineCap = 'round';

    // Rocket trails.
    ctx.lineWidth = 2;
    for (const r of rockets) {
        ctx.strokeStyle = r.ramp[26];
        ctx.beginPath();
        ctx.moveTo(r.px, r.py);
        ctx.lineTo(r.x, r.y);
        ctx.stroke();
    }

    // Stars as short motion streaks (cheap trails, no accumulation buffer).
    for (const p of sparks) {
        const f = p.life / p.max;
        let a = f * Math.sqrt(f);
        if (p.tw > 0) a *= 0.55 + 0.45 * Math.sin(T * p.tw + p.x);
        ctx.strokeStyle = p.ramp[aIdx(a)];
        ctx.lineWidth = p.size;
        ctx.beginPath();
        ctx.moveTo(p.px, p.py);
        ctx.lineTo(p.x, p.y);
        ctx.stroke();
    }

    ctx.globalCompositeOperation = 'source-over';
    if (showHud) {
        ctx.font = '12px monospace';
        ctx.fillStyle = 'rgba(200,205,235,0.75)';
        ctx.fillText('FIREWORKS — click: launch · space: volley · H: hud', 14, h - 14);
    }
}

// ----------------------------------------------------------------- frame ----
let warmed = false;
function frame() {
    const now = performance.now() / 1000;
    if (lastNow === null) lastNow = now;
    let dt = now - lastNow;
    lastNow = now;
    if (dt > 0.05) dt = 0.05;
    if (dt < 0) dt = 0;
    T += dt;
    // Pre-warm on the first real frame (canvas has its true size then):
    // fast-forward a few seconds so frame 1 is already a rich sky.
    if (!warmed) {
        warmed = true;
        for (let i = 0; i < 300; i++) step(1 / 60);
    }
    step(dt);
    render();
    requestAnimationFrame(frame);
}

// --------------------------------------------------------------- events -----
canvas.addEventListener('mousedown', (e) => {
    launch(e.clientX, Math.max(40, e.clientY));
});

canvas.addEventListener('keydown', (e) => {
    const k = (e.key || '').toLowerCase();
    if (k === ' ') {
        for (let i = 0; i < 5; i++) launch();
    } else if (k === 'h') {
        showHud = !showHud;
    }
});

// ----------------------------------------------------------------- start ----
postprocess.addEffect('bloom', { threshold: 0.3, intensity: 0.85, blurPasses: 3 });
console.log('pfireworks — Fireworks Over the Harbour');
requestAnimationFrame(frame);