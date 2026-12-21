// Truchet Tiles — a grid of quarter-arc tiles that randomly flip, weaving
// an ever-changing maze of connected paths. Colours flow along rows.
//
// Controls:
//   Mouse move  — tiles near the cursor flip instantly
//   Click       — flip the whole grid with a big wave
//   (the grid flips a few tiles per frame on its own)

const TAU = Math.PI * 2;
const PALETTE = ['#0ea5e9', '#f472b6', '#facc15', '#34d399', '#a78bfa'];
const BG = '#0b1020';
const FLIP_PER_FRAME = 4;

let tiles = [];          // {state 0|1, hue index, flipT (animation 0..1)}
let cols = 0, rows = 0;
const CELL = 46;

let time = 0;
let last = performance.now() / 1000;

function rebuild(w, h) {
    const nc = Math.ceil(w / CELL) + 1;
    const nr = Math.ceil(h / CELL) + 1;
    if (nc === cols && nr === rows) return;
    cols = nc; rows = nr;
    tiles = new Array(cols * rows);
    for (let i = 0; i < tiles.length; i++) {
        tiles[i] = {
            state: (Math.random() * 2) | 0,
            ci: (Math.random() * PALETTE.length) | 0,
            flipT: 1,
        };
    }
}

function flipAt(cx, cy, rad) {
    const r2 = rad * rad;
    for (let y = 0; y < rows; y++) {
        for (let x = 0; x < cols; x++) {
            const dx = x * CELL + CELL / 2 - cx;
            const dy = y * CELL + CELL / 2 - cy;
            if (dx * dx + dy * dy <= r2) {
                const t = tiles[y * cols + x];
                t.state ^= 1;
                t.flipT = 0;
            }
        }
    }
}

function draw() {
    const w = canvas.width, h = canvas.height;
    const now = performance.now() / 1000;
    let dt = now - last;
    last = now;
    if (dt < 0) dt = 0;
    if (dt > 0.05) dt = 0.05;
    time += dt;

    rebuild(w, h);

    // ambient flips
    for (let i = 0; i < FLIP_PER_FRAME; i++) {
        const t = tiles[(Math.random() * tiles.length) | 0];
        t.state ^= 1;
        t.flipT = 0;
        if (Math.random() < 0.25) t.ci = (Math.random() * PALETTE.length) | 0;
    }

    ctx.fillStyle = BG;
    ctx.fillRect(0, 0, w, h);

    ctx.lineWidth = 5;
    ctx.lineCap = 'round';

    for (let y = 0; y < rows; y++) {
        for (let x = 0; x < cols; x++) {
            const t = tiles[y * cols + x];
            if (t.flipT < 1) t.flipT = Math.min(1, t.flipT + dt * 3.5);
            // animate: squash horizontally through the flip
            const squish = Math.abs(Math.cos(t.flipT * Math.PI));
            const px = x * CELL, py = y * CELL;
            const cx = px + CELL / 2, cy = py + CELL / 2;

            ctx.save();
            ctx.translate(cx, cy);
            ctx.scale(Math.max(0.05, squish), 1);
            ctx.translate(-cx, -cy);

            const col = PALETTE[t.ci];
            ctx.strokeStyle = col;
            ctx.fillStyle = col;
            ctx.globalAlpha = 0.85;

            const r = CELL / 2;
            if (t.state === 0) {
                ctx.beginPath();
                ctx.arc(px, py, r, 0, Math.PI / 2);
                ctx.stroke();
                ctx.beginPath();
                ctx.arc(px + CELL, py + CELL, r, Math.PI, Math.PI * 1.5);
                ctx.stroke();
            } else {
                ctx.beginPath();
                ctx.arc(px + CELL, py, r, Math.PI / 2, Math.PI);
                ctx.stroke();
                ctx.beginPath();
                ctx.arc(px, py + CELL, r, Math.PI * 1.5, TAU);
                ctx.stroke();
            }
            // small centre dot for readability
            ctx.globalAlpha = 0.35;
            ctx.beginPath();
            ctx.arc(cx, cy, 2.2, 0, TAU);
            ctx.fill();
            ctx.restore();
        }
    }

    drawHud(w, h);
    requestAnimationFrame(draw);
}

function drawHud(w, h) {
    ctx.save();
    ctx.font = '12px monospace';
    ctx.fillStyle = 'rgba(255,255,255,0.55)';
    ctx.fillText('TRUCHET TILES — hover to flip tiles · click for a wave', 14, h - 14);
    ctx.restore();
}

canvas.addEventListener('mousemove', (e) => {
    flipAt(e.clientX, e.clientY, CELL * 1.6);
});
canvas.addEventListener('click', (e) => {
    flipAt(e.clientX, e.clientY, Math.max(w2e(canvas.width), 300));
});
function w2e(v) { return v * 0.6; }

console.log('truchet_tiles — Truchet Tiles');
requestAnimationFrame(draw);