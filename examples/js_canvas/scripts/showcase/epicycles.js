// Epicycles — a drawing machine of nested rotating circles. Each circle
// rotates at an integer multiple of a base frequency with its own radius
// and phase; the tip of the outermost arm traces a closed curve. The
// trace is drawn progressively, the arm skeleton stays visible, and the
// parameter set cycles so new figures keep appearing.
// Autonomous, resize-safe.

const TAU = Math.PI * 2;
const BG = '#0d1117';
const ARMS = 5;
const TRACE_LEN = 2600;        // points kept in the trace
const CYCLE_SEC = 14;          // seconds per parameter set

// Palette for the trace (hue cycles over time)
const TRACE_HUE = 190;
const ARM_COLOR = 'rgba(160,170,200,0.55)';

let t = 0;
let last = null;
let setIdx = -1;
let arms = [];
let trace = [];
let setClock = 0;

function newArms() {
    arms = [];
    let radiusSum = 0;
    for (let i = 0; i < ARMS; i++) {
        // Radii decay so outer arms dominate; frequencies are integers
        const r = Math.pow(0.62, i) * (0.6 + Math.random() * 0.8);
        const f = (i + 1) * (Math.random() < 0.5 ? 1 : -1) * (1 + ((Math.random() * 2) | 0));
        arms.push({ r: r, f: f, phase: Math.random() * TAU });
        radiusSum += r;
    }
    // Normalise so the figure fits the viewport
    const k = 1 / radiusSum;
    for (let i = 0; i < ARMS; i++) arms[i].r *= k;
    trace = [];
}

function tipAt(timeSec) {
    let x = 0, y = 0;
    const joints = [];
    for (let i = 0; i < arms.length; i++) {
        const a = arms[i];
        const ang = a.f * timeSec * 0.9 + a.phase;
        x += Math.cos(ang) * a.r;
        y += Math.sin(ang) * a.r;
        joints.push([x, y, ang]);
    }
    return { x: x, y: y, joints: joints };
}

function draw() {
    const w = canvas.width, h = canvas.height;
    const now = performance.now() / 1000;
    if (last === null) last = now;
    let dt = now - last;
    last = now;
    if (dt < 0) dt = 0;
    if (dt > 0.05) dt = 0.05;
    t += dt;
    setClock += dt;

    if (setClock >= CYCLE_SEC) {
        setClock = 0;
        setIdx++;
        newArms();
    }
    if (arms.length === 0) {
        setIdx = 0;
        newArms();
        // Pre-warm the trace so frame 1 already shows the figure forming
        const warm = 900;
        for (let s = 0; s < warm; s++) {
            const tip = tipAt(-2.0 + (s / warm) * 2.0);
            trace.push([tip.x, tip.y]);
        }
    }

    // Advance the trace: sample several sub-steps per frame
    const steps = 14;
    const stepDt = (dt * 1.6) / steps;
    for (let s = 0; s < steps; s++) {
        const tip = tipAt(t - dt + stepDt * (s + 1));
        trace.push([tip.x, tip.y]);
    }
    while (trace.length > TRACE_LEN) trace.shift();

    ctx.fillStyle = BG;
    ctx.fillRect(0, 0, w, h);

    const cx = w / 2, cy = h / 2;
    const scale = Math.min(w, h) * 0.40;

    // Trace
    ctx.strokeStyle = 'hsl(' + ((TRACE_HUE + t * 8) % 360).toFixed(0) + ',85%,62%)';
    ctx.lineWidth = 1.4;
    ctx.lineJoin = 'round';
    ctx.beginPath();
    for (let i = 0; i < trace.length; i++) {
        const x = cx + trace[i][0] * scale;
        const y = cy + trace[i][1] * scale;
        if (i === 0) ctx.moveTo(x, y);
        else ctx.lineTo(x, y);
    }
    ctx.stroke();

    // Arm skeleton at the current time
    const tip = tipAt(t);
    ctx.strokeStyle = ARM_COLOR;
    ctx.lineWidth = 1;
    let px = cx, py = cy;
    for (let i = 0; i < arms.length; i++) {
        const jx = cx + tip.joints[i][0] * scale;
        const jy = cy + tip.joints[i][1] * scale;
        // Circle of this arm
        ctx.beginPath();
        ctx.arc(px, py, arms[i].r * scale, 0, TAU);
        ctx.stroke();
        // Arm spoke
        ctx.beginPath();
        ctx.moveTo(px, py);
        ctx.lineTo(jx, jy);
        ctx.stroke();
        px = jx; py = jy;
    }
    ctx.fillStyle = '#ffffff';
    ctx.beginPath();
    ctx.arc(px, py, 3, 0, TAU);
    ctx.fill();

    ctx.globalAlpha = 0.75;
    ctx.fillStyle = '#cfd8ff';
    ctx.font = '13px monospace';
    ctx.fillText('epicycles — ' + ARMS + ' arms, set ' + (setIdx + 1), 14, h - 14);
    ctx.globalAlpha = 1;

    requestAnimationFrame(draw);
}

console.log('epicycles — fourier drawing machine');
requestAnimationFrame(draw);