// Hex Weave — a hexagonal grid where every cell independently morphs
// between a hexagon, a triangle-ish star and a shrunk dot, on staggered
// phases that sweep across the field as travelling waves. Cell colour
// follows a two-palette gradient over position and time.
// Autonomous, resize-safe.

const TAU = Math.PI * 2;
const BG = '#101014';
const HEX = 34;                     // hex cell radius
const WAVE_SPEED = 0.9;             // phase sweep speed
const MORPH = 0.5 + 0.5;            // base morph amount

const PALETTE = ['#ff595e', '#ffca3a', '#8ac926', '#1982c4', '#6a4c93'];

let t = 0;
let last = null;

function mixHex(a, b, k) {
    const pa = [parseInt(a.slice(1, 3), 16), parseInt(a.slice(3, 5), 16), parseInt(a.slice(5, 7), 16)];
    const pb = [parseInt(b.slice(1, 3), 16), parseInt(b.slice(3, 5), 16), parseInt(b.slice(5, 7), 16)];
    return 'rgb(' + Math.round(pa[0] + (pb[0] - pa[0]) * k) + ',' +
                    Math.round(pa[1] + (pb[1] - pa[1]) * k) + ',' +
                    Math.round(pa[2] + (pb[2] - pa[2]) * k) + ')';
}

function ease(x) { return x * x * (3 - 2 * x); }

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

    const dx = HEX * 1.5;
    const dy = HEX * Math.sqrt(3);
    const cols = Math.ceil(w / dx) + 2;
    const rows = Math.ceil(h / dy) + 2;

    for (let row = -1; row < rows; row++) {
        for (let col = -1; col < cols; col++) {
            const cx = col * dx;
            const cy = row * dy + (col % 2 === 0 ? 0 : dy / 2);

            // Travelling morph wave across the field
            const phase = (cx + cy) * 0.004 - t * WAVE_SPEED;
            const m = ease(0.5 + 0.5 * Math.sin(phase * TAU));

            // Morph: full hexagon (m=1) <-> shrunk rotated hexagon (m=0)
            const scale = 0.24 + 0.72 * m;
            const rot = (1 - m) * (TAU / 12) + t * 0.15;

            // Colour: palette index drifts with position and time
            const pi = ((col + row) % (PALETTE.length - 1) + PALETTE.length - 1) % (PALETTE.length - 1);
            const pf = (Math.sin(t * 0.4 + col * 0.3 + row * 0.2) * 0.5 + 0.5);
            ctx.fillStyle = mixHex(PALETTE[pi], PALETTE[pi + 1], pf);
            ctx.globalAlpha = 0.35 + 0.6 * m;

            ctx.beginPath();
            for (let i = 0; i < 6; i++) {
                const a = rot + (i * TAU) / 6;
                const x = cx + Math.cos(a) * HEX * scale;
                const y = cy + Math.sin(a) * HEX * scale;
                if (i === 0) ctx.moveTo(x, y);
                else ctx.lineTo(x, y);
            }
            ctx.closePath();
            ctx.fill();
        }
    }
    ctx.globalAlpha = 1;

    ctx.globalAlpha = 0.75;
    ctx.fillStyle = '#cfd8ff';
    ctx.font = '13px monospace';
    ctx.fillText('hex weave — ' + (cols * rows) + ' morphing cells', 14, h - 14);
    ctx.globalAlpha = 1;

    requestAnimationFrame(draw);
}

console.log('hexweave — morphing hexagon field');
requestAnimationFrame(draw);