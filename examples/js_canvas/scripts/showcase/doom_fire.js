// DOOM Fire — the classic demoscene fire, simulated on a bounded 120x84
// heat grid (10,080 cells) and blitted as rectangles.
//
// Controls:
//   Mouse move  — drag a fire source across the screen
//   Click       — toggle auto-fire (a wandering fire bar) on/off
//   (auto-fire runs from frame one until the user clicks)

const TAU = Math.PI * 2;
const GW = 120, GH = 84;              // grid cells (bounded, ~10k)
const heat = new Float32Array(GW * GH);

// palette: heat 0..36 -> rgb, from black through red/orange/yellow to white
const PAL = [];
(function buildPal() {
    const stops = [
        [0, 7, 7, 7], [5, 32, 0, 0], [10, 101, 0, 0], [15, 149, 0, 0],
        [20, 190, 40, 0], [25, 223, 89, 0], [30, 248, 155, 0],
        [33, 255, 220, 40], [36, 255, 255, 190],
    ];
    for (let i = 0; i <= 36; i++) {
        let a = stops[0], b = stops[stops.length - 1];
        for (let s = 0; s < stops.length - 1; s++) {
            if (i >= stops[s][0] && i <= stops[s + 1][0]) { a = stops[s]; b = stops[s + 1]; break; }
        }
        const f = b[0] === a[0] ? 0 : (i - a[0]) / (b[0] - a[0]);
        PAL.push('rgb(' + Math.round(a[1] + (b[1] - a[1]) * f) + ',' +
                        Math.round(a[2] + (b[2] - a[2]) * f) + ',' +
                        Math.round(a[3] + (b[3] - a[3]) * f) + ')');
    }
})();

let time = 0;
let last = performance.now() / 1000;
let autoFire = true;
let autoTimer = 0;
let mouseX = -1, mouseY = -1, mouseIn = false;

function ignite(cx, cy, rad) {
    const r2 = rad * rad;
    const x0 = Math.max(0, (cx - rad) | 0), x1 = Math.min(GW - 1, (cx + rad) | 0);
    const y0 = Math.max(0, (cy - rad) | 0), y1 = Math.min(GH - 1, (cy + rad) | 0);
    for (let y = y0; y <= y1; y++) {
        for (let x = x0; x <= x1; x++) {
            const dx = x - cx, dy = y - cy;
            if (dx * dx + dy * dy <= r2) heat[y * GW + x] = 36;
        }
    }
}

function draw() {
    const w = canvas.width, h = canvas.height;
    const now = performance.now() / 1000;
    let dt = now - last;
    last = now;
    if (dt < 0) dt = 0;
    if (dt > 0.05) dt = 0.05;
    time += dt;

    const cw = w / GW, ch = h / GH;

    // --- fire sources --------------------------------------------------
    if (autoFire) {
        autoTimer += dt;
        // a bar along the bottom that breathes left/right
        const n = 26;
        for (let i = 0; i < n; i++) {
            const t = i / (n - 1);
            const gx = Math.round(t * (GW - 1));
            const wob = Math.sin(time * 1.7 + t * 9) * 6;
            ignite(gx, GH - 2 + wob * 0.15, 4 + Math.sin(time * 2.3 + t * 14) * 1.5);
        }
    }
    if (mouseIn) {
        ignite((mouseX / w) * GW, (mouseY / h) * GH, 6);
    }

    // --- propagate: each cell cools by drawing from below --------------
    for (let y = GH - 1; y >= 1; y--) {
        const row = y * GW, below = row + GW;
        for (let x = 0; x < GW; x++) {
            // bottom row reads from itself (clamped), never out of bounds
            const srcY = y === GH - 1 ? y : y + 1;
            const v = heat[srcY * GW + x];
            if (v === 0) { heat[row + x] = 0; continue; }
            // random drift: sample one of the three cells below
            const o = ((Math.random() * 3) | 0) - 1;
            const sx = Math.min(GW - 1, Math.max(0, x + o));
            let nv = heat[srcY * GW + sx] - (Math.random() * 1.4);
            if (nv < 0) nv = 0;
            heat[row + x] = nv;
        }
    }
    for (let x = 0; x < GW; x++) heat[x] = 0;   // top row is smoke (cold)

    // --- blit ------------------------------------------------------------
    ctx.fillStyle = '#000000';
    ctx.fillRect(0, 0, w, h);
    for (let y = 0; y < GH; y++) {
        for (let x = 0; x < GW; x++) {
            const v = heat[y * GW + x] | 0;
            if (v <= 0) continue;
            ctx.fillStyle = PAL[v];
            ctx.fillRect(x * cw, y * ch, cw + 0.5, ch + 0.5);
        }
    }

    drawHud(w, h);
    requestAnimationFrame(draw);
}

function drawHud(w, h) {
    ctx.save();
    ctx.font = '12px monospace';
    ctx.fillStyle = 'rgba(255,255,255,0.6)';
    ctx.fillText('DOOM FIRE — move the mouse to stir flames · click toggles auto-fire (' +
                 (autoFire ? 'on' : 'off') + ')', 14, h - 14);
    ctx.restore();
}

canvas.addEventListener('mousemove', (e) => {
    mouseX = e.clientX; mouseY = e.clientY; mouseIn = true;
});
canvas.addEventListener('blur', () => { mouseIn = false; });
canvas.addEventListener('click', () => { autoFire = !autoFire; });

console.log('doom_fire — DOOM Fire');
requestAnimationFrame(draw);