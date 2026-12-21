// LIGHTS OUT — 5x5 toggle puzzle with a solver-driven attract mode
// Controls: click a light to toggle it and its neighbours, R new puzzle,
//           T toggles the auto-solver demo, H shows the solution path.
// Self-demonstrating: in demo mode the solver computes and plays a full solution,
// then generates a fresh puzzle forever.

console.log('lights_out — Grid of Lanterns');

// ---- palette ----
const PAL = {
    bg: '#0a0e1a', on: '#ffd166', onGlow: '#ffb703', off: '#1d2b45', offEdge: '#2c3e5f',
    text: '#e8ecf4', dim: 'rgba(232,236,244,0.55)', sol: 'rgba(124,255,178,0.5)',
    won: '#7CFFB2'
};

const N = 5;
let grid;            // grid[r*N+c] = 0/1
let moves = 0;
let solved = false, winT = 0;
let demoMode = true;  // solver plays
let showHint = false;
let solution = [];    // list of indices the solver will press (demo)
let solIdx = 0, solT = 0;
let puzzleNo = 0;
let fx = 0, fy = 0, cellSz = 80;
let pulses = [];      // {r,c,t} click ripples
let time = 0;

const NB = [];
for (let i = 0; i < N * N; i++) {
    const r = Math.floor(i / N), c = i % N;
    const list = [i];
    if (r > 0) list.push(i - N);
    if (r < N - 1) list.push(i + N);
    if (c > 0) list.push(i - 1);
    if (c < N - 1) list.push(i + 1);
    NB.push(list);
}

function toggleAt(i, arr) {
    for (const j of NB[i]) arr[j] ^= 1;
}

// ---- puzzle generation: press random cells on a solved board ----
function newPuzzle() {
    puzzleNo++;
    grid = new Array(N * N).fill(0);
    const presses = 5 + Math.floor(Math.random() * 6);
    for (let k = 0; k < presses; k++) {
        toggleAt(Math.floor(Math.random() * N * N), grid);
    }
    // avoid already-solved boards
    if (grid.every(v => !v)) toggleAt(Math.floor(Math.random() * N * N), grid);
    moves = 0;
    solved = false;
    winT = 0;
    solution = [];
    solIdx = 0;
}

// ---- solver: brute-force over first-row press patterns (light chasing) ----
function solve(g) {
    // Pressing a cell twice = no-op, order irrelevant. Chasing: choose first-row
    // presses so that after pressing below each row to clear it, the last row is dark.
    for (let mask = 0; mask < (1 << N); mask++) {
        const cur = g.slice();
        const presses = new Array(N * N).fill(0);
        for (let c = 0; c < N; c++) {
            if (mask & (1 << c)) { presses[c] = 1; toggleAt(c, cur); }
        }
        // light-chasing: a lit cell in row r must be fixed by pressing row r+1
        for (let r = 0; r < N - 1; r++) {
            for (let c = 0; c < N; c++) {
                if (cur[r * N + c]) {
                    const i = (r + 1) * N + c;
                    presses[i] = 1;
                    toggleAt(i, cur);
                }
            }
        }
        let ok = true;
        for (let c = 0; c < N; c++) if (cur[(N - 1) * N + c]) { ok = false; break; }
        if (ok) {
            const out = [];
            for (let i = 0; i < N * N; i++) if (presses[i]) out.push(i);
            return out;
        }
    }
    return null; // unsolvable (shouldn't happen for generated puzzles)
}

function litCount() {
    let n = 0;
    for (const v of grid) n += v;
    return n;
}

function press(i, byAI) {
    toggleAt(i, grid);
    moves++;
    pulses.push({ r: Math.floor(i / N), c: i % N, t: 0 });
    if (grid.every(v => !v)) {
        solved = true;
        winT = 0;
    }
}

// ---- update ----
function update(dt) {
    time += dt;
    for (const p of pulses) p.t += dt * 2;
    pulses = pulses.filter(p => p.t < 1);

    if (solved) {
        winT += dt;
        if (winT > 2.4) newPuzzle();
        return;
    }
    if (demoMode) {
        if (!solution.length) solution = solve(grid) || [];
        solT -= dt;
        if (solT <= 0 && solIdx < solution.length) {
            solT = 0.55;
            press(solution[solIdx], true);
            solIdx++;
        }
    }
}

// ---- drawing ----
function layout() {
    const w = canvas.width, h = canvas.height;
    cellSz = Math.max(30, Math.min(Math.floor((w - 60) / N), Math.floor((h - 130) / N)));
    const bw = cellSz * N;
    fx = Math.floor((w - bw) / 2);
    fy = Math.floor((h - bw) / 2) + 20;
}

