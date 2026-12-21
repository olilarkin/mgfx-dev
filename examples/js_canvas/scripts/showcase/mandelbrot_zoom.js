// Mandelbrot Drift — an endless, ping-pong zoom into the Seahorse Valley of
// the Mandelbrot set, computed entirely in one SkSL fragment shader.
//
// Controls:
//   drag    pan the view (offset added to the auto drift)
//   wheel   zoom multiplier on top of the auto zoom
//   C       cycle palette        SPACE pause       H hide HUD

const TAU = Math.PI * 2;
const MODE_NAMES = ['rainbow', 'ember', 'gold', 'mono'];

const SRC = `
uniform float2 iResolution;
uniform float2 uCenter;
uniform float  uScale;     // world units per half screen height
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
    vec2 c = uCenter + p;
    vec2 z = vec2(0.0);
    float m = -1.0;
    for (int i = 0; i < 200; i++) {
        z = vec2(z.x * z.x - z.y * z.y, 2.0 * z.x * z.y) + c;
        if (dot(z, z) > 256.0) { m = float(i); break; }
    }
    if (m < 0.0) return vec4(0.02, 0.015, 0.04, 1.0);
    // Smooth (continuous) escape count for banding-free colour.
    float sm = m + 1.0 - log(0.5 * log(dot(z, z))) / 0.6931472;
    float t = sm * 0.035 + uHue;
    vec3 col = pal(t);
    col *= 0.8 + 0.2 * sin(sm * 0.9);      // faint contour shading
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
let mouseX = 0, mouseY = 0, mouseIn = false, dragging = false;
let panX = 0, panY = 0;       // user pan offset in world units
let zoomMul = 1;              // user zoom multiplier

function compile() {
    try {
        shader = new RuntimeShader(SRC);
        if (!shader.isValid) console.error('Mandelbrot shader invalid: ' + shader.getError());
    } catch (e) {
        console.error('Mandelbrot compile threw: ' + e.message);
        shader = null;
    }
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

    // Auto drift: ping-pong zoom from full set down to Seahorse Valley.
    const period = 40;
    const ph = (time % period) / period;
    const tri = ph < 0.5 ? ph * 2 : 2 - ph * 2;      // 0..1..0
    const e = tri * tri * (3 - 2 * tri);             // smoothstep ease
    const autoScale = 1.5 * Math.pow(1 / 420, e);    // 1.5 -> ~0.0036
    const autoCx = -0.62 + (-0.74364 + 0.62) * e;
    const autoCy = 0.0 + (0.13183 - 0.0) * e;

    const scale = autoScale / zoomMul;
    const cx = autoCx + panX;
    const cy = autoCy + panY;

    if (shader && shader.isValid) {
        shader.setUniform('iResolution', w, h);
        shader.setUniform('uCenter', cx, cy);
        shader.setUniform('uScale', scale);
        shader.setUniform('uHue', time * 0.03);
        shader.setUniform('uMode', mode);
        shader.drawFullscreen();
    } else {
        ctx.fillStyle = '#12060a';
        ctx.fillRect(0, 0, w, h);
        ctx.fillStyle = '#ff8899';
        ctx.font = 'bold 15px monospace';
        ctx.fillText('Mandelbrot shader failed to compile', 20, 40);
    }

    if (showHud) drawHud(w, h, scale);
    requestAnimationFrame(frame);
}

// -------------------------------------------------------------------- hud ---
let chipRect = null;

function drawHud(w, h, scale) {
    const name = MODE_NAMES[mode];
    ctx.save();
    ctx.font = 'bold 13px monospace';
    const tw = ctx.measureText('MANDELBROT DRIFT').width;
    ctx.globalAlpha = 0.55;
    ctx.fillStyle = '#000';
    ctx.fillRect(10, 10, tw + 20, 26);
    ctx.fillRect(w - 150, 10, 140, 26);
    ctx.globalAlpha = 1;
    ctx.fillStyle = '#fff';
    ctx.fillText('MANDELBROT DRIFT', 20, 28);
    ctx.fillStyle = '#8ee6ff';
    ctx.fillText('palette: ' + name, w - 142, 28);
    chipRect = { x: w - 150, y: 10, w: 140, h: 26 };

    ctx.font = '11px monospace';
    ctx.fillStyle = '#aaa';
    ctx.globalAlpha = 0.8;
    ctx.fillText('zoom x' + (1 / scale).toExponential(1) +
        ' · drag pan · wheel zoom · C palette · SPACE pause · H hud', 20, h - 14);
    ctx.restore();
}

// ----------------------------------------------------------------- events ---
canvas.addEventListener('mousedown', (e) => {
    if (chipRect && e.clientX >= chipRect.x && e.clientX <= chipRect.x + chipRect.w &&
        e.clientY >= chipRect.y && e.clientY <= chipRect.y + chipRect.h) {
        mode = (mode + 1) % MODE_NAMES.length;
        return;
    }
    dragging = true;
});
canvas.addEventListener('mouseup', () => { dragging = false; });
canvas.addEventListener('mousemove', (e) => {
    const nx = e.clientX, ny = e.clientY;
    if (dragging) {
        const s = 2 * currentScale() / canvas.height;
        panX -= (nx - mouseX) * s;
        panY += (ny - mouseY) * s;
    }
    mouseX = nx; mouseY = ny; mouseIn = true;
});
canvas.addEventListener('mouseleave', () => { dragging = false; mouseIn = false; });
canvas.addEventListener('wheel', (e) => {
    zoomMul *= Math.exp(e.deltaY * 0.0012);
    zoomMul = Math.max(0.05, Math.min(200, zoomMul));
});
canvas.addEventListener('keydown', (e) => {
    const k = (e.key || '').toLowerCase();
    if (k === 'c') mode = (mode + 1) % MODE_NAMES.length;
    else if (k === ' ') paused = !paused;
    else if (k === 'h') showHud = !showHud;
});

function currentScale() {
    const period = 40;
    const ph = (time % period) / period;
    const tri = ph < 0.5 ? ph * 2 : 2 - ph * 2;
    const e = tri * tri * (3 - 2 * tri);
    return 1.5 * Math.pow(1 / 420, e) / zoomMul;
}

// ------------------------------------------------------------------ start ---
console.log('mandelbrot_zoom — Mandelbrot Drift');
compile();
requestAnimationFrame(frame);