// Csound + MGFX Audio-Visual Demo
// Demonstrates synchronized audio from Csound with JavaScript visuals via MGFX
//
// Features:
// - Real-time preview mode with live audio playback
// - Offline rendering mode for sample-accurate video production
// - JavaScript visuals driven by audio data (waveform + control channels)
// - Hot reload for JavaScript scripts (Ctrl+R)
//
// Usage:
//   ./csound_mgfx_demo --csd composition.csd --script render.js
//   ./csound_mgfx_demo --csd composition.csd --script render.js --output output.mp4 --fps 120

#include <mgfx.h>
#include "../common/example_app.h"

#ifdef MGFX_HAS_JS
#include <mgfx_js.h>
#include <mgfx_canvas.h>
#include <mgfx_resources.h>
#include <mgfx_audio.h>
#include <include/core/SkCanvas.h>
#endif

#include "csound_engine.h"

#include <chrono>
#include <cmath>
#include <csignal>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <thread>
#include <vector>

namespace {

// Default embedded CSD for when no --csd is provided
// Uses numeric instruments for reliability
const char* DEFAULT_CSD = R"(
<CsoundSynthesizer>
<CsOptions>
-d -m0 -+rtmidi=null --daemon
</CsOptions>
<CsInstruments>
sr = 48000
ksmps = 50
nchnls = 2
0dbfs = 1

; Control channels for visualization
gkEnvelope init 0
gkFrequency init 440

; instr 1: FM Bass
instr 1
    ifreq = p4
    kenv linen 0.7, 0.02, p3, 0.15

    ; FM synthesis
    kmod = ifreq * 2
    kindx = 4 * kenv
    amod oscili kindx * kmod, kmod
    aout oscili kenv, ifreq + amod

    ; Soft clip
    aout = tanh(aout * 1.2)

    ; Stereo output
    outs aout * 0.7, aout * 0.7

    ; Export to visuals
    gkEnvelope = kenv
    gkFrequency = ifreq
    chnset gkEnvelope, "envelope"
    chnset gkFrequency, "frequency"
endin

; instr 2: Kick
instr 2
    kenv expon 0.9, p3, 0.001
    kfreq expon 150, p3, 40
    aout oscili kenv, kfreq

    ; Add click
    aclick = kenv * 0.3

    aout = tanh((aout + aclick) * 1.5)
    outs aout, aout

    ; Beat trigger for visuals (auto-resets via release segment)
    chnset 1, "beat"
    ; Update envelope
    gkEnvelope = max(gkEnvelope, kenv)
    chnset gkEnvelope, "envelope"
endin

; instr 3: Pad
instr 3
    ifreq = p4
    kenv linseg 0, 0.3, 0.3, p3 - 0.6, 0.3, 0.3, 0

    ; Detuned oscillators
    a1 oscili kenv * 0.5, ifreq * 0.998
    a2 oscili kenv * 0.5, ifreq * 1.002
    a3 oscili kenv * 0.3, ifreq * 0.5

    aout = a1 + a2 + a3

    ; Low-pass filter
    aout butterlp aout, 2000

