// Beat-synced visualization for Chuck
// chuck.beat, chuck.phase, chuck.bar, chuck.bpm, chuck.freq, chuck.canvasWidth, chuck.canvasHeight
// are updated each frame by C++

function draw(timestamp) {
    // Get canvas dimensions (updated by C++ each frame)
    const width = chuck.canvasWidth || ctx.canvas.width;
    const height = chuck.canvasHeight || ctx.canvas.height;
    const cx = width / 2;
    const cy = height / 2;

    // Get Chuck sync data (updated by C++ each frame)
    const beat = chuck.beat;
    const phase = chuck.phase;
    const bar = chuck.bar;
    const bpm = chuck.bpm;
    const freq = chuck.freq;

    // Beat pulse effect
    const pulse = Math.pow(1 - phase, 3);

    // Clear background
    ctx.fillStyle = '#14141e';
    ctx.fillRect(0, 0, width, height);

    // Draw beat indicator circles
    for (let i = 0; i < 4; i++) {
        const angle = (i * Math.PI / 2) - Math.PI / 2;
        const dist = 150;
        const x = cx + Math.cos(angle) * dist;
        const y = cy + Math.sin(angle) * dist;

        let radius = 30;
        if (Math.floor(beat) === i) {
            radius += pulse * 20;
            ctx.fillStyle = '#ff6464';
        } else {
            ctx.fillStyle = 'rgba(100, 100, 150, 0.7)';
        }

        ctx.beginPath();
        ctx.arc(x, y, radius, 0, Math.PI * 2);
        ctx.fill();
    }

    // Center pulsing circle with gradient
    const centerRadius = 50 + pulse * 50;
    const gradient = ctx.createRadialGradient(cx, cy, 0, cx, cy, centerRadius);
    gradient.addColorStop(0, 'rgba(100, 150, 255, 1)');
    gradient.addColorStop(1, 'rgba(100, 150, 255, 0)');

    ctx.fillStyle = gradient;
    ctx.beginPath();
    ctx.arc(cx, cy, centerRadius, 0, Math.PI * 2);
    ctx.fill();

    // Draw waveform bars
    ctx.fillStyle = 'rgba(150, 200, 255, 0.8)';
    const numBars = 32;
    const barWidth = (width / numBars) * 0.8;
    const barSpacing = width / numBars;
    const maxBarHeight = height * 0.3;

    for (let i = 0; i < numBars; i++) {
        const t = i / numBars;
        const wave = Math.sin(t * Math.PI * 4 + phase * Math.PI * 2 + bar * 0.5);
        const barHeight = (0.3 + 0.7 * Math.abs(wave)) * maxBarHeight * (0.5 + 0.5 * pulse);

        const x = i * barSpacing + (barSpacing - barWidth) / 2;
        const y = height - 50 - barHeight;

        ctx.fillRect(x, y, barWidth, barHeight);
    }

    // Draw frequency visualization - circles that respond to freq
    const freqNorm = Math.min(1, freq / 500); // Normalize frequency
    ctx.strokeStyle = `hsl(${freqNorm * 200 + 160}, 80%, 60%)`;
    ctx.lineWidth = 2;

    for (let i = 0; i < 3; i++) {
        const r = 80 + i * 40 + pulse * 20;
        ctx.globalAlpha = 0.3 - i * 0.1;
        ctx.beginPath();
        ctx.arc(cx, cy, r, 0, Math.PI * 2);
        ctx.stroke();
    }
    ctx.globalAlpha = 1;

    // Draw info text
    ctx.fillStyle = 'rgba(200, 200, 200, 0.8)';
    ctx.font = '14px monospace';
    ctx.fillText(`BPM: ${bpm.toFixed(0)}  Bar: ${bar + 1}  Beat: ${Math.floor(beat) + 1}  Freq: ${freq.toFixed(1)} Hz`, 20, 30);

    requestAnimationFrame(draw);
}

requestAnimationFrame(draw);
