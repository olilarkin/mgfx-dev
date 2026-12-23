// LED step sequencer: 16 steps, 10 tracks, synthesized sounds, blooming LEDs.
//
//   mgfx run led_sequencer.js --width 1100 --height 780
//
// Click or drag to paint steps, right-click a step to accent it, click a track name to
// mute it. Space: play/stop, Up/Down: tempo, R: random, C: clear, D: demo pattern,
// P: slider panel (tempo, swing, bloom, volume, linkLatency), L: Ableton Link on/off,
// Escape: quit.
//
// With Ableton Link (in builds that have it) and another app in the session, tempo is shared
// both ways and step 1 falls on the bar. Play/stop is shared too if the other app has
// "Start Stop Sync" on. If the sounds come late against Live, raise linkLatency.

const STEPS = 16;
const LOOKAHEAD = 0.12;     // seconds of audio scheduled ahead of the picture

const tempo = mgfx.param("tempo", { default: 118, min: 40, max: 240 });
const swing = mgfx.param("swing", { default: 0.12, min: 0, max: 0.5 });
const bloom = mgfx.param("bloom", { default: 1.4, min: 0, max: 3 });
const volume = mgfx.param("volume", { default: 0.7, min: 0, max: 1 });
const linkLatency = mgfx.param("linkLatency", { default: 20, min: 0, max: 200 });   // ms
mgfx.params.visible = false;

// ---------------------------------------------------------------- sounds
// Each voice is a function of time (seconds), rendered once into a buffer.
const TAU = Math.PI * 2;
const noise = () => Math.random() * 2 - 1;

function pluck(hz) {
    return (t) => Math.exp(-7 * t) * (0.5 * Math.sin(TAU * hz * t)
        + 0.3 * Math.sin(TAU * hz * 2.003 * t) * Math.exp(-9 * t)
        + 0.2 * Math.sin(TAU * hz * 3.99 * t) * Math.exp(-25 * t));
}
function bass(hz) {
    return (t) => {             // a saw whose upper harmonics die away first
        let v = 0;
        for (let n = 1; n <= 12; n++) v += Math.sin(TAU * hz * n * t) / n * Math.exp(-n * 2.2 * t);
        return v * 0.6 * Math.exp(-4 * t);
    };
}
function hat(decay) {
    let last = 0;
    return (t) => {             // differenced noise has little low end
        const n = noise(), v = (n - last) * 0.5;
        last = n;
        return v * Math.exp(-decay * t);
    };
}
function clap(t) {
    const burst = t < 0.03 ? Math.exp(-180 * (t % 0.01)) : Math.exp(-20 * (t - 0.03));
    return burst * (noise() * 0.55 + 0.25 * Math.sin(TAU * 190 * t));
}
function kick(t) {
    const phase = 48 * t + (150 / 32) * (1 - Math.exp(-32 * t));   // pitch falls from 198 to 48 Hz
    return Math.sin(TAU * phase) * Math.exp(-7 * t) + noise() * 0.2 * Math.exp(-300 * t);
}

const TRACKS = [
    { name: "E5",   hue: 318, voice: pluck(659.26), len: 0.7,  gain: 0.30, pan: 0.45,  echo: true },
    { name: "C5",   hue: 290, voice: pluck(523.25), len: 0.7,  gain: 0.32, pan: 0.2,   echo: true },
    { name: "A4",   hue: 262, voice: pluck(440),    len: 0.7,  gain: 0.34, pan: -0.2,  echo: true },
    { name: "G4",   hue: 232, voice: pluck(392),    len: 0.7,  gain: 0.34, pan: -0.45, echo: true },
    { name: "BS C", hue: 204, voice: bass(65.41),   len: 0.6,  gain: 0.55, pan: 0 },
    { name: "BS A", hue: 180, voice: bass(55),      len: 0.6,  gain: 0.55, pan: 0 },
    { name: "OPEN", hue: 140, voice: hat(9),        len: 0.4,  gain: 0.30, pan: 0.25 },
    { name: "HAT",  hue: 78,  voice: hat(55),       len: 0.12, gain: 0.35, pan: 0.15 },
    { name: "CLAP", hue: 36,  voice: clap,          len: 0.3,  gain: 0.60, pan: -0.1 },
    { name: "KICK", hue: 8,   voice: kick,          len: 0.6,  gain: 0.95, pan: 0 },
];
const ROWS = TRACKS.length, HAT = 7, OPEN = 6;

let ac = null, master = null, openHat = null;
const scheduled = new Map();        // sources that have not ended, and when they start

