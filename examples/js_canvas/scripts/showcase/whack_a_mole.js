// WHACK-A-MOLE — garden mayhem with an auto-whacking demo
// Controls: click moles to whack them, SPACE whacks the nearest mole,
//           T toggles auto-demo, R restarts a round.
// Self-demonstrating: in auto mode a mechanical mallet whacks moles by itself,
// rounds loop forever with a timer and score.

console.log('whack_a_mole — Garden Bonanza');

// ---- palette ----
const PAL = {
    sky1: '#87ceeb', sky2: '#c9ecf7', grass1: '#5cb85c', grass2: '#3e8e41',
    dirt: '#6b4a2f', dirtDark: '#54371f', hole: '#241608',
    mole: '#8d6e4d', moleBelly: '#c9a87c', nose: '#ff8fa3',
    text: '#2c3e2c', textLight: 'rgba(44,62,44,0.6)',
    mallet: '#a0522d', malletHead: '#c1743d', spark: '#ffd966'
};

const HOLES = 9; // 3x3
let moles;        // {state: 0 hidden,1 rising,2 up,3 whacked,4 hiding, t, upTime, x, y, hue}
let score = 0, combo = 0, bestCombo = 0;
let roundTime = 45, timeLeft = 45;
let autoMode = true;
let spawnT = 0;
let mallet = { x: 0, y: 0, targetX: 0, targetY: 0, swing: 0 };
let autoCd = 0;         // auto-mallet cooldown
let sparks = [];
let fx = 0, fy = 0, holeR = 60, colGap = 0, rowGap = 0;
let time = 0, clouds = [];
let over = false, overT = 0;

function resetRound() {
    score = 0; combo = 0; bestCombo = 0;
    timeLeft = roundTime;
    over = false; overT = 0;
    moles = [];
    for (let i = 0; i < HOLES; i++) {
        moles.push({ state: 0, t: 0, upTime: 0, row: Math.floor(i / 3), col: i % 3, jitter: Math.random() * 6.28 });
    }
    spawnT = 0.4;
}

function holeCenter(row, col) {
    return { x: fx + col * (holeR * 2 + colGap) + holeR + colGap / 2,
             y: fy + row * (holeR * 1.3 + rowGap) + holeR * 0.65 };
}

function whack(i) {
    const m = moles[i];
    if (m.state !== 1 && m.state !== 2) {
        combo = 0;
        return false;
    }
    m.state = 3; m.t = 0;
    score += 10 + combo * 2;
    combo++;
    bestCombo = Math.max(bestCombo, combo);
    const p = holeCenter(m.row, m.col);
    for (let k = 0; k < 10; k++) {
        const a = Math.random() * Math.PI * 2;
        sparks.push({ x: p.x, y: p.y - holeR * 0.4, vx: Math.cos(a) * (60 + Math.random() * 140),
                      vy: Math.sin(a) * (60 + Math.random() * 140) - 80, life: 0.4 + Math.random() * 0.3, max: 0.7 });
    }
    return true;
}

