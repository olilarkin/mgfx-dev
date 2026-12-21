// SIMON — classic four-pad memory game with attract mode
// Controls: click a pad (or keys 1-4) to repeat the sequence, SPACE next round,
//           T toggles attract/demo mode, R restarts.
// Self-demonstrating: in attract mode the game plays itself flawlessly,
// cycling through rounds forever so it animates without any input.

console.log('simon — Four Tones Memory');

// ---- palette ----
const PADS = [
    { color: '#e74c3c', lit: '#ff8a7a', dim: '#5c1f1a' },  // red    (right)
    { color: '#f1c40f', lit: '#ffe98a', dim: '#5c4d09' },  // yellow (bottom)
    { color: '#2ecc71', lit: '#8dffb9', dim: '#145c33' },  // green  (left)
    { color: '#3498db', lit: '#8ecfff', dim: '#173f5c' }   // blue   (top)
];
const PAL = { bg: '#12141c', hub: '#1c2030', text: '#e8ecf4', dim: 'rgba(232,236,244,0.55)' };

// ---- state ----
let sequence = [];       // pad indices
let phase = 'idle';      // 'idle' | 'showing' | 'input' | 'win' | 'lose'
let showIdx = 0, showT = 0;
let inputIdx = 0;
let litPad = -1, litT = 0;
let round = 0, bestRound = 0;
let attract = true;      // self-play demo
let msg = '', msgT = 0;
let cx = 0, cy = 0, padR = 150, padGap = 14, innerR = 62;
let time = 0;
let shakeT = 0;

function nextRound() {
    sequence.push(Math.floor(Math.random() * 4));
    round = sequence.length;
    bestRound = Math.max(bestRound, round);
    phase = 'showing';
    showIdx = 0; showT = 0.35;
    inputIdx = 0;
}

function reset() {
    sequence = [];
    round = 0;
    phase = 'idle';
    litPad = -1;
    msg = ''; msgT = 0;
    nextRound();
}

function padAt(x, y) {
    const dx = x - cx, dy = y - cy;
    const d = Math.hypot(dx, dy);
    if (d < innerR || d > padR + padGap + 8) return -1;
    // drawn pad p spans angles (p*90-90)..(p*90+90) degrees (canvas: 0=right, +y down)
    const a = Math.atan2(dy, dx); // -PI..PI
    const p = Math.round(a / (Math.PI / 2));
    return ((p % 4) + 4) % 4;
}

function pressPad(p) {
    if (phase !== 'input' || p < 0) return;
    litPad = p; litT = 0.22;
    if (p === sequence[inputIdx]) {
        inputIdx++;
        if (inputIdx >= sequence.length) {
            // round cleared
            phase = 'idle';
            msg = 'ROUND ' + round + ' CLEAR';
            msgT = 1.2;
            setTimeoutish(0.9, nextRound);
        }
    } else {
        phase = 'lose';
        shakeT = 0.5;
        msg = 'WRONG PAD — it was ' + (sequence[inputIdx] + 1);
        msgT = 2.5;
        setTimeoutish(2.2, () => { sequence = []; round = 0; nextRound(); });
    }
}

// tiny scheduled-callback helper (no deps)
let timers = [];
function setTimeoutish(sec, fn) { timers.push({ t: sec, fn }); }
function runTimers(dt) {
    for (const tm of timers) tm.t -= dt;
    const due = timers.filter(tm => tm.t <= 0);
    timers = timers.filter(tm => tm.t > 0);
    for (const tm of due) tm.fn();
}

// ---- attract mode: play the sequence perfectly ----
function attractStep(dt) {
    if (phase === 'showing') return; // showing already drives the lights
    if (phase === 'input') {
        showT -= dt;
        if (showT <= 0) {
            showT = 0.42;
            pressPad(sequence[inputIdx]);
        }
    }
}

// ---- update ----
function update(dt) {
    time += dt;
    runTimers(dt);
    shakeT = Math.max(0, shakeT - dt);
    msgT = Math.max(0, msgT - dt);
    litT = Math.max(0, litT - dt);
    if (litT <= 0 && phase !== 'showing') litPad = -1;

    if (phase === 'showing') {
        showT -= dt;
        if (showT <= 0) {
            if (showIdx < sequence.length) {
                const speed = Math.max(0.22, 0.55 - sequence.length * 0.012);
                litPad = sequence[showIdx];
                litT = speed * 0.62;
                showIdx++;
                showT = speed;
            } else {
                litPad = -1;
                phase = 'input';
                showT = 0.6;
            }
        }
    } else if (attract) {
        attractStep(dt);
    }
}

// ---- drawing ----
function layout() {
    const w = canvas.width, h = canvas.height;
    padR = Math.max(70, Math.min(w, h) * 0.30);
    innerR = padR * 0.40;
    cx = w / 2; cy = h / 2 + 14;
    padGap = padR * 0.06;
}

