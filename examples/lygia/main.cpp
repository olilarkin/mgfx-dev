#include "lygia_demo.h"
#include "example_app.h"
#include "mgfx_resources.h"

#ifdef MGFX_HAS_IMGUI
#include <imgui.h>
#endif

int main(int argc, char* argv[]) {
    // Parse command-line arguments
    mgfx::ExampleArgs args;
    if (!mgfx::parseArgs(argc, argv, args, "lygia_demo")) {
        return args.help ? 0 : 1;
    }

    // Get initial shader from positional args
    std::string initialShader;
    if (!args.positionalArgs.empty()) {
        initialShader = args.positionalArgs[0];
    }

    mgfx::Config config;
    config.title = "MGFX Lygia Shader Gallery";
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
    mgfx::ResourceManager resources("examples/lygia/shaders");
    LygiaDemo demo(ctx, resources, initialShader);

#ifdef MGFX_HAS_IMGUI
    window->setImGuiCallback([&]() {
        ImGui::Begin("Lygia Shader Gallery");
        ImGui::Text("FPS: %.1f", ImGui::GetIO().Framerate);
        ImGui::Separator();
        ImGui::Text("Category: %s", demo.currentCategory().c_str());
        ImGui::Text("Shader: %s", demo.currentShaderName().c_str());
        ImGui::Text("(%d / %d)", demo.currentIndex(), demo.shaderCount());
        ImGui::Separator();
        ImGui::BulletText("LEFT/RIGHT: Change shader");
        ImGui::BulletText("Drop .sksl files to load");
        ImGui::Separator();
        ImGui::TextWrapped("Lygia is a shader library by Patricio Gonzalez Vivo");
        ImGui::TextLinkOpenURL("lygia.xyz", "https://lygia.xyz");
        ImGui::End();
    });
#endif

    ctx.run(mgfx::toRunOptions(args));
    return 0;
}
