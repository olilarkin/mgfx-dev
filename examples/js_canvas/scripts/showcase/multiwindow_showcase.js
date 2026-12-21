// Multi-Window Showcase — the main window renders a live status dashboard
// while two secondary windows (created with mgfx.createWindow) run their own
// render callbacks on their own schedules. The secondary windows start hidden
// and pop in on a timer so the demo animates with no input; each one draws
// completely different content (bouncing plasma ball / scrolling starfield).
//
// Controls (optional):
//   1 / 2   show or hide secondary window 1 / 2
//   W       destroy and re-create both secondary windows
//   R       reset the dashboard demo state
//
// Note: keyboard events only arrive while THIS window has focus; clicking it
// once is enough. Mouse-driven state works regardless.

// ------------------------------------------------------------- secondary ---

const palette = ['#FF6B6B', '#4ECDC4', '#45B7D1', '#FFEAA7', '#DDA0DD', '#96CEB4'];

function createSecondaryWindows() {
    // Window 1: bouncing ball with a fading trail.
    const w1 = mgfx.createWindow({
        title: 'Showcase — Plasma Ball', width: 360, height: 260,
        centered: true, hidden: true,
    });
    let t1 = 0;
    w1.setRenderCallback(() => {
        t1 += 0.016;
        const ww = w1.width;
        const wh = w1.height;
        ctx.fillStyle = w1.hasFocus ? '#141428' : '#1c1c34';
        ctx.fillRect(0, 0, ww, wh);
        const bx = ww * 0.5 + Math.cos(t1 * 1.4) * ww * 0.32;
        const by = wh * 0.55 + Math.sin(t1 * 2.1) * wh * 0.3;
        for (let i = 8; i >= 0; i--) {
            const tt = t1 - i * 0.05;
            const x = ww * 0.5 + Math.cos(tt * 1.4) * ww * 0.32;
            const y = wh * 0.55 + Math.sin(tt * 2.1) * wh * 0.3;
            ctx.globalAlpha = 0.12 + 0.08 * (8 - i);
            ctx.fillStyle = palette[i % palette.length];
            ctx.beginPath();
            ctx.arc(x, y, 16 - i, 0, Math.PI * 2);
            ctx.fill();
        }
        ctx.globalAlpha = 1;
        ctx.fillStyle = '#ffffff';
        ctx.font = 'bold 13px sans-serif';
        ctx.fillText('PLASMA BALL' + (w1.hasFocus ? '  (focused)' : ''), 12, 22);
    });

    // Window 2: scrolling starfield warp.
    const w2 = mgfx.createWindow({
        title: 'Showcase — Starfield', width: 360, height: 260,
        centered: true, hidden: true,
    });
    const stars = [];
    for (let i = 0; i < 90; i++) {
        stars.push({
            x: (Math.random() - 0.5) * 2,
            y: (Math.random() - 0.5) * 2,
            z: Math.random() * 0.9 + 0.1,
        });
    }
    let t2 = 0;
    w2.setRenderCallback(() => {
        t2 += 0.016;
        const ww = w2.width;
        const wh = w2.height;
        ctx.fillStyle = '#05050f';
        ctx.fillRect(0, 0, ww, wh);
        ctx.fillStyle = '#ffffff';
        for (const s of stars) {
            s.z -= 0.012;
            if (s.z <= 0.02) {
                s.z = 1;
                s.x = (Math.random() - 0.5) * 2;
                s.y = (Math.random() - 0.5) * 2;
            }
            const px = ww * 0.5 + (s.x / s.z) * ww * 0.5;
            const py = wh * 0.5 + (s.y / s.z) * wh * 0.5;
            if (px < 0 || px > ww || py < 0 || py > wh) continue;
            const size = Math.max(0.5, (1 - s.z) * 3);
            ctx.globalAlpha = 1 - s.z;
            ctx.fillRect(px, py, size, size);
        }
        ctx.globalAlpha = 1;
        ctx.fillStyle = '#7de3ff';
        ctx.font = 'bold 13px sans-serif';
        ctx.fillText('STARFIELD WARP', 12, 22);
    });

    return [w1, w2];
}

let seconds = createSecondaryWindows();
let showAt = [0.02, 0.06];     // autopilot reveal times (seconds since load)
let revealed = [false, false];
let demoTime = 0;
let pulses = [];               // dashboard click pulses

function windowState(win) {
    if (!win || !win.isValid) return 'destroyed';
    const s = [];
    if (win.isVisible) s.push('visible'); else s.push('hidden');
    if (win.isMinimized) s.push('minimized');
    if (win.isMaximized) s.push('maximized');
    if (win.isFullscreen) s.push('fullscreen');
    if (win.hasFocus) s.push('FOCUSED');
    return s.join(', ');
}

// ----------------------------------------------------------------- scene ---

