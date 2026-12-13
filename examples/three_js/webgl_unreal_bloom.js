// The three.js example webgl_postprocessing_unreal_bloom on native MGFX, with an
// ImGui panel in place of lil-gui. Drag to orbit, scroll to zoom.
// https://threejs.org/examples/webgl_postprocessing_unreal_bloom.html (MIT)
// Model: Primary Ion Drive by Mike Murdock, CC BY 4.0. Fetched from the three.js
// repository, so this needs a network connection.
import * as THREE from 'three';
import { OrbitControls } from 'three/addons/controls/OrbitControls.js';
import { GLTFLoader } from 'three/addons/loaders/GLTFLoader.js';
import { EffectComposer } from 'three/addons/postprocessing/EffectComposer.js';
import { RenderPass } from 'three/addons/postprocessing/RenderPass.js';
import { UnrealBloomPass } from 'three/addons/postprocessing/UnrealBloomPass.js';
import { OutputPass } from 'three/addons/postprocessing/OutputPass.js';

const MODEL = 'https://raw.githubusercontent.com/mrdoob/three.js/r180/examples/models/gltf/PrimaryIonDrive.glb';
const params = { threshold: 0, strength: 1, radius: 0, exposure: 1 };

const renderer = new THREE.WebGLRenderer();
renderer.toneMapping = THREE.ReinhardToneMapping;
document.body.appendChild(renderer.domElement);

const scene = new THREE.Scene();
const camera = new THREE.PerspectiveCamera(40, 1, 1, 100);
camera.position.set(-5, 2.5, -3.5);
scene.add(camera);
scene.add(new THREE.AmbientLight(0xcccccc));
camera.add(new THREE.PointLight(0xffffff, 100));

const controls = new OrbitControls(camera, renderer.domElement);
controls.maxPolarAngle = Math.PI * 0.5;
controls.minDistance = 3;
controls.maxDistance = 8;

const bloomPass = new UnrealBloomPass(new THREE.Vector2(innerWidth, innerHeight), 1.5, 0.4, 0.85);
const composer = new EffectComposer(renderer);
composer.addPass(new RenderPass(scene, camera));
composer.addPass(bloomPass);
composer.addPass(new OutputPass());

function resize() {
    const { innerWidth: width, innerHeight: height, devicePixelRatio } = window;
    camera.aspect = width / height;
    camera.updateProjectionMatrix();
    renderer.setPixelRatio(devicePixelRatio);
    renderer.setSize(width, height);
    composer.setPixelRatio(devicePixelRatio);
    composer.setSize(width, height);
}
window.addEventListener('resize', resize);
resize();

let status = 'Loading model...';
setImGuiRender(() => {
    imgui.setNextWindowPos(innerWidth - 316, 16, imgui.Cond.FirstUseEver);
    imgui.setNextWindowSize(300, 190, imgui.Cond.FirstUseEver);
    if (imgui.begin('Unreal bloom')) {
        if (status) imgui.text(status);
        params.threshold = imgui.sliderFloat('threshold', params.threshold, 0, 1);
        params.strength = imgui.sliderFloat('strength', params.strength, 0, 3);
        params.radius = imgui.sliderFloat('radius', params.radius, 0, 1);
        params.exposure = imgui.sliderFloat('exposure', params.exposure, 0.1, 2);
    }
    imgui.end();
});

let mixer;
const clock = new THREE.Clock();
renderer.setAnimationLoop(() => {
    mixer?.update(clock.getDelta());
    controls.update();
    bloomPass.threshold = params.threshold;
    bloomPass.strength = params.strength;
    bloomPass.radius = params.radius;
    renderer.toneMappingExposure = Math.pow(params.exposure, 4);
    composer.render();
});

try {
    const gltf = await new GLTFLoader().loadAsync(MODEL);
    scene.add(gltf.scene);
    mixer = new THREE.AnimationMixer(gltf.scene);
    mixer.clipAction(gltf.animations[0].optimize()).play();
    clock.getDelta();
    status = '';
    console.log('Model loaded');
} catch (error) {
    status = 'Could not load the model';
    console.error(error.message);
}
