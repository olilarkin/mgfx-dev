// Topo Map — a fbm height field rendered as a survey map: hypsometric
// tinting by altitude, hillshading from the field's gradient, and contour
// lines drawn with analytic anti-aliasing (the line width follows the local
// gradient, so contours stay crisp instead of aliasing on steep slopes).
// One full-screen SkSL shader; the canvas only draws the HUD.
//
// Mouse:  moves the sun (the hillshade direction follows the cursor)

console.log('topo_map — Contour Survey');

const SRC = `
uniform float2 iResolution;
uniform float iTime;
uniform float2 uMouse;   // normalised 0..1; sun direction by default

float hash21(vec2 p){
    return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453);
}

float vnoise(vec2 p){
    vec2 i = floor(p);
    vec2 f = fract(p);
    vec2 u = f * f * (3.0 - 2.0 * f);
    float a = hash21(i);
    float b = hash21(i + vec2(1.0, 0.0));
    float c = hash21(i + vec2(0.0, 1.0));
    float d = hash21(i + vec2(1.0, 1.0));
    return mix(mix(a, b, u.x), mix(c, d, u.x), u.y);
}

float fbm(vec2 p){
    float v = 0.0;
    float a = 0.5;
    for(int k = 0; k < 5; k++){
        v += a * vnoise(p);
        p = p * 2.03 + vec2(17.3, 9.1);
        a *= 0.5;
    }
    return v;
}

float height(vec2 p){
    return fbm(p * 3.0 + vec2(iTime * 0.03, -iTime * 0.02));
}

vec4 main(vec2 fragCoord){
    vec2 p = (fragCoord - 0.5 * iResolution) / min(iResolution.x, iResolution.y);
    float px = 1.0 / min(iResolution.x, iResolution.y);   // one pixel in field units

    float h = height(p);

    // Numerical gradient (central differences) — reused for hillshade and
    // for the analytic contour anti-aliasing width.
    float e = px * 1.5;
    float hx = height(p + vec2(e, 0.0)) - height(p - vec2(e, 0.0));
    float hy = height(p + vec2(0.0, e)) - height(p - vec2(0.0, e));
    vec2 grad = vec2(hx, hy) / (2.0 * e);

    // Hypsometric tint: water -> sand -> grass -> rock -> snow.
    vec3 water = vec3(0.10, 0.28, 0.42);
    vec3 sand  = vec3(0.80, 0.72, 0.48);
    vec3 grass = vec3(0.36, 0.52, 0.28);
    vec3 rock  = vec3(0.48, 0.42, 0.38);
    vec3 snow  = vec3(0.92, 0.92, 0.90);
    float hh = clamp(h, 0.0, 1.0);
    vec3 col = water;
    col = mix(col, sand,  smoothstep(0.34, 0.40, hh));
    col = mix(col, grass, smoothstep(0.42, 0.52, hh));
    col = mix(col, rock,  smoothstep(0.58, 0.70, hh));
    col = mix(col, snow,  smoothstep(0.78, 0.90, hh));

    // Hillshade: light direction from the mouse (default upper-left).
    vec2 lightDir = normalize(vec2(uMouse.x - 0.5, uMouse.y - 0.5) + vec2(-0.35, -0.35));
    float slope = dot(normalize(-grad + vec2(1e-5)), lightDir);
    col *= 0.75 + 0.45 * clamp(slope * 0.5 + 0.5, 0.0, 1.0);

    // Contours at fixed height steps, anti-aliased analytically: the contour
    // coordinate is h * levels; its per-pixel change is |grad h| * levels * px,
    // so the smoothstep width follows the local steepness.
    float levels = 14.0;
    float cc = h * levels;
    float dist = abs(fract(cc) - 0.5);              // 0.5 on a contour
    float gradMag = length(grad) * levels * px;
    float w = clamp(gradMag * 0.75, 0.02, 0.45);
    float line = 1.0 - smoothstep(0.5 - w, 0.5, dist);
    // Index contour every 5th level, drawn heavier.
    float idx = mod(floor(cc + 0.5), 5.0);
    float isIndex = step(0.5, idx) * step(idx, 0.5 + 1e-3);
    float wIdx = clamp(gradMag * 1.6, 0.03, 0.45);
    float lineIdx = 1.0 - smoothstep(0.5 - wIdx, 0.5, dist);
    line = max(line * 0.55, lineIdx * isIndex);

    col = mix(col, vec3(0.15, 0.10, 0.06), line * 0.8);

    // Paper grain + vignette.
    col += (hash21(fragCoord) - 0.5) * 0.02;
    vec2 q = fragCoord / iResolution - 0.5;
    col *= 1.0 - 0.30 * dot(q, q);
    return vec4(clamp(col, 0.0, 1.0), 1.0);
}
`;

// ------------------------------------------------------------------ state ---

let time = 0;
let lastMs = null;
let mouse = { x: 0.2, y: 0.2 };   // sun starts upper-left
let shader = null;
let compileError = null;

// ---------------------------------------------------------------- compile ---

function compile() {
    console.log('Compiling SkSL shaders...');
    try {
        shader = new RuntimeShader(SRC);
        if (!shader.isValid) {
            compileError = String(shader.getError());
            console.error('topo_map: shader invalid: ' + compileError);
        }
    } catch (e) {
        compileError = e.message;
        console.error('topo_map: compile failed: ' + compileError);
    }
    console.log('Shaders compiled: ' + (compileError ? '0/1' : '1/1'));
}

// ------------------------------------------------------------------- hud ----

function drawHud() {
    const w = canvas.width, h = canvas.height;
    ctx.save();
    ctx.globalAlpha = 0.65;
    ctx.fillStyle = '#000000';
    ctx.fillRect(10, h - 40, Math.min(400, w - 20), 30);
    ctx.globalAlpha = 1;
    ctx.font = 'bold 13px monospace';
    ctx.fillStyle = '#ffffff';
    ctx.fillText('TOPO MAP  ·  mouse moves the sun', 20, h - 21);
    ctx.restore();
}

// ------------------------------------------------------------------ frame ---

function draw() {
    const nowMs = performance.now();
    if (lastMs === null) lastMs = nowMs;
    let dt = (nowMs - lastMs) / 1000;
    lastMs = nowMs;
    if (dt < 0) dt = 0;
    if (dt > 0.05) dt = 0.05;
    time += dt;

    const w = canvas.width, h = canvas.height;
    if (shader && shader.isValid) {
        shader.setUniform('iResolution', w, h);
        shader.setUniform('iTime', time);
        shader.setUniform('uMouse', mouse.x, mouse.y);
        shader.drawFullscreen();
    } else {
        ctx.fillStyle = '#14060a';
        ctx.fillRect(0, 0, w, h);
        ctx.fillStyle = '#ff7b7b';
        ctx.font = 'bold 15px monospace';
        ctx.fillText('shader compile error', 20, 40);
        ctx.font = '12px monospace';
        ctx.fillStyle = '#cccccc';
        ctx.fillText(String(compileError || 'unknown').slice(0, 90), 20, 62);
    }
    drawHud();
    requestAnimationFrame(draw);
}

// ----------------------------------------------------------------- events ---

canvas.addEventListener('mousemove', (e) => {
    mouse.x = e.clientX / Math.max(1, canvas.width);
    mouse.y = e.clientY / Math.max(1, canvas.height);
});

// ------------------------------------------------------------------ start ---

compile();
requestAnimationFrame(draw);