// Run with js_canvas_demo --headless --frames 8. Uses only repository assets.
import { FileLoader } from 'three';
import { HDRLoader } from 'three/addons/loaders/HDRLoader.js';
import { GLTFLoader } from 'three/addons/loaders/GLTFLoader.js';

function check(value, label) {
    if (!value) throw new Error(label);
}
async function rejects(fn, name) {
    try { await fn(); } catch (e) { check(e.name === name, e.message); return; }
    throw new Error('Expected ' + name);
}

const req = new Request('res://package.json?cache=off', {headers: [['X-Test', 'a']]});
req.headers.append('x-test', 'b');
check(req.clone().headers.get('X-TEST') === 'a, b', 'headers');
const response = await fetch(req);
check(response.ok && response.status === 200, 'local fetch');
check((await response.clone().json()).dependencies.three === '0.180.0', 'JSON');
check((await response.arrayBuffer()).byteLength === Number(response.headers.get('content-length')), 'length');
check(response.bodyUsed, 'bodyUsed');
await rejects(() => response.text(), 'TypeError');
check((await fetch('missing.glb')).status === 404, 'missing file');
check((await fetch('package.json', {method:'HEAD'})).ok, 'HEAD');
const controller = new AbortController();
const signal = AbortSignal.any([controller.signal, new AbortController().signal]);
controller.abort();
await rejects(() => fetch(req, {signal}), 'AbortError');
const bytes = new Uint8Array([9, 0, 128, 255, 7]);
const data = bytes.subarray(1, 4);
const blob = new Blob([data], {type:'application/octet-stream'});
data.fill(0);
const url = URL.createObjectURL(blob);
const pending = fetch(url);
URL.revokeObjectURL(url);
check((await (await pending).bytes()).join() === '0,128,255', 'blob snapshot');
await rejects(() => fetch(url), 'TypeError');
check((await (await fetch('data:application/octet-stream,%00%80%FF')).bytes()).join() === '0,128,255', 'percent bytes');
check((await (await fetch('data:application/octet-stream;base64,AID/')).bytes()).join() === '0,128,255', 'base64 bytes');
check(btoa(atob('AID/')) === 'AID/', 'binary string');
const text = 'λ\0🎨';
check(await new Response(text).text() === text, 'UTF-8');
const png = await (await fetch('../webgpu_js_demo/images/crate.png')).blob();
const bitmap = await createImageBitmap(png);
check(bitmap.width > 0 && bitmap.height > 0, 'PNG decode');
bitmap.close();
check(bitmap.width === 0, 'bitmap.close');

let progress;
const file = await new FileLoader().setResponseType('arraybuffer').loadAsync('package.json', e => progress = e);
check(file.byteLength > 0 && progress.lengthComputable &&
    progress.loaded === file.byteLength && progress.total === file.byteLength, 'FileLoader progress');
const gltf = await new GLTFLoader().parseAsync(JSON.stringify({
    asset: {version:'2.0'}, scenes: [{nodes:[0]}], nodes: [{mesh:0}],
    meshes: [{primitives:[{attributes:{POSITION:0}}]}],
    buffers: [{byteLength:36, uri:'data:application/octet-stream;base64,AAAAAAAAAAAAAAAAAACAPwAAAAAAAAAAAAAAAAAAgD8AAAAA'}],
    bufferViews: [{buffer:0, byteLength:36}],
    accessors: [{bufferView:0, componentType:5126, count:3, type:'VEC3', min:[0,0,0], max:[1,1,0]}]
}), '');
check(gltf.scene.children[0].geometry.attributes.position.getY(2) === 1, 'glTF data URI');
// A minimal RGBE file exercises the HDR parser through a binary blob URL.
const hdrUrl = URL.createObjectURL(new Blob([
    '#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n-Y 1 +X 1\n',
    new Uint8Array([128, 64, 32, 129])
]));
const hdr = await new HDRLoader().loadAsync(hdrUrl);
URL.revokeObjectURL(hdrUrl);
check(hdr.image.width === 1 && hdr.image.data[0] > hdr.image.data[1], 'HDRLoader');
hdr.dispose();

// Build a GLB with an embedded PNG. GLTFLoader revokes the temporary
// blob URL before the GPU uses the image.
const pngBytes = new Uint8Array(await png.arrayBuffer());
const coords = new Float32Array([0,0,0, 1,0,0, 0,1,0]);
const binLength = (coords.byteLength + png.size + 3) & ~3;
const doc = {
    asset:{version:'2.0'}, scenes:[{nodes:[0]}], nodes:[{mesh:0}],
    meshes:[{primitives:[{attributes:{POSITION:0}, material:0}]}],
    materials:[{pbrMetallicRoughness:{baseColorTexture:{index:0}}}],
    textures:[{source:0}], images:[{bufferView:1, mimeType:'image/png'}],
    buffers:[{byteLength:binLength}],
    bufferViews:[{buffer:0, byteLength:coords.byteLength},
                 {buffer:0, byteOffset:coords.byteLength, byteLength:png.size}],
    accessors:[{bufferView:0, componentType:5126, count:3, type:'VEC3', min:[0,0,0], max:[1,1,0]}]
};
const json = JSON.stringify(doc);
const jsonBytes = new TextEncoder().encode(json.padEnd((json.length + 3) & ~3));
const glb = new ArrayBuffer(28 + jsonBytes.length + binLength);
new Uint32Array(glb, 0, 5).set([0x46546c67, 2, glb.byteLength, jsonBytes.length, 0x4e4f534a]);
new Uint8Array(glb, 20).set(jsonBytes);
new Uint32Array(glb, 20 + jsonBytes.length, 2).set([binLength, 0x004e4942]);
const bin = new Uint8Array(glb, 28 + jsonBytes.length);
bin.set(new Uint8Array(coords.buffer));
bin.set(pngBytes, coords.byteLength);
const glbUrl = URL.createObjectURL(new Blob([glb], {type:'model/gltf-binary'}));
const model = await new GLTFLoader().loadAsync(glbUrl);
URL.revokeObjectURL(glbUrl);
const image = model.scene.children[0].material.map.image;
check(image instanceof ImageBitmap && image.width > 0, 'embedded GLB texture');

const device = await (await navigator.gpu.requestAdapter()).requestDevice();
const size = [image.width, image.height];
const desc = {size, format:'rgba8unorm', usage:GPUTextureUsage.COPY_DST | GPUTextureUsage.COPY_SRC};
const src = device.createTexture(desc), dst = device.createTexture(desc);
device.queue.copyExternalImageToTexture({source:image}, {texture:src}, size);
image.close();
const bytesPerRow = Math.ceil(size[0] * 4 / 256) * 256;
const readback = device.createBuffer({size:bytesPerRow * size[1],
    usage:GPUBufferUsage.MAP_READ | GPUBufferUsage.COPY_DST});
const encoder = device.createCommandEncoder();
encoder.copyTextureToTexture({texture:src}, {texture:dst}, size);
encoder.copyTextureToBuffer({texture:dst}, {buffer:readback, bytesPerRow}, size);
device.queue.submit([encoder.finish()]);
await readback.mapAsync(GPUMapMode.READ);
const pixels = new Uint8Array(readback.getMappedRange());
check(pixels.some(byte => byte !== 0), 'GPU readback');
readback.unmap();
readback.destroy();
src.destroy();
dst.destroy();
console.log('Asset API checks passed');
