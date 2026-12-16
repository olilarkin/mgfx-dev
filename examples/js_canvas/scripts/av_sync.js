// Run in js_canvas_demo with MGFX_ENABLE_LABSOUND=ON.
// Positive values delay the picture relative to the audio render clock.
const visualDelayMs = 0;
const step = 0.5;
const notes = [60, 67, 72, 64, 60, 64, 67, 74];
const pads = [0, 2, 3, 1, 0, 1, 2, 3];
const colors = ['#ff795c', '#ffc561', '#76eaca', '#a8a0ff'];

// Place every onset at an exact sample index in one looping buffer.
function synthesize(rate) {
    const samples = new Float32Array(rate * step * notes.length);
    notes.forEach((note, i) => {
        const hz = 440 * 2 ** ((note - 69) / 12);
        for (let j = 0; j < rate * step; j++) {
            const t = j / rate;
            const a = 2 * Math.PI * hz * t;
            const env = Math.min(1, t * 1000) * Math.exp(-14 * t);
            samples[i * step * rate + j] = env * (0.32 * Math.sin(a)
                + 0.1 * Math.sin(2.01 * a) + 0.07 * Math.sin(4 * a) * Math.exp(-60 * t));
        }
    });
    return samples;
}

function paint(g, w, h, seconds) {
    const beat = seconds / step;
    const index = Math.floor(beat) % notes.length;
    const phase = beat - Math.floor(beat);
    const from = pads[index], to = pads[(index + 1) % pads.length];
    const x = i => 150 + 220 * i;
    const pulse = Math.exp(-phase * 9);
    const ink = '#f6f5ea';
    g.fillStyle = '#10141b';
    g.fillRect(0, 0, w, h);
    g.save();
    const scale = Math.min(w / 960, h / 540);
    g.translate((w - 960 * scale) / 2, (h - 540 * scale) / 2);
    g.scale(scale, scale);
    function label(str, px, py, size, color) {
        g.fillStyle = color;
        g.font = size + 'px sans-serif';
        g.fillText(str, px, py);
    }
    label('Sound / Motion', 60, 67, 32, ink);
    label('120 BPM', 817, 65, 19, ink);
    g.fillStyle = '#303844';
    g.fillRect(60, 94, 840, 1);
    for (let i = 0; i < 4; i++) {
        const hit = from === i ? pulse : 0;
        g.globalAlpha = 0.38 + 0.62 * hit;
        g.fillStyle = colors[i];
        g.fillRect(x(i) - 90, 370, 180, 8 + hit * 12);
        g.globalAlpha = 1;
        if (hit > 0.01) {
            g.globalAlpha = hit;
            g.beginPath();
            g.arc(x(i), 370, 30 + phase * 175, Math.PI, 2 * Math.PI);
            g.strokeStyle = colors[i];
            g.lineWidth = 3;
            g.stroke();
            g.globalAlpha = 1;
        }
    }
    // Evaluate the trajectory from absolute time, even after skipped frames.
    for (let i = 18; i >= 0; i--) {
        const u = phase - i * 0.012;
        if (u < 0) continue;
        g.globalAlpha = i ? 0.32 * (1 - i / 19) : 1;
        g.fillStyle = i ? colors[from] : ink;
        g.beginPath();
        g.arc(x(from) + (x(to) - x(from)) * u, 348 - 760 * u * (1 - u),
              22 - i, 0, 2 * Math.PI);
        g.fill();
    }
    g.globalAlpha = 1;
    for (let i = 0; i < pads.length; i++) {
        const left = 60 + i * 106;
        g.fillStyle = index === i ? colors[pads[i]] : '#222a35';
        g.fillRect(left, 443, 98, 50);
        label(String(i + 1), left + 43, 475, 19, index === i ? '#10141b' : '#a9b5c5');
    }
    g.restore();
}

function play(g) {
    const audio = new AudioContext({sampleRate: 48000});
    const data = synthesize(audio.sampleRate);
    const buffer = audio.createBuffer(1, data.length, audio.sampleRate);
    buffer.getChannelData(0).set(data);
    const source = audio.createBufferSource();
    source.buffer = buffer;
    source.loop = true;
    source.connect(audio.destination);
    const start = audio.currentTime + 0.1;
    source.start(start);
    audio.resume();
    function frame() {
        const time = audio.currentTime - start - visualDelayMs / 1000;
        if (time >= 0) paint(g, canvas.width, canvas.height, time);
        requestAnimationFrame(frame);
    }
    frame();
}

play(ctx);
