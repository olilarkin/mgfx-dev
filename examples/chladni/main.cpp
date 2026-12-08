#include "example_app.h"
#include "chladni_demo.h"
#include <chrono>
#include <functional>
#include <memory>
#include <string>

#ifdef MGFX_HAS_RTSAN
#include <rtsan_standalone/rtsan_standalone.h>
#endif

int main(int argc, char* argv[]) {
#ifdef MGFX_HAS_RTSAN
    __rtsan::Initialize();
#endif
    mgfx::ArgParser args("chladni_demo", "Chladni Plate - GPU modal synthesis you can hear and see");

    bool tour = false;
    float driveFrequency = 0.0f;
    std::string wavPath;
    int preset = 0;
    args.addInt("preset", 'p', "Plate preset: 0 steel, 1 gong, 2 glass, 3 wood, 4 drum", &preset);
    args.addFlag("tour", '\0', "Step through the plate's resonances automatically", &tour);
    args.addFloat("drive", 'd', "Start with the driver on at this frequency (Hz)", &driveFrequency);
    args.addString("wav", '\0', "Record the synthesized audio to a WAV file", &wavPath);

    if (!args.parse(argc, argv)) {
        return args.help() ? 0 : 1;
    }

    mgfx::Config config;
    config.title = "Chladni Plate";
    config.width = 1200;
    config.height = 860;
    config.resizable = true;
    config.enableImGui = true;
    args.applyToConfig(config);

    auto ctx = mgfx::Context::Create(config);
    if (!ctx) return 1;

    auto* window = ctx->windows().empty() ? nullptr : ctx->windows()[0];
    if (!window) return 1;

    auto demo = std::make_unique<mgfx::ChladniDemo>(*ctx, window);
    demo->setWavPath(wavPath);
    demo->selectPreset(preset);
    if (driveFrequency > 0.0f) demo->startDrive(driveFrequency);
    if (tour) demo->setTour(true);

    auto lastTime = std::chrono::steady_clock::now();

    auto updateDemo = [&demo, &lastTime]() {
        auto now = std::chrono::steady_clock::now();
        float dt = std::chrono::duration<float>(now - lastTime).count();
        lastTime = now;
        demo->update(dt);
    };

#ifdef __EMSCRIPTEN__
    // The plate's audio is read back from the GPU with a blocking wait, and in a
    // browser the frame's canvas texture does not outlive a wait: the simulation
    // runs ahead of the frame, as a queued update that queues itself again.
    std::function<void()> updateBeforeFrame = [&]() {
        updateDemo();
        ctx->postUpdate(updateBeforeFrame);
    };
    ctx->postUpdate(updateBeforeFrame);
#endif

    // Skia runs first each frame: update the simulation, then draw everything
    // that sits behind the plate.
    window->setSkiaRenderCallback([&demo, window, &updateDemo](SkCanvas* canvas) {
#ifdef __EMSCRIPTEN__
        (void)updateDemo;
#else
        updateDemo();
#endif
        demo->renderSkia(canvas, window->pixelWidth(), window->pixelHeight());
    });

    // Then raw WebGPU draws the plate and the sand on top
    window->setRenderCallback([&demo](WGPURenderPassEncoder pass) {
        demo->renderGpu(pass);
    });

    window->setImGuiCallback([&demo]() {
        demo->renderImGui();
    });

    window->setEventCallback([&demo](const mgfx::Event& event) {
        demo->onEvent(event);
    });

    args.startTracing();
    ctx->run(args.toRunOptions());
    args.stopTracing();

    demo->finish();
    return 0;
}
