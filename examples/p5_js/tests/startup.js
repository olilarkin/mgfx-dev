// p5 2.x owns the async setup pipeline. A second loader bridge would either
// pass a placeholder to draw or wait forever for a callback.
let setupCount = 0;
let payload;

async function setup() {
    if (++setupCount !== 1 || window.p5 !== p5 || !p5.VERSION.startsWith('2.'))
        throw Error('Expected one p5 2.x global instance');
    if (!(windowWidth > 0 && windowHeight > 0))
        throw Error('Missing layout viewport');
    createCanvas(windowWidth, windowHeight);
    noLoop();
    payload = await loadJSON('startup.json');

    const cyclic = {};
    cyclic.self = cyclic;
    console.log(cyclic);

    // Check both listener targets used by the p5 remove lifecycle.
    const controller = new AbortController();
    let calls = 0;
    const element = document.querySelector('canvas');
    for (const target of [window, element]) {
        target.addEventListener('probe', () => ++calls, { signal: controller.signal });
        target.dispatchEvent(new Event('probe'));
    }
    controller.abort();
    for (const target of [window, element]) target.dispatchEvent(new Event('probe'));
    if (calls !== 2) throw Error('Abort did not remove p5 event listeners');
}

function draw() {
    if (frameCount !== 1 || setupCount !== 1 || payload?.value !== 42)
        throw Error('First draw did not await setup');
    background(payload.value);
    if (get(0, 0)[0] !== 42) throw Error('Unexpected first frame');
    console.log('P5 STARTUP PASS', p5.VERSION);
}
