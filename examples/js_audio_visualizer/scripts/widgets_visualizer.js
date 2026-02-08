// Audio Visualizer - Native Widgets
// Uses GPU-accelerated C++ visualization widgets (VectorScope, VectorSpectrum, VectorLEDMeter, VectorDisplay)
// Views: 1=Scope, 2=Spectrum, 3=Level History

let currentView = 0; // 0=scope, 1=spectrum, 2=history

const root = mgfx.root;

// Layout constants
const meterWidth = 30;
const meterGap = 8;
const padding = 10;

// Get initial canvas size
let W = canvas.width;
let H = canvas.height;

// Main display area (left of meters)
let mainW = W - padding * 3 - meterWidth * 2 - meterGap;
let mainH = H - padding * 2;
let mainX = padding;
let mainY = padding;

// Create widgets
const scope = root.createScope({ x: mainX, y: mainY, w: mainW, h: mainH, bufferSize: 512 });
scope.showGrid = true;
scope.lineColor = 0xFF3498DB;
scope.style = { bgColor: 0xFF0A0A0A, frameColor: 0xFF333333, roundness: 0.05 };

const spectrum = root.createSpectrum({ x: mainX, y: mainY, w: mainW, h: mainH, numBins: 512 });
spectrum.frequencyScale = 1; // logarithmic
spectrum.peakHold = true;
spectrum.displayStyle = 2; // FilledLine
spectrum.setRangeDB(-96, 0);
spectrum.setGradient(0xFF2ECC71, 0xFFE74C3C);
spectrum.style = { bgColor: 0xFF0A0A0A, frameColor: 0xFF333333, roundness: 0.05 };
spectrum.hidden = true;

const display = root.createDisplay({ x: mainX, y: mainY, w: mainW, h: mainH, historySize: 300 });
display.setRange(-60, 6);
display.filled = true;
display.style = { bgColor: 0xFF0A0A0A, fgColor: 0xFF3498DB, frameColor: 0xFF333333, roundness: 0.05 };
display.hidden = true;

// Stereo LED meters (right edge)
let meterX = W - padding - meterWidth * 2 - meterGap;
const meterL = root.createLEDMeter({ x: meterX, y: mainY, w: meterWidth, h: mainH, numSegments: 24 });
meterL.setRange(-60, 6);
meterL.setThresholds(-12, -3);
meterL.style = { bgColor: 0xFF0A0A0A, frameColor: 0xFF333333, roundness: 0.05 };

const meterR = root.createLEDMeter({ x: meterX + meterWidth + meterGap, y: mainY, w: meterWidth, h: mainH, numSegments: 24 });
meterR.setRange(-60, 6);
meterR.setThresholds(-12, -3);
meterR.style = { bgColor: 0xFF0A0A0A, frameColor: 0xFF333333, roundness: 0.05 };

// View switching
const views = [scope, spectrum, display];
const viewLabels = ['Scope', 'Spectrum', 'Level History'];

function setView(index) {
    currentView = index;
    for (let i = 0; i < views.length; i++) {
        views[i].hidden = (i !== currentView);
    }
}

canvas.addEventListener('keydown', (e) => {
    if (e.key === '1') setView(0);
    else if (e.key === '2') setView(1);
    else if (e.key === '3') setView(2);
});

// Responsive layout on resize
canvas.addEventListener('resize', (e) => {
    W = e.width;
    H = e.height;
    mainW = W - padding * 3 - meterWidth * 2 - meterGap;
    mainH = H - padding * 2;

    for (const w of views) {
        w.bounds = { x: mainX, y: mainY, width: mainW, height: mainH };
    }

    meterX = W - padding - meterWidth * 2 - meterGap;
    meterL.bounds = { x: meterX, y: mainY, width: meterWidth, height: mainH };
    meterR.bounds = { x: meterX + meterWidth + meterGap, y: mainY, width: meterWidth, height: mainH };
});

function linearToDb(linear) {
    return 20 * Math.log10(Math.max(linear, 1e-6));
}

// Animation loop
function draw(timestamp) {
    // Clear background
    ctx.fillStyle = '#0a0a0a';
    ctx.fillRect(0, 0, W, H);

    // Read audio data from bridge
    if (audio.hasNewData()) {
        const fftL = audio.getFFT(0);
        const fftR = audio.getFFT(1);
        const waveL = audio.getWaveform(0);
        const waveR = audio.getWaveform(1);
        const custom = audio.getCustomData();

        // Feed scope with stereo waveform
        if (waveL && waveR) {
            scope.pushSamplesStereo(waveL, waveR);
        } else if (waveL) {
            scope.pushSamples(waveL);
        }

        // Feed spectrum with FFT data (average L+R, converted to dB)
        if (fftL) {
            const src = fftR ? fftL : fftL;
            const dB = new Float32Array(fftL.length);
            for (let i = 0; i < fftL.length; i++) {
                const mag = fftR ? (fftL[i] + fftR[i]) * 0.5 : fftL[i];
                dB[i] = linearToDb(mag);
            }
            spectrum.setData(dB);
        }

        // Feed meters with peak values (custom data: peakL, peakR, rmsL, rmsR)
        if (custom && custom.length >= 2) {
            const dbL = linearToDb(custom[0]);
            const dbR = linearToDb(custom[1]);
            meterL.setValue(dbL);
            meterR.setValue(dbR);

            // Push RMS to history display
            if (custom.length >= 4) {
                const rmsAvg = (custom[2] + custom[3]) * 0.5;
                display.pushValue(linearToDb(rmsAvg));
            }
        }
    }

    // Draw view label
    ctx.fillStyle = '#666666';
    ctx.font = '11px monospace';
    ctx.textAlign = 'left';
    ctx.fillText(viewLabels[currentView] + '  [1/2/3]', mainX + 6, mainY + mainH - 6);

    // Draw meter labels
    ctx.textAlign = 'center';
    ctx.fillText('L', meterX + meterWidth / 2, mainY + mainH + 14);
    ctx.fillText('R', meterX + meterWidth + meterGap + meterWidth / 2, mainY + mainH + 14);

    requestAnimationFrame(draw);
}

requestAnimationFrame(draw);
