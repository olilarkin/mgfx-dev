// Ripple Field — wave interference from six drifting point sources. Each
// source emits circular waves; where crests meet crests the amplitude stacks
// and the surface lights up, where they cancel the water goes dark. The
// cursor is a seventh source. One full-screen SkSL shader; the canvas only
// draws the HUD.
//
// Mouse:  adds a live ripple source at the cursor

console.log('ripple_field — Wave Interference');

const SRC = `
uniform float2 iResolution;
uniform float iTime;
uniform float2 uMouse;   // pixels; negative when the mouse never moved

const float TAU = 6.2831853;

float hash21(vec2 p){
    return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453);
}

vec4 main(vec2 fragCoord){
    vec2 p = fragCoord / min(iResolution.x, iResolution.y);
    float t = iTime;

    // Six sources on slow Lissajous orbits around the centre.
    float amp = 0.0;
    for(int i = 0; i < 6; i++){
        float fi = float(i);
        vec2 c = vec2(sin(t * (0.11 + fi * 0.031) + fi * 2.1),
                      cos(t * (0.13 + fi * 0.027) + fi * 1.3)) * 0.55;
        float r = length(p - c);
        // Waves radiate outward; amplitude falls off with distance.
        amp += sin(r * 42.0 - t * 3.2 + fi * 1.7) / (1.0 + r * 5.0);
    }

    // Mouse source, when present.
    if(uMouse.x >= 0.0){
        vec2 mp = uMouse / min(iResolution.x, iResolution.y);
        float r = length(p - mp);
        amp += sin(r * 42.0 - t * 3.2) / (1.0 + r * 5.0) * 1.4;
    }

    // Shade: crests catch the light, troughs go deep; |amp| drives a glow.
    vec3 deep = vec3(0.01, 0.03, 0.08);
    vec3 mid  = vec3(0.05, 0.22, 0.35);
    vec3 crest = vec3(0.55, 0.90, 1.00);
    float up = clamp(amp * 0.9 + 0.5, 0.0, 1.0);
    vec3 col = mix(deep, mid, up);
    col = mix(col, crest, pow(clamp(amp, 0.0, 1.0), 2.0));
    col += vec3(0.9, 0.95, 1.0) * pow(abs(amp), 6.0) * 0.25;

    // Vignette + a touch of grain so the dark water is not flat.
    vec2 q = fragCoord / iResolution - 0.5;
    col *= 1.0 - 0.5 * dot(q, q);
    col += (hash21(fragCoord + fract(t) * 71.0) - 0.5) * 0.015;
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
            console.error('ripple_field: shader invalid: ' + compileError);
        }
    } catch (e) {
        compileError = e.message;
        console.error('ripple_field: compile failed: ' + compileError);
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
    ctx.fillText('RIPPLE FIELD  ·  the cursor is a source', 20, h - 21);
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