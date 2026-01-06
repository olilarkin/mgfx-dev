#include "paragraph_demo.h"
#include "mgfx_resources.h"

int main(int argc, char* argv[]) {
    (void)argc;
    (void)argv;

    mgfx::Config config;
    config.title = "MGFX Paragraph Demo";
    config.width = 900;
    config.height = 700;
    config.resizable = true;

    mgfx::Context ctx(config);

    // ResourceManager loads embedded fonts, with filesystem fallback
    mgfx::ResourceManager resources("examples/paragraph/fonts");
    ParagraphDemo demo(ctx, resources);

    ctx.run();

    return 0;
}
