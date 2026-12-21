// ============================================================================
// marquee_bands — Marquee Bands
// Five horizontal ticker bands scrolling hardcoded phrases at different
// speeds and directions, each band with its own colour, font size and weight;
// phrases wrap seamlessly using measureText for exact repeat widths.
//
// Controls: none — the tickers scroll on their own from frame one.
//           Cmd/Ctrl+R reloads the script.
// ============================================================================

console.log('marquee_bands — Marquee Bands');

// ----------------------------------------------------------------- palette ---

const BG = '#12100e';
const BANDS = [
    { text: 'TYPOGRAPHY * MOTION * ', color: '#ffd166', bg: 'rgba(255,209,102,0.08)', size: 44, speed: 120, dir: 1, font: '900' },
    { text: 'kerning · leading · tracking · ', color: '#4ecdc4', bg: 'rgba(78,205,196,0.08)', size: 26, speed: 80, dir: -1, font: '400' },
    { text: 'GLYPHS GLYPHS GLYPHS ', color: '#ff6b6b', bg: 'rgba(255,107,107,0.08)', size: 34, speed: 160, dir: 1, font: '700' },
    { text: 'baseline grid x-height cap-height ', color: '#a55eea', bg: 'rgba(165,94,234,0.08)', size: 22, speed: 60, dir: -1, font: '400' },
    { text: 'SERIF SANS MONO ', color: '#45b7d1', bg: 'rgba(69,183,209,0.08)', size: 38, speed: 100, dir: 1, font: '700' },
];

// ------------------------------------------------------------------ state ---

let time = 0;
let lastNow = performance.now();

function render(t) {
    const w = canvas.width, h = canvas.height;

    ctx.fillStyle = BG;
    ctx.fillRect(0, 0, w, h);

    const bandH = h / BANDS.length;

    for (let i = 0; i < BANDS.length; i++) {
        const b = BANDS[i];
        const y = bandH * i;
        const cy = y + bandH / 2;

        // Band backdrop + hairlines
        ctx.fillStyle = b.bg;
        ctx.fillRect(0, y, w, bandH);
        ctx.strokeStyle = 'rgba(255,255,255,0.06)';
        ctx.lineWidth = 1;
        ctx.beginPath();
        ctx.moveTo(0, y);
        ctx.lineTo(w, y);
        ctx.stroke();

        // Fit font size to the band height
        const size = Math.min(b.size, bandH * 0.55) * Math.min(1, w / 900);
        ctx.font = b.font + ' ' + Math.round(size) + 'px ' + (i % 2 === 0 ? 'sans-serif' : 'monospace');
        ctx.textAlign = 'left';
        ctx.textBaseline = 'middle';

        const repeatW = ctx.measureText(b.text).width;
        const period = repeatW * 2;
        // Offset so the text tiles seamlessly; direction flips per band.
        let offset = (t * b.speed * b.dir) % period;
        if (offset < 0) offset += period;

        const repeats = Math.ceil(w / repeatW) + 2;
        ctx.fillStyle = b.color;
        for (let r = -1; r < repeats; r++) {
            const x = r * repeatW - offset;
            if (x > w || x + repeatW < 0) continue;
            ctx.fillText(b.text, x, cy);
        }
    }

    ctx.font = '400 12px monospace';
    ctx.textAlign = 'center';
    ctx.textBaseline = 'alphabetic';
    ctx.fillStyle = 'rgba(255,255,255,0.4)';
    ctx.fillText('marquee_bands — tickers at five speeds', w / 2, h - 10);
}

// ------------------------------------------------------------------ frame ---

function frame() {
    const now = performance.now();
    let dt = (now - lastNow) / 1000;
    lastNow = now;
    if (dt < 0) dt = 0;
    if (dt > 0.05) dt = 0.05;
    time += dt;
    render(time);
    requestAnimationFrame(frame);
}

requestAnimationFrame(frame);