// Interactive 3D Scene with Orbit Controls
// Raymarched 3D scene demonstrating mouse-driven camera rotation and zoom

// Camera state
let cameraYaw = 0.5;      // Horizontal rotation (radians)
let cameraPitch = 0.3;    // Vertical rotation (radians)
let cameraDistance = 5.0; // Distance from origin
let targetYaw = cameraYaw;
let targetPitch = cameraPitch;
let targetDistance = cameraDistance;

// Mouse state
let isDragging = false;
let lastMouseX = 0;
let lastMouseY = 0;

// Animation
let startTime = 0;

// Raymarching 3D shader with orbit camera
const SCENE_SHADER = `
    uniform float2 iResolution;
    uniform float iTime;
    uniform float3 iCameraPos;
    uniform float3 iCameraTarget;

    const float PI = 3.14159265359;
    const int MAX_STEPS = 100;
    const float MAX_DIST = 100.0;
    const float SURF_DIST = 0.001;

    // Rotation matrix around Y axis
    mat3 rotateY(float angle) {
        float c = cos(angle);
        float s = sin(angle);
        return mat3(c, 0, s, 0, 1, 0, -s, 0, c);
    }

    // Rotation matrix around X axis
    mat3 rotateX(float angle) {
        float c = cos(angle);
        float s = sin(angle);
        return mat3(1, 0, 0, 0, c, -s, 0, s, c);
    }

    // Smooth minimum for blending shapes
    float smin(float a, float b, float k) {
        float h = clamp(0.5 + 0.5 * (b - a) / k, 0.0, 1.0);
        return mix(b, a, h) - k * h * (1.0 - h);
    }

    // SDF primitives
    float sdSphere(vec3 p, float r) {
        return length(p) - r;
    }

    float sdBox(vec3 p, vec3 b) {
        vec3 q = abs(p) - b;
        return length(max(q, 0.0)) + min(max(q.x, max(q.y, q.z)), 0.0);
    }

    float sdTorus(vec3 p, vec2 t) {
        vec2 q = vec2(length(p.xz) - t.x, p.y);
        return length(q) - t.y;
    }

    float sdCylinder(vec3 p, float h, float r) {
        vec2 d = abs(vec2(length(p.xz), p.y)) - vec2(r, h);
        return min(max(d.x, d.y), 0.0) + length(max(d, 0.0));
    }

    float sdCapsule(vec3 p, vec3 a, vec3 b, float r) {
        vec3 pa = p - a, ba = b - a;
        float h = clamp(dot(pa, ba) / dot(ba, ba), 0.0, 1.0);
        return length(pa - ba * h) - r;
    }

    // Scene with animated objects
    vec2 map(vec3 p) {
        // Ground plane
        float ground = p.y + 1.0;

        // Central sphere (bouncing)
        float bounce = abs(sin(iTime * 2.0)) * 0.5;
        vec3 spherePos = p - vec3(0.0, bounce, 0.0);
        float sphere = sdSphere(spherePos, 0.6);

        // Rotating torus around the sphere
        vec3 torusPos = p;
        torusPos = rotateY(iTime * 0.7) * torusPos;
        torusPos = rotateX(iTime * 0.5) * torusPos;
        float torus = sdTorus(torusPos, vec2(1.2, 0.15));

        // Orbiting smaller spheres
        float orbitRadius = 2.0;
        float orbitSpeed = iTime * 1.5;

        vec3 orb1Pos = p - vec3(cos(orbitSpeed) * orbitRadius, 0.3, sin(orbitSpeed) * orbitRadius);
        float orb1 = sdSphere(orb1Pos, 0.25);

        vec3 orb2Pos = p - vec3(cos(orbitSpeed + PI * 0.666) * orbitRadius, 0.3, sin(orbitSpeed + PI * 0.666) * orbitRadius);
        float orb2 = sdSphere(orb2Pos, 0.25);

        vec3 orb3Pos = p - vec3(cos(orbitSpeed + PI * 1.333) * orbitRadius, 0.3, sin(orbitSpeed + PI * 1.333) * orbitRadius);
        float orb3 = sdSphere(orb3Pos, 0.25);

        // Corner boxes (rotating)
        vec3 box1Pos = rotateY(iTime * 0.3) * (p - vec3(2.5, -0.5, 2.5));
        float box1 = sdBox(box1Pos, vec3(0.4));

        vec3 box2Pos = rotateY(-iTime * 0.3) * (p - vec3(-2.5, -0.5, 2.5));
        float box2 = sdBox(box2Pos, vec3(0.4));

        vec3 box3Pos = rotateY(iTime * 0.3) * (p - vec3(-2.5, -0.5, -2.5));
        float box3 = sdBox(box3Pos, vec3(0.4));

        vec3 box4Pos = rotateY(-iTime * 0.3) * (p - vec3(2.5, -0.5, -2.5));
        float box4 = sdBox(box4Pos, vec3(0.4));

        // Combine objects with material IDs
        // Material 1: Main sphere (blue)
        // Material 2: Torus (gold)
        // Material 3: Orbiting spheres (red/green/cyan)
        // Material 4: Boxes (purple)
        // Material 5: Ground (gray)

        vec2 result = vec2(ground, 5.0);

        if (sphere < result.x) result = vec2(sphere, 1.0);
        if (torus < result.x) result = vec2(torus, 2.0);
        if (orb1 < result.x) result = vec2(orb1, 3.1);
        if (orb2 < result.x) result = vec2(orb2, 3.2);
        if (orb3 < result.x) result = vec2(orb3, 3.3);

        float boxes = min(min(box1, box2), min(box3, box4));
        if (boxes < result.x) result = vec2(boxes, 4.0);

        return result;
    }

    // Calculate normal via gradient
    vec3 calcNormal(vec3 p) {
        vec2 e = vec2(0.001, 0.0);
        return normalize(vec3(
            map(p + e.xyy).x - map(p - e.xyy).x,
            map(p + e.yxy).x - map(p - e.yxy).x,
            map(p + e.yyx).x - map(p - e.yyx).x
        ));
    }

    // Soft shadow
    float softShadow(vec3 ro, vec3 rd, float mint, float maxt, float k) {
        float res = 1.0;
        float t = mint;
        for (int i = 0; i < 32; i++) {
            float h = map(ro + rd * t).x;
            res = min(res, k * h / t);
            t += clamp(h, 0.02, 0.1);
            if (h < 0.001 || t > maxt) break;
        }
        return clamp(res, 0.0, 1.0);
    }

    // Ambient occlusion
    float calcAO(vec3 p, vec3 n) {
        float occ = 0.0;
        float sca = 1.0;
        for (int i = 0; i < 5; i++) {
            float h = 0.01 + 0.12 * float(i);
            float d = map(p + h * n).x;
            occ += (h - d) * sca;
            sca *= 0.95;
        }
        return clamp(1.0 - 3.0 * occ, 0.0, 1.0);
    }

    // Get material color
    vec3 getMaterial(float id) {
        if (id < 1.5) return vec3(0.2, 0.5, 0.9);      // Blue sphere
        if (id < 2.5) return vec3(0.9, 0.7, 0.2);      // Gold torus
        if (id < 3.15) return vec3(0.9, 0.2, 0.3);     // Red orb
        if (id < 3.25) return vec3(0.2, 0.9, 0.3);     // Green orb
        if (id < 3.5) return vec3(0.2, 0.8, 0.9);      // Cyan orb
        if (id < 4.5) return vec3(0.6, 0.3, 0.8);      // Purple boxes
        return vec3(0.4);                               // Gray ground
    }

    // Raymarching
    vec2 raymarch(vec3 ro, vec3 rd) {
        float t = 0.0;
        float mat = 0.0;

        for (int i = 0; i < MAX_STEPS; i++) {
            vec3 p = ro + rd * t;
            vec2 d = map(p);

            if (d.x < SURF_DIST) {
                mat = d.y;
                break;
            }
            if (t > MAX_DIST) break;

            t += d.x;
        }

        return vec2(t, mat);
    }

    // Main rendering
    vec4 main(vec2 fragCoord) {
        // Flip Y for standard 3D coordinate system
        vec2 coord = fragCoord;
        coord.y = iResolution.y - coord.y;

        vec2 uv = (coord - 0.5 * iResolution) / iResolution.y;

        // Camera setup from uniforms
        vec3 ro = iCameraPos;
        vec3 target = iCameraTarget;

        // Camera matrix
        vec3 forward = normalize(target - ro);
        vec3 right = normalize(cross(vec3(0, 1, 0), forward));
        vec3 up = cross(forward, right);

        // Ray direction
        vec3 rd = normalize(uv.x * right + uv.y * up + 1.5 * forward);

        // Sky gradient
        vec3 col = mix(vec3(0.1, 0.1, 0.15), vec3(0.3, 0.4, 0.6), uv.y + 0.5);

        // Raymarch
        vec2 hit = raymarch(ro, rd);
        float t = hit.x;
        float mat = hit.y;

        if (t < MAX_DIST) {
            vec3 p = ro + rd * t;
            vec3 n = calcNormal(p);

            // Material color
            vec3 albedo = getMaterial(mat);

            // Lighting
            vec3 lightDir = normalize(vec3(0.5, 0.8, 0.3));
            vec3 lightCol = vec3(1.0, 0.95, 0.9);

            // Diffuse
            float diff = max(dot(n, lightDir), 0.0);

            // Shadow
            float shadow = softShadow(p + n * 0.01, lightDir, 0.02, 10.0, 16.0);

            // Specular (Blinn-Phong)
            vec3 h = normalize(lightDir - rd);
            float spec = pow(max(dot(n, h), 0.0), 32.0);

            // Ambient occlusion
            float ao = calcAO(p, n);

            // Fresnel rim
            float fresnel = pow(1.0 - max(dot(n, -rd), 0.0), 3.0);

            // Combine lighting
            vec3 ambient = vec3(0.15, 0.17, 0.2) * albedo * ao;
            vec3 diffuse = diff * shadow * lightCol * albedo;
            vec3 specular = spec * shadow * lightCol * 0.5;
            vec3 rim = fresnel * vec3(0.2, 0.3, 0.4) * 0.5;

            col = ambient + diffuse + specular + rim;

            // Ground checkerboard pattern
            if (mat > 4.5) {
                float checker = mod(floor(p.x) + floor(p.z), 2.0);
                col *= 0.8 + 0.2 * checker;
            }

            // Fog
            float fog = 1.0 - exp(-0.015 * t * t);
            col = mix(col, vec3(0.2, 0.25, 0.35), fog);
        }

        // Gamma correction
        col = pow(col, vec3(0.4545));

        // Vignette
        vec2 q = fragCoord / iResolution;
        col *= 0.5 + 0.5 * pow(16.0 * q.x * q.y * (1.0 - q.x) * (1.0 - q.y), 0.2);

        return vec4(col, 1.0);
    }
`;