// ---- update ----
function update(dt) {
    time += dt;
    for (const c of clouds) { c.x += c.sp * dt; if (c.x > 1.2) c.x = -0.2; }
    for (const s of sparks) {
        s.x += s.vx * dt; s.y += s.vy * dt; s.vy += 500 * dt; s.life -= dt;
    }
    sparks = sparks.filter(s => s.life > 0);

    mallet.swing = Math.max(0, mallet.swing - dt * 5);
    mallet.x += (mallet.targetX - mallet.x) * Math.min(1, dt * 18);
    mallet.y += (mallet.targetY - mallet.y) * Math.min(1, dt * 18);

    if (over) {
        overT += dt;
        if (overT > 3) resetRound();
        return;
    }

    timeLeft -= dt;
    if (timeLeft <= 0) { over = true; return; }

    // spawn moles
    spawnT -= dt;
    if (spawnT <= 0) {
        const difficulty = 1 - timeLeft / roundTime;      // 0..1 over the round
        spawnT = 0.9 - difficulty * 0.45 + Math.random() * 0.3;
        const hidden = moles.map((m, i) => (m.state === 0 ? i : -1)).filter(i => i >= 0);
        if (hidden.length) {
            const i = hidden[Math.floor(Math.random() * hidden.length)];
            moles[i].state = 1;
            moles[i].t = 0;
            moles[i].upTime = 1.5 - difficulty * 0.7 + Math.random() * 0.4;
        }
    }

    // mole state machines
    for (const m of moles) {
        m.t += dt;
        if (m.state === 1 && m.t > 0.18) { m.state = 2; m.t = 0; }
        else if (m.state === 2 && m.t > m.upTime) { m.state = 4; m.t = 0; combo = 0; }
        else if (m.state === 4 && m.t > 0.22) { m.state = 0; m.t = 0; }
        else if (m.state === 3 && m.t > 0.35) { m.state = 0; m.t = 0; }
    }

    // auto-play: whack the most "urgent" up mole
    if (autoMode) {
        autoCd -= dt;
        if (autoCd <= 0) {
            let bestI = -1, bestUrg = -1;
            for (let i = 0; i < moles.length; i++) {
                const m = moles[i];
                if (m.state === 2) {
                    const urg = m.t / m.upTime; // closer to hiding = more urgent
                    if (urg > bestUrg) { bestUrg = urg; bestI = i; }
                }
            }
            if (bestI >= 0) {
                const m = moles[bestI];
                const p = holeCenter(m.row, m.col);
                mallet.targetX = p.x;
                mallet.targetY = p.y - holeR * 0.2;
                mallet.swing = 1;
                whack(bestI);
                autoCd = 0.22; // mallet cooldown between swings
            }
        }
    }
}

// ---- drawing ----
function layout() {
    const w = canvas.width, h = canvas.height;
    const fieldW = w * 0.82;
    holeR = Math.min(fieldW / 7.2, (h - 190) / 5.4);
    colGap = holeR * 0.28;
    rowGap = holeR * 0.5;
    const totalW = holeR * 6 + colGap * 2;
    const totalH = holeR * 1.95 + rowGap * 2;
    fx = Math.floor((w - totalW) / 2);
    fy = Math.floor((h - totalH) / 2) + 30;
}

function drawMole(m) {
    if (m.state === 0) return;
    const p = holeCenter(m.row, m.col);
    let lift = 0;
    if (m.state === 1) lift = (m.t / 0.18);
    else if (m.state === 2) lift = 1 + Math.sin(time * 6 + m.jitter) * 0.03;
    else if (m.state === 4) lift = Math.max(0, 1 - m.t / 0.22);
    else if (m.state === 3) lift = Math.max(0, 1 - m.t / 0.35) * 0.7;

    const r = holeR * 0.72;
    const y = p.y + holeR * 0.55 - lift * (holeR * 1.15);
    ctx.save();
    // clip below hole rim so mole emerges from the ground
    ctx.beginPath();
    ctx.rect(p.x - r * 1.4, p.y - holeR * 2.2, r * 2.8, holeR * 2.75);
    ctx.clip();

    // body
    ctx.fillStyle = PAL.mole;
    ctx.beginPath();
    ctx.ellipse(p.x, y, r * 0.85, r, 0, 0, Math.PI * 2);
    ctx.fill();
    // belly
    ctx.fillStyle = PAL.moleBelly;
    ctx.beginPath();
    ctx.ellipse(p.x, y + r * 0.3, r * 0.55, r * 0.6, 0, 0, Math.PI * 2);
    ctx.fill();
    // ears
    ctx.fillStyle = PAL.mole;
    ctx.beginPath();
    ctx.arc(p.x - r * 0.55, y - r * 0.75, r * 0.22, 0, Math.PI * 2);
    ctx.arc(p.x + r * 0.55, y - r * 0.75, r * 0.22, 0, Math.PI * 2);
    ctx.fill();
    // face
    if (m.state === 3) {
        // X eyes (whacked)
        ctx.strokeStyle = '#3a2a1a';
        ctx.lineWidth = 2.5;
        for (const sx of [-1, 1]) {
            const ex = p.x + sx * r * 0.3, ey = y - r * 0.25;
            ctx.beginPath();
            ctx.moveTo(ex - 4, ey - 4); ctx.lineTo(ex + 4, ey + 4);
            ctx.moveTo(ex + 4, ey - 4); ctx.lineTo(ex - 4, ey + 4);
            ctx.stroke();
        }
    } else {
        ctx.fillStyle = '#241608';
        ctx.beginPath();
        ctx.arc(p.x - r * 0.3, y - r * 0.25, r * 0.09, 0, Math.PI * 2);
        ctx.arc(p.x + r * 0.3, y - r * 0.25, r * 0.09, 0, Math.PI * 2);
        ctx.fill();
    }
    // nose + whiskers
    ctx.fillStyle = PAL.nose;
    ctx.beginPath();
    ctx.ellipse(p.x, y + r * 0.02, r * 0.16, r * 0.12, 0, 0, Math.PI * 2);
    ctx.fill();
    ctx.strokeStyle = 'rgba(36,22,8,0.5)';
    ctx.lineWidth = 1;
    for (const sx of [-1, 1]) {
        ctx.beginPath();
        ctx.moveTo(p.x + sx * r * 0.2, y + r * 0.05);
        ctx.lineTo(p.x + sx * r * 0.75, y - r * 0.02);
        ctx.moveTo(p.x + sx * r * 0.2, y + r * 0.12);
        ctx.lineTo(p.x + sx * r * 0.75, y + r * 0.16);
        ctx.stroke();
    }
    ctx.restore();
}

