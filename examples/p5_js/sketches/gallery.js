// Click or use 1–3 to change scenes. Move the pointer to steer. Space pauses.
let scene = 0;
let time = 0;
let pointer = 0;
let sky;
let stars;

function setup() {
    createCanvas(800, 500);
    pixelDensity(1);
    randomSeed(37);
    noiseSeed(37);
    sky = paintSky();
    stars = Array.from({ length: 460 }, () => ({
        angle: random(TWO_PI), radius: random(0.06, 1),
        speed: random(0.7, 1.4), size: random(0.6, 2.4)
    }));
}

function draw() {
    time += min(50, deltaTime) / 1000;
    pointer += ((mouseX ? constrain(mouseX / width, 0, 1) - 0.5 : 0) - pointer) * 0.08;
    noStroke();
    if (scene === 0) {
        // Fill the view without stretching the sun or the cached landscape.
        const zoom = max(width / 800, height / 500);
        translate((width - 800 * zoom) / 2, (height - 500 * zoom) / 2);
        scale(zoom);
        afterglow();
    }
    if (scene === 1) waveMachine();
    if (scene === 2) starGarden();
}

function selectScene(index) {
    scene = index;
    time = 0;
    loop();
}

function mousePressed() { selectScene((scene + 1) % 3); }
function keyPressed() {
    if (key === '1' || key === '2' || key === '3') selectScene(Number(key) - 1);
    if (key === ' ') {
        if (isLooping()) noLoop();
        else loop();
    }
}

// 1. Afterglow — cache the landscape, then animate only the ocean and birds.
function paintSky() {
    const g = createGraphics(800, 300);
    g.pixelDensity(1);
    g.noStroke();
    const dusk = color('#382661'), peach = color('#ff765c'), sand = color('#ffd184');
    for (let y = 0; y < g.height; y++) {
        g.fill(y < 198 ? lerpColor(dusk, peach, y / 198) : lerpColor(peach, sand, (y - 198) / 102));
        g.rect(0, y, g.width, 1);
    }
    g.fill('#ffe9ad');
    g.circle(490, 197, 165);
    for (let i = 0; i < 75; i++) {
        g.fill(255, 239, 211, random(60, 170));
        g.circle(random(g.width), random(120), random(0.8, 2.5));
    }
    for (let layer = 0; layer < 4; layer++) {
        g.fill(['#e27566', '#a34c67', '#5a365e', '#2a2348'][layer]);
        g.beginShape();
        g.vertex(0, 300);
        for (let x = 0; x <= g.width; x += 4) {
            const edge = abs(x - 490) / 430;
            const y = 240 + 33 * layer + 80 * noise(x * 0.006, layer * 3)
                - 170 * edge - 40 * noise(x * 0.025, layer);
            g.vertex(x, min(300, y));
        }
        g.vertex(g.width, 300);
        g.endShape(CLOSE);
    }
    return g;
}

function afterglow() {
    image(sky, 0, 0);
    const ctx = drawingContext;
    const sea = ctx.createLinearGradient(0, 300, 0, 500);
    sea.addColorStop(0, '#d87272');
    sea.addColorStop(0.34, '#643968');
    sea.addColorStop(1, '#181834');
    ctx.fillStyle = sea;
    ctx.fillRect(0, 300, 800, 200);
    for (let i = 0; i < 330; i++) {
        const d = (i / 330) ** 1.5;
        const phase = i * 7.31 + time * (1.3 + d * 1.6);
        const x = (i * 193.7) % 800 + 15 * Math.sin(phase);
        const y = 300 + d * 200;
        const lit = abs(x - 490 - pointer * 160 * d) < 70 - 35 * d + 25 * Math.sin(phase);
        ctx.fillStyle = lit ? '#ffd78c' : i % 2 ? '#ffffff28' : '#1a0d3a50';
        ctx.fillRect(x, y, (lit ? 40 : 80) * (0.25 + d) * (1 + 0.5 * Math.cos(phase)), 1 + d * 2);
    }
    ctx.lineWidth = 2;
    ctx.strokeStyle = '#281c3b';
    ctx.beginPath();
    for (let i = 0; i < 7; ++i) {
        const x = (175 + time * 25 + i * 25) % 880 - 40;
        const y = 115 + abs(i - 3) * 12 + 6 * Math.sin(i + time);
        const wing = 7 * Math.sin(time * 4 + i);
        ctx.moveTo(x - 10, y - wing);
        ctx.quadraticCurveTo(x - 3, y - 3, x, y + 2);
        ctx.quadraticCurveTo(x + 3, y - 3, x + 10, y - wing);
    }
    ctx.stroke();
}

// 2. Wave machine — project a moving height field into isometric columns.
function waveMachine() {
    background('#f2eade');
    const zoom = min(width / 800, height / 500);
    translate((width - 800 * zoom) / 2, (height - 500 * zoom) / 2);
    scale(zoom);
    const ctx = drawingContext;
    function face(ink, x, y, dx, dy, h) {
        ctx.fillStyle = ink;
        ctx.beginPath();
        ctx.moveTo(x, y);
        ctx.lineTo(x + dx, y + dy);
        ctx.lineTo(x + dx, y + dy + h);
        ctx.lineTo(x, y + h);
        ctx.closePath();
        ctx.fill();
    }
    const colors = [
        ['#6bcbc4', '#24898f', '#154868'],
        ['#ffc655', '#f68437', '#c14f38'],
        ['#ff8366', '#e14548', '#873147']
    ];
    for (let i = -6; i <= 6; ++i) {
        for (let j = -6; j <= 6; ++j) {
            const x = 400 + (i - j) * 26, base = 311 + (i + j) * 13;
            const d = Math.hypot(i - pointer * 9, j + pointer * 9);
            const wave = 0.5 + 0.5 * Math.cos(d * 1.2 - time * 2.7);
            const h = 22 + 105 * wave, y = base - h;
            const [top, left, right] = colors[wave < 0.52 ? 0 : wave < 0.84 ? 1 : 2];
            face(left, x, y + 12, -24, -12, h);
            face(right, x, y + 12, 24, -12, h);
            ctx.fillStyle = top;
            ctx.beginPath();
            ctx.moveTo(x - 24, y);
            ctx.lineTo(x, y - 12);
            ctx.lineTo(x + 24, y);
            ctx.lineTo(x, y + 12);
            ctx.closePath();
            ctx.fill();
        }
    }
}

// 3. Star garden — orbit particles around a rippling, tilted torus.
function starGarden() {
    background('#080f20');
    const ctx = drawingContext;
    translate(width / 2, height / 2);
    scale(min(width / 800, height / 500));
    const tilt = 0.46 + pointer * 0.64;
    const inks = ['#52ddeb', '#b6faff', '#8e88ff', '#ff84c4'];
    for (const s of stars) {
        const a = s.angle + 0.35 * time * s.speed;
        const b = 4 * a + time * 1.5 + 3.6 * s.radius;
        const r = 220 + 76 * Math.cos(b) * s.radius;
        const x = r * Math.cos(a);
        const y = r * Math.sin(a) * tilt + 98 * Math.sin(b) * s.radius;
        const size = s.size * (1.5 + 0.6 * Math.sin(a));
        const ink = inks[Math.floor(s.radius * inks.length)];
        ctx.fillStyle = ink + '18';
        ctx.beginPath();
        ctx.arc(x, y, size * 2.7, 0, TWO_PI);
        ctx.fill();
        ctx.fillStyle = ink;
        ctx.beginPath();
        ctx.arc(x, y, size * 0.72, 0, TWO_PI);
        ctx.fill();
    }
}
