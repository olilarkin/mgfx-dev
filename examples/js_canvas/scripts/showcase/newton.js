// Newton's Garden — a Newton fractal: each pixel starts at a complex point and
// runs Newton's iteration for z^3 - 1; the colour is which of the three roots
// it fell into, shaded by how many steps it took. The roots slowly orbit.
// One SkSL fragment shader, no assets.
//
// Controls:
//   move    pointer adds a local perturbation well (hold to place it)
//   wheel   zoom        C palette        SPACE pause        H hud

const TAU = Math.PI * 2;
const MODE_NAMES = ['rainbow', 'ember', 'gold', 'mono'];

const SRC = `
uniform float2 iResolution;
uniform float2 uWell;     // perturbation centre in world space
uniform float  uWellAmt;  // 0 = pure z^3-1
uniform float  uSpin;     // slow rotation of the root layout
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

vec2 cmul(vec2 a, vec2 b) { return vec2(a.x*b.x - a.y*b.y, a.x*b.y + a.y*b.x); }
vec2 cdiv(vec2 a, vec2 b) {
    float d = max(dot(b, b), 1e-9);
    return vec2(a.x*b.x + a.y*b.y, a.y*b.x - a.x*b.y) / d;
}

vec4 main(vec2 fragCoord) {
    vec2 p = (fragCoord - 0.5 * iResolution) / iResolution.y * (2.0 * uScale);
    vec2 z = p;

    // Newton step for f(z) = z^3 - 1 - well:  z -= f/f'.
    float m = 0.0;
    bool converged = false;
    for (int i = 0; i < 24; i++) {
        vec2 z2 = cmul(z, z);
        vec2 z3 = cmul(z2, z);
        vec2 f = z3 - vec2(1.0, 0.0) - uWell;
        vec2 fp = 3.0 * z2;
        vec2 step = cdiv(f, fp);
        z -= step;
        m = float(i);
        if (dot(step, step) < 1e-8) { converged = true; break; }
    }

    if (!converged) return vec4(0.04, 0.04, 0.05, 1.0);

    // Which root? Compare against the three cube roots of (1 + well).
    vec2 r = vec2(1.0, 0.0);
    vec2 root1 = vec2(cos(uSpin), sin(uSpin));
    vec2 root2 = vec2(cos(uSpin + 2.0943951), sin(uSpin + 2.0943951));
    vec2 root3 = vec2(cos(uSpin + 4.1887902), sin(uSpin + 4.1887902));
    float d1 = distance(z, root1);
    float d2 = distance(z, root2);
    float d3 = distance(z, root3);
    float which = d1 < d2 ? (d1 < d3 ? 0.0 : 2.0) : (d2 < d3 ? 1.0 : 2.0);

    float t = which / 3.0 + m * 0.055 + uHue;
    vec3 col = pal(t);
    col *= 0.55 + 0.45 * exp(-m * 0.18);   // slow-converging edges glow dark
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
let mouseX = 0, mouseY = 0, mouseIn = false, wellOn = false;
let zoom = 1;

function compile() {
    try {
        shader = new RuntimeShader(SRC);
        if (!shader.isValid) console.error('Newton shader invalid: ' + shader.getError());
    } catch (e) {
        console.error('Newton compile threw: ' + e.message);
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
    const scale = 2.2 / zoom;
    const spin = time * 0.12;

    // The well follows the pointer while held; otherwise it idles at centre
    // with a slow pulse so the pattern keeps changing without input.
    let wx = 0, wy = 0, amt = 0.06 * (0.5 + 0.5 * Math.sin(time * 0.4));
    if (wellOn && mouseIn) {
        wx = (mouseX / w - 0.5) * 2 * scale * (w / h);
        wy = (0.5 - mouseY / h) * 2 * scale;
        amt = 0.35;
    }

    if (shader && shader.isValid) {
        shader.setUniform('iResolution', w, h);
        shader.setUniform('uWell', wx, wy);
        shader.setUniform('uWellAmt', amt);
        shader.setUniform('uSpin', spin);
        shader.setUniform('uScale', scale);
        shader.setUniform('uHue', time * 0.03);
        shader.setUniform('uMode', mode);
        shader.drawFullscreen();
    } else {
        ctx.fillStyle = '#0a0a14';
        ctx.fillRect(0, 0, w, h);
        ctx.fillStyle = '#aaccff';
        ctx.font = 'bold 15px monospace';
        ctx.fillText('Newton shader failed to compile', 20, 40);
    }

    if (showHud) drawHud(w, h);
    requestAnimationFrame(frame);
}

// -------------------------------------------------------------------- hud ---
let chipRect = null;

function drawHud(w, h) {
    ctx.save();
    ctx.font = 'bold 13px monospace';
    const title = "NEWTON'S GARDEN";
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
    ctx.fillText('z^3 = 1 · hold to place a well · wheel zoom · C palette · SPACE pause · H hud',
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
    wellOn = true;
});
canvas.addEventListener('mouseup', () => { wellOn = false; });
canvas.addEventListener('mousemove', (e) => {
    mouseX = e.clientX; mouseY = e.clientY; mouseIn = true;
});
canvas.addEventListener('mouseleave', () => { wellOn = false; mouseIn = false; });
canvas.addEventListener('wheel', (e) => {
    zoom *= Math.exp(-e.deltaY * 0.0012);
    zoom = Math.max(0.3, Math.min(40, zoom));
});
canvas.addEventListener('keydown', (e) => {
    const k = (e.key || '').toLowerCase();
    if (k === 'c') mode = (mode + 1) % MODE_NAMES.length;
    else if (k === ' ') paused = !paused;
    else if (k === 'h') showHud = !showHud;
});

// ------------------------------------------------------------------ start ---
console.log("newton — Newton's Garden");
compile();
requestAnimationFrame(frame);