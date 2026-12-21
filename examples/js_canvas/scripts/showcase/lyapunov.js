// Lyapunov Shore — a Lyapunov exponent map: for each pixel c we iterate
// z -> z^2 + c and measure how fast |z'| grows on average. Chaos lights up,
// stability fades to black. The scan window slowly roams the parameter plane.
// One SkSL fragment shader, no assets.
//
// Controls:
//   drag  pan        wheel  zoom        C palette
//   SPACE pause      H      hide HUD

const TAU = Math.PI * 2;
const MODE_NAMES = ['ember', 'ocean', 'aurora', 'mono'];

const SRC = `
uniform float2 iResolution;
uniform float2 uCenter;
uniform float  uScale;
uniform float  uTime;
uniform float  uMode;

vec3 pal(float t) {
    // t is the (clamped) Lyapunov exponent, 0..~2.
    if (uMode > 2.5) return vec3(clamp(t * 0.6, 0.0, 1.0));
    vec3 a, b, c, d;
    if (uMode > 1.5) {           // aurora
        a = vec3(0.2, 0.5, 0.4); b = vec3(0.5, 0.5, 0.4);
        c = vec3(1.0, 1.0, 0.6); d = vec3(0.0, 0.15, 0.2);
    } else if (uMode > 0.5) {    // ocean
        a = vec3(0.1, 0.3, 0.5); b = vec3(0.4, 0.4, 0.5);
        c = vec3(1.0, 0.8, 1.2); d = vec3(0.5, 0.6, 0.7);
    } else {                     // ember
        a = vec3(0.5, 0.2, 0.1); b = vec3(0.5, 0.4, 0.3);
        c = vec3(1.0, 0.7, 0.4); d = vec3(0.0, 0.15, 0.2);
    }
    vec3 col = a + b * cos(6.2831853 * (c * t + d));
    return clamp(col, 0.0, 1.0);
}

vec4 main(vec2 fragCoord) {
    vec2 p = (fragCoord - 0.5 * iResolution) / iResolution.y * (2.0 * uScale);
    vec2 c = uCenter + p;
    vec2 z = vec2(0.0);
    float lz = 0.0;         // running log of |dz|
    float sum = 0.0;
    float n = 0.0;
    bool escaped = false;
    for (int i = 0; i < 48; i++) {
        z = vec2(z.x * z.x - z.y * z.y, 2.0 * z.x * z.y) + c;
        if (dot(z, z) > 64.0) { escaped = true; break; }
        // Derivative magnitude: dz <- 2*z*dz  =>  log|dz| += log(2|z|).
        float zr = length(z);
        if (zr > 1e-6) {
            lz += log(2.0 * zr);
            sum += lz;
            n += 1.0;
        }
    }
    float lambda = escaped ? sum / max(n, 1.0) : -0.5;
    float t = clamp(lambda * 0.9 + 0.25 * sin(uTime * 0.5), 0.0, 2.2);
    vec3 col = pal(t / 2.2 * 2.0);
    // Vignette so the shore fades at the edges.
    vec2 q = (fragCoord - 0.5 * iResolution) / iResolution;
    col *= 1.0 - 0.55 * dot(q, q) * 4.0;
    return vec4(max(col, vec3(0.0)), 1.0);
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
        if (!shader.isValid) console.error('Lyapunov shader invalid: ' + shader.getError());
    } catch (e) {
        console.error('Lyapunov compile threw: ' + e.message);
        shader = null;
    }
}

function currentScale() {
    return (1.4 + 0.4 * Math.sin(time * 0.06)) / zoomMul;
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
    // Roam near the seahorse valley, where chaos and order interleave.
    const cx = -0.72 + 0.06 * Math.sin(time * 0.05) + panX;
    const cy = 0.18 + 0.05 * Math.cos(time * 0.04) + panY;

    if (shader && shader.isValid) {
        shader.setUniform('iResolution', w, h);
        shader.setUniform('uCenter', cx, cy);
        shader.setUniform('uScale', currentScale());
        shader.setUniform('uTime', time);
        shader.setUniform('uMode', mode);
        shader.drawFullscreen();
    } else {
        ctx.fillStyle = '#100804';
        ctx.fillRect(0, 0, w, h);
        ctx.fillStyle = '#ffbb77';
        ctx.font = 'bold 15px monospace';
        ctx.fillText('Lyapunov shader failed to compile', 20, 40);
    }

    if (showHud) drawHud(w, h);
    requestAnimationFrame(frame);
}

// -------------------------------------------------------------------- hud ---
let chipRect = null;

function drawHud(w, h) {
    ctx.save();
    ctx.font = 'bold 13px monospace';
    const title = 'LYAPUNOV SHORE';
    const tw = ctx.measureText(title).width;
    ctx.globalAlpha = 0.55;
    ctx.fillStyle = '#000';
    ctx.fillRect(10, 10, tw + 20, 26);
    ctx.fillRect(w - 140, 10, 130, 26);
    ctx.globalAlpha = 1;
    ctx.fillStyle = '#fff';
    ctx.fillText(title, 20, 28);
    ctx.fillStyle = '#8ee6ff';
    ctx.fillText('palette: ' + MODE_NAMES[mode], w - 132, 28);
    chipRect = { x: w - 140, y: 10, w: 130, h: 26 };

    ctx.font = '11px monospace';
    ctx.fillStyle = '#aaa';
    ctx.globalAlpha = 0.8;
    ctx.fillText('bright = chaotic · drag pan · wheel zoom · C palette · SPACE pause · H hud',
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
    zoomMul = Math.max(0.2, Math.min(200, zoomMul));
});
canvas.addEventListener('keydown', (e) => {
    const k = (e.key || '').toLowerCase();
    if (k === 'c') mode = (mode + 1) % MODE_NAMES.length;
    else if (k === ' ') paused = !paused;
    else if (k === 'h') showHud = !showHud;
});

// ------------------------------------------------------------------ start ---
console.log('lyapunov — Lyapunov Shore');
compile();
requestAnimationFrame(frame);