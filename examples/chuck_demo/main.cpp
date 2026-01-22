/**
 * @file main.cpp
 * @brief Chuck audio synthesis demo with beat-synced visuals
 *
 * Demonstrates Chuck integration for real-time audio synthesis
 * with visual effects that respond to beat/tempo data from Chuck.
 *
 * Features:
 * - Real-time Chuck audio synthesis
 * - Beat-synced visual effects using Chuck global variables
 * - Offline rendering for video production
 *
 * Usage:
 *   ./chuck_demo                          # Real-time playback
 *   ./chuck_demo --script path/to/file.ck # Load custom Chuck script
 *   ./chuck_demo --video out.mp4 --audio out.wav --frames 600  # Offline render
 */

#include "example_app.h"
#include <mgfx.h>

#ifdef MGFX_HAS_CHUCK
#include <mgfx_chuck.h>
#endif

#ifdef MGFX_HAS_GRAPHITE
#include "include/core/SkCanvas.h"
#include "include/core/SkPaint.h"
#include "include/core/SkPath.h"
#include "include/effects/SkGradientShader.h"
#endif

#include <cmath>
#include <iostream>

// Default Chuck code for audio synthesis with beat sync
static const char* DEFAULT_CHUCK_CODE = R"(
// Beat-synced audio synthesis
// Global variables for visual sync
global float gBPM;
global float gBeat;
global int gBar;
global float gPhase;
global float gFreq;

// Set tempo
120.0 => gBPM;
gBPM / 60.0 => float beatsPerSecond;
second / beatsPerSecond => dur beatDur;

// Create synth
SinOsc sine => ADSR env => dac;
env.set(10::ms, 50::ms, 0.3, 100::ms);

// Bass frequencies (C minor pentatonic)
[130.81, 155.56, 174.61, 196.0, 233.08] @=> float bassNotes[];

// Main loop
0 => int beatCount;
while (true) {
    // Update sync globals
    (beatCount % 4) => int beatInBar;
    beatInBar => gBeat;
    beatCount / 4 => gBar;

    // Select note based on bar
    bassNotes[gBar % bassNotes.size()] => float freq;
    freq => gFreq;
    freq => sine.freq;

    // Trigger note on beat
    env.keyOn();

    // Animate phase within beat
    now => time beatStart;
    while (now < beatStart + beatDur) {
        (now - beatStart) / beatDur => gPhase;
        1::ms => now;
    }

    env.keyOff();
    beatCount++;
}
)";

