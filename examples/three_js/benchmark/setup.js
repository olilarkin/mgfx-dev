// Test-only equivalents of r180's deterministic-injection.js and clean-page.js.
// Keep UUID generation out of the seeded sequence (see the runner's build copy).
let seed = Math.PI / 4;
Math._random = Math.random;
Math.random = () => {
    const x = Math.sin(seed++) * 10000;
    return x - Math.floor(x);
};
let frame = 0;
const now = () => frame * 16;
Date.now = Date.prototype.getTime = now;
Object.defineProperty(globalThis, 'performance', {value: {now, timeOrigin: 0}});
const raf = requestAnimationFrame;
globalThis.requestAnimationFrame = window.requestAnimationFrame = cb =>
    raf(() => { if (frame++ < 2) cb(now()); });
Object.defineProperty(window, 'devicePixelRatio', {value: 1});
Object.assign(window, { TESTING: true, performance, Date, Math, navigator });
globalThis.location = window.location = {search: '', hash: '', href: 'http://localhost/examples/'};

// A screenshot of an empty native window is not a successful render.
const submit = GPUQueue.prototype.submit;
let submitted = false;
GPUQueue.prototype.submit = function (buffers) {
    submit.call(this, buffers);
    if (!submitted && buffers.length) {
        submitted = true;
        console.log('[benchmark] submitted');
    }
};