function initAudio() {
    if (typeof AudioContext === "undefined") return;      // built without Web Audio
    ac = new AudioContext();
    master = ac.createGain();
    const limiter = ac.createDynamicsCompressor();
    limiter.threshold.value = -10;
    limiter.ratio.value = 8;
    limiter.attack.value = 0.003;
    limiter.release.value = 0.12;
    master.connect(limiter).connect(ac.destination);
    for (const track of TRACKS) {
        const length = Math.floor(track.len * ac.sampleRate);
        const data = new Float32Array(length);
        for (let i = 0; i < length; i++) {
            const t = i / ac.sampleRate;
            const edges = Math.min(1, t * 1000, (track.len - t) * 100);   // no clicks
            data[i] = track.voice(t) * edges;
        }
        track.buffer = ac.createBuffer(1, length, ac.sampleRate);
        track.buffer.getChannelData(0).set(data);
        track.out = ac.createStereoPanner();
        track.out.pan.value = track.pan;
        track.out.connect(master);
    }
    ac.resume().catch(() => {});     // no audio device in `mgfx render`
}

function playBuffer(track, time, level) {
    const source = ac.createBufferSource(), gain = ac.createGain();
    source.buffer = track.buffer;
    gain.gain.value = track.gain * level;
    source.connect(gain).connect(track.out);
    source.onended = () => { scheduled.delete(source); source.disconnect(); gain.disconnect(); };
    source.start(time);
    scheduled.set(source, time);
    return source;
}

// Drop steps and echoes that have not started. What is already sounding rings out.
function cancelScheduled() {
    for (const [source, time] of scheduled) if (time > ac.currentTime) source.stop();
}

function trigger(row, time, velocity, stepLength) {
    const track = TRACKS[row];
    const source = playBuffer(track, time, velocity);
    if (track.echo) {
        playBuffer(track, time + stepLength * 3, velocity * 0.35);
        playBuffer(track, time + stepLength * 6, velocity * 0.14);
    }
    if (row === HAT && openHat && time < openHat.end) openHat.source.stop(time);  // choke
    if (row === OPEN) openHat = { source, end: time + track.len };
}

// ---------------------------------------------------------------- pattern
// "." off, "x" on, "X" accented
const DEMO = [
    "......x.......X.",
    "...x......x.....",
    "X.......x....x..",
    ".....x.....x....",
    "..........x..x..",
    "X..x..x.........",
    "..x...x...x...x.",
    "x.xxx.x.x.xxx.xx",
    "....X.......X..x",
    "X...X...X...X...",
];
let cells = [];             // cells[row][step]: 0 off, 1 on, 2 accented
const flash = TRACKS.map(() => new Float32Array(STEPS));   // 1 when a step fires, then decays
const muted = TRACKS.map(() => false);

function loadDemo() {
    cells = DEMO.map((line) => [...line].map((c) => ".xX".indexOf(c)));
}
function clearAll() {
    cells = TRACKS.map(() => new Array(STEPS).fill(0));
}
function randomize() {
    const density = [0.12, 0.14, 0.14, 0.14, 0.12, 0.2, 0.15, 0.6, 0, 0];
    cells = density.map((d, row) => Array.from({ length: STEPS }, (_, s) => {
        if (row === 9) return s % 4 === 0 ? 2 : Math.random() < 0.1 ? 1 : 0;
        if (row === 8) return s % 8 === 4 ? 2 : Math.random() < 0.07 ? 1 : 0;
        return Math.random() < d ? (Math.random() < 0.25 ? 2 : 1) : 0;
    }));
}
loadDemo();

// ---------------------------------------------------------------- transport
// Steps are scheduled ahead on the audio clock. The picture follows the same steps, and
// falls back to frame time when there is no audio. With Link peers, the steps come from
// the session's beat instead of from nextTime.
let playing = true, nextStep = 0, nextTime = -1, playhead = -1;
let pending = [];           // scheduled steps that the picture has not reached yet
let mode = "";              // "frames" (no audio), "audio" or "link"
let frames = 0;             // the first frames are slow, so the first step waits for them

const clock = mgfx.clock;
let linkOn = false, peers = 0;
let linkBpm = 0, sliderBpm = 0;         // last tempos seen on each side
let linkPlaying = false;                // last transport state seen in the session
let linkIndex = null;                   // next step, counted in 16ths of the session's beat
let waiting = false;                    // started, holding for the next bar
let audioOffset = 0, offsetSamples = 0; // audio clock minus Link clock, in seconds