int main(int argc, char* argv[]) {
    mgfx::ArgParser args("chuck_demo", "Chuck audio synthesis with beat-synced visuals");

    // Add custom arguments
    std::string scriptPath;
    args.addString("script", 's', "Chuck script file to load", &scriptPath);

    if (!args.parse(argc, argv)) {
        return args.help() ? 0 : 1;
    }

#ifndef MGFX_HAS_CHUCK
    std::cerr << "Chuck support not enabled. Rebuild with -DMGFX_ENABLE_CHUCK=ON" << std::endl;
    return 1;
#else

    // Determine if we're doing offline rendering
    bool offline = !args.screenshot().empty() || args.frames() > 0;

    // Create Chuck engine
    mgfx::ChuckConfig chuckConfig;
    chuckConfig.sampleRate = 44100;
    chuckConfig.outputChannels = 2;
    chuckConfig.realtime = !offline;

    mgfx::Chuck chuck(chuckConfig);
    if (!chuck.isValid()) {
        std::cerr << "Failed to initialize Chuck: " << chuck.lastError() << std::endl;
        return 1;
    }

    // Compile Chuck code
    bool compiled = false;
    if (!scriptPath.empty()) {
        compiled = chuck.compileFile(scriptPath);
        if (!compiled) {
            std::cerr << "Failed to compile " << scriptPath << ": " << chuck.lastError() << std::endl;
        }
    }
    if (!compiled) {
        compiled = chuck.compileCode(DEFAULT_CHUCK_CODE);
        if (!compiled) {
            std::cerr << "Failed to compile default Chuck code: " << chuck.lastError() << std::endl;
            return 1;
        }
    }

    // Start real-time audio if not offline
    if (!offline) {
        if (!chuck.start()) {
            std::cerr << "Failed to start audio: " << chuck.lastError() << std::endl;
            return 1;
        }
    }

    // Audio writer for offline mode
    std::unique_ptr<mgfx::ChuckAudioWriter> audioWriter;
    mgfx::RunOptions runOpts = args.toRunOptions();
    if (offline && !runOpts.audioPath.empty()) {
        audioWriter = std::make_unique<mgfx::ChuckAudioWriter>(
            runOpts.audioPath, chuck.sampleRate(), chuck.outputChannels());
        if (!audioWriter->isValid()) {
            std::cerr << "Failed to create audio writer" << std::endl;
            return 1;
        }
    }

    // Create context and window
    mgfx::Config config;
    config.title = "Chuck Demo";
    config.width = 800;
    config.height = 600;
    args.applyToConfig(config);

    auto ctx = mgfx::Context::Create(config);
    if (!ctx) {
        std::cerr << "Failed to create context" << std::endl;
        return 1;
    }
    auto* window = ctx->windows()[0];

#ifdef MGFX_HAS_GRAPHITE
    window->setSkiaRenderCallback([&](SkCanvas* canvas) {
        // Get sync data
        const auto& sync = chuck.syncData();
        float beat = sync.beat.load();
        float phase = sync.phase.load();
        float bpm = sync.bpm.load();
        int bar = sync.bar.load();

        // Clear background
        canvas->clear(SkColorSetARGB(255, 20, 20, 30));

        // Scale for high DPI displays
        float scale = static_cast<float>(window->pixelWidth()) / static_cast<float>(window->width());
        canvas->save();
        canvas->scale(scale, scale);

        int width = window->width();
        int height = window->height();
        float cx = static_cast<float>(width) / 2.0f;
        float cy = static_cast<float>(height) / 2.0f;

        // Beat pulse effect
        float pulse = std::pow(1.0f - phase, 3.0f);

        // Draw beat indicator circles
        SkPaint circlePaint;
        circlePaint.setAntiAlias(true);

        for (int i = 0; i < 4; ++i) {
            float angle = static_cast<float>(i) * 3.14159f / 2.0f - 3.14159f / 2.0f;
            float dist = 150.0f;
            float x = cx + std::cos(angle) * dist;
            float y = cy + std::sin(angle) * dist;

            float radius = 30.0f;
            if (static_cast<int>(beat) == i) {
                radius += pulse * 20.0f;
                circlePaint.setColor(SkColorSetARGB(255, 255, 100, 100));
            } else {
                circlePaint.setColor(SkColorSetARGB(180, 100, 100, 150));
            }

            canvas->drawCircle(x, y, radius, circlePaint);
        }

        // Center pulsing circle
        float centerRadius = 50.0f + pulse * 50.0f;
        SkColor colors[] = {
            SkColorSetARGB(255, 100, 150, 255),
            SkColorSetARGB(0, 100, 150, 255)
        };
        SkPoint pts[2] = {
            {cx, cy - centerRadius},
            {cx, cy + centerRadius}
        };
        circlePaint.setShader(SkGradientShader::MakeLinear(pts, colors, nullptr, 2, SkTileMode::kClamp));
        canvas->drawCircle(cx, cy, centerRadius, circlePaint);
        circlePaint.setShader(nullptr);

        // Draw waveform-like bars
        SkPaint barPaint;
        barPaint.setAntiAlias(true);
        barPaint.setColor(SkColorSetARGB(200, 150, 200, 255));

        int numBars = 32;
        float barWidth = static_cast<float>(width) / static_cast<float>(numBars) * 0.8f;
        float barSpacing = static_cast<float>(width) / static_cast<float>(numBars);
        float maxBarHeight = static_cast<float>(height) * 0.3f;

        for (int i = 0; i < numBars; ++i) {
            float t = static_cast<float>(i) / static_cast<float>(numBars);
            float wave = std::sin(t * 3.14159f * 4.0f + phase * 3.14159f * 2.0f + bar * 0.5f);
            float barHeight = (0.3f + 0.7f * std::abs(wave)) * maxBarHeight * (0.5f + 0.5f * pulse);

            float x = static_cast<float>(i) * barSpacing + (barSpacing - barWidth) / 2.0f;
            float y = static_cast<float>(height) - 50.0f - barHeight;

            canvas->drawRect(SkRect::MakeXYWH(x, y, barWidth, barHeight), barPaint);
        }

        // Draw info text
        SkPaint textPaint;
        textPaint.setColor(SkColorSetARGB(255, 200, 200, 200));
        textPaint.setAntiAlias(true);

        char info[128];
        snprintf(info, sizeof(info), "BPM: %.0f  Bar: %d  Beat: %.0f", bpm, bar + 1, beat + 1);
        // Note: For proper text rendering, use SkParagraph or SkFont

        // Restore canvas state (undo DPI scaling)
        canvas->restore();

        // Offline: advance audio
        if (offline) {
            auto audio = chuck.advanceFrame(runOpts.videoFPS);
            if (audioWriter && !audio.empty()) {
                audioWriter->write(audio);
            }
        }
    });
#else
    // Fallback raw WebGPU rendering
    window->setRenderCallback([&](WGPURenderPassEncoder /*encoder*/) {
        // Minimal rendering without Skia
        if (offline) {
            auto audio = chuck.advanceFrame(runOpts.videoFPS);
            if (audioWriter && !audio.empty()) {
                audioWriter->write(audio);
            }
        }
    });
#endif

    // Run
    ctx->run(runOpts);

    // Cleanup
    chuck.stop();
    if (audioWriter) {
        audioWriter->close();
    }

    return 0;
#endif // MGFX_HAS_CHUCK
}