// Compile shader
let shader = null;
let shaderError = null;

function initShader() {
    try {
        shader = new RuntimeShader(SCENE_SHADER);
        console.log('3D scene shader compiled successfully');
    } catch (e) {
        shaderError = e.message;
        console.error('Shader compilation failed:', e.message);
    }
}

// Calculate camera position from spherical coordinates
function getCameraPosition() {
    const x = Math.cos(cameraPitch) * Math.sin(cameraYaw) * cameraDistance;
    const y = Math.sin(cameraPitch) * cameraDistance;
    const z = Math.cos(cameraPitch) * Math.cos(cameraYaw) * cameraDistance;
    return { x, y, z };
}

// Smooth interpolation for camera movement
function lerp(a, b, t) {
    return a + (b - a) * t;
}

// Update camera with smoothing
function updateCamera() {
    const smoothing = 0.15;
    cameraYaw = lerp(cameraYaw, targetYaw, smoothing);
    cameraPitch = lerp(cameraPitch, targetPitch, smoothing);
    cameraDistance = lerp(cameraDistance, targetDistance, smoothing);
}

// Main draw function
function draw(timestamp) {
    if (startTime === 0) {
        startTime = timestamp;
    }

    const width = canvas.width;
    const height = canvas.height;
    const time = (timestamp - startTime) / 1000.0;

    // Update camera smoothly
    updateCamera();

    // Clear background
    ctx.fillStyle = '#1a1a2e';
    ctx.fillRect(0, 0, width, height);

    if (shader && shader.isValid) {
        // Get camera position
        const cam = getCameraPosition();

        // Update shader uniforms
        shader.setUniform('iResolution', width, height);
        shader.setUniform('iTime', time);
        shader.setUniform('iCameraPos', cam.x, cam.y + 0.5, cam.z);
        shader.setUniform('iCameraTarget', 0, 0, 0);

        // Draw the 3D scene
        shader.drawFullscreen();
    } else if (shaderError) {
        ctx.font = '16px monospace';
        ctx.fillStyle = '#FF6B6B';
        ctx.textAlign = 'center';
        ctx.fillText('Shader Error: ' + shaderError, width / 2, height / 2);
    }

    // Draw UI overlay
    drawUI(width, height, time);

    requestAnimationFrame(draw);
}

