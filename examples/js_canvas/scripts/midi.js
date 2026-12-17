// Tidal • Web MIDI visual instrument. Play notes, bend pitch and turn CC 1.
// With no controller, use A S D F G H J K. Space restores the drifting chord.
// L toggles Ableton Link, +/- adjust tempo. Y toggles start/stop sync, P toggles play.
// T toggles flashing lights. Off at startup and on focus loss.
window.width = 1080;
window.height = 680;
const keys = 'asdfghjk';
const scale = [60, 62, 64, 65, 67, 69, 71, 72];
const colors = ['#52dfff', '#52f5bf', '#c4f784', '#ffe393', '#ff9774', '#ff668b', '#d395ff', '#908aff'];
const voices = new Map();
const timeline = mgfx.clock;
let demo = true, bend = 0, mod = 0.32, last = 0;
let source = 'Keyboard only';
let retryInputs = () => {};
let strobe = false, hitTime = -Infinity, accent = false, hitIndex = 0;

// Use the shared phase to locate the beat even when a frame arrives late.
// At high tempos skip beats. The extra time guard covers tempo and phase jumps.
function strobeLevel(clock) {
    if (!strobe || (clock.startStopSync && !clock.playing)) return 0;
    const stride = clock.bpm <= 150 ? 1 : clock.bpm <= 300 ? 2 : clock.bpm <= 600 ? 4 : 8;
    const position = stride <= 4 ? clock.phase : clock.beat;
    const elapsed = ((position % stride + stride) % stride) * 60000 / clock.bpm;
    if (elapsed < 80 && clock.timeMs - hitTime >= 380) {
        hitTime = clock.timeMs;
        accent = clock.phase < 1;
        hitIndex = Math.floor(clock.phase);
    }
    const age = clock.timeMs - hitTime;
    return age < 0 || age > 200 ? 0 : Math.exp(-Math.max(0, age - 26) / 43);
}

function burst(level) {
    const fade = 1 - level;
    ctx.save();
    ctx.translate(540, 316 - bend * 70);
    ctx.scale(1, 0.39);
    const halo = ctx.createRadialGradient(0, 0, 0, 0, 0, 520);
    halo.addColorStop(0, '#f4ffff');
    halo.addColorStop(0.18, '#7ceaff');
    halo.addColorStop(0.57, 'rgba(58,99,255,0.28)');
    halo.addColorStop(1, 'rgba(40,54,170,0)');
    ctx.globalAlpha = level * (accent ? 0.92 : 0.65);
    ctx.fillStyle = halo;
    ctx.fillRect(-520, -520, 1040, 1040);
    ctx.rotate(hitIndex * 0.27);
    for (let i = 0; i < 64; ++i) {
        ctx.rotate(Math.PI / 32);
        const distance = 55 + 135 * fade + 36 * Math.sin(i * 83);
        const length = (accent ? 345 : 240) + 108 * Math.sin(i * 17);
        ctx.globalAlpha = level * (i % 4 === 0 ? 1 : 0.42);
        ctx.fillStyle = i % 4 === 0 ? '#ffffff' : '#93eaff';
        ctx.beginPath();
        ctx.moveTo(distance, -2);
        ctx.lineTo(distance + length, 0);
        ctx.lineTo(distance, 2);
        ctx.fill();
    }
    ctx.restore();
    ctx.save();
    ctx.globalAlpha = level;
    ctx.fillStyle = '#ffffff';
    const span = accent ? 460 : 300;
    ctx.fillRect(540 - span, 315 - bend * 70, 2 * span, accent ? 4 : 2);
    ctx.restore();
}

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

