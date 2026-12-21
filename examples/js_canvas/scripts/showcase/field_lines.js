// Field Lines — four point charges (three drifting, one under the cursor)
// render their potential as glowing equipotential lines: the iso-contours of
// V = sum q/r tighten around each charge and stretch into bridges where
// opposite signs pull at each other. One full-screen SkSL shader; the canvas
// only draws the HUD.
//
// Mouse:  drags the fourth (positive) charge around

console.log('field_lines — Charge Equipotentials');

const SRC = `
uniform float2 iResolution;
uniform float iTime;
uniform float2 uMouse;   // pixels; negative when the mouse never moved

const float TAU = 6.2831853;

float hash21(vec2 p){
    return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453);
}

vec4 main(vec2 fragCoord){
    vec2 p = (fragCoord - 0.5 * iResolution) / min(iResolution.x, iResolution.y);
    float px = 1.0 / min(iResolution.x, iResolution.y);
    float t = iTime * 0.35;

    // Charges: q, position. Three drift on slow orbits; the fourth follows
    // the mouse (or rests off-screen when the mouse never moved).
    vec2 c0 = vec2(sin(t * 0.7) * 0.45, cos(t * 0.5) * 0.35);
    vec2 c1 = vec2(cos(t * 0.6 + 2.0) * 0.5, sin(t * 0.8 + 1.0) * 0.4);
    vec2 c2 = vec2(sin(t * 0.4 + 4.0) * 0.3, cos(t * 0.9 + 3.0) * 0.5);
    vec2 c3 = vec2(0.0);
    float q3 = 0.0;
    if(uMouse.x >= 0.0){
        c3 = (uMouse - 0.5 * iResolution) / min(iResolution.x, iResolution.y);
        q3 = 1.1;
    }

    // Potential V = sum q/r (softened) and its analytic gradient, so the
    // contour width can follow the local steepness instead of blowing up
    // near the charges.
    float V = 0.0;
    vec2 gV = vec2(0.0);
    float glowPos = 0.0;
    float glowNeg = 0.0;

    vec2 d0 = p - c0;
    float r0 = length(d0) + 0.03;
    V += 1.0 / r0;
    gV += -d0 / (r0 * r0 * r0);
    glowPos += exp(-r0 * r0 * 90.0);

    vec2 d1 = p - c1;
    float r1 = length(d1) + 0.03;
    V += -1.2 / r1;
    gV += 1.2 * d1 / (r1 * r1 * r1);
    glowNeg += exp(-r1 * r1 * 90.0);

    vec2 d2 = p - c2;
    float r2 = length(d2) + 0.03;
    V += 0.8 / r2;
    gV += -0.8 * d2 / (r2 * r2 * r2);
    glowPos += exp(-r2 * r2 * 90.0);

    if(q3 != 0.0){
        vec2 d3 = p - c3;
        float r3 = length(d3) + 0.03;
        V += q3 / r3;
        gV += -q3 * d3 / (r3 * r3 * r3);
        glowPos += exp(-r3 * r3 * 90.0);
    }

    // Equipotential lines: iso-contours of log|V|, spaced evenly in the 1/r
    // falloff. The contour coordinate lv moves by |grad lv| * px per pixel,
    // with |grad log|V|| = |grad V| / |V| — so the smoothstep width follows
    // the local steepness and the lines stay one-ish pixel wide everywhere.
    float aV = abs(V) + 1e-3;
    float lv = log(aV) * 1.6;
    float glv = length(gV) / aV * 1.6;
    float w = clamp(glv * px * 1.1, 0.015, 0.30);
    float dist = abs(fract(lv) - 0.5);              // 0.5 on a contour
    float line = smoothstep(0.5 - w, 0.5, dist);    // bright ON the contour
    line *= smoothstep(0.02, 0.20, aV);             // fade out at the nodal set

    // Colour: positive potential warms, negative cools.
    float sgn = V >= 0.0 ? 1.0 : -1.0;
    float strength = clamp(aV * 0.5, 0.0, 1.0);
    vec3 warm = vec3(1.00, 0.55, 0.15);
    vec3 cool = vec3(0.25, 0.60, 1.00);
    vec3 lineCol = mix(cool, warm, step(0.0, sgn));
    vec3 col = vec3(0.02, 0.02, 0.05);
    col += lineCol * 0.10 * strength;               // faint field tint
    col += lineCol * line * (0.35 + 0.65 * strength);
    col += warm * glowPos * 1.2;
    col += cool * glowNeg * 1.2;

    // Vignette + grain.
    vec2 q = fragCoord / iResolution - 0.5;
    col *= 1.0 - 0.45 * dot(q, q);
    col += (hash21(fragCoord + fract(iTime) * 43.0) - 0.5) * 0.02;
    return vec4(clamp(col, 0.0, 1.0), 1.0);
}
`;

// ------------------------------------------------------------------ state ---

let time = 0;
let lastMs = null;
let mouse = { x: -1, y: -1 };
let shader = null;
let compileError = null;

// ---------------------------------------------------------------- compile ---

function compile() {
    console.log('Compiling SkSL shaders...');
    try {
        shader = new RuntimeShader(SRC);
        if (!shader.isValid) {
            compileError = String(shader.getError());
            console.error('field_lines: shader invalid: ' + compileError);
        }
    } catch (e) {
        compileError = e.message;
        console.error('field_lines: compile failed: ' + compileError);
    }
    console.log('Shaders compiled: ' + (compileError ? '0/1' : '1/1'));
}

// ------------------------------------------------------------------- hud ----

function drawHud() {
    const w = canvas.width, h = canvas.height;
    ctx.save();
    ctx.globalAlpha = 0.65;
    ctx.fillStyle = '#000000';
    ctx.fillRect(10, h - 40, Math.min(420, w - 20), 30);
    ctx.globalAlpha = 1;
    ctx.font = 'bold 13px monospace';
    ctx.fillStyle = '#ffffff';
    ctx.fillText('FIELD LINES  ·  the cursor drags a charge', 20, h - 21);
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
    mouse.x = e.clientX;
    mouse.y = e.clientY;
});

// ------------------------------------------------------------------ start ---

compile();
requestAnimationFrame(draw);