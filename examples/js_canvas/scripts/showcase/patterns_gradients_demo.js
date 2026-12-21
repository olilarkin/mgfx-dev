// Patterns & Gradients Gallery — procedural CanvasPattern tiles (no external
// assets: tiny PNGs are encoded in-script from raw pixel arrays and loaded
// through data: URLs) combined with linear and radial gradients. Four
// showcase panels auto-cycle their focus so every technique gets its moment.
//
// Controls (optional):
//   1-4      focus one panel (4 = all)
//   SPACE    pause / resume the auto-cycle
//   click    re-roll the focused panel's pattern colours

const TAU = Math.PI * 2;

// ------------------------------------------------- procedural PNG encoder ---

// Minimal PNG writer (8-bit truecolour, stored deflate blocks) so pattern
// tiles can be built from pure JavaScript — no files, no network.
function crc32(bytes) {
    if (!crc32.table) {
        const t = new Int32Array(256);
        for (let n = 0; n < 256; n++) {
            let c = n;
            for (let k = 0; k < 8; k++) c = (c & 1) ? (0xEDB88320 ^ (c >>> 1)) : (c >>> 1);
            t[n] = c;
        }
        crc32.table = t;
    }
    let crc = -1;
    const t = crc32.table;
    for (let i = 0; i < bytes.length; i++) crc = (crc >>> 8) ^ t[(crc ^ bytes[i]) & 0xFF];
    return (crc ^ -1) >>> 0;
}

function pngChunk(type, data) {
    const out = new Uint8Array(12 + data.length);
    const dv = new DataView(out.buffer);
    dv.setUint32(0, data.length);
    for (let i = 0; i < 4; i++) out[4 + i] = type.charCodeAt(i);
    out.set(data, 8);
    dv.setUint32(8 + data.length, crc32(out.subarray(4, 8 + data.length)));
    return out;
}

function makePngDataUrl(w, h, rgb) {
    const sig = new Uint8Array([137, 80, 78, 71, 13, 10, 26, 10]);
    const ihdr = new Uint8Array(13);
    const dv = new DataView(ihdr.buffer);
    dv.setUint32(0, w);
    dv.setUint32(4, h);
    ihdr[8] = 8;   // bit depth
    ihdr[9] = 2;   // truecolour
    const stride = 1 + w * 3;
    const raw = new Uint8Array(stride * h);
    for (let y = 0; y < h; y++) {
        raw.set(rgb.subarray(y * w * 3, (y + 1) * w * 3), y * stride + 1);
    }
    // zlib stream: 2-byte header, stored deflate blocks, adler32 trailer.
    const blocks = [];
    let pos = 0;
    while (pos < raw.length) {
        const n = Math.min(65535, raw.length - pos);
        const b = new Uint8Array(5 + n);
        b[0] = (pos + n >= raw.length) ? 1 : 0;
        b[1] = n & 0xFF; b[2] = (n >> 8) & 0xFF;
        b[3] = (~n) & 0xFF; b[4] = ((~n) >> 8) & 0xFF;
        b.set(raw.subarray(pos, pos + n), 5);
        blocks.push(b);
        pos += n;
    }
    let idatLen = 2;
    for (const b of blocks) idatLen += b.length;
    const idat = new Uint8Array(idatLen + 4);
    idat[0] = 0x78; idat[1] = 0x01;
    let o = 2;
    for (const b of blocks) { idat.set(b, o); o += b.length; }
    let a = 1, b2 = 0;
    for (let i = 0; i < raw.length; i++) {
        a = (a + raw[i]) % 65521;
        b2 = (b2 + a) % 65521;
    }
    new DataView(idat.buffer).setUint32(idatLen, ((b2 << 16) | a) >>> 0);

    const parts = [sig, pngChunk('IHDR', ihdr), pngChunk('IDAT', idat), pngChunk('IEND', new Uint8Array(0))];
    let total = 0;
    for (const p of parts) total += p.length;
    const all = new Uint8Array(total);
    o = 0;
    for (const p of parts) { all.set(p, o); o += p.length; }
    let binary = '';
    const CH = 8192;
    for (let i = 0; i < all.length; i += CH) {
        binary += String.fromCharCode.apply(null, all.subarray(i, i + CH));
    }
    return 'data:image/png;base64,' + btoa(binary);
}

