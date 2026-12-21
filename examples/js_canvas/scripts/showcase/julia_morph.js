// Julia Bloom — a Julia set whose constant c walks a slow circle through the
// complex plane, so the fractal breathes between dendrite and spiral phases.
// One SkSL fragment shader does all the work.
//
// Controls:
//   move    the pointer sets c directly (release and the walk resumes)
//   wheel   zoom
//   1-4     preset c values        C palette        SPACE pause        H hud

const TAU = Math.PI * 2;
const MODE_NAMES = ['rainbow', 'ember', 'gold', 'mono'];
const PRESETS = [
    { cx: -0.7, cy: 0.27015 },
    { cx: 0.285, cy: 0.01 },
    { cx: -0.8, cy: 0.156 },
    { cx: -0.4, cy: 0.6 },
];

const SRC = `
uniform float2 iResolution;
uniform float2 uC;
uniform float  uScale;
uniform float  uHue;
uniform float  uMode;

vec3 pal(float t) {
    vec3 a = vec3(0.5), b = vec3(0.5), c = vec3(1.0);
    vec3 d = vec3(0.00, 0.33, 0.67);
    if (uMode > 0.5 && uMode < 1.5) { d = vec3(0.00, 0.10, 0.20); }
    else if (uMode > 1.5 && uMode < 2.5) { c = vec3(1.0, 0.7, 0.4); d = vec3(0.50, 0.20, 0.25); }
    else if (uMode > 2.5) { return vec3(fract(t)); }
    return a + b * cos(6.2831853 * (c * t + d));
}

vec4 main(vec2 fragCoord) {
    vec2 p = (fragCoord - 0.5 * iResolution) / iResolution.y * (2.0 * uScale);
    vec2 z = p * 1.4;
    float m = -1.0;
    for (int i = 0; i < 200; i++) {
        z = vec2(z.x * z.x - z.y * z.y, 2.0 * z.x * z.y) + uC;
        if (dot(z, z) > 256.0) { m = float(i); break; }
    }
    if (m < 0.0) {
        // Interior: dark with a subtle hue from the final orbit.
        return vec4(0.03 + 0.02 * sin(uHue), 0.02, 0.06, 1.0);
    }
    float sm = m + 1.0 - log(0.5 * log(dot(z, z))) / 0.6931472;
    vec3 col = pal(sm * 0.04 + uHue);
    col *= 0.85 + 0.15 * sin(sm * 0.7);
    return vec4(col, 1.0);
}
`;

// ------------------------------------------------------------------ state ---
let shader = null;
let time = 0;
let lastNow = null;
let paused = false;
let showHud = true;
let mode = 0;
let mouseX = 0, mouseY = 0, mouseIn = false;
let pointerC = false;        // pointer is currently steering c
let zoom = 1;
let presetIdx = -1;

function compile() {
    try {
        shader = new RuntimeShader(SRC);
        if (!shader.isValid) console.error('Julia shader invalid: ' + shader.getError());
    } catch (e) {
        console.error('Julia compile threw: ' + e.message);
        shader = null;
    }
}

function walkC(t) {
    // c travels a circle of radius 0.7885 — the classic Julia morph path.
    const a = t * 0.11;
    return { x: 0.7885 * Math.cos(a), y: 0.7885 * Math.sin(a) };
}

// ------------------------------------------------------------------ render --
function frame() {
    const now = performance.now() / 1000;
    if (lastNow === null) lastNow = now;
    let dt = now - lastNow;
    lastNow = now;
    dt = Math.max(0, Math.min(0.05, dt));
    if (!paused) time += dt;

    const w = canvas.width, h = canvas.height;

    let c;
    if (pointerC) {
        c = {
            x: (mouseX / w) * 2.4 - 1.2,
            y: 1.2 - (mouseY / h) * 2.4,
        };
    } else if (presetIdx >= 0) {
        c = { x: PRESETS[presetIdx].cx, y: PRESETS[presetIdx].cy };
    } else {
        c = walkC(time);
    }

    if (shader && shader.isValid) {
        shader.setUniform('iResolution', w, h);
        shader.setUniform('uC', c.x, c.y);
        shader.setUniform('uScale', 1.6 / zoom);
        shader.setUniform('uHue', time * 0.04);
        shader.setUniform('uMode', mode);
        shader.drawFullscreen();
    } else {
        ctx.fillStyle = '#0a0a18';
        ctx.fillRect(0, 0, w, h);
        ctx.fillStyle = '#88aaff';
        ctx.font = 'bold 15px monospace';
        ctx.fillText('Julia shader failed to compile', 20, 40);
    }

    if (showHud) drawHud(w, h, c);
    requestAnimationFrame(frame);
}

// -------------------------------------------------------------------- hud ---
let chipRect = null;

function drawHud(w, h, c) {
    ctx.save();
    ctx.font = 'bold 13px monospace';
    const title = 'JULIA BLOOM';
    const tw = ctx.measureText(title).width;
    ctx.globalAlpha = 0.55;
    ctx.fillStyle = '#000';
    ctx.fillRect(10, 10, tw + 20, 26);
    ctx.fillRect(w - 150, 10, 140, 26);
    ctx.globalAlpha = 1;
    ctx.fillStyle = '#fff';
    ctx.fillText(title, 20, 28);
    ctx.fillStyle = '#8ee6ff';
    ctx.fillText('palette: ' + MODE_NAMES[mode], w - 142, 28);
    chipRect = { x: w - 150, y: 10, w: 140, h: 26 };

    ctx.font = '11px monospace';
    ctx.fillStyle = '#aaa';
    ctx.globalAlpha = 0.85;
    ctx.fillText('c = ' + c.x.toFixed(3) + (c.y < 0 ? ' - ' : ' + ') +
        Math.abs(c.y).toFixed(3) + 'i' +
        (pointerC ? '  [pointer]' : presetIdx >= 0 ? '  [preset ' + (presetIdx + 1) + ']' : ''),
        20, h - 30);
    ctx.fillText('move steers c · 1-4 presets · wheel zoom · C palette · SPACE pause · H hud',
        20, h - 14);
    ctx.restore();
}

// ----------------------------------------------------------------- events ---
canvas.addEventListener('mousedown', (e) => {
    if (chipRect && e.clientX >= chipRect.x && e.clientX <= chipRect.x + chipRect.w &&
        e.clientY >= chipRect.y && e.clientY <= chipRect.y + chipRect.h) {
        mode = (mode + 1) % MODE_NAMES.length;
        return;
    }
    pointerC = true;
});
canvas.addEventListener('mouseup', () => { pointerC = false; });
canvas.addEventListener('mousemove', (e) => {
    mouseX = e.clientX; mouseY = e.clientY; mouseIn = true;
});
canvas.addEventListener('mouseleave', () => { pointerC = false; mouseIn = false; });
canvas.addEventListener('wheel', (e) => {
    zoom *= Math.exp(-e.deltaY * 0.0012);
    zoom = Math.max(0.2, Math.min(80, zoom));
});
canvas.addEventListener('keydown', (e) => {
    const k = (e.key || '').toLowerCase();
    if (k >= '1' && k <= '4') { presetIdx = k.charCodeAt(0) - '1'.charCodeAt(0); }
    else if (k === '0') { presetIdx = -1; }
    else if (k === 'c') mode = (mode + 1) % MODE_NAMES.length;
    else if (k === ' ') paused = !paused;
    else if (k === 'h') showHud = !showHud;
});

// ------------------------------------------------------------------ start ---
console.log('julia_morph — Julia Bloom');
compile();
requestAnimationFrame(frame);