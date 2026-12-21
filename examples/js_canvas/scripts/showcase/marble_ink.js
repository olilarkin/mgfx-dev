// Marble Ink — domain-warped fbm, the classic "ink in water" marble.
// The coordinate is fed through two rounds of noise-driven warping, so the
// bands fold into each other like dye stirred with a spoon. One full-screen
// SkSL shader; the canvas only draws the HUD.
//
// Mouse:  steers the warp (the ink leans toward the cursor)
// Wheel:  zooms the marble (0.6x .. 2.2x)

console.log('marble_ink — Domain-Warped Ink');

const SRC = `
uniform float2 iResolution;
uniform float iTime;
uniform float2 uMouse;   // normalised 0..1
uniform float uScale;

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

vec4 main(vec2 fragCoord){
    vec2 p = (fragCoord - 0.5 * iResolution) / min(iResolution.x, iResolution.y);
    p /= uScale;
    float t = iTime * 0.08;
    vec2 m = (uMouse - 0.5) * 0.9;

    // Two rounds of domain warping: q bends the first octave pair, r bends
    // q, and the final fbm is sampled through r.
    vec2 q = vec2(fbm(p * 2.0 + vec2(0.0, 0.0) + t),
                  fbm(p * 2.0 + vec2(5.2, 1.3) - t));
    vec2 r = vec2(fbm(p * 2.0 + 3.0 * q + vec2(1.7, 9.2) + 1.5 * t + m.x),
                  fbm(p * 2.0 + 3.0 * q + vec2(8.3, 2.8) - 1.3 * t + m.y));
    float f = fbm(p * 2.0 + 3.2 * r);

    // Ink palette: deep indigo water, teal mid-band, warm paper highlights.
    vec3 deep  = vec3(0.03, 0.08, 0.16);
    vec3 mid   = vec3(0.06, 0.36, 0.42);
    vec3 paper = vec3(0.88, 0.80, 0.62);
    vec3 col = mix(deep, mid, smoothstep(0.20, 0.60, f));
    col = mix(col, paper, smoothstep(0.55, 0.85, f) * (0.35 + 0.65 * length(q) * 0.5));

    // Paper grain so flat regions are not perfectly smooth.
    col += (hash21(fragCoord + fract(t) * 91.0) - 0.5) * 0.035;
    col *= 1.0 - 0.30 * dot(p * uScale, p * uScale) * 0.6;
    return vec4(clamp(col, 0.0, 1.0), 1.0);
}
`;

// ------------------------------------------------------------------ state ---

let time = 0;
let lastMs = null;
let mouse = { x: 0.5, y: 0.5 };
let scale = 1.0;
let shader = null;
let compileError = null;

// ---------------------------------------------------------------- compile ---

function compile() {
    console.log('Compiling SkSL shaders...');
    try {
        shader = new RuntimeShader(SRC);
        if (!shader.isValid) {
            compileError = String(shader.getError());
            console.error('marble_ink: shader invalid: ' + compileError);
        }
    } catch (e) {
        compileError = e.message;
        console.error('marble_ink: compile failed: ' + compileError);
    }
    console.log('Shaders compiled: ' + (compileError ? '0/1' : '1/1'));
}

// ------------------------------------------------------------------- hud ----

function drawHud() {
    const w = canvas.width, h = canvas.height;
    ctx.save();
    ctx.globalAlpha = 0.65;
    ctx.fillStyle = '#000000';
    ctx.fillRect(10, h - 40, Math.min(380, w - 20), 30);
    ctx.globalAlpha = 1;
    ctx.font = 'bold 13px monospace';
    ctx.fillStyle = '#ffffff';
    ctx.fillText('MARBLE INK  ·  zoom ' + scale.toFixed(2) + 'x', 20, h - 21);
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
        shader.setUniform('uScale', scale);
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

canvas.addEventListener('wheel', (e) => {
    scale *= e.deltaY > 0 ? 0.92 : 1.08;
    if (scale < 0.6) scale = 0.6;
    if (scale > 2.2) scale = 2.2;
});

// ------------------------------------------------------------------ start ---

compile();
requestAnimationFrame(draw);