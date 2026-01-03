// Shader Gallery - MGFX JavaScript RuntimeShader Demo
// Showcases SkSL runtime shaders with various effects

// Shader sources (SkSL - Skia Shading Language)
const SHADERS = {
    // Gradient wave effect
    gradient: `
        uniform float2 iResolution;
        uniform float iTime;

        vec4 main(vec2 fragCoord) {
            vec2 uv = fragCoord / iResolution;

            // Animated wave
            float wave = sin(uv.x * 10.0 + iTime * 2.0) * 0.1;
            uv.y += wave;

            // Rainbow gradient
            vec3 col = 0.5 + 0.5 * cos(iTime + uv.xyx * 3.0 + vec3(0, 2, 4));

            return vec4(col, 1.0);
        }
    `,

    // Plasma effect
    plasma: `
        uniform float2 iResolution;
        uniform float iTime;

        vec4 main(vec2 fragCoord) {
            vec2 uv = fragCoord / iResolution;
            vec2 p = uv * 8.0 - 4.0;

            float t = iTime * 0.5;
            float v = sin(p.x + t);
            v += sin((p.y + t) / 2.0);
            v += sin((p.x + p.y + t) / 2.0);
            v += sin(sqrt(p.x * p.x + p.y * p.y) + t);

            vec3 col = vec3(
                sin(v * 3.14159) * 0.5 + 0.5,
                sin(v * 3.14159 + 2.094) * 0.5 + 0.5,
                sin(v * 3.14159 + 4.189) * 0.5 + 0.5
            );

            return vec4(col, 1.0);
        }
    `,

    // Metaballs effect
    metaballs: `
        uniform float2 iResolution;
        uniform float iTime;

        float metaball(vec2 p, vec2 center, float radius) {
            float d = length(p - center);
            return radius / (d * d + 0.01);
        }

        vec4 main(vec2 fragCoord) {
            vec2 uv = fragCoord / iResolution;
            vec2 p = uv * 2.0 - 1.0;
            p.x *= iResolution.x / iResolution.y;

            float t = iTime;

            // Three moving metaballs
            vec2 c1 = vec2(sin(t * 1.1) * 0.5, cos(t * 0.9) * 0.5);
            vec2 c2 = vec2(sin(t * 0.8 + 2.0) * 0.5, cos(t * 1.2 + 1.0) * 0.5);
            vec2 c3 = vec2(sin(t * 1.3 + 4.0) * 0.5, cos(t * 0.7 + 2.0) * 0.5);

            float v = 0.0;
            v += metaball(p, c1, 0.15);
            v += metaball(p, c2, 0.12);
            v += metaball(p, c3, 0.10);

            // Color based on field value
            vec3 col = vec3(0.1, 0.1, 0.2);
            if (v > 1.0) {
                col = mix(vec3(0.2, 0.4, 0.8), vec3(0.8, 0.2, 0.4), (v - 1.0) * 0.5);
            }

            return vec4(col, 1.0);
        }
    `,

    // Spiral effect
    spiral: `
        uniform float2 iResolution;
        uniform float iTime;

        vec4 main(vec2 fragCoord) {
            vec2 uv = fragCoord / iResolution;
            vec2 p = uv - 0.5;
            p.x *= iResolution.x / iResolution.y;

            float angle = atan(p.y, p.x);
            float radius = length(p);

            float spiral = sin(angle * 5.0 - radius * 20.0 + iTime * 3.0);
            spiral = smoothstep(-0.2, 0.2, spiral);

            vec3 col1 = vec3(0.9, 0.3, 0.5);
            vec3 col2 = vec3(0.3, 0.5, 0.9);
            vec3 col = mix(col1, col2, spiral);

            // Fade at edges
            col *= 1.0 - radius * 1.2;
            col = max(col, 0.0);

            return vec4(col, 1.0);
        }
    `,

    // Voronoi cells
    voronoi: `
        uniform float2 iResolution;
        uniform float iTime;

        vec2 hash2(vec2 p) {
            return fract(sin(vec2(dot(p, vec2(127.1, 311.7)),
                                  dot(p, vec2(269.5, 183.3)))) * 43758.5453);
        }

        vec4 main(vec2 fragCoord) {
            vec2 uv = fragCoord / iResolution;
            vec2 p = uv * 5.0;

            vec2 n = floor(p);
            vec2 f = fract(p);

            float minDist = 1.0;
            vec2 minPoint = vec2(0.0);

            for (int j = -1; j <= 1; j++) {
                for (int i = -1; i <= 1; i++) {
                    vec2 g = vec2(float(i), float(j));
                    vec2 o = hash2(n + g);
                    o = 0.5 + 0.5 * sin(iTime + 6.2831 * o);
                    vec2 r = g + o - f;
                    float d = dot(r, r);
                    if (d < minDist) {
                        minDist = d;
                        minPoint = n + g + o;
                    }
                }
            }

            vec3 col = 0.5 + 0.5 * cos(minPoint.xyx * 2.0 + vec3(0, 2, 4));
            col *= 1.0 - 0.5 * sqrt(minDist);

            return vec4(col, 1.0);
        }
    `,

    // Simple color bars (for testing)
    colorBars: `
        uniform float2 iResolution;
        uniform float iTime;

        vec4 main(vec2 fragCoord) {
            vec2 uv = fragCoord / iResolution;

            int bar = int(uv.x * 7.0);
            vec3 col;

            if (bar == 0) col = vec3(1.0, 1.0, 1.0);
            else if (bar == 1) col = vec3(1.0, 1.0, 0.0);
            else if (bar == 2) col = vec3(0.0, 1.0, 1.0);
            else if (bar == 3) col = vec3(0.0, 1.0, 0.0);
            else if (bar == 4) col = vec3(1.0, 0.0, 1.0);
            else if (bar == 5) col = vec3(1.0, 0.0, 0.0);
            else col = vec3(0.0, 0.0, 1.0);

            // Animated brightness
            col *= 0.8 + 0.2 * sin(iTime * 2.0);

            return vec4(col, 1.0);
        }
    `
};

