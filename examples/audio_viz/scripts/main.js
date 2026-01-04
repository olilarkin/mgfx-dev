// Audio Visualization Example
// Demonstrates using the audioData bridge to visualize audio data

// Colors
const COLORS = {
    background: '#1a1a2e',
    spectrumL: '#00d4ff',
    spectrumR: '#ff6b6b',
    waveformL: '#4ecdc4',
    waveformR: '#ffe66d',
    grid: '#333355',
    text: '#ffffff'
};

// Smoothed data for visualization
let smoothedFFTL = null;
let smoothedFFTR = null;
let peakL = 0;
let peakR = 0;

// Smoothing factor (0 = no smoothing, 1 = infinite smoothing)
const FFT_SMOOTHING = 0.7;
const PEAK_DECAY = 0.95;

function render(timestamp) {
    const width = canvas.width;
    const height = canvas.height;

    // Clear background
    ctx.fillStyle = COLORS.background;
    ctx.fillRect(0, 0, width, height);

    // Check for new audio data
    if (audioData.hasNewData()) {
        updateAudioData();
    }

    // Draw visualizations
    const margin = 20;
    const vizWidth = width - margin * 2;
    const vizHeight = (height - margin * 3) / 2;

    // Draw spectrum analyzer (top half)
    drawSpectrum(margin, margin, vizWidth, vizHeight);

    // Draw waveform (bottom half)
    drawWaveform(margin, margin * 2 + vizHeight, vizWidth, vizHeight);

    // Draw info overlay
    drawInfo(margin, height - 25);

    // Continue animation loop
    requestAnimationFrame(render);
}

function updateAudioData() {
    // Get FFT data
    const fftL = audioData.getFFT(0);
    const fftR = audioData.getFFT(1);

    // Initialize smoothed arrays if needed
    if (!smoothedFFTL || smoothedFFTL.length !== fftL.length) {
        smoothedFFTL = [...fftL];
        smoothedFFTR = [...fftR];
    }

    // Apply smoothing
    for (let i = 0; i < fftL.length; i++) {
        smoothedFFTL[i] = smoothedFFTL[i] * FFT_SMOOTHING + fftL[i] * (1 - FFT_SMOOTHING);
        smoothedFFTR[i] = smoothedFFTR[i] * FFT_SMOOTHING + fftR[i] * (1 - FFT_SMOOTHING);
    }

    // Update peaks with decay
    const currentPeakL = audioData.getFFTPeak(0);
    const currentPeakR = audioData.getFFTPeak(1);
    peakL = Math.max(currentPeakL, peakL * PEAK_DECAY);
    peakR = Math.max(currentPeakR, peakR * PEAK_DECAY);
}

function drawSpectrum(x, y, w, h) {
    if (!smoothedFFTL) return;

    const numBins = smoothedFFTL.length;
    const barWidth = w / numBins;
    const halfHeight = h / 2;

    // Draw center line
    ctx.strokeStyle = COLORS.grid;
    ctx.lineWidth = 1;
    ctx.beginPath();
    ctx.moveTo(x, y + halfHeight);
    ctx.lineTo(x + w, y + halfHeight);
    ctx.stroke();

    // Draw left channel (top, going up)
    ctx.fillStyle = COLORS.spectrumL;
    for (let i = 0; i < numBins; i++) {
        const barHeight = smoothedFFTL[i] * halfHeight;
        const bx = x + i * barWidth;
        ctx.fillRect(bx, y + halfHeight - barHeight, barWidth - 1, barHeight);
    }

    // Draw right channel (bottom, going down)
    ctx.fillStyle = COLORS.spectrumR;
    for (let i = 0; i < numBins; i++) {
        const barHeight = smoothedFFTR[i] * halfHeight;
        const bx = x + i * barWidth;
        ctx.fillRect(bx, y + halfHeight, barWidth - 1, barHeight);
    }

    // Draw peak indicators
    ctx.fillStyle = COLORS.spectrumL;
    ctx.globalAlpha = 0.5;
    const peakHeightL = peakL * halfHeight;
    ctx.fillRect(x, y + halfHeight - peakHeightL - 2, w, 2);
    ctx.fillStyle = COLORS.spectrumR;
    const peakHeightR = peakR * halfHeight;
    ctx.fillRect(x, y + halfHeight + peakHeightR, w, 2);
    ctx.globalAlpha = 1.0;

    // Labels
    ctx.fillStyle = COLORS.text;
    ctx.font = '12px monospace';
    ctx.textAlign = 'left';
    ctx.fillText('L', x + 5, y + 15);
    ctx.fillText('R', x + 5, y + h - 5);

    // Title
    ctx.textAlign = 'center';
    ctx.fillText('Spectrum Analyzer', x + w / 2, y + 15);
}

function drawWaveform(x, y, w, h) {
    const waveL = audioData.getWaveform(0);
    const waveR = audioData.getWaveform(1);

    if (!waveL || waveL.length === 0) return;

    const halfHeight = h / 2;
    const quarterHeight = h / 4;
    const samples = waveL.length;
    const sampleWidth = w / samples;

    // Draw center lines
    ctx.strokeStyle = COLORS.grid;
    ctx.lineWidth = 1;
    ctx.setLineDash([5, 5]);
    ctx.beginPath();
    ctx.moveTo(x, y + quarterHeight);
    ctx.lineTo(x + w, y + quarterHeight);
    ctx.moveTo(x, y + quarterHeight * 3);
    ctx.lineTo(x + w, y + quarterHeight * 3);
    ctx.stroke();
    ctx.setLineDash([]);

    // Draw left channel waveform (top half)
    ctx.strokeStyle = COLORS.waveformL;
    ctx.lineWidth = 2;
    ctx.beginPath();
    for (let i = 0; i < samples; i++) {
        const px = x + i * sampleWidth;
        const py = y + quarterHeight - waveL[i] * quarterHeight * 0.9;
        if (i === 0) ctx.moveTo(px, py);
        else ctx.lineTo(px, py);
    }
    ctx.stroke();

    // Draw right channel waveform (bottom half)
    ctx.strokeStyle = COLORS.waveformR;
    ctx.beginPath();
    for (let i = 0; i < samples; i++) {
        const px = x + i * sampleWidth;
        const py = y + quarterHeight * 3 - waveR[i] * quarterHeight * 0.9;
        if (i === 0) ctx.moveTo(px, py);
        else ctx.lineTo(px, py);
    }
    ctx.stroke();

    // Labels
    ctx.fillStyle = COLORS.text;
    ctx.font = '12px monospace';
    ctx.textAlign = 'left';
    ctx.fillText('L', x + 5, y + 15);
    ctx.fillText('R', x + 5, y + halfHeight + 15);

    // Title
    ctx.textAlign = 'center';
    ctx.fillText('Waveform', x + w / 2, y + 15);
}

function drawInfo(x, y) {
    const rmsL = audioData.getWaveformRMS(0);
    const rmsR = audioData.getWaveformRMS(1);

    ctx.fillStyle = COLORS.text;
    ctx.font = '11px monospace';
    ctx.textAlign = 'left';

    const info = `Frame: ${audioData.frameCounter} | FFT: ${audioData.fftSize} bins | Wave: ${audioData.waveformSize} samples | RMS L: ${rmsL.toFixed(3)} R: ${rmsR.toFixed(3)}`;
    ctx.fillText(info, x, y);
}

// Start the visualization
console.log('Audio Visualization started');
console.log('audioData:', {
    fftSize: audioData.fftSize,
    waveformSize: audioData.waveformSize,
    numChannels: audioData.numChannels
});

requestAnimationFrame(render);
