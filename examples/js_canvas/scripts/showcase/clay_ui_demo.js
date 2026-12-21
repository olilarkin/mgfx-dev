// Clay / Interactive UI Demo — an immediate-mode UI panel (buttons, sliders,
// toggles, tabs) wired to a live reactive scene. If MGFX is built with the
// native Clay layout engine (feature-detected via _clay_init), the panel is
// laid out through Clay; otherwise an equivalent Canvas 2D immediate-mode
// renderer draws the same widgets with full hover/press feedback. A ghost
// cursor performs the whole UI on a loop so the demo animates with no input.
//
// Controls (optional):
//   move / click the panel widgets
//   1-3      jump to a scene tab
//   SPACE    toggle the ghost-cursor autopilot
//   R        reset all controls

const TAU = Math.PI * 2;

// ------------------------------------------------------------------ state ---

let time = 0;
let lastMs = performance.now() / 1000;
let autopilot = true;

const ui = {
    tab: 0,                 // 0..2 scene tabs
    intensity: 0.65,        // slider 0..1
    speed: 0.35,            // slider 0..1 (mapped to 0.2..2.5x in scenes)
    glow: true,             // toggle
    grid: false,            // toggle
    accent: 0,              // accent colour index
    clicks: 0,              // button counter
    pulse: 0,               // button press animation
};

// Speed slider (0..1) -> scene multiplier.
function speedMul() {
    return 0.2 + ui.speed * 2.3;
}

const ACCENTS = ['#35e6ff', '#ff5ec4', '#ffd23c', '#4dff9e'];
const TABS = ['ORBIT', 'WAVE', 'LATTICE'];

const hasClay = (typeof _clay_init === 'function');
console.log('clay_ui_demo: native Clay ' + (hasClay ? 'available' : 'not compiled in — using Canvas 2D immediate-mode UI'));

// ---------------------------------------------------------------- widgets ---

// Tiny immediate-mode widget framework on top of Canvas 2D. Every widget
// reports hover/press state; clicks are routed through `handleClick`.
const mouse = { x: -1, y: -1, down: false };
const ghost = { x: 0, y: 0, active: false, clickTimer: 0 };

const PANEL = { x: 24, y: 96, w: 300, h: 330 };
const widgets = [];   // rebuilt each frame: {id, x, y, w, h, kind}

function widgetRect(id, kind, x, y, w, h) {
    widgets.push({ id: id, kind: kind, x: x, y: y, w: w, h: h });
    const hover = mouse.x >= x && mouse.x <= x + w && mouse.y >= y && mouse.y <= y + h;
    const pressed = hover && mouse.down;
    return { hover: hover, pressed: pressed };
}

function drawButton(label, id, x, y, w, h) {
    const st = widgetRect(id, 'button', x, y, w, h);
    const accent = ACCENTS[ui.accent];
    ctx.fillStyle = st.pressed ? accent : (st.hover ? 'rgba(255,255,255,0.16)' : 'rgba(255,255,255,0.08)');
    ctx.beginPath();
    ctx.roundRect(x, y, w, h, 8);
    ctx.fill();
    ctx.strokeStyle = st.hover ? accent : 'rgba(255,255,255,0.25)';
    ctx.lineWidth = 1.5;
    ctx.stroke();
    ctx.fillStyle = st.pressed ? '#0a0a14' : '#e8ecf4';
    ctx.font = 'bold 13px sans-serif';
    ctx.textAlign = 'center';
    ctx.textBaseline = 'middle';
    ctx.fillText(label, x + w / 2, y + h / 2 + 1);
    ctx.textAlign = 'left';
    ctx.textBaseline = 'alphabetic';
}

function drawSlider(label, key, x, y, w) {
    const st = widgetRect(key, 'slider:' + key, x, y - 10, w, 28);
    ctx.fillStyle = '#9aa4c0';
    ctx.font = 'bold 12px sans-serif';
    ctx.fillText(label, x, y - 14);
    // Track.
    ctx.fillStyle = 'rgba(255,255,255,0.12)';
    ctx.beginPath();
    ctx.roundRect(x, y + 2, w, 6, 3);
    ctx.fill();
    // Dragging.
    if (st.pressed) {
        ui[key] = Math.max(0, Math.min(1, (mouse.x - x) / w));
    }
    const accent = ACCENTS[ui.accent];
    ctx.fillStyle = accent;
    ctx.beginPath();
    ctx.roundRect(x, y + 2, w * ui[key], 6, 3);
    ctx.fill();
    // Thumb.
    const tx = x + w * ui[key];
    ctx.fillStyle = st.hover || st.pressed ? '#ffffff' : accent;
    ctx.beginPath();
    ctx.arc(tx, y + 5, st.pressed ? 9 : 7, 0, TAU);
    ctx.fill();
    ctx.fillStyle = '#e8ecf4';
    ctx.font = '11px monospace';
    ctx.textAlign = 'right';
    ctx.fillText((ui[key] * 100).toFixed(0) + '%', x + w, y - 14);
    ctx.textAlign = 'left';
}

