// Csound + MGFX Audio-Reactive Visualization
// Hot reload: Ctrl+R (or Cmd+R on Mac)
//
// MGFX Canvas API:
//   ctx - global 2D rendering context (CanvasRenderingContext2D-like)
//   ctx.canvas.width / ctx.canvas.height - canvas dimensions
//
// Audio data from Csound:
//   audioData.getWaveform(channel) - Float32Array of audio samples
//   audioData.getCustomData() - Float32Array of control values:
//     [0] envelope - amplitude envelope (0-1)
//     [1] frequency - current frequency in Hz
//     [2] beat - beat trigger (1 on beat, 0 otherwise)

const CONTROL = {
    ENVELOPE: 0,
    FREQUENCY: 1,
    BEAT: 2
};

// Visual state
let beatFlash = 0;
let particles = [];
let lastBeat = 0;

// Color palette
const COLORS = {
    background: 'rgba(8, 8, 20, 0.2)',
    beatFlash: { h: 25, s: 100, l: 55 },
    envelope: { h: 195, s: 85, l: 55 },
    waveform: { h: 150, s: 100, l: 50 },
    spokes: { h: 45, s: 70, l: 60 },
    particles: { h: 25, s: 100, l: 60 }
};

// Particle class
class Particle {
    constructor(x, y, options = {}) {
        this.x = x;
        this.y = y;

        const angle = options.angle ?? Math.random() * Math.PI * 2;
        const speed = options.speed ?? (3 + Math.random() * 8);

        this.vx = Math.cos(angle) * speed;
        this.vy = Math.sin(angle) * speed;
        this.life = 1.0;
        this.decay = options.decay ?? (0.012 + Math.random() * 0.015);
        this.size = options.size ?? (3 + Math.random() * 5);
        this.hue = options.hue ?? (COLORS.particles.h + Math.random() * 40 - 20);
        this.gravity = options.gravity ?? 0.12;
    }

    update() {
        this.x += this.vx;
        this.y += this.vy;
        this.vy += this.gravity;
        this.vx *= 0.99;
        this.life -= this.decay;
        return this.life > 0;
    }

    draw() {
        const alpha = this.life * 0.9;
        const radius = this.size * this.life;

        // Glow layer
        ctx.beginPath();
        ctx.arc(this.x, this.y, radius * 2, 0, Math.PI * 2);
        ctx.fillStyle = `hsla(${this.hue}, 100%, 60%, ${alpha * 0.2})`;
        ctx.fill();

        // Core
        ctx.beginPath();
        ctx.arc(this.x, this.y, radius, 0, Math.PI * 2);
        ctx.fillStyle = `hsla(${this.hue}, 100%, 70%, ${alpha})`;
        ctx.fill();
    }
}

function spawnBurstParticles(x, y, count, envelope) {
    for (let i = 0; i < count; i++) {
        const angle = (i / count) * Math.PI * 2;
        particles.push(new Particle(x, y, {
            angle: angle + (Math.random() - 0.5) * 0.3,
            speed: 4 + envelope * 8 + Math.random() * 4,
            size: 3 + envelope * 4,
            hue: COLORS.beatFlash.h + Math.random() * 30
        }));
    }
}

// Drawing functions
function drawBackground(W, H) {
    ctx.fillStyle = COLORS.background;
    ctx.fillRect(0, 0, W, H);
}

function drawBeatFlash(W, H, flash) {
    if (flash <= 0.01) return;

    const cx = W / 2;
    const cy = H / 2;

    // Expanding ring
    const radius = 60 + (1 - flash) * 250;
    ctx.beginPath();
    ctx.arc(cx, cy, radius, 0, Math.PI * 2);
    ctx.strokeStyle = `hsla(${COLORS.beatFlash.h}, ${COLORS.beatFlash.s}%, ${COLORS.beatFlash.l}%, ${flash * 0.85})`;
    ctx.lineWidth = 10 * flash;
    ctx.stroke();

    // Inner glow
    ctx.beginPath();
    ctx.arc(cx, cy, radius * 0.5, 0, Math.PI * 2);
    ctx.fillStyle = `hsla(${COLORS.beatFlash.h}, 100%, 70%, ${flash * 0.3})`;
    ctx.fill();
}

function drawEnvelopeRing(W, H, envelope) {
    const cx = W / 2;
    const cy = H / 2;
    const radius = 40 + envelope * 130;

    // Outer glow
    ctx.beginPath();
    ctx.arc(cx, cy, radius + 10, 0, Math.PI * 2);
    ctx.strokeStyle = `hsla(${COLORS.envelope.h}, ${COLORS.envelope.s}%, ${COLORS.envelope.l}%, ${envelope * 0.3})`;
    ctx.lineWidth = 15;
    ctx.stroke();

    // Main ring
    ctx.beginPath();
    ctx.arc(cx, cy, radius, 0, Math.PI * 2);
    ctx.strokeStyle = `hsla(${COLORS.envelope.h}, ${COLORS.envelope.s}%, ${COLORS.envelope.l}%, ${0.5 + envelope * 0.5})`;
    ctx.lineWidth = 3 + envelope * 5;
    ctx.stroke();
}

