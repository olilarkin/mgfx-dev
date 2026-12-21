// ============================================================================
// text_wave — Text Wave
// Five lines of hardcoded text ripple as travelling sine waves: each glyph
// bobs on its own phase, with hue cycling along the line and a mirrored ghost
// underneath. Bounded: 5 lines x ~40 glyphs.
//
// Controls: none — the waves run on their own from frame one.
//           Cmd/Ctrl+R reloads the script.
// ============================================================================

console.log('text_wave — Text Wave');

// ----------------------------------------------------------------- palette ---

const BG = '#101425';
const GHOST_ALPHA = 0.14;
const LINES = [
    'WAVES CARRY THE WORD',
    'SINE LETTERS DRIFTING',
    'TYPE THAT REFRACTION',
    'PHASE GIVES IT MOTION',
    'AMPLITUDE OF MEANING',
];
const LINE_COLORS = ['#4ecdc4', '#ffd166', '#ff6b6b', '#a55eea', '#45b7d1'];

// ------------------------------------------------------------------ state ---

let time = 0;
let lastNow = performance.now();

function hslToRgb(h, s, l) {
    const c = (1 - Math.abs(2 * l - 1)) * s;
    const hp = (((h % 360) + 360) % 360) / 60;
    const x = c * (1 - Math.abs((hp % 2) - 1));
    const m = l - c / 2;
    let r = 0, g = 0, b = 0;
    if (hp < 1) { r = c; g = x; }
    else if (hp < 2) { r = x; g = c; }
    else if (hp < 3) { g = c; b = x; }
    else if (hp < 4) { g = x; b = c; }
    else if (hp < 5) { r = x; b = c; }
    else { r = c; b = x; }
    return [r + m, g + m, b + m];
}

function rgba(h, s, l, a) {
    const [r, g, b] = hslToRgb(h, s, l);
    return 'rgba(' + Math.round(r * 255) + ',' + Math.round(g * 255) + ',' +
        Math.round(b * 255) + ',' + a + ')';
}

// Draw one line of text glyph-by-glyph riding a sine wave.
function drawWavyLine(text, yBase, size, colorHue, amp, t, ghost) {
    ctx.font = '700 ' + Math.round(size) + 'px sans-serif';
    ctx.textAlign = 'left';
    ctx.textBaseline = 'middle';

    // Measure once per line, then place glyph by glyph.
    let x = ctx.measureText('M').width * 0.5; // rough start offset
    const startX = (canvas.width - ctx.measureText(text).width) / 2;
    x = startX;

    for (let i = 0; i < text.length; i++) {
        const ch = text[i];
        const cw = ctx.measureText(ch).width;
        const phase = t * 2.2 + i * 0.35;
        const dy = Math.sin(phase) * amp;
        const rot = Math.cos(phase) * 0.10;
        const light = ghost ? 0.5 : 0.5 + 0.18 * Math.sin(phase);

        ctx.save();
        ctx.translate(x + cw / 2, yBase + dy);
        ctx.rotate(rot);
        ctx.fillStyle = ghost
            ? rgba(colorHue + i * 4, 0.7, 0.5, GHOST_ALPHA)
            : rgba(colorHue + i * 4, 0.75, light, 1);
        ctx.fillText(ch, -cw / 2, 0);
        ctx.restore();
        x += cw;
    }
}

function render(t) {
    const w = canvas.width, h = canvas.height;

    ctx.fillStyle = BG;
    ctx.fillRect(0, 0, w, h);

    const size = Math.min(w * 0.052, h * 0.085);
    const amp = size * 0.55;
    const gap = h / (LINES.length + 1.4);

    for (let li = 0; li < LINES.length; li++) {
        const y = gap * (li + 1);
        // Ghost reflection first (under), then the live line.
        drawWavyLine(LINES[li], y + size * 1.15, size, (li * 55 + t * 20) % 360, amp * 0.6, t, true);
        drawWavyLine(LINES[li], y, size, (li * 55 + t * 20) % 360, amp, t, false);
    }

    ctx.font = '400 12px monospace';
    ctx.textAlign = 'center';
    ctx.textBaseline = 'alphabetic';
    ctx.fillStyle = 'rgba(255,255,255,0.35)';
    ctx.fillText('text_wave — glyphs on sine phases', w / 2, h - 12);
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