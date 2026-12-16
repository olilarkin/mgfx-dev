// Aether: a 150-second choreography of 2,097,152 particles in ten scenes,
// with an original score synthesized at startup. Port of the Swift/Metal app.
// Original Aether (Swift, AppKit, Metal) by Ivan Fioravanti:
// https://github.com/ivanfioravanti/aether
#include "aether_demo.h"
#include "example_app.h"

#include <memory>

int main(int argc, char* argv[]) {
    mgfx::ArgParser args("aether_demo", "Aether: 2,097,152 interactive particles in a 150-second loop");
    float start = 0;
    bool mute = false, paused = false, immersive = false, fullscreen = false;
    args.addFloat("time", 't', "Start at this time in seconds (0-150)", &start);
    args.addFlag("mute", 'm', "Start without sound (skips synthesizing the score)", &mute);
    args.addFlag("paused", 'p', "Start with the choreography paused", &paused);
    args.addFlag("immersive", 'i', "Hide the controls", &immersive);
    args.addFlag("fullscreen", 'f', "Start in full screen", &fullscreen);
    if (!args.parse(argc, argv)) return args.help() ? 0 : 1;

    mgfx::Config config;
    config.title = "Aether";
    config.width = 1280;
    config.height = 720;
    config.resizable = true;
    args.applyToConfig(config);

    auto ctx = mgfx::Context::Create(config);
    if (!ctx) return 1;
    auto* window = ctx->windows().empty() ? nullptr : ctx->windows()[0];
    if (!window) return 1;

    // Offline output (screenshots, video) steps time by exactly one frame.
    const bool offline = !args.screenshot().empty() || !args.video().empty();
    aether::AetherDemo::Options options;
    options.start = start;
    options.muted = mute || offline || args.headless();
    options.paused = paused;
    options.immersive = immersive || !args.video().empty();
    options.fixedStep = offline;

    auto demo = std::make_unique<aether::AetherDemo>(*ctx, window, options);
    if (!demo->valid()) return 1;

    window->setSkiaRenderCallback([&demo](SkCanvas* canvas) { demo->render(canvas); });
    window->setEventCallback([&demo](const mgfx::Event& event) { demo->onEvent(event); });

    if (fullscreen) ctx->postUpdate([window]() { window->setFullscreen(true); });

    ctx->run(args.toRunOptions());
    demo.reset();
    return 0;
}