function drawFrequencySpokes(W, H, frequency, envelope, timestamp) {
    const cx = W / 2;
    const cy = H / 2;
    const numSpokes = Math.max(6, Math.floor(frequency / 20));
    const length = 120 + envelope * 180;
    const rotation = timestamp / 4000;

    ctx.strokeStyle = `hsla(${COLORS.spokes.h}, ${COLORS.spokes.s}%, ${COLORS.spokes.l}%, ${0.12 + envelope * 0.25})`;
    ctx.lineWidth = 1;

    for (let i = 0; i < numSpokes; i++) {
        const angle = (i / numSpokes) * Math.PI * 2 + rotation;
        const x2 = cx + Math.cos(angle) * length;
        const y2 = cy + Math.sin(angle) * length;

        ctx.beginPath();
        ctx.moveTo(cx, cy);
        ctx.lineTo(x2, y2);
        ctx.stroke();

        // Spoke endpoint dots
        if (envelope > 0.3) {
            ctx.beginPath();
            ctx.arc(x2, y2, 2 + envelope * 3, 0, Math.PI * 2);
            ctx.fillStyle = `hsla(${COLORS.spokes.h}, 100%, 70%, ${envelope * 0.6})`;
            ctx.fill();
        }
    }
}

function drawOscilloscope(W, H, wave) {
    if (!wave || wave.length === 0) return;

    const scopeY = H * 0.85;
    const scopeH = 70;
    const scopeW = W * 0.75;
    const startX = (W - scopeW) / 2;

    // Glow layer
    ctx.beginPath();
    for (let i = 0; i < wave.length; i++) {
        const x = startX + (i / wave.length) * scopeW;
        const y = scopeY + wave[i] * scopeH;
        if (i === 0) ctx.moveTo(x, y);
        else ctx.lineTo(x, y);
    }
    ctx.strokeStyle = `hsla(${COLORS.waveform.h}, 100%, 50%, 0.25)`;
    ctx.lineWidth = 8;
    ctx.stroke();

    // Main line
    ctx.beginPath();
    for (let i = 0; i < wave.length; i++) {
        const x = startX + (i / wave.length) * scopeW;
        const y = scopeY + wave[i] * scopeH;
        if (i === 0) ctx.moveTo(x, y);
        else ctx.lineTo(x, y);
    }
    ctx.strokeStyle = `hsl(${COLORS.waveform.h}, 100%, 55%)`;
    ctx.lineWidth = 2;
    ctx.stroke();

    // Baseline
    ctx.strokeStyle = `hsla(${COLORS.waveform.h}, 50%, 40%, 0.3)`;
    ctx.lineWidth = 1;
    ctx.beginPath();
    ctx.moveTo(startX, scopeY);
    ctx.lineTo(startX + scopeW, scopeY);
    ctx.stroke();
}

function drawCircularWaveform(W, H, wave, envelope) {
    if (!wave || wave.length === 0) return;

    const cx = W / 2;
    const cy = H / 2;
    const baseRadius = 45 + envelope * 130 + 50;

    ctx.beginPath();
    for (let i = 0; i < wave.length; i++) {
        const angle = (i / wave.length) * Math.PI * 2 - Math.PI / 2;
        const r = baseRadius + wave[i] * 60;
        const x = cx + Math.cos(angle) * r;
        const y = cy + Math.sin(angle) * r;
        if (i === 0) ctx.moveTo(x, y);
        else ctx.lineTo(x, y);
    }
    ctx.closePath();

    ctx.strokeStyle = `hsla(${COLORS.envelope.h}, 70%, 60%, ${0.3 + envelope * 0.4})`;
    ctx.lineWidth = 2;
    ctx.stroke();
}

function drawParticles() {
    particles = particles.filter(p => {
        const alive = p.update();
        if (alive) p.draw();
        return alive;
    });
}

// Main animation loop
function draw(timestamp) {
    const W = ctx.canvas.width;
    const H = ctx.canvas.height;

    // Get audio data from Csound
    const wave = audioData.getWaveform(0);
    const ctrl = audioData.getCustomData();
    const envelope = ctrl ? (ctrl[CONTROL.ENVELOPE] || 0) : 0;
    const frequency = ctrl ? (ctrl[CONTROL.FREQUENCY] || 440) : 440;
    const beat = ctrl ? (ctrl[CONTROL.BEAT] || 0) : 0;

    // Beat detection (rising edge)
    if (beat > 0.5 && lastBeat < 0.5) {
        beatFlash = 1.0;
        spawnBurstParticles(W / 2, H / 2, 30, envelope);
    }
    lastBeat = beat;

    // Draw layers
    drawBackground(W, H);
    drawBeatFlash(W, H, beatFlash);
    drawFrequencySpokes(W, H, frequency, envelope, timestamp);
    drawEnvelopeRing(W, H, envelope);
    drawCircularWaveform(W, H, wave, envelope);
    drawOscilloscope(W, H, wave);
    drawParticles();

    // Decay beat flash
    beatFlash *= 0.9;

    // Continue animation
    requestAnimationFrame(draw);
}

// Initialize
requestAnimationFrame(draw);
console.log('Csound audio-reactive visualizer loaded');
