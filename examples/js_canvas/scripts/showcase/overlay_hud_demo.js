// Overlay HUD Demo — a fast arcade "runner" scene is pushed through the CRT +
// bloom post-processing chain, while the HUD (score, speed, radar, warnings)
// is drawn on the overlay canvas so it stays perfectly crisp and undistorted
// on top of the warped scene. The demo plays itself; keys and mouse are a
// bonus layer.
//
// Controls (optional):
//   SPACE      boost / brake (affects speed + scene hue)
//   LEFT/RIGHT steer the ship lane
//   1-3        switch HUD theme (cyan / amber / magenta)
//   P          toggle post-processing on the scene layer
//   H          hide / show the HUD

const TAU = Math.PI * 2;

// ------------------------------------------------------------------ state ---

let time = 0;
let lastMs = performance.now() / 1000;
let speed = 1;            // 0.4 .. 2.2
let targetSpeed = 1;
let lane = 1;             // 0..2 steering lane
let laneF = 1;
let theme = 0;
let showHud = true;
let fxOn = true;
let score = 0;
let gates = [];           // obstacles scrolling toward the player
let sparks = [];
let shake = 0;

const THEMES = [
    { name: 'CYAN', hud: '#35e6ff', accent: '#ff2e88', dim: 'rgba(53,230,255,0.35)' },
    { name: 'AMBER', hud: '#ffc23c', accent: '#ff5e3a', dim: 'rgba(255,194,60,0.35)' },
    { name: 'MAGENTA', hud: '#ff5ec4', accent: '#3cff9d', dim: 'rgba(255,94,196,0.35)' },
];

// Post-processing starts ON so the crisp-vs-warped contrast shows immediately.
postprocess.addEffect('crt', {
    scanlineIntensity: 0.3, curvature: 0.035, chromaticAberration: 0.0025,
    vignetteIntensity: 0.2, flickerIntensity: 0.015, noiseIntensity: 0.04,
});
postprocess.addEffect('bloom', { threshold: 0.6, intensity: 1.1, blurPasses: 3 });

function spawnGate() {
    const lanes = 3;
    const openLane = Math.floor(Math.random() * lanes);
    gates.push({ z: 1, openLane: openLane, hue: Math.random() });
}
for (let i = 0; i < 5; i++) {
    gates.push({ z: i * 0.22, openLane: Math.floor(Math.random() * 3), hue: Math.random() });
}

// ------------------------------------------------------------------ scene ---