function drawUI(width, height, time) {
    // Semi-transparent header
    ctx.fillStyle = 'rgba(0, 0, 0, 0.6)';
    ctx.fillRect(0, 0, width, 50);

    // Title
    ctx.font = 'bold 20px sans-serif';
    ctx.textAlign = 'left';
    ctx.fillStyle = '#4ECDC4';
    ctx.fillText('3D Scene - Orbit Controls', 20, 32);

    // Instructions
    ctx.font = '14px sans-serif';
    ctx.textAlign = 'right';
    ctx.fillStyle = 'rgba(255, 255, 255, 0.7)';
    ctx.fillText('Drag to rotate | Scroll to zoom', width - 20, 32);

    // Bottom info bar
    ctx.fillStyle = 'rgba(0, 0, 0, 0.6)';
    ctx.fillRect(0, height - 40, width, 40);

    // Camera info
    ctx.font = '12px monospace';
    ctx.textAlign = 'left';
    ctx.fillStyle = 'rgba(255, 255, 255, 0.8)';
    const yawDeg = (cameraYaw * 180 / Math.PI).toFixed(1);
    const pitchDeg = (cameraPitch * 180 / Math.PI).toFixed(1);
    ctx.fillText(`Yaw: ${yawDeg}°  Pitch: ${pitchDeg}°  Distance: ${cameraDistance.toFixed(2)}`, 20, height - 15);

    // FPS indicator (approximate)
    ctx.textAlign = 'right';
    ctx.fillText(`Time: ${time.toFixed(1)}s`, width - 20, height - 15);

    // Crosshair at center
    ctx.strokeStyle = 'rgba(255, 255, 255, 0.3)';
    ctx.lineWidth = 1;
    const cx = width / 2;
    const cy = height / 2;
    ctx.beginPath();
    ctx.moveTo(cx - 10, cy);
    ctx.lineTo(cx + 10, cy);
    ctx.moveTo(cx, cy - 10);
    ctx.lineTo(cx, cy + 10);
    ctx.stroke();
}

