#include "preset_interpolator.h"
#include "example_app.h"

#ifdef MGFX_HAS_IMGUI
#include <imgui.h>
#endif

int main(int argc, char* argv[]) {
    mgfx::ArgParser args("preset_interpolator", "Preset interpolation visualization");
    if (!args.parse(argc, argv)) return args.help() ? 0 : 1;

    mgfx::Config config;
    config.title = "Preset Interpolator";
    config.width = 800;
    config.height = 600;
    config.resizable = true;
#ifdef MGFX_HAS_IMGUI
    config.enableImGui = true;
#endif
    args.applyToConfig(config);

    args.startTracing();

    auto ctx = mgfx::Context::Create(config);
    if (!ctx) return 1;

    PresetInterpolator interpolator(*ctx);

#ifdef MGFX_HAS_IMGUI
    auto* window = ctx->windows()[0];
    window->setImGuiCallback([&]() {
        ImGui::Begin("Preset Interpolator");
        ImGui::Text("FPS: %.1f", ImGui::GetIO().Framerate);
        ImGui::Separator();
        ImGui::Text("Controls:");
        ImGui::BulletText("Click: Move interpolation point");
        ImGui::BulletText("Cmd/Ctrl+Click: Drag preset");
        ImGui::BulletText("Alt/Option+Click: Resize preset");
        ImGui::BulletText("Scroll: Zoom in/out");
        ImGui::BulletText("Keys 1-3: Switch active layer");
        ImGui::BulletText("L: Toggle lines");
        ImGui::BulletText("R: Reset zoom");
        ImGui::End();
    });
#endif

    ctx->run(args.toRunOptions());

    args.stopTracing();
    return 0;
}
