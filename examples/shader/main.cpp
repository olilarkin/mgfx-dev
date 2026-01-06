#include "shader_demo.h"
#include "example_app.h"
#include "mgfx_resources.h"

#ifdef MGFX_HAS_IMGUI
#include <imgui.h>
#endif

int main(int argc, char* argv[]) {
    // Parse command-line arguments
    mgfx::ExampleArgs args;
    if (!mgfx::parseArgs(argc, argv, args, "shader_demo")) {
        return args.help ? 0 : 1;
    }

    mgfx::Config config;
    config.title = "MGFX SkSL Shader Gallery";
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

    // ResourceManager loads embedded shaders, with filesystem fallback
    mgfx::ResourceManager resources("examples/shader/shaders");
    ShaderDemo demo(ctx, resources);

#ifdef MGFX_HAS_IMGUI
    window->setImGuiCallback([&]() {
        ImGui::Begin("SkSL Shader Gallery");
        ImGui::Text("FPS: %.1f", ImGui::GetIO().Framerate);
        ImGui::Separator();
        ImGui::TextWrapped("Embedded shaders with drag-and-drop support");
        ImGui::BulletText("LEFT/RIGHT: Change shader");
        ImGui::BulletText("F: Toggle grayscale filter");
        ImGui::BulletText("Drop .sksl files to load");
        ImGui::End();
    });
#endif

    ctx.run(mgfx::toRunOptions(args));
    return 0;
}
