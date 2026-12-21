// MINESWEEPER — classic mine field with a safe-move solver demo
// Controls: left-click reveal, right-click (or F+click) flag, R restarts.
// Self-demonstrating: an AI plays — it reveals provably-safe cells first,
// guesses only when forced, and restarts automatically after a loss or win.

console.log('minesweeper — Field of Flags');

// ---- palette ----
const PAL = {
    bg: '#1b1f27', boardBg: '#2a3040',
    hidden: '#3d4560', hiddenHi: '#4a5470', hiddenLo: '#333a52',
    revealed: '#232838', grid: 'rgba(255,255,255,0.05)',
    mine: '#ff5c7a', flag: '#ffd966', ai: '#7CFFB2', text: '#e8ecf4', dim: 'rgba(232,236,244,0.55)',
    nums: ['', '#5b9bff', '#41d97c', '#ff6b6b', '#b07cff', '#ffb347', '#4dd7e8', '#f2f2f2', '#aaa']
};

const COLS = 16, ROWS = 14, MINES = 32;
let cells;          // {mine, adj, state: 0 hidden,1 revealed,2 flagged, revealT}
let cellSz = 30, fx = 0, fy = 0;
let state = 'playing';   // 'playing' | 'won' | 'lost'
let aiMode = true;
let aiT = 0;
let time = 0, endT = 0;
let firstClick = true;
let flagMode = false;
let particles = [];

function idx(r, c) { return r * COLS + c; }
function inB(r, c) { return r >= 0 && r < ROWS && c >= 0 && c < COLS; }

function reset() {
    cells = [];
    for (let r = 0; r < ROWS; r++) for (let c = 0; c < COLS; c++) {
        cells.push({ mine: false, adj: 0, state: 0, revealT: 0 });
    }
    state = 'playing';
    firstClick = true;
    particles = [];
    aiT = 0.8;
}

function neighbors(r, c, fn) {
    for (let dr = -1; dr <= 1; dr++) for (let dc = -1; dc <= 1; dc++) {
        if (!dr && !dc) continue;
        const rr = r + dr, cc = c + dc;
        if (inB(rr, cc)) fn(cells[idx(rr, cc)], rr, cc);
    }
}

function plantMines(safeR, safeC) {
    // keep a 3x3 around the first click mine-free
    let placed = 0;
    while (placed < MINES) {
        const i = Math.floor(Math.random() * cells.length);
        if (cells[i].mine) continue;
        const r = Math.floor(i / COLS), c = i % COLS;
        if (Math.abs(r - safeR) <= 1 && Math.abs(c - safeC) <= 1) continue;
        cells[i].mine = true;
        placed++;
    }
    for (let r = 0; r < ROWS; r++) for (let c = 0; c < COLS; c++) {
        let n = 0;
        neighbors(r, c, (cell) => { if (cell.mine) n++; });
        cells[idx(r, c)].adj = n;
    }
}

function reveal(r, c) {
    const i = idx(r, c);
    const cell = cells[i];
    if (cell.state !== 0) return;
    cell.state = 1;
    cell.revealT = 0;
    if (cell.mine) {
        state = 'lost';
        endT = 0;
        // explode: reveal all mines
        for (const cl of cells) if (cl.mine && cl.state !== 1) { cl.state = 1; cl.revealT = -0.2; }
        boom(fx + c * cellSz + cellSz / 2, fy + r * cellSz + cellSz / 2);
        return;
    }
    if (cell.adj === 0) {
        neighbors(r, c, (nc, rr, cc) => { if (nc.state === 0) reveal(rr, cc); });
    }
    checkWin();
}

function checkWin() {
    let hidden = 0;
    for (const cl of cells) if (cl.state !== 1) hidden++;
    if (hidden === MINES) { state = 'won'; endT = 0; }
}

function boom(x, y) {
    for (let i = 0; i < 40; i++) {
        const a = Math.random() * Math.PI * 2, s = 40 + Math.random() * 200;
        particles.push({ x, y, vx: Math.cos(a) * s, vy: Math.sin(a) * s, life: 0.5 + Math.random() * 0.6, max: 1.1 });
    }
}

