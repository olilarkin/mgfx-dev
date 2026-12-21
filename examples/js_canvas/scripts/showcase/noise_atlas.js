// Noise Atlas — six classic procedural noise fields in one full-screen SkSL
// shader, cycled as a survey: value fbm, simplex, Worley cells, Worley edges,
// turbulence and ridged multifractal. Each tile drifts and morphs on its own.
//
// Keys:   1-6 pick a field   A toggles auto-cycle (on by default)
// Mouse:  click anywhere advances to the next field (mouse alternative)
//
// Everything is one fragment shader; the canvas only draws the HUD.

console.log('noise_atlas — Noise Field Atlas');

const TAU = Math.PI * 2;

// ---------------------------------------------------------------- shaders ---

const SRC = `
uniform float2 iResolution;
uniform float iTime;
uniform int uTile;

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

float turb(vec2 p){
    float v = 0.0;
    float a = 0.5;
    for(int k = 0; k < 5; k++){
        v += a * abs(2.0 * vnoise(p) - 1.0);
        p = p * 2.01 + vec2(-7.7, 13.4);
        a *= 0.5;
    }
    return v;
}

float ridged(vec2 p){
    float v = 0.0;
    float a = 0.5;
    for(int k = 0; k < 5; k++){
        float n = 1.0 - abs(2.0 * vnoise(p) - 1.0);
        v += a * n * n;
        p = p * 2.02 + vec2(13.7, 7.3);
        a *= 0.5;
    }
    return v;
}

vec3 permute3(vec3 x){ return mod(((x * 34.0) + 1.0) * x, 289.0); }

float snoise(vec2 v){
    const vec4 C = vec4(0.211324865405187, 0.366025403784439,
                       -0.577350269189626, 0.024390243902439);
    vec2 i  = floor(v + dot(v, C.yy));
    vec2 x0 = v - i + dot(i, C.xx);
    vec2 i1 = (x0.x > x0.y) ? vec2(1.0, 0.0) : vec2(0.0, 1.0);
    vec4 x12 = x0.xyxy + C.xxzz;
    x12.xy -= i1;
    i = mod(i, 289.0);
    vec3 p = permute3(permute3(i.y + vec3(0.0, i1.y, 1.0))
                      + i.x + vec3(0.0, i1.x, 1.0));
    vec3 m = max(0.5 - vec3(dot(x0, x0), dot(x12.xy, x12.xy),
                            dot(x12.zw, x12.zw)), 0.0);
    m = m * m;
    m = m * m;
    vec3 x = 2.0 * fract(p * C.www) - 1.0;
    vec3 h = abs(x) - 0.5;
    vec3 ox = floor(x + 0.5);
    vec3 a0 = x - ox;
    m *= 1.79284291400159 - 0.85373472095314 * (a0 * a0 + h * h);
    vec3 g;
    g.x  = a0.x * x0.x + h.x * x0.y;
    g.yz = a0.yz * x12.xz + h.yz * x12.yw;
    return 130.0 * dot(m, g);
}

// Worley with the two closest feature points and the id of the nearest cell.
vec4 worley4(vec2 p, float t){
    vec2 n = floor(p);
    vec2 f = fract(p);
    float m1 = 8.0;
    float m2 = 8.0;
    vec2 cellN = n;
    for(int j = -1; j <= 1; j++){
        for(int i = -1; i <= 1; i++){
            vec2 g = vec2(float(i), float(j));
            vec2 cell = n + g;
            vec2 o = fract(sin(vec2(dot(cell, vec2(127.1, 311.7)),
                                    dot(cell, vec2(269.5, 183.3)))) * 43758.5453);
            o = 0.5 + 0.5 * sin(t + TAU * o);
            vec2 r = g + o - f;
            float d = dot(r, r);
            if(d < m1){ m2 = m1; m1 = d; cellN = cell; }
            else if(d < m2){ m2 = d; }
        }
    }
    float id = fract(sin(dot(cellN, vec2(269.5, 183.3))) * 18753.4231);
    return vec4(sqrt(m1), sqrt(m2), id, 0.0);
}

vec4 main(vec2 fragCoord){
    vec2 p = (fragCoord - 0.5 * iResolution) / min(iResolution.x, iResolution.y);
    float t = iTime;
    vec3 col = vec3(0.0);

    if(uTile == 0){
        // Value fbm — soft cloud banks, two-tone survey card.
        float f = fbm(p * 3.0 + vec2(t * 0.15, -t * 0.10));
        col = mix(vec3(0.05, 0.07, 0.12), vec3(0.92, 0.86, 0.70),
                  smoothstep(0.25, 0.75, f));
    } else if(uTile == 1){
        // Simplex — smooth iridescent bands from two octaves of gradient noise.
        float s1 = snoise(p * 2.5 + vec2(t * 0.20, 0.0));
        float s2 = snoise(p * 5.0 - vec2(0.0, t * 0.15));
        col = 0.5 + 0.5 * cos(TAU * (s1 * 0.30 + s2 * 0.18) + vec3(0.0, 2.1, 4.2));
        col *= 0.85;
    } else if(uTile == 2){
        // Worley cells — per-cell tint, dark toward the cell borders.
        vec4 w = worley4(p * 4.0, t * 0.8);
        col = mix(vec3(0.95, 0.62, 0.20), vec3(0.15, 0.35, 0.55), w.z);
        col *= 1.0 - 0.75 * smoothstep(0.0, 0.9, w.x);
    } else if(uTile == 3){
        // Worley edges — the F2-F1 ridge glows between cells.
        vec4 w = worley4(p * 4.0, t * 0.8);
        float e = w.y - w.x;
        col = vec3(0.04, 0.05, 0.09);
        col += vec3(1.0, 0.45, 0.12) * (1.0 - smoothstep(0.0, 0.14, e));
        col += vec3(0.20, 0.50, 0.90) * (1.0 - smoothstep(0.0, 0.55, w.x)) * 0.35;
    } else if(uTile == 4){
        // Turbulence — absolute-value octaves, harsh marbled veins.
        float tb = turb(p * 3.0 + vec2(-t * 0.12, t * 0.08));
        col = mix(vec3(0.10, 0.05, 0.16), vec3(0.95, 0.90, 0.80),
                  clamp(tb, 0.0, 1.0));
    } else {
        // Ridged multifractal — sharp crests on a cool base.
        float r = ridged(p * 2.6 + vec2(t * 0.10, t * 0.05));
        col = mix(vec3(0.07, 0.09, 0.15), vec3(0.95, 0.75, 0.40),
                  clamp(r, 0.0, 1.0));
    }

    col *= 1.0 - 0.35 * dot(p, p);   // gentle vignette
    return vec4(clamp(col, 0.0, 1.0), 1.0);
}
`;

