#include "nanovg_demo.h"
#include "example_app.h"
#include <cstdio>

int main(int argc, char* argv[]) {
    mgfx::ArgParser args("nanovg_demo", "NanoVG WebGPU backend demo");
    if (!args.parse(argc, argv)) return args.help() ? 0 : 1;

    mgfx::Config config;
    config.title = "NanoVG WebGPU Demo";
    config.width = 1000;
    config.height = 600;
#ifdef MGFX_HAS_IMGUI
    config.enableImGui = true;
#endif
    args.applyToConfig(config);

    auto ctx = mgfx::Context::Create(config);
    if (!ctx) return 1;

    auto* window = ctx->windows()[0];
    NanoVGDemo demo(*ctx);

    window->setRawWgpuRenderCallback([&](WGPUTextureView colorTarget, WGPUCommandEncoder encoder) {
        demo.onRawRender(colorTarget, encoder);
    });

    window->setEventCallback([&](const mgfx::Event& event) {
        demo.onEvent(event);
    });

#ifdef MGFX_HAS_IMGUI
    window->setImGuiCallback([&]() {
        demo.onImGui();
    });
#endif

    ctx->run(args.toRunOptions());

    return 0;
}