    outs aout * 0.4, aout * 0.4
endin

; instr 99: Beat reset (runs continuously to reset beat trigger)
instr 99
    kbeat chnget "beat"
    if kbeat > 0 then
        chnset 0, "beat"
    endif
    ; Decay envelope
    gkEnvelope = gkEnvelope * 0.95
    chnset gkEnvelope, "envelope"
endin

</CsInstruments>
<CsScore>
t 0 120

; Beat reset runs throughout
i 99 0 30

; Kicks (instr 2)
i 2 0 0.15
i 2 0.5 0.15
i 2 1 0.15
i 2 1.5 0.15
i 2 2 0.15
i 2 2.5 0.15
i 2 3 0.15
i 2 3.5 0.15
i 2 4 0.15
i 2 5 0.15
i 2 6 0.15
i 2 7 0.15
i 2 8 0.15
i 2 8.5 0.15
i 2 9 0.15
i 2 9.5 0.15
i 2 10 0.15
i 2 10.5 0.15
i 2 11 0.15
i 2 11.5 0.15
i 2 12 0.15
i 2 12.5 0.15
i 2 13 0.15
i 2 13.5 0.15
i 2 14 0.15
i 2 14.5 0.15
i 2 15 0.15
i 2 15.5 0.15
i 2 16 0.15
i 2 17 0.15
i 2 18 0.15
i 2 19 0.15
i 2 20 0.15
i 2 21 0.15
i 2 22 0.15
i 2 23 0.15
i 2 24 0.15
i 2 26 0.15
i 2 28 0.15

; Bass (instr 1)
i 1 4 0.4 55
i 1 4.5 0.4 55
i 1 5 0.4 73.42
i 1 5.5 0.4 55
i 1 6 0.4 55
i 1 6.5 0.4 82.41
i 1 7 0.4 55
i 1 7.5 0.4 73.42
i 1 8 0.4 55
i 1 8.5 0.4 55
i 1 9 0.4 73.42
i 1 9.5 0.4 55
i 1 10 0.4 55
i 1 10.5 0.4 82.41
i 1 11 0.4 55
i 1 11.5 0.4 73.42
i 1 12 0.4 55
i 1 12.5 0.4 55
i 1 13 0.4 73.42
i 1 13.5 0.4 55
i 1 14 0.4 55
i 1 14.5 0.4 82.41
i 1 15 0.4 55
i 1 15.5 0.4 73.42
i 1 16 0.2 55
i 1 16.25 0.2 55
i 1 16.5 0.2 55
i 1 17 0.4 73.42
i 1 17.5 0.2 55
i 1 18 0.2 55
i 1 18.5 0.2 82.41
i 1 19 0.4 73.42
i 1 20 0.2 55
i 1 20.5 0.2 55
i 1 21 0.4 73.42
i 1 22 0.2 55
i 1 22.5 0.2 82.41
i 1 23 0.4 73.42
i 1 24 0.6 55
i 1 25 0.6 73.42
i 1 26 0.6 55
i 1 27 0.6 82.41
i 1 28 1.5 55

; Pads (instr 3)
i 3 12 4 220
i 3 12 4 277.18
i 3 12 4 329.63
i 3 16 4 196
i 3 16 4 246.94
i 3 16 4 293.66
i 3 20 4 220
i 3 20 4 277.18
i 3 20 4 329.63
i 3 24 6 220
i 3 24 6 277.18
i 3 24 6 329.63

; Continue kicks for second half
i 2 30 0.15
i 2 32 0.15
i 2 34 0.15
i 2 36 0.15
i 2 38 0.15
i 2 40 0.15
i 2 42 0.15
i 2 44 0.15
i 2 46 0.15
i 2 48 0.15
i 2 50 0.15
i 2 52 0.15
i 2 54 0.15
i 2 56 0.15
i 2 58 0.15

; More bass in second half
i 1 32 0.4 55
i 1 34 0.4 73.42
i 1 36 0.4 82.41
i 1 38 0.4 55
i 1 40 0.4 73.42
i 1 42 0.4 55
i 1 44 0.4 82.41
i 1 46 0.4 73.42
i 1 48 0.4 55
i 1 50 0.4 73.42
i 1 52 0.4 55
i 1 54 0.4 82.41
i 1 56 1.0 55

; Final pad chord
i 3 48 12 220
i 3 48 12 277.18
i 3 48 12 329.63

e 60
</CsScore>
</CsoundSynthesizer>
)";

// Default embedded JavaScript for when no --script is provided
// Uses MGFX Canvas API: ctx is the global 2D context, ctx.canvas has width/height
const char* DEFAULT_JS = R"(
// Csound Audio-Reactive Visuals
// Control channels: envelope, frequency, beat

const CONTROL = { ENVELOPE: 0, FREQUENCY: 1, BEAT: 2 };

// Visual state
let beatFlash = 0;
let particles = [];
let lastBeat = 0;

class Particle {
    constructor(x, y) {
        this.x = x;
        this.y = y;
        const angle = Math.random() * Math.PI * 2;
        const speed = 2 + Math.random() * 6;
        this.vx = Math.cos(angle) * speed;
        this.vy = Math.sin(angle) * speed;
        this.life = 1.0;
        this.decay = 0.015 + Math.random() * 0.01;
        this.size = 2 + Math.random() * 4;
        this.hue = 20 + Math.random() * 30;
    }

    update() {
        this.x += this.vx;
        this.y += this.vy;
        this.vy += 0.1;
        this.life -= this.decay;
        return this.life > 0;
    }

    draw() {
        ctx.beginPath();
        ctx.arc(this.x, this.y, this.size * this.life, 0, Math.PI * 2);
        ctx.fillStyle = `hsla(${this.hue}, 100%, 60%, ${this.life * 0.8})`;
        ctx.fill();
    }
}

function spawnParticles(x, y, count) {
    for (let i = 0; i < count; i++) {
        particles.push(new Particle(x, y));
    }
}

