// 2048 — sliding tile puzzle with self-playing expectimax-lite AI
// Controls: arrow keys / WASD slide (takes over), T toggles AI, R restarts, Z undo.
// Self-demonstrating: the AI plays on its own until you press an arrow key.

console.log('2048 — Merge March');

// ---- palette (classic 2048 warm scheme) ----
const PAL = {
    bg: '#faf8ef', boardBg: '#bbada0', cellBg: 'rgba(238,228,218,0.35)',
    text: '#776e65', dim: 'rgba(119,110,101,0.6)', title: '#776e65',
    tiles: {
        2:    { bg: '#eee4da', fg: '#776e65' },
        4:    { bg: '#ede0c8', fg: '#776e65' },
        8:    { bg: '#f2b179', fg: '#f9f6f2' },
        16:   { bg: '#f59563', fg: '#f9f6f2' },
        32:   { bg: '#f67c5f', fg: '#f9f6f2' },
        64:   { bg: '#f65e3b', fg: '#f9f6f2' },
        128:  { bg: '#edcf72', fg: '#f9f6f2' },
        256:  { bg: '#edcc61', fg: '#f9f6f2' },
        512:  { bg: '#edc850', fg: '#f9f6f2' },
        1024: { bg: '#edc53f', fg: '#f9f6f2' },
        2048: { bg: '#edc22e', fg: '#f9f6f2' },
        big:  { bg: '#3c3a32', fg: '#f9f6f2' }
    }
};

const N = 4;
let grid;               // grid[r][c] = 0 or tile value
let score, best = 0;
let aiMode = true;
let moveAcc = 0;
const MOVE_INTERVAL = 0.55;   // AI thinking pace
let animations = [];    // {r,c,from,to,val,t}
let spawned = [];       // {r,c,val,t}
let undoStack = [];
let gameOver = false, won = false, keepPlaying = false;
let fx = 0, fy = 0, cellSz = 100, gap = 12;
let time = 0;

function reset() {
    grid = [];
    for (let r = 0; r < N; r++) { grid.push(new Array(N).fill(0)); }
    score = 0;
    animations = []; spawned = []; undoStack = [];
    gameOver = false; won = false; keepPlaying = false;
    addRandom(); addRandom();
}

function addRandom() {
    const empty = [];
    for (let r = 0; r < N; r++) for (let c = 0; c < N; c++) if (!grid[r][c]) empty.push([r, c]);
    if (!empty.length) return;
    const [r, c] = empty[Math.floor(Math.random() * empty.length)];
    grid[r][c] = Math.random() < 0.9 ? 2 : 4;
    spawned.push({ r, c, val: grid[r][c], t: 0 });
}

// ---- move logic: returns true if something moved ----
function slideLine(line) {
    // slide + merge one row (left-oriented); returns {line, gained, moved}
    const vals = line.filter(v => v);
    const out = [];
    let gained = 0;
    for (let i = 0; i < vals.length; i++) {
        if (i + 1 < vals.length && vals[i] === vals[i + 1]) {
            out.push(vals[i] * 2);
            gained += vals[i] * 2;
            i++;
        } else out.push(vals[i]);
    }
    while (out.length < N) out.push(0);
    let moved = false;
    for (let i = 0; i < N; i++) if (out[i] !== line[i]) { moved = true; break; }
    return { line: out, gained, moved };
}

function move(dirName) {
    // dirName: 'left','right','up','down'
    const snapshot = grid.map(row => row.slice());
    const snapScore = score;
    let moved = false, gained = 0;

    // left/right operate on rows; up/down operate on columns.
    // In both cases we build a line ordered toward the slide target.
    const horizontal = (dirName === 'left' || dirName === 'right');
    for (let i = 0; i < N; i++) {
        const line = [];
        for (let k = 0; k < N; k++) {
            if (horizontal) {
                line.push(dirName === 'left' ? grid[i][k] : grid[i][N - 1 - k]);
            } else {
                line.push(dirName === 'up' ? grid[k][i] : grid[N - 1 - k][i]);
            }
        }
        const res = slideLine(line);
        for (let k = 0; k < N; k++) {
            if (horizontal) {
                if (dirName === 'left') grid[i][k] = res.line[k];
                else grid[i][N - 1 - k] = res.line[k];
            } else {
                if (dirName === 'up') grid[k][i] = res.line[k];
                else grid[N - 1 - k][i] = res.line[k];
            }
        }
        if (res.moved) moved = true;
        gained += res.gained;
    }

    if (!moved) return false;
    undoStack.push({ grid: snapshot, score: snapScore });
    if (undoStack.length > 20) undoStack.shift();
    score += gained;
    best = Math.max(best, score);
    addRandom();
    checkEnd();
    return true;
}

