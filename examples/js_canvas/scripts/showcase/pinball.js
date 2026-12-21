// PINBALL — table physics with bumpers, slingshots and flippers
// Controls: LEFT/RIGHT arrows (or Z / /) flip flippers, SPACE launch plunger,
//           T toggles auto-flip demo, R new ball.
// Self-demonstrating: in auto mode the machine flips whenever a ball approaches,
// draining and relaunching forever.

console.log('pinball — Neon Table');

postprocess.addEffect('bloom', { threshold: 0.7, intensity: 0.7, blurPasses: 2 });

// ---- palette ----
const PAL = {
    bg: '#0a0a14', table: '#12122a', rail: '#3a3a6e', lane: '#1a1a38',
    ball: '#d8dee9', ballHi: '#ffffff',
    bumper: '#ff2d78', bumperLit: '#ffd166', sling: '#00e5ff',
    flipper: '#ffb703', flipperHot: '#ffe08a',
    text: '#e8ecf4', dim: 'rgba(232,236,244,0.55)', glow: '#7b5cff'
};

// ---- table geometry (logical coords, scaled to canvas each frame) ----
const TW = 400, TH = 640;      // logical table size
let scale = 1, ox = 0, oy = 0; // transform logical -> screen

const BALL_R = 9;
const GRAV = 620;

let ball, balls = 3, score = 0, highScore = 0;
let bumpers = [], slings = [], flippers = [], walls = [];
let autoMode = true;
let launchT = 0, plunger = 1;   // plunger charge 0..1
let drainT = 0;
let lights = [];                 // bumper flash timers
let sparks = [];
let time = 0;

function toScreen(x, y) { return { x: ox + x * scale, y: oy + y * scale }; }

function buildTable() {
    // bumpers (top area)
    bumpers = [
        { x: 130, y: 150, r: 26, hit: 0 },
        { x: 270, y: 150, r: 26, hit: 0 },
        { x: 200, y: 235, r: 26, hit: 0 }
    ];
    // slingshots (above flippers)
    slings = [
        { x1: 92, y1: 430, x2: 150, y2: 500, hit: 0 },
        { x1: 308, y1: 430, x2: 250, y2: 500, hit: 0 }
    ];
    // flippers (pivots spaced so the tips leave a drainable gap)
    flippers = [
        { px: 128, py: 540, len: 66, rest: 0.52, active: -0.62, ang: 0.52, av: 0, side: 1, pressed: false },
        { px: 272, py: 540, len: 66, rest: Math.PI - 0.52, active: Math.PI + 0.62, ang: Math.PI - 0.52, av: 0, side: -1, pressed: false }
    ];
}

function newBall(launched) {
    ball = { x: 372, y: 560, vx: 0, vy: 0, live: true };
    plunger = 1;
    launchT = 0;
    if (launched) launchBall();
}

function launchBall() {
    // plunger fires the ball up the right lane
    ball.vy = -(760 + plunger * 260);
    ball.vx = (Math.random() - 0.5) * 20;
    plunger = 0;
}

function reset(full) {
    if (full) { score = 0; balls = 3; }
    buildTable();
    newBall(false);
    sparks = [];
}

// ---- physics helpers ----
function collideCircle(bx, by, br, e) {
    // returns true on hit; reflects ball velocity
    const dx = ball.x - bx, dy = ball.y - by;
    const d = Math.hypot(dx, dy);
    if (d < br + BALL_R && d > 0.0001) {
        const nx = dx / d, ny = dy / d;
        // push out
        ball.x = bx + nx * (br + BALL_R + 0.5);
        ball.y = by + ny * (br + BALL_R + 0.5);
        const dot = ball.vx * nx + ball.vy * ny;
        if (dot < 0) {
            ball.vx -= (1 + e) * dot * nx;
            ball.vy -= (1 + e) * dot * ny;
        }
        return true;
    }
    return false;
}

