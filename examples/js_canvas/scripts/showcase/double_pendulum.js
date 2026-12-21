// Double Pendulum — chaotic two-link pendulum with a glowing motion trail.
//
// Physics: RK4 integration of the exact double-pendulum equations of motion,
// advanced in fixed 1/240 s sub-steps so the result does not depend on frame
// rate. The simulation starts from a near-horizontal pose and runs on its
// own from the first frame.
//
// Controls:
//   drag    grab either bob and re-pose the pendulum (release to drop it)
//   space   pause / resume
//   r       reset to the starting pose

console.log('double_pendulum — chaos on a string');

// ---------------------------------------------------------------- palette ---

const PAL = {
    bg: '#0b0e1a',
    grid: '#151b30',
    rod: '#8b93b8',
    bob1: '#4ecdc4',
    bob2: '#ff6b9d',
    trail: [78, 205, 196],       // cyan, blended toward pink along the trail
    trailEnd: [255, 107, 157],
    hud: '#aab2d5',
};

// --------------------------------------------------------------- physics ---

const M1 = 1.2, M2 = 1.0;        // bob masses
const L1 = 1.0, L2 = 0.82;       // rod lengths (normalised units)
const G = 9.81;
const H = 1 / 240;               // fixed physics sub-step

// State: angles from vertical, angular velocities.
let a1, a2, w1, w2;
let trail = [];                  // recent lower-bob positions, newest last
const TRAIL_MAX = 460;

function resetPose() {
    a1 = Math.PI * 0.72;
    a2 = Math.PI * 0.42;
    w1 = 0;
    w2 = 0;
    trail.length = 0;
}

// Time derivative of the state for the standard double-pendulum equations.
function deriv(s1, s2, v1, v2, out) {
    const d = s1 - s2;
    const cd = Math.cos(d), sd = Math.sin(d);
    const den = 2 * M1 + M2 - M2 * Math.cos(2 * d);
    out[0] = v1;
    out[1] = v2;
    out[2] = (-G * (2 * M1 + M2) * Math.sin(s1)
              - M2 * G * Math.sin(s1 - 2 * s2)
              - 2 * sd * M2 * (v2 * v2 * L2 + v1 * v1 * L1 * cd))
             / (L1 * den);
    out[3] = (2 * sd * (v1 * v1 * L1 * (M1 + M2)
              + G * (M1 + M2) * Math.cos(s1)
              + v2 * v2 * L2 * M2 * cd))
             / (L2 * den);
}

const k1 = [0, 0, 0, 0], k2 = [0, 0, 0, 0], k3 = [0, 0, 0, 0], k4 = [0, 0, 0, 0];
const STATE = [0, 0, 0, 0];      // reused scratch: current state
const TMP = [0, 0, 0, 0];        // reused scratch: candidate state

function rk4Step(h) {
    STATE[0] = a1; STATE[1] = a2; STATE[2] = w1; STATE[3] = w2;
    deriv(STATE[0], STATE[1], STATE[2], STATE[3], k1);
    for (let i = 0; i < 4; i++) TMP[i] = STATE[i] + 0.5 * h * k1[i];
    deriv(TMP[0], TMP[1], TMP[2], TMP[3], k2);
    for (let i = 0; i < 4; i++) TMP[i] = STATE[i] + 0.5 * h * k2[i];
    deriv(TMP[0], TMP[1], TMP[2], TMP[3], k3);
    for (let i = 0; i < 4; i++) TMP[i] = STATE[i] + h * k3[i];
    deriv(TMP[0], TMP[1], TMP[2], TMP[3], k4);
    a1 += (h / 6) * (k1[0] + 2 * k2[0] + 2 * k3[0] + k4[0]);
    a2 += (h / 6) * (k1[1] + 2 * k2[1] + 2 * k3[1] + k4[1]);
    w1 += (h / 6) * (k1[2] + 2 * k2[2] + 2 * k3[2] + k4[2]);
    w2 += (h / 6) * (k1[3] + 2 * k2[3] + 2 * k3[3] + k4[3]);
}

// --------------------------------------------------------------- layout ---

let pivotX = 0, pivotY = 0, scale = 1;
let dragging = 0;                // 0 = none, 1 = upper bob, 2 = lower bob
let paused = false;
let mouseX = 0, mouseY = 0;
let lastTs = null;
let acc = 0;

function layout(w, h) {
    pivotX = w * 0.5;
    pivotY = h * 0.34;
    scale = Math.min(w, h) * 0.36 / (L1 + L2);
}

function bobPositions() {
    const x1 = pivotX + Math.sin(a1) * L1 * scale;
    const y1 = pivotY + Math.cos(a1) * L1 * scale;
    const x2 = x1 + Math.sin(a2) * L2 * scale;
    const y2 = y1 + Math.cos(a2) * L2 * scale;
    return { x1, y1, x2, y2 };
}

// ------------------------------------------------------------------ hud ---

function drawHud(w, h) {
    ctx.save();
    ctx.font = '12px monospace';
    ctx.fillStyle = PAL.hud;
    ctx.globalAlpha = 0.85;
    ctx.fillText('drag a bob · SPACE pause · R reset', 14, h - 14);
    ctx.textAlign = 'right';
    ctx.fillText('ω₁ ' + w1.toFixed(2) + '   ω₂ ' + w2.toFixed(2), w - 14, h - 14);
    ctx.restore();
}

