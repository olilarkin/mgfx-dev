// Static Storm — analogue TV static as a living field: per-frame white noise
// gated by a slow "signal envelope" so the storm forms and dissolves in
// patches, with scanlines, a rolling sync bar, horizontal jitter glitches and
// a faint picture hiding underneath. One full-screen SkSL shader; the canvas
// only draws the HUD.
//
// Mouse:  the storm intensifies near the cursor
// Wheel:  storm strength (static amplitude)

console.log('static_storm — Static Storm');

const SRC = `
uniform float2 iResolution;
uniform float iTime;
uniform float2 uMouse;   // pixels; negative when the mouse never moved
uniform float uStrength;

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

vec4 main(vec2 fragCoord){
    float t = iTime;
    float ft = floor(t * 30.0);            // static refreshes at ~30 Hz

    // Horizontal sync jitter: occasional whole-row shifts.
    float jitterRow = hash21(vec2(ft, 7.0));
    float jitter = 0.0;
    if(jitterRow > 0.985){
        jitter = (hash21(vec2(ft, 13.0)) - 0.5) * 60.0;
    }
    vec2 fc = fragCoord + vec2(jitter, 0.0);

    // Per-frame white noise.
    float n = hash21(fc + vec2(ft * 101.0, ft * 71.0));

    // Slow "signal envelope": patches of storm and patches of near-signal.
    float patch = vnoise(fc * 0.004 + vec2(t * 0.20, -t * 0.13));
    float env = smoothstep(0.22, 0.55, patch);

    // Glitch bars: a few horizontal bands where the static bursts.
    float band = hash21(vec2(floor(fc.y * 0.05), ft * 0.37));
    float burst = step(0.93, band);

    // Scanlines and a rolling sync bar.
    float scan = 0.78 + 0.22 * sin(fc.y * 1.7 - t * 8.0);
    float rollPos = fract(fc.y / iResolution.y - t * 0.13);
    float roll = 1.0 - 0.35 * (1.0 - smoothstep(0.0, 0.10, abs(rollPos - 0.5)));

    // Faint picture underneath: drifting diagonal bands.
    float sig = sin((fc.x + fc.y) * 0.02 + t * 2.0) * 0.5 + 0.5;

    float v = n * uStrength * (0.55 + 0.45 * burst);
    v *= env * scan * roll;
    v += sig * 0.14 * env;

    // Storm swells near the cursor.
    if(uMouse.x >= 0.0){
        float d = length(fragCoord - uMouse);
        v *= 1.0 + 0.8 * exp(-d * d / 22500.0);
    }

    vec3 col = vec3(v);
    col *= vec3(0.88, 1.0, 0.94);          // faint phosphor tint
    col += vec3(0.035, 0.045, 0.035);
    vec2 q = fragCoord / iResolution - 0.5;
    col *= 1.0 - 0.35 * dot(q, q);          // CRT vignette
    return vec4(clamp(col, 0.0, 1.0), 1.0);
}
`;

// ------------------------------------------------------------------ state ---

let time = 0;
let lastMs = null;
let mouse = { x: -1, y: -1 };
let strength = 1.0;
let shader = null;
let compileError = null;

// ---------------------------------------------------------------- compile ---

function compile() {
    console.log('Compiling SkSL shaders...');
    try {
        shader = new RuntimeShader(SRC);
        if (!shader.isValid) {
            compileError = String(shader.getError());
            console.error('static_storm: shader invalid: ' + compileError);
        }
    } catch (e) {
        compileError = e.message;
        console.error('static_storm: compile failed: ' + compileError);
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
    ctx.fillText('STATIC STORM  ·  strength ' + strength.toFixed(2), 20, h - 21);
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
        shader.setUniform('uStrength', strength);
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
    mouse.x = e.clientX;
    mouse.y = e.clientY;
});

canvas.addEventListener('wheel', (e) => {
    strength *= e.deltaY > 0 ? 0.9 : 1.1;
    if (strength < 0.2) strength = 0.2;
    if (strength > 1.6) strength = 1.6;
});

// ------------------------------------------------------------------ start ---

compile();
requestAnimationFrame(draw);