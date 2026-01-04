// Audio Visualization Example
//
// Demonstrates the AudioDataBridge for sharing audio data with JavaScript.
// Uses simulated audio (sine waves) since this is a standalone example.
// In a real plugin, you would call bridge.writeFFT/writeWaveform from your
// audio processing callback.

#include <mgfx.h>

#ifdef MGFX_HAS_JS
#include <mgfx_js.h>
#include <mgfx_audio.h>
#include <mgfx_canvas.h>
#include <include/core/SkCanvas.h>
#endif

#include <iostream>
#include <filesystem>
#include <chrono>
#include <cmath>
#include <thread>
#include <atomic>
#include <vector>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

void printUsage(const char* progName) {
    std::cerr << "Usage: " << progName << " [options] [script.js]\n";
    std::cerr << "\nOptions:\n";
    std::cerr << "  -w, --width <N>   Window width (default: 800)\n";
    std::cerr << "  -h, --height <N>  Window height (default: 600)\n";
    std::cerr << "  --help            Show this help message\n";
    std::cerr << "\nExamples:\n";
    std::cerr << "  " << progName << "\n";
    std::cerr << "  " << progName << " scripts/custom_viz.js\n";
}

#ifdef MGFX_HAS_JS

// Simulated audio generator (runs in separate thread like a real audio callback)
class SimulatedAudioSource {
public:
    SimulatedAudioSource(mgfx::AudioDataBridge& bridge)
        : bridge_(bridge)
        , running_(false)
        , sampleRate_(44100.0)
        , phase_{0.0, 0.0}
    {
    }

    void start() {
        running_ = true;
        thread_ = std::thread(&SimulatedAudioSource::audioThread, this);
    }

    void stop() {
        running_ = false;
        if (thread_.joinable())
            thread_.join();
    }

    ~SimulatedAudioSource() {
        stop();
    }

private:
    void audioThread() {
        const size_t blockSize = 256;
        const size_t fftSize = bridge_.fftSize();
        const size_t waveformSize = bridge_.waveformSize();

        std::vector<float> waveformL(waveformSize);
        std::vector<float> waveformR(waveformSize);
        std::vector<float> fftL(fftSize);
        std::vector<float> fftR(fftSize);

        // Frequencies for each channel (Hz)
        double freqL = 220.0;  // A3
        double freqR = 330.0;  // E4

        auto lastUpdate = std::chrono::steady_clock::now();

        while (running_) {
            auto now = std::chrono::steady_clock::now();
            double elapsed = std::chrono::duration<double>(now - lastUpdate).count();

            // Modulate frequencies slowly for visual interest
            double time = std::chrono::duration<double>(now.time_since_epoch()).count();
            freqL = 220.0 + 110.0 * std::sin(time * 0.5);
            freqR = 330.0 + 165.0 * std::sin(time * 0.7);

            // Generate waveform samples
            for (size_t i = 0; i < waveformSize; ++i) {
                double t = static_cast<double>(i) / sampleRate_;

                // Left: fundamental + harmonics
                waveformL[i] = static_cast<float>(
                    0.5 * std::sin(2.0 * M_PI * freqL * t + phase_[0]) +
                    0.3 * std::sin(4.0 * M_PI * freqL * t + phase_[0]) +
                    0.2 * std::sin(6.0 * M_PI * freqL * t + phase_[0])
                );

                // Right: slightly different character
                waveformR[i] = static_cast<float>(
                    0.6 * std::sin(2.0 * M_PI * freqR * t + phase_[1]) +
                    0.25 * std::sin(3.0 * M_PI * freqR * t + phase_[1]) +
                    0.15 * std::sin(5.0 * M_PI * freqR * t + phase_[1])
                );
            }

            // Update phases
            phase_[0] += 2.0 * M_PI * freqL * waveformSize / sampleRate_;
            phase_[1] += 2.0 * M_PI * freqR * waveformSize / sampleRate_;

            // Wrap phases
            if (phase_[0] > 2.0 * M_PI) phase_[0] -= 2.0 * M_PI;
            if (phase_[1] > 2.0 * M_PI) phase_[1] -= 2.0 * M_PI;

            // Generate fake FFT (just for visualization - peaks at fundamental and harmonics)
            std::fill(fftL.begin(), fftL.end(), 0.0f);
            std::fill(fftR.begin(), fftR.end(), 0.0f);

            // Add frequency peaks with some smoothing
            auto addPeak = [&](std::vector<float>& fft, double freq, float amplitude) {
                int bin = static_cast<int>(freq * fftSize / sampleRate_);
                if (bin >= 0 && bin < static_cast<int>(fftSize)) {
                    fft[bin] = std::max(fft[bin], amplitude);
                    // Add some spread
                    if (bin > 0) fft[bin - 1] = std::max(fft[bin - 1], amplitude * 0.5f);
                    if (bin < static_cast<int>(fftSize) - 1)
                        fft[bin + 1] = std::max(fft[bin + 1], amplitude * 0.5f);
                }
            };

            addPeak(fftL, freqL, 0.8f);
            addPeak(fftL, freqL * 2, 0.5f);
            addPeak(fftL, freqL * 3, 0.3f);

            addPeak(fftR, freqR, 0.7f);
            addPeak(fftR, freqR * 1.5f, 0.4f);
            addPeak(fftR, freqR * 2.5f, 0.2f);

            // Add some noise floor
            for (size_t i = 0; i < fftSize; ++i) {
                fftL[i] += 0.02f * static_cast<float>(rand()) / RAND_MAX;
                fftR[i] += 0.02f * static_cast<float>(rand()) / RAND_MAX;
            }

            // Write to bridge (lock-free)
            bridge_.writeWaveform(waveformL.data(), waveformSize, 0);
            bridge_.writeWaveform(waveformR.data(), waveformSize, 1);
            bridge_.writeFFT(fftL.data(), fftSize, 0);
            bridge_.writeFFT(fftR.data(), fftSize, 1);
            bridge_.swapBuffers();

            // Simulate ~60fps update rate
            std::this_thread::sleep_for(std::chrono::milliseconds(16));
        }
    }