// ------------------------------------------------------------- pattern set ---

// Each tile generator returns an RGB array for a w x h tile.
const TILE_MAKERS = [
    // checkerboard
    (w, h, c1, c2) => {
        const rgb = new Uint8Array(w * h * 3);
        for (let y = 0; y < h; y++) for (let x = 0; x < w; x++) {
            const on = ((x >> 2) + (y >> 2)) % 2 === 0;
            const i = (y * w + x) * 3;
            const c = on ? c1 : c2;
            rgb[i] = c[0]; rgb[i + 1] = c[1]; rgb[i + 2] = c[2];
        }
        return rgb;
    },
    // diagonal stripes
    (w, h, c1, c2) => {
        const rgb = new Uint8Array(w * h * 3);
        for (let y = 0; y < h; y++) for (let x = 0; x < w; x++) {
            const on = ((x + y) >> 2) % 2 === 0;
            const i = (y * w + x) * 3;
            const c = on ? c1 : c2;
            rgb[i] = c[0]; rgb[i + 1] = c[1]; rgb[i + 2] = c[2];
        }
        return rgb;
    },
    // dots on a field
    (w, h, c1, c2) => {
        const rgb = new Uint8Array(w * h * 3);
        for (let y = 0; y < h; y++) for (let x = 0; x < w; x++) {
            const dx = (x % 8) - 4;
            const dy = (y % 8) - 4;
            const on = dx * dx + dy * dy < 5;
            const i = (y * w + x) * 3;
            const c = on ? c1 : c2;
            rgb[i] = c[0]; rgb[i + 1] = c[1]; rgb[i + 2] = c[2];
        }
        return rgb;
    },
    // woven weave
    (w, h, c1, c2) => {
        const rgb = new Uint8Array(w * h * 3);
        for (let y = 0; y < h; y++) for (let x = 0; x < w; x++) {
            const band = ((x >> 3) + (y >> 3)) % 2;
            const within = band === 0 ? (y % 8 < 5) : (x % 8 < 5);
            const i = (y * w + x) * 3;
            const c = within ? c1 : c2;
            rgb[i] = c[0]; rgb[i + 1] = c[1]; rgb[i + 2] = c[2];
        }
        return rgb;
    },
];

const PALETTES = [
    [[255, 90, 60], [24, 30, 66]],
    [[60, 220, 190], [16, 22, 48]],
    [[255, 200, 60], [40, 16, 60]],
    [[120, 140, 255], [10, 14, 30]],
    [[255, 110, 180], [20, 24, 40]],
];

// Pattern panels: tile maker + palette + how the pattern is displayed.
const PANELS = [
    { name: 'CHECKER TILES', maker: 0, palette: 0, mode: 'fill' },
    { name: 'STRIPES', maker: 1, palette: 1, mode: 'shape' },
    { name: 'DOT MATRIX', maker: 2, palette: 2, mode: 'fill' },
    { name: 'WOVEN WEAVE', maker: 3, palette: 3, mode: 'shape' },
];

// Build a pattern from a panel spec; returns null when the image is not
// loaded yet (it loads asynchronously through the data: URL).
function buildPattern(panel, paletteIdx) {
    const pal = PALETTES[paletteIdx % PALETTES.length];
    const tile = TILE_MAKERS[panel.maker](32, 32, pal[0], pal[1]);
    const url = makePngDataUrl(32, 32, tile);
    const img = new Image();
    let pattern = null;
    let ready = false;
    img.onload = () => {
        try {
            pattern = ctx.createPattern(img, 'repeat');
            ready = !!pattern;
        } catch (e) {
            ready = false;
        }
    };
    img.src = url;
    return {
        get pattern() { return ready ? pattern : null; },
    };
}

let patterns = PANELS.map((p) => buildPattern(p, p.palette));

// ------------------------------------------------------------------ state ---

let time = 0;
let lastMs = performance.now() / 1000;
let paused = false;
let focus = 4;                  // 0..3 or 4 = all
let rerolls = PANELS.map(() => 0);

