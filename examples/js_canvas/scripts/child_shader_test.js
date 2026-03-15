// Test: RuntimeShader as child shader of another RuntimeShader
// Left half: raw plasma, Right half: glass-distorted plasma via child shader

const plasmaSksl = `
    uniform float2 iResolution;
    uniform float iTime;

    vec4 main(vec2 fragCoord) {
        vec2 uv = fragCoord / iResolution;
        float t = iTime * 0.5;

        float r = 0.5 + 0.5 * sin(uv.x * 6.0 + t);
        float g = 0.5 + 0.5 * sin(uv.y * 6.0 + t * 1.3 + 2.0);
        float b = 0.5 + 0.5 * sin((uv.x + uv.y) * 6.0 + t * 0.7 + 4.0);

        return vec4(r, g, b, 1.0);
    }
`;

const glassSksl = `
    uniform float2 iResolution;
    uniform float iTime;
    uniform shader iChannel0;

    vec4 main(vec2 fragCoord) {
        vec2 uv = fragCoord / iResolution;

        // Distortion effect
        vec2 offset = vec2(
            sin(uv.y * 20.0 + iTime * 3.0) * 0.02,
            cos(uv.x * 20.0 + iTime * 2.5) * 0.02
        );

        vec2 distortedCoord = fragCoord + offset * iResolution;

        // Sample child shader with distorted coordinates
        vec4 bg = iChannel0.eval(distortedCoord);

        // Tint for glass look
        bg.rgb = mix(bg.rgb, vec3(0.7, 0.85, 1.0), 0.15);
        bg.rgb *= 1.1;

        return bg;
    }
`;

let plasma, glass;

try {
    plasma = new RuntimeShader(plasmaSksl);
    console.log('Plasma compiled OK');
} catch(e) {
    console.log('Plasma error:', e.message);
}

try {
    glass = new RuntimeShader(glassSksl);
    console.log('Glass compiled OK');
} catch(e) {
    console.log('Glass error:', e.message);
}

let startTime = 0;

function draw() {
    if (!plasma || !glass) return;
    if (startTime === 0) startTime = performance.now();
    const t = (performance.now() - startTime) / 1000;

    const w = canvas.width;
    const h = canvas.height;

    // Update plasma uniforms
    plasma.setUniform('iResolution', w, h);
    plasma.setUniform('iTime', t);

    // Draw raw plasma on left half
    ctx.save();
    ctx.beginPath();
    ctx.rect(0, 0, w / 2, h);
    ctx.clip();
    plasma.draw(0, 0, w, h);
    ctx.restore();

    // Set up glass with plasma as child shader (auto-converts RuntimeShader)
    glass.setUniform('iResolution', w, h);
    glass.setUniform('iTime', t);
    glass.setChildShader('iChannel0', plasma);

    // Draw glass on right half
    ctx.save();
    ctx.beginPath();
    ctx.rect(w / 2, 0, w / 2, h);
    ctx.clip();
    glass.draw(0, 0, w, h);
    ctx.restore();

    // Divider
    ctx.strokeStyle = 'white';
    ctx.lineWidth = 2;
    ctx.beginPath();
    ctx.moveTo(w / 2, 0);
    ctx.lineTo(w / 2, h);
    ctx.stroke();

    // Labels
    ctx.fillStyle = 'white';
    ctx.font = '18px sans-serif';
    ctx.textAlign = 'center';
    ctx.shadowColor = 'black';
    ctx.shadowBlur = 4;
    ctx.fillText('Raw Plasma', w / 4, 30);
    ctx.fillText('Glass (child shader)', w * 3 / 4, 30);
    ctx.shadowBlur = 0;

    requestAnimationFrame(draw);
}

requestAnimationFrame(draw);
