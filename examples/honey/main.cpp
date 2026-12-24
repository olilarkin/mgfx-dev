#include "example_app.h"
#include "honey_demo.h"

#include <algorithm>

int main(int argc, char* argv[]) {
    mgfx::ArgParser args("honey_demo", "Drag to pour honey. Right-drag to stir. Space pauses, "
                                       "P toggles the stream, 1-3 change viscosity, R resets, "
                                       "F toggles fullscreen, Esc quits.");
    int viscosity = 2;
    bool noPour = false;
    args.addInt("viscosity", '\0', "1 (runny), 2 (honey), or 3 (thick)", &viscosity);
    args.addFlag("no-pour", '\0', "Let the initial stream fall without replenishing it", &noPour);
    if (!args.parse(argc, argv))
        return args.help() ? 0 : 1;

    mgfx::Config config;
    config.title = "Honey";
    config.width = 1120;
    config.height = 760;
    args.applyToConfig(config);
    auto ctx = mgfx::Context::Create(config);
    if (!ctx || !ctx->windowCount())
        return 1;

    auto* window = ctx->windows().front();
    const bool capture = args.headless() || !args.screenshot().empty() || !args.video().empty();
    const int fps = args.videoFPS() > 0 ? args.videoFPS() : 60;
    HoneyDemo demo(*window, capture ? fps : 0, std::clamp(viscosity, 1, 3), !noPour);
    if (!demo.init())
        return 1;
    window->setRawWgpuRenderCallback(
        [&](WGPUTextureView target, WGPUCommandEncoder encoder) { demo.render(target, encoder); });
    window->setEventCallback([&](const mgfx::Event& event) { demo.onEvent(event); });
    ctx->run(args.toRunOptions());
    return 0;
}