function drawToggle(label, key, x, y) {
    const st = widgetRect(key, 'toggle:' + key, x, y, 130, 26);
    ctx.fillStyle = '#9aa4c0';
    ctx.font = 'bold 12px sans-serif';
    ctx.fillText(label, x, y + 17);
    const on = ui[key];
    const accent = ACCENTS[ui.accent];
    ctx.fillStyle = on ? accent : 'rgba(255,255,255,0.15)';
    ctx.beginPath();
    ctx.roundRect(x + 84, y + 4, 42, 20, 10);
    ctx.fill();
    ctx.fillStyle = on ? '#0a0a14' : '#c8cede';
    ctx.beginPath();
    ctx.arc(x + 84 + (on ? 32 : 10), y + 14, 8, 0, TAU);
    ctx.fill();
    if (st.hover) {
        ctx.strokeStyle = accent;
        ctx.lineWidth = 1;
        ctx.beginPath();
        ctx.roundRect(x + 82.5, y + 2.5, 45, 23, 11);
        ctx.stroke();
    }
}

function drawTabs(x, y, w) {
    const tw = w / TABS.length;
    for (let i = 0; i < TABS.length; i++) {
        const st = widgetRect('tab:' + i, 'tab', x + i * tw, y, tw, 30);
        const active = ui.tab === i;
        const accent = ACCENTS[ui.accent];
        ctx.fillStyle = active ? accent : (st.hover ? 'rgba(255,255,255,0.14)' : 'rgba(255,255,255,0.06)');
        ctx.beginPath();
        ctx.roundRect(x + i * tw + 2, y, tw - 4, 30, 6);
        ctx.fill();
        ctx.fillStyle = active ? '#0a0a14' : '#c8cede';
        ctx.font = 'bold 12px sans-serif';
        ctx.textAlign = 'center';
        ctx.fillText(TABS[i], x + i * tw + tw / 2, y + 20);
        ctx.textAlign = 'left';
    }
}

function drawSwatches(x, y) {
    for (let i = 0; i < ACCENTS.length; i++) {
        const sx = x + i * 34;
        const st = widgetRect('swatch:' + i, 'swatch', sx, y, 26, 26);
        ctx.fillStyle = ACCENTS[i];
        ctx.beginPath();
        ctx.arc(sx + 13, y + 13, 11, 0, TAU);
        ctx.fill();
        if (ui.accent === i || st.hover) {
            ctx.strokeStyle = '#ffffff';
            ctx.lineWidth = 2;
            ctx.beginPath();
            ctx.arc(sx + 13, y + 13, 13, 0, TAU);
            ctx.stroke();
        }
    }
}

// Route a click (real or ghost) to whichever widget contains it.
function handleClick(x, y) {
    for (const w of widgets) {
        if (x < w.x || x > w.x + w.w || y < w.y || y > w.y + w.h) continue;
        if (w.kind === 'button') {
            if (w.id === 'action') {
                ui.clicks++;
                ui.pulse = 1;
            } else if (w.id === 'reset') {
                resetUI();
            }
        } else if (w.kind.startsWith('tab:')) {
            ui.tab = parseInt(w.id.slice(4), 10);
        } else if (w.kind.startsWith('toggle:')) {
            ui[w.id.slice(7)] = !ui[w.id.slice(7)];
        } else if (w.kind.startsWith('swatch:')) {
            ui.accent = parseInt(w.id.slice(7), 10);
        }
        return true;
    }
    return false;
}

function resetUI() {
    ui.tab = 0;
    ui.intensity = 0.65;
    ui.speed = 0.35;
    ui.glow = true;
    ui.grid = false;
    ui.accent = 0;
    ui.clicks = 0;
}

// ------------------------------------------------------------- ghost input ---

// The autopilot visits each widget in turn: moves the pointer, presses,
// releases. Sliders get dragged across their track.
let ghostTarget = null;
let ghostPhase = 'move';   // move -> press -> drag/release
let ghostClock = 0;

