#include "oscilloscope.h"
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
    mgfx::ArgParser args("oscilloscope_demo", "Analog Phosphor Oscilloscope");
    if (!args.parse(argc, argv)) return args.help() ? 0 : 1;

    // Window config
    mgfx::Config config;
    config.title = "Oscilloscope";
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

    // Create oscilloscope
    Oscilloscope scope(*ctx);

    // Track time for delta calculation
    auto lastTime = std::chrono::high_resolution_clock::now();

    // Set up callbacks
    window->setRenderCallback([&](WGPURenderPassEncoder encoder) {
        // Calculate delta time
        auto now = std::chrono::high_resolution_clock::now();
        float dt = std::chrono::duration<float>(now - lastTime).count();
        lastTime = now;

        // Update oscilloscope
        scope.onUpdate(dt);

        // Render
        scope.onRender(encoder);
    });

    window->setImGuiCallback([&]() {
        scope.onImGui();
    });

    window->setEventCallback([&](const mgfx::Event& event) {
        scope.onEvent(event);
    });

    ctx->run(args.toRunOptions());

    return 0;
}