function resetTransport() {
    cancelScheduled();
    nextStep = 0;
    nextTime = -1;
    playhead = -1;
    pending = [];
    linkIndex = null;
    waiting = false;
}

function setLink(on) {
    if (!clock.linkAvailable) return;
    if (on) clock.setTempo(tempo.value);            // used if this is the first app in the session
    clock.setStartStopSync(on);
    clock.setLinkEnabled(on);
    const state = clock.capture(STEPS / 4);
    linkOn = state.linkEnabled;
    linkBpm = state.bpm;
    sliderBpm = tempo.value;
    linkPlaying = state.playing;
    peers = 0;
    offsetSamples = 0;
}

function togglePlay() {
    playing = !playing;
    resetTransport();
    if (linkOn) {
        clock.setPlaying(playing);
        linkPlaying = playing;
        if (playing) waiting = true;
    }
}

// Exchange tempo and play/stop with the session. Returns its state at this moment.
function syncLink() {
    if (tempo.value !== sliderBpm) clock.setTempo(tempo.value);     // changed here
    const state = clock.capture(STEPS / 4);
    if (state.bpm !== linkBpm) {                                    // changed here or elsewhere
        linkBpm = state.bpm;
        tempo.value = Math.min(tempo.max, Math.max(tempo.min, state.bpm));
    }
    sliderBpm = tempo.value;
    peers = state.peers;
    if (state.playing !== linkPlaying) {
        linkPlaying = playing = state.playing;
        resetTransport();
        waiting = playing;
    }
    // currentTime moves in audio-block steps, so average the distance between the clocks
    const offset = ac.currentTime - state.timeMs / 1000;
    if (Math.abs(offset - audioOffset) > 0.05) offsetSamples = 0;
    offsetSamples++;
    audioOffset += (offset - audioOffset) * Math.max(0.01, 1 / offsetSamples);
    return state;
}

// time is when the step is seen; audioTime is when it starts on the audio clock
function scheduleStep(step, time, audioTime, stepLength) {
    const hits = [];
    for (let row = 0; row < ROWS; row++) {
        const cell = cells[row][step];
        if (!cell || muted[row]) continue;
        hits.push(row);
        if (mode !== "frames") trigger(row, audioTime, cell === 2 ? 1 : 0.6, stepLength);
    }
    pending.push({ step, time, hits });
}

function advanceFree(now) {
    const stepLength = 60 / tempo.value / 4;
    if (nextTime < 0) nextTime = now + 0.05;
    while (nextTime < now - stepLength) {           // after a stall, skip rather than rush
        nextTime += stepLength;
        nextStep = (nextStep + 1) % STEPS;
    }
    while (nextTime < now + LOOKAHEAD) {
        const time = Math.max(now, nextTime + (nextStep % 2 ? swing.value * stepLength : 0));
        scheduleStep(nextStep, time, time, stepLength);
        nextTime += stepLength;
        nextStep = (nextStep + 1) % STEPS;
    }
}

function advanceLink(state) {
    const now = state.timeMs / 1000, position = state.beat * 4, stepLength = 15 / state.bpm;
    const latency = linkLatency.value / 1000;
    const horizon = position + (LOOKAHEAD + latency) / stepLength;
    if (linkIndex !== null && (linkIndex < position - 1 || (!waiting && linkIndex > horizon + 2))) {
        linkIndex = null;                           // a stall, or the session's beat jumped
        cancelScheduled();
        pending = [];
    }
    if (linkIndex === null) {
        linkIndex = Math.ceil(position);
        if (waiting) {
            // First bar line that is after the moment play was pressed and not yet past
            const pressed = position + (state.transportTimeMs / 1000 - now) / stepLength;
            linkIndex = Math.ceil(Math.max(position, pressed) / STEPS) * STEPS;
        }
    }
    while (linkIndex < horizon) {
        const step = ((linkIndex % STEPS) + STEPS) % STEPS;
        const time = now + (linkIndex - position + (step % 2 ? swing.value : 0)) * stepLength;
        const audioTime = Math.max(ac.currentTime, time + audioOffset - latency);
        scheduleStep(step, time, audioTime, stepLength);
        waiting = false;
        linkIndex++;
    }
}

