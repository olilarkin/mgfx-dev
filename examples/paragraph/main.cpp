#include "paragraph_demo.h"
#include <mgfx/mgfx_resources.h>
#include "example_app.h"

int main(int argc, char* argv[]) {
    mgfx::ArgParser args("paragraph_demo", "Rich text paragraph layout");
    if (!args.parse(argc, argv)) return args.help() ? 0 : 1;

    args.applyTheme();

    mgfx::Config config;
    config.title = "MGFX Paragraph Demo";
    config.width = 900;
    config.height = 700;
    config.resizable = true;
    args.applyToConfig(config);

    auto ctx = mgfx::Context::Create(config);
    if (!ctx) return 1;

    // ResourceManager loads embedded fonts, with filesystem fallback
    mgfx::ResourceManager resources("examples/paragraph/fonts");
    ParagraphDemo demo(*ctx, resources);

    ctx->run(args.toRunOptions());

    return 0;
}
