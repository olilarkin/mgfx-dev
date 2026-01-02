#include "skia_demo.h"

int main(int argc, char* argv[]) {
    (void)argc;
    (void)argv;

    mgfx::Config config;
    config.title = "MGFX Skia Demo";
    config.width = SkiaDemo::kWidth;
    config.height = SkiaDemo::kHeight;

    mgfx::Context ctx(config);
    SkiaDemo demo(ctx);

    ctx.setRenderCallback([&](WGPURenderPassEncoder encoder) {
        demo.onRender(encoder);
    });

    ctx.setEventCallback([&](const mgfx::Event& event) {
        demo.onEvent(event);
    });

    ctx.run();

    return 0;
}