    mgfx::AudioDataBridge& bridge_;
    std::atomic<bool> running_;
    std::thread thread_;
    double sampleRate_;
    double phase_[2];
};

#endif // MGFX_HAS_JS

int main(int argc, char* argv[]) {
#ifndef MGFX_HAS_JS
    std::cerr << "This example requires MGFX_ENABLE_JS to be enabled.\n";
    std::cerr << "Reconfigure with: cmake -B build -DMGFX_ENABLE_JS=ON\n";
    return 1;
#else
    // Parse command line arguments
    std::filesystem::path scriptPath = "scripts/main.js";
    int windowWidth = 800;
    int windowHeight = 600;

    for (int i = 1; i < argc; i++) {
        std::string arg = argv[i];

        if (arg == "--help") {
            printUsage(argv[0]);
            return 0;
        } else if ((arg == "-w" || arg == "--width") && i + 1 < argc) {
            windowWidth = std::atoi(argv[++i]);
        } else if ((arg == "-h" || arg == "--height") && i + 1 < argc) {
            windowHeight = std::atoi(argv[++i]);
        } else if (arg[0] != '-') {
            scriptPath = arg;
        } else {
            std::cerr << "Unknown option: " << arg << "\n";
            printUsage(argv[0]);
            return 1;
        }
    }

    // Create MGFX context and window
    mgfx::Config config;
    config.title = "MGFX Audio Visualization Demo";
    config.width = windowWidth;
    config.height = windowHeight;
    config.resizable = true;

    mgfx::Context ctx(config);
    auto* window = ctx.primaryWindow();

    // Create audio data bridge
    mgfx::AudioBridgeConfig audioCfg;
    audioCfg.fftSize = 512;
    audioCfg.waveformSize = 256;
    audioCfg.numChannels = 2;
    mgfx::AudioDataBridge audioBridge(audioCfg);

    // Create JavaScript context for this window
    auto jsCtx = std::make_unique<mgfx::JsContext>(window);

    // Bind audio bridge to JavaScript (exposes 'audioData' global)
    audioBridge.bindToJS(*jsCtx, "audioData");

    // Resolve the script path and set base path for module resolution
    auto absoluteScriptPath = std::filesystem::absolute(scriptPath);
    auto basePath = absoluteScriptPath.parent_path();
    jsCtx->setBasePath(basePath);

    // Set error callback for JavaScript errors
    jsCtx->setErrorCallback([](const std::string& message, const std::string& stack) {
        std::cerr << "\n[JS Error] " << message << "\n";
        if (!stack.empty()) {
            std::cerr << stack << "\n";
        }
    });

    // Load the main module
    if (!jsCtx->loadModule(absoluteScriptPath.filename().string())) {
        std::cerr << "Failed to load JavaScript module: " << scriptPath << "\n";
        return 1;
    }

    std::cout << "Audio Visualization Demo\n";
    std::cout << "========================\n";
    std::cout << "Loaded: " << scriptPath << "\n";
    std::cout << "Audio bridge: " << audioCfg.fftSize << " FFT bins, "
              << audioCfg.waveformSize << " waveform samples, "
              << audioCfg.numChannels << " channels\n";
    std::cout << "Press 'R' to reload the script.\n";

    // Start simulated audio source
    SimulatedAudioSource audioSource(audioBridge);
    audioSource.start();

    // Set up event handling
    ctx.setEventCallback([&](const mgfx::Event& event) {
        // Pass events to JavaScript
        jsCtx->dispatchEvent(event);

        // Hot reload on 'R' key
        if (event.type == mgfx::Event::Type::KeyDown && event.key.keycode == 'r') {
            std::cout << "Reloading JavaScript...\n";
            jsCtx->reload();
            // Re-bind audio bridge after reload
            audioBridge.bindToJS(*jsCtx, "audioData");
            if (!jsCtx->loadModule(absoluteScriptPath.filename().string())) {
                std::cerr << "Reload failed!\n";
            } else {
                std::cout << "Reload successful.\n";
            }
        }
    });

    // Track animation time
    static auto startTime = std::chrono::steady_clock::now();

#ifdef MGFX_HAS_GRAPHITE
    // Set up Skia Canvas rendering callback
    ctx.setSkiaRenderCallback([&](SkCanvas* skCanvas) {
        // Apply HiDPI scaling so JS works in logical pixels
        float scale = window->displayScale();
        skCanvas->save();
        skCanvas->scale(scale, scale);

        // Create Canvas2D wrapper
        mgfx::Canvas2D canvas(skCanvas);

        // Set the canvas for JS to use
        jsCtx->setCurrentCanvas(&canvas);

        // Get current timestamp in milliseconds
        auto now = std::chrono::steady_clock::now();
        double timestamp = std::chrono::duration<double, std::milli>(now - startTime).count();

        // Process timers (setTimeout, setInterval)
        jsCtx->processTimers();

        // Call requestAnimationFrame callbacks
        jsCtx->processAnimationFrame(timestamp);

        // Clear canvas reference
        jsCtx->setCurrentCanvas(nullptr);

        // Restore canvas state (undo HiDPI scaling)
        skCanvas->restore();
    });
#else
    std::cerr << "Warning: MGFX_HAS_GRAPHITE not defined, Canvas2D rendering unavailable.\n";
#endif

    // Run the event loop
    ctx.run();

    // Stop audio source
    audioSource.stop();

    return 0;
#endif
}
