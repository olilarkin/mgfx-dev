#include "lygia_demo.h"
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
        exeDir / "../examples/lygia/shaders",
        exeDir / "../../examples/lygia/shaders",
        fs::current_path() / "examples/lygia/shaders",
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

void printShaderHelp(const std::string& shaderDir) {
    printf("Usage: lygia_demo [options] [shader_name]\n\n");
    printf("Available shaders in %s:\n", shaderDir.c_str());
    try {
        for (const auto& entry : fs::directory_iterator(shaderDir)) {
            if (entry.is_regular_file() && entry.path().extension() == ".sksl") {
                printf("  %s\n", entry.path().stem().string().c_str());
            }
        }
    } catch (...) {}
    printf("\nControls:\n");
    printf("  LEFT/RIGHT  Change shader\n");
    printf("  ESC         Quit\n");
}

int main(int argc, char* argv[]) {
    // Check for --list before parsing (to list shaders without full help)
    for (int i = 1; i < argc; i++) {
        if (std::string(argv[i]) == "--list" || std::string(argv[i]) == "-l") {
            std::string shaderDir = findShaderDir(argv[0]);
            printShaderHelp(shaderDir);
            return 0;
        }
    }

    // Parse command-line arguments
    mgfx::ExampleArgs args;
    if (!mgfx::parseArgs(argc, argv, args, "lygia_demo")) {
        return args.help ? 0 : 1;
    }

    // Find shader directory
    std::string shaderDir = findShaderDir(argv[0]);

    // Get initial shader from positional args
    std::string initialShader;
    if (!args.positionalArgs.empty()) {
        initialShader = args.positionalArgs[0];
    }

    printf("Using shader directory: %s\n", shaderDir.c_str());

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
    LygiaDemo demo(ctx, shaderDir, initialShader);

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
        ImGui::BulletText("ESC: Quit");
        ImGui::Separator();
        ImGui::TextWrapped("Lygia is a shader library by Patricio Gonzalez Vivo");
        ImGui::TextLinkOpenURL("lygia.xyz", "https://lygia.xyz");
        ImGui::End();
    });
#endif

    ctx.run(mgfx::toRunOptions(args));
    return 0;
}