function drawMallet() {
    if (mallet.x === 0 && mallet.y === 0) return;
    const ang = -0.9 + mallet.swing * 1.5;
    ctx.save();
    ctx.translate(mallet.x, mallet.y);
    ctx.rotate(ang);
    // handle
    ctx.fillStyle = PAL.mallet;
    ctx.fillRect(-4, 0, 8, holeR * 1.5);
    // head
    ctx.fillStyle = PAL.malletHead;
    ctx.beginPath();
    ctx.roundRect(-holeR * 0.5, -holeR * 0.32, holeR, holeR * 0.62, 8);
    ctx.fill();
    ctx.fillStyle = 'rgba(255,255,255,0.25)';
    ctx.beginPath();
    ctx.roundRect(-holeR * 0.5 + 4, -holeR * 0.32 + 3, holeR - 8, holeR * 0.14, 6);
    ctx.fill();
    ctx.restore();
}

function draw() {
    const w = canvas.width, h = canvas.height;
    layout();

    // sky
    const sky = ctx.createLinearGradient(0, 0, 0, h);
    sky.addColorStop(0, PAL.sky1);
    sky.addColorStop(0.55, PAL.sky2);
    sky.addColorStop(0.56, PAL.grass1);
    sky.addColorStop(1, PAL.grass2);
    ctx.fillStyle = sky;
    ctx.fillRect(0, 0, w, h);

    // clouds
    ctx.fillStyle = 'rgba(255,255,255,0.85)';
    for (const c of clouds) {
        const cx2 = c.x * w, cy2 = c.y * h;
        ctx.beginPath();
        ctx.arc(cx2, cy2, c.r, 0, Math.PI * 2);
        ctx.arc(cx2 + c.r * 0.9, cy2 + c.r * 0.2, c.r * 0.75, 0, Math.PI * 2);
        ctx.arc(cx2 - c.r * 0.9, cy2 + c.r * 0.25, c.r * 0.65, 0, Math.PI * 2);
        ctx.fill();
    }

    // dirt mounds + holes
    for (let i = 0; i < HOLES; i++) {
        const m = moles[i];
        const p = holeCenter(m.row, m.col);
        // mound
        ctx.fillStyle = PAL.dirt;
        ctx.beginPath();
        ctx.ellipse(p.x, p.y + holeR * 0.5, holeR * 1.15, holeR * 0.55, 0, 0, Math.PI * 2);
        ctx.fill();
        // hole
        ctx.fillStyle = PAL.hole;
        ctx.beginPath();
        ctx.ellipse(p.x, p.y + holeR * 0.5, holeR * 0.85, holeR * 0.36, 0, 0, Math.PI * 2);
        ctx.fill();
        ctx.fillStyle = PAL.dirtDark;
        ctx.beginPath();
        ctx.ellipse(p.x, p.y + holeR * 0.42, holeR * 0.85, holeR * 0.2, 0, Math.PI, Math.PI * 2);
        ctx.fill();
    }

    // moles (back rows first)
    for (let row = 0; row < 3; row++) {
        for (let col = 0; col < 3; col++) {
            drawMole(moles[row * 3 + col]);
        }
    }

    drawMallet();

    // sparks
    for (const s of sparks) {
        ctx.globalAlpha = Math.max(0, s.life / s.max);
        ctx.fillStyle = PAL.spark;
        ctx.fillRect(s.x - 2, s.y - 2, 4, 4);
    }
    ctx.globalAlpha = 1;

    // HUD
    overlayCtx.clearRect(0, 0, overlay.width, overlay.height);
    overlayCtx.font = 'bold 26px sans-serif';
    overlayCtx.textAlign = 'left';
    overlayCtx.fillStyle = PAL.text;
    overlayCtx.fillText('SCORE ' + score, 20, 38);
    overlayCtx.font = '15px sans-serif';
    overlayCtx.fillStyle = PAL.textLight;
    overlayCtx.fillText('COMBO x' + combo + '   BEST x' + bestCombo, 20, 62);
    overlayCtx.textAlign = 'right';
    overlayCtx.font = 'bold 26px sans-serif';
    overlayCtx.fillStyle = timeLeft < 10 ? '#c0392b' : PAL.text;
    overlayCtx.fillText(Math.ceil(Math.max(0, timeLeft)) + 's', w - 20, 38);
    overlayCtx.font = '14px sans-serif';
    overlayCtx.fillStyle = autoMode ? '#2e7d32' : PAL.textLight;
    overlayCtx.textAlign = 'center';
    overlayCtx.fillText(autoMode ? 'AUTO-WHACK DEMO — click a mole to play'
                                 : 'click moles · SPACE quick-whack · T auto · R new round', w / 2, h - 16);

    if (over) {
        overlayCtx.fillStyle = 'rgba(255,255,255,0.75)';
        overlayCtx.beginPath();
        overlayCtx.roundRect(w / 2 - 190, h / 2 - 70, 380, 130, 14);
        overlayCtx.fill();
        overlayCtx.fillStyle = PAL.text;
        overlayCtx.font = 'bold 34px sans-serif';
        overlayCtx.fillText("TIME'S UP!", w / 2, h / 2 - 20);
        overlayCtx.font = '18px sans-serif';
        overlayCtx.fillText('score ' + score + ' · best combo x' + bestCombo, w / 2, h / 2 + 14);
        overlayCtx.font = '14px sans-serif';
        overlayCtx.fillStyle = PAL.textLight;
        overlayCtx.fillText('new round soon… (or R)', w / 2, h / 2 + 40);
    }
}