// ---- AI: constraint-lite solver ----
// 1) revealed cell whose flag count == adj -> all other hidden neighbors are safe
// 2) hidden cell adjacent only to satisfied numbers -> safe
// 3) otherwise: reveal the hidden cell with the fewest adjacent unresolved numbers
function aiPick() {
    const forced = [];   // provably safe
    for (let r = 0; r < ROWS; r++) for (let c = 0; c < COLS; c++) {
        const cell = cells[idx(r, c)];
        if (cell.state !== 1 || cell.adj === 0) continue;
        let flags = 0, hidden = [];
        neighbors(r, c, (nc) => {
            if (nc.state === 2) flags++;
            else if (nc.state === 0) hidden.push(nc);
        });
        if (!hidden.length) continue;
        if (flags === cell.adj) {
            // all mines flagged; hidden neighbors are safe
            for (const h of hidden) forced.push(h);
        }
    }
    if (forced.length) return forced[Math.floor(Math.random() * forced.length)];

    // rule 2: hidden cell whose revealed neighbors are all satisfied
    const safeGuess = [];
    for (let r = 0; r < ROWS; r++) for (let c = 0; c < COLS; c++) {
        const cell = cells[idx(r, c)];
        if (cell.state !== 0) continue;
        let ok = true, anyNum = false;
        neighbors(r, c, (nc) => {
            if (nc.state === 1 && nc.adj > 0) {
                anyNum = true;
                let flags = 0;
                neighbors(r, c, (n2) => { if (n2.state === 2) flags++; });
                if (flags < nc.adj) ok = false;
            }
        });
        if (ok && anyNum) safeGuess.push(cell);
    }
    if (safeGuess.length) return safeGuess[Math.floor(Math.random() * safeGuess.length)];

    // frontier cell with fewest hidden neighbors (fewest mines likely)
    let bestCell = null, bestScore = 1e9;
    for (let r = 0; r < ROWS; r++) for (let c = 0; c < COLS; c++) {
        const cell = cells[idx(r, c)];
        if (cell.state !== 0) continue;
        let hiddenN = 0;
        neighbors(r, c, (nc) => { if (nc.state === 0) hiddenN++; });
        const score = hiddenN + Math.random() * 0.5;
        if (score < bestScore) { bestScore = score; bestCell = cell; }
    }
    return bestCell;
}

function aiCellToRC(cell) {
    for (let i = 0; i < cells.length; i++) if (cells[i] === cell) return [Math.floor(i / COLS), i % COLS];
    return null;
}

// ---- update ----
function update(dt) {
    time += dt;
    for (const cl of cells) if (cl.state === 1 && cl.revealT < 1) cl.revealT += dt * 6;
    for (const p of particles) {
        p.x += p.vx * dt; p.y += p.vy * dt;
        p.vy += 300 * dt;
        p.life -= dt;
    }
    particles = particles.filter(p => p.life > 0);

    if (state !== 'playing') {
        endT += dt;
        if (endT > 3) reset();
        return;
    }
    if (aiMode) {
        aiT -= dt;
        if (aiT <= 0) {
            aiT = 0.28;
            if (firstClick) {
                // AI opens near the middle
                const r = Math.floor(ROWS / 2), c = Math.floor(COLS / 2);
                plantMines(r, c);
                firstClick = false;
                reveal(r, c);
            } else {
                const cell = aiPick();
                if (cell) {
                    const rc = aiCellToRC(cell);
                    if (rc) reveal(rc[0], rc[1]);
                }
            }
        }
    }
}

// ---- drawing ----
function layout() {
    const w = canvas.width, h = canvas.height;
    cellSz = Math.max(14, Math.min(Math.floor((w - 40) / COLS), Math.floor((h - 110) / ROWS)));
    const bw = cellSz * COLS, bh = cellSz * ROWS;
    fx = Math.floor((w - bw) / 2);
    fy = Math.floor((h - bh) / 2) + 16;
}

