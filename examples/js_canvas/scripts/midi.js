// Tidal • Web MIDI visual instrument. Play notes, bend pitch and turn CC 1.
// With no controller, use A S D F G H J K. Space restores the drifting chord.
window.width = 1080;
window.height = 680;
const keys = 'asdfghjk';
const scale = [60, 62, 64, 65, 67, 69, 71, 72];
const colors = ['#52dfff', '#52f5bf', '#c4f784', '#ffe393', '#ff9774', '#ff668b', '#d395ff', '#908aff'];
const voices = new Map();
let demo = true, bend = 0, mod = 0.32, last = 0;
let source = 'Keyboard only';
let retryInputs = () => {};

function keyIndex(note) {
    return scale.reduce((best, n, i) => Math.abs(n - note) < Math.abs(scale[best] - note) ? i : best, 0);
}

function chord() {
    voices.clear();
    demo = true;
    for (const note of [60, 64, 67, 71]) {
        voices.set(note, {note, level: 0.85, target: 0.85});
    }
}
chord();

function receive({data: [status, a, b]}) {
    const kind = status & 0xf0;
    if (kind === 0x90 && b) {
        if (demo) voices.clear();
        demo = false;
        voices.set(a, {note: a, level: b / 127, target: b / 127});
    } else if (kind === 0x80 || kind === 0x90) {
        if (!demo && voices.has(a)) voices.get(a).target = 0;
    } else if (kind === 0xb0 && a === 1) mod = b / 127;
    else if (kind === 0xe0) bend = ((b << 7) + a - 8192) / 8192;
    else if (kind === 0xb0 && (a === 120 || a === 123)) voices.clear();
}

if (navigator.requestMIDIAccess) {
    navigator.requestMIDIAccess().then(access => {
        function showInputs() {
            const inputs = [...access.inputs.values()];
            const active = inputs.filter(p => p.connection === 'open').map(p => p.name);
            source = active.join('  /  ') || 'Keyboard only';
            const failed = inputs.find(p => p.connection !== 'open');
            if (failed) source += '     /     ' + failed.name + ' unavailable (R to retry)';
        }
        retryInputs = () => {
            for (const input of access.inputs.values())
                if (input.connection !== 'open') input.onmidimessage = receive;
            showInputs();
        };
        access.onstatechange = e => {
            if (e.port.type !== 'input') return;
            if (e.port.state === 'disconnected') chord();
            else if (!e.port.onmidimessage) e.port.onmidimessage = receive;
            showInputs();
        };
        retryInputs();
    }).catch(e => console.warn(e.message));
}

function keyboard(e, down) {
    if (down && !e.repeat && e.key.toLowerCase() === 'r') retryInputs();
    if (e.key === ' ' && down) chord();
    const i = keys.indexOf(e.key.toLowerCase());
    if (i >= 0 && !e.repeat) receive({data: [down ? 0x90 : 0x80, scale[i], 110]});
}
canvas.addEventListener('keydown', e => keyboard(e, true));
canvas.addEventListener('keyup', e => keyboard(e, false));
window.addEventListener('blur', chord);

function ribbon(note, power, t) {
    const pitch = (note - 66) / 12;
    const phase = note * 1.83 + t * (0.56 + note * 0.005);
    const color = colors[keyIndex(note)];
    ctx.strokeStyle = color;
    const layers = 34;
    for (let j = 0; j < layers; ++j) {
        const f = j / (layers - 1) - 0.5;
        ctx.lineWidth = j === 0 || j === layers - 1 ? 1.6 : 0.85;
        ctx.globalAlpha = power * (j === 0 || j === layers - 1 ? 0.94 : 0.25 + 0.2 * Math.cos(f * 6));
        ctx.beginPath();
        for (let i = 0; i <= 144; ++i) {
            const x = i / 144;
            const envelope = Math.sin(Math.PI * x);
            const theta = x * (7.5 + mod * 5 + pitch) + phase;
            const wave = 99 * Math.sin(theta + f * 1.4) + 35 * Math.cos(2 * theta - t * 1.3);
            const twist = (46 + mod * 70) * f * Math.sin(x * 13 + phase * 0.5);
            const y = 316 - 118 * Math.tanh(pitch) + envelope * (wave + twist - bend * 70);
            if (i === 0) ctx.moveTo(0, y);
            else ctx.lineTo(x * 1080, y);
        }
        ctx.stroke();
    }
    ctx.globalAlpha = 1;
}

function text(s, x, y, size, color, align = 'left') {
    ctx.fillStyle = color;
    ctx.font = size + 'px sans-serif';
    ctx.textAlign = align;
    ctx.fillText(s, x, y);
}

function frame(ms) {
    const t = ms / 1000, dt = Math.min(0.1, t - last);
    last = t;
    ctx.save();
    ctx.scale(canvas.width / 1080, canvas.height / 680);
    ctx.fillStyle = '#090b16';
    ctx.fillRect(0, 0, 1080, 680);
    for (const [note, v] of voices) {
        v.level += (v.target - v.level) * (1 - Math.exp(-dt * 4));
        if (v.level < 0.005) { voices.delete(note); continue; }
        ribbon(note, v.level, t);
    }
    if (!voices.size) text('Play a note', 540, 323, 28, '#a7afc9', 'center');
    text('T I D A L', 48, 62, 28, '#f2f5ff');
    text(source, 1032, 60, 17, '#bec6dc', 'right');
    text(demo ? 'Preview chord' : 'Live', 48, 554, 17, '#bec6dc');
    text('Mod  ' + Math.round(mod * 100) + '%     /     Bend  ' + Math.round(bend * 100) + '%', 1032, 554, 17, '#bec6dc', 'right');
    for (let i = 0; i < keys.length; ++i) {
        const x = 48 + i * 124;
        const active = voices.get(scale[i])?.level || 0;
        ctx.fillStyle = '#161a2b';
        ctx.fillRect(x, 574, 116, 55);
        ctx.fillStyle = colors[i];
        ctx.globalAlpha = active * 0.22;
        ctx.fillRect(x, 574, 116, 55);
        ctx.globalAlpha = 1;
        ctx.fillRect(x, 574, 116, 2 + 3 * active);
        text(keys[i].toUpperCase(), x + 17, 610, 18, '#f2f5ff');
        text('CDEFGABC'[i] + (i === 7 ? '5' : '4'), x + 98, 610, 15, colors[i], 'right');
    }
    ctx.restore();
    requestAnimationFrame(frame);
}
requestAnimationFrame(frame);
