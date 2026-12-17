// Game controllers with the browser's Gamepad API (navigator.getGamepads()).
// The same code runs in a web page; the parts marked "MGFX" are extensions.
//
// Each controller steers a ship with its left stick, and boosts with the right
// trigger. A / Cross fires (and rumbles), B / Circle changes the light bar colour.
// No controller? Press V for a virtual one that drifts about on its own.

const ships = new Map();          // gamepad index -> ship
const previous = new Map();       // gamepad index -> pressed flags of the last frame
const log = [];
const colours = ['#4fa3ff', '#ff5a5a', '#38d97a', '#f05af0', '#ffb400', '#00dcdc'];
/** @type {[number, number, number][]} */
const LED = [[40, 120, 255], [255, 60, 60], [40, 220, 90], [240, 60, 240], [255, 180, 0], [0, 220, 220]];
let virtualPad = null;
let lastTime = 0;

function note(text) {
    log.push({ text, time: performance.now() });
    if (log.length > 6) log.shift();
}

window.addEventListener('gamepadconnected', (e) => {
    const pad = e.gamepad;
    note(`connected: ${pad.id} (index ${pad.index})`);
    const ship = { x: 200 + pad.index * 120, y: 300, angle: -Math.PI / 2, vx: 0, vy: 0, colour: pad.index % colours.length, shots: [] };
    ships.set(pad.index, ship);
    if (pad.setLED) pad.setLED(...LED[ship.colour]);   // MGFX
});

window.addEventListener('gamepaddisconnected', (e) => {
    note(`disconnected: ${e.gamepad ? e.gamepad.id : 'gamepad'} (index ${e.gamepadIndex})`);
    ships.delete(e.gamepadIndex);
    previous.delete(e.gamepadIndex);
});

// MGFX: per-button events, besides polling
window.addEventListener('gamepadbuttondown', (e) => note(`button ${e.button} (${e.name}) down on ${e.gamepadIndex}`));

canvas.addEventListener('keydown', (e) => {
    if (e.key === 'v' && !virtualPad && navigator.attachVirtualGamepad) {   // MGFX
        virtualPad = navigator.attachVirtualGamepad('Virtual Gamepad', 'ps5');
        if (!virtualPad) note('controller support has not started yet');
    }
});

function deadZone(x, y, dz = 0.15) {
    const m = Math.hypot(x, y);
    if (m < dz) return [0, 0];
    const s = Math.min(1, (m - dz) / (1 - dz)) / m;
    return [x * s, y * s];
}

function update(dt, w, h) {
    if (virtualPad) {
        const t = performance.now() / 1000;
        virtualPad.setAxis('leftx', Math.cos(t * 0.8));
        virtualPad.setAxis('lefty', Math.sin(t * 1.1) * 0.6);
        virtualPad.setAxis('righttrigger', t % 4 < 1 ? 1 : 0);
        virtualPad.setButton('a', Math.floor(t * 3) % 4 === 0);
    }

    for (const pad of navigator.getGamepads()) {
        if (!pad) continue;
        const ship = ships.get(pad.index);
        if (!ship) continue;

        const pressed = pad.buttons.map(b => b.pressed);
        const was = previous.get(pad.index) || [];
        const justPressed = (i) => pressed[i] && !was[i];
        previous.set(pad.index, pressed);

        const [sx, sy] = deadZone(pad.axes[0], pad.axes[1]);
        const boost = 1 + pad.buttons[7].value * 2;          // right trigger (analog)
        if (sx || sy) ship.angle = Math.atan2(sy, sx);
        ship.vx += sx * 600 * boost * dt;
        ship.vy += sy * 600 * boost * dt;
        ship.vx *= Math.pow(0.1, dt);
        ship.vy *= Math.pow(0.1, dt);
        ship.x = (ship.x + ship.vx * dt + w) % w;
        ship.y = (ship.y + ship.vy * dt + h) % h;

        if (justPressed(0)) {                                   // A / Cross
            ship.shots.push({ x: ship.x, y: ship.y, vx: Math.cos(ship.angle) * 700, vy: Math.sin(ship.angle) * 700, life: 1 });
            if (pad.vibrationActuator) {
                pad.vibrationActuator.playEffect('dual-rumble', { duration: 80, strongMagnitude: 0.3, weakMagnitude: 0.8 });
            }
        }
        if (justPressed(1) && pad.setLED) {                     // B / Circle (MGFX: light bar)
            ship.colour = (ship.colour + 1) % colours.length;
            pad.setLED(...LED[ship.colour]);
        }
        for (const s of ship.shots) {
            s.x += s.vx * dt; s.y += s.vy * dt; s.life -= dt;
        }
        ship.shots = ship.shots.filter(s => s.life > 0);
    }
}

