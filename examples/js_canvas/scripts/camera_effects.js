// Camera Effects Demo - MGFX JavaScript Camera + Shader Integration
// Demonstrates camera capture with real-time SkSL shader effects
//
// Requirements:
// - MGFX_ENABLE_CAMERA=ON in CMake
// - macOS: Run via app bundle (js_canvas_demo.app) or camera_demo.app for permissions

// Post-processing shader effects
// All shaders use normalized UV coordinates (0-1) to sample inputImage
const EFFECTS = {
    none: null,  // No effect, draw camera directly

    grayscale: `
        uniform shader inputImage;
        uniform float2 iResolution;
        uniform float2 iDrawOffset;
        uniform float2 iCameraSize;
        uniform float strength;

        vec4 main(vec2 fragCoord) {
            vec2 uv = (fragCoord - iDrawOffset) / iResolution;
            vec2 sampleCoord = uv * iCameraSize;
            vec4 color = inputImage.eval(sampleCoord);
            float gray = dot(color.rgb, vec3(0.299, 0.587, 0.114));
            return mix(color, vec4(gray, gray, gray, 1.0), strength);
        }
    `,

    sepia: `
        uniform shader inputImage;
        uniform float2 iResolution;
        uniform float2 iDrawOffset;
        uniform float2 iCameraSize;
        uniform float strength;

        vec4 main(vec2 fragCoord) {
            vec2 uv = (fragCoord - iDrawOffset) / iResolution;
            vec2 sampleCoord = uv * iCameraSize;
            vec4 color = inputImage.eval(sampleCoord);

            vec3 sepia = vec3(
                dot(color.rgb, vec3(0.393, 0.769, 0.189)),
                dot(color.rgb, vec3(0.349, 0.686, 0.168)),
                dot(color.rgb, vec3(0.272, 0.534, 0.131))
            );

            return vec4(mix(color.rgb, sepia, strength), color.a);
        }
    `,

    invert: `
        uniform shader inputImage;
        uniform float2 iResolution;
        uniform float2 iDrawOffset;
        uniform float2 iCameraSize;
        uniform float strength;

        vec4 main(vec2 fragCoord) {
            vec2 uv = (fragCoord - iDrawOffset) / iResolution;
            vec2 sampleCoord = uv * iCameraSize;
            vec4 color = inputImage.eval(sampleCoord);
            vec3 inverted = 1.0 - color.rgb;
            return vec4(mix(color.rgb, inverted, strength), color.a);
        }
    `,

    vignette: `
        uniform shader inputImage;
        uniform float2 iResolution;
        uniform float2 iDrawOffset;
        uniform float2 iCameraSize;
        uniform float strength;

        vec4 main(vec2 fragCoord) {
            vec2 uv = (fragCoord - iDrawOffset) / iResolution;
            vec2 sampleCoord = uv * iCameraSize;
            vec4 color = inputImage.eval(sampleCoord);
            vec2 center = uv - 0.5;
            float dist = length(center);
            float vignette = 1.0 - smoothstep(0.3, 0.7, dist * strength);
            return vec4(color.rgb * vignette, color.a);
        }
    `,

    pixelate: `
        uniform shader inputImage;
        uniform float2 iResolution;
        uniform float2 iDrawOffset;
        uniform float2 iCameraSize;
        uniform float strength;

        vec4 main(vec2 fragCoord) {
            vec2 uv = (fragCoord - iDrawOffset) / iResolution;
            float pixelSize = max(0.005, strength * 0.1);
            vec2 pixelUV = floor(uv / pixelSize) * pixelSize;
            vec2 sampleCoord = pixelUV * iCameraSize;
            return inputImage.eval(sampleCoord);
        }
    `,

    edgeDetect: `
        uniform shader inputImage;
        uniform float2 iResolution;
        uniform float2 iDrawOffset;
        uniform float2 iCameraSize;
        uniform float strength;

        vec4 main(vec2 fragCoord) {
            vec2 uv = (fragCoord - iDrawOffset) / iResolution;
            vec2 sampleCoord = uv * iCameraSize;
            vec2 texel = iCameraSize / iResolution;

            vec4 color = inputImage.eval(sampleCoord);
            vec4 colorL = inputImage.eval(sampleCoord + vec2(-texel.x, 0.0));
            vec4 colorR = inputImage.eval(sampleCoord + vec2(texel.x, 0.0));
            vec4 colorT = inputImage.eval(sampleCoord + vec2(0.0, -texel.y));
            vec4 colorB = inputImage.eval(sampleCoord + vec2(0.0, texel.y));

            vec3 dx = colorR.rgb - colorL.rgb;
            vec3 dy = colorB.rgb - colorT.rgb;
            float edge = length(dx) + length(dy);
            edge = clamp(edge * strength * 2.0, 0.0, 1.0);

            return vec4(vec3(edge), 1.0);
        }
    `,

    posterize: `
        uniform shader inputImage;
        uniform float2 iResolution;
        uniform float2 iDrawOffset;
        uniform float2 iCameraSize;
        uniform float strength;

        vec4 main(vec2 fragCoord) {
            vec2 uv = (fragCoord - iDrawOffset) / iResolution;
            vec2 sampleCoord = uv * iCameraSize;
            vec4 color = inputImage.eval(sampleCoord);
            float levels = max(2.0, 10.0 - strength * 8.0);
            vec3 posterized = floor(color.rgb * levels) / (levels - 1.0);
            return vec4(posterized, color.a);
        }
    `,

    chromaticAberration: `
        uniform shader inputImage;
        uniform float2 iResolution;
        uniform float2 iDrawOffset;
        uniform float2 iCameraSize;
        uniform float strength;

        vec4 main(vec2 fragCoord) {
            vec2 uv = (fragCoord - iDrawOffset) / iResolution;
            vec2 center = vec2(0.5, 0.5);
            vec2 dir = uv - center;
            float offset = strength * 0.02;

            float r = inputImage.eval((uv + dir * offset) * iCameraSize).r;
            float g = inputImage.eval(uv * iCameraSize).g;
            float b = inputImage.eval((uv - dir * offset) * iCameraSize).b;

            return vec4(r, g, b, 1.0);
        }
    `,

    thermal: `
        uniform shader inputImage;
        uniform float2 iResolution;
        uniform float2 iDrawOffset;
        uniform float2 iCameraSize;
        uniform float strength;

        vec4 main(vec2 fragCoord) {
            vec2 uv = (fragCoord - iDrawOffset) / iResolution;
            vec2 sampleCoord = uv * iCameraSize;
            vec4 color = inputImage.eval(sampleCoord);
            float intensity = dot(color.rgb, vec3(0.299, 0.587, 0.114));

            // Thermal color ramp: blue -> cyan -> green -> yellow -> red -> white
            vec3 thermal;
            if (intensity < 0.25) {
                thermal = mix(vec3(0.0, 0.0, 0.5), vec3(0.0, 1.0, 1.0), intensity * 4.0);
            } else if (intensity < 0.5) {
                thermal = mix(vec3(0.0, 1.0, 1.0), vec3(0.0, 1.0, 0.0), (intensity - 0.25) * 4.0);
            } else if (intensity < 0.75) {
                thermal = mix(vec3(0.0, 1.0, 0.0), vec3(1.0, 1.0, 0.0), (intensity - 0.5) * 4.0);
            } else {
                thermal = mix(vec3(1.0, 1.0, 0.0), vec3(1.0, 0.0, 0.0), (intensity - 0.75) * 4.0);
            }

            return vec4(mix(color.rgb, thermal, strength), color.a);
        }
    `
};

