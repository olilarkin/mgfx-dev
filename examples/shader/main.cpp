#include "shader_demo.h"
#include "example_app.h"

#include <filesystem>

#ifdef MGFX_HAS_IMGUI
#include <imgui.h>
#endif

namespace fs = std::filesystem;

std::string findShaderDir(const char* argv0) {
    // Try to find shaders directory relative to executable
    fs::path exePath(argv0);
    fs::path exeDir = exePath.parent_path();

    // Check common locations
    std::vector<fs::path> searchPaths = {
        exeDir / "shaders",
        exeDir / "../examples/shader/shaders",
        exeDir / "../../examples/shader/shaders",
        fs::current_path() / "examples/shader/shaders",
        fs::current_path() / "shaders",
    };

    for (const auto& path : searchPaths) {
        if (fs::exists(path) && fs::is_directory(path)) {
            return fs::canonical(path).string();
        }
    }

    // Default to current directory
    return fs::current_path().string();
}

int main(int argc, char* argv[]) {
    // Parse command-line arguments
    mgfx::ExampleArgs args;
    if (!mgfx::parseArgs(argc, argv, args, "shader_demo")) {
        return args.help ? 0 : 1;
    }

    // Find shader directory
    std::string shaderDir = findShaderDir(argv[0]);
    printf("Using shader directory: %s\n", shaderDir.c_str());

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
    ShaderDemo demo(ctx, shaderDir);

#ifdef MGFX_HAS_IMGUI
    window->setImGuiCallback([&]() {
        ImGui::Begin("SkSL Shader Gallery");
        ImGui::Text("FPS: %.1f", ImGui::GetIO().Framerate);
        ImGui::Separator();
        ImGui::TextWrapped("Runtime shaders loaded from .sksl files");
        ImGui::BulletText("LEFT/RIGHT: Change shader");
        ImGui::BulletText("F: Toggle grayscale filter");
        ImGui::Separator();
        ImGui::Text("Shader dir: %s", shaderDir.c_str());
        ImGui::End();
    });
#endif

    ctx.run(mgfx::toRunOptions(args));
    return 0;
}
