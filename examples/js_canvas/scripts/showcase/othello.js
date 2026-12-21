// OTHELLO — Reversi with self-playing AI demo
// Controls: click a legal cell to place a disc (takes over Black), SPACE passes turn,
//           T toggles AI-vs-AI, H highlights legal moves, R restarts.
// Self-demonstrating: two heuristic AIs play the whole game without input.

console.log('othello — Disk Duel');

// ---- palette ----
const PAL = {
    bg: '#101820', board: '#14532d', boardLine: '#0c3b20', frame: '#0a0f14',
    black: '#111418', white: '#f2f2ee', legal: 'rgba(124,255,178,0.35)',
    legalHover: 'rgba(124,255,178,0.6)', text: '#e8f0e8', dim: 'rgba(232,240,232,0.55)',
    last: 'rgba(255,220,100,0.5)'
};

const N = 8;
let board, turn, aiVsAi = true, showLegal = true;
let moveHistory, lastMove, gameOver, msg, msgT;
let aiTimer = 0, aiDelay = 0.7;
let hoverCell = null;
let fx = 0, fy = 0, cellSz = 60;
let flipAnims = []; // {r,c,from,to,t}
let time = 0;

const DIRS = [[-1,-1],[-1,0],[-1,1],[0,-1],[0,1],[1,-1],[1,0],[1,1]];

function idx(r, c) { return r * N + c; }

function reset() {
    board = new Array(N * N).fill(0);
    board[idx(3, 3)] = 2; board[idx(4, 4)] = 2;
    board[idx(3, 4)] = 1; board[idx(4, 3)] = 1;
    turn = 1;
    moveHistory = [];
    lastMove = null;
    gameOver = false;
    msg = ''; msgT = 0;
    aiTimer = 0.8;
    flipAnims = [];
}

// ---- rules ----
function flipsFor(b, r, c, player) {
    if (b[idx(r, c)] !== 0) return null;
    const opp = 3 - player;
    const out = [];
    for (const [dr, dc] of DIRS) {
        let rr = r + dr, cc = c + dc;
        const line = [];
        while (rr >= 0 && rr < N && cc >= 0 && cc < N && b[idx(rr, cc)] === opp) {
            line.push(idx(rr, cc));
            rr += dr; cc += dc;
        }
        if (line.length && rr >= 0 && rr < N && cc >= 0 && cc < N && b[idx(rr, cc)] === player) {
            out.push(...line);
        }
    }
    return out.length ? out : null;
}

function legalMoves(b, player) {
    const moves = [];
    for (let r = 0; r < N; r++) for (let c = 0; c < N; c++) {
        const f = flipsFor(b, r, c, player);
        if (f) moves.push({ r, c, flips: f });
    }
    return moves;
}

function counts(b) {
    let bl = 0, wh = 0;
    for (const v of b) { if (v === 1) bl++; else if (v === 2) wh++; }
    return { bl, wh };
}

function applyMove(b, m, player) {
    b[idx(m.r, m.c)] = player;
    for (const f of m.flips) b[f] = player;
}

// ---- AI: positional weights + mobility, shallow search ----
const W8 = [
    120, -20, 20, 5, 5, 20, -20, 120,
    -20, -40, -5, -5, -5, -5, -40, -20,
     20,  -5, 15, 3, 3, 15,  -5,  20,
      5,  -5,  3, 3, 3,  3,  -5,   5,
      5,  -5,  3, 3, 3,  3,  -5,   5,
     20,  -5, 15, 3, 3, 15,  -5,  20,
    -20, -40,  -5, -5, -5,  -5, -40, -20,
    120, -20, 20, 5, 5, 20, -20, 120
];

