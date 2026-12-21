// ImGui Panel Demo — a Dear ImGui control surface (sliders, checkboxes,
// combos, colour pickers, progress bar) drives a live canvas scene behind
// it. With no input the panel runs an "attract mode": every control slowly
// sweeps on its own so the scene is always evolving; touching a control
// hands it back to the user.
//
// Controls:
//   drag sliders / toggle checkboxes / pick combo + colours in the panels
//   R       reset all settings to defaults
//   A       toggle attract mode (auto-sweeping controls)

const TAU = Math.PI * 2;

// ---------------------------------------------------------------- defaults ---

const DEFAULTS = {
    starCount: 140,
    starSpeed: 0.6,
    showNebula: true,
    showGrid: true,
    shapeType: 0,          // combo index
    shapeCount: 6,
    shapeSize: 46,
    hue: 0.55,
    bgColor: [0.05, 0.06, 0.14],
    shapeColor: [0.30, 0.75, 1.00, 0.55],
    spin: 0.4,
};

let S = Object.assign({}, DEFAULTS);
let attract = true;
let time = 0;
let lastMs = performance.now() / 1000;
let progress = 0;

const stars = [];
for (let i = 0; i < 200; i++) {
    stars.push({
        x: Math.random(), y: Math.random(),
        size: Math.random() * 2 + 0.6, tw: Math.random() * TAU,
    });
}

function rgbCss(c, a) {
    const r = Math.round(Math.max(0, Math.min(1, c[0])) * 255);
    const g = Math.round(Math.max(0, Math.min(1, c[1])) * 255);
    const b = Math.round(Math.max(0, Math.min(1, c[2])) * 255);
    if (a !== undefined) return 'rgba(' + r + ',' + g + ',' + b + ',' + a + ')';
    return 'rgb(' + r + ',' + g + ',' + b + ')';
}

// ------------------------------------------------------------------- scene ---

function drawScene(w, h) {
    // Background gradient from the picked colour.
    const g = ctx.createLinearGradient(0, 0, 0, h);
    g.addColorStop(0, rgbCss(S.bgColor));
    const lighter = [
        Math.min(1, S.bgColor[0] + 0.06),
        Math.min(1, S.bgColor[1] + 0.06),
        Math.min(1, S.bgColor[2] + 0.10),
    ];
    g.addColorStop(1, rgbCss(lighter));
    ctx.fillStyle = g;
    ctx.fillRect(0, 0, w, h);

    // Nebula blobs.
    if (S.showNebula) {
        for (let i = 0; i < 3; i++) {
            const nx = w * (0.25 + 0.25 * i) + Math.sin(time * 0.3 + i * 2) * 60;
            const ny = h * (0.3 + 0.2 * ((i + 1) % 3)) + Math.cos(time * 0.25 + i) * 40;
            const nr = 120 + 40 * Math.sin(time * 0.5 + i);
            const ng = ctx.createRadialGradient(nx, ny, 8, nx, ny, nr);
            const hue = (S.hue + i * 0.12) % 1;
            ng.addColorStop(0, 'hsla(' + (hue * 360).toFixed(0) + ',80%,60%,0.20)');
            ng.addColorStop(1, 'hsla(' + (hue * 360).toFixed(0) + ',80%,60%,0)');
            ctx.fillStyle = ng;
            ctx.beginPath();
            ctx.arc(nx, ny, nr, 0, TAU);
            ctx.fill();
        }
    }

    // Grid.
    if (S.showGrid) {
        ctx.strokeStyle = 'rgba(255,255,255,0.07)';
        ctx.lineWidth = 1;
        const step = 48;
        const off = (time * 20 * S.starSpeed) % step;
        for (let x = -off; x < w; x += step) {
            ctx.beginPath(); ctx.moveTo(x, 0); ctx.lineTo(x, h); ctx.stroke();
        }
        for (let y = -off; y < h; y += step) {
            ctx.beginPath(); ctx.moveTo(0, y); ctx.lineTo(w, y); ctx.stroke();
        }
    }

    // Stars.
    ctx.fillStyle = '#ffffff';
    const n = Math.min(stars.length, Math.round(S.starCount));
    for (let i = 0; i < n; i++) {
        const s = stars[i];
        const x = ((s.x + time * 0.02 * S.starSpeed * s.size) % 1) * w;
        const y = s.y * h;
        ctx.globalAlpha = 0.35 + 0.65 * (0.5 + 0.5 * Math.sin(time * 2 + s.tw));
        ctx.fillRect(x, y, s.size, s.size);
    }
    ctx.globalAlpha = 1;

    // Orbiting shapes.
    const cx = w * 0.5;
    const cy = h * 0.52;
    ctx.fillStyle = rgbCss(S.shapeColor, S.shapeColor.length > 3 ? S.shapeColor[3] : 0.55);
    ctx.strokeStyle = rgbCss([S.shapeColor[0] + 0.2, S.shapeColor[1] + 0.2, S.shapeColor[2] + 0.2], 0.9);
    ctx.lineWidth = 2;
    for (let i = 0; i < S.shapeCount; i++) {
        const a = time * S.spin + (i / S.shapeCount) * TAU;
        const orbit = 130 + 30 * Math.sin(time * 0.8 + i);
        const x = cx + Math.cos(a) * orbit;
        const y = cy + Math.sin(a) * orbit * 0.6;
        const sz = S.shapeSize * (0.7 + 0.3 * Math.sin(time * 1.5 + i * 2));
        ctx.save();
        ctx.translate(x, y);
        ctx.rotate(a * 2);
        ctx.beginPath();
        if (S.shapeType === 0) {
            ctx.arc(0, 0, sz * 0.5, 0, TAU);
        } else if (S.shapeType === 1) {
            ctx.rect(-sz * 0.4, -sz * 0.4, sz * 0.8, sz * 0.8);
        } else {
            ctx.moveTo(0, -sz * 0.5);
            ctx.lineTo(sz * 0.5, sz * 0.4);
            ctx.lineTo(-sz * 0.5, sz * 0.4);
            ctx.closePath();
        }
        ctx.fill();
        ctx.stroke();
        ctx.restore();
    }

    // Title.
    ctx.fillStyle = 'rgba(255,255,255,0.9)';
    ctx.font = 'bold 24px sans-serif';
    ctx.textAlign = 'center';
    ctx.fillText('ImGui-Driven Scene', cx, 44);
    ctx.font = '13px sans-serif';
    ctx.fillStyle = 'rgba(255,255,255,0.55)';
    ctx.fillText(attract ? 'attract mode — controls sweep on their own'
                         : 'manual mode — the panel is yours', cx, 66);
    ctx.textAlign = 'left';
}

