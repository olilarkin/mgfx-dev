#include "triangle_demo.h"

int main(int argc, char* argv[]) {
    (void)argc;
    (void)argv;

    mgfx::Config config;
    config.title = "MGFX Triangle Demo";
    config.width = 640;
    config.height = 480;

    mgfx::Context ctx(config);
    TriangleDemo demo(ctx);

    ctx.setRenderCallback([&](WGPURenderPassEncoder encoder) {
        demo.onRender(encoder);
    });

    ctx.setEventCallback([&](const mgfx::Event& event) {
        demo.onEvent(event);
    });

    ctx.run();

    return 0;
}