function collideSegment(x1, y1, x2, y2, e, kick) {
    // closest point on segment
    const dx = x2 - x1, dy = y2 - y1;
    const len2 = dx * dx + dy * dy;
    let t = ((ball.x - x1) * dx + (ball.y - y1) * dy) / len2;
    t = Math.max(0, Math.min(1, t));
    const px = x1 + dx * t, py = y1 + dy * t;
    const ddx = ball.x - px, ddy = ball.y - py;
    const d = Math.hypot(ddx, ddy);
    if (d < BALL_R + 4 && d > 0.0001) {
        const nx = ddx / d, ny = ddy / d;
        ball.x = px + nx * (BALL_R + 4.5);
        ball.y = py + ny * (BALL_R + 4.5);
        const dot = ball.vx * nx + ball.vy * ny;
        if (dot < 0) {
            ball.vx -= (1 + e) * dot * nx;
            ball.vy -= (1 + e) * dot * ny;
        }
        if (kick) {
            ball.vx += nx * kick;
            ball.vy += ny * kick;
        }
        return true;
    }
    return false;
}

function addSparks(x, y, color, n) {
    for (let i = 0; i < n; i++) {
        const a = Math.random() * Math.PI * 2, s = 40 + Math.random() * 160;
        sparks.push({ x, y, vx: Math.cos(a) * s, vy: Math.sin(a) * s, life: 0.3 + Math.random() * 0.3, max: 0.6, color });
    }
}

// ---- update ----
function update(dt) {
    time += dt;
    for (const b of bumpers) b.hit = Math.max(0, b.hit - dt * 3);
    for (const s of slings) s.hit = Math.max(0, s.hit - dt * 3);
    for (const p of sparks) {
        p.x += p.vx * dt; p.y += p.vy * dt; p.vy += 400 * dt; p.life -= dt;
    }
    sparks = sparks.filter(p => p.life > 0);

    // flippers animate
    for (const f of flippers) {
        const target = f.pressed ? f.active : f.rest;
        const prevAng = f.ang;
        f.ang += (target - f.ang) * Math.min(1, dt * 26);
        f.av = (f.ang - prevAng) / Math.max(dt, 0.0001);
    }

    // plunger charge while ball waiting in lane
    if (ball && !ball.launched_flag && ball.vy === 0 && ball.y > 500) {
        plunger = Math.min(1, plunger + dt * 1.4);
        if (autoMode) {
            launchT += dt;
            if (launchT > 1.2) { ball.launched_flag = true; launchBall(); }
        }
    }

    if (!ball || !ball.live) {
        drainT += dt;
        if (drainT > 1.6) {
            drainT = 0;
            if (balls > 0) newBall(false);
            else reset(true);
        }
        return;
    }

    // substeps for stability
    const steps = 3;
    const h = dt / steps;
    for (let s = 0; s < steps; s++) {
        ball.vy += GRAV * h;
        ball.x += ball.vx * h;
        ball.y += ball.vy * h;

        // table walls (logical box) with launch lane divider
        if (ball.x < BALL_R + 8) { ball.x = BALL_R + 8; ball.vx = Math.abs(ball.vx) * 0.6; }
        if (ball.x > TW - BALL_R - 8) { ball.x = TW - BALL_R - 8; ball.vx = -Math.abs(ball.vx) * 0.6; }
        if (ball.y < BALL_R + 8) { ball.y = BALL_R + 8; ball.vy = Math.abs(ball.vy) * 0.6; }

        // lane divider wall (x=348, y 200..545) keeps the ball in the lane
        if (ball.y > 200) collideSegment(348, 200, 348, 545, 0.4, 0);
        // top-of-lane deflector: sends the rising ball left into the playfield
        collideSegment(352, 175, 394, 95, 0.55, 0);

        // bumpers
        for (const b of bumpers) {
            if (collideCircle(b.x, b.y, b.r, 1.05)) {
                b.hit = 1;
                score += 100;
                addSparks(b.x, b.y, PAL.bumperLit, 8);
            }
        }
        // slingshots
        for (const sl of slings) {
            if (collideSegment(sl.x1, sl.y1, sl.x2, sl.y2, 0.9, 240)) {
                sl.hit = 1;
                score += 25;
                addSparks(ball.x, ball.y, PAL.sling, 6);
            }
        }
        // outer slingshot backs (keep ball in play above flippers)
        collideSegment(60, 380, 92, 430, 0.5, 0);
        collideSegment(340, 380, 308, 430, 0.5, 0);

        // flippers (segments that rotate)
        for (const f of flippers) {
            const tipX = f.px + Math.cos(f.ang) * f.len;
            const tipY = f.py + Math.sin(f.ang) * f.len;
            if (collideSegment(f.px, f.py, tipX, tipY, 0.35, 0)) {
                // add flipper swing impulse
                if (Math.abs(f.av) > 2) {
                    const push = Math.min(420, Math.abs(f.av) * 55);
                    // impulse perpendicular-ish upward
                    ball.vy -= push * (f.pressed ? 1 : 0.4);
                    ball.vx += (f.side === 1 ? 1 : -1) * push * 0.35;
                    addSparks(ball.x, ball.y, PAL.flipper, 5);
                    score += 5;
                }
            }
        }

        // outlanes / drain
        if (ball.y > TH + 20) {
            ball.live = false;
            balls--;
            highScore = Math.max(highScore, score);
            addSparks(ball.x, TH - 10, PAL.bumper, 16);
        }
    }

    // speed cap
    const sp = Math.hypot(ball.vx, ball.vy);
    const MAXSP = 900;
    if (sp > MAXSP) { ball.vx *= MAXSP / sp; ball.vy *= MAXSP / sp; }
}

