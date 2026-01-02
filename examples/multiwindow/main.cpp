#include "multiwindow_demo.h"
#include <imgui.h>

int main(int argc, char* argv[]) {
    (void)argc;
    (void)argv;

    mgfx::Config config;
    config.title = "MGFX Multi-Window Demo";
    config.width = 640;
    config.height = 480;
    config.enableImGui = true;

    mgfx::Context ctx(config);
    MultiWindowDemo demo(ctx);

    ctx.setRenderCallback([&](WGPURenderPassEncoder encoder) {
        demo.onTriangleRender(encoder);
    });

    ctx.setImGuiCallback([&]() {
        demo.onImGui();
        demo.update();
    });

    ctx.run();

    return 0;
}
