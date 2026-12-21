// Newton's Cradle — five pendulum balls in an elastic-collision chain.
//
// Physics: each ball is a pendulum (theta'' = -k sin theta); contacts are
// resolved as equal-mass elastic collisions by swapping angular velocities
// when neighbours overlap and are approaching, with a small positional
// correction so the balls never sink into each other. Integrated with fixed
// 1/360 s sub-steps. The leftmost ball starts raised, so the demo plays
// itself with no input.
//
// Controls:
//   drag    pull a ball aside and release it
//   r       reset (left ball raised)
//   space   pause / resume

console.log('newton_cradle — momentum, one click at a time');

// ---------------------------------------------------------------- palette ---

const PAL = {
    bg: '#101423',
    frame: '#3a4260',
    string: '#c8cde0',
    ballHi: '#dfe6ff',
    ballLo: '#5a648c',
    ballEdge: '#2c3350',
    hud: '#9aa3c7',
};

const N = 5;                     // number of balls
const GANG = 17.0;               // pendulum stiffness (g/L in sim units)
const H = 1 / 360;               // fixed sub-step

let th = new Array(N).fill(0);   // angles from vertical
let om = new Array(N).fill(0);   // angular velocities
let pivX = new Array(N).fill(0);
let pivY = 0, rad = 20, len = 200;

let paused = false;
let dragIdx = -1;
let lastTs = null;
let acc = 0;

function layout(w, h) {
    rad = Math.max(13, Math.min(28, Math.min(w, h) * 0.045));
    len = h * 0.42;
    pivY = h * 0.20;
    const x0 = w * 0.5 - (N - 1) * rad;
    for (let i = 0; i < N; i++) pivX[i] = x0 + i * 2 * rad;
}

function resetCradle() {
    for (let i = 0; i < N; i++) { th[i] = 0; om[i] = 0; }
    th[0] = -1.05;               // raise the left ball
}

function ballX(i) { return pivX[i] + Math.sin(th[i]) * len; }
function ballY(i) { return pivY + Math.cos(th[i]) * len; }

function substep(h) {
    // integrate pendulums
    for (let i = 0; i < N; i++) {
        if (i === dragIdx) continue;
        om[i] += -GANG * Math.sin(th[i]) * h;
        om[i] *= 0.99985;         // whisper of damping
        th[i] += om[i] * h;
    }
    // resolve contacts: a few passes so the impulse travels the whole chain
    for (let pass = 0; pass < 6; pass++) {
        for (let i = 0; i < N - 1; i++) {
            const dx = ballX(i + 1) - ballX(i);
            if (dx >= 2 * rad - 0.01) continue;
            // horizontal velocities (linear, small-angle-ish but exact enough)
            const c1 = Math.max(0.25, Math.cos(th[i]));
            const c2 = Math.max(0.25, Math.cos(th[i + 1]));
            const v1 = om[i] * len * c1;
            const v2 = om[i + 1] * len * c2;
            if (v1 > v2) {
                // equal masses: exchange normal velocities
                if (dragIdx !== i && dragIdx !== i + 1) {
                    const nw1 = v2 / (len * c1);
                    const nw2 = v1 / (len * c2);
                    om[i] = nw1;
                    om[i + 1] = nw2;
                } else if (dragIdx === i + 1) {
                    om[i] = Math.min(om[i], 0);
                } else {
                    om[i + 1] = Math.max(om[i + 1], 0);
                }
            }
            // positional correction: push the overlap apart
            const overlap = 2 * rad - dx;
            if (overlap > 0) {
                if (dragIdx === i) {
                    // the dragged ball wins; move the neighbour
                    th[i + 1] += (overlap / 2) / (len * c2);
                } else if (dragIdx === i + 1) {
                    th[i] -= (overlap / 2) / (len * c1);
                } else {
                    th[i] -= (overlap / 2) / (len * c1);
                    th[i + 1] += (overlap / 2) / (len * c2);
                }
            }
        }
    }
}

function stepPhysics(dt) {
    acc += dt;
    let guard = 0;
    while (acc >= H && guard < 60) {
        substep(H);
        acc -= H;
        guard++;
    }
    if (guard >= 60) acc = 0;
}

// ------------------------------------------------------------------ hud ---

function drawHud(w, h) {
    ctx.save();
    ctx.font = '12px monospace';
    ctx.fillStyle = PAL.hud;
    ctx.globalAlpha = 0.85;
    ctx.textAlign = 'center';
    ctx.fillText('drag a ball aside and let go · R reset · SPACE pause', w * 0.5, h - 14);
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
    if (!paused) stepPhysics(dt);

    // background
    ctx.fillStyle = PAL.bg;
    ctx.fillRect(0, 0, w, h);

    // top frame bar
    const barL = pivX[0] - rad * 2.2;
    const barR = pivX[N - 1] + rad * 2.2;
    ctx.fillStyle = PAL.frame;
    ctx.beginPath();
    ctx.roundRect(barL, pivY - 10, barR - barL, 12, 6);
    ctx.fill();

    // strings + balls
    for (let i = 0; i < N; i++) {
        const x = ballX(i), y = ballY(i);
        ctx.strokeStyle = PAL.string;
        ctx.lineWidth = 1.4;
        ctx.beginPath();
        ctx.moveTo(pivX[i], pivY);
        ctx.lineTo(x, y);
        ctx.stroke();

        // metallic ball: radial gradient + rim + specular dot
        const grad = ctx.createRadialGradient(x - rad * 0.35, y - rad * 0.4, rad * 0.15, x, y, rad);
        grad.addColorStop(0, PAL.ballHi);
        grad.addColorStop(0.55, PAL.ballLo);
        grad.addColorStop(1, PAL.ballEdge);
        ctx.fillStyle = grad;
        ctx.beginPath();
        ctx.arc(x, y, rad, 0, Math.PI * 2);
        ctx.fill();
        ctx.strokeStyle = 'rgba(0,0,0,0.35)';
        ctx.lineWidth = 1;
        ctx.stroke();
        ctx.fillStyle = 'rgba(255,255,255,0.75)';
        ctx.beginPath();
        ctx.arc(x - rad * 0.38, y - rad * 0.42, rad * 0.16, 0, Math.PI * 2);
        ctx.fill();
    }

    drawHud(w, h);
    requestAnimationFrame(frame);
}

// --------------------------------------------------------------- events ---

canvas.addEventListener('mousedown', (e) => {
    let best = -1, bestD = rad * rad * 4;
    for (let i = 0; i < N; i++) {
        const dx = e.clientX - ballX(i), dy = e.clientY - ballY(i);
        const d = dx * dx + dy * dy;
        if (d < bestD) { bestD = d; best = i; }
    }
    dragIdx = best;
});

canvas.addEventListener('mousemove', (e) => {
    if (dragIdx < 0) return;
    const dx = e.clientX - pivX[dragIdx];
    const dy = e.clientY - pivY;
    let a = Math.atan2(dx, dy);
    if (a > 1.35) a = 1.35;
    if (a < -1.35) a = -1.35;
    th[dragIdx] = a;
    om[dragIdx] = 0;
});

canvas.addEventListener('mouseup', () => { dragIdx = -1; });
canvas.addEventListener('blur', () => { dragIdx = -1; });

canvas.addEventListener('keydown', (e) => {
    const k = (e.key || '').toLowerCase();
    if (k === 'r') resetCradle();
    else if (k === ' ') paused = !paused;
});

// ---------------------------------------------------------------- start ---

layout(canvas.width, canvas.height);
resetCradle();
requestAnimationFrame(frame);