function setup() {
    createCanvas(120, 80);
    pixelDensity(1);
    noLoop();
    background(28);
    const pg = createGraphics(40, 40);
    pg.background(19, 86, 155);
    pg.noStroke();
    pg.fill(200, 21, 62);
    pg.circle(20, 20, 24);
    image(pg, 10, 10);
    loadPixels();
    pixels[0] = 241;
    updatePixels();
}

function draw() {
    if (frameCount !== 1 || get(0,0)[0] !== 241 ||
        get(30,30)[0] !== 200 || get(11,11)[2] !== 155 || get(75,70)[0] !== 28)
        throw new Error('Unexpected sketch state');
    console.log('P5 SMOKE PASS');
}
