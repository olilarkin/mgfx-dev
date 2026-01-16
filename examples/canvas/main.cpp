#include "canvas_demo.h"
#include "example_app.h"

#ifdef MGFX_HAS_IMGUI
#include <imgui.h>
#endif

int main(int argc, char* argv[]) {
    mgfx::ArgParser args("canvas_demo", "HTML5 Canvas-like 2D API");
    if (!args.parse(argc, argv)) return args.help() ? 0 : 1;

    mgfx::Config config;
    config.title = "MGFX Canvas2D Demo";
    config.width = 800;
    config.height = 750;
    config.resizable = true;
#ifdef MGFX_HAS_IMGUI
    config.enableImGui = true;
#endif
    args.applyToConfig(config);

    auto ctx = mgfx::Context::Create(config);
    if (!ctx) return 1;

    auto* window = ctx->windows()[0];
    CanvasDemo demo(*ctx);

#ifdef MGFX_HAS_IMGUI
    window->setImGuiCallback([&]() {
        ImGui::Begin("Canvas2D Demo");
        ImGui::Text("FPS: %.1f", ImGui::GetIO().Framerate);
        ImGui::Text("HTML5 Canvas-like API using Skia");
        ImGui::End();
    });
#endif

    ctx->run(args.toRunOptions());
    return 0;
}
