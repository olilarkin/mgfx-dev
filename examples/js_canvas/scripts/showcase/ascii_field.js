// ============================================================================
// ascii_field — ASCII Field
// A field of ASCII characters whose density follows two drifting sine
// interference sources: characters brighten and swap glyph rank as the waves
// cross. Rendered as a bounded grid (~34 x 22 cells, monospace).
//
// Controls: none — the field evolves on its own from frame one.
//           Cmd/Ctrl+R reloads the script.
// ============================================================================

console.log('ascii_field — ASCII Field');

// ----------------------------------------------------------------- palette ---

const BG = '#0a0a12';
const RAMP = ' .:-=+*#%@';           // dark -> bright
const INK_NEAR = '#8ee6ff';
const INK_FAR = '#3a5f8f';

// ------------------------------------------------------------------ state ---

let time = 0;
let lastNow = performance.now();

function lerpColor(a, b, t) {
    // a, b: '#rrggbb'
    const ar = parseInt(a.slice(1, 3), 16), ag = parseInt(a.slice(3, 5), 16), ab = parseInt(a.slice(5, 7), 16);
    const br = parseInt(b.slice(1, 3), 16), bg = parseInt(b.slice(3, 5), 16), bb = parseInt(b.slice(5, 7), 16);
    const r = Math.round(ar + (br - ar) * t);
    const g = Math.round(ag + (bg - ag) * t);
    const bl = Math.round(ab + (bb - ab) * t);
    return 'rgb(' + r + ',' + g + ',' + bl + ')';
}

function render(t) {
    const w = canvas.width, h = canvas.height;

    ctx.fillStyle = BG;
    ctx.fillRect(0, 0, w, h);

    // Grid geometry: cell size from canvas, bounded cell counts.
    const cellW = 26, cellH = 30;
    const cols = Math.min(40, Math.floor(w / cellW));
    const rows = Math.min(26, Math.floor(h / cellH));
    const ox = (w - cols * cellW) / 2;
    const oy = (h - rows * cellH) / 2;

    // Two drifting wave sources
    const s1x = w * (0.3 + 0.18 * Math.sin(t * 0.4));
    const s1y = h * (0.4 + 0.15 * Math.cos(t * 0.31));
    const s2x = w * (0.7 + 0.16 * Math.cos(t * 0.27));
    const s2y = h * (0.6 + 0.17 * Math.sin(t * 0.36));
    const k = 0.055;

    ctx.font = '700 20px monospace';
    ctx.textAlign = 'center';
    ctx.textBaseline = 'middle';

    for (let gy = 0; gy < rows; gy++) {
        for (let gx = 0; gx < cols; gx++) {
            const px = ox + gx * cellW + cellW / 2;
            const py = oy + gy * cellH + cellH / 2;

            const d1 = Math.hypot(px - s1x, py - s1y);
            const d2 = Math.hypot(px - s2x, py - s2y);
            // Interference: sum of two circular waves
            let v = Math.sin(d1 * k - t * 2.0) + Math.sin(d2 * k - t * 1.6);
            v = (v + 2) / 4; // normalize to 0..1

            const rank = Math.min(RAMP.length - 1, Math.floor(v * RAMP.length));
            const ch = RAMP[rank];
            if (ch === ' ') continue;

            ctx.fillStyle = lerpColor(INK_FAR, INK_NEAR, v);
            ctx.fillText(ch, px, py);
        }
    }

    ctx.font = '400 12px monospace';
    ctx.textAlign = 'left';
    ctx.textBaseline = 'alphabetic';
    ctx.fillStyle = 'rgba(255,255,255,0.35)';
    ctx.fillText('ascii_field — two-source interference in glyphs', 14, h - 12);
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