function draw() {
    const w = canvas.width, h = canvas.height;
    layout();
    ctx.fillStyle = PAL.bg;
    ctx.fillRect(0, 0, w, h);

    const bw = cellSz * N;
    // soft vignette backdrop
    const g = ctx.createRadialGradient(w / 2, h / 2, bw * 0.2, w / 2, h / 2, bw);
    g.addColorStop(0, 'rgba(40,55,90,0.35)');
    g.addColorStop(1, 'rgba(0,0,0,0)');
    ctx.fillStyle = g;
    ctx.fillRect(0, 0, w, h);

    for (let r = 0; r < N; r++) for (let c = 0; c < N; c++) {
        const i = r * N + c;
        const x = fx + c * cellSz, y = fy + r * cellSz;
        const on = grid[i];
        const pad = cellSz * 0.08;
        ctx.save();
        if (on) {
            ctx.shadowColor = PAL.onGlow;
            ctx.shadowBlur = 22;
            ctx.fillStyle = PAL.on;
        } else {
            ctx.fillStyle = PAL.off;
        }
        ctx.beginPath();
        ctx.roundRect(x + pad, y + pad, cellSz - pad * 2, cellSz - pad * 2, cellSz * 0.18);
        ctx.fill();
        ctx.restore();
        ctx.strokeStyle = on ? PAL.onGlow : PAL.offEdge;
        ctx.lineWidth = 2;
        ctx.beginPath();
        ctx.roundRect(x + pad, y + pad, cellSz - pad * 2, cellSz - pad * 2, cellSz * 0.18);
        ctx.stroke();

        // solution hint markers
        if (showHint && solution.length) {
            const step = solution[solIdx];
            if (step === i) {
                ctx.strokeStyle = PAL.sol;
                ctx.lineWidth = 3;
                ctx.beginPath();
                ctx.roundRect(x + pad - 4, y + pad - 4, cellSz - pad * 2 + 8, cellSz - pad * 2 + 8, cellSz * 0.2);
                ctx.stroke();
            }
        }
    }

    // click pulses
    for (const p of pulses) {
        const x = fx + p.c * cellSz + cellSz / 2;
        const y = fy + p.r * cellSz + cellSz / 2;
        ctx.strokeStyle = 'rgba(255,209,102,' + (1 - p.t).toFixed(2) + ')';
        ctx.lineWidth = 2;
        ctx.beginPath();
        ctx.arc(x, y, cellSz * 0.3 + p.t * cellSz * 0.5, 0, Math.PI * 2);
        ctx.stroke();
    }

    // HUD
    overlayCtx.clearRect(0, 0, overlay.width, overlay.height);
    overlayCtx.font = 'bold 22px monospace';
    overlayCtx.textAlign = 'left';
    overlayCtx.fillStyle = PAL.dim;
    overlayCtx.fillText('PUZZLE ' + puzzleNo, fx, fy - 24);
    overlayCtx.textAlign = 'right';
    overlayCtx.fillText('MOVES ' + moves + '  ·  LIT ' + litCount(), fx + bw, fy - 24);
    overlayCtx.textAlign = 'center';
    overlayCtx.font = '13px monospace';
    overlayCtx.fillStyle = demoMode ? PAL.won : PAL.dim;
    overlayCtx.fillText(demoMode ? 'SOLVER DEMO — click a light to play'
                                 : 'click lights to turn them all off · T solver · H hint · R new', w / 2, fy + bw + 36);

    if (solved) {
        overlayCtx.font = 'bold 44px monospace';
        overlayCtx.fillStyle = PAL.won;
        overlayCtx.fillText('SOLVED IN ' + moves, w / 2, h / 2 - 6);
        overlayCtx.font = '16px monospace';
        overlayCtx.fillStyle = PAL.dim;
        overlayCtx.fillText('next puzzle incoming…', w / 2, h / 2 + 26);
    }
}

// ---- input ----
canvas.addEventListener('click', (e) => {
    const c = Math.floor((e.clientX - fx) / cellSz);
    const r = Math.floor((e.clientY - fy) / cellSz);
    if (r < 0 || r >= N || c < 0 || c >= N || solved) return;
    demoMode = false;
    press(r * N + c, false);
});
canvas.addEventListener('keydown', (e) => {
    const k = e.key;
    if (k === 't') { demoMode = !demoMode; solution = []; solIdx = 0; solT = 0; }
    else if (k === 'r') newPuzzle();
    else if (k === 'h') showHint = !showHint;
});

// ---- main loop ----
let prev = performance.now() / 1000;
function frame() {
    const now = performance.now() / 1000;
    let dt = now - prev; prev = now;
    if (dt < 0) dt = 0;
    if (dt > 0.05) dt = 0.05;
    update(dt);
    draw();
    requestAnimationFrame(frame);
}

newPuzzle();
requestAnimationFrame(frame);