function checkEnd() {
    if (!won) {
        for (let r = 0; r < N; r++) for (let c = 0; c < N; c++) {
            if (grid[r][c] >= 2048) { won = true; return; }
        }
    }
    // any empty or any merge possible?
    for (let r = 0; r < N; r++) for (let c = 0; c < N; c++) {
        if (!grid[r][c]) return;
        if (c + 1 < N && grid[r][c] === grid[r][c + 1]) return;
        if (r + 1 < N && grid[r][c] === grid[r + 1][c]) return;
    }
    gameOver = true;
}

function undo() {
    if (!undoStack.length) return;
    const s = undoStack.pop();
    grid = s.grid; score = s.score;
    gameOver = false;
}

// ---- AI: 1-ply with heuristics (monotonicity, empties, smoothness) + corner anchor ----
function aiMove() {
    let bestDir = null, bestScore = -Infinity;
    const dirs = ['left', 'up', 'right', 'down'];
    for (const d of dirs) {
        // simulate
        const saved = grid.map(row => row.slice());
        const moved = simulate(d);
        grid = saved;
        if (!moved) continue;
        const s = evalGrid(grid) + Math.random() * 5;
        if (s > bestScore) { bestScore = s; bestDir = d; }
    }
    return bestDir;
}

function simulate(dirName) {
    let moved = false;
    const getL = (i) => {
        const line = [];
        for (let k = 0; k < N; k++) {
            if (dirName === 'left') line.push(grid[i][k]);
            else if (dirName === 'right') line.push(grid[i][N - 1 - k]);
            else if (dirName === 'up') line.push(grid[k][i]);
            else line.push(grid[N - 1 - k][i]);
        }
        return line;
    };
    const setL = (i, out) => {
        for (let k = 0; k < N; k++) {
            if (dirName === 'left') grid[i][k] = out[k];
            else if (dirName === 'right') grid[i][N - 1 - k] = out[k];
            else if (dirName === 'up') grid[k][i] = out[k];
            else grid[N - 1 - k][i] = out[k];
        }
    };
    for (let i = 0; i < N; i++) {
        const res = slideLine(getL(i));
        setL(i, res.line);
        if (res.moved) moved = true;
    }
    return moved;
}

function evalGrid(g) {
    let empties = 0, smooth = 0, mono = 0, maxTile = 0;
    for (let r = 0; r < N; r++) for (let c = 0; c < N; c++) {
        const v = g[r][c];
        if (!v) { empties++; continue; }
        if (v > maxTile) maxTile = v;
        if (c + 1 < N && g[r][c + 1]) smooth -= Math.abs(Math.log2(v) - Math.log2(g[r][c + 1]));
        if (r + 1 < N && g[r + 1][c]) smooth -= Math.abs(Math.log2(v) - Math.log2(g[r + 1][c]));
    }
    // monotonicity along rows and cols (simple: prefer decreasing from top-left)
    for (let r = 0; r < N; r++) for (let c = 0; c < N - 1; c++) {
        if (g[r][c] && g[r][c + 1]) mono += Math.sign(g[r][c] - g[r][c + 1]);
    }
    for (let c = 0; c < N; c++) for (let r = 0; r < N - 1; r++) {
        if (g[r][c] && g[r + 1][c]) mono += Math.sign(g[r][c] - g[r + 1][c]);
    }
    // corner bonus: biggest tile in top-left
    let cornerBonus = 0;
    if (g[0][0] === maxTile) cornerBonus = maxTile * 4;
    return empties * 40 + smooth * 8 + mono * 12 + cornerBonus + Math.log2(maxTile) * 20;
}

// ---- update ----
function update(dt) {
    time += dt;
    for (const a of animations) a.t += dt * 5;
    animations = animations.filter(a => a.t < 1);
    for (const s of spawned) s.t += dt * 4;
    spawned = spawned.filter(s => s.t < 1);

    if (gameOver || (won && !keepPlaying)) {
        moveAcc += dt;
        if (moveAcc > 4) { moveAcc = 0; reset(); }
        return;
    }
    if (aiMode) {
        moveAcc += dt;
        if (moveAcc >= MOVE_INTERVAL) {
            moveAcc = 0;
            const d = aiMove();
            if (d) move(d);
        }
    }
}

// ---- drawing ----
function layout() {
    const w = canvas.width, h = canvas.height;
    const maxBoard = Math.min(w - 40, h - 150);
    gap = Math.max(6, Math.floor(maxBoard * 0.022));
    cellSz = Math.floor((maxBoard - gap * (N + 1)) / N);
    const bw = cellSz * N + gap * (N + 1);
    fx = Math.floor((w - bw) / 2);
    fy = Math.floor((h - bw) / 2) + 30;
}

function tileStyle(v) {
    return PAL.tiles[v] || PAL.tiles.big;
}

