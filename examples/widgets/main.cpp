#include "widget_demo.h"
#include "example_app.h"

#ifdef MGFX_HAS_IMGUI
#include <imgui.h>
#endif

int main(int argc, char* argv[]) {
    // Parse command-line arguments
    mgfx::ExampleArgs args;
    if (!mgfx::parseArgs(argc, argv, args, "widget_demo")) {
        return args.help ? 0 : 1;
    }

    mgfx::Config config;
    config.title = "MGFX Widget Demo";
    config.width = 800;
    config.height = 450;
    config.resizable = true;
#ifdef MGFX_HAS_IMGUI
    config.enableImGui = true;
#endif

    // Apply CLI overrides
    mgfx::applyArgsToConfig(args, config);

    mgfx::Context ctx(config);
    WidgetDemo demo(ctx);

#ifdef MGFX_HAS_IMGUI
    auto* window = ctx.windows()[0];
    bool showDemo = false;
    window->setImGuiCallback([&]() {
        ImGui::Begin("Widget Demo");
        ImGui::Text("FPS: %.1f", ImGui::GetIO().Framerate);
        ImGui::Text("Retained-mode widget system");
        ImGui::Separator();
        ImGui::Text("Controls:");
        ImGui::BulletText("Drag knobs/sliders");
        ImGui::BulletText("Click buttons/switches");
        ImGui::BulletText("Tab to change focus");
        ImGui::BulletText("Arrow keys to adjust");
        ImGui::Checkbox("Show ImGui Demo", &showDemo);
        ImGui::End();
        if (showDemo) ImGui::ShowDemoWindow(&showDemo);
    });
#endif

    ctx.run(mgfx::toRunOptions(args));
    return 0;
}