function drawPad(p, lit) {
    const pal = PADS[p];
    // wedge geometry
    const a0 = (p * 90 - 90 + 4) * Math.PI / 180;   // start angle, small gap
    const a1 = (p * 90 + 90 - 4) * Math.PI / 180;
    ctx.beginPath();
    ctx.arc(cx, cy, padR + padGap, a0, a1);
    ctx.arc(cx, cy, innerR, a1, a0, true);
    ctx.closePath();
    ctx.fillStyle = lit ? pal.lit : pal.dim;
    if (lit) {
        ctx.save();
        ctx.shadowColor = pal.color;
        ctx.shadowBlur = 40;
        ctx.fill();
        ctx.restore();
        ctx.fillStyle = pal.lit;
    } else {
        ctx.fill();
    }
    ctx.strokeStyle = 'rgba(0,0,0,0.4)';
    ctx.lineWidth = 3;
    ctx.stroke();
    // number badge
    const mid = (a0 + a1) / 2;
    const br = (innerR + padR + padGap) / 2;
    ctx.fillStyle = lit ? 'rgba(0,0,0,0.6)' : 'rgba(255,255,255,0.25)';
    ctx.font = 'bold ' + Math.floor(padR * 0.14) + 'px sans-serif';
    ctx.textAlign = 'center';
    ctx.textBaseline = 'middle';
    ctx.fillText(String(p + 1), cx + Math.cos(mid) * br, cy + Math.sin(mid) * br);
    ctx.textBaseline = 'alphabetic';
}

function draw() {
    const w = canvas.width, h = canvas.height;
    layout();
    ctx.fillStyle = PAL.bg;
    ctx.fillRect(0, 0, w, h);

    ctx.save();
    if (shakeT > 0) {
        ctx.translate((Math.random() - 0.5) * shakeT * 24, (Math.random() - 0.5) * shakeT * 24);
    }
    for (let p = 0; p < 4; p++) drawPad(p, litPad === p);
    ctx.restore();

    // hub
    ctx.beginPath();
    ctx.arc(cx, cy, innerR - 6, 0, Math.PI * 2);
    ctx.fillStyle = PAL.hub;
    ctx.fill();
    ctx.strokeStyle = 'rgba(255,255,255,0.12)';
    ctx.lineWidth = 2;
    ctx.stroke();
    ctx.fillStyle = PAL.text;
    ctx.font = 'bold ' + Math.floor(innerR * 0.42) + 'px sans-serif';
    ctx.textAlign = 'center';
    ctx.fillText(String(round), cx, cy + innerR * 0.14);
    ctx.font = Math.floor(innerR * 0.18) + 'px sans-serif';
    ctx.fillStyle = PAL.dim;
    ctx.fillText('ROUND', cx, cy - innerR * 0.3);

    // HUD
    overlayCtx.clearRect(0, 0, overlay.width, overlay.height);
    overlayCtx.textAlign = 'left';
    overlayCtx.font = 'bold 20px monospace';
    overlayCtx.fillStyle = PAL.dim;
    overlayCtx.fillText('BEST ROUND ' + bestRound, 18, 32);
    overlayCtx.textAlign = 'right';
    overlayCtx.fillStyle = attract ? '#7CFFB2' : PAL.dim;
    overlayCtx.fillText(attract ? 'ATTRACT MODE' : 'YOUR TURN', w - 18, 32);

    overlayCtx.textAlign = 'center';
    overlayCtx.font = '14px monospace';
    overlayCtx.fillStyle = PAL.dim;
    const hint = phase === 'showing' ? 'WATCH…'
               : phase === 'input' ? 'REPEAT THE SEQUENCE'
               : phase === 'idle' ? 'GET READY…'
               : msg;
    overlayCtx.fillText(hint, w / 2, h - 40);
    overlayCtx.fillStyle = 'rgba(232,236,244,0.35)';
    overlayCtx.fillText('click pads or keys 1-4 · SPACE next · T attract · R restart', w / 2, h - 18);

    if (msgT > 0 && phase !== 'lose') {
        overlayCtx.font = 'bold 30px monospace';
        overlayCtx.fillStyle = '#7CFFB2';
        overlayCtx.fillText(msg, w / 2, 64);
    }
}

// ---- input ----
canvas.addEventListener('mousedown', (e) => {
    const p = padAt(e.clientX, e.clientY);
    if (attract && p >= 0) attract = false;
    if (phase === 'idle' && !sequence.length) { nextRound(); return; }
    pressPad(p);
});
canvas.addEventListener('keydown', (e) => {
    const k = e.key;
    if (k >= '1' && k <= '4') {
        if (attract) attract = false;
        pressPad(parseInt(k, 10) - 1);
    } else if (k === ' ') {
        if (phase === 'idle' && !sequence.length) nextRound();
    } else if (k === 't') {
        attract = !attract;
        if (!attract && phase === 'input') { /* keep state */ }
    } else if (k === 'r') { timers = []; reset(); }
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