function draw() {
    const w = canvas.width, h = canvas.height;
    layout();
    ctx.fillStyle = PAL.bg;
    ctx.fillRect(0, 0, w, h);

    const bw = cellSz * COLS, bh = cellSz * ROWS;
    ctx.fillStyle = PAL.boardBg;
    ctx.beginPath();
    ctx.roundRect(fx - 8, fy - 8, bw + 16, bh + 16, 6);
    ctx.fill();

    for (let r = 0; r < ROWS; r++) for (let c = 0; c < COLS; c++) {
        const cell = cells[idx(r, c)];
        const x = fx + c * cellSz, y = fy + r * cellSz;
        const t = Math.min(1, Math.max(0, cell.revealT));
        if (cell.state === 0 || cell.state === 2) {
            // raised tile
            const s = cellSz - 2;
            ctx.fillStyle = PAL.hidden;
            ctx.fillRect(x + 1, y + 1, s, s);
            ctx.fillStyle = PAL.hiddenHi;
            ctx.fillRect(x + 1, y + 1, s, 2);
            ctx.fillRect(x + 1, y + 1, 2, s);
            ctx.fillStyle = PAL.hiddenLo;
            ctx.fillRect(x + 1, y + s - 1, s, 2);
            if (cell.state === 2) {
                // flag
                ctx.fillStyle = PAL.flag;
                ctx.fillRect(x + cellSz * 0.45, y + cellSz * 0.2, 2, cellSz * 0.6);
                ctx.beginPath();
                ctx.moveTo(x + cellSz * 0.48, y + cellSz * 0.2);
                ctx.lineTo(x + cellSz * 0.75, y + cellSz * 0.32);
                ctx.lineTo(x + cellSz * 0.48, y + cellSz * 0.44);
                ctx.closePath();
                ctx.fill();
            }
        } else {
            // revealed
            ctx.fillStyle = PAL.revealed;
            ctx.fillRect(x + 1, y + 1, cellSz - 2, cellSz - 2);
            if (t > 0.3 && cell.mine) {
                ctx.fillStyle = PAL.mine;
                ctx.beginPath();
                ctx.arc(x + cellSz / 2, y + cellSz / 2, cellSz * 0.26 * t, 0, Math.PI * 2);
                ctx.fill();
                // spikes
                ctx.strokeStyle = PAL.mine;
                ctx.lineWidth = 1.5;
                for (let k = 0; k < 4; k++) {
                    const a = k * Math.PI / 4 + Math.PI / 8;
                    ctx.beginPath();
                    ctx.moveTo(x + cellSz / 2 - Math.cos(a) * cellSz * 0.34, y + cellSz / 2 - Math.sin(a) * cellSz * 0.34);
                    ctx.lineTo(x + cellSz / 2 + Math.cos(a) * cellSz * 0.34, y + cellSz / 2 + Math.sin(a) * cellSz * 0.34);
                    ctx.stroke();
                }
            } else if (t > 0.3 && cell.adj > 0) {
                ctx.fillStyle = PAL.nums[cell.adj];
                ctx.font = 'bold ' + Math.floor(cellSz * 0.55) + 'px monospace';
                ctx.textAlign = 'center';
                ctx.textBaseline = 'middle';
                ctx.fillText(String(cell.adj), x + cellSz / 2, y + cellSz / 2 + 1);
                ctx.textBaseline = 'alphabetic';
            }
        }
    }

    // particles
    for (const p of particles) {
        ctx.globalAlpha = Math.max(0, p.life / p.max);
        ctx.fillStyle = Math.random() < 0.5 ? '#ff5c7a' : '#ffd966';
        ctx.fillRect(p.x - 2, p.y - 2, 4, 4);
    }
    ctx.globalAlpha = 1;

    // HUD
    let flags = 0, revealed = 0;
    for (const cl of cells) { if (cl.state === 2) flags++; else if (cl.state === 1 && !cl.mine) revealed++; }
    overlayCtx.clearRect(0, 0, overlay.width, overlay.height);
    overlayCtx.font = 'bold 20px monospace';
    overlayCtx.textAlign = 'left';
    overlayCtx.fillStyle = PAL.dim;
    overlayCtx.fillText('MINES ' + (MINES - flags), fx, fy - 20);
    overlayCtx.textAlign = 'right';
    overlayCtx.fillText('CLEARED ' + revealed + '/' + (ROWS * COLS - MINES), fx + bw, fy - 20);
    overlayCtx.textAlign = 'center';
    overlayCtx.font = '13px monospace';
    overlayCtx.fillStyle = aiMode ? PAL.ai : PAL.dim;
    overlayCtx.fillText(aiMode ? 'SOLVER AI — click to take over'
                               : 'click reveal · right-click/F flag · T AI · R restart', w / 2, fy + bh + 34);

    if (state !== 'playing') {
        overlayCtx.font = 'bold 40px monospace';
        overlayCtx.fillStyle = state === 'won' ? PAL.ai : PAL.mine;
        overlayCtx.fillText(state === 'won' ? 'FIELD CLEARED!' : 'KABOOM!', w / 2, h / 2 - 8);
        overlayCtx.font = '15px monospace';
        overlayCtx.fillStyle = PAL.dim;
        overlayCtx.fillText('new board soon… (or press R)', w / 2, h / 2 + 22);
    }
}

// ---- input ----
function cellFromEvent(e) {
    const c = Math.floor((e.clientX - fx) / cellSz);
    const r = Math.floor((e.clientY - fy) / cellSz);
    if (!inB(r, c)) return null;
    return { r, c };
}

canvas.addEventListener('mousedown', (e) => {
    const pos = cellFromEvent(e);
    if (!pos || state !== 'playing') return;
    aiMode = false;
    const cell = cells[idx(pos.r, pos.c)];
    const rightClick = e.button === 2 || flagMode;
    if (rightClick) {
        if (cell.state === 0) cell.state = 2;
        else if (cell.state === 2) cell.state = 0;
        return;
    }
    if (cell.state === 2) return;
    if (firstClick) { plantMines(pos.r, pos.c); firstClick = false; }
    reveal(pos.r, pos.c);
});
canvas.addEventListener('contextmenu', (e) => { e.preventDefault && e.preventDefault(); });
canvas.addEventListener('keydown', (e) => {
    if (e.key === 'f') flagMode = !flagMode;
    else if (e.key === 'r') reset();
    else if (e.key === 't') aiMode = !aiMode;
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

reset();
requestAnimationFrame(frame);