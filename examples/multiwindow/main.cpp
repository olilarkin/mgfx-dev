#include "multiwindow_demo.h"
#include "example_app.h"
#ifdef MGFX_HAS_IMGUI
#include <imgui.h>
#endif

int main(int argc, char* argv[]) {
    mgfx::ArgParser args("multiwindow_demo", "Multi-window support demo");
    if (!args.parse(argc, argv)) return args.help() ? 0 : 1;

    mgfx::Config config;
    config.title = "MGFX Multi-Window Demo";
    config.width = 640;
    config.height = 480;
#ifdef MGFX_HAS_IMGUI
    config.enableImGui = true;
#endif
    args.applyToConfig(config);

    auto ctx = mgfx::Context::Create(config);
    if (!ctx) return 1;

    auto* window = ctx->windows()[0];
    MultiWindowDemo demo(*ctx);

    window->setRenderCallback([&](WGPURenderPassEncoder encoder) {
        demo.onTriangleRender(encoder);
    });

#ifdef MGFX_HAS_IMGUI
    window->setImGuiCallback([&]() {
        demo.onImGui();
        demo.update();
    });
#else
    (void)window;
#endif

    ctx->run(args.toRunOptions());

    return 0;
}
