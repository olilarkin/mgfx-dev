// ============================================================================
// type_orbit — Type Orbit
// Words travel an elliptical path around the centre like satellites; each
// glyph is rotated to the tangent of the orbit, and a second counter-rotating
// ring of shorter words shares the stage. Everything scales with the canvas.
//
// Controls: none — the orbits run on their own from frame one.
//           Cmd/Ctrl+R reloads the script.
// ============================================================================

console.log('type_orbit — Type Orbit');

// ----------------------------------------------------------------- palette ---

const BG = '#0b1020';
const RING = 'rgba(120,150,255,0.10)';
const CORE = '#ffd166';
const WORD_COLORS = ['#4ecdc4', '#ff6b6b', '#f7fff7', '#a55eea', '#ffd166', '#45b7d1'];
const ORBIT_WORDS = ['TYPOGRAPHY', 'GLYPHS', 'KERNING', 'BASELINE'];
const CORE_WORDS = ['ORBIT', 'ARC', 'PATH'];

// ------------------------------------------------------------------ state ---

let time = 0;
let lastNow = performance.now();

// ----------------------------------------------------------------- render ---

// Draw one word along an ellipse: per-glyph placement + tangent rotation.
// Words on the lower half of the ellipse are flipped 180° so they never
// render upside-down.
function drawWordOnPath(word, cx, cy, rx, ry, angle, size, color) {
    ctx.font = '700 ' + Math.round(size) + 'px sans-serif';
    ctx.textAlign = 'center';
    ctx.textBaseline = 'middle';
    ctx.fillStyle = color;

    // Decide the flip once per word, from the word's centre angle. Words on
    // the lower half are rotated 180° AND traversed backwards along the
    // ellipse, so they read left-to-right like the upper-half words.
    const flip = Math.sin(angle) > 0;
    const sdir = flip ? -1 : 1;

    // Approximate total arc width, then spread glyphs evenly along it.
    let total = 0;
    for (const ch of word) total += ctx.measureText(ch).width * 0.92;

    // Angular step per glyph, scaled so the word keeps its shape on the ellipse.
    let a = angle - sdir * (total / 2) / Math.max(rx, ry);
    for (const ch of word) {
        const wch = ctx.measureText(ch).width * 0.92;
        a += sdir * (wch / 2) / Math.max(rx, ry);
        const px = cx + Math.cos(a) * rx;
        const py = cy + Math.sin(a) * ry;
        // Tangent direction of the ellipse at parameter a
        const tangent = Math.atan2(ry * Math.cos(a), -rx * Math.sin(a)) + (flip ? Math.PI : 0);
        ctx.save();
        ctx.translate(px, py);
        ctx.rotate(tangent);
        ctx.fillText(ch, 0, 0);
        ctx.restore();
        a += sdir * (wch / 2) / Math.max(rx, ry);
    }
}

function render(t) {
    const w = canvas.width, h = canvas.height;
    const cx = w / 2, cy = h / 2;

    ctx.fillStyle = BG;
    ctx.fillRect(0, 0, w, h);

    // Orbit guides
    const rx = w * 0.36, ry = h * 0.32;
    ctx.strokeStyle = RING;
    ctx.lineWidth = 1.5;
    ctx.beginPath();
    ctx.ellipse(cx, cy, rx, ry, 0, 0, Math.PI * 2);
    ctx.stroke();
    ctx.beginPath();
    ctx.ellipse(cx, cy, rx * 0.55, ry * 0.55, 0, 0, Math.PI * 2);
    ctx.stroke();

    // Outer words, evenly spaced, orbiting clockwise
    const base = Math.min(w, h);
    const size = base * 0.055;
    for (let i = 0; i < ORBIT_WORDS.length; i++) {
        const ang = t * 0.45 + (i * Math.PI * 2) / ORBIT_WORDS.length;
        drawWordOnPath(ORBIT_WORDS[i], cx, cy, rx, ry, ang, size,
            WORD_COLORS[i % WORD_COLORS.length]);
    }

    // Inner words, counter-rotating
    for (let i = 0; i < CORE_WORDS.length; i++) {
        const ang = -t * 0.7 + (i * Math.PI * 2) / CORE_WORDS.length;
        drawWordOnPath(CORE_WORDS[i], cx, cy, rx * 0.55, ry * 0.55, ang, size * 0.7,
            WORD_COLORS[(i + 3) % WORD_COLORS.length]);
    }

    // Pulsing core
    const pulse = 1 + 0.12 * Math.sin(t * 2.4);
    ctx.font = '700 ' + Math.round(base * 0.09 * pulse) + 'px sans-serif';
    ctx.textAlign = 'center';
    ctx.textBaseline = 'middle';
    ctx.fillStyle = CORE;
    ctx.fillText('Aa', cx, cy);

    ctx.font = '400 12px monospace';
    ctx.fillStyle = 'rgba(255,255,255,0.35)';
    ctx.fillText('type_orbit — words on an ellipse', w / 2, h - 14);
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