const TILES = [
    'VALUE FBM', 'SIMPLEX', 'WORLEY CELLS',
    'WORLEY EDGES', 'TURBULENCE', 'RIDGED',
];

// ------------------------------------------------------------------ state ---

let time = 0;
let lastMs = null;
let tile = 0;
let autoCycle = true;
let autoClock = 0;
let shader = null;
let compileError = null;

// ---------------------------------------------------------------- compile ---

function compile() {
    console.log('Compiling SkSL shaders...');
    try {
        shader = new RuntimeShader(SRC);
        if (!shader.isValid) {
            compileError = String(shader.getError());
            console.error('noise_atlas: shader invalid: ' + compileError);
        }
    } catch (e) {
        compileError = e.message;
        console.error('noise_atlas: compile failed: ' + compileError);
    }
    console.log('Shaders compiled: ' + (compileError ? '0/1' : '1/1'));
}

// ------------------------------------------------------------------- hud ----

function drawHud() {
    const w = canvas.width, h = canvas.height;
    ctx.save();
    ctx.globalAlpha = 0.65;
    ctx.fillStyle = '#000000';
    ctx.fillRect(10, h - 54, Math.min(460, w - 20), 44);
    ctx.globalAlpha = 1;
    ctx.font = 'bold 13px monospace';
    ctx.fillStyle = '#ffffff';
    ctx.fillText('NOISE ATLAS  ·  ' + TILES[tile] + (autoCycle ? '  (auto)' : ''), 20, h - 36);
    ctx.font = '11px monospace';
    ctx.fillStyle = '#aaaabb';
    ctx.fillText('click = next field · keys 1-6 · A auto-cycle', 20, h - 20);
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

    if (autoCycle) {
        autoClock += dt;
        if (autoClock > 7) {
            autoClock = 0;
            tile = (tile + 1) % TILES.length;
        }
    }

    const w = canvas.width, h = canvas.height;
    if (shader && shader.isValid) {
        shader.setUniform('iResolution', w, h);
        shader.setUniform('iTime', time);
        shader.setUniform('uTile', tile);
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

canvas.addEventListener('mousedown', () => {
    tile = (tile + 1) % TILES.length;
    autoClock = 0;
});

canvas.addEventListener('keydown', (e) => {
    const k = (e.key || '').toLowerCase();
    if (k >= '1' && k <= '6') {
        tile = k.charCodeAt(0) - '1'.charCodeAt(0);
        autoClock = 0;
    } else if (k === 'a') {
        autoCycle = !autoCycle;
        autoClock = 0;
    }
    console.log('key:', JSON.stringify(e.key), '-> tile', tile, '| auto', autoCycle);
});

// ------------------------------------------------------------------ start ---

compile();
requestAnimationFrame(draw);