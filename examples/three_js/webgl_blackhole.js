// A black hole, ray marched in GLSL on WebGLRenderer. Drag to orbit, scroll to zoom.
// Each pixel's light ray is bent by gravity on its way past the hole, which is what
// folds the far side of the flat accretion disk up over the top and under the bottom.
import * as THREE from 'three';
import { OrbitControls } from 'three/addons/controls/OrbitControls.js';

const renderer = new THREE.WebGLRenderer();
document.body.appendChild(renderer.domElement);

const camera = new THREE.PerspectiveCamera(50, 1, 0.1, 100);
camera.position.set(0, 2.1, 17);
const controls = new OrbitControls(camera, renderer.domElement);
controls.enableDamping = true;
controls.enablePan = false;
controls.minDistance = 7;
controls.maxDistance = 30;
controls.autoRotate = true;
controls.autoRotateSpeed = 0.35;

// Fullscreen passes. Render targets are RGBA8, so light is stored as sqrt(c / (1 + c)),
// with dither: that keeps highlights above 1 and does not band in the dark sky.
const quadCamera = new THREE.OrthographicCamera(-1, 1, 1, -1, 0, 1);
const quadScene = new THREE.Scene();
const quad = new THREE.Mesh(new THREE.PlaneGeometry(2, 2));
quad.frustumCulled = false;
quadScene.add(quad);

const common = `
    precision highp float;
    varying vec2 vUv;
    float grain(float seed) { return fract(sin(dot(gl_FragCoord.xy + seed, vec2(12.9898, 78.233))) * 43758.5453) - 0.5; }
    vec3 encode(vec3 c) { return sqrt(c / (1.0 + c)) + grain(0.0) / 255.0; }
    vec3 decode(vec3 c) { c *= c; return c / max(1.0 - c, 0.004); }
`;
function pass(uniforms, fragmentShader) {
    return new THREE.ShaderMaterial({
        uniforms, depthTest: false, depthWrite: false, toneMapped: false,
        vertexShader: 'varying vec2 vUv; void main() { vUv = uv; gl_Position = vec4(position.xy, 0.0, 1.0); }',
        fragmentShader: common + fragmentShader
    });
}