function draw(timestamp) {
    // MGFX provides ctx as global 2D context
    const W = ctx.canvas.width;
    const H = ctx.canvas.height;

    // Get audio data from Csound via AudioDataBridge
    const wave = audioData.getWaveform(0);
    const ctrl = audioData.getCustomData();
    const envelope = ctrl ? (ctrl[CONTROL.ENVELOPE] || 0) : 0;
    const frequency = ctrl ? (ctrl[CONTROL.FREQUENCY] || 440) : 440;
    const beat = ctrl ? (ctrl[CONTROL.BEAT] || 0) : 0;

    // Detect beat trigger (edge detection)
    if (beat > 0.5 && lastBeat < 0.5) {
        beatFlash = 1.0;
        spawnParticles(W / 2, H / 2, 25);
    }
    lastBeat = beat;

    // Dark background with trail effect
    ctx.fillStyle = 'rgba(10, 10, 30, 0.25)';
    ctx.fillRect(0, 0, W, H);

    // Beat flash circle (expanding ring)
    if (beatFlash > 0) {
        const radius = 50 + (1 - beatFlash) * 200;
        ctx.beginPath();
        ctx.arc(W / 2, H / 2, radius, 0, Math.PI * 2);
        ctx.strokeStyle = `rgba(255, 120, 50, ${beatFlash * 0.9})`;
        ctx.lineWidth = 8 * beatFlash;
        ctx.stroke();

        // Inner glow
        ctx.beginPath();
        ctx.arc(W / 2, H / 2, radius * 0.6, 0, Math.PI * 2);
        ctx.fillStyle = `rgba(255, 80, 30, ${beatFlash * 0.3})`;
        ctx.fill();

        beatFlash *= 0.92;
    }

    // Envelope-driven center ring
    const envRadius = 30 + envelope * 120;
    ctx.beginPath();
    ctx.arc(W / 2, H / 2, envRadius, 0, Math.PI * 2);
    ctx.strokeStyle = `rgba(80, 200, 255, ${0.4 + envelope * 0.6})`;
    ctx.lineWidth = 2 + envelope * 6;
    ctx.stroke();

    // Frequency-driven rotating spokes
    const numSpokes = Math.max(4, Math.floor(frequency / 25));
    const spokeLength = 100 + envelope * 150;
    const rotation = timestamp / 3000;

    ctx.strokeStyle = `rgba(200, 180, 100, ${0.15 + envelope * 0.3})`;
    ctx.lineWidth = 1;
    for (let i = 0; i < numSpokes; i++) {
        const angle = (i / numSpokes) * Math.PI * 2 + rotation;
        ctx.beginPath();
        ctx.moveTo(W / 2, H / 2);
        ctx.lineTo(
            W / 2 + Math.cos(angle) * spokeLength,
            H / 2 + Math.sin(angle) * spokeLength
        );
        ctx.stroke();
    }

    // Oscilloscope waveform (bottom)
    if (wave && wave.length > 0) {
        const scopeY = H * 0.85;
        const scopeH = 60;
        const scopeW = W * 0.8;
        const startX = (W - scopeW) / 2;

        ctx.beginPath();
        ctx.strokeStyle = '#00ff88';
        ctx.lineWidth = 2;

        for (let i = 0; i < wave.length; i++) {
            const x = startX + (i / wave.length) * scopeW;
            const y = scopeY + wave[i] * scopeH;
            if (i === 0) ctx.moveTo(x, y);
            else ctx.lineTo(x, y);
        }
        ctx.stroke();

        // Glow effect
        ctx.strokeStyle = 'rgba(0, 255, 136, 0.3)';
        ctx.lineWidth = 6;
        ctx.stroke();
    }

    // Circular waveform around center
    if (wave && wave.length > 0) {
        const baseRadius = envRadius + 40;
        ctx.beginPath();
        ctx.strokeStyle = `rgba(100, 200, 255, ${0.4 + envelope * 0.4})`;
        ctx.lineWidth = 2;

        for (let i = 0; i < wave.length; i++) {
            const angle = (i / wave.length) * Math.PI * 2 - Math.PI / 2;
            const r = baseRadius + wave[i] * 50;
            const x = W / 2 + Math.cos(angle) * r;
            const y = H / 2 + Math.sin(angle) * r;
            if (i === 0) ctx.moveTo(x, y);
            else ctx.lineTo(x, y);
        }
        ctx.closePath();
        ctx.stroke();
    }

    // Update and draw particles
    particles = particles.filter(p => {
        const alive = p.update();
        if (alive) p.draw();
        return alive;
    });

    // Request next frame
    requestAnimationFrame(draw);
}