function advance(frameSeconds) {
    const running = ac !== null && ac.state === "running";
    const state = running && linkOn ? syncLink() : null;
    const nextMode = !running ? "frames" : state && state.peers > 0 ? "link" : "audio";
    if (nextMode !== mode) {
        mode = nextMode;
        resetTransport();
    }
    if (!playing || ++frames < 10) return;

    const now = mode === "link" ? state.timeMs / 1000 : running ? ac.currentTime : frameSeconds;
    if (mode === "link") advanceLink(state);
    else advanceFree(now);
    while (pending.length && pending[0].time <= now) {
        const { step, hits } = pending.shift();
        playhead = step;
        for (const row of hits) flash[row][step] = 1;
    }
}

// ---------------------------------------------------------------- layout and input
function layout() {
    const { width, height } = canvas;
    const pitch = Math.min((width - 40) / (STEPS + 1.7), (height - 30) / (ROWS + 2.2));
    const left = (width - pitch * (STEPS + 1.7)) / 2 + pitch * 1.5;
    const top = (height - pitch * (ROWS + 2.2)) / 2 + pitch * 1.3;
    return { pitch, left, top };
}
function hitTest(x, y) {
    const { pitch, left, top } = layout();
    const row = Math.floor((y - top) / pitch), step = Math.floor((x - left) / pitch);
    if (row < 0 || row >= ROWS || step >= STEPS || x < left - pitch * 1.5) return null;
    return { row, step: Math.max(step, -1) };       // step -1 is the track name
}

let paint = -1, lastX = 0, lastY = 0;               // paint: value being dragged, or -1
canvas.addEventListener("mousedown", (e) => {
    if (ac && ac.state !== "running") ac.resume().catch(() => {});
    const hit = hitTest(e.clientX, e.clientY);
    if (!hit) return;
    const { row, step } = hit;
    if (step < 0) {
        muted[row] = !muted[row];
    } else if (e.button === 2) {
        cells[row][step] = cells[row][step] === 2 ? 1 : 2;
    } else if (e.button === 0) {
        paint = cells[row][step] ? 0 : 1;
        cells[row][step] = paint;
        lastX = e.clientX;
        lastY = e.clientY;
    }
});
canvas.addEventListener("mousemove", (e) => {
    if (paint < 0) return;
    const dx = e.clientX - lastX, dy = e.clientY - lastY;
    const n = Math.max(1, Math.ceil(Math.hypot(dx, dy) / 8));   // a fast drag skips no cells
    for (let i = 1; i <= n; i++) {
        const hit = hitTest(lastX + dx * i / n, lastY + dy * i / n);
        if (!hit || hit.step < 0) continue;
        if (!paint || !cells[hit.row][hit.step]) cells[hit.row][hit.step] = paint;
    }
    lastX = e.clientX;
    lastY = e.clientY;
});
canvas.addEventListener("mouseup", () => { paint = -1; });
canvas.addEventListener("blur", () => { paint = -1; });

canvas.addEventListener("keydown", (e) => {
    switch (e.key) {
        case " ": togglePlay(); break;
        case "ArrowUp": tempo.value = Math.min(240, Math.round(tempo.value) + 1); break;
        case "ArrowDown": tempo.value = Math.max(40, Math.round(tempo.value) - 1); break;
        case "r": case "R": randomize(); break;
        case "c": case "C": clearAll(); break;
        case "d": case "D": loadDemo(); break;
        case "p": case "P": mgfx.params.visible = !mgfx.params.visible; break;
        case "l": case "L": setLink(!linkOn); break;
        case "Escape": window.close(); break;
    }
});

// ---------------------------------------------------------------- drawing
function drawLed(x, y, size, hue, cell, hot, isMuted, underPlayhead, downbeat) {
    const r = size * 0.16;
    ctx.fillStyle = downbeat ? "#171a22" : "#11141b";           // housing
    box(x, y, size, r);
    const inset = size * 0.09, s = size - inset * 2;
    const sat = isMuted ? 12 : 95;
    let light;
    if (cell) light = isMuted ? 20 : (cell === 2 ? 52 : 38) + hot * 24;
    else light = underPlayhead ? 17 : 8;
    ctx.fillStyle = `hsl(${hue}, ${cell ? sat : 35}%, ${light}%)`;
    box(x + inset, y + inset, s, r * 0.8);
    if (!cell || isMuted) return;
    // A brighter, whiter center, as if the diode sat behind a diffuser
    const cx = x + size / 2, cy = y + size / 2;
    const glow = ctx.createRadialGradient(cx, cy, 0, cx, cy, s * 0.6);
    const peak = (cell === 2 ? 0.6 : 0.3) + hot * 0.4;
    glow.addColorStop(0, `hsla(${hue}, 100%, ${78 + hot * 18}%, ${peak})`);
    glow.addColorStop(1, `hsla(${hue}, 100%, 60%, 0)`);
    ctx.fillStyle = glow;
    box(x + inset, y + inset, s, r * 0.8);
}
function box(x, y, size, radius) {
    ctx.beginPath();
    ctx.roundRect(x, y, size, size, radius);
    ctx.fill();
}

