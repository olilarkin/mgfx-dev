// Adapt r188 deterministic-injection.js to MGFX. Let local assets settle first.
let seed = Math.PI / 4;
Math._random = Math.random;
Math.random = () => {
    const x = Math.sin(seed++) * 10000;
    return x - Math.floor(x);
};
const now = () => 0;
Date.now = Date.prototype.getTime = now;
Object.defineProperty(globalThis, 'performance', {value: {now, timeOrigin: 0}});
const raf = requestAnimationFrame;
let started = false;
raf(() => raf(() => { started = true; }));
let finished = false;
globalThis.requestAnimationFrame = window.requestAnimationFrame = cb => {
    if (finished) return;
    return raf(function tick() {
        if (!started) return raf(tick);
        finished = true;
        cb(0);
    });
};
Object.defineProperty(window, 'devicePixelRatio', {value: 1});
Object.assign(window, { TESTING: true, performance, Date, Math, navigator });
globalThis.location = window.location = {search: '', hash: '', href: 'http://localhost/examples/'};