/** @param {{data: number[] | Uint8Array}} event */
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
    if (down && !e.repeat && !e.ctrlKey && !e.metaKey && !e.altKey) {
        const state = timeline.capture();
        switch (e.key.toLowerCase()) {
            case 't': strobe = !strobe; break;
            case 'l': timeline.setLinkEnabled(!state.linkEnabled); break;
            case 'y': timeline.setStartStopSync(!state.startStopSync); break;
            case 'p': timeline.setPlaying(!state.playing); break;
            case '=': case '+': timeline.setTempo(Math.min(999, Math.round(state.bpm) + 1)); break;
            case '-': timeline.setTempo(Math.max(20, Math.round(state.bpm) - 1)); break;
        }
    }
    if (down && !e.repeat && e.key.toLowerCase() === 'r') retryInputs();
    if (e.key === ' ' && down) chord();
    const i = keys.indexOf(e.key.toLowerCase());
    if (i >= 0 && !e.repeat) receive({data: [down ? 0x90 : 0x80, scale[i], 110]});
}
canvas.addEventListener('keydown', e => keyboard(e, true));
canvas.addEventListener('keyup', e => keyboard(e, false));
window.addEventListener('blur', () => { strobe = false; chord(); });

function ribbon(note, power, cycle) {
    const pitch = (note - 66) / 12;
    // Both oscillations repeat at the quantum boundary on every peer.
    const phase = note * 1.83 + cycle;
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
            const wave = 99 * Math.sin(theta + f * 1.4) + 35 * Math.cos(2 * theta + cycle);
            const twist = (46 + mod * 70) * f * Math.sin(x * 13 - phase);
            const y = 316 - 118 * Math.tanh(pitch) + envelope * (wave + twist - bend * 70);
            if (i === 0) ctx.moveTo(0, y);
            else ctx.lineTo(x * 1080, y);
        }
        ctx.stroke();
    }
    ctx.globalAlpha = 1;
}

/** @param {MGFX.Align} [align] */
function text(s, x, y, size, color, align = 'left') {
    ctx.fillStyle = color;
    ctx.font = size + 'px sans-serif';
    ctx.textAlign = align;
    ctx.fillText(s, x, y);
}

function frame(ms) {
    const t = ms / 1000, dt = Math.min(0.1, t - last);
    last = t;
    const clock = timeline.capture(4);
    const cycle = 2 * Math.PI * clock.phase / clock.quantum;
    const pulse = Math.exp(-5 * (clock.phase % 1));
    const flash = strobeLevel(clock);
    const intensity = strobe ? 0.36 + 0.64 * flash
        : clock.playing ? 0.6 + 0.4 * pulse : clock.startStopSync ? 0.2 : 0.92;
    ctx.save();
    ctx.scale(canvas.width / 1080, canvas.height / 680);
    ctx.fillStyle = '#090b16';
    ctx.fillRect(0, 0, 1080, 680);
    for (const [note, v] of voices) {
        v.level += (v.target - v.level) * (1 - Math.exp(-dt * 4));
        if (v.level < 0.005) { voices.delete(note); continue; }
        ribbon(note, v.level * intensity, cycle);
    }
    if (flash) burst(flash);
    if (!voices.size && !strobe) text('Play a note', 540, 323, 28, '#a7afc9', 'center');
    text('T I D A L', 48, 62, 28, '#f2f5ff');
    text(source, 1032, 60, 17, '#bec6dc', 'right');
    const link = clock.linkEnabled ? 'Link on   /   ' + clock.peers + (clock.peers === 1 ? ' peer' : ' peers')
        : timeline.linkAvailable ? 'Link off  [L]' : 'Local';
    text(link, 48, 101, 16, clock.linkEnabled ? '#52f5bf' : '#bec6dc');
    const mode = !strobe ? 'off' : clock.startStopSync && !clock.playing ? 'waiting' : 'on';
    text('Strobe ' + mode + '  [T]', 540, 60, 16, strobe ? '#92f4ff' : '#bec6dc', 'center');
    for (let i = 0; i < 4; ++i) {
        ctx.fillStyle = i === Math.floor(clock.phase) ? '#52f5bf' : '#30384e';
        ctx.fillRect(478 + 32 * i, 91, 26, 6);
    }
    text(clock.bpm.toFixed(1) + ' BPM  [−/+]', 1032, 101, 16, '#bec6dc', 'right');
    const sync = timeline.linkAvailable ? '     Sync ' + (clock.startStopSync ? 'on' : 'off') + '  [Y]' : '';
    text((clock.playing ? 'Playing' : 'Stopped') + '  [P]' + sync, 540, 554, 16, '#bec6dc', 'center');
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
