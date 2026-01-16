#include "postprocess_demo.h"
#include "example_app.h"

#ifdef MGFX_HAS_IMGUI
#include <imgui.h>
#endif

int main(int argc, char* argv[]) {
    mgfx::ArgParser args("postprocess_demo", "Post-processing effects demo");
    if (!args.parse(argc, argv)) return args.help() ? 0 : 1;

    mgfx::Config config;
    config.title = "MGFX Post-Processing Demo";
    config.width = 1024;
    config.height = 768;
    config.resizable = true;
#ifdef MGFX_HAS_IMGUI
    config.enableImGui = true;
#endif
    args.applyToConfig(config);

    args.startTracing();

    auto ctx = mgfx::Context::Create(config);
    if (!ctx) return 1;

    PostProcessDemo demo(*ctx);

#ifdef MGFX_HAS_IMGUI
    auto* window = ctx->windows()[0];
    window->setImGuiCallback([&]() {
        demo.onImGui();
    });
#endif

    ctx->run(args.toRunOptions());

    args.stopTracing();
    return 0;
}
