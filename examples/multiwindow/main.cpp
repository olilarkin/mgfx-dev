#include "multiwindow_demo.h"
#ifdef MGFX_HAS_IMGUI
#include <imgui.h>
#endif

int main(int argc, char* argv[]) {
    (void)argc;
    (void)argv;

    mgfx::Config config;
    config.title = "MGFX Multi-Window Demo";
    config.width = 640;
    config.height = 480;
#ifdef MGFX_HAS_IMGUI
    config.enableImGui = true;
#endif

    mgfx::Context ctx(config);
    auto* window = ctx.windows()[0];
    MultiWindowDemo demo(ctx);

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

    ctx.run();

    return 0;
}