const EFFECT_NAMES = ['none', 'grayscale', 'sepia', 'invert', 'vignette', 'pixelate', 'edgeDetect', 'posterize', 'chromaticAberration', 'thermal'];
const EFFECT_TITLES = ['None', 'Grayscale', 'Sepia', 'Invert', 'Vignette', 'Pixelate', 'Edge Detect', 'Posterize', 'Chromatic Aberration', 'Thermal'];

// State
let camera = null;
let cameras = [];
let selectedCameraIndex = 0;
let currentEffectIndex = 0;
let effectStrength = 0.8;
let compiledEffects = {};
let errorMessage = null;
let statusMessage = 'Initializing...';

// Compile shader effects
function compileEffects() {
    console.log('Compiling effects...');

    for (const name of EFFECT_NAMES) {
        if (EFFECTS[name]) {
            try {
                compiledEffects[name] = new RuntimeShader(EFFECTS[name]);
                console.log(`Compiled effect: ${name}`);
            } catch (e) {
                console.error(`Failed to compile ${name}:`, e.message);
            }
        }
    }

    console.log('Effect compilation complete');
}

// Initialize camera
function initCamera() {
    // Check if CameraCapture is available
    if (typeof CameraCapture === 'undefined') {
        errorMessage = 'Camera support not available. Ensure MGFX_HAS_CAMERA is defined.';
        statusMessage = 'Camera not available';
        return;
    }

    // Enumerate cameras
    cameras = CameraCapture.enumerate();
    console.log('Found cameras:', cameras.length);
    cameras.forEach((cam, i) => console.log(`  ${i}: ${cam.name} (id: ${cam.id})`));

    if (cameras.length === 0) {
        errorMessage = 'No cameras found. Check permissions.';
        statusMessage = 'No cameras found';
        return;
    }

    // Reset error state
    errorMessage = null;

    // Create camera instance
    camera = new CameraCapture();

    // Open first camera (or selected one)
    const targetCamera = cameras[selectedCameraIndex];
    if (camera.open(targetCamera.id)) {
        statusMessage = 'Camera opening... waiting for permission';
        console.log('Camera opened:', targetCamera.name);
    } else {
        errorMessage = 'Failed to open camera';
        statusMessage = 'Failed to open camera';
    }
}

