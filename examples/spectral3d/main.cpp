#include "spectral3d.h"
#include "example_app.h"

#include <SDL3/SDL_log.h>
#include <chrono>

#include "include/core/SkCanvas.h"
#include "include/core/SkImage.h"

#ifdef MGFX_HAS_RTSAN
#include <rtsan_standalone/rtsan_standalone.h>
#endif

int main(int argc, char* argv[]) {
#ifdef MGFX_HAS_RTSAN
    __rtsan::Initialize();
#endif
    // Parse command line
    mgfx::ArgParser args("spectral3d_demo", "3D Spectral Audio Visualizer");
    int vizMode = 1;  // Default to Bars3DHistory
    args.addInt("mode", 'm', "Visualization mode (0=Bars3D, 1=Bars3DHistory, 2=Waterfall, 3=WireframeMesh, 4=UnknownPleasures, 5=CircularSpectrum, 6=Oscilloscope3D, 7=SphereDeform, 8=Tunnel, 9=ParticleFountain, 10=TerrainFlythrough, 11=FrequencyRings, 12=Aurora)", &vizMode);
    if (!args.parse(argc, argv)) return args.help() ? 0 : 1;

    // Window config
    mgfx::Config config;
    config.title = "Spectral 3D";
    config.width = 1280;
    config.height = 800;
    config.resizable = true;
    config.enableImGui = true;
    args.applyToConfig(config);

    auto ctx = mgfx::Context::Create(config);
    if (!ctx) {
        SDL_Log("Failed to create context");
        return 1;
    }

    auto* window = ctx->windows()[0];

    // Create spectral 3D demo
    Spectral3D spectral3d(*ctx);

    // Set visualization mode from command line
    if (vizMode >= 0 && vizMode < static_cast<int>(VisualizationMode::COUNT)) {
        spectral3d.setVisualizationMode(static_cast<VisualizationMode>(vizMode));
    }

    // Track time for delta calculation
    auto lastTime = std::chrono::high_resolution_clock::now();

    // Set up callbacks
    window->setRenderCallback([&](WGPURenderPassEncoder encoder) {
        // Calculate delta time
        auto now = std::chrono::high_resolution_clock::now();
        float dt = std::chrono::duration<float>(now - lastTime).count();
        lastTime = now;

        // Update and render
        spectral3d.onUpdate(dt);
        spectral3d.onRender(encoder);
    });

    window->setSkiaRenderCallback([&](SkCanvas* canvas) {
        spectral3d.onSkiaRender(canvas);
    });

    window->setImGuiCallback([&]() {
        ImGui::Begin("Spectral 3D");
        spectral3d.onImGui();
        ImGui::End();
    });

    window->setEventCallback([&](const mgfx::Event& event) {
        spectral3d.onEvent(event);
    });

    ctx->run(args.toRunOptions());

    return 0;
}
