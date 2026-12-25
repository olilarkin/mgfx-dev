// Observe real draws. Queue writes, clears and startup submissions alone don't qualify.
const seen = new Set();
let context;
function watch(proto, methods, marker) {
    for (const name of methods) {
        const original = proto?.[name];
        if (!original) continue;
        proto[name] = function (...args) {
            const result = original.apply(this, args);
            if (marker === 'gl') context = this;
            if (!seen.has(marker) && (marker !== 'submit' || args[0]?.length)) {
                console.log('[draw] ' + marker);
                seen.add(marker);
            }
            return result;
        };
    }
}
watch(globalThis.WebGL2RenderingContext?.prototype,
    ['drawArrays', 'drawElements', 'drawArraysInstanced', 'drawElementsInstanced'], 'gl');
watch(typeof GPURenderPassEncoder === "undefined" ? null : GPURenderPassEncoder.prototype,
    ['draw', 'drawIndexed', 'drawIndirect', 'drawIndexedIndirect', 'executeBundles'], 'gpu');
watch(typeof GPUQueue === "undefined" ? null : GPUQueue.prototype, ['submit'], 'submit');
const raf = requestAnimationFrame;
let frames = 0;
raf(function sample() {
    if (++frames < 7) return raf(sample);
    const error = context?.getError();
    if (error) console.log('[GL error] 0x' + error.toString(16));
});
