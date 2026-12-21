// MEMORY MATCH — card pairs game with a remembering AI
// Controls: click cards to flip (takes over), T toggles AI demo, R restarts.
// Self-demonstrating: the AI flips cards, "remembers" seen positions and
// clears the board round after round without any input.

console.log('memory_match — Card Recall');

// ---- palette ----
const PAL = {
    bg: '#191d2b', table: '#20304a', tableEdge: '#16233a',
    back: '#3d5a80', backHi: '#5a7ea8', backPattern: 'rgba(255,255,255,0.10)',
    text: '#eef2f8', dim: 'rgba(238,242,248,0.55)', ai: '#7CFFB2', gold: '#ffd166'
};
const CARD_COLORS = [
    '#e74c3c', '#e67e22', '#f1c40f', '#2ecc71',
    '#1abc9c', '#3498db', '#9b59b6', '#e84393'
];
const SHAPES = ['circle', 'triangle', 'square', 'diamond', 'star', 'hex', 'heart', 'cross'];

const PAIRS = 8;
let cards;          // {i, color, shape, state: 0 down,1 up,2 matched, flipT, popT}
let firstPick = -1, secondPick = -1;
let pickT = 0;
let moves = 0, matched = 0;
let aiMode = true;
let aiT = 0;
let aiMemory = {};  // card index -> time first seen (for the demo brain)
let aiPlan = null;  // {a, b} known pair to grab
let time = 0;
let fx = 0, fy = 0, cardW = 90, cardH = 120, gapX = 14, gapY = 14;
let cols = 4, rows = 4;

function reset() {
    const deck = [];
    for (let i = 0; i < PAIRS; i++) {
        deck.push({ color: i, shape: i });
        deck.push({ color: i, shape: i });
    }
    // shuffle (Fisher-Yates)
    for (let i = deck.length - 1; i > 0; i--) {
        const j = Math.floor(Math.random() * (i + 1));
        [deck[i], deck[j]] = [deck[j], deck[i]];
    }
    cards = deck.map((d, i) => ({
        i, color: d.color, shape: d.shape, state: 0, flipT: 0, popT: 0
    }));
    firstPick = -1; secondPick = -1;
    moves = 0; matched = 0;
    aiMemory = {}; aiPlan = null; aiT = 0.7;
}

function cardAt(x, y) {
    for (let i = 0; i < cards.length; i++) {
        const c = i % cols, r = Math.floor(i / cols);
        const cx2 = fx + c * (cardW + gapX), cy2 = fy + r * (cardH + gapY);
        if (x >= cx2 && x <= cx2 + cardW && y >= cy2 && y <= cy2 + cardH) return i;
    }
    return -1;
}

function flipUp(i) {
    if (i < 0 || cards[i].state !== 0) return false;
    cards[i].state = 1;
    if (firstPick < 0) {
        firstPick = i;
    } else if (secondPick < 0) {
        secondPick = i;
        moves++;
        pickT = 0;
    }
    return true;
}

function resolvePairs() {
    if (firstPick >= 0 && secondPick >= 0) {
        const a = cards[firstPick], b = cards[secondPick];
        if (a.color === b.color) {
            a.state = 2; b.state = 2;
            a.popT = 1; b.popT = 1;
            matched++;
            firstPick = -1; secondPick = -1;
            if (matched === PAIRS) {
                // board cleared — reshuffle for the endless demo
                setTimeoutish(1.4, () => { reset(); });
            }
        } else {
            setTimeoutish(0.85, () => {
                if (cards[firstPick]) cards[firstPick].state = 0;
                if (cards[secondPick]) cards[secondPick].state = 0;
                firstPick = -1; secondPick = -1;
            });
        }
    }
}

// tiny scheduler
let timers = [];
function setTimeoutish(sec, fn) { timers.push({ t: sec, fn }); }
function runTimers(dt) {
    for (const tm of timers) tm.t -= dt;
    const due = timers.filter(tm => tm.t <= 0);
    timers = timers.filter(tm => tm.t > 0);
    for (const tm of due) tm.fn();
}

// ---- AI: remember every flipped card; grab known pairs, else explore ----
function aiStep() {
    if (firstPick >= 0 && secondPick >= 0) return; // resolving
    // known pair available?
    const seen = {};
    for (const k in aiMemory) {
        const i = parseInt(k, 10);
        if (cards[i].state === 0) {
            const c = cards[i].color;
            if (seen[c] !== undefined) {
                flipUp(seen[c]); flipUp(i);
                return;
            }
            seen[c] = i;
        }
    }
    // explore: flip an unknown card
    const unknown = [];
    for (const card of cards) {
        if (card.state === 0 && aiMemory[card.i] === undefined) unknown.push(card.i);
    }
    if (!unknown.length) {
        // everything seen but no pair face-down: flip any down card
        for (const card of cards) if (card.state === 0) { flipUp(card.i); return; }
        return;
    }
    const pick = unknown[Math.floor(Math.random() * unknown.length)];
    aiMemory[pick] = time;
    flipUp(pick);
}

