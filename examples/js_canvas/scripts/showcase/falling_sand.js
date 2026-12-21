// Falling Sand — a cellular-automaton sand pile with coloured grains.
//
// Physics: a 4-px cell grid. Each frame, from bottom to top, every grain
// tries to fall straight down, then down-left / down-right (random order,
// so piles form cones of repose). Heavier "stone" grains shove sand aside.
// Emitters at the top pour endlessly, so the demo plays itself; the mouse
// pours its own colour while held.
//
// Controls:
//   hold    pour sand at the cursor (colour cycles)
//   space   pause / resume
//   c       clear the pile

console.log('falling_sand — the classic falling-sand automaton');

// ---------------------------------------------------------------- palette ---

const PAL = {
    bg: '#0c0f18',
    hud: '#8b96b8',
    // grain palettes: [empty, sand hues, stone]
    sand: ['#e8c468', '#d9a441', '#c98a2e', '#f0d98c'],
    stone: '#6b748c',
};

const CELL = 5;                  // px per cell
const EMIT_RATE = 5;             // grains per emitter per frame

let gw = 0, gh = 0;
let grid = null;                 // Int16Array: 0 empty, 1..4 sand hue, 5 stone
let emitters = [];
let pourColour = 1;
let pourTimer = 0;
let grainCount = 0;              // grains currently in the grid (auto-reset)
let paused = false;
let mouseDown = false, mx = 0, my = 0;
let time = 0;
let lastTs = null;

function cellIndex(x, y) { return y * gw + x; }

function resetGrid() {
    gw = Math.ceil(canvas.width / CELL);
    gh = Math.ceil(canvas.height / CELL);
    grid = new Int16Array(gw * gh);
    emitters = [
        { x: 0.22, hue: 1 },
        { x: 0.5, hue: 2 },
        { x: 0.78, hue: 3 },
    ];
}

function resizeIfNeeded() {
    const nw = Math.ceil(canvas.width / CELL);
    const nh = Math.ceil(canvas.height / CELL);
    if (nw === gw && nh === gh) return;
    const old = grid, ogw = gw, ogh = gh;
    gw = nw; gh = nh;
    grid = new Int16Array(gw * gh);
    if (old) {
        // copy the overlapping region (top-left anchored)
        const cw = Math.min(ogw, gw), ch = Math.min(ogh, gh);
        for (let y = 0; y < ch; y++) {
            for (let x = 0; x < cw; x++) grid[y * gw + x] = old[y * ogw + x];
        }
    }
}

function pour(x, y, v) {
    if (x >= 0 && x < gw && y >= 0 && y < gh && grid[cellIndex(x, y)] === 0) {
        grid[cellIndex(x, y)] = v;
        grainCount++;
    }
}

function stepAutomaton() {
    // self-reset: once the pile passes half the grid, sweep it away and
    // start pouring again, so the demo never stalls or saturates
    if (grainCount > gw * gh * 0.35) {
        grid.fill(0);
        grainCount = 0;
    }
    // emitters pour from the top row, wandering slightly
    for (let e = 0; e < emitters.length; e++) {
        const em = emitters[e];
        const wob = Math.sin(time * 1.4 + e * 2.1) * gw * 0.04;
        const ex = Math.round(em.x * gw + wob);
        for (let k = 0; k < EMIT_RATE; k++) {
            pour(ex + ((Math.random() * 5) | 0) - 2, 1 + ((Math.random() * 3) | 0), em.hue);
        }
    }
    // mouse pour
    if (mouseDown) {
        const cx = (mx / CELL) | 0, cy = (my / CELL) | 0;
        for (let k = 0; k < 14; k++) {
            const a = Math.random() * Math.PI * 2;
            const rr = Math.random() * 5;
            pour(cx + Math.round(Math.cos(a) * rr), cy + Math.round(Math.sin(a) * rr), pourColour);
        }
        pourTimer++;
        if (pourTimer > 40) { pourTimer = 0; pourColour = pourColour % 4 + 1; }
    }
    // occasional stone grain falls in
    if (Math.random() < 0.25) {
        pour((Math.random() * gw) | 0, 1, 5);
    }

    // bottom-up scan; alternate x direction per row to avoid bias
    for (let y = gh - 2; y >= 0; y--) {
        const ltr = (y & 1) === 0;
        for (let xi = 0; xi < gw; xi++) {
            const x = ltr ? xi : gw - 1 - xi;
            const i = y * gw + x;
            const v = grid[i];
            if (v === 0) continue;
            const below = i + gw;
            if (grid[below] === 0) {
                grid[below] = v;
                grid[i] = 0;
                continue;
            }
            // try down-left then down-right (random order)
            const flip = Math.random() < 0.5;
            for (let t = 0; t < 2; t++) {
                const dir = (flip ? t : 1 - t) === 0 ? -1 : 1;
                const nx = x + dir;
                if (nx < 0 || nx >= gw) continue;
                const j = below + dir;
                const cur = grid[j];
                if (cur === 0) {
                    grid[j] = v;
                    grid[i] = 0;
                    break;
                } else if (v === 5 && cur >= 1 && cur <= 4) {
                    // stone sinks through sand
                    grid[j] = 5;
                    grid[i] = cur;
                    break;
                }
            }
        }
    }
}

// ---------------------------------------------------------------- frame ---

function frame(ts) {
    if (lastTs === null) lastTs = ts;
    let dt = (ts - lastTs) / 1000;
    lastTs = ts;
    if (dt < 0) dt = 0;
    if (dt > 0.05) dt = 0.05;
    time += dt;

    resizeIfNeeded();
    if (!paused) stepAutomaton();

    const w = canvas.width, h = canvas.height;
    ctx.fillStyle = PAL.bg;
    ctx.fillRect(0, 0, w, h);

    // draw grains: bucket by colour to minimise fillStyle changes
    for (let v = 1; v <= 5; v++) {
        ctx.fillStyle = v === 5 ? PAL.stone : PAL.sand[v - 1];
        for (let y = 0; y < gh; y++) {
            for (let x = 0; x < gw; x++) {
                if (grid[y * gw + x] === v) ctx.fillRect(x * CELL, y * CELL, CELL, CELL);
            }
        }
    }

    ctx.save();
    ctx.font = '12px monospace';
    ctx.fillStyle = PAL.hud;
    ctx.globalAlpha = 0.85;
    ctx.fillText('hold mouse to pour · SPACE pause · C clear · ' + gw + 'x' + gh + ' cells', 14, h - 14);
    ctx.restore();

    requestAnimationFrame(frame);
}

// --------------------------------------------------------------- events ---

canvas.addEventListener('mousedown', (e) => {
    mouseDown = true; mx = e.clientX; my = e.clientY;
});
canvas.addEventListener('mousemove', (e) => { mx = e.clientX; my = e.clientY; });
canvas.addEventListener('mouseup', () => { mouseDown = false; });
canvas.addEventListener('blur', () => { mouseDown = false; });

canvas.addEventListener('keydown', (e) => {
    const k = (e.key || '').toLowerCase();
    if (k === ' ') paused = !paused;
    else if (k === 'c') { if (grid) { grid.fill(0); grainCount = 0; } }
});

// ---------------------------------------------------------------- start ---

resetGrid();
requestAnimationFrame(frame);