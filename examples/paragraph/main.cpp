#include "paragraph_demo.h"

int main(int argc, char* argv[]) {
    (void)argc;
    (void)argv;

    mgfx::Config config;
    config.title = "MGFX Paragraph Demo";
    config.width = 900;
    config.height = 700;
    config.resizable = true;

    mgfx::Context ctx(config);
    ParagraphDemo demo(ctx);

    ctx.run();

    return 0;
}
