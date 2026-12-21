// SDF Garden — a field of signed-distance primitives (circles, capsules,
// boxes, stars) blended with smooth min/max, growing, swaying and blooming
// on their own clock. Pure SkSL; analytic AA via smoothstep on the distance.
//
// Controls:
//   move    pointer bends the sway (wind) of the whole garden
//   wheel   zoom        C palette        SPACE pause        H hud

const TAU = Math.PI * 2;
const MODE_NAMES = ['meadow', 'dusk', 'ice', 'mono'];

const SRC = `
uniform float2 iResolution;
uniform float  uTime;
uniform float  uWind;     // -1..1 pointer-driven sway
uniform float  uScale;
uniform float  uMode;

float smin(float a, float b, float k) {
    float h = clamp(0.5 + 0.5 * (b - a) / k, 0.0, 1.0);
    return mix(b, a, h) - k * h * (1.0 - h);
}

float sdCircle(vec2 p, float r) { return length(p) - r; }

float sdSeg(vec2 p, vec2 a, vec2 b, float r) {
    vec2 pa = p - a, ba = b - a;
    float h = clamp(dot(pa, ba) / max(dot(ba, ba), 1e-6), 0.0, 1.0);
    return length(pa - ba * h) - r;
}

float sdBox(vec2 p, vec2 b, float r) {
    vec2 q = abs(p) - b;
    return length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - r;
}

float sdStar5(vec2 p, float r) {
    // 5-point star via radial modulation of a circle.
    float a = atan(p.y, p.x);
    float k = 0.8 + 0.2 * cos(5.0 * a);
    return length(p) - r * k;
}

vec3 bgCol(vec3 top, vec3 bot, vec2 uv) { return mix(bot, top, uv.y); }

vec3 pal(float t, float mode) {
    if (mode > 2.5) return vec3(fract(t));
    if (mode > 1.5) return 0.5 + 0.5 * cos(6.2831853 * (t + vec3(0.6, 0.7, 0.9)));
    if (mode > 0.5) return 0.5 + 0.5 * cos(6.2831853 * (t + vec3(0.0, 0.3, 0.55)));
    return 0.5 + 0.5 * cos(6.2831853 * (t + vec3(0.25, 0.5, 0.6)));
}

vec4 main(vec2 fragCoord) {
    vec2 uv = fragCoord / iResolution;
    vec2 p = (fragCoord - 0.5 * iResolution) / iResolution.y * (2.0 * uScale);

    float sway = sin(uTime * 0.8 + p.x * 2.0) * 0.06 + uWind * 0.12;

    // ----- field: a row of stems with blooms, plus drifting orbs -----
    float d = 1e9;
    float hue = 0.0;

    for (int i = 0; i < 7; i++) {
        float fi = float(i);
        float x = (fi - 3.0) * 0.42;
        float hgt = 0.55 + 0.25 * sin(fi * 2.4 + uTime * 0.5);
        float lean = sway * (1.0 + 0.3 * sin(fi * 1.7));
        vec2 base = vec2(x, -0.9);
        vec2 tip = base + vec2(lean * hgt, hgt);
        float stem = sdSeg(p, base, tip, 0.018);
        float bloom = sdCircle(p - tip, 0.07 + 0.03 * sin(uTime * 1.3 + fi));
        float leaf = sdSeg(p, base + vec2(0.0, hgt * 0.45),
                                base + vec2(0.14 * sign(lean + 0.2) + lean, hgt * 0.6), 0.012);
        float dd = smin(smin(stem, bloom, 0.05), leaf, 0.03);
        if (dd < d) { d = dd; hue = fi / 7.0 + uTime * 0.02; }
        d = smin(d, dd, 0.04);
    }

    // Drifting orbs in the sky.
    for (int i = 0; i < 5; i++) {
        float fi = float(i);
        vec2 o = vec2(sin(uTime * 0.3 + fi * 2.1) * 1.2,
                      0.35 + 0.4 * cos(uTime * 0.23 + fi * 1.3));
        float orb = sdCircle(p - o, 0.05 + 0.02 * sin(uTime + fi));
        float dd = smin(d, orb, 0.1);
        if (orb < d) hue = 0.5 + fi / 5.0;
        d = dd;
    }

    // A star that slowly turns overhead.
    vec2 sp = p - vec2(0.0, 0.75);
    float ca = cos(uTime * 0.4), sa = sin(uTime * 0.4);
    sp = vec2(ca * sp.x - sa * sp.y, sa * sp.x + ca * sp.y);
    float star = sdStar5(sp, 0.16);
    d = smin(d, star, 0.06);

    // ----- colour -----
    vec3 top = pal(0.62 + uMode * 0.05, uMode) * 0.25;
    vec3 bot = pal(0.10, uMode) * 0.18;
    vec3 col = bgCol(top, bot, uv);

    float aa = 2.0 / iResolution.y * (2.0 * uScale);   // ~2px in world units
    float fill = 1.0 - smoothstep(-aa, aa, d);
    vec3 shape = pal(hue, uMode);
    // Rim light just outside the surface.
    float rim = smoothstep(aa * 6.0, 0.0, abs(d)) * 0.5;
    col = mix(col, shape, fill);
    col += pal(hue + 0.15, uMode) * rim * (1.0 - fill);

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
let wind = 0;
let zoom = 1;

function compile() {
    try {
        shader = new RuntimeShader(SRC);
        if (!shader.isValid) console.error('SDF Garden shader invalid: ' + shader.getError());
    } catch (e) {
        console.error('SDF Garden compile threw: ' + e.message);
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
    // Pointer x position steers the wind; it eases toward the target.
    const target = mouseIn ? (mouseX / w) * 2 - 1 : 0.3 * Math.sin(time * 0.3);
    wind += (target - wind) * Math.min(1, dt * 3);

    if (shader && shader.isValid) {
        shader.setUniform('iResolution', w, h);
        shader.setUniform('uTime', time);
        shader.setUniform('uWind', wind);
        shader.setUniform('uScale', 1.1 / zoom);
        shader.setUniform('uMode', mode);
        shader.drawFullscreen();
    } else {
        ctx.fillStyle = '#08140c';
        ctx.fillRect(0, 0, w, h);
        ctx.fillStyle = '#88ffaa';
        ctx.font = 'bold 15px monospace';
        ctx.fillText('SDF Garden shader failed to compile', 20, 40);
    }

    if (showHud) drawHud(w, h);
    requestAnimationFrame(frame);
}

// -------------------------------------------------------------------- hud ---
let chipRect = null;

function drawHud(w, h) {
    ctx.save();
    ctx.font = 'bold 13px monospace';
    const title = 'SDF GARDEN';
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
    ctx.fillText('move steers the wind · wheel zoom · C palette · SPACE pause · H hud',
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
});
canvas.addEventListener('mousemove', (e) => {
    mouseX = e.clientX; mouseY = e.clientY; mouseIn = true;
});
canvas.addEventListener('mouseleave', () => { mouseIn = false; });
canvas.addEventListener('wheel', (e) => {
    zoom *= Math.exp(-e.deltaY * 0.0012);
    zoom = Math.max(0.4, Math.min(6, zoom));
});
canvas.addEventListener('keydown', (e) => {
    const k = (e.key || '').toLowerCase();
    if (k === 'c') mode = (mode + 1) % MODE_NAMES.length;
    else if (k === ' ') paused = !paused;
    else if (k === 'h') showHud = !showHud;
});

// ------------------------------------------------------------------ start ---
console.log('sdf_garden — SDF Garden');
compile();
requestAnimationFrame(frame);