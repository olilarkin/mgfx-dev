// SNAKE — classic grid snake with a self-playing demo AI
// Controls: arrow keys / WASD steer (takes over from AI), T toggles AI,
//           SPACE pauses, any key after game over restarts.
// The game demonstrates itself: an AI plays with BFS pathfinding until you steer.

console.log('snake — Neon Serpent');

// ---- palette ----
const PAL = {
    bg: '#0d1117', grid: '#161b22', snake: '#3ddc84', snakeHead: '#7CFFB2',
    food: '#ff5c7a', foodGlow: '#ff2d55', ai: '#48b0ff', text: '#e6edf3',
    dim: 'rgba(230,237,243,0.55)', over: '#ff5c7a'
};

// ---- config ----
const GRID = 20;           // cells per side
const TICK = 0.11;         // seconds per snake step

// ---- state ----
let snake = [];            // array of {x,y}, head first
let dir = { x: 1, y: 0 };
let nextDir = { x: 1, y: 0 };
let food = { x: 10, y: 10 };
let score = 0, best = 0;
let alive = true, restartT = 0;
let paused = false;
let aiMode = true;         // self-play by default
let tickAcc = 0;
let fx = 0, fy = 0, cell = 30;   // field origin/size, refreshed every frame

function rnd(n) { return Math.floor(Math.random() * n); }

function placeFood() {
    for (let tries = 0; tries < 400; tries++) {
        const x = rnd(GRID), y = rnd(GRID);
        let onSnake = false;
        for (const s of snake) if (s.x === x && s.y === y) { onSnake = true; break; }
        if (!onSnake) { food = { x, y }; return; }
    }
}

function reset() {
    snake = [{ x: 8, y: 10 }, { x: 7, y: 10 }, { x: 6, y: 10 }, { x: 5, y: 10 }];
    dir = { x: 1, y: 0 }; nextDir = { x: 1, y: 0 };
    score = 0; alive = true; tickAcc = 0;
    placeFood();
}

// ---- AI: BFS from head to food, avoid walls and body ----
function aiStep() {
    const head = snake[0];
    const blocked = new Set();
    for (let i = 0; i < snake.length - 1; i++) blocked.add(snake[i].x + ',' + snake[i].y);
    const prev = new Map();
    const q = [[head.x, head.y]];
    const seen = new Set([head.x + ',' + head.y]);
    let found = null;
    while (q.length && !found) {
        const [cx, cy] = q.shift();
        const dirs = [[1, 0], [-1, 0], [0, 1], [0, -1]];
        for (const [dx, dy] of dirs) {
            const nx = cx + dx, ny = cy + dy, key = nx + ',' + ny;
            if (nx < 0 || ny < 0 || nx >= GRID || ny >= GRID) continue;
            if (seen.has(key) || blocked.has(key)) continue;
            seen.add(key); prev.set(key, cx + ',' + cy);
            if (nx === food.x && ny === food.y) { found = key; break; }
            q.push([nx, ny]);
        }
    }
    let stepDir = null;
    if (found) {
        // walk the path back to the first step from the head
        let cur = found;
        while (cur) {
            const p = prev.get(cur);
            if (!p) break;
            if (p === head.x + ',' + head.y) {
                const [px, py] = p.split(',').map(Number);
                const [cx, cy] = cur.split(',').map(Number);
                stepDir = { x: cx - px, y: cy - py };
                break;
            }
            cur = p;
        }
    }
    if (!stepDir) {
        // no path: pick any safe move that survives longest
        const dirs = [[1, 0], [-1, 0], [0, 1], [0, -1]];
        let bestDir = null, bestSpace = -1;
        for (const [dx, dy] of dirs) {
            if (dx === -dir.x && dy === -dir.y) continue;
            const nx = head.x + dx, ny = head.y + dy;
            if (nx < 0 || ny < 0 || nx >= GRID || ny >= GRID) continue;
            if (blocked.has(nx + ',' + ny)) continue;
            const space = floodSize(nx, ny, blocked);
            if (space > bestSpace) { bestSpace = space; bestDir = { x: dx, y: dy }; }
        }
        if (bestDir) stepDir = bestDir;
    }
    if (stepDir) nextDir = stepDir;
}

