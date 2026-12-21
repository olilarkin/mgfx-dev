// ============================================================================
// kinetic_headlines — Kinetic Headlines
// A loop of big words — TYPE, MOTION, FORM, SPACE, GLYPH, CANVAS — that slam
// in with an overshoot scale, breathe, and drop out. Ghost copies in 'lighter'
// composite plus a sweeping vertical gradient keep the type in constant motion.
//
// Controls: none — each word takes its turn on its own.
//           Cmd/Ctrl+R reloads the script.
// ============================================================================

console.log('kinetic_headlines — Kinetic Headlines');

// ----------------------------------------------------------------- palette ---

const BG_TOP = '#0c0a1d';
const BG_BOT = '#171233';
const GHOST = 'rgba(255,255,255,0.16)';
const KICKER = 'rgba(255,255,255,0.45)';
const HUE = [168, 286, 26, 204, 330, 96];
const WORDS = ['TYPE', 'MOTION', 'FORM', 'SPACE', 'GLYPH', 'CANVAS'];
const SLOT = 2.6; // seconds each word holds the stage

// ------------------------------------------------------------------ state ---

let time = 0;
let lastNow = performance.now();

function hslToRgb(h, s, l) {
    const c = (1 - Math.abs(2 * l - 1)) * s;
    const hp = (((h % 360) + 360) % 360) / 60;
    const x = c * (1 - Math.abs((hp % 2) - 1));
    const m = l - c / 2;
    let r = 0, g = 0, b = 0;
    if (hp < 1) { r = c; g = x; }
    else if (hp < 2) { r = x; g = c; }
    else if (hp < 3) { g = c; b = x; }
    else if (hp < 4) { g = x; b = c; }
    else if (hp < 5) { r = x; b = c; }
    else { r = c; b = x; }
    return [r + m, g + m, b + m];
}

function rgba(h, s, l, a) {
    const [r, g, b] = hslToRgb(h, s, l);
    return 'rgba(' + Math.round(r * 255) + ',' + Math.round(g * 255) + ',' +
        Math.round(b * 255) + ',' + a + ')';
}

// ----------------------------------------------------------------- render ---

function render(t) {
    const w = canvas.width, h = canvas.height;

    // Background gradient
    const bg = ctx.createLinearGradient(0, 0, 0, h);
    bg.addColorStop(0, BG_TOP);
    bg.addColorStop(1, BG_BOT);
    ctx.fillStyle = bg;
    ctx.fillRect(0, 0, w, h);

    // Faint drifting horizon lines
    ctx.strokeStyle = 'rgba(255,255,255,0.05)';
    ctx.lineWidth = 1;
    for (let i = 1; i < 6; i++) {
        const y = (h / 6) * i + Math.sin(t * 0.6 + i) * 6;
        ctx.beginPath();
        ctx.moveTo(0, y);
        ctx.lineTo(w, y);
        ctx.stroke();
    }

    const idx = Math.floor(t / SLOT) % WORDS.length;
    const p = (t % SLOT) / SLOT;
    const hue = HUE[idx];
    const word = WORDS[idx];

    // Scale envelope: overshoot in, breathe, drop out
    let scale = 1;
    if (p < 0.12) {
        const q = p / 0.12;
        scale = 2.3 - 1.3 * (1 - Math.pow(1 - q, 3));
    } else if (p > 0.86) {
        const q = (p - 0.86) / 0.16;
        scale = 1 - 0.88 * q * q;
    } else {
        scale = 1 + 0.035 * Math.sin(t * 3.1);
    }

    const base = Math.min(w * 0.17, h * 0.26);
    const size = Math.max(8, base * scale);
    const cx = w / 2, cy = h * 0.47;
    const tilt = Math.sin(t * 1.4) * 0.03 + (p < 0.12 ? (1 - p / 0.12) * 0.14 : 0);

    ctx.font = '700 ' + Math.round(size) + 'px sans-serif';
    ctx.textAlign = 'center';
    ctx.textBaseline = 'middle';

    ctx.save();
    ctx.translate(cx, cy);
    ctx.rotate(tilt);
    ctx.globalCompositeOperation = 'lighter';

    // Ghost copies for a kinetic smear
    ctx.fillStyle = GHOST;
    ctx.fillText(word, -12 * scale, -9 * scale);
    ctx.fillText(word, 12 * scale, 9 * scale);

    // Main fill: solid bright per-word hue (gradients on text fills render
    // unreliable here), ghosts + stroke carry the depth.
    ctx.fillStyle = rgba(hue, 0.9, 0.66, 1);
    ctx.fillText(word, 0, 0);

    ctx.globalCompositeOperation = 'source-over';
    ctx.lineWidth = Math.max(1, size * 0.012);
    ctx.strokeStyle = rgba(hue, 0.9, 0.18, 0.9);
    ctx.strokeText(word, 0, 0);
    ctx.restore();

    // Kicker + counter
    ctx.font = '700 ' + Math.max(10, Math.round(h * 0.02)) + 'px monospace';
    ctx.textAlign = 'center';
    ctx.fillStyle = KICKER;
    ctx.fillText('N O W   S H O W I N G', w / 2, h * 0.13);

    ctx.font = '400 ' + Math.max(10, Math.round(h * 0.018)) + 'px monospace';
    ctx.fillStyle = 'rgba(255,255,255,0.35)';
    ctx.fillText((idx + 1) + ' / ' + WORDS.length + '  —  kinetic_headlines', w / 2, h * 0.9);

    // Progress bar for the current slot
    const barW = w * 0.5;
    ctx.fillStyle = 'rgba(255,255,255,0.12)';
    ctx.fillRect(w / 2 - barW / 2, h * 0.945, barW, 3);
    ctx.fillStyle = rgba(hue, 0.85, 0.6, 1);
    ctx.fillRect(w / 2 - barW / 2, h * 0.945, barW * p, 3);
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