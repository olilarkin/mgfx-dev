// Caustics — the classic iterative sine-fold caustic pattern, as seen through
// a pool floor: light refracted by a rippling surface converges into bright
// nets that crawl and re-form. One full-screen SkSL shader; the canvas only
// draws the HUD.
//
// Mouse:  pans the pool (the caustic net follows the cursor's offset)
// Wheel:  zooms the water surface

console.log('caustics — Water Caustics');

const SRC = `
uniform float2 iResolution;
uniform float iTime;
uniform float2 uOffset;  // pool pan, in caustic units
uniform float uScale;

const float TAU = 6.2831853;

// Iterative interference: each round folds the point through a sine field and
// accumulates 1/length of the folded offset. The near-singular denominators
// are clamped so nothing divides by zero.
float caustic(vec2 uv, float t){
    vec2 p = mod(uv * TAU, TAU) - 250.0;
    vec2 i = p;
    float c = 1.0;
    float inten = 0.005;
    for(int n = 0; n < 5; n++){
        float fn = float(n);
        float tt = t * (1.0 - (3.0 / (fn + 1.0)));
        i = p + vec2(cos(tt - i.x) + sin(tt + i.y),
                     sin(tt - i.y) + cos(tt + i.x));
        float sx = sin(i.x + tt);
        float sy = cos(i.y + tt);
        if(abs(sx) < 1e-4) sx = 1e-4;
        if(abs(sy) < 1e-4) sy = 1e-4;
        c += 1.0 / length(vec2(p.x / (sx / inten), p.y / (sy / inten)));
    }
    c /= 5.0;
    c = 1.17 - pow(c, 1.4);
    return pow(abs(c), 8.0);
}

vec4 main(vec2 fragCoord){
    vec2 uv = fragCoord / iResolution;
    vec2 p = uv * uScale + uOffset;
    float t = iTime * 0.55 + 23.0;

    float c = caustic(p, t);
    c = clamp(c, 0.0, 1.0);

    // Deep water gradient with the caustic net floating on top, plus a hint
    // of depth darkening toward the bottom of the pool.
    vec3 deepTop = vec3(0.02, 0.10, 0.18);
    vec3 deepBot = vec3(0.01, 0.05, 0.10);
    vec3 col = mix(deepTop, deepBot, uv.y);
    vec3 net = vec3(0.35, 0.85, 0.95);
    col += net * c * 0.9;
    col += vec3(1.0) * pow(c, 3.0) * 0.35;   // hot cores
    col *= 1.0 - 0.25 * length(uv - 0.5);
    return vec4(clamp(col, 0.0, 1.0), 1.0);
}
`;

// ------------------------------------------------------------------ state ---

let time = 0;
let lastMs = null;
let offset = { x: 0, y: 0 };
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
            console.error('caustics: shader invalid: ' + compileError);
        }
    } catch (e) {
        compileError = e.message;
        console.error('caustics: compile failed: ' + compileError);
    }
    console.log('Shaders compiled: ' + (compileError ? '0/1' : '1/1'));
}

// ------------------------------------------------------------------- hud ----

function drawHud() {
    const w = canvas.width, h = canvas.height;
    ctx.save();
    ctx.globalAlpha = 0.65;
    ctx.fillStyle = '#000000';
    ctx.fillRect(10, h - 40, Math.min(360, w - 20), 30);
    ctx.globalAlpha = 1;
    ctx.font = 'bold 13px monospace';
    ctx.fillStyle = '#ffffff';
    ctx.fillText('CAUSTICS  ·  zoom ' + scale.toFixed(2) + 'x', 20, h - 21);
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
        shader.setUniform('uOffset', offset.x, offset.y);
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
    // Pan by a small amount around the centre so the pool drifts with the mouse.
    offset.x = (e.clientX / Math.max(1, canvas.width) - 0.5) * 2.0;
    offset.y = (e.clientY / Math.max(1, canvas.height) - 0.5) * 2.0;
});

canvas.addEventListener('wheel', (e) => {
    scale *= e.deltaY > 0 ? 0.92 : 1.08;
    if (scale < 0.5) scale = 0.5;
    if (scale > 3.0) scale = 3.0;
});

// ------------------------------------------------------------------ start ---

compile();
requestAnimationFrame(draw);