function drawScene(w, h) {
    const th = THEMES[theme];
    const horizon = h * 0.42;

    // Sky.
    const sky = ctx.createLinearGradient(0, 0, 0, horizon);
    sky.addColorStop(0, '#05030f');
    sky.addColorStop(1, '#1b0b33');
    ctx.fillStyle = sky;
    ctx.fillRect(0, 0, w, horizon + 2);

    // Distant sun + mountains.
    const sunX = w * 0.5 + Math.sin(time * 0.2) * w * 0.1;
    const sg = ctx.createRadialGradient(sunX, horizon - 30, 4, sunX, horizon - 30, 90);
    sg.addColorStop(0, 'rgba(255,120,60,0.95)');
    sg.addColorStop(1, 'rgba(255,60,120,0)');
    ctx.fillStyle = sg;
    ctx.fillRect(sunX - 100, horizon - 130, 200, 140);
    ctx.fillStyle = '#120826';
    ctx.beginPath();
    ctx.moveTo(0, horizon);
    for (let x = 0; x <= w; x += 40) {
        ctx.lineTo(x, horizon - 20 - 26 * Math.abs(Math.sin(x * 0.013 + 2)));
    }
    ctx.lineTo(w, horizon);
    ctx.closePath();
    ctx.fill();

    // Ground.
    const gg = ctx.createLinearGradient(0, horizon, 0, h);
    gg.addColorStop(0, '#160a2e');
    gg.addColorStop(1, '#0a0518');
    ctx.fillStyle = gg;
    ctx.fillRect(0, horizon, w, h - horizon);

    // Road with perspective lines.
    const roadW = w * 0.62;
    const cx = w * 0.5;
    ctx.fillStyle = '#0d0620';
    ctx.beginPath();
    ctx.moveTo(cx - roadW * 0.5 * 0.12, horizon);
    ctx.lineTo(cx + roadW * 0.5 * 0.12, horizon);
    ctx.lineTo(cx + roadW * 0.5, h);
    ctx.lineTo(cx - roadW * 0.5, h);
    ctx.closePath();
    ctx.fill();

    ctx.strokeStyle = th.dim;
    ctx.lineWidth = 2;
    for (let i = 0; i <= 6; i++) {
        const fx = i / 6;
        ctx.beginPath();
        ctx.moveTo(cx + (fx - 0.5) * roadW * 0.12, horizon);
        ctx.lineTo(cx + (fx - 0.5) * roadW, h);
        ctx.stroke();
    }
    // Scrolling rungs.
    for (let i = 0; i < 14; i++) {
        const z = ((i / 14) + (time * speed * 0.35) % (1 / 14)) % 1;
        const y = horizon + (h - horizon) * z * z;
        const spread = 0.12 + 0.88 * z * z;
        ctx.globalAlpha = 0.25 + 0.5 * z;
        ctx.beginPath();
        ctx.moveTo(cx - roadW * 0.5 * spread, y);
        ctx.lineTo(cx + roadW * 0.5 * spread, y);
        ctx.stroke();
    }
    ctx.globalAlpha = 1;

    // Gates: three pillars, one lane open.
    for (const g of gates) {
        const z = g.z;
        if (z <= 0.02) continue;
        const y = horizon + (h - horizon) * (1 - z) * (1 - z);
        const spread = 0.12 + 0.88 * (1 - z) * (1 - z);
        const laneW = (roadW * spread) / 3;
        for (let l = 0; l < 3; l++) {
            if (l === g.openLane) continue;
            const lx = cx - roadW * spread * 0.5 + laneW * (l + 0.5);
            const gw = laneW * 0.7;
            const gh = 26 + 90 * (1 - z);
            ctx.fillStyle = g.hue > 0.5 ? 'rgba(255,60,90,0.9)' : 'rgba(255,140,40,0.9)';
            ctx.fillRect(lx - gw / 2, y - gh, gw, gh);
            ctx.fillStyle = 'rgba(255,255,255,0.85)';
            ctx.fillRect(lx - gw / 2, y - gh, gw, 3 + 4 * (1 - z));
        }
    }

    // Player ship (screen shake on boost change).
    const px = cx + (laneF - 1) * roadW * 0.3;
    const py = h * 0.86 + Math.sin(time * 9) * 2 + (Math.random() - 0.5) * shake;
    ctx.save();
    ctx.translate(px, py);
    ctx.rotate((lane - laneF) * 0.25);
    ctx.fillStyle = th.hud;
    ctx.beginPath();
    ctx.moveTo(0, -22);
    ctx.lineTo(16, 14);
    ctx.lineTo(0, 6);
    ctx.lineTo(-16, 14);
    ctx.closePath();
    ctx.fill();
    // Engine glow.
    const eg = ctx.createRadialGradient(0, 16, 1, 0, 16, 20 + speed * 10);
    eg.addColorStop(0, 'rgba(120,220,255,0.9)');
    eg.addColorStop(1, 'rgba(120,220,255,0)');
    ctx.fillStyle = eg;
    ctx.beginPath();
    ctx.arc(0, 16, 20 + speed * 10, 0, TAU);
    ctx.fill();
    ctx.restore();

    // Sparks from near-misses.
    for (const s of sparks) {
        ctx.globalAlpha = Math.max(0, s.a);
        ctx.fillStyle = '#ffd23c';
        ctx.fillRect(s.x, s.y, 3, 3);
    }
    ctx.globalAlpha = 1;
}

// -------------------------------------------------------------------- hud ---

function drawHud(w, h) {
    const th = THEMES[theme];
    const o = overlayCtx;
    // NOTE: the overlay canvas is cleared automatically each frame — calling
    // clearRect here would wipe the whole composited frame instead.
    o.font = 'bold 13px monospace';

    // Score plate, top-left.
    o.fillStyle = 'rgba(0,0,0,0.55)';
    o.fillRect(14, 14, 210, 74);
    o.strokeStyle = th.dim;
    o.lineWidth = 1;
    o.strokeRect(14.5, 14.5, 210, 74);
    o.fillStyle = th.hud;
    o.fillText('SCORE', 26, 36);
    o.font = 'bold 26px monospace';
    o.fillText(String(Math.floor(score)).padStart(7, '0'), 26, 64);
    o.font = '11px monospace';
    o.fillStyle = 'rgba(255,255,255,0.6)';
    o.fillText('VEL ' + (speed * 320).toFixed(0) + ' km/h', 26, 80);

    // Radar, top-right.
    const rx = w - 74;
    const ry = 66;
    o.fillStyle = 'rgba(0,0,0,0.55)';
    o.beginPath();
    o.arc(rx, ry, 52, 0, TAU);
    o.fill();
    o.strokeStyle = th.dim;
    o.beginPath();
    o.arc(rx, ry, 52, 0, TAU);
    o.stroke();
    o.beginPath();
    o.arc(rx, ry, 26, 0, TAU);
    o.stroke();
    // Sweep.
    const sweep = time * 2.2;
    o.strokeStyle = th.hud;
    o.beginPath();
    o.moveTo(rx, ry);
    o.lineTo(rx + Math.cos(sweep) * 50, ry + Math.sin(sweep) * 50);
    o.stroke();
    // Blips = upcoming gates.
    for (const g of gates) {
        if (g.z > 1) continue;
        const bz = 1 - g.z;
        const bx = rx + (g.openLane - 1) * 14;
        const by = ry + 40 - bz * 80;
        o.fillStyle = th.accent;
        o.fillRect(bx - 2, by - 2, 4, 4);
    }
    // Player marker.
    o.fillStyle = '#ffffff';
    o.fillRect(rx + (laneF - 1) * 14 - 2, ry + 40, 4, 4);

    // Speed bar, bottom-left.
    o.fillStyle = 'rgba(0,0,0,0.55)';
    o.fillRect(14, h - 54, 240, 40);
    o.fillStyle = 'rgba(255,255,255,0.15)';
    o.fillRect(26, h - 34, 216, 10);
    o.fillStyle = th.hud;
    o.fillRect(26, h - 34, 216 * ((speed - 0.4) / 1.8), 10);
    o.fillStyle = th.hud;
    o.font = 'bold 12px monospace';
    o.fillText('THROTTLE ' + (speed * 100).toFixed(0) + '%', 26, h - 40);

    // Warning banner when boosting hard.
    if (speed > 1.7) {
        const flash = 0.5 + 0.5 * Math.sin(time * 10);
        o.fillStyle = 'rgba(255,60,60,' + (0.5 + 0.4 * flash).toFixed(2) + ')';
        o.font = 'bold 18px monospace';
        o.textAlign = 'center';
        o.fillText('! OVERDRIVE !', w / 2, 40);
        o.textAlign = 'left';
    }

    // Theme + controls footer.
    o.font = '11px monospace';
    o.fillStyle = 'rgba(255,255,255,0.65)';
    o.fillText('theme ' + th.name + ' · 1-3 themes · SPACE boost · ←/→ steer · P post-fx · H hud',
        14, h - 14);
    o.textAlign = 'right';
    o.fillText('overlay HUD — never touched by CRT/bloom', w - 14, h - 14);
    o.textAlign = 'left';
}

