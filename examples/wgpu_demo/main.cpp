#include "wgpu_demo.h"
#include "example_app.h"
#include <cstdio>
#include <cstring>

int main(int argc, char* argv[]) {
    // Parse command-line arguments
    mgfx::ExampleArgs args;
    std::string exampleName;

    // Custom parsing for --example argument
    for (int i = 1; i < argc; ++i) {
        if ((strcmp(argv[i], "--example") == 0 || strcmp(argv[i], "-e") == 0) && i + 1 < argc) {
            exampleName = argv[++i];
        }
    }

    if (!mgfx::parseArgs(argc, argv, args, "wgpu_demo")) {
        return args.help ? 0 : 1;
    }

    mgfx::Config config;
    config.title = "WebGPU Demo";
    config.width = 1024;
    config.height = 768;
#ifdef MGFX_HAS_IMGUI
    config.enableImGui = true;
#endif

    // Apply CLI overrides
    mgfx::applyArgsToConfig(args, config);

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

    ctx.run(mgfx::toRunOptions(args));

    return 0;
}