function floodSize(sx, sy, blocked) {
    const seen = new Set([sx + ',' + sy]);
    const q = [[sx, sy]];
    let n = 0;
    while (q.length && n < 200) {
        n++;
        const [cx, cy] = q.shift();
        const dirs = [[1, 0], [-1, 0], [0, 1], [0, -1]];
        for (const [dx, dy] of dirs) {
            const nx = cx + dx, ny = cy + dy, key = nx + ',' + ny;
            if (nx < 0 || ny < 0 || nx >= GRID || ny >= GRID) continue;
            if (seen.has(key) || blocked.has(key)) continue;
            seen.add(key); q.push([nx, ny]);
        }
    }
    return n;
}

// ---- logic ----
function step() {
    dir = nextDir;
    const head = snake[0];
    const nx = head.x + dir.x, ny = head.y + dir.y;
    if (nx < 0 || ny < 0 || nx >= GRID || ny >= GRID) { die(); return; }
    for (let i = 0; i < snake.length - 1; i++) {
        if (snake[i].x === nx && snake[i].y === ny) { die(); return; }
    }
    snake.unshift({ x: nx, y: ny });
    if (nx === food.x && ny === food.y) {
        score += 10; best = Math.max(best, score);
        placeFood();
    } else {
        snake.pop();
    }
}

function die() {
    alive = false; restartT = 2.5;
    best = Math.max(best, score);
}

function update(dt) {
    if (paused) return;
    if (!alive) {
        restartT -= dt;
        if (restartT <= 0) reset();
        return;
    }
    if (aiMode) aiStep();
    tickAcc += dt;
    while (tickAcc >= TICK) { tickAcc -= TICK; step(); }
}

