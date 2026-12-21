// SIGNAL DECK — a data-visualisation dashboard: three stacked scrolling
// charts (area, line and bar "series") driven by synthetic signals —
// layered sines, a slow trend and burst noise. The newest sample is
// always at the right edge; the whole deck scrolls left like a strip
// chart recorder, with a glowing playhead and live readouts.
// Controls: none needed; the deck animates on its own.

// ---------------------------------------------------------------- palette ---
const PAL = {
    bg: '#0d0221',
    panel: 'rgba(20, 8, 48, 0.55)',
    grid: 'rgba(1, 205, 254, 0.10)',
    gridStrong: 'rgba(1, 205, 254, 0.22)',
    series: ['#01cdfe', '#ff2a6d', '#ffd319'],
    fill: ['rgba(1, 205, 254, 0.20)', 'rgba(255, 42, 109, 0.18)', 'rgba(255, 211, 25, 0.16)'],
    playhead: '#05ffa1',
    text: 'rgba(209, 247, 255, 0.75)',
    textDim: 'rgba(209, 247, 255, 0.40)',
};

// ------------------------------------------------------------------ setup ---
let time = 0;
let last = performance.now() / 1000;

const HISTORY = 240;          // samples kept per series
const STEP = 1 / 30;          // sample interval (s)
let sampleAcc = 0;

// history[series] = array of 0..1 values, oldest first
const history = [[], [], []];

// Deterministic burst noise per sample index (no Math.random drift).
function burstNoise(i, seed) {
    const s = Math.sin(i * 12.9898 + seed * 78.233) * 43758.5453;
    return s - Math.floor(s);
}

function sample(idx, series) {
    const t = idx * STEP;
    if (series === 0) {
        // Smooth dual-sine "carrier" with a slow trend.
        return 0.5 + 0.30 * Math.sin(t * 0.9) + 0.14 * Math.sin(t * 2.3 + 1.0)
             + 0.10 * Math.sin(t * 0.21);
    }
    if (series === 1) {
        // Spiky signal: baseline + occasional bursts.
        const b = burstNoise(idx, 2);
        const burst = b > 0.86 ? (b - 0.86) * 5.5 : 0;
        return Math.max(0, Math.min(1,
            0.32 + 0.18 * Math.sin(t * 1.7 + 2.0) + burst + 0.06 * Math.sin(t * 5.1)));
    }
    // Bars: quantised blocks that hop between levels.
    const lvl = Math.floor(burstNoise(Math.floor(idx / 6), 5) * 5) / 4;
    return 0.12 + lvl * 0.8;
}

function pushSample() {
    const idx = Math.round(time / STEP);
    for (let s = 0; s < 3; s++) {
        history[s].push(sample(idx, s));
        if (history[s].length > HISTORY) history[s].shift();
    }
}
// Pre-fill so the deck is already scrolling on frame 1.
for (let i = 0; i < HISTORY; i++) pushSample();

