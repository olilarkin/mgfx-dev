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
console.log('Three.js WebGL smoke test passed');
