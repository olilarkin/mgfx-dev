#include "event_viewer.h"

int main(int argc, char* argv[]) {
    (void)argc;
    (void)argv;

    mgfx::Config config;
    config.title = "MGFX Event Viewer";
    config.width = 640;
    config.height = 480;

    mgfx::Context ctx(config);
    EventViewer viewer(ctx);

    ctx.setRenderCallback([&](WGPURenderPassEncoder encoder) {
        viewer.onRender(encoder);
    });

    ctx.setEventCallback([&](const mgfx::Event& event) {
        viewer.onEvent(event);
    });

    ctx.run();

    return 0;
}
