#include "example_browser.h"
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

    if (!mgfx::parseArgs(argc, argv, args, "example_browser")) {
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
    ExampleBrowser browser(ctx);

    // Select example by name if specified
    if (!exampleName.empty()) {
        if (!browser.selectExampleByName(exampleName)) {
            fprintf(stderr, "Warning: Example '%s' not found\n", exampleName.c_str());
        }
    }

    window->setRenderCallback([&](WGPURenderPassEncoder encoder) {
        browser.onRender(encoder);
    });

    window->setEventCallback([&](const mgfx::Event& event) {
        browser.onEvent(event);
    });

#ifdef MGFX_HAS_IMGUI
    window->setImGuiCallback([&]() {
        browser.onImGui();
    });
#endif

    ctx.run(mgfx::toRunOptions(args));

    return 0;
}