// Shader names for UI
const SHADER_NAMES = ['gradient', 'plasma', 'metaballs', 'spiral', 'voronoi', 'colorBars'];
const SHADER_TITLES = ['Gradient Wave', 'Plasma', 'Metaballs', 'Spiral', 'Voronoi Cells', 'Color Bars'];

// State
let currentShaderIndex = 0;
let compiledShaders = {};
let startTime = 0;
let errorMessage = null;

// Compile all shaders
function compileShaders() {
    console.log('Compiling shaders...');

    for (const name of SHADER_NAMES) {
        try {
            compiledShaders[name] = new RuntimeShader(SHADERS[name]);
            console.log(`Compiled: ${name}`);
        } catch (e) {
            console.error(`Failed to compile ${name}:`, e.message);
            errorMessage = `Failed to compile ${name}: ${e.message}`;
        }
    }

    console.log('Shader compilation complete');
}

// Get current shader
function getCurrentShader() {
    const name = SHADER_NAMES[currentShaderIndex];
    return compiledShaders[name];
}

// Draw the demo
function draw(timestamp) {
    // Set startTime on first frame
    if (startTime === 0) {
        startTime = timestamp;
    }

    const width = canvas.width;
    const height = canvas.height;
    const time = (timestamp - startTime) / 1000.0;

    // Clear background
    ctx.fillStyle = '#1a1a2e';
    ctx.fillRect(0, 0, width, height);

    // Draw current shader
    const shader = getCurrentShader();
    if (shader && shader.isValid) {
        // Update uniforms
        shader.setUniform('iResolution', width, height);
        shader.setUniform('iTime', time);

        // Draw shader fullscreen
        shader.drawFullscreen();
    } else if (errorMessage) {
        // Show error
        ctx.font = '16px monospace';
        ctx.fillStyle = '#FF6B6B';
        ctx.textAlign = 'center';
        ctx.fillText(errorMessage, width / 2, height / 2);
    }

    // Draw UI
    drawUI(width, height, time);

    requestAnimationFrame(draw);
}

function drawUI(width, height, time) {
    // Title bar background
    ctx.fillStyle = 'rgba(0, 0, 0, 0.7)';
    ctx.fillRect(0, 0, width, 50);

    // Title text
    ctx.font = 'bold 20px sans-serif';
    ctx.textAlign = 'left';
    ctx.fillStyle = '#FFFFFF';
    ctx.fillText('Shader Gallery', 20, 32);

    // Current shader name
    ctx.font = '16px sans-serif';
    ctx.textAlign = 'center';
    ctx.fillStyle = '#4ECDC4';
    ctx.fillText(SHADER_TITLES[currentShaderIndex], width / 2, 32);

    // Navigation hint
    ctx.font = '14px sans-serif';
    ctx.textAlign = 'right';
    ctx.fillStyle = 'rgba(255, 255, 255, 0.6)';
    ctx.fillText('Left/Right to switch', width - 20, 32);

    // Bottom bar
    ctx.fillStyle = 'rgba(0, 0, 0, 0.7)';
    ctx.fillRect(0, height - 60, width, 60);

    // Shader index text
    ctx.font = '14px sans-serif';
    ctx.textAlign = 'left';
    ctx.fillStyle = 'rgba(255, 255, 255, 0.8)';
    ctx.fillText('Shader ' + (currentShaderIndex + 1) + '/' + SHADER_NAMES.length, 20, height - 22);

    // Time display
    ctx.textAlign = 'right';
    ctx.fillText('Time: ' + time.toFixed(1) + 's', width - 20, height - 22);

    // Draw shader selector dots
    const dotSpacing = 25;
    const dotsWidth = (SHADER_NAMES.length - 1) * dotSpacing;
    const dotsX = (width - dotsWidth) / 2;
    const dotsY = height - 25;

    for (let i = 0; i < SHADER_NAMES.length; i++) {
        ctx.beginPath();
        ctx.arc(dotsX + i * dotSpacing, dotsY, i === currentShaderIndex ? 8 : 5, 0, Math.PI * 2);
        ctx.fillStyle = i === currentShaderIndex ? '#4ECDC4' : 'rgba(255, 255, 255, 0.4)';
        ctx.fill();
    }
}

// Event handlers
canvas.addEventListener('keydown', (event) => {
    const key = event.key.toLowerCase();

    if (key === 'arrowleft' || key === 'a') {
        currentShaderIndex = (currentShaderIndex - 1 + SHADER_NAMES.length) % SHADER_NAMES.length;
    }
    if (key === 'arrowright' || key === 'd') {
        currentShaderIndex = (currentShaderIndex + 1) % SHADER_NAMES.length;
    }
    // Number keys to select shader directly
    if (key >= '1' && key <= '6') {
        currentShaderIndex = parseInt(key) - 1;
    }
});

canvas.addEventListener('click', (event) => {
    // Click left half to go back, right half to go forward
    if (event.clientX < canvas.width / 2) {
        currentShaderIndex = (currentShaderIndex - 1 + SHADER_NAMES.length) % SHADER_NAMES.length;
    } else {
        currentShaderIndex = (currentShaderIndex + 1) % SHADER_NAMES.length;
    }
});

// Initialize
console.log('Shader Gallery starting...');
console.log('RuntimeShader available:', typeof RuntimeShader !== 'undefined');

compileShaders();
// startTime will be set on first frame (performance.now() not available in QuickJS)
startTime = 0;
requestAnimationFrame(draw);