// Main draw function
function draw(timestamp) {
    const width = canvas.width;
    const height = canvas.height;

    // Update and draw camera
    if (camera) {
        if (camera.isApproved) {
            // Update frame (always returns true if we have valid data to draw)
            const hasValidFrame = camera.updateFrame();

            // Clear background
            ctx.fillStyle = '#1a1a2e';
            ctx.fillRect(0, 0, width, height);

            // Draw camera if we have valid frame data
            if (hasValidFrame && camera.width > 0 && camera.height > 0) {
                statusMessage = `${camera.width}x${camera.height}`;

                // Calculate draw dimensions
                const scale = Math.min(width / camera.width, (height - 100) / camera.height);
                const drawW = camera.width * scale;
                const drawH = camera.height * scale;
                const drawX = (width - drawW) / 2;
                const drawY = 50 + ((height - 100 - drawH) / 2);

                // Get effect shader
                const effectName = EFFECT_NAMES[currentEffectIndex];
                const shader = compiledEffects[effectName];

                if (shader && shader.isValid) {
                    // Get camera as shader for processing
                    const cameraShader = camera.makeShader();
                    if (cameraShader >= 0) {
                        // Set up shader with camera input
                        shader.setChildShader('inputImage', cameraShader);
                        shader.setUniform('iResolution', drawW, drawH);
                        shader.setUniform('iDrawOffset', drawX, drawY);
                        shader.setUniform('iCameraSize', camera.width, camera.height);
                        shader.setUniform('strength', effectStrength);

                        // Draw shader effect
                        shader.draw(drawX, drawY, drawW, drawH);
                    } else {
                        // Fallback: draw camera directly
                        camera.draw(drawX, drawY, drawW, drawH);
                    }
                } else {
                    // No effect - draw camera directly
                    camera.draw(drawX, drawY, drawW, drawH);
                }
            }

            // Draw UI on top
            drawUI(width, height);
        } else if (camera.permissionState === 'pending') {
            ctx.fillStyle = '#1a1a2e';
            ctx.fillRect(0, 0, width, height);
            statusMessage = 'Waiting for camera permission...';
            drawUI(width, height);
        } else {
            ctx.fillStyle = '#1a1a2e';
            ctx.fillRect(0, 0, width, height);
            statusMessage = 'Camera permission denied';
            drawUI(width, height);
        }
    } else {
        // No camera - draw background, error, and UI
        ctx.fillStyle = '#1a1a2e';
        ctx.fillRect(0, 0, width, height);

        if (errorMessage) {
            ctx.font = '16px monospace';
            ctx.fillStyle = '#FF6B6B';
            ctx.textAlign = 'center';
            ctx.fillText(errorMessage, width / 2, height / 2);
        }

        drawUI(width, height);
    }

    requestAnimationFrame(draw);
}