// auto-flip: press flipper when a ball falls near it
function autoPlay() {
    if (!autoMode || !ball || !ball.live) return;
    for (const f of flippers) {
        const near = Math.abs(ball.x - f.px) < 110 && ball.y > f.py - 90 && ball.y < f.py + 30 && ball.vy > 0;
        f.pressed = near;
    }
}

// ---- drawing ----
function layout() {
    const w = canvas.width, h = canvas.height;
    scale = Math.min((w - 40) / TW, (h - 40) / TH);
    ox = (w - TW * scale) / 2;
    oy = (h - TH * scale) / 2;
}

function draw() {
    const w = canvas.width, h = canvas.height;
    layout();
    ctx.fillStyle = PAL.bg;
    ctx.fillRect(0, 0, w, h);

    ctx.save();
    ctx.translate(ox, oy);
    ctx.scale(scale, scale);

    // table felt
    const g = ctx.createLinearGradient(0, 0, 0, TH);
    g.addColorStop(0, '#181838');
    g.addColorStop(1, PAL.table);
    ctx.fillStyle = g;
    ctx.beginPath();
    ctx.roundRect(0, 0, TW, TH, 24);
    ctx.fill();

    // rails
    ctx.strokeStyle = PAL.rail;
    ctx.lineWidth = 8;
    ctx.beginPath();
    ctx.roundRect(4, 4, TW - 8, TH - 8, 22);
    ctx.stroke();

    // launch lane
    ctx.fillStyle = PAL.lane;
    ctx.fillRect(352, 190, 40, 380);
    ctx.strokeStyle = PAL.rail;
    ctx.lineWidth = 3;
    ctx.beginPath();
    ctx.moveTo(348, 200); ctx.lineTo(348, 545);
    ctx.stroke();

    // plunger
    const py = 560 + plunger * 30;
    ctx.fillStyle = '#8888aa';
    ctx.fillRect(362, py, 20, TH - py - 6);
    ctx.fillStyle = PAL.bumper;
    ctx.beginPath();
    ctx.roundRect(358, py - 8, 28, 10, 3);
    ctx.fill();

    // decorative arcs
    ctx.strokeStyle = 'rgba(123,92,255,0.35)';
    ctx.lineWidth = 2;
    for (let i = 0; i < 3; i++) {
        ctx.beginPath();
        ctx.arc(200, 120, 60 + i * 22, Math.PI * 1.15, Math.PI * 1.85);
        ctx.stroke();
    }

    // bumpers
    for (const b of bumpers) {
        ctx.save();
        if (b.hit > 0) {
            ctx.shadowColor = PAL.bumperLit;
            ctx.shadowBlur = 30 * b.hit;
        }
        ctx.fillStyle = b.hit > 0.4 ? PAL.bumperLit : PAL.bumper;
        ctx.beginPath();
        ctx.arc(b.x, b.y, b.r, 0, Math.PI * 2);
        ctx.fill();
        ctx.restore();
        ctx.fillStyle = 'rgba(255,255,255,0.85)';
        ctx.beginPath();
        ctx.arc(b.x, b.y, b.r * 0.45, 0, Math.PI * 2);
        ctx.fill();
        ctx.fillStyle = PAL.bumper;
        ctx.font = 'bold 13px sans-serif';
        ctx.textAlign = 'center';
        ctx.fillText('100', b.x, b.y + 4);
    }

    // slingshots
    for (const s of slings) {
        ctx.save();
        if (s.hit > 0) {
            ctx.shadowColor = PAL.sling;
            ctx.shadowBlur = 24 * s.hit;
        }
        ctx.strokeStyle = s.hit > 0.4 ? '#aef7ff' : PAL.sling;
        ctx.lineWidth = 7;
        ctx.lineCap = 'round';
        ctx.beginPath();
        ctx.moveTo(s.x1, s.y1);
        ctx.lineTo(s.x2, s.y2);
        ctx.stroke();
        ctx.restore();
    }

    // flipper guides (inlane walls)
    ctx.strokeStyle = PAL.rail;
    ctx.lineWidth = 6;
    ctx.lineCap = 'round';
    ctx.beginPath();
    ctx.moveTo(60, 380); ctx.lineTo(92, 430);
    ctx.moveTo(128, 560); ctx.lineTo(128, 585);
    ctx.moveTo(340, 380); ctx.lineTo(308, 430);
    ctx.moveTo(272, 560); ctx.lineTo(272, 585);
    ctx.stroke();

    // flippers
    for (const f of flippers) {
        const tipX = f.px + Math.cos(f.ang) * f.len;
        const tipY = f.py + Math.sin(f.ang) * f.len;
        ctx.save();
        if (f.pressed) {
            ctx.shadowColor = PAL.flipperHot;
            ctx.shadowBlur = 18;
        }
        ctx.strokeStyle = f.pressed ? PAL.flipperHot : PAL.flipper;
        ctx.lineWidth = 16;
        ctx.lineCap = 'round';
        ctx.beginPath();
        ctx.moveTo(f.px, f.py);
        ctx.lineTo(tipX, tipY);
        ctx.stroke();
        ctx.restore();
        // pivot
        ctx.fillStyle = '#2a2a4a';
        ctx.beginPath();
        ctx.arc(f.px, f.py, 9, 0, Math.PI * 2);
        ctx.fill();
    }

    // ball
    if (ball && ball.live) {
        ctx.save();
        ctx.shadowColor = '#aaccff';
        ctx.shadowBlur = 14;
        const bg2 = ctx.createRadialGradient(ball.x - 3, ball.y - 3, 2, ball.x, ball.y, BALL_R);
        bg2.addColorStop(0, PAL.ballHi);
        bg2.addColorStop(1, '#8892a8');
        ctx.fillStyle = bg2;
        ctx.beginPath();
        ctx.arc(ball.x, ball.y, BALL_R, 0, Math.PI * 2);
        ctx.fill();
        ctx.restore();
    }

    // sparks
    for (const p of sparks) {
        ctx.globalAlpha = Math.max(0, p.life / p.max);
        ctx.fillStyle = p.color;
        ctx.fillRect(p.x - 2, p.y - 2, 4, 4);
    }
    ctx.globalAlpha = 1;

    ctx.restore();

    // HUD (crisp overlay)
    overlayCtx.clearRect(0, 0, overlay.width, overlay.height);
    overlayCtx.font = 'bold 24px monospace';
    overlayCtx.textAlign = 'left';
    overlayCtx.fillStyle = PAL.dim;
    overlayCtx.fillText('SCORE ' + score, 18, 34);
    overlayCtx.font = '14px monospace';
    overlayCtx.fillText('HIGH ' + highScore, 18, 56);
    overlayCtx.textAlign = 'right';
    overlayCtx.font = 'bold 18px monospace';
    overlayCtx.fillStyle = PAL.dim;
    overlayCtx.fillText('BALLS ' + Math.max(0, balls), overlay.width - 18, 34);
    overlayCtx.font = '13px monospace';
    overlayCtx.fillStyle = autoMode ? PAL.ai : PAL.dim;
    overlayCtx.textAlign = 'center';
    overlayCtx.fillText(autoMode ? 'AUTO-FLIP DEMO — press arrows to play'
                                 : 'arrows/Z// flip · SPACE launch · T auto · R new game', overlay.width / 2, overlay.height - 14);

    if (!ball || !ball.live) {
        overlayCtx.font = 'bold 34px monospace';
        overlayCtx.fillStyle = PAL.bumper;
        overlayCtx.textAlign = 'center';
        overlayCtx.fillText(balls > 0 ? 'BALL LOST' : 'GAME OVER', overlay.width / 2, overlay.height / 2);
        overlayCtx.font = '15px monospace';
        overlayCtx.fillStyle = PAL.dim;
        overlayCtx.fillText(balls > 0 ? (balls + ' left — next ball incoming') : ('final score ' + score + ' — new game soon'), overlay.width / 2, overlay.height / 2 + 28);
    }
}

