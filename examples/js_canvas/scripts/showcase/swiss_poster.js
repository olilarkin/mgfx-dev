// ============================================================================
// swiss_poster — Swiss Poster
// An animated International-Typographic-Style poster: strict six-column
// grid, heavy headline block, a bold rule that breathes, and a red accent
// square that glides between grid cells on a beat. Fully composed from
// frame one; everything scales to the canvas.
//
// Controls: none — the poster's accents move on their own from frame one.
//           Cmd/Ctrl+R reloads the script.
// ============================================================================

console.log('swiss_poster — Swiss Poster');

// ----------------------------------------------------------------- palette ---

const PAPER = '#f4f1ea';
const INK = '#141414';
const ACCENT = '#e03c31';
const GRID = 'rgba(20,20,20,0.08)';
const HEADLINE = ['GRID', 'IS', 'FREEDOM'];
const SUBLINE = 'INTERNATIONAL TYPOGRAPHIC STYLE — STUDY NO. 7';

// ------------------------------------------------------------------ state ---

let time = 0;
let lastNow = performance.now();

// Smooth 0..1 ramp with ease-in-out over [a, b] seconds.
function ramp(t, a, b) {
    const x = Math.max(0, Math.min(1, (t - a) / (b - a)));
    return x * x * (3 - 2 * x);
}

function render(t) {
    const w = canvas.width, h = canvas.height;
    const m = Math.min(w, h) * 0.07;           // margin
    const gw = w - m * 2, gh = h - m * 2;      // grid area

    ctx.fillStyle = PAPER;
    ctx.fillRect(0, 0, w, h);

    // Column grid: 6 columns, hairlines.
    const COLS = 6;
    const colW = gw / COLS;
    ctx.strokeStyle = GRID;
    ctx.lineWidth = 1;
    for (let c = 0; c <= COLS; c++) {
        const x = m + c * colW;
        ctx.beginPath();
        ctx.moveTo(x, m);
        ctx.lineTo(x, m + gh);
        ctx.stroke();
    }

    // Red accent square glides between grid cells on a 1.5s beat —
    // continuous motion from the very first frame.
    const beatLen = 1.5;
    const beatF = t / beatLen;
    const beat = Math.floor(beatF) % (COLS - 1);
    const next = (beat + 1) % (COLS - 1);
    const slide = ramp(beatF - Math.floor(beatF), 0, 0.55);
    const fromX = m + (beat + 0.55) * colW;
    const toX = m + (next + 0.55) * colW;
    const sq = colW * 0.9;
    ctx.fillStyle = ACCENT;
    ctx.fillRect(fromX + (toX - fromX) * slide, m + gh * 0.62, sq, sq);

    // Headline block: three heavy lines, fully set from frame one.
    const hSize = Math.min(colW * 1.9, gh * 0.2);
    ctx.textAlign = 'left';
    ctx.textBaseline = 'alphabetic';
    for (let i = 0; i < HEADLINE.length; i++) {
        const y = m + gh * 0.16 + i * hSize * 1.06;
        ctx.font = '900 ' + Math.round(hSize) + 'px sans-serif';
        ctx.fillStyle = INK;
        ctx.fillText(HEADLINE[i], m + colW * 0.08, y);
    }

    // Heavy rule under the headline; its width breathes slowly.
    const ruleP = 0.75 + 0.25 * Math.sin(t * 0.9);
    ctx.strokeStyle = INK;
    ctx.lineWidth = Math.max(2, hSize * 0.045);
    ctx.beginPath();
    ctx.moveTo(m, m + gh * 0.60);
    ctx.lineTo(m + gw * ruleP, m + gh * 0.60);
    ctx.stroke();

    // Subline, fully typed.
    ctx.font = '400 ' + Math.max(10, Math.round(hSize * 0.16)) + 'px monospace';
    ctx.fillStyle = INK;
    ctx.fillText(SUBLINE, m, m + gh * 0.685);

    // Footer colophon
    ctx.font = '400 ' + Math.max(9, Math.round(hSize * 0.12)) + 'px monospace';
    ctx.fillStyle = 'rgba(20,20,20,0.55)';
    ctx.fillText('MGFX CANVAS — SWISS_POSTER', m, m + gh - hSize * 0.1);
    ctx.textAlign = 'right';
    ctx.fillText('SIX COLUMNS / ' + Math.round(w) + 'x' + Math.round(h), m + gw, m + gh - hSize * 0.1);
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