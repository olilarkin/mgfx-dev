// Run with js_canvas_demo --headless --frames 4.
import * as THREE from 'three';
import { Mesh } from 'three/webgpu';

const renderer = new THREE.WebGLRenderer();
const gl = renderer.getContext();
if (THREE.Mesh !== Mesh || gl !== renderer.domElement.getContext('webgl2'))
    throw Error('Unexpected Three.js module or canvas identity');

const scene = new THREE.Scene();
const camera = new THREE.OrthographicCamera(-1, 1, 1, -1, 0.1, 10);
camera.position.z = 1;
const material = new THREE.ShaderMaterial({
    uniforms: { tint: { value: new THREE.Vector3(1, 0, 0) } },
    vertexShader: 'void main() { gl_Position = vec4(position, 1.0); }',
    fragmentShader: 'uniform vec3 tint; void main() { gl_FragColor = vec4(tint, 1.0); }'
});
const plane = new THREE.Mesh(new THREE.PlaneGeometry(), material);
scene.add(plane);

function check(size, expected) {
    renderer.setSize(size, size);
    renderer.render(scene, camera);
    const pixels = new Uint8Array(6).fill(99);
    gl.readPixels(size/2, size/2, 1, 1, gl.RGBA, gl.UNSIGNED_BYTE, pixels.subarray(1, 5));
    const error = gl.getError();
    if (pixels.join() !== '99,' + expected + ',255,99' || error !== gl.NO_ERROR)
        throw Error('WebGL readback ' + pixels + ', GL error ' + error);
}
check(64, '255,0,0');
material.uniforms.tint.value.set(0, 1, 0);
check(96, '0,255,0');

// A second canvas may use WebGL 1 while the renderer keeps its WebGL 2
// programs and textures. Detaching a canvas must preserve its contents.
const other = document.createElement('canvas');
document.body.appendChild(other);
const legacy = other.getContext('webgl');
if (!legacy || legacy.canvas !== other || legacy !== other.getContext('experimental-webgl') ||
    other.getContext('webgl2') || gl.canvas !== renderer.domElement)
    throw Error('Unexpected WebGL canvas identity');
legacy.clearColor(0, 0, 1, 1);
legacy.clear(legacy.COLOR_BUFFER_BIT);
document.body.removeChild(other);
check(64, '0,255,0');
const blue = new Uint8Array(4);
legacy.readPixels(0, 0, 1, 1, legacy.RGBA, legacy.UNSIGNED_BYTE, blue);
if (blue.join() !== '0,0,255,255' || legacy.getError()) throw Error('WebGL canvas isolation');

// Half-float render targets keep light above 1. Post-processing passes need them.
const hdr = new THREE.WebGLRenderTarget(8, 8, { type: THREE.HalfFloatType });
renderer.setRenderTarget(hdr);
material.uniforms.tint.value.set(4, 0, 0);
renderer.render(scene, camera);
const half = new Uint16Array(4);
renderer.readRenderTargetPixels(hdr, 4, 4, 1, 1, half);
if (THREE.DataUtils.fromHalfFloat(half[0]) !== 4 || gl.getError() !== gl.NO_ERROR)
    throw Error('Half-float readback ' + half);
renderer.setRenderTarget(null);

// Wider than 4096 pixels, as on large high-DPI displays
renderer.setSize(6000, 16);
if (gl.drawingBufferWidth !== 6000 || gl.getError() !== gl.NO_ERROR) throw Error('Large drawing buffer');
console.log('Three.js WebGL smoke test passed');
