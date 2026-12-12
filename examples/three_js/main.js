import * as THREE from 'three/webgpu';
import { OrbitControls } from 'three/addons/controls/OrbitControls.js';

const renderer = new THREE.WebGPURenderer({ antialias: true });
document.body.appendChild(renderer.domElement);

const scene = new THREE.Scene();
scene.background = new THREE.Color(0x10172d);
const camera = new THREE.PerspectiveCamera(42, 1, 0.1, 100);
camera.position.z = 6;
const controls = new OrbitControls(camera, renderer.domElement);
controls.enableDamping = true;

function resize() {
    camera.aspect = window.innerWidth / window.innerHeight;
    camera.updateProjectionMatrix();
    renderer.setPixelRatio(window.devicePixelRatio);
    renderer.setSize(window.innerWidth, window.innerHeight);
}
window.addEventListener('resize', resize);
resize();

const knot = new THREE.Mesh(
    new THREE.TorusKnotGeometry(1, 0.32, 192, 32),
    new THREE.MeshStandardMaterial({ color: 0x54d9ed, roughness: 0.32 })
);
scene.add(knot);
scene.add(new THREE.HemisphereLight(0xc9eaff, 0x514599, 1.4));
const key = new THREE.DirectionalLight(0xffeedc, 3);
key.position.set(3, 5, 4);
scene.add(key);

await renderer.setAnimationLoop(time => {
    knot.rotation.x = time * 0.00037;
    knot.rotation.y = time * 0.00061;
    controls.update();
    renderer.render(scene, camera);
});
