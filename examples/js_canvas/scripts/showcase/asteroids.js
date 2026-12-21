// ASTEROIDS — vector-space shooter with autopilot demo
// Controls: LEFT/RIGHT (or A/D) rotate, UP/W thrust, SPACE fire, T toggle autopilot.
// Self-demonstrating: an autopilot flies the ship, shoots rocks and restarts rounds.

console.log('asteroids — Drift & Shatter');

postprocess.addEffect('bloom', { threshold: 0.6, intensity: 0.8, blurPasses: 3 });
postprocess.addEffect('vignette', { intensity: 0.35 });

// ---- palette ----
const PAL = {
    bg: '#05060e', ship: '#7CFFB2', thrust: '#ffb347', rock: '#9fb4ff',
    bullet: '#ffffff', star: '#8899cc', hud: '#7CFFB2', hudDim: 'rgba(124,255,178,0.5)'
};

// ---- state ----
let W = 900, H = 700;
let ship, bullets, rocks, particles, stars;
let score = 0, lives = 3, wave = 1;
let gameOver = false, respawnT = 0, waveT = 0;
let auto = true;
let fireT = 0;
let thrustOn = false, rotL = false, rotR = false;

function rnd(a, b) { return a + Math.random() * (b - a); }

function makeStars() {
    stars = [];
    for (let i = 0; i < 90; i++) {
        stars.push({ x: Math.random(), y: Math.random(), r: rnd(0.4, 1.6), tw: rnd(0, 6.28) });
    }
}

function makeShip() {
    return { x: W / 2, y: H / 2, vx: 0, vy: 0, a: -Math.PI / 2, r: 14, inv: 2 };
}

function spawnWave(n) {
    rocks = [];
    for (let i = 0; i < n; i++) {
        // spawn away from ship
        let x, y;
        do { x = rnd(0, W); y = rnd(0, H); }
        while (Math.hypot(x - W / 2, y - H / 2) < 220);
        rocks.push(makeRock(x, y, 3));
    }
}

function makeRock(x, y, size) {
    const a = rnd(0, Math.PI * 2);
    const sp = rnd(30, 70) / size;
    const verts = [];
    const nv = 9 + Math.floor(Math.random() * 4);
    for (let i = 0; i < nv; i++) verts.push(rnd(0.72, 1.15));
    return {
        x, y, vx: Math.cos(a) * sp, vy: Math.sin(a) * sp,
        size, r: size * 13, rot: rnd(0, 6.28), vrot: rnd(-0.8, 0.8), verts
    };
}

function burst(x, y, color, n, sp) {
    for (let i = 0; i < n; i++) {
        const a = rnd(0, Math.PI * 2), s = rnd(sp * 0.3, sp);
        particles.push({ x, y, vx: Math.cos(a) * s, vy: Math.sin(a) * s, life: rnd(0.3, 0.9), max: 0.9, color });
    }
}

function reset(full) {
    if (full) { score = 0; lives = 3; wave = 1; gameOver = false; }
    ship = makeShip();
    bullets = []; particles = [];
    spawnWave(3 + wave);
}

// ---- autopilot: fly toward safest heading, shoot nearby rocks ----
function autopilot(dt) {
    if (!ship || gameOver) return;
    // nearest rock
    let near = null, nd = 1e9;
    for (const r of rocks) {
        const d = Math.hypot(r.x - ship.x, r.y - ship.y) - r.r;
        if (d < nd) { nd = d; near = r; }
    }
    rotL = rotR = false; thrustOn = false;
    if (!near) { thrustOn = Math.random() < 0.01; return; }
    // desired heading: away from rock, or tangent to dodge
    const away = Math.atan2(ship.y - near.y, ship.x - near.x);
    const tangential = away + (Math.sin(performance.now() / 900) > 0 ? 1 : -1) * 0.9;
    const want = nd < 120 ? tangential : away;
    let da = want - ship.a;
    while (da > Math.PI) da -= Math.PI * 2;
    while (da < -Math.PI) da += Math.PI * 2;
    if (da > 0.06) rotR = true;
    else if (da < -0.06) rotL = true;
    if (nd < 200 && Math.abs(da) < 0.5) thrustOn = true;
    // fire when rock is roughly ahead and close
    if (nd < 320 && Math.abs(da) < 0.35 && fireT <= 0 && Math.random() < 0.5) {
        shoot();
    }
    // avoid screen edges
    if (ship.x < 80) rotR = true;
    if (ship.x > W - 80) rotL = true;
    if (ship.y < 80) rotR = true;
    if (ship.y > H - 80) rotL = true;
}

