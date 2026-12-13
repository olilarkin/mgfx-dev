#include "shader_demo.h"
#include "example_app.h"
#include <mgfx/mgfx_resources.h>

#ifdef MGFX_HAS_IMGUI
#include <imgui.h>
#endif

int main(int argc, char* argv[]) {
    mgfx::ArgParser args("shader_demo", "SkSL runtime shader gallery");
    std::string shaderName;
    std::string imagePath;
    args.addString("shader", 'e', "Select shader by name (e.g., metaballs, plasma)", &shaderName);
    args.addString("image", 'i', "Image file for liquid_glass shader", &imagePath);
    if (!args.parse(argc, argv)) return args.help() ? 0 : 1;

    mgfx::Config config;
    config.title = "MGFX SkSL Shader Gallery";
    config.width = 800;
    config.height = 600;
    config.resizable = true;
#ifdef MGFX_HAS_IMGUI
    config.enableImGui = true;
#endif
    args.applyToConfig(config);

    auto ctx = mgfx::Context::Create(config);
    if (!ctx) return 1;

    auto* window = ctx->windows()[0];

    // ResourceManager loads embedded shaders, with filesystem fallback
    mgfx::ResourceManager resources("examples/shader/shaders");
    ShaderDemo demo(*ctx, resources);

    // Load image for liquid glass if specified
    if (!imagePath.empty()) {
        demo.loadLiquidGlassImage(imagePath);
    }

    // Select shader by name if specified
    if (!shaderName.empty()) {
        demo.selectShader(shaderName);
    }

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

    ctx->run(args.toRunOptions());
    return 0;
}