const hole = pass({
    time: { value: 0 }, eye: { value: camera.position },
    toWorld: { value: new THREE.Matrix3() }, lens: { value: new THREE.Vector2() }
}, `
    uniform float time;
    uniform vec3 eye;
    uniform mat3 toWorld;
    uniform vec2 lens;

    const float INNER = 2.6, OUTER = 9.5;   // disk radii; the horizon is at 1

    float hash(vec3 p) {
        p = fract(p * vec3(0.1031, 0.1030, 0.0973));
        p += dot(p, p.yxz + 33.33);
        return fract((p.x + p.y) * p.z);
    }
    float noise(vec3 p) {
        vec3 i = floor(p), f = fract(p);
        f = f * f * (3.0 - 2.0 * f);
        return mix(
            mix(mix(hash(i), hash(i + vec3(1,0,0)), f.x),
                mix(hash(i + vec3(0,1,0)), hash(i + vec3(1,1,0)), f.x), f.y),
            mix(mix(hash(i + vec3(0,0,1)), hash(i + vec3(1,0,1)), f.x),
                mix(hash(i + vec3(0,1,1)), hash(i + vec3(1,1,1)), f.x), f.y), f.z);
    }
    float fbm(vec3 p) {
        float sum = 0.0, amp = 0.5;
        for (int i = 0; i < 5; i++) { sum += amp * noise(p); p = p * 2.03 + 7.1; amp *= 0.5; }
        return sum;
    }

    vec3 stars(vec3 d, float scale, float density) {
        vec3 p = d * scale, cell = floor(p);
        float h = hash(cell);
        if (h > density) return vec3(0.0);
        vec3 centre = 0.3 + 0.4 * vec3(hash(cell + 11.0), hash(cell + 23.0), hash(cell + 37.0));
        float spot = exp(-90.0 * dot(fract(p) - centre, fract(p) - centre));
        float power = pow(hash(cell + 51.0), 6.0) * 5.0 + 0.35;
        return spot * power * mix(vec3(1.0, 0.72, 0.5), vec3(0.6, 0.78, 1.0), hash(cell + 71.0));
    }
    vec3 sky(vec3 d) {
        vec3 c = stars(d, 45.0, 0.06) + 0.6 * stars(d.zxy, 90.0, 0.07);
        float band = exp(-9.0 * pow(dot(d, normalize(vec3(0.35, 0.85, 0.4))), 2.0));
        float dust = fbm(d * 3.5 + 4.0);
        c += band * dust * dust * mix(vec3(0.10, 0.06, 0.16), vec3(0.32, 0.17, 0.10), fbm(d * 2.0 + 20.0));
        return c;
    }

    // Streaks that orbit at Kepler speed. The inner edge laps the outer one, which
    // would wind the pattern up without end, so two copies take turns starting over.
    float streaks(float r, float angle, float phase, float seed) {
        float a = angle + phase * 9.0 * pow(r, -1.5) * 2.2;
        return fbm(vec3(cos(a) * 2.2, sin(a) * 2.2, r * 3.2 + seed)) * 0.6
             + fbm(vec3(cos(a) * 5.0, sin(a) * 5.0, r * 9.0 + seed)) * 0.5;
    }
    vec4 disk(vec3 p, vec3 ray) {
        float r = length(p.xz);
        if (r < INNER || r > OUTER) return vec4(0.0);
        float angle = atan(p.z, p.x);
        float t = time / 9.0, a = fract(t), b = fract(t + 0.5);
        float gas = mix(streaks(r, angle, a, floor(t) * 5.0),
                        streaks(r, angle, b, floor(t + 0.5) * 5.0 + 40.0), abs(2.0 * a - 1.0));
        float edge = smoothstep(INNER, INNER + 0.5, r) * smoothstep(OUTER, OUTER - 5.0, r);
        float density = edge * smoothstep(0.25, 0.8, gas);

        // Gas moving towards the viewer is bluer and brighter, and light loses
        // energy on its way out of the gravity well.
        vec3 velocity = vec3(p.z, 0.0, -p.x) / r * sqrt(0.5 / (r - 1.0));
        float beta2 = dot(velocity, velocity);
        float shift = sqrt(1.0 - beta2) / (1.0 + dot(velocity, ray)) * sqrt(1.0 - 1.0 / r);
        float heat = pow(INNER / r, 0.75) * shift;
        vec3 colour = mix(vec3(1.0, 0.20, 0.03), vec3(1.0, 0.58, 0.22), smoothstep(0.18, 0.5, heat));
        colour = mix(colour, vec3(0.85, 0.92, 1.0), smoothstep(0.5, 1.15, heat));
        float light = 7.0 * pow(heat, 1.9) * shift * (0.35 + gas);
        return vec4(colour * light, clamp(density * 1.25, 0.0, 0.96));
    }

    void main() {
        vec3 p = eye;
        vec3 v = normalize(toWorld * vec3((vUv * 2.0 - 1.0) * lens, -1.0));
        vec3 h = cross(p, v);
        float h2 = dot(h, h);
        vec3 light = vec3(0.0);
        float through = 1.0;
        bool captured = false;

        for (int i = 0; i < 260; i++) {
            float r = length(p);
            if (r < 1.0) { captured = true; break; }
            if ((r > 32.0 && dot(p, v) > 0.0) || through < 0.02) break;
            // Photon path around a Schwarzschild black hole
            float dt = clamp(0.09 * (r - 0.6), 0.025, 1.2);
            vec3 a = -1.5 * h2 * p / pow(r, 5.0);
            vec3 mid = p + v * dt * 0.5 + a * dt * dt * 0.125;
            v += -1.5 * h2 * mid / pow(length(mid), 5.0) * dt;
            vec3 next = p + (v * dt);
            if (p.y * next.y < 0.0) {
                vec4 gas = disk(mix(p, next, p.y / (p.y - next.y)), normalize(v));
                light += through * gas.rgb * gas.a;
                through *= 1.0 - gas.a;
            }
            p = next;
        }
        if (!captured) light += through * sky(normalize(v));
        gl_FragColor = vec4(encode(light), 1.0);
    }
`);

