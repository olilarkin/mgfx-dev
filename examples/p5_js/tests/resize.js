// Drive the native window independently of resizeCanvas, as a user resize does.
new p5(p => {
    let buffer;
    p.setup = () => {
        p.createCanvas(320, 180);
        p.pixelDensity(2);
        buffer = p.createGraphics(12, 8);
        p.noLoop();
    };
    p.draw = () => {
        p.background(30);
        const el = p.canvas;
        if (el.width !== 2 * p.width || el.height !== 2 * p.height ||
            buffer.width !== 12 || buffer.height !== 8)
            throw Error('Wrong backing surface or offscreen size');
        if (p.frameCount === 1) {
            requestAnimationFrame(() => _window_setSize(640, 350, true));
        } else if (p.width === 640 && p.height === 350) {
            requestAnimationFrame(() => _window_setSize(320, 180, true));
        } else if (p.frameCount === 3 && p.width === 320 && p.height === 180) {
            console.log('P5 RESIZE PASS');
        }
    };
});
