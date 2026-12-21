// Phyllotaxis — a sunflower spiral of seeds grown with the golden angle.
// Seeds sprout continuously from the centre, each pushed outward along
// θ = i·137.5°, coloured by an index-driven hue ramp and given a gentle
// travelling pulse. Fully autonomous: no input needed, resize-safe.

const TAU = Math.PI * 2;
const GOLDEN = Math.PI * (3 - Math.sqrt(5)); // ~137.5°

// Palette
const BG = '#0d1021';
const HUE_BASE = 190;    // cyan-teal start
const HUE_SPAN = 140;    // sweep across the seed index
const SEED_START = 260;  // seeds present on frame 1
const SEED_MAX = 2200;   // growth cap
const GROWTH_PER_SEC = 420;

let t = 0;
let last = null;
let seeds = SEED_START;

function draw() {
    const w = canvas.width, h = canvas.height;
    const now = performance.now() / 1000;
    if (last === null) last = now;
    let dt = now - last;
    last = now;
    if (dt < 0) dt = 0;
    if (dt > 0.05) dt = 0.05;
    t += dt;

    if (seeds < SEED_MAX) seeds = Math.min(SEED_MAX, seeds + GROWTH_PER_SEC * dt);

    ctx.fillStyle = BG;
    ctx.fillRect(0, 0, w, h);

    const cx = w / 2, cy = h / 2;
    const spacing = Math.min(w, h) / 108;
    const spin = t * 0.12;
    const n = Math.floor(seeds);

    for (let i = 0; i < n; i++) {
        const a = i * GOLDEN + spin;
        const rad = spacing * Math.sqrt(i);
        const x = cx + Math.cos(a) * rad;
        const y = cy + Math.sin(a) * rad;

        // Travelling pulse rippling out from the centre
        const pulse = 0.62 + 0.38 * Math.sin(i * 0.045 - t * 2.2);
        const r = spacing * 0.46 * pulse;
        if (r <= 0.2) continue;

        const hue = (HUE_BASE + (i / SEED_MAX) * HUE_SPAN + t * 6) % 360;
        const light = 42 + 22 * (i / SEED_MAX);
        ctx.fillStyle = 'hsl(' + hue.toFixed(1) + ',72%,' + light.toFixed(1) + '%)';
        ctx.beginPath();
        ctx.arc(x, y, r, 0, TAU);
        ctx.fill();
    }

    // Title
    ctx.globalAlpha = 0.75;
    ctx.fillStyle = '#cfd8ff';
    ctx.font = '13px monospace';
    ctx.fillText('phyllotaxis — golden-angle growth · ' + n + ' seeds', 14, h - 14);
    ctx.globalAlpha = 1;

    requestAnimationFrame(draw);
}

console.log('phyllotaxis — sunflower spiral');
requestAnimationFrame(draw);