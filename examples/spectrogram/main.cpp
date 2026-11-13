#include "spectrogram.h"
#include "example_app.h"

#include <SDL3/SDL_log.h>
#include <chrono>

#ifdef MGFX_HAS_RTSAN
#include <rtsan_standalone/rtsan_standalone.h>
#endif

int main(int argc, char* argv[]) {
#ifdef MGFX_HAS_RTSAN
    __rtsan::Initialize();
#endif
    // Parse command line
    mgfx::ArgParser args("spectrogram_demo", "Audio Spectrogram Visualization");
    bool fftMode = false;
    bool reassign = false;
    args.addFlag("fft", '\0', "Start in FFT analyzer mode", &fftMode);
    args.addFlag("reassign", '\0', "Start in FFT mode with time-frequency reassignment", &reassign);
    if (!args.parse(argc, argv)) return args.help() ? 0 : 1;

    // Window config
    mgfx::Config config;
    config.title = "Spectrogram";
    config.width = 1024;
    config.height = 768;
    config.resizable = true;
    config.enableImGui = true;
    args.applyToConfig(config);

    auto ctx = mgfx::Context::Create(config);
    if (!ctx) {
        SDL_Log("Failed to create context");
        return 1;
    }

    auto* window = ctx->windows()[0];

    // Create spectrogram
    Spectrogram spectrogram(*ctx);
    if (fftMode || reassign) {
        spectrogram.setFFTMode(reassign);
    }

    // Track time for delta calculation
    auto lastTime = std::chrono::high_resolution_clock::now();

    // Set up callbacks
    window->setRenderCallback([&](WGPURenderPassEncoder encoder) {
        // Calculate delta time
        auto now = std::chrono::high_resolution_clock::now();
        float dt = std::chrono::duration<float>(now - lastTime).count();
        lastTime = now;

        // Update spectrogram
        spectrogram.onUpdate(dt);

        // Render
        spectrogram.onRender(encoder);
    });

    window->setImGuiCallback([&]() {
        spectrogram.onImGui();
    });

    window->setEventCallback([&](const mgfx::Event& event) {
        spectrogram.onEvent(event);
    });

    ctx->run(args.toRunOptions());

    return 0;
}
