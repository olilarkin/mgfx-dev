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
    config.title = "WebGPU Example Browser";
    config.width = 1024;
    config.height = 768;
    config.enableImGui = true;

    // Apply CLI overrides
    mgfx::applyArgsToConfig(args, config);

    mgfx::Context ctx(config);
    ExampleBrowser browser(ctx);

    // Select example by name if specified
    if (!exampleName.empty()) {
        if (!browser.selectExampleByName(exampleName)) {
            fprintf(stderr, "Warning: Example '%s' not found\n", exampleName.c_str());
        }
    }

    ctx.setRenderCallback([&](WGPURenderPassEncoder encoder) {
        browser.onRender(encoder);
    });

    ctx.setEventCallback([&](const mgfx::Event& event) {
        browser.onEvent(event);
    });

    ctx.setImGuiCallback([&]() {
        browser.onImGui();
    });

    ctx.run(mgfx::toRunOptions(args));

    return 0;
}