function evaluate(b, player) {
    const opp = 3 - player;
    let pos = 0, mine = 0, theirs = 0;
    for (let i = 0; i < N * N; i++) {
        if (b[i] === player) { pos += W8[i]; mine++; }
        else if (b[i] === opp) { pos -= W8[i]; theirs++; }
    }
    const myMob = legalMoves(b, player).length;
    const opMob = legalMoves(b, opp).length;
    const mob = myMob + opMob ? 100 * (myMob - opMob) / (myMob + opMob) : 0;
    const empty = 64 - mine - theirs;
    const discWeight = empty < 12 ? 10 * (mine - theirs) : 0; // endgame: count discs
    return pos + mob * 2 + discWeight;
}

// negamax over board copies; score is from `player`'s point of view
function search(b, player, depth) {
    const moves = legalMoves(b, player);
    if (!moves.length) {
        if (!legalMoves(b, 3 - player).length) {
            // game over: evaluate by disc count
            const c = counts(b);
            const mine = player === 1 ? c.bl : c.wh;
            const theirs = player === 1 ? c.wh : c.bl;
            return (mine - theirs) * 1000;
        }
        return -search(b, 3 - player, depth); // pass
    }
    if (depth <= 0) return evaluate(b, player);
    let bestS = -1e9;
    for (const m of moves) {
        const nb = b.slice();
        applyMove(nb, m, player);
        const s = -search(nb, 3 - player, depth - 1);
        if (s > bestS) bestS = s;
    }
    return bestS;
}

function aiPick() {
    const moves = legalMoves(board, turn);
    if (!moves.length) return null;
    let bestM = moves[0], bestS = -1e9;
    for (const m of moves) {
        const nb = board.slice();
        applyMove(nb, m, turn);
        const s = -search(nb, 3 - turn, 2); // depth 2 plies ahead
        if (s > bestS) { bestS = s; bestM = m; }
    }
    return bestM;
}

// ---- turn flow ----
function doMove(m) {
    const player = turn;
    board[idx(m.r, m.c)] = player;
    for (const f of m.flips) {
        flipAnims.push({ r: Math.floor(f / N), c: f % N, from: 3 - player, to: player, t: 0 });
        board[f] = player;
    }
    moveHistory.push({ r: m.r, c: m.c, player });
    lastMove = m;
    nextTurn();
}

function nextTurn() {
    const opp = 3 - turn;
    if (legalMoves(board, opp).length) {
        turn = opp;
    } else if (legalMoves(board, turn).length) {
        msg = (opp === 1 ? 'Black' : 'White') + ' has no move — passes';
        msgT = 1.6;
    } else {
        gameOver = true;
        const c = counts(board);
        msg = c.bl > c.wh ? 'BLACK WINS ' + c.bl + '–' + c.wh
            : c.wh > c.bl ? 'WHITE WINS ' + c.wh + '–' + c.bl
            : 'DRAW ' + c.bl + '–' + c.wh;
        msgT = 0;
    }
    aiTimer = aiDelay;
}

function tryPlayerMove(r, c) {
    if (gameOver) return false;
    const m = legalMoves(board, turn).find(mv => mv.r === r && mv.c === c);
    if (!m) return false;
    doMove(m);
    return true;
}

// ---- update ----
function update(dt) {
    time += dt;
    msgT = Math.max(0, msgT - dt);
    for (const fa of flipAnims) fa.t += dt * 3;
    flipAnims = flipAnims.filter(fa => fa.t < 1);

    if (gameOver) {
        // auto-restart after a pause so the demo loops forever
        aiTimer -= dt;
        if (aiTimer <= -4) reset();
        return;
    }
    if (aiVsAi || !shipHasHuman()) {
        aiTimer -= dt;
        if (aiTimer <= 0) {
            const m = aiPick();
            if (m) doMove(m);
            else nextTurn();
        }
    }
}

let humanTurn = false; // set when a human clicks
function shipHasHuman() { return !aiVsAi && humanTurn; }

// ---- drawing ----
function layout() {
    const w = canvas.width, h = canvas.height;
    cellSz = Math.max(20, Math.min(Math.floor((w - 60) / N), Math.floor((h - 110) / N)));
    const bw = cellSz * N;
    fx = Math.floor((w - bw) / 2);
    fy = Math.floor((h - bw) / 2) + 18;
}

