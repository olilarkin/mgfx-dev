// Cubic Tide — the cubic Mandelbrot family z -> z^3 + c, drawn with an
// orbit-trap colouring: the shader tracks how close the orbit passes to
// circles of several radii and paints bands where the orbit "touches" them.
// The view slowly rotates and breathes. One SkSL fragment shader.
//
// Controls:
//   drag  pan        wheel  zoom        C palette
//   SPACE pause      H      hide HUD

const TAU = Math.PI * 2;
const MODE_NAMES = ['tide', 'magma', 'neon', 'mono'];

const SRC = `
uniform float2 iResolution;
uniform float2 uCenter;
uniform float  uScale;
uniform float  uSpin;     // slow rotation of the view
uniform float  uTime;
uniform float  uMode;

vec3 pal(float t, float mode) {
    if (mode > 2.5) return vec3(fract(t * 2.0));
    if (mode > 1.5) return 0.5 + 0.5 * cos(6.2831853 * (t + vec3(0.9, 0.2, 0.5)));
    if (mode > 0.5) return 0.5 + 0.5 * cos(6.2831853 * (t + vec3(0.0, 0.3, 0.6)));
    return 0.5 + 0.5 * cos(6.2831853 * (t + vec3(0.15, 0.45, 0.3)));
}

vec4 main(vec2 fragCoord) {
    vec2 p = (fragCoord - 0.5 * iResolution) / iResolution.y * (2.0 * uScale);
    float cs = cos(uSpin), sn = sin(uSpin);
    vec2 c = vec2(cs * p.x - sn * p.y, sn * p.x + cs * p.y) + uCenter;

    vec2 z = vec2(0.0);
    float m = -1.0;
    float trap = 1e9;      // min distance from orbit to the unit circle
    float trap2 = 1e9;     // min |Re z|
    for (int i = 0; i < 120; i++) {
        // z^3 = (x^3 - 3xy^2, 3x^2y - y^3)
        float x3 = z.x * z.x * z.x - 3.0 * z.x * z.y * z.y;
        float y3 = 3.0 * z.x * z.x * z.y - z.y * z.y * z.y;
        z = vec2(x3, y3) + c;
        float rr = length(z);
        trap = min(trap, abs(rr - 1.0));
        trap2 = min(trap2, abs(z.x));
        if (rr > 16.0) { m = float(i); break; }
    }

    if (m < 0.0) {
        // Interior: near-black with a hint of the traps.
        vec3 ic = vec3(0.02, 0.02, 0.04) + vec3(trap) * 0.02;
        return vec4(ic, 1.0);
    }

    float sm = m + 1.0 - log(0.5 * log(max(dot(z, z), 1.0001))) / 0.6931472;
    float t = sm * 0.05 + trap * 2.0 + uTime * 0.02;
    vec3 col = pal(t, uMode);
    // Secondary trap adds a second family of bands.
    col *= 0.6 + 0.4 * exp(-trap2 * 3.0);
    col += vec3(0.9, 0.95, 1.0) * exp(-trap * 14.0) * 0.35;   // bright coast line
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
        if (!shader.isValid) console.error('Cubic shader invalid: ' + shader.getError());
    } catch (e) {
        console.error('Cubic compile threw: ' + e.message);
        shader = null;
    }
}

function currentScale() {
    return (1.5 + 0.35 * Math.sin(time * 0.08)) / zoomMul;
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
    const spin = time * 0.05;

    if (shader && shader.isValid) {
        shader.setUniform('iResolution', w, h);
        shader.setUniform('uCenter', panX, panY);
        shader.setUniform('uScale', currentScale());
        shader.setUniform('uSpin', spin);
        shader.setUniform('uTime', time);
        shader.setUniform('uMode', mode);
        shader.drawFullscreen();
    } else {
        ctx.fillStyle = '#050a14';
        ctx.fillRect(0, 0, w, h);
        ctx.fillStyle = '#88bbff';
        ctx.font = 'bold 15px monospace';
        ctx.fillText('Cubic Tide shader failed to compile', 20, 40);
    }

    if (showHud) drawHud(w, h);
    requestAnimationFrame(frame);
}

// -------------------------------------------------------------------- hud ---
let chipRect = null;

function drawHud(w, h) {
    ctx.save();
    ctx.font = 'bold 13px monospace';
    const title = 'CUBIC TIDE';
    const tw = ctx.measureText(title).width;
    ctx.globalAlpha = 0.55;
    ctx.fillStyle = '#000';
    ctx.fillRect(10, 10, tw + 20, 26);
    ctx.fillRect(w - 120, 10, 110, 26);
    ctx.globalAlpha = 1;
    ctx.fillStyle = '#fff';
    ctx.fillText(title, 20, 28);
    ctx.fillStyle = '#8ee6ff';
    ctx.fillText('palette: ' + MODE_NAMES[mode], w - 112, 28);
    chipRect = { x: w - 120, y: 10, w: 110, h: 26 };

    ctx.font = '11px monospace';
    ctx.fillStyle = '#aaa';
    ctx.globalAlpha = 0.8;
    ctx.fillText('z^3 + c · orbit traps · drag pan · wheel zoom · C palette · SPACE pause · H hud',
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
    zoomMul = Math.max(0.2, Math.min(100, zoomMul));
});
canvas.addEventListener('keydown', (e) => {
    const k = (e.key || '').toLowerCase();
    if (k === 'c') mode = (mode + 1) % MODE_NAMES.length;
    else if (k === ' ') paused = !paused;
    else if (k === 'h') showHud = !showHud;
});

// ------------------------------------------------------------------ start ---
console.log('cubic_tide — Cubic Tide');
compile();
requestAnimationFrame(frame);