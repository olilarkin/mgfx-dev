#include "widget_library_demo.h"
#include "example_app.h"

#ifdef MGFX_HAS_IMGUI
#include <imgui.h>
#endif

int main(int argc, char* argv[]) {
    mgfx::ArgParser args("widget_library_demo", "MGFX Widget Library Demo");

    if (!args.parse(argc, argv)) return args.help() ? 0 : 1;

    mgfx::Config config;
    config.title = "MGFX Widget Library Demo";
    config.width = 1024;
    config.height = 768;
    config.resizable = true;
#ifdef MGFX_HAS_IMGUI
    config.enableImGui = true;
#endif
    args.applyToConfig(config);

    mgfx::Context ctx(config);
    auto* window = ctx.windows()[0];

    // Create widget library demo
    WidgetLibraryDemo demo(ctx);

    // Store original Skia callback and wrap it
    auto originalSkiaCallback = demo.getSkiaCallback();
    window->setSkiaRenderCallback([&](SkCanvas* canvas) {
        if (originalSkiaCallback) {
            originalSkiaCallback(canvas);
        }
    });

#ifdef MGFX_HAS_IMGUI
    window->setImGuiCallback([&]() {
        demo.drawStylePanel();
    });
#endif

    ctx.run(args.toRunOptions());
    return 0;
}