// ---- drawing ----
function draw() {
    const w = canvas.width, h = canvas.height;
    ctx.fillStyle = PAL.bg;
    ctx.fillRect(0, 0, w, h);

    cell = Math.max(8, Math.min(Math.floor((w - 40) / GRID), Math.floor((h - 90) / GRID)));
    const fw = cell * GRID;
    fx = Math.floor((w - fw) / 2);
    fy = Math.floor((h - fw) / 2) + 14;

    // board + grid
    ctx.fillStyle = PAL.grid;
    ctx.fillRect(fx, fy, fw, fw);
    ctx.strokeStyle = 'rgba(255,255,255,0.04)';
    ctx.lineWidth = 1;
    for (let i = 1; i < GRID; i++) {
        ctx.beginPath();
        ctx.moveTo(fx + i * cell, fy); ctx.lineTo(fx + i * cell, fy + fw);
        ctx.moveTo(fx, fy + i * cell); ctx.lineTo(fx + fw, fy + i * cell);
        ctx.stroke();
    }
    ctx.strokeStyle = 'rgba(61,220,132,0.35)';
    ctx.lineWidth = 2;
    ctx.strokeRect(fx - 1, fy - 1, fw + 2, fw + 2);

    // food (apple with glow)
    const fcx = fx + food.x * cell + cell / 2, fcy = fy + food.y * cell + cell / 2;
    ctx.save();
    ctx.shadowColor = PAL.foodGlow; ctx.shadowBlur = 14;
    ctx.fillStyle = PAL.food;
    ctx.beginPath();
    ctx.arc(fcx, fcy, cell * 0.36, 0, Math.PI * 2);
    ctx.fill();
    ctx.restore();
    ctx.fillStyle = '#3ddc84';
    ctx.fillRect(fcx - 1, fcy - cell * 0.5, 2, cell * 0.18);

    // snake
    for (let i = snake.length - 1; i >= 0; i--) {
        const s = snake[i];
        const t = i / snake.length;
        ctx.fillStyle = i === 0 ? PAL.snakeHead : PAL.snake;
        ctx.globalAlpha = 1 - t * 0.45;
        const pad = cell * 0.08;
        ctx.beginPath();
        ctx.roundRect(fx + s.x * cell + pad, fy + s.y * cell + pad,
                      cell - pad * 2, cell - pad * 2, cell * 0.25);
        ctx.fill();
    }
    ctx.globalAlpha = 1;
    // eyes on head
    if (snake.length) {
        const hd = snake[0];
        const hx = fx + hd.x * cell + cell / 2, hy = fy + hd.y * cell + cell / 2;
        ctx.fillStyle = '#0d1117';
        const off = cell * 0.16;
        const px = dir.y !== 0 ? off : dir.x * off * 0.75;
        const py = dir.x !== 0 ? off : dir.y * off * 0.75;
        ctx.beginPath();
        ctx.arc(hx + px, hy + py - (dir.y !== 0 ? 0 : 0), cell * 0.07, 0, Math.PI * 2);
        ctx.fill();
    }

    // HUD
    ctx.textAlign = 'left';
    ctx.font = 'bold 22px sans-serif';
    ctx.fillStyle = PAL.text;
    ctx.fillText('SCORE ' + score, fx, fy - 26);
    ctx.textAlign = 'right';
    ctx.fillStyle = PAL.dim;
    ctx.fillText('BEST ' + best, fx + fw, fy - 26);

    ctx.textAlign = 'center';
    ctx.font = '13px sans-serif';
    ctx.fillStyle = aiMode ? PAL.ai : PAL.dim;
    ctx.fillText(aiMode ? 'AUTO-PLAY (AI) — press an arrow key to take over'
                        : 'YOU PLAY — press T to hand back to the AI', w / 2, fy + fw + 24);
    ctx.fillStyle = PAL.dim;
    ctx.fillText('arrows/WASD steer · SPACE pause · T toggle AI · R restart', w / 2, fy + fw + 44);

    if (paused && alive) {
        ctx.fillStyle = 'rgba(0,0,0,0.55)';
        ctx.fillRect(0, 0, w, h);
        ctx.fillStyle = PAL.text;
        ctx.font = 'bold 40px sans-serif';
        ctx.fillText('PAUSED', w / 2, h / 2);
        ctx.font = '16px sans-serif';
        ctx.fillText('press SPACE to resume', w / 2, h / 2 + 30);
    }

    if (!alive) {
        ctx.fillStyle = 'rgba(0,0,0,0.6)';
        ctx.fillRect(0, 0, w, h);
        ctx.fillStyle = PAL.over;
        ctx.font = 'bold 46px sans-serif';
        ctx.fillText('GAME OVER', w / 2, h / 2 - 10);
        ctx.fillStyle = PAL.text;
        ctx.font = '18px sans-serif';
        ctx.fillText('score ' + score + '  ·  best ' + best + '  ·  restarting…', w / 2, h / 2 + 26);
    }
}

// ---- input ----
function steer(x, y) {
    if (aiMode) aiMode = false;
    if (x === -dir.x && y === -dir.y) return; // no reversing
    if (x === dir.x && y === dir.y) return;
    nextDir = { x, y };
}

canvas.addEventListener('keydown', (e) => {
    const k = e.key;
    if (k === 'ArrowLeft' || k === 'a') { steer(-1, 0); e.preventDefault && e.preventDefault(); }
    else if (k === 'ArrowRight' || k === 'd') { steer(1, 0); }
    else if (k === 'ArrowUp' || k === 'w') { steer(0, -1); }
    else if (k === 'ArrowDown' || k === 's') { steer(0, 1); }
    else if (k === ' ') { paused = !paused; }
    else if (k === 't') { aiMode = !aiMode; }
    else if (k === 'r') { reset(); }
});

// ---- main loop: own time accumulator, dt clamped ----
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