// ------------------------------------------------------------------ frame ---
function draw() {
    const w = canvas.width;
    const h = canvas.height;
    const now = performance.now() / 1000;
    let dt = now - last;
    last = now;
    if (dt < 0) dt = 0;
    if (dt > 0.05) dt = 0.05;
    time += dt;

    // Advance the sample clock.
    sampleAcc += dt;
    while (sampleAcc >= STEP) {
        sampleAcc -= STEP;
        pushSample();
    }

    ctx.fillStyle = PAL.bg;
    ctx.fillRect(0, 0, w, h);

    const marginL = 46;
    const marginR = 18;
    const gap = 12;
    const plotW = w - marginL - marginR;
    const panelH = (h - 40 - gap * 2) / 3;
    const x0 = marginL;

    for (let s = 0; s < 3; s++) {
        const py = 24 + s * (panelH + gap);
        const hist = history[s];
        const n = hist.length;

        // Panel + horizontal gridlines + value labels.
        ctx.fillStyle = PAL.panel;
        ctx.fillRect(x0, py, plotW, panelH);
        ctx.font = '10px monospace';
        ctx.textAlign = 'right';
        for (let g = 0; g <= 4; g++) {
            const gy = py + (panelH * g) / 4;
            ctx.strokeStyle = g === 0 || g === 4 ? PAL.gridStrong : PAL.grid;
            ctx.lineWidth = 1;
            ctx.beginPath();
            ctx.moveTo(x0, gy);
            ctx.lineTo(x0 + plotW, gy);
            ctx.stroke();
            ctx.fillStyle = PAL.textDim;
            ctx.fillText((1 - g / 4).toFixed(1), x0 - 6, gy + 3);
        }
        // Vertical gridlines every 40 px (scrolling feel).
        ctx.strokeStyle = PAL.grid;
        const voff = (time * 30) % 40;
        for (let gx = plotW - voff; gx > 0; gx -= 40) {
            ctx.beginPath();
            ctx.moveTo(x0 + gx, py);
            ctx.lineTo(x0 + gx, py + panelH);
            ctx.stroke();
        }

        const dx = plotW / (HISTORY - 1);

        if (s === 0) {
            // Area chart with gradient fill.
            const grad = ctx.createLinearGradient(0, py, 0, py + panelH);
            grad.addColorStop(0, PAL.fill[0]);
            grad.addColorStop(1, 'rgba(1, 205, 254, 0.02)');
            ctx.beginPath();
            ctx.moveTo(x0, py + panelH);
            for (let i = 0; i < n; i++) {
                ctx.lineTo(x0 + i * dx, py + panelH * (1 - hist[i]));
            }
            ctx.lineTo(x0 + (n - 1) * dx, py + panelH);
            ctx.closePath();
            ctx.fillStyle = grad;
            ctx.fill();
            // Stroke on top.
            ctx.beginPath();
            for (let i = 0; i < n; i++) {
                const px = x0 + i * dx;
                const pyy = py + panelH * (1 - hist[i]);
                if (i === 0) ctx.moveTo(px, pyy); else ctx.lineTo(px, pyy);
            }
            ctx.strokeStyle = PAL.series[0];
            ctx.lineWidth = 1.6;
            ctx.stroke();
        } else if (s === 1) {
            // Line chart with a glow pass.
            ctx.strokeStyle = PAL.series[1];
            ctx.lineWidth = 3.5;
            ctx.globalAlpha = 0.25;
            ctx.beginPath();
            for (let i = 0; i < n; i++) {
                const px = x0 + i * dx;
                const pyy = py + panelH * (1 - hist[i]);
                if (i === 0) ctx.moveTo(px, pyy); else ctx.lineTo(px, pyy);
            }
            ctx.stroke();
            ctx.globalAlpha = 1;
            ctx.lineWidth = 1.4;
            ctx.stroke();
        } else {
            // Bar chart.
            const bw = Math.max(1.5, dx * 0.62);
            ctx.fillStyle = PAL.series[2];
            for (let i = 0; i < n; i++) {
                const bh = hist[i] * panelH * 0.92;
                ctx.globalAlpha = 0.35 + 0.65 * (i / n);
                ctx.fillRect(x0 + i * dx - bw / 2, py + panelH - bh, bw, bh);
            }
            ctx.globalAlpha = 1;
        }

        // Live readout: current value + series name.
        const cur = hist[n - 1];
        ctx.textAlign = 'left';
        ctx.font = 'bold 11px monospace';
        ctx.fillStyle = PAL.series[s];
        const names = ['CH-A  CARRIER', 'CH-B  TRANSIENTS', 'CH-C  LEVELS'];
        ctx.fillText(names[s] + '  ' + cur.toFixed(3), x0 + 8, py + 16);

        // Playhead dot at the newest sample.
        const hx = x0 + (n - 1) * dx;
        const hy = py + panelH * (1 - cur);
        ctx.fillStyle = PAL.playhead;
        ctx.beginPath();
        ctx.arc(hx, hy, 3, 0, Math.PI * 2);
        ctx.fill();
    }

    // Shared playhead line across the deck.
    ctx.strokeStyle = PAL.playhead;
    ctx.globalAlpha = 0.35;
    ctx.lineWidth = 1;
    ctx.beginPath();
    ctx.moveTo(x0 + plotW - 1, 20);
    ctx.lineTo(x0 + plotW - 1, h - 16);
    ctx.stroke();
    ctx.globalAlpha = 1;

    ctx.textAlign = 'left';
    ctx.font = '12px monospace';
    ctx.fillStyle = PAL.text;
    ctx.fillText('SIGNAL DECK — synthetic strip-chart recorder', 14, 14);

    requestAnimationFrame(draw);
}

console.log('signal_deck — Signal Deck');
requestAnimationFrame(draw);