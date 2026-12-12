// Tidal contours. Move the pointer to bend the current, click to pause.
const contours = [];
const steps = 20;
const count = 60;
const angles = [];
let paused = false;
let t = 0;

function setup() {
    createCanvas(800, 540);
    noFill();
    strokeWeight(1.6);
    for (let j = 0; j <= steps; ++j) {
        const a = TWO_PI * j / steps;
        angles.push({ a, x: cos(a), y: sin(a) });
    }
    const coral = color('#ff9167'), mint = color('#40f7d4');
    for (let i = 0; i < count; ++i) {
        const f = i / (count - 1);
        contours.push({ f, ink: lerpColor(coral, mint, f).toString() });
    }
}

function draw() {
    background('#0b1429');
    t += min(deltaTime, 50) * 0.00072;
    const bend = mouseX ? map(mouseX, 0, width, -1, 1) : 0;
    translate(width / 2, height / 2);
    const ctx = drawingContext;
    const handle = TWO_PI / (3 * steps);
    for (const { f, ink } of contours) {
        const offset = 35 * Math.sin(t + 6 * f);
        ctx.strokeStyle = ink;
        ctx.beginPath();
        let cx, cy;
        // Match the position and tangent at each end of a cubic segment.
        for (const { a, x, y } of angles) {
            const u = 3 * a + t + 5 * f, v = 5 * a - 2 * t + 4 * f;
            const r = 65 + 140 * f + 23 * Math.sin(u) + 12 * Math.cos(v);
            const dr = 69 * Math.cos(u) - 60 * Math.sin(v);
            const px = r * (1.45 * x + bend * y) + offset;
            const py = r * y + 20 * Math.cos(2 * a + t);
            const dx = handle * (dr * (1.45 * x + bend * y) + r * (bend * x - 1.45 * y));
            const dy = handle * (dr * y + r * x - 40 * Math.sin(2 * a + t));
            if (a === 0) ctx.moveTo(px, py);
            else ctx.bezierCurveTo(cx, cy, px - dx, py - dy, px, py);
            cx = px + dx;
            cy = py + dy;
        }
        ctx.closePath();
        ctx.stroke();
    }
}

function mousePressed() {
    paused = !paused;
    if (paused) noLoop();
    else loop();
}
