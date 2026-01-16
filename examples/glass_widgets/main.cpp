#include "glass_widgets_demo.h"
#include "example_app.h"

int main(int argc, char* argv[]) {
    mgfx::ArgParser args("glass_widgets_demo", "Glass widgets shader demo");

    if (!args.parse(argc, argv)) return args.help() ? 0 : 1;

    args.startTracing();

    mgfx::Config config;
    config.title = "Glass Widgets";
    config.width = 600;
    config.height = 580;
    config.resizable = false;
    args.applyToConfig(config);

    auto ctx = mgfx::Context::Create(config);
    if (!ctx) return 1;

    GlassWidgetsDemo demo(*ctx);

    ctx->run(args.toRunOptions());

    args.stopTracing();

    return 0;
}
