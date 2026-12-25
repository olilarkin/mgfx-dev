// Look up callable properties referenced literally by r188. This is a presence
// check only. Conditional paths, optional extensions and fallbacks are included.
import { execFileSync } from 'node:child_process';
import { readFileSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';

export function probe(source, exe, output) {
    const load = name => readFileSync(join(source,'build',name),'utf8');
    const gl = load('three.module.js'), gpu = load('three.webgpu.js');
    const unique = (code,pattern) => [...new Set([...code.matchAll(pattern)].map(m=>m[1]))].sort();
    const calls = {
        gl: unique(gl,/\b_?gl\.(\w+)\s*\(/g),
        fallback: unique(gpu,/\b_?gl\.(\w+)\s*\(/g),
        renderPass: unique(gpu,/\b(?:passEncoderGPU|currentPass|renderPass)\.(\w+)\s*\(/g)
            .filter(name => !name.startsWith('dispatch')),
        computePass: unique(gpu,/\bpassEncoderGPU\.(dispatch\w+)\s*\(/g),
        device: unique(gpu,/\bdevice\.(\w+)\s*\(/g),
        queue: unique(gpu,/\bqueue\.(\w+)\s*\(/g),
        encoder: unique(gpu,/\b(?:encoder|commandEncoder|cmdEncoderGPU)\.(\w+)\s*\(/g)
    };
    const extensions = unique(gl,/\b(?:getExtension|extensions\.(?:get|has))\(\s*['"]([\w-]+)['"]/g);
    const script = join(output,'probe.js');
    writeFileSync(script,`
const calls = ${JSON.stringify(calls)};
const extensions = ${JSON.stringify(extensions)};
const surface = document.createElement('canvas');
const gl = surface.getContext('webgl2',{antialias:true});
const adapter = await navigator.gpu.requestAdapter();
const device = await adapter.requestDevice();
const objects = {gl, fallback:gl, renderPass:GPURenderPassEncoder.prototype,
    computePass:GPUComputePassEncoder.prototype, device,queue:device.queue,encoder:device.createCommandEncoder()};
const report = {};
for (const [key, names] of Object.entries(calls)) {
    report[key] = {checked:names, absent:names.filter(n=>typeof objects[key][n] !== 'function')};
}
report.extensions = {requested:extensions, absent:extensions.filter(n=>!gl.getExtension(n)), advertised:gl.getSupportedExtensions()};
report.webgl = gl.getContextAttributes();
report.features = [...device.features];
report.lostPromise = typeof device.lost?.then === 'function';
report.sameCanvas = surface === document.createElement('canvas');
report.canvas2d = !!document.createElement('canvas').getContext('2d');
report.document = {};
for (const tag of ['div','img','canvas','button','video','svg','style','input']) {
    try {report.document[tag] = !!document.createElement(tag);} catch {report.document[tag] = false;}
}
report.globals = {};
for (const key of ['Worker','OffscreenCanvas','DOMParser','WebAssembly','HTMLVideoElement','HTMLCanvasElement',
    'ImageBitmap','createImageBitmap','ImageData','URL','URLSearchParams','Blob','FileReader','AudioContext',
    'TextDecoder','localStorage','fetch','structuredClone','WebSocket','MutationObserver','XMLHttpRequest']) {
    report.globals[key] = typeof globalThis[key];
}
report.xr = !!navigator.xr;
report.mediaDevices = !!navigator.mediaDevices;
console.log('[surface] '+JSON.stringify(report));
`);
    const log = execFileSync(exe,['run',script,'--headless','--frames','3','--diagnostics=json'],{encoding:'utf8',cwd:output, timeout:20000});
    const result = JSON.parse(log.split('[surface] ')[1].split('\n')[0]);
    writeFileSync(join(output,'surface.json'),JSON.stringify(result,null,2));
}
