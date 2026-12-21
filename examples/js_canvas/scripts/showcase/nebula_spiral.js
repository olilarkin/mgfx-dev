// Nebula Spiral — a log-spiral coordinate is bent by fbm noise and coloured
// by density, so the arms wind, fold and glow like a galaxy forming. A hash
// star field sits behind it. One full-screen SkSL shader; the canvas only
// draws the HUD.
//
// Mouse:  tilts the spiral's winding (the arms tighten or loosen)

console.log('nebula_spiral — Spiral Nebula');

const SRC = `
uniform float2 iResolution;
uniform float iTime;
uniform float2 uMouse;   // normalised 0..1; 0.5,0.5 by default

const float TAU = 6.2831853;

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
    float t = iTime * 0.12;

    float r = max(length(p), 0.02);
    float a = atan(p.y, p.x);

    // Log-spiral coordinate: angle plus a log-radius term. The mouse loosens
    // or tightens the winding; the whole thing rotates slowly.
    float wind = 2.2 + (uMouse.y - 0.5) * 3.0;
    float spiral = a + log(r) * wind - t * 2.0;

    // Sample the noise in spiral-friendly coordinates so the arms fold.
    vec2 np = vec2(spiral * 0.9, log(r) * 3.0 - t);
    float n = fbm(np * 1.6 + vec2(t * 0.4, 0.0));
    float n2 = fbm(np * 3.4 - vec2(0.0, t * 0.6));

    // Density: arms are brightest along the spiral ridge, fading outward.
    float ridge = pow(0.5 + 0.5 * sin(spiral * 2.0 + n * 4.0), 2.0);
    float density = ridge * (0.35 + 0.65 * n) * (1.0 - smoothstep(0.15, 0.85, r));
    density += 0.25 * n2 * (1.0 - smoothstep(0.0, 0.6, r));

    // Colour ramp: deep violet -> magenta -> warm core.
    vec3 c0 = vec3(0.05, 0.02, 0.12);
    vec3 c1 = vec3(0.45, 0.10, 0.45);
    vec3 c2 = vec3(1.00, 0.65, 0.35);
    vec3 col = mix(c0, c1, clamp(density * 1.6, 0.0, 1.0));
    col = mix(col, c2, pow(clamp(density - 0.55, 0.0, 1.0), 2.0) * 1.6);

    // Bright core.
    col += vec3(1.0, 0.85, 0.6) * exp(-r * r * 55.0) * 0.9;

    // Star field behind: sparse hash points, twinkling on their own phase.
    vec2 sg = floor(fragCoord / 3.0);
    float sh = hash21(sg);
    if(sh > 0.994){
        float tw = 0.5 + 0.5 * sin(iTime * (1.0 + sh * 4.0) + sh * 90.0);
        vec2 sp = fract(fragCoord / 3.0) - 0.5;
        float star = (1.0 - smoothstep(0.0, 0.35, length(sp))) * tw;
        col += vec3(0.9, 0.95, 1.0) * star * (1.0 - clamp(density, 0.0, 1.0));
    }

    col *= 1.0 - 0.35 * dot(p, p) * 0.5;
    // Grain: breaks up 8-bit banding in the smooth gradients.
    col += (hash21(fragCoord + fract(iTime) * 61.0) - 0.5) * 0.02;
    return vec4(clamp(col, 0.0, 1.0), 1.0);
}
`;

// ------------------------------------------------------------------ state ---

let time = 0;
let lastMs = null;
let mouse = { x: 0.5, y: 0.5 };
let shader = null;
let compileError = null;

// ---------------------------------------------------------------- compile ---

function compile() {
    console.log('Compiling SkSL shaders...');
    try {
        shader = new RuntimeShader(SRC);
        if (!shader.isValid) {
            compileError = String(shader.getError());
            console.error('nebula_spiral: shader invalid: ' + compileError);
        }
    } catch (e) {
        compileError = e.message;
        console.error('nebula_spiral: compile failed: ' + compileError);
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
    ctx.fillText('NEBULA SPIRAL  ·  mouse up/down winds the arms', 20, h - 21);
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