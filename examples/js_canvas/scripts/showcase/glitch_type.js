// ============================================================================
// glitch_type — Glitch Type
// A big word torn apart by deterministic glitch bursts: RGB channel splits,
// horizontal slice displacement, and scanline flicker. Bursts are scheduled
// from a seeded hash so every run shows the same rhythm; between bursts the
// word rests clean with a slow chromatic shimmer.
//
// Controls: none — the glitches fire on their own from frame one.
//           Cmd/Ctrl+R reloads the script.
// ============================================================================

console.log('glitch_type — Glitch Type');

// ----------------------------------------------------------------- palette ---

const BG = '#08080c';
const WORD = 'SIGNAL';
const WHITE = '#f2f2f2';
const CH_R = '#ff2a4d';
const CH_C = '#2ad4ff';
const CAPTION = 'rgba(255,255,255,0.35)';

// ------------------------------------------------------------------ state ---

let time = 0;
let lastNow = performance.now();

// Deterministic hash -> [0,1)
function hash(n) {
    const x = Math.sin(n * 12.9898) * 43758.5453;
    return x - Math.floor(x);
}

// Draw the word in a colour, optionally clipped to horizontal slices that
// are displaced sideways during a burst.
function drawWord(text, cx, cy, size, color, burst, seed) {
    ctx.font = '900 ' + Math.round(size) + 'px sans-serif';
    ctx.textAlign = 'center';
    ctx.textBaseline = 'middle';

    if (burst <= 0.01) {
        ctx.fillStyle = color;
        ctx.fillText(text, cx, cy);
        return;
    }

    const w = canvas.width;
    const slices = 7;
    const sliceH = size * 1.25 / slices;
    const top = cy - size * 0.62;

    for (let s = 0; s < slices; s++) {
        const r = hash(seed + s * 7.3);
        // Only some slices tear; tear amount scales with burst.
        const tear = r < 0.55 * burst ? (hash(seed * 1.7 + s) - 0.5) * w * 0.12 * burst : 0;
        ctx.save();
        ctx.beginPath();
        ctx.rect(0, top + s * sliceH, w, sliceH);
        ctx.clip();
        ctx.fillStyle = color;
        ctx.fillText(text, cx + tear, cy);
        ctx.restore();
    }
}

function render(t) {
    const w = canvas.width, h = canvas.height;

    ctx.fillStyle = BG;
    ctx.fillRect(0, 0, w, h);

    // Burst schedule: bursts occupy ~0.5s windows every ~2.4s.
    const cycle = 2.4;
    const phase = t % cycle;
    let burst = 0;
    if (phase < 0.5) {
        // Sharp attack, fast decay, flickery envelope
        burst = Math.max(0, 1 - phase / 0.5);
        burst *= 0.6 + 0.4 * Math.sin(t * 60);
        if (burst < 0) burst = 0;
    }
    const seed = Math.floor(t / cycle) * 31.7;

    const size = Math.min(w * 0.18, h * 0.3);
    const cx = w / 2, cy = h * 0.44;

    // Idle chromatic shimmer (always a hint of split)
    const idle = 2.5 + Math.sin(t * 1.7) * 1.5;
    const split = idle + burst * size * 0.06;

    // Red and cyan channels behind, white body on top
    ctx.globalCompositeOperation = 'lighter';
    drawWord(WORD, cx - split, cy, size, CH_R, burst, seed + 1);
    drawWord(WORD, cx + split, cy, size, CH_C, burst, seed + 2);
    ctx.globalCompositeOperation = 'source-over';
    drawWord(WORD, cx, cy, size, WHITE, burst, seed);

    // Scanlines (bounded count)
    ctx.fillStyle = 'rgba(0,0,0,0.25)';
    const step = Math.max(3, Math.round(h / 160));
    for (let y = (Math.floor(t * 30) % step); y < h; y += step) {
        ctx.fillRect(0, y, w, 1);
    }

    // Status line
    ctx.font = '400 ' + Math.max(11, Math.round(h * 0.02)) + 'px monospace';
    ctx.textAlign = 'center';
    ctx.textBaseline = 'alphabetic';
    ctx.fillStyle = CAPTION;
    ctx.fillText('glitch_type — burst ' + (burst > 0.05 ? 'ACTIVE' : 'idle') + '  ·  channel split ' + split.toFixed(1) + 'px', w / 2, h - 26);
}

// ------------------------------------------------------------------ frame ---

function frame() {
    const now = performance.now();
    let dt = (now - lastNow) / 1000;
    lastNow = now;
    if (dt < 0) dt = 0;
    if (dt > 0.05) dt = 0.05;
    time += dt;
    render(time);
    requestAnimationFrame(frame);
}

requestAnimationFrame(frame);