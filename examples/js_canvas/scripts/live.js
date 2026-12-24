// mgfx run examples/js_canvas/scripts/live.js --live
// Pluck the rings with the mouse, adjust the sliders, then edit the colours below.
const speed = mgfx.param("speed", {default: 1, min: 0, max: 3});
const spring = mgfx.param("spring", {default: 24, min: 5, max: 70});
const colours = ["#65ebdf", "#70a1fc", "#bd93fb", "#ffd685"];

const count = 160;
const sim = mgfx.state(`rings-${count}`, () => ({
    time: 0, x: 0, y: 0, last: 0,
    displacement: new Float32Array(count),
    velocity: new Float32Array(count)
}));

canvas.addEventListener("mousemove", e => { sim.x = e.clientX; sim.y = e.clientY; });
canvas.addEventListener("keydown", e => { if (e.key === "Escape") window.close(); });

function draw(ms) {
    const dt = Math.min((ms - sim.last) / 1000, 0.033);
    sim.last = ms;
    sim.time += dt * speed.value;
    const {width, height} = canvas;
    const radius = Math.min(width, height) * 0.30;
    const {displacement: d, velocity: v} = sim;
    ctx.save();
    ctx.fillStyle = "#080f1b";
    ctx.fillRect(0, 0, width, height);
    ctx.translate(width / 2, height / 2);

    // Each point is attached to its two neighbours and its resting radius.
    for (let i = 0; i < count; i++) {
        const a = i * 2 * Math.PI / count;
        const x = (sim.x - width / 2) / radius - Math.cos(a);
        const y = (sim.y - height / 2) / radius - Math.sin(a);
        const laplace = d[(i + 1) % count] + d[(i + count - 1) % count] - 2 * d[i];
        const push = 0.34 * spring.value * Math.exp(-12 * (x*x + y*y));
        v[i] += dt * (push + 240 * laplace - spring.value * d[i] - 3.5 * v[i]);
    }
    for (let i = 0; i < count; i++) d[i] += dt * v[i];

    for (let j = 0; j < 40; j++) {
        ctx.strokeStyle = colours[Math.floor(j / 10)];
        ctx.globalAlpha = j % 10 === 0 ? 0.95 : 0.45;
        ctx.beginPath();
        for (let i = 0; i < count; i++) {
            const a = i * 2 * Math.PI / count;
            const r = radius * (0.78 + j * 0.009 + d[i] * (1 - j / 60)
                + 0.16 * Math.sin(4*a + sim.time + j*0.11)
                + 0.08 * Math.cos(7*a - sim.time * 0.7 - j*0.08));
            const x = r * Math.cos(a), y = r * Math.sin(a);
            if (i === 0) ctx.moveTo(x, y);
            else ctx.lineTo(x, y);
        }
        ctx.closePath();
        ctx.stroke();
    }
    ctx.restore();
    requestAnimationFrame(draw);
}
requestAnimationFrame(draw);