function drawDisc(x, y, r, color, alpha) {
    ctx.globalAlpha = alpha === undefined ? 1 : alpha;
    ctx.beginPath();
    ctx.arc(x, y, r, 0, Math.PI * 2);
    ctx.fillStyle = color;
    ctx.fill();
    // sheen
    const g = ctx.createRadialGradient(x - r * 0.3, y - r * 0.3, r * 0.1, x, y, r);
    g.addColorStop(0, color === PAL.black ? 'rgba(255,255,255,0.25)' : 'rgba(255,255,255,0.9)');
    g.addColorStop(1, 'rgba(0,0,0,0)');
    ctx.fillStyle = g;
    ctx.fill();
    ctx.globalAlpha = 1;
}

function draw() {
    const w = canvas.width, h = canvas.height;
    layout();
    ctx.fillStyle = PAL.bg;
    ctx.fillRect(0, 0, w, h);

    const bw = cellSz * N;
    // frame
    ctx.fillStyle = PAL.frame;
    ctx.beginPath();
    ctx.roundRect(fx - 10, fy - 10, bw + 20, bw + 20, 8);
    ctx.fill();
    // board
    ctx.fillStyle = PAL.board;
    ctx.fillRect(fx, fy, bw, bw);

    // grid
    ctx.strokeStyle = PAL.boardLine;
    ctx.lineWidth = 1;
    for (let i = 0; i <= N; i++) {
        ctx.beginPath();
        ctx.moveTo(fx + i * cellSz, fy); ctx.lineTo(fx + i * cellSz, fy + bw);
        ctx.moveTo(fx, fy + i * cellSz); ctx.lineTo(fx + bw, fy + i * cellSz);
        ctx.stroke();
    }
    // star points
    ctx.fillStyle = PAL.boardLine;
    for (const [sr, sc] of [[2, 2], [2, 6], [6, 2], [6, 6]]) {
        ctx.beginPath();
        ctx.arc(fx + sc * cellSz, fy + sr * cellSz, 3, 0, Math.PI * 2);
        ctx.fill();
    }

    // legal move hints (only in human mode)
    if (showLegal && !aiVsAi && !gameOver) {
        const pulse = 0.6 + 0.4 * Math.sin(time * 4);
        for (const m of legalMoves(board, turn)) {
            const x = fx + m.c * cellSz + cellSz / 2;
            const y = fy + m.r * cellSz + cellSz / 2;
            const hov = hoverCell && hoverCell.r === m.r && hoverCell.c === m.c;
            ctx.fillStyle = hov ? PAL.legalHover : PAL.legal;
            ctx.globalAlpha = hov ? 1 : pulse;
            ctx.beginPath();
            ctx.arc(x, y, cellSz * (hov ? 0.34 : 0.16), 0, Math.PI * 2);
            ctx.fill();
        }
        ctx.globalAlpha = 1;
    }

    // discs
    const r = cellSz * 0.38;
    for (let rr = 0; rr < N; rr++) for (let cc = 0; cc < N; cc++) {
        const v = board[idx(rr, cc)];
        if (!v) continue;
        const x = fx + cc * cellSz + cellSz / 2;
        const y = fy + rr * cellSz + cellSz / 2;
        // check flip animation
        const fa = flipAnims.find(f => f.r === rr && f.c === cc);
        if (fa) {
            // squash horizontally through the flip
            const sq = Math.abs(Math.cos(fa.t * Math.PI));
            ctx.save();
            ctx.translate(x, y);
            ctx.scale(Math.max(0.08, sq), 1);
            const col = fa.t < 0.5 ? (fa.from === 1 ? PAL.black : PAL.white)
                                   : (fa.to === 1 ? PAL.black : PAL.white);
            drawDisc(0, 0, r, col);
            ctx.restore();
        } else {
            drawDisc(x, y, r, v === 1 ? PAL.black : PAL.white);
        }
    }

    // last move marker
    if (lastMove && flipAnims.length === 0) {
        const x = fx + lastMove.c * cellSz + cellSz / 2;
        const y = fy + lastMove.r * cellSz + cellSz / 2;
        ctx.strokeStyle = PAL.last;
        ctx.lineWidth = 2;
        ctx.beginPath();
        ctx.arc(x, y, r + 3, 0, Math.PI * 2);
        ctx.stroke();
    }

    // HUD
    const c = counts(board);
    overlayCtx.clearRect(0, 0, overlay.width, overlay.height);
    overlayCtx.font = 'bold 18px monospace';
    overlayCtx.textAlign = 'left';
    overlayCtx.fillStyle = PAL.dim;
    overlayCtx.fillText('OTHELLO', 18, 30);
    // score chips
    drawChip(overlayCtx, 18, 44, c.bl, PAL.black, 'BLACK' + (turn === 1 && !gameOver ? ' ◀' : ''));
    drawChip(overlayCtx, 130, 44, c.wh, PAL.white, 'WHITE' + (turn === 2 && !gameOver ? ' ◀' : ''));

    overlayCtx.font = '13px monospace';
    overlayCtx.textAlign = 'center';
    overlayCtx.fillStyle = PAL.dim;
    const mode = aiVsAi ? 'AI vs AI (demo) — click to play as Black'
                        : 'click a glowing cell to move · SPACE pass · T AI demo · H hints · R restart';
    overlayCtx.fillText(mode, w / 2, h - 34);
    if (msgT > 0) {
        overlayCtx.fillStyle = '#ffd966';
        overlayCtx.fillText(msg, w / 2, h - 16);
    }
    if (gameOver) {
        overlayCtx.fillStyle = 'rgba(0,0,0,0.55)';
        overlayCtx.fillRect(0, 0, w, h);
        overlayCtx.font = 'bold 40px monospace';
        overlayCtx.fillStyle = PAL.text;
        overlayCtx.fillText(msg, w / 2, h / 2 - 8);
        overlayCtx.font = '16px monospace';
        overlayCtx.fillStyle = PAL.dim;
        overlayCtx.fillText('new game soon… (or press R)', w / 2, h / 2 + 26);
    }
}

