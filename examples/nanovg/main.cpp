#include "nanovg_demo.h"
#include "example_app.h"
#include <cstdio>

int main(int argc, char* argv[]) {
    // Parse command-line arguments
    mgfx::ExampleArgs args;
    if (!mgfx::parseArgs(argc, argv, args, "nanovg_demo")) {
        return args.help ? 0 : 1;
    }

    mgfx::Config config;
    config.title = "NanoVG WebGPU Demo";
    config.width = 1000;
    config.height = 600;
#ifdef MGFX_HAS_IMGUI
    config.enableImGui = true;
#endif

    // Apply CLI overrides
    mgfx::applyArgsToConfig(args, config);

    mgfx::Context ctx(config);
    auto* window = ctx.windows()[0];
    NanoVGDemo demo(ctx);

    window->setRenderCallback([&](WGPURenderPassEncoder encoder) {
        demo.onRender(encoder);
    });

    window->setEventCallback([&](const mgfx::Event& event) {
        demo.onEvent(event);
    });

#ifdef MGFX_HAS_IMGUI
    window->setImGuiCallback([&]() {
        demo.onImGui();
    });
#endif

    ctx.run(mgfx::toRunOptions(args));

    return 0;
}
