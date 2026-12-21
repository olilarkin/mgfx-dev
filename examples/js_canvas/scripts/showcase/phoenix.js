// Phoenix Flight — the phoenix fractal keeps a memory of the previous orbit
// point (z_next = z^2 + c + p*z_prev), giving feathered, filamentary sets that
// slowly morph as p walks. One SkSL fragment shader, no assets.
//
// Controls:
//   move    pointer position nudges c around its walk (hold to steer hard)
//   wheel   zoom        C palette        SPACE pause        H hud

const TAU = Math.PI * 2;
const MODE_NAMES = ['rainbow', 'ember', 'gold', 'mono'];

const SRC = `
uniform float2 iResolution;
uniform float2 uC;
uniform float  uP;        // memory coefficient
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
    // The Phoenix set lives in the plane of the *starting* point: every
    // pixel starts its own orbit at p, with c and the memory term as constants.
    vec2 z = p;
    vec2 zp = p;
    float m = -1.0;
    for (int i = 0; i < 160; i++) {
        // Phoenix iteration with one term of memory.
        vec2 zn = vec2(z.x * z.x - z.y * z.y, 2.0 * z.x * z.y) + uC + uP * zp;
        zp = z;
        z = zn;
        if (dot(z, z) > 256.0) { m = float(i); break; }
    }
    if (m < 0.0) return vec4(0.02, 0.03, 0.03, 1.0);
    float sm = m + 1.0 - log(0.5 * log(dot(z, z))) / 0.6931472;
    vec3 col = pal(sm * 0.05 + uHue);
    col *= 0.85 + 0.15 * sin(sm);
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
let mouseX = 0, mouseY = 0, mouseIn = false, steering = false;
let zoom = 1;

function compile() {
    try {
        shader = new RuntimeShader(SRC);
        if (!shader.isValid) console.error('Phoenix shader invalid: ' + shader.getError());
    } catch (e) {
        console.error('Phoenix compile threw: ' + e.message);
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

    // The memory coefficient breathes between -0.6 and 0.3; c walks a small
    // lissajous near the interesting band. The pointer biases c when held.
    const p = -0.15 + 0.45 * Math.sin(time * 0.13);
    let cx = -0.5 + 0.25 * Math.sin(time * 0.09);
    let cy = 0.55 + 0.2 * Math.cos(time * 0.071);
    if (steering && mouseIn) {
        cx += (mouseX / w - 0.5) * 0.5;
        cy -= (mouseY / h - 0.5) * 0.5;
    }

    if (shader && shader.isValid) {
        shader.setUniform('iResolution', w, h);
        shader.setUniform('uC', cx, cy);
        shader.setUniform('uP', p);
        shader.setUniform('uScale', 1.7 / zoom);
        shader.setUniform('uHue', time * 0.04);
        shader.setUniform('uMode', mode);
        shader.drawFullscreen();
    } else {
        ctx.fillStyle = '#06120f';
        ctx.fillRect(0, 0, w, h);
        ctx.fillStyle = '#77ffcc';
        ctx.font = 'bold 15px monospace';
        ctx.fillText('Phoenix shader failed to compile', 20, 40);
    }

    if (showHud) drawHud(w, h, cx, cy, p);
    requestAnimationFrame(frame);
}

// -------------------------------------------------------------------- hud ---
let chipRect = null;

function drawHud(w, h, cx, cy, p) {
    ctx.save();
    ctx.font = 'bold 13px monospace';
    const title = 'PHOENIX FLIGHT';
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
    ctx.fillText('p = ' + p.toFixed(3) + '  c = ' + cx.toFixed(3) + ' + ' +
        cy.toFixed(3) + 'i' + (steering ? '  [steering]' : ''), 20, h - 30);
    ctx.fillText('hold+move steers c · wheel zoom · C palette · SPACE pause · H hud',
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
    steering = true;
});
canvas.addEventListener('mouseup', () => { steering = false; });
canvas.addEventListener('mousemove', (e) => {
    mouseX = e.clientX; mouseY = e.clientY; mouseIn = true;
});
canvas.addEventListener('mouseleave', () => { steering = false; mouseIn = false; });
canvas.addEventListener('wheel', (e) => {
    zoom *= Math.exp(-e.deltaY * 0.0012);
    zoom = Math.max(0.3, Math.min(60, zoom));
});
canvas.addEventListener('keydown', (e) => {
    const k = (e.key || '').toLowerCase();
    if (k === 'c') mode = (mode + 1) % MODE_NAMES.length;
    else if (k === ' ') paused = !paused;
    else if (k === 'h') showHud = !showHud;
});

// ------------------------------------------------------------------ start ---
console.log('phoenix — Phoenix Flight');
compile();
requestAnimationFrame(frame);