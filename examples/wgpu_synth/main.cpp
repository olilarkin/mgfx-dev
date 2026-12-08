#include "example_app.h"
#include "wgpu_synth.h"
#include <chrono>
#include <functional>
#include <memory>

#ifdef MGFX_HAS_RTSAN
#include <rtsan_standalone/rtsan_standalone.h>
#endif

int main(int argc, char* argv[]) {
#ifdef MGFX_HAS_RTSAN
    __rtsan::Initialize();
#endif
    mgfx::ArgParser args("wgpu_synth", "GPU Autoharp - Chord-based string instrument with WebGPU compute");

    if (!args.parse(argc, argv)) {
        return args.help() ? 0 : 1;
    }

    // Create config
    mgfx::Config config;
    config.title = "GPU Autoharp";
    config.width = 1024;
    config.height = 700;  // Taller to fit more strings
    config.enableImGui = true;
    args.applyToConfig(config);

    // Create context and window
    auto ctx = mgfx::Context::Create(config);
    if (!ctx) return 1;

    auto* window = ctx->windows().empty() ? nullptr : ctx->windows()[0];
    if (!window) return 1;

    // Create the demo
    auto demo = std::make_unique<mgfx::GPUAudioSynthDemo>(*ctx, window);

    // Store last frame time for delta calculation
    auto lastTime = std::chrono::steady_clock::now();

    auto updateDemo = [&demo, &lastTime]() {
        // Calculate delta time
        auto now = std::chrono::steady_clock::now();
        float dt = std::chrono::duration<float>(now - lastTime).count();
        lastTime = now;
        demo->update(dt);
    };

#ifdef __EMSCRIPTEN__
    // The synthesizer's audio is read back from the GPU with a blocking wait, and
    // in a browser the frame's canvas texture does not outlive a wait: the update
    // runs ahead of the frame, as a queued update that queues itself again.
    std::function<void()> updateBeforeFrame = [&]() {
        updateDemo();
        ctx->postUpdate(updateBeforeFrame);
    };
    ctx->postUpdate(updateBeforeFrame);
#endif

    // Set up callbacks
    window->setSkiaRenderCallback([&demo, &window, &updateDemo](SkCanvas* canvas) {
        // Update and render (use pixel dimensions for high DPI)
#ifdef __EMSCRIPTEN__
        (void)updateDemo;
#else
        updateDemo();
#endif
        demo->render(canvas, window->pixelWidth(), window->pixelHeight());
    });

    window->setImGuiCallback([&demo]() {
        demo->renderImGui();
    });

    window->setEventCallback([&demo](const mgfx::Event& event) {
        using Type = mgfx::Event::Type;
        if (event.type == Type::MouseButtonDown && event.button.button == 1) {
            demo->onMouseDown(event.button.x, event.button.y);
        } else if (event.type == Type::MouseMotion) {
            demo->onMouseMove(event.motion.x, event.motion.y);
        } else if (event.type == Type::MouseButtonUp && event.button.button == 1) {
            demo->onMouseUp(event.button.x, event.button.y);
        }
    });

    // Run
    args.startTracing();
    ctx->run(args.toRunOptions());
    args.stopTracing();

    return 0;
}
