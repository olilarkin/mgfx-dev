// Circle Packing — randomly placed, non-overlapping circles that grow
// until they touch a neighbour or hit the boundary. Packing runs
// incrementally: a few candidate attempts per frame, so the field fills in
// organically instead of one heavy pass. Colours come from a size-based
// palette ramp. Autonomous, resize-safe (re-seeds on size change).

const TAU = Math.PI * 2;
const BG = '#101418';
const ATTEMPTS_PER_FRAME = 14;
const MAX_CIRCLES = 260;
const MIN_R = 2;
const MAX_R = 46;

// Size ramp: small -> large
const RAMP = ['#264653', '#2a9d8f', '#e9c46a', '#f4a261', '#e76f51'];

let t = 0;
let last = null;
let circles = [];
let seedW = 0, seedH = 0;

function rampColor(f) {
    const x = Math.max(0, Math.min(0.999, f)) * (RAMP.length - 1);
    const i = Math.floor(x);
    const j = Math.min(RAMP.length - 1, i + 1);
    const k = x - i;
    const a = hexRgb(RAMP[i]), b = hexRgb(RAMP[j]);
    return 'rgb(' + Math.round(a[0] + (b[0] - a[0]) * k) + ',' +
                    Math.round(a[1] + (b[1] - a[1]) * k) + ',' +
                    Math.round(a[2] + (b[2] - a[2]) * k) + ')';
}

function hexRgb(hex) {
    return [parseInt(hex.slice(1, 3), 16), parseInt(hex.slice(3, 5), 16), parseInt(hex.slice(5, 7), 16)];
}

function tryPlace(w, h) {
    const x = MIN_R + Math.random() * (w - 2 * MIN_R);
    const y = MIN_R + Math.random() * (h - 2 * MIN_R);
    // Bound by canvas edges
    let r = Math.min(x, y, w - x, h - y) - 1;
    r = Math.min(r, MAX_R);
    if (r < MIN_R) return false;
    // Bound by existing circles
    for (let i = 0; i < circles.length; i++) {
        const c = circles[i];
        const dx = x - c.x, dy = y - c.y;
        const d = Math.sqrt(dx * dx + dy * dy) - c.r - 1.5;
        if (d < r) r = d;
        if (r < MIN_R) return false;
    }
    circles.push({ x: x, y: y, r: r, born: t });
    return true;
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

    if (w !== seedW || h !== seedH) {
        seedW = w; seedH = h;
        circles = [];
    }

    if (circles.length < MAX_CIRCLES) {
        for (let k = 0; k < ATTEMPTS_PER_FRAME; k++) tryPlace(w, h);
    }

    ctx.fillStyle = BG;
    ctx.fillRect(0, 0, w, h);

    const maxR = MAX_R;
    for (let i = 0; i < circles.length; i++) {
        const c = circles[i];
        // Ease-in growth so new circles pop rather than appear full size
        const age = Math.min(1, (t - c.born) / 0.6);
        const rr = c.r * (0.2 + 0.8 * (1 - Math.pow(1 - age, 3)));
        ctx.fillStyle = rampColor(c.r / maxR);
        ctx.globalAlpha = 0.9;
        ctx.beginPath();
        ctx.arc(c.x, c.y, rr, 0, TAU);
        ctx.fill();
        ctx.globalAlpha = 0.5;
        ctx.strokeStyle = '#dfe8ee';
        ctx.lineWidth = 1;
        ctx.stroke();
    }
    ctx.globalAlpha = 1;

    ctx.globalAlpha = 0.75;
    ctx.fillStyle = '#cfd8ff';
    ctx.font = '13px monospace';
    ctx.fillText('circle packing — ' + circles.length + ' circles, grown per frame', 14, h - 14);
    ctx.globalAlpha = 1;

    requestAnimationFrame(draw);
}

console.log('circles — incremental packing');
requestAnimationFrame(draw);