function draw() {
    const w = canvas.width, h = canvas.height;
    layout();
    ctx.fillStyle = PAL.bg;
    ctx.fillRect(0, 0, w, h);

    const bw = cellSz * N + gap * (N + 1);
    // board
    ctx.fillStyle = PAL.boardBg;
    ctx.beginPath();
    ctx.roundRect(fx, fy, bw, bw, 10);
    ctx.fill();

    // cells
    for (let r = 0; r < N; r++) for (let c = 0; c < N; c++) {
        ctx.fillStyle = PAL.cellBg;
        ctx.beginPath();
        ctx.roundRect(fx + gap + c * (cellSz + gap), fy + gap + r * (cellSz + gap), cellSz, cellSz, 6);
        ctx.fill();
    }

    // tiles
    for (let r = 0; r < N; r++) for (let c = 0; c < N; c++) {
        const v = grid[r][c];
        if (!v) continue;
        let x = fx + gap + c * (cellSz + gap);
        let y = fy + gap + r * (cellSz + gap);
        let scale = 1;
        const sp = spawned.find(s => s.r === r && s.c === c && s.val === v);
        if (sp) scale = Math.min(1, sp.t * 1.4);
        drawTile(x, y, v, scale);
    }

    // HUD on overlay (crisp)
    overlayCtx.clearRect(0, 0, overlay.width, overlay.height);
    overlayCtx.textAlign = 'left';
    overlayCtx.fillStyle = PAL.title;
    overlayCtx.font = 'bold 44px sans-serif';
    overlayCtx.fillText('2048', fx, fy - 46);
    // score boxes
    drawScoreBox(fx + bw - 190, fy - 84, 90, score, 'SCORE');
    drawScoreBox(fx + bw - 92, fy - 84, 90, best, 'BEST');

    overlayCtx.textAlign = 'center';
    overlayCtx.font = '14px sans-serif';
    overlayCtx.fillStyle = aiMode ? '#8f7a66' : PAL.dim;
    overlayCtx.fillText(aiMode ? 'AI PLAYING — press an arrow key to take over'
                               : 'arrows/WASD slide · T AI · Z undo · R restart', w / 2, fy + bw + 34);

    if (won && !keepPlaying) {
        banner('YOU WIN! ' + score, 'SPACE to keep going · auto-restart soon');
    } else if (gameOver) {
        banner('GAME OVER', 'score ' + score + ' · auto-restart soon (or R)');
    }
}

function drawTile(x, y, v, scale) {
    const st = tileStyle(v);
    ctx.save();
    ctx.translate(x + cellSz / 2, y + cellSz / 2);
    ctx.scale(scale, scale);
    ctx.fillStyle = st.bg;
    ctx.beginPath();
    ctx.roundRect(-cellSz / 2, -cellSz / 2, cellSz, cellSz, 6);
    ctx.fill();
    ctx.fillStyle = st.fg;
    ctx.textAlign = 'center';
    ctx.textBaseline = 'middle';
    const digits = String(v).length;
    const size = digits <= 2 ? 0.46 : digits === 3 ? 0.38 : digits === 4 ? 0.3 : 0.24;
    ctx.font = 'bold ' + Math.floor(cellSz * size) + 'px sans-serif';
    ctx.fillText(String(v), 0, cellSz * 0.03);
    ctx.restore();
    ctx.textBaseline = 'alphabetic';
}

function drawScoreBox(x, y, w2, val, label) {
    overlayCtx.fillStyle = PAL.boardBg;
    overlayCtx.beginPath();
    overlayCtx.roundRect(x, y, w2, 52, 6);
    overlayCtx.fill();
    overlayCtx.fillStyle = '#eee4da';
    overlayCtx.font = '12px sans-serif';
    overlayCtx.textAlign = 'center';
    overlayCtx.fillText(label, x + w2 / 2, y + 18);
    overlayCtx.fillStyle = '#fff';
    overlayCtx.font = 'bold 20px sans-serif';
    overlayCtx.fillText(String(val), x + w2 / 2, y + 40);
}

function banner(title, sub) {
    const w = canvas.width, h = canvas.height;
    ctx.fillStyle = 'rgba(238,228,218,0.73)';
    ctx.fillRect(0, 0, w, h);
    ctx.fillStyle = PAL.text;
    ctx.font = 'bold 52px sans-serif';
    ctx.textAlign = 'center';
    ctx.fillText(title, w / 2, h / 2 - 8);
    ctx.font = '18px sans-serif';
    ctx.fillStyle = PAL.dim;
    ctx.fillText(sub, w / 2, h / 2 + 28);
}

// ---- input ----
function playerMove(d) {
    if (aiMode) aiMode = false;
    if (gameOver) return;
    if (won && !keepPlaying) { keepPlaying = true; return; }
    move(d);
}

canvas.addEventListener('keydown', (e) => {
    const k = e.key;
    if (k === 'ArrowLeft' || k === 'a') playerMove('left');
    else if (k === 'ArrowRight' || k === 'd') playerMove('right');
    else if (k === 'ArrowUp' || k === 'w') playerMove('up');
    else if (k === 'ArrowDown' || k === 's') playerMove('down');
    else if (k === 't') aiMode = !aiMode;
    else if (k === 'r') reset();
    else if (k === 'z') undo();
    e.preventDefault && e.preventDefault();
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