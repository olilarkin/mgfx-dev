#include "canvas_demo.h"
#include "example_app.h"

#ifdef MGFX_HAS_IMGUI
#include <imgui.h>
#endif

int main(int argc, char* argv[]) {
    // Parse command-line arguments
    mgfx::ExampleArgs args;
    if (!mgfx::parseArgs(argc, argv, args, "canvas_demo")) {
        return args.help ? 0 : 1;
    }

    mgfx::Config config;
    config.title = "MGFX Canvas2D Demo";
    config.width = 800;
    config.height = 750;
    config.resizable = true;
#ifdef MGFX_HAS_IMGUI
    config.enableImGui = true;
#endif

    // Apply CLI overrides
    mgfx::applyArgsToConfig(args, config);

    mgfx::Context ctx(config);
    auto* window = ctx.windows()[0];
    CanvasDemo demo(ctx);

#ifdef MGFX_HAS_IMGUI
    window->setImGuiCallback([&]() {
        ImGui::Begin("Canvas2D Demo");
        ImGui::Text("FPS: %.1f", ImGui::GetIO().Framerate);
        ImGui::Text("HTML5 Canvas-like API using Skia");
        ImGui::End();
    });
#endif

    ctx.run(mgfx::toRunOptions(args));
    return 0;
}
