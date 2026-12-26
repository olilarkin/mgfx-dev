// The two main canvases share a window. A larger hidden buffer stays offscreen.
const sketches = [];
for (let index = 0; index < 2; ++index) {
    new p5(p => {
        p.setup = () => {
            p.createCanvas(index ? 80 : 96, index ? 40 : 64, p.WEBGL);
            p.pixelDensity(1);
            if (!index) p.createGraphics(200, 200);
            p.noLoop();
            sketches[index] = p;
        };
        p.draw = () => {
            p.background(index ? 'blue' : 'red');
            if (!index) return;
            requestAnimationFrame(() => {
                const [first, second] = sketches;
                if (first.canvas.getBoundingClientRect().top !== 0 ||
                    second.canvas.getBoundingClientRect().top !== 64 ||
                    first.get(0, 0).join() !== '255,0,0,255' ||
                    second.get(0, 0).join() !== '0,0,255,255')
                    throw Error('Unexpected canvas layout or contents');
                console.log('P5 MULTIPLE CANVASES PASS');
            });
        };
    });
}