function shoot() {
    if (fireT > 0 || bullets.length > 5) return;
    fireT = 0.18;
    bullets.push({
        x: ship.x + Math.cos(ship.a) * ship.r,
        y: ship.y + Math.sin(ship.a) * ship.r,
        vx: Math.cos(ship.a) * 420 + ship.vx * 0.4,
        vy: Math.sin(ship.a) * 420 + ship.vy * 0.4,
        life: 1.1
    });
}

// ---- logic ----
function update(dt) {
    fireT -= dt;
    if (auto && !gameOver) autopilot(dt);

    if (gameOver) {
        waveT -= dt;
        if (waveT <= 0) reset(true);
        updateParticles(dt);
        return;
    }
    if (respawnT > 0) {
        respawnT -= dt;
        if (respawnT <= 0) ship = makeShip();
    } else if (ship) {
        // ship physics
        if (rotL) ship.a -= 4.2 * dt;
        if (rotR) ship.a += 4.2 * dt;
        if (thrustOn) {
            ship.vx += Math.cos(ship.a) * 260 * dt;
            ship.vy += Math.sin(ship.a) * 260 * dt;
            if (Math.random() < 0.6) {
                burst(ship.x - Math.cos(ship.a) * ship.r, ship.y - Math.sin(ship.a) * ship.r, PAL.thrust, 1, 60);
            }
        }
        ship.vx *= Math.pow(0.35, dt); ship.vy *= Math.pow(0.35, dt);
        ship.x += ship.vx * dt; ship.y += ship.vy * dt;
        ship.x = (ship.x + W) % W; ship.y = (ship.y + H) % H;
        ship.inv = Math.max(0, ship.inv - dt);

        // bullets
        for (const b of bullets) {
            b.x += b.vx * dt; b.y += b.vy * dt; b.life -= dt;
            b.x = (b.x + W) % W; b.y = (b.y + H) % H;
        }
        bullets = bullets.filter(b => b.life > 0);

        // rocks
        for (const r of rocks) {
            r.x += r.vx * dt; r.y += r.vy * dt; r.rot += r.vrot * dt;
            r.x = (r.x + W) % W; r.y = (r.y + H) % H;
        }

        // bullet vs rock
        for (const b of bullets) {
            for (const r of rocks) {
                if (r.dead) continue;
                if (Math.hypot(b.x - r.x, b.y - r.y) < r.r) {
                    r.dead = true; b.life = 0;
                    score += (4 - r.size) * 20;
                    burst(r.x, r.y, PAL.rock, 10 + r.size * 4, 140);
                    if (r.size > 1) {
                        rocks.push(makeRock(r.x, r.y, r.size - 1));
                        rocks.push(makeRock(r.x, r.y, r.size - 1));
                    }
                }
            }
        }
        rocks = rocks.filter(r => !r.dead);
        bullets = bullets.filter(b => b.life > 0);

        // ship vs rock (with wrap-aware distance)
        if (ship.inv <= 0) {
            for (const r of rocks) {
                const dx = Math.min(Math.abs(r.x - ship.x), W - Math.abs(r.x - ship.x));
                const dy = Math.min(Math.abs(r.y - ship.y), H - Math.abs(r.y - ship.y));
                if (Math.hypot(dx, dy) < r.r + ship.r * 0.6) {
                    lives--;
                    burst(ship.x, ship.y, PAL.ship, 26, 200);
                    ship = null;
                    if (lives <= 0) { gameOver = true; waveT = 3; }
                    else respawnT = 1.5;
                    break;
                }
            }
        }

        // wave cleared
        if (rocks.length === 0) {
            wave++;
            waveT -= dt;
            if (waveT <= 0) { spawnWave(3 + wave); waveT = 2; }
        } else {
            waveT = 2;
        }
    }
    updateParticles(dt);
}

function updateParticles(dt) {
    for (const p of particles) {
        p.x += p.vx * dt; p.y += p.vy * dt;
        p.vx *= Math.pow(0.2, dt); p.vy *= Math.pow(0.2, dt);
        p.life -= dt;
    }
    particles = particles.filter(p => p.life > 0);
}