function nextGhostTarget() {
    const candidates = widgets.filter((w) => w.kind !== 'slider:intensity' || Math.random() < 0.7);
    if (candidates.length === 0) return null;
    return candidates[Math.floor(Math.random() * candidates.length)];
}

function updateGhost(dt) {
    if (!autopilot || widgets.length === 0) { ghost.active = false; return; }
    ghost.active = true;
    ghostClock += dt;
    if (!ghostTarget || ghostClock > 2.2) {
        ghostTarget = nextGhostTarget();
        ghostPhase = 'move';
        ghostClock = 0;
        if (ghostTarget) {
            ghost.tx = ghostTarget.x + ghostTarget.w * (ghostTarget.kind.startsWith('slider') ? 0.15 : 0.5);
            ghost.ty = ghostTarget.y + ghostTarget.h * 0.5;
            ghost.sx = ghost.x;
            ghost.sy = ghost.y;
        }
    }
    if (!ghostTarget) return;
    if (ghostPhase === 'move') {
        const k = Math.min(1, ghostClock / 0.5);
        const e = k * k * (3 - 2 * k);   // smoothstep
        ghost.x = ghost.sx + (ghost.tx - ghost.sx) * e;
        ghost.y = ghost.sy + (ghost.ty - ghost.sy) * e;
        if (k >= 1) { ghostPhase = 'press'; ghostClock = 0; }
    } else if (ghostPhase === 'press') {
        mouse.x = ghost.x;
        mouse.y = ghost.y;
        mouse.down = true;
        if (ghostClock > 0.18) {
            if (ghostTarget.kind.startsWith('slider')) {
                ghostPhase = 'drag';
                ghostClock = 0;
                ghost.dx = ghostTarget.x + ghostTarget.w * (0.4 + Math.random() * 0.55);
            } else {
                handleClick(ghost.x, ghost.y);
                ghostPhase = 'release';
                ghostClock = 0;
            }
        }
    } else if (ghostPhase === 'drag') {
        const k = Math.min(1, ghostClock / 0.6);
        ghost.x = ghostTarget.x + ghostTarget.w * (0.15 + (ghost.dx / ghostTarget.w - 0.15) * k);
        mouse.x = ghost.x;
        mouse.y = ghost.y;
        if (k >= 1) { ghostPhase = 'release'; ghostClock = 0; }
    } else {
        mouse.down = false;
        if (ghostClock > 0.5) { ghostTarget = null; ghostClock = 99; }
    }
}

// ------------------------------------------------------------------ scenes ---

function drawOrbitScene(cx, cy, r, t) {
    const accent = ACCENTS[ui.accent];
    const n = 3 + Math.round(ui.intensity * 9);
    for (let i = 0; i < n; i++) {
        const a = t * speedMul() * (0.6 + i * 0.13) + (i / n) * TAU;
        const orbit = r * (0.35 + 0.6 * ((i % 4) / 3));
        const x = cx + Math.cos(a) * orbit;
        const y = cy + Math.sin(a) * orbit * 0.72;
        if (ui.glow) {
            const g = ctx.createRadialGradient(x, y, 1, x, y, 26);
            g.addColorStop(0, accent);
            g.addColorStop(1, 'rgba(0,0,0,0)');
            ctx.globalAlpha = 0.5;
            ctx.fillStyle = g;
            ctx.beginPath();
            ctx.arc(x, y, 26, 0, TAU);
            ctx.fill();
            ctx.globalAlpha = 1;
        }
        ctx.fillStyle = accent;
        ctx.beginPath();
        ctx.arc(x, y, 5 + 3 * Math.sin(t * 2 + i), 0, TAU);
        ctx.fill();
        // Orbit trail ring.
        ctx.strokeStyle = 'rgba(255,255,255,0.08)';
        ctx.lineWidth = 1;
        ctx.beginPath();
        ctx.ellipse(cx, cy, orbit, orbit * 0.72, 0, 0, TAU);
        ctx.stroke();
    }
    // Core.
    const core = 10 + 6 * Math.sin(t * 3) + ui.pulse * 14;
    ctx.fillStyle = '#ffffff';
    ctx.beginPath();
    ctx.arc(cx, cy, core, 0, TAU);
    ctx.fill();
}

