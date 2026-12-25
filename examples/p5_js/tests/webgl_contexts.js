// p5 replaces the canvas when changing attributes after createCanvas.
let original;
function setup() {
    createCanvas(96, 64, WEBGL);
    pixelDensity(1);
    original = drawingContext;
    setAttributes('antialias', true);
    noLoop();
}

function draw() {
    const gl = drawingContext;
    if (gl === original || gl.canvas === original.canvas ||
        gl.canvas.getContext('webgl2') !== gl || gl.canvas.getContext('webgl') ||
        gl.canvas.getContext('2d') || gl.getContextAttributes().antialias !== (gl.getParameter(gl.SAMPLES) > 0))
        throw Error('Wrong context after setAttributes');

    original.clearColor(1, 0, 0, 1);
    original.clear(original.COLOR_BUFFER_BIT);
    const pg = createGraphics(31, 21, WEBGL);
    const other = pg.drawingContext;
    pg.background(40, 150, 230);
    other.pixelStorei(other.PACK_ALIGNMENT, 8);
    const fb = other.createFramebuffer();
    other.bindFramebuffer(other.FRAMEBUFFER, fb);
    const copy = createGraphics(31, 21);
    copy.image(pg, 0, 0);
    if (copy.get(2, 2).join() !== '40,150,230,255' ||
        other.getParameter(other.PACK_ALIGNMENT) !== 8 ||
        other.checkFramebufferStatus(other.FRAMEBUFFER) === other.FRAMEBUFFER_COMPLETE)
        throw Error('WebGL to 2D copy or read state');
    if (!pg.canvas.toDataURL().startsWith('data:image/png;base64,iVBOR') ||
        pg.canvas.toDataURL() !== copy.canvas.toDataURL()) throw Error('Canvas snapshots differ');
    other.bindFramebuffer(other.FRAMEBUFFER, null);
    other.deleteFramebuffer(fb);
    other.pixelStorei(other.PACK_ALIGNMENT, 4);

    background(0);
    image(pg, -10, -10);
    if (get(48, 32).join() !== '40,150,230,255') throw Error('WebGL texture copy');
    const pixel = new Uint8Array(4);
    original.readPixels(0, 0, 1, 1, original.RGBA, original.UNSIGNED_BYTE, pixel);
    if (pixel.join() !== '255,0,0,255') throw Error('Detached canvas lost its drawing buffer');

    if (gl.getError() || other.getError()) throw Error('Unexpected GL error');
    const buffer = other.createBuffer();
    gl.bindBuffer(gl.ARRAY_BUFFER, buffer);
    if (gl.getError() !== gl.INVALID_OPERATION || other.getError()) throw Error('Foreign buffer accepted');
    other.deleteBuffer(buffer);
    console.log('P5 WEBGL CONTEXTS PASS');
}