// ---------------------------------------------------------------- frame ---

function frame(ts) {
    if (lastTs === null) lastTs = ts;
    let dt = (ts - lastTs) / 1000;
    lastTs = ts;
    if (dt < 0) dt = 0;
    if (dt > 0.05) dt = 0.05;

    const w = canvas.width, h = canvas.height;
    layout(w, h);

    if (!paused && !dragging) {
        acc += dt;
        let guard = 0;
        while (acc >= H && guard < 40) {
            rk4Step(H);
            acc -= H;
            guard++;
        }
        if (guard >= 40) acc = 0;
        const p = bobPositions();
        trail.push(p.x2, p.y2);
        if (trail.length > TRAIL_MAX * 2) trail.splice(0, trail.length - TRAIL_MAX * 2);
    }

    // background
    ctx.fillStyle = PAL.bg;
    ctx.fillRect(0, 0, w, h);
    ctx.strokeStyle = PAL.grid;
    ctx.lineWidth = 1;
    ctx.beginPath();
    for (let x = 0; x < w; x += 60) { ctx.moveTo(x, 0); ctx.lineTo(x, h); }
    for (let y = 0; y < h; y += 60) { ctx.moveTo(0, y); ctx.lineTo(w, y); }
    ctx.stroke();

    const p = bobPositions();

    // trail: fading segments, cyan blending toward pink at the head
    if (trail.length >= 4) {
        ctx.lineCap = 'round';
        ctx.lineWidth = 2;
        const n = trail.length / 2;
        for (let i = 2; i < n * 2; i += 2) {
            const t = i / (n * 2);
            const r = PAL.trail[0] + (PAL.trailEnd[0] - PAL.trail[0]) * t;
            const g = PAL.trail[1] + (PAL.trailEnd[1] - PAL.trail[1]) * t;
            const b = PAL.trail[2] + (PAL.trailEnd[2] - PAL.trail[2]) * t;
            ctx.strokeStyle = 'rgba(' + (r | 0) + ',' + (g | 0) + ',' + (b | 0) + ',' + (0.08 + 0.72 * t * t).toFixed(3) + ')';
            ctx.beginPath();
            ctx.moveTo(trail[i - 2], trail[i - 1]);
            ctx.lineTo(trail[i], trail[i + 1]);
            ctx.stroke();
        }
    }

    // rods
    ctx.strokeStyle = PAL.rod;
    ctx.lineWidth = 3;
    ctx.beginPath();
    ctx.moveTo(pivotX, pivotY);
    ctx.lineTo(p.x1, p.y1);
    ctx.lineTo(p.x2, p.y2);
    ctx.stroke();

    // pivot
    ctx.fillStyle = PAL.rod;
    ctx.beginPath();
    ctx.arc(pivotX, pivotY, 5, 0, Math.PI * 2);
    ctx.fill();

    // bobs (glow + body)
    ctx.save();
    ctx.shadowColor = PAL.bob1;
    ctx.shadowBlur = 18;
    ctx.fillStyle = PAL.bob1;
    ctx.beginPath();
    ctx.arc(p.x1, p.y1, 13, 0, Math.PI * 2);
    ctx.fill();
    ctx.shadowColor = PAL.bob2;
    ctx.fillStyle = PAL.bob2;
    ctx.beginPath();
    ctx.arc(p.x2, p.y2, 15, 0, Math.PI * 2);
    ctx.fill();
    ctx.restore();

    drawHud(w, h);
    requestAnimationFrame(frame);
}

// --------------------------------------------------------------- events ---

canvas.addEventListener('mousedown', (e) => {
    const p = bobPositions();
    const d2 = (x, y) => (e.clientX - x) * (e.clientX - x) + (e.clientY - y) * (e.clientY - y);
    if (d2(p.x2, p.y2) < 26 * 26) dragging = 2;
    else if (d2(p.x1, p.y1) < 26 * 26) dragging = 1;
    mouseX = e.clientX;
    mouseY = e.clientY;
});

canvas.addEventListener('mousemove', (e) => {
    mouseX = e.clientX;
    mouseY = e.clientY;
    if (!dragging) return;
    w1 = 0;
    w2 = 0;
    trail.length = 0;
    if (dragging === 1) {
        a1 = Math.atan2(mouseX - pivotX, mouseY - pivotY);
    } else {
        const x1 = pivotX + Math.sin(a1) * L1 * scale;
        const y1 = pivotY + Math.cos(a1) * L1 * scale;
        a2 = Math.atan2(mouseX - x1, mouseY - y1);
    }
});

canvas.addEventListener('mouseup', () => { dragging = 0; });
canvas.addEventListener('blur', () => { dragging = 0; });

canvas.addEventListener('keydown', (e) => {
    const k = (e.key || '').toLowerCase();
    if (k === ' ') paused = !paused;
    else if (k === 'r') resetPose();
});

// ---------------------------------------------------------------- start ---

resetPose();
requestAnimationFrame(frame);