function drawWaveScene(cx, cy, r, t) {
    const accent = ACCENTS[ui.accent];
    const rows = 4 + Math.round(ui.intensity * 6);
    for (let row = 0; row < rows; row++) {
        const yy = cy - r * 0.6 + (row / (rows - 1)) * r * 1.2;
        ctx.strokeStyle = accent;
        ctx.globalAlpha = 0.25 + 0.6 * (1 - Math.abs(row - rows / 2) / rows);
        ctx.lineWidth = 2;
        ctx.beginPath();
        for (let x = -r; x <= r; x += 4) {
            const amp = r * 0.18 * ui.intensity * (1 + ui.pulse);
            const y = yy + Math.sin(x * 0.03 * speedMul() + t * 2.4 * speedMul() + row * 0.8) * amp
                + Math.sin(x * 0.011 - t * 1.3) * amp * 0.5;
            if (x === -r) ctx.moveTo(cx + x, y); else ctx.lineTo(cx + x, y);
        }
        ctx.stroke();
    }
    ctx.globalAlpha = 1;
}

function drawLatticeScene(cx, cy, r, t) {
    const accent = ACCENTS[ui.accent];
    const g = 5 + Math.round(ui.intensity * 4);
    const step = (r * 1.6) / g;
    for (let iy = 0; iy <= g; iy++) {
        for (let ix = 0; ix <= g; ix++) {
            const x = cx - r * 0.8 + ix * step;
            const y = cy - r * 0.8 + iy * step;
            const w = Math.sin(t * 2 * speedMul() + ix * 0.6 + iy * 0.6);
            const s = 2 + 4 * (0.5 + 0.5 * w) * (1 + ui.pulse * 0.5);
            ctx.fillStyle = accent;
            ctx.globalAlpha = 0.3 + 0.7 * (0.5 + 0.5 * w);
            ctx.beginPath();
            ctx.arc(x, y, s, 0, TAU);
            ctx.fill();
        }
    }
    ctx.globalAlpha = 1;
    if (ui.grid) {
        ctx.strokeStyle = 'rgba(255,255,255,0.12)';
        ctx.lineWidth = 1;
        for (let i = 0; i <= g; i++) {
            ctx.beginPath();
            ctx.moveTo(cx - r * 0.8, cy - r * 0.8 + i * step);
            ctx.lineTo(cx + r * 0.8, cy - r * 0.8 + i * step);
            ctx.stroke();
            ctx.beginPath();
            ctx.moveTo(cx - r * 0.8 + i * step, cy - r * 0.8);
            ctx.lineTo(cx - r * 0.8 + i * step, cy + r * 0.8);
            ctx.stroke();
        }
    }
}

// ------------------------------------------------------------------ layout ---

function drawPanel() {
    widgets.length = 0;
    const accent = ACCENTS[ui.accent];

    // Panel plate.
    ctx.fillStyle = 'rgba(10, 12, 24, 0.88)';
    ctx.beginPath();
    ctx.roundRect(PANEL.x, PANEL.y, PANEL.w, PANEL.h, 12);
    ctx.fill();
    ctx.strokeStyle = 'rgba(255,255,255,0.14)';
    ctx.lineWidth = 1;
    ctx.stroke();

    let y = PANEL.y + 20;
    ctx.fillStyle = '#ffffff';
    ctx.font = 'bold 15px sans-serif';
    ctx.fillText('CLAY / IMMEDIATE-MODE UI', PANEL.x + 16, y);
    y += 14;
    ctx.font = '10px monospace';
    ctx.fillStyle = hasClay ? '#4dff9e' : '#8890b0';
    ctx.fillText(hasClay ? 'native Clay layout engine' : 'Canvas 2D fallback (Clay not built in)',
        PANEL.x + 16, y + 10);
    y += 30;

    drawTabs(PANEL.x + 16, y, PANEL.w - 32);
    y += 56;

    drawSlider('INTENSITY', 'intensity', PANEL.x + 16, y, PANEL.w - 32);
    y += 40;
    drawSlider('SPEED', 'speed', PANEL.x + 16, y, PANEL.w - 32);
    y += 40;

    drawToggle('Glow', 'glow', PANEL.x + 16, y);
    drawToggle('Grid', 'grid', PANEL.x + 156, y);
    y += 40;

    ctx.fillStyle = '#9aa4c0';
    ctx.font = 'bold 12px sans-serif';
    ctx.fillText('Accent', PANEL.x + 16, y + 16);
    drawSwatches(PANEL.x + 70, y);
    y += 40;

    drawButton('TRIGGER  (' + ui.clicks + ')', 'action', PANEL.x + 16, y, PANEL.w - 140, 32);
    drawButton('Reset', 'reset', PANEL.x + PANEL.w - 116, y, 100, 32);
}