// Initialize
requestAnimationFrame(draw);
console.log('Csound visualizer loaded');
)";

// Write audio samples to a temporary WAV file for ffmpeg
bool writeAudioToFile(const std::string& path,
                      const std::vector<float>& samples,
                      uint32_t sampleRate,
                      uint32_t numChannels) {
    return mgfx::writeWavFile(path, samples, sampleRate, numChannels);
}

}  // namespace

int main(int argc, char* argv[]) {
#ifndef MGFX_HAS_JS
    std::cerr << "This example requires MGFX_ENABLE_JS to be enabled.\n";
    std::cerr << "Reconfigure with: cmake -B build -DMGFX_ENABLE_JS=ON\n";
    return 1;
#else
    // Parse command-line arguments
    mgfx::ArgParser args("csound_mgfx_demo", "Csound + MGFX audio-visual rendering");

    std::string csdPath;
    std::string scriptPath;
    int fps = 60;

    args.addString("csd", 'c', "Path to CSD file (uses embedded demo if not provided)", &csdPath);
    args.addString("script", 's', "Path to JavaScript render script", &scriptPath);
    args.addInt("fps", 'f', "Video frame rate for offline rendering (default: 60)", &fps);

    if (!args.parse(argc, argv)) {
        return args.help() ? 0 : 1;
    }

    // Detect offline mode: if --video or --output is specified
    mgfx::RunOptions runOptions = args.toRunOptions();
    bool offlineMode = !runOptions.videoPath.empty();

    if (offlineMode) {
        std::cout << "Offline rendering mode: " << fps << " fps\n";
        runOptions.videoFPS = fps;
    } else {
        std::cout << "Real-time preview mode\n";
        std::cout << "Press Ctrl+R to reload JavaScript\n";
    }

    // Load CSD content
    std::string csdContent;
    if (csdPath.empty()) {
        csdContent = DEFAULT_CSD;
        std::cout << "Using embedded demo composition (30 seconds at 120 BPM)\n";
    } else {
        std::ifstream csdFile(csdPath);
        if (!csdFile) {
            std::cerr << "Failed to open CSD file: " << csdPath << "\n";
            return 1;
        }
        csdContent = std::string((std::istreambuf_iterator<char>(csdFile)),
                                  std::istreambuf_iterator<char>());
        std::cout << "Loaded CSD: " << csdPath << "\n";
    }

    // Initialize Csound
    mgfx::CsoundConfig csConfig;
    csConfig.realTime = !offlineMode;

    mgfx::CsoundEngine csound(csConfig);
    if (!csound.loadFromString(csdContent)) {
        std::cerr << "Failed to load Csound composition: " << csound.lastError() << "\n";
        return 1;
    }

    std::cout << "Csound initialized: " << csound.sampleRate() << " Hz, "
              << csound.ksmps() << " ksmps, " << csound.numChannels() << " channels\n";

    // Create MGFX context
    mgfx::Config config;
    config.title = "Csound + MGFX";
    config.width = 1280;
    config.height = 720;
    config.resizable = !offlineMode;
    args.applyToConfig(config);

    auto ctx = mgfx::Context::Create(config);
    if (!ctx) {
        std::cerr << "Failed to create MGFX context\n";
        return 1;
    }

    auto* window = ctx->windows()[0];

    // Create JavaScript context
    auto jsCtx = std::make_unique<mgfx::JsContext>(ctx.get(), window);

    // Set base path for resources
    std::filesystem::path basePath;
    if (!scriptPath.empty()) {
        basePath = std::filesystem::absolute(scriptPath).parent_path();
    } else {
        basePath = std::filesystem::current_path();
    }
    jsCtx->setBasePath(basePath);

    // Create resource manager
    auto resources = std::make_unique<mgfx::ResourceManager>(basePath.string());
    jsCtx->setResourceManager(resources.get());

    // Set JavaScript error callback
    jsCtx->setErrorCallback([](const std::string& message, const std::string& stack) {
        std::cerr << "\n[JS Error] " << message << "\n";
        if (!stack.empty()) {
            std::cerr << stack << "\n";
        }
    });

    // Create and bind AudioDataBridge for Csound → JS data transfer
    mgfx::AudioBridgeConfig bridgeConfig;
    bridgeConfig.waveformSize = csound.ksmps();  // Match Csound ksmps
    bridgeConfig.fftSize = 0;  // No FFT needed
    bridgeConfig.numChannels = csound.numChannels();
    bridgeConfig.customDataSize = 8;  // envelope, frequency, beat, + 5 spare

    mgfx::AudioDataBridge audioBridge(bridgeConfig);
    audioBridge.bindToJS(*jsCtx, "audioData");

    // Load JavaScript render script
    std::string jsContent;
    if (scriptPath.empty()) {
        // Use embedded default script
        jsContent = DEFAULT_JS;
        std::cout << "Using embedded demo visualization\n";
    } else {
        std::ifstream jsFile(scriptPath);
        if (!jsFile) {
            std::cerr << "Failed to open JavaScript file: " << scriptPath << "\n";
            return 1;
        }
        jsContent = std::string((std::istreambuf_iterator<char>(jsFile)),
                                 std::istreambuf_iterator<char>());
        std::cout << "Loaded JavaScript: " << scriptPath << "\n";
    }

    // Execute the JavaScript code
    if (!jsCtx->executeScript(jsContent, scriptPath.empty() ? "<embedded>" : scriptPath)) {
        std::cerr << "Failed to execute JavaScript\n";
        return 1;
    }

    // Track current script path for hot reload
    std::filesystem::path currentScriptPath;
    if (!scriptPath.empty()) {
        currentScriptPath = std::filesystem::absolute(scriptPath);
    }

    // Reload helper
    auto reloadScript = [&]() {
        if (currentScriptPath.empty()) return false;
        std::ifstream jsFile(currentScriptPath);
        if (!jsFile) {
            std::cerr << "Failed to reload: " << currentScriptPath << "\n";
            return false;
        }
        std::string newContent((std::istreambuf_iterator<char>(jsFile)),
                                std::istreambuf_iterator<char>());
        if (jsCtx->executeScript(newContent, currentScriptPath.string())) {
            std::cout << "Reloaded: " << currentScriptPath.filename() << "\n";
            return true;
        }
        return false;
    };

    // Event handling
    window->setEventCallback([&](const mgfx::Event& event) {
        // Stop Csound immediately on quit to prevent shutdown hang
        if (event.type == mgfx::Event::Type::Quit ||
            event.type == mgfx::Event::Type::WindowCloseRequested) {
            csound.stop();
        }

        // Pass to JS
        jsCtx->dispatchEvent(event);

        // Hot reload on Ctrl+R
        bool hasCtrlOrCmd = !!(event.key.mod & mgfx::KeyMod::Ctrl) ||
                           !!(event.key.mod & mgfx::KeyMod::Gui);
        if (event.type == mgfx::Event::Type::KeyDown &&
            event.key.keycode == 'r' && hasCtrlOrCmd) {
            reloadScript();
        }

        // Quit on Escape (keycode 27 = Escape)
        if (event.type == mgfx::Event::Type::KeyDown &&
            event.key.keycode == 27) {
            csound.stop();
            ctx->quit();
        }
    });

    // For offline mode, we need to track timing differently
    uint64_t frameCount = 0;
    double accumulatedSamples = 0;
    const double samplesPerFrame = static_cast<double>(csound.sampleRate()) / fps;

    // Audio buffer for offline rendering
    std::vector<float> allAudioSamples;

    // Start time for real-time mode
    auto startTime = std::chrono::steady_clock::now();

#ifdef MGFX_HAS_GRAPHITE
    // Set up Skia render callback
    window->setSkiaRenderCallback([&](SkCanvas* skCanvas) {
        double timestamp;

        if (offlineMode) {
            // Offline mode: synthetic timestamp based on frame count
            timestamp = (static_cast<double>(frameCount) / fps) * 1000.0;  // ms

            // Advance Csound to fill this frame's worth of audio
            double targetSamples = (frameCount + 1) * samplesPerFrame;

            while (accumulatedSamples < targetSamples && !csound.finished()) {
                if (!csound.performKsmps()) break;
                accumulatedSamples += csound.ksmps();

                // Get audio output and accumulate
                const MYFLT* buf = csound.getOutputBuffer();
                uint32_t ks = csound.ksmps();
                uint32_t nc = csound.numChannels();
                for (uint32_t i = 0; i < ks * nc; i++) {
                    allAudioSamples.push_back(static_cast<float>(buf[i]));
                }

                // Update control channels in AudioDataBridge
                float ctrl[8] = {0};
                ctrl[0] = static_cast<float>(csound.getControlChannel("envelope"));
                ctrl[1] = static_cast<float>(csound.getControlChannel("frequency"));
                ctrl[2] = static_cast<float>(csound.getControlChannel("beat"));
                audioBridge.writeCustom(ctrl, 8);

                // Update waveform (mono mixdown for visualization)
                std::vector<float> mono(ks);
                for (uint32_t i = 0; i < ks; i++) {
                    mono[i] = 0;
                    for (uint32_t c = 0; c < nc; c++) {
                        mono[i] += static_cast<float>(buf[i * nc + c]);
                    }
                    mono[i] /= nc;
                }
                audioBridge.writeWaveform(mono.data(), mono.size(), 0);
                audioBridge.swapBuffers();
            }

            frameCount++;
        } else {
            // Real-time mode: use wall-clock time
            auto now = std::chrono::steady_clock::now();
            timestamp = std::chrono::duration<double, std::milli>(now - startTime).count();

            // Swap buffers here (render thread) so JS sees the latest audio data
            // The audio callback writes continuously but doesn't swap
            audioBridge.swapBuffers();
        }

        // Apply HiDPI scaling
        float displayScale = window->displayScale();
        float actualRatio = static_cast<float>(window->pixelWidth()) / window->width();
        float scale = (actualRatio > 1.01f) ? displayScale : 1.0f;
        skCanvas->save();
        skCanvas->scale(scale, scale);

        // Create Canvas2D wrapper
        mgfx::Canvas2D canvas(skCanvas);
        jsCtx->setCurrentCanvas(&canvas);

        // Process JavaScript timers and animation frame callbacks
        jsCtx->processTimers();
        jsCtx->processAnimationFrame(timestamp);

        jsCtx->setCurrentCanvas(nullptr);
        skCanvas->restore();
    });
#endif

    // For real-time mode, start Csound audio thread
    if (!offlineMode) {
        // Set up audio callback to update the bridge
        csound.setAudioCallback([&](const float* output, size_t frames, int channels) {
            // Update control channels
            float ctrl[8] = {0};
            ctrl[0] = static_cast<float>(csound.getControlChannel("envelope"));
            ctrl[1] = static_cast<float>(csound.getControlChannel("frequency"));
            ctrl[2] = static_cast<float>(csound.getControlChannel("beat"));
            audioBridge.writeCustom(ctrl, 8);

            // Update waveform (mono mixdown)
            std::vector<float> mono(frames);
            for (size_t i = 0; i < frames; i++) {
                mono[i] = 0;
                for (int c = 0; c < channels; c++) {
                    mono[i] += output[i * channels + c];
                }
                mono[i] /= channels;
            }
            audioBridge.writeWaveform(mono.data(), mono.size(), 0);
            // Don't swap here - let render thread swap for consistent reads
        });

        if (!csound.start()) {
            std::cerr << "Failed to start Csound real-time audio: " << csound.lastError() << "\n";
            return 1;
        }

        // Reset signal handlers to default after Csound starts
        // (Csound installs its own handlers that prevent clean quit)
        std::signal(SIGINT, SIG_DFL);
        std::signal(SIGTERM, SIG_DFL);
    }

    // For offline mode with video output, we need to handle audio separately
    if (offlineMode && !runOptions.videoPath.empty()) {
        // Calculate total frames based on score duration
        double duration = 30.0;  // Default 30 seconds
        if (args.wasProvided("frames") && runOptions.maxFrames > 0) {
            duration = static_cast<double>(runOptions.maxFrames) / fps;
        }
        runOptions.maxFrames = static_cast<int>(duration * fps);

        std::cout << "Rendering " << runOptions.maxFrames << " frames ("
                  << duration << " seconds) at " << fps << " fps\n";
    }

    // Run the event loop
    ctx->run(runOptions);

    // For offline mode, save the audio and mux with video
    if (offlineMode && !allAudioSamples.empty() && !runOptions.videoPath.empty()) {
        std::string audioPath = "/tmp/csound_mgfx_audio.wav";
        if (writeAudioToFile(audioPath, allAudioSamples, csound.sampleRate(), csound.numChannels())) {
            std::cout << "Audio saved to: " << audioPath << "\n";
            std::cout << "To mux audio with video, run:\n";
            std::cout << "  ffmpeg -i " << runOptions.videoPath
                      << " -i " << audioPath
                      << " -c:v copy -c:a aac -shortest output_with_audio.mp4\n";
        }
    }

    // Clean up
    csound.stop();

    return 0;
#endif
}