function drawChip(o, x, y, n, color, label) {
    o.beginPath();
    o.arc(x + 10, y + 10, 10, 0, Math.PI * 2);
    o.fillStyle = color;
    o.fill();
    o.strokeStyle = 'rgba(255,255,255,0.3)';
    o.lineWidth = 1;
    o.stroke();
    o.font = 'bold 16px monospace';
    o.textAlign = 'left';
    o.fillStyle = PAL.text;
    o.fillText(n + '  ' + label, x + 26, y + 16);
}

// ---- input ----
function cellFromEvent(e) {
    const c = Math.floor((e.clientX - fx) / cellSz);
    const r = Math.floor((e.clientY - fy) / cellSz);
    if (r >= 0 && r < N && c >= 0 && c < N) return { r, c };
    return null;
}

canvas.addEventListener('mousemove', (e) => { hoverCell = cellFromEvent(e); });
canvas.addEventListener('click', (e) => {
    const cell = cellFromEvent(e);
    if (!cell) return;
    if (gameOver) { reset(); return; }
    if (aiVsAi) { aiVsAi = false; humanTurn = true; }
    humanTurn = true;
    tryPlayerMove(cell.r, cell.c);
});
canvas.addEventListener('keydown', (e) => {
    const k = e.key;
    if (k === 't') { aiVsAi = !aiVsAi; aiTimer = 0.5; }
    else if (k === 'h') showLegal = !showLegal;
    else if (k === 'r') reset();
    else if (k === ' ') { if (!aiVsAi) nextTurn(); }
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