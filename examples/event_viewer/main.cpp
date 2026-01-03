#include "event_viewer.h"

#ifdef MGFX_HAS_IMGUI
#include <imgui.h>
#endif

int main(int argc, char* argv[]) {
    (void)argc;
    (void)argv;

    mgfx::Config config;
    config.title = "MGFX Event Viewer";
    config.width = 800;
    config.height = 600;
#ifdef MGFX_HAS_IMGUI
    config.enableImGui = true;
#endif

    mgfx::Context ctx(config);
    auto* window = ctx.windows()[0];
    EventViewer viewer(ctx);

    window->setRenderCallback([&](WGPURenderPassEncoder encoder) {
        viewer.onRender(encoder);
    });

    window->setEventCallback([&](const mgfx::Event& event) {
        viewer.onEvent(event);
    });

#ifdef MGFX_HAS_IMGUI
    window->setImGuiCallback([&]() {
        viewer.onImGui();
    });
#endif

    ctx.run();

    return 0;
}