// ---- input ----
canvas.addEventListener('keydown', (e) => {
    const k = e.key;
    if (k === 'ArrowLeft' || k === 'z') { flippers[0].pressed = true; autoMode = false; }
    else if (k === 'ArrowRight' || k === '/') { flippers[1].pressed = true; autoMode = false; }
    else if (k === ' ') {
        if (ball && ball.vy === 0 && ball.y > 500) { ball.launched_flag = true; launchBall(); }
        autoMode = false;
    }
    else if (k === 't') { autoMode = !autoMode; if (!autoMode) { flippers[0].pressed = false; flippers[1].pressed = false; } }
    else if (k === 'r') reset(true);
    e.preventDefault && e.preventDefault();
});
canvas.addEventListener('keyup', (e) => {
    const k = e.key;
    if (k === 'ArrowLeft' || k === 'z') flippers[0].pressed = false;
    else if (k === 'ArrowRight' || k === '/') flippers[1].pressed = false;
});
canvas.addEventListener('mousedown', () => {
    // click = flip both (casual control)
    if (ball && ball.vy === 0 && ball.y > 500) { ball.launched_flag = true; launchBall(); }
    flippers[0].pressed = true; flippers[1].pressed = true;
    autoMode = false;
    setTimeout(() => { flippers[0].pressed = false; flippers[1].pressed = false; }, 120);
});

// ---- main loop ----
let prev = performance.now() / 1000;
function frame() {
    const now = performance.now() / 1000;
    let dt = now - prev; prev = now;
    if (dt < 0) dt = 0;
    if (dt > 0.05) dt = 0.05;
    autoPlay();
    update(dt);
    draw();
    requestAnimationFrame(frame);
}

reset(true);
newBall(false);
requestAnimationFrame(frame);