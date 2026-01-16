#include "skia_demo.h"
#include "example_app.h"

#ifdef MGFX_HAS_IMGUI
#include <imgui.h>
#endif

int main(int argc, char* argv[]) {
    mgfx::ArgParser args("skia_demo", "Skia Graphite 2D graphics");
    if (!args.parse(argc, argv)) return args.help() ? 0 : 1;

    mgfx::Config config;
    config.title = "MGFX Skia Graphite Demo";
    config.width = 800;
    config.height = 600;
    config.resizable = true;
#ifdef MGFX_HAS_IMGUI
    config.enableImGui = true;
#endif
    args.applyToConfig(config);

    args.startTracing();  // Start Perfetto trace if --trace was specified

    auto ctx = mgfx::Context::Create(config);
    if (!ctx) return 1;

    SkiaDemo demo(*ctx);

#ifdef MGFX_HAS_IMGUI
    auto* window = ctx->windows()[0];
    window->setImGuiCallback([&]() {
        ImGui::Begin("Skia Graphite Demo");
        ImGui::Text("FPS: %.1f", ImGui::GetIO().Framerate);
        ImGui::Text("Rendering with Skia Graphite + Dawn");
        ImGui::End();
    });
#endif

    ctx->run(args.toRunOptions());

    args.stopTracing();  // Stop Perfetto trace and save file
    return 0;
}
