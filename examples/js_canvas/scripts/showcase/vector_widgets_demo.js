// Vector Widgets Demo — MGFX's native widget system (knobs, sliders,
// switches, buttons created through mgfx.root) rendered on top of the canvas
// and wired to a live "synth rack" visualiser drawn in Canvas 2D. An
// autopilot performs on the widgets when there is no user input, so the rack
// is always playing; grabbing a control takes over.
//
// Controls (optional — widgets are also directly draggable):
//   drag knobs / sliders, flip the switch, press buttons
//   SPACE    toggle autopilot performance
//   R        reset all values

const TAU = Math.PI * 2;

// ------------------------------------------------------------------ state ---

let time = 0;
let lastMs = performance.now() / 1000;
let autopilot = true;
let lastUserInput = -10;       // seconds since load; gates autopilot handoff

const values = {
    cutoff: 0.65,   // knob 1 — filter colour
    resonance: 0.4, // knob 2
    drive: 0.5,     // slider
    mix: 0.7,       // slider
    beat: 0,        // switch: 0/1 — rhythm on/off
    level: 0.8,     // meter level driven by everything above
};

// Colours are 0xAARRGGBB for the widget style objects.
const C = {
    green: 0xFF2ECC71, blue: 0xFF3498DB, red: 0xFFE74C3C,
    purple: 0xFF9B59B6, teal: 0xFF1ABC9C, orange: 0xFFF39C12,
    dark: 0xFF232936,
};

const widgets = {};

function createRack() {
    const root = mgfx.root;

    widgets.cutoff = root.createKnob({ x: 70, y: 120, width: 84, height: 84 });
    widgets.cutoff.name = 'cutoff';
    widgets.cutoff.value = values.cutoff;
    widgets.cutoff.style = { fgColor: C.green, bgColor: C.dark, roundness: 1.0 };
    widgets.cutoff.onValueChange = (v) => { values.cutoff = v; markUser(); };

    widgets.resonance = root.createKnob({ x: 190, y: 120, width: 84, height: 84 });
    widgets.resonance.name = 'resonance';
    widgets.resonance.value = values.resonance;
    widgets.resonance.style = { fgColor: C.blue, bgColor: C.dark, roundness: 1.0 };
    widgets.resonance.onValueChange = (v) => { values.resonance = v; markUser(); };

    widgets.drive = root.createSlider({ x: 330, y: 110, width: 26, height: 110 });
    widgets.drive.name = 'drive';
    widgets.drive.value = values.drive;
    widgets.drive.style = { fgColor: C.red, bgColor: C.dark, roundness: 0.5 };
    widgets.drive.onValueChange = (v) => { values.drive = v; markUser(); };

    widgets.mix = root.createSlider({ x: 390, y: 110, width: 26, height: 110 });
    widgets.mix.name = 'mix';
    widgets.mix.value = values.mix;
    widgets.mix.style = { fgColor: C.purple, bgColor: C.dark, roundness: 0.5 };
    widgets.mix.onValueChange = (v) => { values.mix = v; markUser(); };

    widgets.beat = root.createSwitch({ x: 470, y: 140, width: 64, height: 32, numStates: 2 });
    widgets.beat.name = 'beat';
    widgets.beat.value = values.beat;
    widgets.beat.style = { fgColor: C.teal, bgColor: C.dark, roundness: 0.3 };
    widgets.beat.onValueChange = (v) => { values.beat = v > 0.5 ? 1 : 0; markUser(); };

    widgets.panic = root.createButton({ x: 470, y: 195, width: 90, height: 30, label: 'PANIC' });
    widgets.panic.name = 'panic';
    widgets.panic.style = { fgColor: C.orange, bgColor: C.dark, roundness: 0.25 };
    widgets.panic.onValueChange = () => {
        resetValues();
        markUser();
    };
}

function markUser() {
    lastUserInput = time;
}

function resetValues() {
    values.cutoff = 0.65;
    values.resonance = 0.4;
    values.drive = 0.5;
    values.mix = 0.7;
    values.beat = 0;
    if (widgets.cutoff) widgets.cutoff.value = values.cutoff;
    if (widgets.resonance) widgets.resonance.value = values.resonance;
    if (widgets.drive) widgets.drive.value = values.drive;
    if (widgets.mix) widgets.mix.value = values.mix;
    if (widgets.beat) widgets.beat.value = values.beat;
}