// ---- update ----
function update(dt) {
    time += dt;
    runTimers(dt);
    for (const c of cards) {
        // flip animation toward target state
        const target = (c.state === 0) ? 0 : 1;
        c.flipT += (target - c.flipT) * Math.min(1, dt * 10);
        if (Math.abs(c.flipT - target) < 0.01) c.flipT = target;
        c.popT = Math.max(0, c.popT - dt * 2);
    }
    if (firstPick >= 0 && secondPick >= 0) {
        pickT += dt;
        if (pickT > 0.45) resolvePairs();
    }
    if (aiMode) {
        aiT -= dt;
        if (aiT <= 0 && firstPick < 0) {
            aiT = 0.75;
            aiStep();
        } else if (aiT <= 0) {
            aiT = 0.2;
        }
    }
}

// ---- drawing ----
function layout() {
    const w = canvas.width, h = canvas.height;
    cols = 4; rows = 4;
    const availW = w - 80, availH = h - 150;
    cardW = Math.min(110, Math.floor((availW - gapX * (cols - 1)) / cols));
    cardH = Math.min(140, Math.floor((availH - gapY * (rows - 1)) / rows));
    cardH = Math.min(cardH, Math.floor(cardW * 1.3));
    const totalW = cardW * cols + gapX * (cols - 1);
    const totalH = cardH * rows + gapY * (rows - 1);
    fx = Math.floor((w - totalW) / 2);
    fy = Math.floor((h - totalH) / 2) + 26;
}

function drawShape(o, shape, x, y, r, color) {
    o.fillStyle = color;
    o.beginPath();
    if (shape === 'circle') {
        o.arc(x, y, r, 0, Math.PI * 2);
    } else if (shape === 'triangle') {
        o.moveTo(x, y - r);
        o.lineTo(x + r * 0.9, y + r * 0.7);
        o.lineTo(x - r * 0.9, y + r * 0.7);
        o.closePath();
    } else if (shape === 'square') {
        o.rect(x - r * 0.8, y - r * 0.8, r * 1.6, r * 1.6);
    } else if (shape === 'diamond') {
        o.moveTo(x, y - r); o.lineTo(x + r * 0.75, y);
        o.lineTo(x, y + r); o.lineTo(x - r * 0.75, y);
        o.closePath();
    } else if (shape === 'star') {
        for (let k = 0; k < 10; k++) {
            const rr = k % 2 ? r * 0.45 : r;
            const a = -Math.PI / 2 + k * Math.PI / 5;
            if (k === 0) o.moveTo(x + Math.cos(a) * rr, y + Math.sin(a) * rr);
            else o.lineTo(x + Math.cos(a) * rr, y + Math.sin(a) * rr);
        }
        o.closePath();
    } else if (shape === 'hex') {
        for (let k = 0; k < 6; k++) {
            const a = k * Math.PI / 3;
            if (k === 0) o.moveTo(x + Math.cos(a) * r, y + Math.sin(a) * r);
            else o.lineTo(x + Math.cos(a) * r, y + Math.sin(a) * r);
        }
        o.closePath();
    } else if (shape === 'heart') {
        o.moveTo(x, y + r * 0.7);
        o.bezierCurveTo(x - r * 1.2, y - r * 0.2, x - r * 0.5, y - r, x, y - r * 0.35);
        o.bezierCurveTo(x + r * 0.5, y - r, x + r * 1.2, y - r * 0.2, x, y + r * 0.7);
        o.closePath();
    } else { // cross
        const t = r * 0.32;
        o.moveTo(x - t, y - r); o.lineTo(x + t, y - r); o.lineTo(x + t, y - t);
        o.lineTo(x + r, y - t); o.lineTo(x + r, y + t); o.lineTo(x + t, y + t);
        o.lineTo(x + t, y + r); o.lineTo(x - t, y + r); o.lineTo(x - t, y + t);
        o.lineTo(x - r, y + t); o.lineTo(x - r, y - t); o.lineTo(x - t, y - t);
        o.closePath();
    }
    o.fill();
}

