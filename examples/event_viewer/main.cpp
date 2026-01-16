#include "event_viewer.h"
#include "example_app.h"

#ifdef MGFX_HAS_IMGUI
#include <imgui.h>
#endif

int main(int argc, char* argv[]) {
    mgfx::ArgParser args("event_viewer", "Event debugging and testing");
    if (!args.parse(argc, argv)) return args.help() ? 0 : 1;

    mgfx::Config config;
    config.title = "MGFX Event Viewer";
    config.width = 800;
    config.height = 600;
#ifdef MGFX_HAS_IMGUI
    config.enableImGui = true;
#endif
    args.applyToConfig(config);

    auto ctx = mgfx::Context::Create(config);
    if (!ctx) return 1;

    auto* window = ctx->windows()[0];
    EventViewer viewer(*ctx);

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

    ctx->run(args.toRunOptions());

    return 0;
}