setOverlayRender(function () {
    // The overlay canvas is cleared automatically each frame; drawing nothing
    // hides the HUD. (An explicit clearRect would wipe the whole frame.)
    if (showHud) drawHud(canvas.width, canvas.height);
});

// ------------------------------------------------------------------ frame ---

let gateClock = 0;

function draw() {
    const now = performance.now() / 1000;
    let dt = now - lastMs;
    lastMs = now;
    if (dt < 0) dt = 0;
    if (dt > 0.05) dt = 0.05;
    time += dt;

    const w = canvas.width;
    const h = canvas.height;

    // Speed eases toward target; target drifts on autopilot.
    targetSpeed = 0.9 + 0.55 * (0.5 + 0.5 * Math.sin(time * 0.45));
    speed += (targetSpeed - speed) * Math.min(1, dt * 3);
    laneF += (lane - laneF) * Math.min(1, dt * 8);
    shake = Math.max(0, shake - dt * 30);
    score += dt * speed * 137;

    // Gates scroll toward the player; score for passing through the open lane.
    gateClock += dt;
    if (gateClock > 1.6 / speed) {
        gateClock = 0;
        spawnGate();
    }
    for (let i = gates.length - 1; i >= 0; i--) {
        const g = gates[i];
        g.z -= dt * speed * 0.42;
        if (g.z <= 0.06 && g.z > 0.02) {
            if (Math.round(laneF) === g.openLane) {
                score += 250;
            } else {
                shake = 8;
                for (let s = 0; s < 10; s++) {
                    sparks.push({
                        x: w * 0.5 + (Math.random() - 0.5) * 120,
                        y: h * 0.85, vx: (Math.random() - 0.5) * 200,
                        vy: -Math.random() * 200, a: 1,
                    });
                }
            }
        }
        if (g.z <= 0) gates.splice(i, 1);
    }
    for (let i = sparks.length - 1; i >= 0; i--) {
        const s = sparks[i];
        s.x += s.vx * dt;
        s.y += s.vy * dt;
        s.vy += 500 * dt;
        s.a -= dt * 1.6;
        if (s.a <= 0) sparks.splice(i, 1);
    }
    if (gates.length > 9) gates.splice(0, gates.length - 9);

    drawScene(w, h);
    requestAnimationFrame(draw);
}

// ----------------------------------------------------------------- events ---

canvas.addEventListener('keydown', (e) => {
    const k = (e.key || '').toLowerCase();
    if (k === ' ') {
        targetSpeed = targetSpeed > 1.4 ? 0.8 : 2.1;
        shake = 5;
    } else if (k === 'arrowleft') {
        lane = Math.max(0, lane - 1);
    } else if (k === 'arrowright') {
        lane = Math.min(2, lane + 1);
    } else if (k === '1' || k === '2' || k === '3') {
        theme = k.charCodeAt(0) - '1'.charCodeAt(0);
    } else if (k === 'p') {
        fxOn = !fxOn;
        postprocess.enabled = fxOn;
    } else if (k === 'h') {
        showHud = !showHud;
    }
});

canvas.addEventListener('wheel', (e) => {
    targetSpeed = Math.max(0.4, Math.min(2.2, targetSpeed - e.deltaY * 0.001));
});

// ------------------------------------------------------------------ start ---

console.log('overlay_hud_demo — Overlay HUD over CRT + Bloom');
requestAnimationFrame(draw);