// ------------------------------------------------------------------ scene ---

// Autopilot: when the user has been idle for 3 s, the knobs and sliders
// drift on slow LFOs and the beat switch toggles on a bar cycle. Values are
// pushed back into the widgets so the visuals match.
function runAutopilot() {
    if (!autopilot || time - lastUserInput < 3) return;
    const t = time;
    values.cutoff = 0.5 + 0.42 * Math.sin(t * 0.31);
    values.resonance = 0.5 + 0.45 * Math.sin(t * 0.23 + 1.7);
    values.drive = 0.5 + 0.45 * Math.sin(t * 0.17 + 3.1);
    values.mix = 0.5 + 0.48 * Math.sin(t * 0.13 + 4.4);
    values.beat = (Math.floor(t * 2) % 4) < 3 ? 1 : 0;
    if (widgets.cutoff) widgets.cutoff.value = values.cutoff;
    if (widgets.resonance) widgets.resonance.value = values.resonance;
    if (widgets.drive) widgets.drive.value = values.drive;
    if (widgets.mix) widgets.mix.value = values.mix;
    if (widgets.beat) widgets.beat.value = values.beat;
}

function drawScene(w, h) {
    // Rack faceplate.
    const g = ctx.createLinearGradient(0, 0, 0, h);
    g.addColorStop(0, '#141824');
    g.addColorStop(1, '#0c0e18');
    ctx.fillStyle = g;
    ctx.fillRect(0, 0, w, h);

    // Brushed-metal streaks.
    ctx.globalAlpha = 0.05;
    ctx.fillStyle = '#ffffff';
    for (let i = 0; i < 40; i++) {
        const y = (i * 37 + 11) % h;
        ctx.fillRect(0, y, w, 1);
    }
    ctx.globalAlpha = 1;

    ctx.fillStyle = '#e8ecf4';
    ctx.font = 'bold 24px sans-serif';
    ctx.fillText('VECTOR WIDGETS — SYNTH RACK', 28, 46);
    ctx.font = '13px sans-serif';
    ctx.fillStyle = '#7c86a2';
    ctx.fillText('native mgfx.root widgets over a Canvas 2D visualiser · autopilot plays when idle',
        28, 70);

    // Widget zone plate.
    ctx.fillStyle = 'rgba(255,255,255,0.04)';
    ctx.fillRect(40, 96, 560, 160);
    ctx.strokeStyle = 'rgba(255,255,255,0.10)';
    ctx.lineWidth = 1;
    ctx.strokeRect(40.5, 96.5, 560, 160);

    // Widget labels (positions match createRack()).
    ctx.font = 'bold 11px monospace';
    ctx.fillStyle = '#9aa4c0';
    ctx.textAlign = 'center';
    ctx.fillText('CUTOFF', 112, 226);
    ctx.fillText('RESONANCE', 232, 226);
    ctx.fillText('DRIVE', 343, 240);
    ctx.fillText('MIX', 403, 240);
    ctx.fillText('BEAT', 502, 190);
    ctx.textAlign = 'left';
    ctx.font = '11px monospace';
    ctx.fillStyle = '#5fd68b';
    ctx.fillText((values.cutoff * 100).toFixed(0) + '%', 96, 242);
    ctx.fillStyle = '#5fa8d6';
    ctx.fillText((values.resonance * 100).toFixed(0) + '%', 216, 242);
    ctx.fillStyle = '#d65f5f';
    ctx.fillText((values.drive * 100).toFixed(0) + '%', 328, 256);
    ctx.fillStyle = '#a05fd6';
    ctx.fillText((values.mix * 100).toFixed(0) + '%', 388, 256);

    // Oscilloscope driven by the widget values.
    const sx = 40;
    const sy = 290;
    const sw = Math.min(w - 80, 700);
    const sh = h - sy - 90;
    ctx.fillStyle = '#060810';
    ctx.fillRect(sx, sy, sw, sh);
    ctx.strokeStyle = 'rgba(120,255,180,0.12)';
    for (let i = 1; i < 6; i++) {
        const y = sy + (sh * i) / 6;
        ctx.beginPath(); ctx.moveTo(sx, y); ctx.lineTo(sx + sw, y); ctx.stroke();
    }
    // Waveform: cutoff sets frequency, resonance adds harmonics + glow,
    // drive folds the amplitude, beat gates it rhythmically.
    const midY = sy + sh / 2;
    const freq = 2 + values.cutoff * 14;
    const beatOn = values.beat > 0.5;
    const beatPhase = beatOn ? (0.55 + 0.45 * Math.abs(Math.sin(time * Math.PI * 2))) : 1;
    ctx.strokeStyle = '#4dff9e';
    ctx.lineWidth = 2;
    ctx.shadowColor = '#4dff9e';
    ctx.shadowBlur = 6 + values.resonance * 18;
    ctx.beginPath();
    for (let i = 0; i <= sw; i += 2) {
        const u = i / sw;
        let v = Math.sin(u * TAU * freq + time * 3);
        v += values.resonance * 0.6 * Math.sin(u * TAU * freq * 2.7 - time * 5);
        v *= (0.3 + values.drive * 0.7);
        v = Math.tanh(v * (1 + values.drive * 2));   // drive = soft clipping
        v *= beatPhase;
        const y = midY - v * sh * 0.42 * values.mix;
        if (i === 0) ctx.moveTo(sx + i, y); else ctx.lineTo(sx + i, y);
    }
    ctx.stroke();
    ctx.shadowBlur = 0;

    // Level meter.
    const target = values.mix * (0.4 + values.drive * 0.6) * beatPhase;
    values.level += (target - values.level) * 0.15;
    const mx = sx + sw + 24;
    if (mx + 30 < w) {
        ctx.fillStyle = '#060810';
        ctx.fillRect(mx, sy, 26, sh);
        const segs = 18;
        for (let i = 0; i < segs; i++) {
            const frac = i / segs;
            const on = frac < values.level;
            ctx.fillStyle = on
                ? (frac > 0.8 ? '#ff5252' : frac > 0.6 ? '#ffd23c' : '#4dff9e')
                : 'rgba(255,255,255,0.07)';
            ctx.fillRect(mx + 3, sy + sh - 4 - (i + 1) * ((sh - 8) / segs), 20, (sh - 8) / segs - 2);
        }
        ctx.fillStyle = '#7c86a2';
        ctx.font = '10px monospace';
        ctx.fillText('LVL', mx + 4, sy - 8);
    }

    // Spectrum bars fed by cutoff/resonance.
    for (let i = 0; i < 24; i++) {
        const u = i / 24;
        const env = Math.exp(-Math.abs(u - values.cutoff) * 6);
        const amp = env * (0.4 + 0.6 * Math.abs(Math.sin(time * 4 + i * 1.3))) * values.level;
        ctx.fillStyle = 'hsl(' + (140 + u * 120).toFixed(0) + ',70%,' + (30 + amp * 40).toFixed(0) + '%)';
        const bh = Math.max(1, amp * 22);
        ctx.fillRect(sx + i * ((sw - 60) / 24), sy - 6 - bh, (sw - 60) / 24 - 3, bh);
    }

    // Footer.
    ctx.font = '12px monospace';
    ctx.fillStyle = '#66708c';
    ctx.fillText((autopilot ? 'AUTOPILOT' : 'MANUAL') +
        (autopilot && time - lastUserInput < 3 ? ' (handoff in ' + (3 - (time - lastUserInput)).toFixed(1) + 's)' : '') +
        ' · SPACE autopilot · R reset · drag the widgets above', 28, h - 24);
}

// ------------------------------------------------------------------ frame ---

function draw() {
    const now = performance.now() / 1000;
    let dt = now - lastMs;
    lastMs = now;
    if (dt < 0) dt = 0;
    if (dt > 0.05) dt = 0.05;
    time += dt;

    runAutopilot();
    drawScene(canvas.width, canvas.height);
    requestAnimationFrame(draw);
}

canvas.addEventListener('keydown', (e) => {
    const k = (e.key || '').toLowerCase();
    if (k === ' ') autopilot = !autopilot;
    if (k === 'r') resetValues();
});

// Mouse interaction on the canvas counts as user input too (widget drags
// may not always route through key events).
canvas.addEventListener('mousedown', markUser);
canvas.addEventListener('mousemove', (e) => {
    if (e.buttons) markUser();
});

// ------------------------------------------------------------------ start ---

console.log('vector_widgets_demo — Vector Widgets synth rack');
createRack();
requestAnimationFrame(draw);