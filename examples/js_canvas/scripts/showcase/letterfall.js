// ============================================================================
// letterfall — Letterfall
// A rain of falling glyphs: columns of deterministic pseudo-random characters
// stream down the screen, each column with its own speed and brightness ramp,
// the leading glyph flaring white. Bounded pass (~35 columns x 13 glyphs).
//
// Controls: none — the rain runs on its own from frame one.
//           Cmd/Ctrl+R reloads the script.
// ============================================================================

console.log('letterfall — Letterfall');

// ----------------------------------------------------------------- palette ---

const BG = '#050b10';
const HEAD = '#eafff5';
const TRAIL = ['#0e3f38', '#12594e', '#187a68', '#1f9c85', '#2ec4a6'];
const CAPTION = 'rgba(160,220,200,0.55)';
const GLYPHS = 'ABCDEFGHKLMNPRSTUVWXYZ0123456789#%$&*+<>=?~^';
const COL_W = 26;
const ROW_H = 22;
const TRAIL_LEN = 13;

// ------------------------------------------------------------------ state ---

let time = 0;
let lastNow = performance.now();

// Deterministic hash -> [0,1), stable across frames for a given (col,row,tick)
function hash(a, b, c) {
    const n = Math.sin(a * 127.1 + b * 311.7 + c * 74.7) * 43758.5453;
    return n - Math.floor(n);
}

// ----------------------------------------------------------------- render ---

function render(t) {
    const w = canvas.width, h = canvas.height;

    ctx.fillStyle = BG;
    ctx.fillRect(0, 0, w, h);

    const cols = Math.ceil(w / COL_W);
    const span = h + TRAIL_LEN * ROW_H;
    const tick = Math.floor(t * 6); // glyph flicker rate

    ctx.font = '700 18px monospace';
    ctx.textAlign = 'center';
    ctx.textBaseline = 'middle';

    for (let c = 0; c < cols; c++) {
        const speed = 60 + hash(c, 7, 1) * 140; // px/s per column
        const x = c * COL_W + COL_W * 0.5;
        const headY = ((t * speed + hash(c, 3, 2) * span) % span) - TRAIL_LEN * ROW_H;

        for (let r = 0; r < TRAIL_LEN; r++) {
            const y = headY - r * ROW_H;
            if (y < -ROW_H || y > h + ROW_H) continue;

            if (r === 0) {
                ctx.fillStyle = HEAD;
            } else {
                const fade = 1 - r / TRAIL_LEN;
                ctx.fillStyle = TRAIL[Math.min(TRAIL.length - 1, Math.floor(fade * TRAIL.length))];
            }

            const g = GLYPHS[Math.floor(hash(c, r + tick * 0.13, c) * GLYPHS.length)];
            ctx.fillText(g, x, y);
        }
    }

    // Caption
    ctx.font = '400 12px monospace';
    ctx.textAlign = 'left';
    ctx.textBaseline = 'alphabetic';
    ctx.fillStyle = CAPTION;
    ctx.fillText('letterfall — glyphs stream, no input needed', 14, h - 12);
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