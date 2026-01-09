#include "wgpu_demo.h"
#include "example_app.h"
#include <cstdio>

int main(int argc, char* argv[]) {
    std::string exampleName;

    mgfx::ArgParser args("wgpu_demo", "WebGPU example browser");
    args.addString("example", 'e', "Select example by name", &exampleName);

    if (!args.parse(argc, argv)) return args.help() ? 0 : 1;

    mgfx::Config config;
    config.title = "WebGPU Demo";
    config.width = 1024;
    config.height = 768;
#ifdef MGFX_HAS_IMGUI
    config.enableImGui = true;
#endif
    args.applyToConfig(config);

    mgfx::Context ctx(config);
    auto* window = ctx.windows()[0];
    WgpuDemo demo(ctx);

    // Select example by name if specified
    if (!exampleName.empty()) {
        if (!demo.selectExampleByName(exampleName)) {
            fprintf(stderr, "Warning: Example '%s' not found\n", exampleName.c_str());
        }
    }

    window->setRenderCallback([&](WGPURenderPassEncoder encoder) {
        demo.onRender(encoder);
    });

    window->setEventCallback([&](const mgfx::Event& event) {
        demo.onEvent(event);
    });

#ifdef MGFX_HAS_IMGUI
    window->setImGuiCallback([&]() {
        demo.onImGui();
    });
#endif

    ctx.run(args.toRunOptions());

    return 0;
}
