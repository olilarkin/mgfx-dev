function setup() {
    createCanvas(120, 80, WEBGL);
    pixelDensity(1);
    noLoop();
}

function draw() {
    background(20, 30, 40);
    noStroke();
    fill(255, 0, 0);
    box(30);
    const gl = drawingContext;
    const pixel = new Uint8Array(4);
    gl.readPixels(60, 40, 1, 1, gl.RGBA, gl.UNSIGNED_BYTE, pixel);
    if (pixel.join() !== '255,0,0,255') throw Error('Unexpected box pixel ' + pixel);
    gl.readPixels(0, 0, 1, 1, gl.RGBA, gl.UNSIGNED_BYTE, pixel);
    if (pixel.join() !== '20,30,40,255') throw Error('Unexpected background ' + pixel);
    console.log('P5 WEBGL SMOKE PASS');
}