function drawDashboard(w, h) {
    const g = ctx.createLinearGradient(0, 0, 0, h);
    g.addColorStop(0, '#101024');
    g.addColorStop(1, '#1a1030');
    ctx.fillStyle = g;
    ctx.fillRect(0, 0, w, h);

    ctx.fillStyle = '#ffffff';
    ctx.font = 'bold 26px sans-serif';
    ctx.fillText('Multi-Window Showcase', 24, 46);
    ctx.font = '14px sans-serif';
    ctx.fillStyle = '#9aa0c0';
    ctx.fillText('Main window dashboard · secondary windows run their own render callbacks', 24, 70);
    ctx.fillText('Windows open: ' + mgfx.getWindowCount() + '   ·   demo time ' +
        demoTime.toFixed(1) + 's', 24, 92);

    // Per-window status cards.
    for (let i = 0; i < seconds.length; i++) {
        const win = seconds[i];
        const cx = 24 + i * (w * 0.5 - 20);
        const cw = w * 0.5 - 48;
        const cy = 120;
        ctx.fillStyle = 'rgba(255,255,255,0.05)';
        ctx.fillRect(cx, cy, cw, 120);
        ctx.strokeStyle = revealed[i] ? 'rgba(78,205,196,0.7)' : 'rgba(255,255,255,0.15)';
        ctx.lineWidth = 1.5;
        ctx.strokeRect(cx + 0.5, cy + 0.5, cw, 120);

        ctx.fillStyle = '#e8e8f0';
        ctx.font = 'bold 16px sans-serif';
        ctx.fillText('Window ' + (i + 1) + ' — ' + (i === 0 ? 'Plasma Ball' : 'Starfield'), cx + 14, cy + 28);
        ctx.font = '13px monospace';
        ctx.fillStyle = '#8fd8cf';
        ctx.fillText('state: ' + windowState(win), cx + 14, cy + 52);
        ctx.fillStyle = '#7780a8';
        if (win && win.isValid) {
            ctx.fillText(win.width + ' x ' + win.height + ' px', cx + 14, cy + 72);
        } else {
            ctx.fillText('(press W to re-create)', cx + 14, cy + 72);
        }
        // Animated activity bar so the card is never static.
        const bar = 0.5 + 0.5 * Math.sin(demoTime * 2 + i * 2);
        ctx.fillStyle = 'rgba(255,255,255,0.1)';
        ctx.fillRect(cx + 14, cy + 88, cw - 28, 8);
        ctx.fillStyle = palette[i];
        ctx.fillRect(cx + 14, cy + 88, (cw - 28) * (revealed[i] ? bar : 0.05), 8);
    }

    // Click pulses.
    for (let i = pulses.length - 1; i >= 0; i--) {
        const p = pulses[i];
        p.r += 3;
        p.a -= 0.04;
        if (p.a <= 0) { pulses.splice(i, 1); continue; }
        ctx.strokeStyle = 'rgba(255,210,60,' + p.a.toFixed(2) + ')';
        ctx.lineWidth = 2;
        ctx.beginPath();
        ctx.arc(p.x, p.y, p.r, 0, Math.PI * 2);
        ctx.stroke();
    }

    // Hint footer.
    ctx.font = '13px sans-serif';
    ctx.fillStyle = '#666e94';
    ctx.fillText('1 / 2 toggle windows · W re-create · R reset · click anywhere for pulses', 24, h - 20);
    ctx.fillText('Keys need focus on this window — click it once.', 24, h - 42);
}

// ------------------------------------------------------------------ frame ---

let lastMs = performance.now() / 1000;

function draw() {
    const now = performance.now() / 1000;
    let dt = now - lastMs;
    lastMs = now;
    if (dt < 0) dt = 0;
    if (dt > 0.05) dt = 0.05;
    demoTime += dt;

    // Autopilot: reveal each secondary window once, then keep it up.
    for (let i = 0; i < seconds.length; i++) {
        if (!revealed[i] && demoTime >= showAt[i]) {
            revealed[i] = true;
            const win = seconds[i];
            if (win && win.isValid) win.show();
        }
    }

    drawDashboard(canvas.width, canvas.height);
    requestAnimationFrame(draw);
}

// ----------------------------------------------------------------- events ---

canvas.addEventListener('keydown', (e) => {
    const k = (e.key || '').toLowerCase();
    if (k === '1' || k === '2') {
        const win = seconds[k.charCodeAt(0) - '1'.charCodeAt(0)];
        if (win && win.isValid) {
            if (win.isVisible) win.hide(); else win.show();
            revealed[k.charCodeAt(0) - '1'.charCodeAt(0)] = win.isVisible;
        }
    } else if (k === 'w') {
        for (const win of seconds) {
            if (win && win.isValid) win.destroy();
        }
        seconds = createSecondaryWindows();
        revealed = [false, false];
        demoTime = 0;
    } else if (k === 'r') {
        demoTime = 0;
        revealed = [false, false];
        pulses = [];
    }
    console.log('key:', JSON.stringify(e.key), '-> windows', mgfx.getWindowCount());
});

canvas.addEventListener('mousedown', (e) => {
    pulses.push({ x: e.clientX, y: e.clientY, r: 4, a: 0.9 });
});

// ------------------------------------------------------------------ start ---

console.log('multiwindow_showcase — Multi-Window Showcase');
requestAnimationFrame(draw);