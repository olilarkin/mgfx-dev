#include "skia_demo.h"
#include "example_app.h"

#ifdef MGFX_HAS_IMGUI
#include <imgui.h>
#endif

int main(int argc, char* argv[]) {
    // Parse command-line arguments
    mgfx::ExampleArgs args;
    if (!mgfx::parseArgs(argc, argv, args, "skia_demo")) {
        return args.help ? 0 : 1;
    }

    mgfx::Config config;
    config.title = "MGFX Skia Graphite Demo";
    config.width = 800;
    config.height = 600;
    config.resizable = true;
#ifdef MGFX_HAS_IMGUI
    config.enableImGui = true;
#endif

    // Apply CLI overrides
    mgfx::applyArgsToConfig(args, config);

    mgfx::Context ctx(config);
    auto* window = ctx.windows()[0];
    SkiaDemo demo(ctx);

#ifdef MGFX_HAS_IMGUI
    bool showDemo = false;
    window->setImGuiCallback([&]() {
        ImGui::Begin("Skia Graphite Demo");
        ImGui::Text("FPS: %.1f", ImGui::GetIO().Framerate);
        ImGui::Text("Rendering with Skia Graphite + Dawn");
        ImGui::Checkbox("Show ImGui Demo", &showDemo);
        ImGui::End();
        if (showDemo) ImGui::ShowDemoWindow(&showDemo);
    });
#endif

    ctx.run(mgfx::toRunOptions(args));
    return 0;
}