function drawCard(c) {
    const col = c.i % cols, row = Math.floor(c.i / cols);
    let x = fx + col * (cardW + gapX);
    let y = fy + row * (cardH + gapY);
    // pop on match
    const pop = c.popT > 0 ? 1 + Math.sin(c.popT * Math.PI) * 0.08 : 1;
    ctx.save();
    ctx.translate(x + cardW / 2, y + cardH / 2);
    ctx.scale(pop, pop);
    // horizontal squash = flip animation
    const sq = Math.abs(Math.cos(c.flipT * Math.PI));
    ctx.scale(Math.max(0.02, sq), 1);
    const faceUp = c.flipT > 0.5;
    const hw = cardW / 2, hh = cardH / 2;

    if (!faceUp) {
        // back
        ctx.fillStyle = PAL.back;
        ctx.beginPath();
        ctx.roundRect(-hw, -hh, cardW, cardH, 8);
        ctx.fill();
        ctx.strokeStyle = PAL.backHi;
        ctx.lineWidth = 2;
        ctx.beginPath();
        ctx.roundRect(-hw + 4, -hh + 4, cardW - 8, cardH - 8, 6);
        ctx.stroke();
        // pattern: diagonal stripes
        ctx.save();
        ctx.beginPath();
        ctx.roundRect(-hw + 4, -hh + 4, cardW - 8, cardH - 8, 6);
        ctx.clip();
        ctx.strokeStyle = PAL.backPattern;
        ctx.lineWidth = 4;
        for (let k = -cardH; k < cardW; k += 12) {
            ctx.beginPath();
            ctx.moveTo(-hw + k, -hh);
            ctx.lineTo(-hw + k + cardH, hh);
            ctx.stroke();
        }
        ctx.restore();
    } else {
        // face
        ctx.fillStyle = '#f7f4ec';
        ctx.beginPath();
        ctx.roundRect(-hw, -hh, cardW, cardH, 8);
        ctx.fill();
        const color = CARD_COLORS[c.color];
        drawShape(ctx, SHAPES[c.shape], 0, 0, Math.min(cardW, cardH) * 0.28, color);
        if (c.state === 2) {
            // matched: golden ring
            ctx.strokeStyle = PAL.gold;
            ctx.lineWidth = 3;
            ctx.beginPath();
            ctx.roundRect(-hw + 2, -hh + 2, cardW - 4, cardH - 4, 7);
            ctx.stroke();
        }
    }
    ctx.restore();
}

function draw() {
    const w = canvas.width, h = canvas.height;
    layout();
    ctx.fillStyle = PAL.bg;
    ctx.fillRect(0, 0, w, h);

    // felt table
    const totalW = cardW * cols + gapX * (cols - 1);
    const totalH = cardH * rows + gapY * (rows - 1);
    ctx.fillStyle = PAL.table;
    ctx.beginPath();
    ctx.roundRect(fx - 24, fy - 24, totalW + 48, totalH + 48, 16);
    ctx.fill();
    ctx.strokeStyle = PAL.tableEdge;
    ctx.lineWidth = 4;
    ctx.beginPath();
    ctx.roundRect(fx - 24, fy - 24, totalW + 48, totalH + 48, 16);
    ctx.stroke();

    for (const c of cards) drawCard(c);

    // HUD
    overlayCtx.clearRect(0, 0, overlay.width, overlay.height);
    overlayCtx.font = 'bold 22px monospace';
    overlayCtx.textAlign = 'left';
    overlayCtx.fillStyle = PAL.dim;
    overlayCtx.fillText('PAIRS ' + matched + '/' + PAIRS, fx, fy - 40);
    overlayCtx.textAlign = 'right';
    overlayCtx.fillText('MOVES ' + moves, fx + totalW, fy - 40);
    overlayCtx.textAlign = 'center';
    overlayCtx.font = '13px monospace';
    overlayCtx.fillStyle = aiMode ? PAL.ai : PAL.dim;
    overlayCtx.fillText(aiMode ? 'AI DEMO (it remembers!) — click a card to play'
                               : 'click cards to find pairs · T AI · R restart', w / 2, fy + totalH + 48);

    if (matched === PAIRS) {
        overlayCtx.font = 'bold 40px monospace';
        overlayCtx.fillStyle = PAL.ai;
        overlayCtx.fillText('BOARD CLEAR!', w / 2, h / 2 - 6);
        overlayCtx.font = '15px monospace';
        overlayCtx.fillStyle = PAL.dim;
        overlayCtx.fillText('shuffling a fresh deck…', w / 2, h / 2 + 24);
    }
}

// ---- input ----
canvas.addEventListener('click', (e) => {
    const i = cardAt(e.clientX, e.clientY);
    if (i < 0 || cards[i].state !== 0) return;
    aiMode = false;
    flipUp(i);
});
canvas.addEventListener('keydown', (e) => {
    if (e.key === 't') aiMode = !aiMode;
    else if (e.key === 'r') reset();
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