// Mouse event handlers
canvas.addEventListener('mousedown', (event) => {
    isDragging = true;
    lastMouseX = event.clientX;
    lastMouseY = event.clientY;
});

canvas.addEventListener('mouseup', () => {
    isDragging = false;
});

canvas.addEventListener('mouseleave', () => {
    isDragging = false;
});

canvas.addEventListener('mousemove', (event) => {
    if (!isDragging) return;

    const dx = event.clientX - lastMouseX;
    const dy = event.clientY - lastMouseY;

    // Adjust rotation based on mouse movement
    targetYaw -= dx * 0.01;
    targetPitch += dy * 0.01;

    // Clamp pitch to avoid flipping
    targetPitch = Math.max(-Math.PI / 2 + 0.1, Math.min(Math.PI / 2 - 0.1, targetPitch));

    lastMouseX = event.clientX;
    lastMouseY = event.clientY;
});

// Scroll to zoom
canvas.addEventListener('wheel', (event) => {
    // Zoom in/out based on scroll direction
    targetDistance += event.deltaY * 0.01;

    // Clamp distance
    targetDistance = Math.max(2.0, Math.min(15.0, targetDistance));
});

// Keyboard controls for additional interaction
canvas.addEventListener('keydown', (event) => {
    const key = event.key.toLowerCase();

    // Arrow keys for rotation
    if (key === 'arrowleft') targetYaw += 0.1;
    if (key === 'arrowright') targetYaw -= 0.1;
    if (key === 'arrowup') targetPitch = Math.min(targetPitch + 0.1, Math.PI / 2 - 0.1);
    if (key === 'arrowdown') targetPitch = Math.max(targetPitch - 0.1, -Math.PI / 2 + 0.1);

    // +/- for zoom
    if (key === '=' || key === '+') targetDistance = Math.max(2.0, targetDistance - 0.5);
    if (key === '-') targetDistance = Math.min(15.0, targetDistance + 0.5);

    // Home to reset view
    if (key === 'home' || key === 'h') {
        targetYaw = 0.5;
        targetPitch = 0.3;
        targetDistance = 5.0;
    }
});

// Initialize and start
console.log('Interactive 3D Scene starting...');
console.log('RuntimeShader available:', typeof RuntimeShader !== 'undefined');
initShader();
requestAnimationFrame(draw);