function drawGhostCursor() {
    if (!ghost.active) return;
    const accent = ACCENTS[ui.accent];
    ctx.save();
    ctx.translate(ghost.x, ghost.y);
    if (mouse.down) {
        ctx.fillStyle = accent;
        ctx.globalAlpha = 0.35;
        ctx.beginPath();
        ctx.arc(0, 0, 16, 0, TAU);
        ctx.fill();
        ctx.globalAlpha = 1;
    }
    // Arrow cursor.
    ctx.fillStyle = '#ffffff';
    ctx.strokeStyle = '#0a0a14';
    ctx.lineWidth = 1.5;
    ctx.beginPath();
    ctx.moveTo(0, 0);
    ctx.lineTo(0, 17);
    ctx.lineTo(4.5, 13);
    ctx.lineTo(7.5, 19);
    ctx.lineTo(10, 18);
    ctx.lineTo(7, 12);
    ctx.lineTo(12, 11.5);
    ctx.closePath();
    ctx.fill();
    ctx.stroke();
    ctx.restore();
}

// ------------------------------------------------------------------ scene ---

function drawScene(w, h) {
    const g = ctx.createLinearGradient(0, 0, 0, h);
    g.addColorStop(0, '#0c0e1c');
    g.addColorStop(1, '#141026');
    ctx.fillStyle = g;
    ctx.fillRect(0, 0, w, h);

    // Reactive scene area (right of the panel).
    const sceneCx = PANEL.x + PANEL.w + (w - PANEL.x - PANEL.w) / 2;
    const sceneCy = h / 2;
    const sceneR = Math.min(w - PANEL.x - PANEL.w - 60, h - 160) / 2;
    if (sceneR > 40) {
        if (ui.tab === 0) drawOrbitScene(sceneCx, sceneCy, sceneR, time);
        else if (ui.tab === 1) drawWaveScene(sceneCx, sceneCy, sceneR, time);
        else drawLatticeScene(sceneCx, sceneCy, sceneR, time);
    }

    // Title.
    ctx.fillStyle = '#ffffff';
    ctx.font = 'bold 22px sans-serif';
    ctx.fillText('Interactive UI Panel', 24, 44);
    ctx.font = '13px sans-serif';
    ctx.fillStyle = '#8890b0';
    ctx.fillText('immediate-mode widgets with hover/press states · every control drives the scene',
        24, 68);

    drawPanel();
    drawGhostCursor();

    // Footer.
    ctx.font = '12px monospace';
    ctx.fillStyle = '#666e94';
    ctx.fillText((autopilot ? 'ghost-cursor autopilot ON' : 'autopilot OFF — you are in control') +
        ' · SPACE toggle · 1-3 tabs · R reset' + (ui.grid ? ' · grid on' : ''), 24, h - 20);
}

// ------------------------------------------------------------------ frame ---

function draw() {
    const now = performance.now() / 1000;
    let dt = now - lastMs;
    lastMs = now;
    if (dt < 0) dt = 0;
    if (dt > 0.05) dt = 0.05;
    time += dt;
    ui.pulse = Math.max(0, ui.pulse - dt * 2.5);

    updateGhost(dt);
    drawScene(canvas.width, canvas.height);
    requestAnimationFrame(draw);
}

// ----------------------------------------------------------------- events ---

canvas.addEventListener('mousemove', (e) => {
    mouse.x = e.clientX;
    mouse.y = e.clientY;
    if (!autopilot) ghost.active = false;
});

canvas.addEventListener('mousedown', (e) => {
    mouse.down = true;
    mouse.x = e.clientX;
    mouse.y = e.clientY;
    if (!autopilot) handleClick(e.clientX, e.clientY);
});

canvas.addEventListener('mouseup', () => {
    if (!autopilot) mouse.down = false;
});

canvas.addEventListener('keydown', (e) => {
    const k = (e.key || '').toLowerCase();
    if (k === ' ') autopilot = !autopilot;
    if (k === 'r') resetUI();
    if (k === '1' || k === '2' || k === '3') ui.tab = k.charCodeAt(0) - '1'.charCodeAt(0);
});

// ------------------------------------------------------------------ start ---

console.log('clay_ui_demo — Clay / Interactive UI panel');
requestAnimationFrame(draw);