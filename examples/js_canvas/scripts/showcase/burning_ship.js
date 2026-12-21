// Burning Ship — the Mandelbrot variant where z is folded into the positive
// quadrant each iteration, producing ship-like hulls along the real axis.
// The view slowly cruises along the set; one SkSL shader does everything.
//
// Controls:
//   drag    pan        wheel  zoom        C palette
//   SPACE   pause      H      hide HUD

const TAU = Math.PI * 2;
const MODE_NAMES = ['rainbow', 'ember', 'gold', 'mono'];

const SRC = `
uniform float2 iResolution;
uniform float2 uCenter;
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
    vec2 c = uCenter + p;
    vec2 z = vec2(0.0);
    float m = -1.0;
    for (int i = 0; i < 200; i++) {
        // Burning ship: fold z into the positive quadrant before squaring.
        z = vec2(abs(z.x), abs(z.y));
        z = vec2(z.x * z.x - z.y * z.y, 2.0 * z.x * z.y) + c;
        if (dot(z, z) > 256.0) { m = float(i); break; }
    }
    if (m < 0.0) return vec4(0.02, 0.02, 0.05, 1.0);
    float sm = m + 1.0 - log(0.5 * log(dot(z, z))) / 0.6931472;
    vec3 col = pal(sm * 0.03 + uHue);
    col *= 0.8 + 0.2 * sin(sm * 0.6);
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
let mouseX = 0, mouseY = 0, dragging = false;
let panX = 0, panY = 0, zoomMul = 1;

function compile() {
    try {
        shader = new RuntimeShader(SRC);
        if (!shader.isValid) console.error('Burning Ship shader invalid: ' + shader.getError());
    } catch (e) {
        console.error('Burning Ship compile threw: ' + e.message);
        shader = null;
    }
}

// ------------------------------------------------------------------ render --
function currentScale() {
    // Gentle breathing zoom between the whole ship and one hull.
    const s = 1.9 + 0.9 * Math.sin(time * 0.07);
    return s / zoomMul;
}

function frame() {
    const now = performance.now() / 1000;
    if (lastNow === null) lastNow = now;
    let dt = now - lastNow;
    lastNow = now;
    dt = Math.max(0, Math.min(0.05, dt));
    if (!paused) time += dt;

    const w = canvas.width, h = canvas.height;
    // Auto cruise: drift along the real axis near the classic ship hulls.
    const cx = -0.55 + 0.25 * Math.sin(time * 0.05) + panX;
    const cy = -0.55 + 0.06 * Math.sin(time * 0.033) + panY;
    const scale = currentScale();

    if (shader && shader.isValid) {
        shader.setUniform('iResolution', w, h);
        shader.setUniform('uCenter', cx, cy);
        shader.setUniform('uScale', scale);
        shader.setUniform('uHue', time * 0.03);
        shader.setUniform('uMode', mode);
        shader.drawFullscreen();
    } else {
        ctx.fillStyle = '#050510';
        ctx.fillRect(0, 0, w, h);
        ctx.fillStyle = '#ffaa77';
        ctx.font = 'bold 15px monospace';
        ctx.fillText('Burning Ship shader failed to compile', 20, 40);
    }

    if (showHud) drawHud(w, h);
    requestAnimationFrame(frame);
}

// -------------------------------------------------------------------- hud ---
let chipRect = null;

function drawHud(w, h) {
    ctx.save();
    ctx.font = 'bold 13px monospace';
    const title = 'BURNING SHIP';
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
    ctx.globalAlpha = 0.8;
    ctx.fillText('drag pan · wheel zoom · C palette · SPACE pause · H hud', 20, h - 14);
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
    if (dragging) {
        const s = 2 * currentScale() / canvas.height;
        panX -= (e.clientX - mouseX) * s;
        panY += (e.clientY - mouseY) * s;
    }
    mouseX = e.clientX; mouseY = e.clientY;
});
canvas.addEventListener('mouseleave', () => { dragging = false; });
canvas.addEventListener('wheel', (e) => {
    zoomMul *= Math.exp(e.deltaY * 0.0012);
    zoomMul = Math.max(0.1, Math.min(400, zoomMul));
});
canvas.addEventListener('keydown', (e) => {
    const k = (e.key || '').toLowerCase();
    if (k === 'c') mode = (mode + 1) % MODE_NAMES.length;
    else if (k === ' ') paused = !paused;
    else if (k === 'h') showHud = !showHud;
});

// ------------------------------------------------------------------ start ---
console.log('burning_ship — Burning Ship');
compile();
requestAnimationFrame(frame);