const bright = pass({ map: { value: null } }, `
    uniform sampler2D map;
    void main() {
        vec3 c = decode(texture2D(map, vUv).rgb);
        float l = max(c.r, max(c.g, c.b));
        gl_FragColor = vec4(encode(c * smoothstep(0.5, 2.0, l)), 1.0);
    }
`);
const blur = pass({ map: { value: null }, offset: { value: new THREE.Vector2() } }, `
    uniform sampler2D map;
    uniform vec2 offset;
    void main() {
        vec3 sum = vec3(0.0);
        float total = 0.0;
        for (int i = -8; i <= 8; i++) {
            float x = float(i), w = exp(-x * x / 24.0);
            sum += w * decode(texture2D(map, vUv + offset * x).rgb);
            total += w;
        }
        gl_FragColor = vec4(encode(sum / total), 1.0);
    }
`);
const LEVELS = 4;
const composite = pass({
    map: { value: null }, time: { value: 0 },
    ...Object.fromEntries(Array.from({ length: LEVELS }, (_, i) => ['bloom' + i, { value: null }]))
}, `
    uniform sampler2D map, bloom0, bloom1, bloom2, bloom3;
    uniform float time;
    void main() {
        vec3 c = decode(texture2D(map, vUv).rgb);
        c += 0.20 * decode(texture2D(bloom0, vUv).rgb) + 0.18 * decode(texture2D(bloom1, vUv).rgb)
           + 0.16 * decode(texture2D(bloom2, vUv).rgb) + 0.14 * decode(texture2D(bloom3, vUv).rgb);
        vec2 q = vUv - 0.5;
        c *= 1.0 - 0.9 * dot(q, q);
        c *= 0.8;
        c = clamp(c * (2.51 * c + 0.03) / (c * (2.43 * c + 0.59) + 0.14), 0.0, 1.0);   // ACES
        c = pow(c, vec3(1.0 / 2.2));
        c += grain(fract(time) * 61.0) / 128.0;
        gl_FragColor = vec4(c, 1.0);
    }
`);

const target = () => new THREE.WebGLRenderTarget(1, 1, { depthBuffer: false });
const image = target();
const bloom = Array.from({ length: LEVELS }, () => [target(), target()]);

function draw(material, output) {
    quad.material = material;
    renderer.setRenderTarget(output);
    renderer.render(quadScene, quadCamera);
}

function resize() {
    // Every frame is read back to the CPU, so do not go to the full Retina size.
    renderer.setPixelRatio(Math.min(window.devicePixelRatio, 1.5));
    renderer.setSize(window.innerWidth, window.innerHeight);
    const { width, height } = renderer.domElement;
    image.setSize(width, height);
    bloom.forEach((pair, i) => pair.forEach(t =>
        t.setSize(Math.max(1, width >> (i + 1)), Math.max(1, height >> (i + 1)))));
    camera.aspect = width / height;
    camera.updateProjectionMatrix();
    const tan = Math.tan(THREE.MathUtils.degToRad(camera.fov / 2));
    hole.uniforms.lens.value.set(tan * camera.aspect, tan);
}
window.addEventListener('resize', resize);
resize();

const roll = new THREE.Matrix4().makeRotationZ(0.16);
const view = new THREE.Matrix4();
renderer.setAnimationLoop(ms => {
    controls.update();
    camera.updateMatrixWorld();
    hole.uniforms.toWorld.value.setFromMatrix4(view.multiplyMatrices(camera.matrixWorld, roll));
    hole.uniforms.time.value = composite.uniforms.time.value = ms / 1000;
    draw(hole, image);

    let source = image;
    bloom.forEach(([a, b], i) => {
        const material = i ? blur : bright;
        if (i) blur.uniforms.offset.value.set(0, 0);
        material.uniforms.map.value = source.texture;
        draw(material, a);
        blur.uniforms.map.value = a.texture;
        blur.uniforms.offset.value.set(1 / a.width, 0);
        draw(blur, b);
        blur.uniforms.map.value = b.texture;
        blur.uniforms.offset.value.set(0, 1 / a.height);
        draw(blur, a);
        composite.uniforms['bloom' + i].value = a.texture;
        source = a;
    });
    composite.uniforms.map.value = image.texture;
    draw(composite, null);
});