// ---- input ----
canvas.addEventListener('mousedown', (e) => {
    if (over) { resetRound(); return; }
    autoMode = false;
    const c = Math.floor((e.clientX - fx) / (holeR * 2 + colGap));
    const r = Math.floor((e.clientY - fy) / (holeR * 1.3 + rowGap));
    if (r < 0 || r > 2 || c < 0 || c > 2) return;
    // nearest hole within reach
    let bestI = -1, bestD = 1e9;
    for (let i = 0; i < HOLES; i++) {
        const p = holeCenter(Math.floor(i / 3), i % 3);
        const d = Math.hypot(e.clientX - p.x, e.clientY - p.y);
        if (d < holeR * 1.2 && d < bestD) { bestD = d; bestI = i; }
    }
    mallet.targetX = e.clientX; mallet.targetY = e.clientY - holeR * 0.3;
    mallet.swing = 1;
    if (bestI >= 0) whack(bestI);
    else { combo = 0; }
});
canvas.addEventListener('keydown', (e) => {
    if (e.key === ' ') {
        // quick-whack the most urgent mole
        let bestI = -1, bestUrg = -1;
        for (let i = 0; i < moles.length; i++) {
            const m = moles[i];
            if (m.state === 2 && m.t / m.upTime > bestUrg) { bestUrg = m.t / m.upTime; bestI = i; }
        }
        if (bestI >= 0) {
            const p = holeCenter(moles[bestI].row, moles[bestI].col);
            mallet.targetX = p.x; mallet.targetY = p.y - holeR * 0.2;
            mallet.swing = 1;
            whack(bestI);
        }
        autoMode = false;
    } else if (e.key === 't') autoMode = !autoMode;
    else if (e.key === 'r') resetRound();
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

for (let i = 0; i < 4; i++) {
    clouds.push({ x: Math.random(), y: 0.06 + Math.random() * 0.22, r: 18 + Math.random() * 26, sp: 0.008 + Math.random() * 0.02 });
}
resetRound();
requestAnimationFrame(frame);