function drawGradientPanel(x, y, pw, ph, t) {
    // Rotating linear gradient band.
    const ang = t * 0.5;
    const gx = Math.cos(ang) * pw * 0.5;
    const gy = Math.sin(ang) * ph * 0.5;
    const lg = ctx.createLinearGradient(x + pw / 2 - gx, y + ph / 2 - gy,
        x + pw / 2 + gx, y + ph / 2 + gy);
    lg.addColorStop(0, '#ff2e88');
    lg.addColorStop(0.5, '#ffd23c');
    lg.addColorStop(1, '#35e6ff');
    ctx.fillStyle = lg;
    ctx.fillRect(x, y, pw, ph);

    // Radial "orb" on top with animated stops.
    const ox = x + pw * (0.5 + 0.25 * Math.sin(t * 0.9));
    const oy = y + ph * (0.5 + 0.25 * Math.cos(t * 0.7));
    const rg = ctx.createRadialGradient(ox, oy, 2, ox, oy, pw * 0.45);
    rg.addColorStop(0, 'rgba(255,255,255,0.95)');
    rg.addColorStop(0.35, 'rgba(120,80,255,0.55)');
    rg.addColorStop(1, 'rgba(20,10,50,0)');
    ctx.fillStyle = rg;
    ctx.beginPath();
    ctx.arc(ox, oy, pw * 0.45, 0, TAU);
    ctx.fill();
}

function drawPatternPanel(panel, pat, x, y, pw, ph, t) {
    ctx.fillStyle = '#0c0c18';
    ctx.fillRect(x, y, pw, ph);
    if (pat && pat.pattern) {
        if (panel.mode === 'fill') {
            // Whole panel filled with the pattern; scroll it by translating.
            ctx.save();
            ctx.beginPath();
            ctx.rect(x, y, pw, ph);
            ctx.clip();
            ctx.translate((t * 24) % 32 - 32, (t * 16) % 32 - 32);
            ctx.fillStyle = pat.pattern;
            ctx.fillRect(x, y, pw + 64, ph + 64);
            ctx.restore();
        } else {
            // Pattern used as the fill of orbiting shapes.
            ctx.save();
            ctx.translate(x + pw / 2, y + ph / 2);
            for (let i = 0; i < 5; i++) {
                const a = t * 0.8 + (i / 5) * TAU;
                const rx = Math.cos(a) * pw * 0.28;
                const ry = Math.sin(a) * ph * 0.28;
                ctx.save();
                ctx.translate(rx, ry);
                ctx.rotate(a);
                ctx.fillStyle = pat.pattern;
                ctx.beginPath();
                ctx.roundRect(-26, -26, 52, 52, 12);
                ctx.fill();
                ctx.strokeStyle = 'rgba(255,255,255,0.5)';
                ctx.lineWidth = 1.5;
                ctx.stroke();
                ctx.restore();
            }
            ctx.restore();
        }
    } else {
        // Fallback while the tile image loads: plain swatch.
        ctx.fillStyle = '#2a2a44';
        ctx.fillRect(x + 8, y + 8, pw - 16, ph - 16);
    }
}

// ------------------------------------------------------------------ scene ---

