// ============================================================================
// word_spiral — Word Spiral
// A phyllotaxis spiral of short words: each slot holds a word from a fixed
// list, coloured by golden-angle hue, scaling with its radius; the whole
// spiral rotates slowly and breathes, words fading in as they reach the rim.
//
// Controls: none — the spiral turns on its own from frame one.
//           Cmd/Ctrl+R reloads the script.
// ============================================================================

console.log('word_spiral — Word Spiral');

// ----------------------------------------------------------------- palette ---

const BG = '#0d1117';
const WORDS = ['ink', 'type', 'glyph', 'serif', 'sans', 'kern', 'lead', 'page',
    'form', 'line', 'word', 'text', 'font', 'mark', 'rule', 'bold'];

// ------------------------------------------------------------------ state ---

let time = 0;
let lastNow = performance.now();
const GOLDEN = Math.PI * (3 - Math.sqrt(5)); // golden angle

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

function render(t) {
    const w = canvas.width, h = canvas.height;
    const cx = w / 2, cy = h / 2;
    const maxR = Math.min(w, h) * 0.46;

    ctx.fillStyle = BG;
    ctx.fillRect(0, 0, w, h);

    // Bounded slot count keeps the pass cheap.
    const SLOTS = 90;
    const spread = maxR / Math.sqrt(SLOTS);
    const rot = t * 0.12;
    const breathe = 1 + 0.04 * Math.sin(t * 0.8);

    ctx.textAlign = 'center';
    ctx.textBaseline = 'middle';

    for (let i = 0; i < SLOTS; i++) {
        const r = spread * Math.sqrt(i) * breathe;
        if (r > maxR) break;
        const a = i * GOLDEN + rot;
        const x = cx + Math.cos(a) * r;
        const y = cy + Math.sin(a) * r;

        // Size grows with radius; fade near centre and rim.
        const rf = r / maxR;
        const size = Math.max(9, (10 + rf * 26) * Math.min(1, w / 900));
        const alpha = Math.min(1, rf * 4) * Math.min(1, (1 - rf) * 6 + 0.25);
        if (alpha <= 0.02) continue;

        const word = WORDS[i % WORDS.length];
        const hue = (i * 137.508 + t * 12) % 360;

        ctx.font = (i % 3 === 0 ? '700 ' : '400 ') + Math.round(size) + 'px sans-serif';
        ctx.fillStyle = rgba(hue, 0.7, 0.62, alpha);
        ctx.fillText(word, x, y);
    }

    // Title
    ctx.font = '700 ' + Math.round(Math.min(w * 0.03, 22)) + 'px monospace';
    ctx.fillStyle = 'rgba(255,255,255,0.5)';
    ctx.fillText('word_spiral', cx, h - 24);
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