// ---- drawing ----
let time = 0;
function draw(dt) {
    W = canvas.width; H = canvas.height;
    time += dt;
    ctx.fillStyle = PAL.bg;
    ctx.fillRect(0, 0, W, H);

    // stars
    for (const s of stars) {
        const a = 0.35 + 0.35 * Math.sin(time * 1.5 + s.tw);
        ctx.fillStyle = 'rgba(136,153,204,' + a.toFixed(2) + ')';
        ctx.fillRect(s.x * W, s.y * H, s.r, s.r);
    }

    // rocks
    ctx.lineWidth = 2;
    ctx.strokeStyle = PAL.rock;
    for (const r of rocks) {
        ctx.save();
        ctx.translate(r.x, r.y);
        ctx.rotate(r.rot);
        ctx.beginPath();
        for (let i = 0; i < r.verts.length; i++) {
            const a = (i / r.verts.length) * Math.PI * 2;
            const rr = r.r * r.verts[i];
            if (i === 0) ctx.moveTo(Math.cos(a) * rr, Math.sin(a) * rr);
            else ctx.lineTo(Math.cos(a) * rr, Math.sin(a) * rr);
        }
        ctx.closePath();
        ctx.stroke();
        ctx.restore();
    }

    // bullets
    ctx.fillStyle = PAL.bullet;
    for (const b of bullets) {
        ctx.beginPath();
        ctx.arc(b.x, b.y, 2.4, 0, Math.PI * 2);
        ctx.fill();
    }

    // particles
    for (const p of particles) {
        ctx.globalAlpha = Math.max(0, p.life / p.max);
        ctx.fillStyle = p.color;
        ctx.fillRect(p.x - 1.5, p.y - 1.5, 3, 3);
    }
    ctx.globalAlpha = 1;

    // ship (blink while invulnerable)
    if (ship && (ship.inv <= 0 || Math.floor(time * 10) % 2 === 0)) {
        ctx.save();
        ctx.translate(ship.x, ship.y);
        ctx.rotate(ship.a);
        ctx.strokeStyle = PAL.ship;
        ctx.lineWidth = 2;
        ctx.beginPath();
        ctx.moveTo(16, 0);
        ctx.lineTo(-10, 9);
        ctx.lineTo(-5, 0);
        ctx.lineTo(-10, -9);
        ctx.closePath();
        ctx.stroke();
        if (thrustOn) {
            ctx.strokeStyle = PAL.thrust;
            ctx.beginPath();
            ctx.moveTo(-7, 0);
            ctx.lineTo(-16 - Math.random() * 8, 0);
            ctx.stroke();
        }
        ctx.restore();
    }

    // HUD (crisp, on overlay)
    overlayCtx.clearRect(0, 0, overlay.width, overlay.height);
    overlayCtx.font = 'bold 20px monospace';
    overlayCtx.fillStyle = PAL.hud;
    overlayCtx.textAlign = 'left';
    overlayCtx.fillText('SCORE ' + score, 18, 32);
    overlayCtx.fillText('WAVE ' + wave, 18, 58);
    overlayCtx.textAlign = 'right';
    overlayCtx.fillText('LIVES ' + Math.max(0, lives), W - 18, 32);
    overlayCtx.font = '13px monospace';
    overlayCtx.fillStyle = PAL.hudDim;
    overlayCtx.textAlign = 'center';
    overlayCtx.fillText(auto ? 'AUTOPILOT — press any control key to fly'
                             : 'arrows/WASD fly · SPACE fire · T autopilot', W / 2, H - 16);
    if (gameOver) {
        overlayCtx.font = 'bold 44px monospace';
        overlayCtx.fillStyle = '#ff5c7a';
        overlayCtx.textAlign = 'center';
        overlayCtx.fillText('GAME OVER', W / 2, H / 2 - 10);
        overlayCtx.font = '18px monospace';
        overlayCtx.fillStyle = PAL.hud;
        overlayCtx.fillText('new run incoming…', W / 2, H / 2 + 24);
    }
}

// ---- input ----
canvas.addEventListener('keydown', (e) => {
    const k = e.key;
    if (k === 'ArrowLeft' || k === 'a') { rotL = true; auto = false; }
    else if (k === 'ArrowRight' || k === 'd') { rotR = true; auto = false; }
    else if (k === 'ArrowUp' || k === 'w') { thrustOn = true; auto = false; }
    else if (k === ' ') { shoot(); auto = false; }
    else if (k === 't') { auto = !auto; }
    e.preventDefault && e.preventDefault();
});
canvas.addEventListener('keyup', (e) => {
    const k = e.key;
    if (k === 'ArrowLeft' || k === 'a') rotL = false;
    else if (k === 'ArrowRight' || k === 'd') rotR = false;
    else if (k === 'ArrowUp' || k === 'w') thrustOn = false;
});

// ---- main loop ----
let prev = performance.now() / 1000;
function frame() {
    const now = performance.now() / 1000;
    let dt = now - prev; prev = now;
    if (dt < 0) dt = 0;
    if (dt > 0.05) dt = 0.05;
    W = canvas.width; H = canvas.height;
    update(dt);
    draw(dt);
    requestAnimationFrame(frame);
}

makeStars();
reset(true);
requestAnimationFrame(frame);