function drawScene(w, h) {
    ctx.fillStyle = '#101020';
    ctx.fillRect(0, 0, w, h);

    ctx.fillStyle = '#ffffff';
    ctx.font = 'bold 22px sans-serif';
    ctx.textAlign = 'center';
    ctx.fillText('Patterns & Gradients — 100% procedural', w / 2, 34);
    ctx.font = '12px sans-serif';
    ctx.fillStyle = '#8890b0';
    ctx.fillText('pattern tiles are PNGs encoded in-script and loaded via data: URLs', w / 2, 54);
    ctx.textAlign = 'left';

    const top = 70;
    const showAll = focus >= PANELS.length;
    if (showAll) {
        // 3 x 2 grid: gradient panel in slot 0, then the four pattern tiles.
        const cellW = (w - 40) / 3;
        const cellH = (h - top - 64) / 2;
        drawGradientPanel(14, top, cellW - 8, cellH - 8, time);
        ctx.fillStyle = 'rgba(0,0,0,0.55)';
        ctx.fillRect(14, top, cellW - 8, 26);
        ctx.fillStyle = '#ffd23c';
        ctx.font = 'bold 12px monospace';
        ctx.fillText('LINEAR + RADIAL GRADIENTS', 24, top + 18);

        for (let i = 0; i < PANELS.length; i++) {
            const slot = i + 1;
            const col = slot % 3;
            const row = Math.floor(slot / 3);
            const x = 14 + col * cellW;
            const y = top + row * cellH;
            drawPatternPanel(PANELS[i], patterns[i], x, y, cellW - 8, cellH - 8, time + rerolls[i] * 3);
            ctx.fillStyle = 'rgba(0,0,0,0.55)';
            ctx.fillRect(x, y, cellW - 8, 26);
            ctx.fillStyle = '#35e6ff';
            ctx.font = 'bold 12px monospace';
            ctx.fillText((i + 1) + ' · ' + PANELS[i].name, x + 10, y + 18);
        }
    } else {
        // Focused single panel, enlarged.
        const pw = Math.min(w - 80, 620);
        const ph = h - top - 80;
        const x = w / 2 - pw / 2;
        if (focus < PANELS.length) {
            drawPatternPanel(PANELS[focus], patterns[focus], x, top, pw, ph, time + rerolls[focus] * 3);
        }
        ctx.strokeStyle = 'rgba(255,255,255,0.25)';
        ctx.lineWidth = 2;
        ctx.strokeRect(x, top, pw, ph);
        ctx.fillStyle = 'rgba(0,0,0,0.6)';
        ctx.fillRect(x, top, pw, 30);
        ctx.fillStyle = '#35e6ff';
        ctx.font = 'bold 15px monospace';
        ctx.fillText(PANELS[focus].name + '  (createPattern · repeat)', x + 12, top + 21);

        ctx.fillStyle = '#666e94';
        ctx.font = '11px monospace';
        ctx.textAlign = 'center';
        ctx.fillText('press 5 for the full gallery · SPACE pause · click re-rolls the palette', w / 2, h - 16);
        ctx.textAlign = 'left';
    }

    // Gradient strip along the bottom in "all" view.
    if (showAll) {
        const sy = h - 34;
        const sg = ctx.createLinearGradient(0, sy, w, sy);
        for (let i = 0; i <= 6; i++) {
            sg.addColorStop(i / 6, 'hsl(' + (((time * 20) + i * 60) % 360).toFixed(0) + ',85%,60%)');
        }
        ctx.fillStyle = sg;
        ctx.fillRect(20, sy, w - 40, 14);
        ctx.fillStyle = '#666e94';
        ctx.font = '10px monospace';
        ctx.fillText('animated hue-wheel linear gradient · 1-4 focus · 5 all · SPACE pause · click re-roll', 20, h - 42);
    }
}

// ------------------------------------------------------------------ frame ---

let cycleClock = 0;

function draw() {
    const now = performance.now() / 1000;
    let dt = now - lastMs;
    lastMs = now;
    if (dt < 0) dt = 0;
    if (dt > 0.05) dt = 0.05;
    time += dt;

    // Auto-cycle focus through the panels, including the full gallery view
    // (focus === 4), so every technique is shown without input.
    if (!paused) {
        cycleClock += dt;
        if (cycleClock > 4) {
            cycleClock = 0;
            focus = (focus + 1) % (PANELS.length + 1);
        }
    }

    drawScene(canvas.width, canvas.height);
    requestAnimationFrame(draw);
}

// ----------------------------------------------------------------- events ---

canvas.addEventListener('keydown', (e) => {
    const k = (e.key || '').toLowerCase();
    if (k >= '1' && k <= '4') {
        focus = k.charCodeAt(0) - '1'.charCodeAt(0);
        cycleClock = 0;
    } else if (k === '5') {
        focus = PANELS.length;   // "all"
        cycleClock = 0;
    } else if (k === ' ') {
        paused = !paused;
    }
});

canvas.addEventListener('mousedown', () => {
    if (focus < PANELS.length) {
        rerolls[focus]++;
        patterns[focus] = buildPattern(PANELS[focus], rerolls[focus]);
    }
});

// ------------------------------------------------------------------ start ---

console.log('patterns_gradients_demo — Patterns & Gradients Gallery');
requestAnimationFrame(draw);