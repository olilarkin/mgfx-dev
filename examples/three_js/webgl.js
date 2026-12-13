import * as THREE from 'three';

const renderer = new THREE.WebGLRenderer();
document.body.appendChild(renderer.domElement);
const scene = new THREE.Scene();
scene.background = new THREE.Color(0x162338);
const camera = new THREE.PerspectiveCamera(45, innerWidth / innerHeight, 0.1, 100);
camera.position.z = 4;
function resize() {
    camera.aspect = window.innerWidth / window.innerHeight;
    camera.updateProjectionMatrix();
    renderer.setPixelRatio(window.devicePixelRatio);
    renderer.setSize(window.innerWidth, window.innerHeight);
}
window.addEventListener('resize', resize);
resize();
const knot = new THREE.Mesh(new THREE.TorusKnotGeometry(0.85, 0.27, 128, 24), new THREE.MeshNormalMaterial());
scene.add(knot);
renderer.setAnimationLoop(time => {
    knot.rotation.y = time * 0.001;
    renderer.render(scene, camera);
});