function drawPadState(pad, x, y) {
    ctx.fillStyle = colours[ships.get(pad.index)?.colour ?? 0];
    ctx.font = 'bold 13px sans-serif';
    ctx.fillText(`${pad.index}: ${pad.name ?? pad.id}`, x, y);
    ctx.font = '11px monospace';
    ctx.fillStyle = '#9aa0ad';
    const axes = pad.axes.map(a => a.toFixed(2).padStart(5)).join(' ');
    ctx.fillText(`axes ${axes}`, x, y + 16);
    // Buttons in the standard order, analog ones as bars
    for (let i = 0; i < pad.buttons.length; i++) {
        const b = pad.buttons[i];
        const bx = x + i * 16, by = y + 26;
        ctx.fillStyle = '#2a2e38';
        ctx.fillRect(bx, by, 13, 13);
        ctx.fillStyle = '#4fa3ff';
        ctx.fillRect(bx, by + 13 * (1 - b.value), 13, 13 * b.value);
    }
    if (pad.battery && pad.battery.level !== null) {      // MGFX
        ctx.fillStyle = '#9aa0ad';
        ctx.fillText(`battery ${Math.round(pad.battery.level * 100)}% (${pad.battery.state})`, x, y + 52);
    }
}

function frame(time) {
    const w = canvas.width, h = canvas.height;
    const dt = Math.min(0.05, lastTime ? (time - lastTime) / 1000 : 0);
    lastTime = time;
    update(dt, w, h);

    ctx.fillStyle = '#101218';
    ctx.fillRect(0, 0, w, h);

    for (const ship of ships.values()) {
        ctx.save();
        ctx.translate(ship.x, ship.y);
        ctx.rotate(ship.angle);
        ctx.fillStyle = colours[ship.colour];
        ctx.beginPath();
        ctx.moveTo(18, 0);
        ctx.lineTo(-12, -11);
        ctx.lineTo(-6, 0);
        ctx.lineTo(-12, 11);
        ctx.closePath();
        ctx.fill();
        ctx.restore();
        ctx.fillStyle = '#ffe08a';
        for (const s of ship.shots) {
            ctx.globalAlpha = s.life;
            ctx.fillRect(s.x - 2, s.y - 2, 4, 4);
        }
        ctx.globalAlpha = 1;
    }

    const pads = navigator.getGamepads().filter(p => p);
    ctx.textBaseline = 'top';
    ctx.textAlign = 'left';
    if (pads.length === 0) {
        ctx.fillStyle = '#c0c4ce';
        ctx.font = '16px sans-serif';
        ctx.textAlign = 'center';
        ctx.fillText('Connect a controller and press a button (or press V for a virtual one)', w / 2, h / 2);
        ctx.textAlign = 'left';
    }
    pads.forEach((pad, i) => drawPadState(pad, 16, 16 + i * 72));

    ctx.font = '12px monospace';
    log.forEach((line, i) => {
        ctx.fillStyle = '#6c7180';
        ctx.fillText(line.text, 16, h - 16 - (log.length - i) * 16);
    });

    requestAnimationFrame(frame);
}

requestAnimationFrame(frame);