function drawUI(width, height) {
    // Top bar
    ctx.fillStyle = 'rgba(0, 0, 0, 0.8)';
    ctx.fillRect(0, 0, width, 50);

    // Title
    ctx.font = 'bold 20px sans-serif';
    ctx.textAlign = 'left';
    ctx.fillStyle = '#FFFFFF';
    ctx.fillText('Camera Effects', 20, 32);

    // Status
    ctx.font = '14px sans-serif';
    ctx.textAlign = 'right';
    ctx.fillStyle = '#4ECDC4';
    ctx.fillText(statusMessage, width - 20, 32);

    // Bottom bar
    ctx.fillStyle = 'rgba(0, 0, 0, 0.8)';
    ctx.fillRect(0, height - 50, width, 50);

    // Effect name
    ctx.font = '16px sans-serif';
    ctx.textAlign = 'center';
    ctx.fillStyle = '#FFFFFF';
    ctx.fillText('Effect: ' + EFFECT_TITLES[currentEffectIndex], width / 2, height - 28);

    // Navigation hint
    ctx.font = '12px sans-serif';
    ctx.textAlign = 'left';
    ctx.fillStyle = 'rgba(255, 255, 255, 0.6)';
    ctx.fillText('Left/Right: change effect | Up/Down: strength', 20, height - 15);

    // Effect selector dots
    const dotSpacing = 20;
    const dotsWidth = (EFFECT_NAMES.length - 1) * dotSpacing;
    const dotsX = (width - dotsWidth) / 2;
    const dotsY = height - 8;

    for (let i = 0; i < EFFECT_NAMES.length; i++) {
        ctx.beginPath();
        ctx.arc(dotsX + i * dotSpacing, dotsY, i === currentEffectIndex ? 6 : 4, 0, Math.PI * 2);
        ctx.fillStyle = i === currentEffectIndex ? '#4ECDC4' : 'rgba(255, 255, 255, 0.4)';
        ctx.fill();
    }
}

// Event handlers
canvas.addEventListener('keydown', (event) => {
    const key = event.key.toLowerCase();

    if (key === 'arrowleft' || key === 'a') {
        currentEffectIndex = (currentEffectIndex - 1 + EFFECT_NAMES.length) % EFFECT_NAMES.length;
    }
    if (key === 'arrowright' || key === 'd') {
        currentEffectIndex = (currentEffectIndex + 1) % EFFECT_NAMES.length;
    }
    if (key === 'arrowup' || key === 'w') {
        effectStrength = Math.min(1.0, effectStrength + 0.1);
    }
    if (key === 'arrowdown' || key === 's') {
        effectStrength = Math.max(0.0, effectStrength - 0.1);
    }
    // Number keys for direct effect selection
    if (key >= '0' && key <= '9') {
        const idx = parseInt(key);
        if (idx < EFFECT_NAMES.length) {
            currentEffectIndex = idx;
        }
    }
    // Space to switch camera
    if (key === ' ' && cameras.length > 1) {
        selectedCameraIndex = (selectedCameraIndex + 1) % cameras.length;
        if (camera) {
            camera.close();
            camera.open(cameras[selectedCameraIndex].id);
        }
    }
});

canvas.addEventListener('click', (event) => {
    // Click left/right to change effect
    if (event.clientX < canvas.width / 3) {
        currentEffectIndex = (currentEffectIndex - 1 + EFFECT_NAMES.length) % EFFECT_NAMES.length;
    } else if (event.clientX > canvas.width * 2 / 3) {
        currentEffectIndex = (currentEffectIndex + 1) % EFFECT_NAMES.length;
    }
});

// Initialize
console.log('Camera Effects Demo starting...');
console.log('CameraCapture available:', typeof CameraCapture !== 'undefined');
console.log('RuntimeShader available:', typeof RuntimeShader !== 'undefined');

compileEffects();
initCamera();
requestAnimationFrame(draw);