// -------------------------------------------------------------------- imgui ---

setImGuiRender(function () {
    // Attract mode gently sweeps the shared parameters so the scene evolves
    // without input; user-touched values stay under user control.
    if (attract) {
        S.starSpeed = 0.3 + 0.9 * (0.5 + 0.5 * Math.sin(time * 0.31));
        S.spin = 0.15 + 0.7 * (0.5 + 0.5 * Math.sin(time * 0.21 + 1));
        S.hue = (0.5 + 0.35 * Math.sin(time * 0.13)) % 1;
        S.shapeCount = 3 + Math.round(4 * (0.5 + 0.5 * Math.sin(time * 0.17 + 2)));
        S.shapeSize = 30 + 30 * (0.5 + 0.5 * Math.sin(time * 0.23 + 3));
        S.shapeType = Math.floor(time * 0.15) % 3;
    }

    // Control panel.
    imgui.setNextWindowPos(16, 16, imgui.Cond.FirstUseEver);
    if (imgui.begin('Scene Controls')) {
        S.starCount = imgui.sliderFloat('Star count', S.starCount, 0, 200);
        S.starSpeed = imgui.sliderFloat('Star speed', S.starSpeed, 0, 2);
        S.spin = imgui.sliderFloat('Orbit spin', S.spin, 0, 1.5);
        S.hue = imgui.sliderFloat('Nebula hue', S.hue, 0, 1);
        imgui.separator();
        S.showNebula = imgui.checkbox('Nebula', S.showNebula);
        S.showGrid = imgui.checkbox('Grid', S.showGrid);
        S.shapeType = imgui.combo('Shape', S.shapeType, ['Circle', 'Square', 'Triangle']);
        S.shapeCount = imgui.sliderInt('Shape count', S.shapeCount, 1, 12);
        S.shapeSize = imgui.sliderFloat('Shape size', S.shapeSize, 10, 90);
        imgui.separator();
        S.bgColor = imgui.colorEdit3('Background', S.bgColor);
        S.shapeColor = imgui.colorEdit4('Shape colour', S.shapeColor);
        imgui.separator();
        attract = imgui.checkbox('Attract mode', attract);
        progress = (time * 0.1) % 1;
        imgui.progressBar(progress);
    }
    imgui.end();

    // Status plate.
    imgui.setNextWindowPos(16, 16 + 430, imgui.Cond.FirstUseEver);
    if (imgui.begin('##status', imgui.WindowFlags.NoTitleBar |
            imgui.WindowFlags.AlwaysAutoResize | imgui.WindowFlags.NoBackground)) {
        imgui.textColored([0.6, 0.9, 1, 0.8],
            'stars ' + Math.round(S.starCount) + ' · shapes ' + S.shapeCount +
            ' · spin ' + S.spin.toFixed(2));
        imgui.textColored([1, 0.85, 0.4, 0.7], 'R reset · A toggle attract mode');
    }
    imgui.end();
});

// ------------------------------------------------------------------ frame ---

function draw() {
    const now = performance.now() / 1000;
    let dt = now - lastMs;
    lastMs = now;
    if (dt < 0) dt = 0;
    if (dt > 0.05) dt = 0.05;
    time += dt;

    drawScene(canvas.width, canvas.height);
    requestAnimationFrame(draw);
}

canvas.addEventListener('keydown', (e) => {
    const k = (e.key || '').toLowerCase();
    if (k === 'r') {
        S = Object.assign({}, DEFAULTS);
    } else if (k === 'a') {
        attract = !attract;
    }
});

// ------------------------------------------------------------------ start ---

console.log('imgui_panel_demo — ImGui control panel driving a canvas scene');
requestAnimationFrame(draw);