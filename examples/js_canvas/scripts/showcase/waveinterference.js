// Wave Interference — two orbiting point sources emit circular ripples;
// the superposed height field is sampled on a dot grid, where each dot's
// radius and brightness encode the interference amplitude. Constructive
// lines and dark nodal curves emerge and sweep as the sources move.
// Autonomous, resize-safe.

const BG = '#0a0d16';
const GRID = 15;                // px between dots
const K = 0.16;                 // spatial frequency of the ripples
const DAMP = 0.006;             // amplitude decay per px
const DOT_MAX = 4.2;

let t = 0;
let last = null;

function draw() {
    const w = canvas.width, h = canvas.height;
    const now = performance.now() / 1000;
    if (last === null) last = now;
    let dt = now - last;
    last = now;
    if (dt < 0) dt = 0;
    if (dt > 0.05) dt = 0.05;
    t += dt;

    ctx.fillStyle = BG;
    ctx.fillRect(0, 0, w, h);

    // Sources orbit the centre on slow, slightly different paths
    const s1x = w * 0.5 + Math.cos(t * 0.5) * w * 0.26;
    const s1y = h * 0.5 + Math.sin(t * 0.7) * h * 0.26;
    const s2x = w * 0.5 + Math.cos(t * 0.4 + 2.4) * w * 0.30;
    const s2y = h * 0.5 + Math.sin(t * 0.6 + 1.1) * h * 0.22;

    const cols = Math.ceil(w / GRID);
    const rows = Math.ceil(h / GRID);

    for (let iy = 0; iy <= rows; iy++) {
        const y = iy * GRID;
        for (let ix = 0; ix <= cols; ix++) {
            const x = ix * GRID;
            const d1 = Math.sqrt((x - s1x) * (x - s1x) + (y - s1y) * (y - s1y));
            const d2 = Math.sqrt((x - s2x) * (x - s2x) + (y - s2y) * (y - s2y));
            const a1 = Math.sin(d1 * K - t * 4.0) / (1 + d1 * DAMP);
            const a2 = Math.sin(d2 * K - t * 4.6) / (1 + d2 * DAMP);
            const amp = a1 + a2;             // -2..2
            const v = Math.abs(amp) * 0.5;   // 0..1

            if (v < 0.04) continue;          // nodal lines stay dark
            const r = DOT_MAX * v;
            // Bright fringes warm, weak regions cool
            const hue = amp > 0 ? 45 - v * 20 : 205 + v * 25;
            const light = 25 + v * 45;
            ctx.fillStyle = 'hsl(' + hue.toFixed(0) + ',80%,' + light.toFixed(0) + '%)';
            ctx.beginPath();
            ctx.arc(x, y, r, 0, 6.2832);
            ctx.fill();
        }
    }

    // Source markers
    ctx.fillStyle = '#ffffff';
    ctx.beginPath(); ctx.arc(s1x, s1y, 3, 0, 6.2832); ctx.fill();
    ctx.beginPath(); ctx.arc(s2x, s2y, 3, 0, 6.2832); ctx.fill();

    ctx.globalAlpha = 0.75;
    ctx.fillStyle = '#cfd8ff';
    ctx.font = '13px monospace';
    ctx.fillText('wave interference — two orbiting sources', 14, h - 14);
    ctx.globalAlpha = 1;

    requestAnimationFrame(draw);
}

console.log('waveinterference — ripple superposition');
requestAnimationFrame(draw);