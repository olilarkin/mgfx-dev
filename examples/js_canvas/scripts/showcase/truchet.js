// Truchet — a field of square tiles, each holding one of two arc motifs.
// Tiles flip between orientations on staggered phases (travelling waves),
// crossfading for a smooth morph. When neighbouring tiles share an
// orientation the arcs join into continuous winding paths.
// Autonomous, resize-safe.

const TAU = Math.PI * 2;
const BG = '#14121f';
const TILE = 52;                    // tile size in px
const FLIP_PERIOD = 3.4;            // seconds per flip cycle
const FLIP_DUTY = 0.45;             // fraction of the cycle spent flipping

const COL_A = '#4ecdc4';
const COL_B = '#ff6b9d';
const COL_C = '#f7d060';

let t = 0;
let last = null;
let seed = 12345;

// Deterministic per-tile pseudo-random from integer coords
function tileRand(ix, iy, salt) {
    let h = (ix * 374761393 + iy * 668265263 + salt * 1442695041 + seed) | 0;
    h = Math.imul(h ^ (h >>> 13), 1274126177);
    h = h ^ (h >>> 16);
    return ((h >>> 0) % 10000) / 10000;
}

function ease(x) { return x * x * (3 - 2 * x); }

// One motif: two quarter arcs joining edge midpoints.
// orient 0 connects {top,left} and {bottom,right}; orient 1 the diagonals.
function drawMotif(x, y, orient) {
    const r = TILE / 2;
    ctx.beginPath();
    if (orient === 0) {
        // arc centred at the top-left corner: top-edge mid -> left-edge mid
        ctx.arc(x, y, r, 0, TAU / 4);
        // arc centred at the bottom-right corner: bottom-edge mid -> right-edge mid
        ctx.moveTo(x + TILE - r, y + TILE);
        ctx.arc(x + TILE, y + TILE, r, Math.PI, Math.PI + TAU / 4);
    } else {
        // arc centred at the top-right corner: top-edge mid -> right-edge mid
        ctx.arc(x + TILE, y, r, TAU / 4, TAU / 2);
        // arc centred at the bottom-left corner: left-edge mid -> bottom-edge mid
        ctx.moveTo(x, y + TILE - r);
        ctx.arc(x, y + TILE, r, -TAU / 4, 0);
    }
    ctx.stroke();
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

    ctx.fillStyle = BG;
    ctx.fillRect(0, 0, w, h);

    const cols = Math.ceil(w / TILE);
    const rows = Math.ceil(h / TILE);

    ctx.lineWidth = 5;
    ctx.lineCap = 'round';

    for (let iy = 0; iy < rows; iy++) {
        for (let ix = 0; ix < cols; ix++) {
            const x = ix * TILE, y = iy * TILE;

            // Each tile flips on its own phase offset -> travelling waves
            const off = tileRand(ix, iy, 7) * FLIP_PERIOD;
            const cyc = (t + off) % FLIP_PERIOD;
            let flip = 0; // 0..1 morph amount
            if (cyc < FLIP_DUTY * FLIP_PERIOD) {
                flip = ease(cyc / (FLIP_DUTY * FLIP_PERIOD));
            }
            // The base orientation alternates every full period
            const periodCount = Math.floor((t + off) / FLIP_PERIOD);
            const base = (ix + iy + periodCount) % 2;
            const target = 1 - base;

            const col = (ix + iy) % 3 === 0 ? COL_C : ((ix + iy) % 2 === 0 ? COL_A : COL_B);
            ctx.strokeStyle = col;

            // Crossfade between the two orientations
            if (flip < 1) {
                ctx.globalAlpha = 1 - flip;
                drawMotif(x, y, base);
            }
            if (flip > 0) {
                ctx.globalAlpha = flip;
                drawMotif(x, y, target);
            }
        }
    }
    ctx.globalAlpha = 1;

    ctx.globalAlpha = 0.75;
    ctx.fillStyle = '#cfd8ff';
    ctx.font = '13px monospace';
    ctx.fillText('truchet — ' + (cols * rows) + ' tiles rewiring', 14, h - 14);
    ctx.globalAlpha = 1;

    requestAnimationFrame(draw);
}

console.log('truchet — morphing arc tiles');
requestAnimationFrame(draw);