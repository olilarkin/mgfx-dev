import * as THREE from 'three';
import { WebGPURenderer } from 'three/webgpu';
import { color } from 'three/tsl';

if (THREE.WebGLRenderer !== WebGPURenderer || color !== THREE.TSL.color)
    throw new Error('Three.js imports must share one module instance');

const renderer = new THREE.WebGLRenderer();
renderer.setSize(300, 200);
document.body.appendChild(renderer.domElement);
await renderer.init();

// Verify both mapped vertex uploads and partial typed array updates by readback.
const device = renderer.backend.device;
const source = device.createBuffer({
    size: 12, mappedAtCreation: true,
    usage: GPUBufferUsage.COPY_SRC | GPUBufferUsage.COPY_DST
});
new Uint32Array(source.getMappedRange()).set([10, 20, 30]);
source.unmap();
device.queue.writeBuffer(source, 4, new Uint32Array([0, 1, 25, 3]).subarray(1), 1, 1);
const result = device.createBuffer({
    size: 12, usage: GPUBufferUsage.COPY_DST | GPUBufferUsage.MAP_READ
});
const encoder = device.createCommandEncoder();
encoder.copyBufferToBuffer(source, 0, result, 0, 12);
device.queue.submit([encoder.finish()]);
await result.mapAsync(GPUMapMode.READ);
const values = new Uint32Array(result.getMappedRange());
if (values.join() !== '10,25,30') throw new Error('Unexpected GPU data ' + values);
result.unmap();
result.destroy();
source.destroy();

const scene = new THREE.Scene();
const camera = new THREE.PerspectiveCamera(60, 1.5, 0.1, 100);
camera.position.z = 3;
const map = await new THREE.TextureLoader().loadAsync('../webgpu_js_demo/images/crate.png');
const cube = new THREE.Mesh(new THREE.BoxGeometry(), new THREE.MeshBasicMaterial({ map }));
cube.rotation.set(0.35, 0.6, 0);
scene.add(cube);

// A single render must still be visible on a later frame.
renderer.render(scene, camera);
if (!renderer.info.render.calls) throw new Error('No Three.js draw calls');
console.log('Three.js smoke test passed');