// The bloom: light added over the finished grid, so that it spills onto the neighbors.
// (The built-in "bloom" effect has a radius of a few pixels and barely sees blue or red.)
function drawGlow(cx, cy, size, hue, cell, hot) {
    const strength = Math.min(1, ((cell === 2 ? 0.26 : 0.16) + hot * 0.5) * bloom.value);
    const radius = size * (1.25 + hot * 1.1);
    const glow = ctx.createRadialGradient(cx, cy, 0, cx, cy, radius);
    for (let i = 0; i <= 6; i++) {
        const d = i / 6, falloff = (1 - d) * (1 - d) * (1 + d * 0.6);
        glow.addColorStop(d, `hsla(${hue}, 100%, 58%, ${(strength * falloff).toFixed(4)})`);
    }
    ctx.fillStyle = glow;
    ctx.fillRect(cx - radius, cy - radius, radius * 2, radius * 2);
}

let last = 0;
function draw(ms) {
    const dt = Math.min((ms - last) / 1000, 0.05);
    last = ms;
    advance(ms / 1000);
    if (master) master.gain.value = volume.value;

    ctx.fillStyle = "#07080c";
    ctx.fillRect(0, 0, canvas.width, canvas.height);

    const { pitch, left, top } = layout();
    const gap = pitch * 0.1, size = pitch - gap, decay = Math.exp(-dt * 7);
    for (let step = 0; step < STEPS; step++) {
        const x = left + step * pitch;
        ctx.fillStyle = step === playhead ? "#ffffff" : step % 4 === 0 ? "#3a4050" : "#1c202a";
        ctx.fillRect(x + size * 0.3, top - pitch * 0.3, size * 0.4, pitch * 0.08);
        for (let row = 0; row < ROWS; row++) {
            drawLed(x, top + row * pitch, size, TRACKS[row].hue, cells[row][step],
                flash[row][step], muted[row], step === playhead, step % 8 < 4);
        }
    }
    ctx.globalCompositeOperation = "lighter";
    for (let row = 0; row < ROWS; row++) {
        for (let step = 0; step < STEPS; step++) {
            if (cells[row][step] && !muted[row] && bloom.value > 0) {
                drawGlow(left + step * pitch + size / 2, top + row * pitch + size / 2, size,
                    TRACKS[row].hue, cells[row][step], flash[row][step]);
            }
            flash[row][step] *= decay;
        }
    }
    ctx.globalCompositeOperation = "source-over";
    requestAnimationFrame(draw);
}
requestAnimationFrame(draw);

// Text goes on the overlay, above the glow
setOverlayRender(() => {
    const { pitch, left, top } = layout();
    const small = Math.max(9, pitch * 0.22), x = left - pitch * 1.4;
    overlayCtx.font = `${small}px sans-serif`;
    for (let row = 0; row < ROWS; row++) {
        overlayCtx.fillStyle = muted[row] ? "#4a4f5c" : `hsl(${TRACKS[row].hue}, 70%, 70%)`;
        overlayCtx.fillText(muted[row] ? "muted" : TRACKS[row].name, x, top + (row + 0.53) * pitch);
    }
    overlayCtx.fillStyle = "#7d8494";
    overlayCtx.fillText("space play/stop    up/down tempo    R random    C clear    D demo    P sliders    L Link    right-click accent",
        left, top + (ROWS + 0.45) * pitch);
    overlayCtx.font = `${pitch * 0.36}px sans-serif`;
    overlayCtx.fillStyle = "#e6e9f0";
    const bpm = mode === "link" ? linkBpm : tempo.value;
    const status = !playing ? "  stopped" : waiting && mode === "link" ? "  waiting for the bar" : "";
    overlayCtx.fillText(`${Number(bpm.toFixed(1))} BPM${status}`, left, top - pitch * 0.6);
    if (clock.linkAvailable) {
        overlayCtx.font = `${small}px sans-serif`;
        overlayCtx.fillStyle = linkOn && peers ? "#7ee0b0" : "#7d8494";
        overlayCtx.fillText(!linkOn ? "Link off" : `Link: ${peers} ${peers === 1 ? "peer" : "peers"}`,
            left + pitch * 14.3, top - pitch * 0.6);
    }
});

initAudio();
if (ac) setLink(true);
