// ============================================================================
// extrude — Extrude
// One big word rendered as a stack of offset copies, building a solid 3D
// extrusion that slowly rotates in perspective (shear + per-layer offset),
// with a bright face layer on top and a soft shadow underneath.
//
// Controls: none — the extrusion sways on its own from frame one.
//           Cmd/Ctrl+R reloads the script.
// ============================================================================

console.log('extrude — Extrude');

// ----------------------------------------------------------------- palette ---

const BG_TOP = '#1a0f2e';
const BG_BOT = '#0d0819';
const FACE = '#ffe66d';
const FACE_STROKE = '#ff9f43';
const DEPTH_NEAR = '#ff6b6b';
const DEPTH_FAR = '#5f27cd';
const WORD = 'DEPTH';
const LAYERS = 26;

// ------------------------------------------------------------------ state ---

let time = 0;
let lastNow = performance.now();

function lerpColor(a, b, t) {
    const ar = parseInt(a.slice(1, 3), 16), ag = parseInt(a.slice(3, 5), 16), ab = parseInt(a.slice(5, 7), 16);
    const br = parseInt(b.slice(1, 3), 16), bg = parseInt(b.slice(3, 5), 16), bb = parseInt(b.slice(5, 7), 16);
    const r = Math.round(ar + (br - ar) * t);
    const g = Math.round(ag + (bg - ag) * t);
    const bl = Math.round(ab + (bb - ab) * t);
    return 'rgb(' + r + ',' + g + ',' + bl + ')';
}

function render(t) {
    const w = canvas.width, h = canvas.height;

    // Background
    const bg = ctx.createLinearGradient(0, 0, 0, h);
    bg.addColorStop(0, BG_TOP);
    bg.addColorStop(1, BG_BOT);
    ctx.fillStyle = bg;
    ctx.fillRect(0, 0, w, h);

    const size = Math.min(w * 0.22, h * 0.34);
    ctx.font = '900 ' + Math.round(size) + 'px sans-serif';
    ctx.textAlign = 'center';
    ctx.textBaseline = 'middle';

    // Extrusion direction slowly swings; depth per layer is fixed.
    const swing = Math.sin(t * 0.5);
    const dx = Math.cos(t * 0.35) * size * 0.02;
    const dy = size * 0.028 + swing * size * 0.008;
    const cx = w / 2, cy = h * 0.46;

    // Soft ground shadow: squashed dark copy below
    ctx.save();
    ctx.translate(cx, cy + size * 0.62);
    ctx.scale(1, 0.28);
    ctx.fillStyle = 'rgba(0,0,0,0.45)';
    ctx.fillText(WORD, 0, 0);
    ctx.restore();

    // Back-to-front layer stack
    for (let i = LAYERS; i >= 1; i--) {
        const f = i / LAYERS;
        ctx.fillStyle = lerpColor(DEPTH_NEAR, DEPTH_FAR, f);
        ctx.fillText(WORD, cx + dx * i, cy + dy * i);
    }

    // Bright face with stroke
    ctx.fillStyle = FACE;
    ctx.fillText(WORD, cx, cy);
    ctx.lineWidth = Math.max(2, size * 0.012);
    ctx.strokeStyle = FACE_STROKE;
    ctx.strokeText(WORD, cx, cy);

    // Sweeping highlight across the face (clipped to the word box)
    ctx.save();
    const sweep = ((t * 0.25) % 1.6) - 0.3; // 0..1 across, with pause
    if (sweep >= 0 && sweep <= 1) {
        ctx.globalCompositeOperation = 'lighter';
        const sx = cx - size * WORD.length * 0.32 + sweep * size * WORD.length * 0.64;
        const grad = ctx.createLinearGradient(sx - size * 0.2, 0, sx + size * 0.2, 0);
        grad.addColorStop(0, 'rgba(255,255,255,0)');
        grad.addColorStop(0.5, 'rgba(255,255,255,0.5)');
        grad.addColorStop(1, 'rgba(255,255,255,0)');
        ctx.fillStyle = grad;
        ctx.fillRect(cx - size * WORD.length * 0.4, cy - size * 0.6, size * WORD.length * 0.8, size * 1.2);
    }
    ctx.restore();

    ctx.font = '400 12px monospace';
    ctx.textAlign = 'center';
    ctx.textBaseline = 'alphabetic';
    ctx.fillStyle = 'rgba(255,255,255,0.35)';
    ctx.fillText('extrude — ' + LAYERS + ' offset layers', w / 2, h - 12);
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