// Lava Cells — an animated Worley (Voronoi) field rendered as cooling lava:
// feature points drift slowly, cell interiors glow with per-cell heat, and
// the F2-F1 border ridge stays dark like a crust. The cursor is a hot spot
// that reheats whichever cells it passes over. One full-screen SkSL shader;
// the canvas only draws the HUD.
//
// Mouse:  moves the hot spot (glows near the cursor)

console.log('voronoi_lava — Lava Cells');

const SRC = `
uniform float2 iResolution;
uniform float iTime;
uniform float2 uMouse;   // pixels; negative when the mouse never moved

const float TAU = 6.2831853;

float hash21(vec2 p){
    return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453);
}

vec4 main(vec2 fragCoord){
    // Cell space, aspect-corrected and slowly scaled so cells read at any size.
    vec2 p = fragCoord / min(iResolution.x, iResolution.y) * 5.0;
    float t = iTime * 0.45;

    // Worley: two closest feature points + the id of the nearest cell.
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
            o = 0.5 + 0.45 * sin(t + TAU * o);
            vec2 r = g + o - f;
            float d = dot(r, r);
            if(d < m1){ m2 = m1; m1 = d; cellN = cell; }
            else if(d < m2){ m2 = d; }
        }
    }
    float d1 = sqrt(m1);
    float edge = sqrt(m2) - d1;             // 0 on cell borders
    float cellId = hash21(cellN);

    // Heat: cells pulse on their own phase, hotter near their feature point.
    float pulse = 0.55 + 0.45 * sin(t * 1.7 + cellId * TAU);
    float core = 1.0 - smoothstep(0.0, 0.85, d1);
    float heat = clamp(core * pulse * (0.55 + 0.45 * cellId), 0.0, 1.0);

    // Crust: dark border ridge between cells.
    float crust = smoothstep(0.0, 0.16, edge);

    vec3 cold = vec3(0.07, 0.03, 0.03);
    vec3 warm = vec3(0.75, 0.16, 0.03);
    vec3 hot  = vec3(1.00, 0.75, 0.15);
    vec3 col = mix(cold, warm, heat);
    col = mix(col, hot, pow(heat, 3.0) * core);
    col *= 0.25 + 0.75 * crust;

    // Cursor hot spot.
    if(uMouse.x >= 0.0){
        vec2 mp = uMouse / min(iResolution.x, iResolution.y) * 5.0;
        float dm = length(p - mp);
        float glow = exp(-dm * dm * 0.55);
        col += vec3(1.0, 0.55, 0.15) * glow * 0.55;
        col = mix(col, hot, glow * core * 0.5);
    }

    // Vignette + grain.
    vec2 q = fragCoord / iResolution - 0.5;
    col *= 1.0 - 0.45 * dot(q, q);
    col += (hash21(fragCoord + fract(iTime) * 57.0) - 0.5) * 0.02;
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
            console.error('voronoi_lava: shader invalid: ' + compileError);
        }
    } catch (e) {
        compileError = e.message;
        console.error('voronoi_lava: compile failed: ' + compileError);
    }
    console.log('Shaders compiled: ' + (compileError ? '0/1' : '1/1'));
}

// ------------------------------------------------------------------- hud ----

function drawHud() {
    const w = canvas.width, h = canvas.height;
    ctx.save();
    ctx.globalAlpha = 0.65;
    ctx.fillStyle = '#000000';
    ctx.fillRect(10, h - 40, Math.min(330, w - 20), 30);
    ctx.globalAlpha = 1;
    ctx.font = 'bold 13px monospace';
    ctx.fillStyle = '#ffffff';
    ctx.fillText('LAVA CELLS  ·  move the mouse to reheat', 20, h - 21);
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