#include "markdown_demo.h"
#include "example_app.h"

int main(int argc, char* argv[]) {
    mgfx::ArgParser args("markdown_demo", "Markdown rendering with cmark and SkParagraph");
    if (!args.parse(argc, argv)) {
        return args.help() ? 0 : 1;
    }

    mgfx::Config config;
    config.title = "MGFX Markdown Demo";
    config.width = 900;
    config.height = 700;
    config.resizable = true;
    args.applyToConfig(config);

    auto ctx = mgfx::Context::Create(config);
    if (!ctx) return 1;

    // Set up resources - look for fonts in paragraph demo's font directory
    mgfx::ResourceManager resources("examples/paragraph/fonts");

    MarkdownDemo demo(*ctx, resources);
    ctx->run(args.toRunOptions());

    return 0;
}
