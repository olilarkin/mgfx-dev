// Halftone Noise — a print-shop halftone screen where every dot's size is
// driven by an animated fbm field: the tone rolls across the page like ink
// soaking through paper. Dots swell near the cursor. One full-screen SkSL
// shader; the canvas only draws the HUD.
//
// Mouse:  dots swell around the cursor
// Wheel:  screen frequency (dot pitch)

console.log('halftone_noise — Halftone Field');

const SRC = `
uniform float2 iResolution;
uniform float iTime;
uniform float2 uMouse;   // pixels; negative when the mouse never moved
uniform float uPitch;    // dot pitch in pixels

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
    for(int k = 0; k < 4; k++){
        v += a * vnoise(p);
        p = p * 2.03 + vec2(17.3, 9.1);
        a *= 0.5;
    }
    return v;
}

vec4 main(vec2 fragCoord){
    float t = iTime;

    // Halftone grid: distance to the nearest cell centre, rotated 15 degrees
    // like a real screen. Dot radius follows the tone; the edge is smoothed
    // over one pixel analytically (the radius changes by at most ~0.5 px per
    // pixel of distance near the rim, so a fixed 0.06 of the pitch works).
    float ca = cos(0.26), sa = sin(0.26);
    vec2 g = vec2(ca * fragCoord.x - sa * fragCoord.y,
                  sa * fragCoord.x + ca * fragCoord.y) / uPitch;
    vec2 cell = floor(g);
    vec2 local = fract(g) - 0.5;
    float d = length(local);

    // Per-cell tone: sample the field at the cell centre (unrotated back to
    // screen space) so each dot is one solid value — a true halftone, not a
    // per-pixel dither. Two drifting fbm layers beat against each other.
    vec2 cpx = (cell + 0.5) * uPitch;
    float cca = cos(-0.26), csa = sin(-0.26);
    vec2 fcp = vec2(cca * cpx.x - csa * cpx.y, csa * cpx.x + cca * cpx.y);
    vec2 fp2 = fcp / 220.0;
    float tn = fbm(fp2 + vec2(t * 0.10, -t * 0.06));
    float tn2 = fbm(fp2 * 1.7 - vec2(t * 0.05, t * 0.09) + 31.7);
    float ctone = clamp(tn * 0.80 + tn2 * 0.50 - 0.22, 0.0, 1.0);
    if(uMouse.x >= 0.0){
        float dm = length(cpx - uMouse);
        ctone = clamp(ctone + 0.45 * exp(-dm * dm / 16900.0), 0.0, 1.0);
    }
    float radius = sqrt(ctone) * 0.68;      // area ~ tone, classic halftone rule

    float dotMask = 1.0 - smoothstep(radius - 0.06, radius + 0.06, d);

    // Two inks: warm paper, deep blue-black dots; a second magenta screen
    // offset by a third of the pitch gives the print a rosette shimmer.
    vec3 paper = vec3(0.93, 0.89, 0.80);
    vec3 ink   = vec3(0.10, 0.12, 0.30);
    vec3 col = mix(paper, ink, dotMask);

    vec2 g2 = g + vec2(0.333, 0.333);
    vec2 cell2 = floor(g2);
    vec2 local2 = fract(g2) - 0.5;
    float d2 = length(local2);
    vec2 cpx2 = (cell2 + 0.5) * uPitch;
    vec2 fcp2 = vec2(cca * cpx2.x - csa * cpx2.y, csa * cpx2.x + cca * cpx2.y) / 220.0;
    float tn3 = fbm(fcp2 + vec2(-t * 0.07, t * 0.05) + 77.3);
    float radius2 = sqrt(clamp(tn3, 0.0, 1.0)) * 0.40;
    float dot2 = 1.0 - smoothstep(radius2 - 0.06, radius2 + 0.06, d2);
    col = mix(col, vec3(0.65, 0.15, 0.35), dot2 * 0.55);

    // Paper grain + vignette.
    col += (hash21(fragCoord) - 0.5) * 0.03;
    vec2 q = fragCoord / iResolution - 0.5;
    col *= 1.0 - 0.30 * dot(q, q);
    return vec4(clamp(col, 0.0, 1.0), 1.0);
}
`;

// ------------------------------------------------------------------ state ---

let time = 0;
let lastMs = null;
let mouse = { x: -1, y: -1 };
let pitch = 11.0;
let shader = null;
let compileError = null;

// ---------------------------------------------------------------- compile ---

function compile() {
    console.log('Compiling SkSL shaders...');
    try {
        shader = new RuntimeShader(SRC);
        if (!shader.isValid) {
            compileError = String(shader.getError());
            console.error('halftone_noise: shader invalid: ' + compileError);
        }
    } catch (e) {
        compileError = e.message;
        console.error('halftone_noise: compile failed: ' + compileError);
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
    ctx.fillText('HALFTONE FIELD  ·  pitch ' + pitch.toFixed(1) + 'px', 20, h - 21);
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
        shader.setUniform('uPitch', pitch);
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
    pitch *= e.deltaY > 0 ? 0.92 : 1.08;
    if (pitch < 6) pitch = 6;
    if (pitch > 24) pitch = 24;
});

// ------------------------------------------------------------------ start ---

compile();
requestAnimationFrame(draw);