#include "bevel_emboss_demo.h"
#include "example_app.h"

#ifdef MGFX_HAS_IMGUI
#include <imgui.h>
#endif

int main(int argc, char* argv[]) {
    mgfx::ArgParser args("bevel_emboss_demo", "Bevel and emboss shader effects demo");
    if (!args.parse(argc, argv)) return args.help() ? 0 : 1;

    args.startTracing();

    mgfx::Config config;
    config.title = "MGFX Bevel & Emboss Demo";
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

    BevelEmbossDemo demo(*ctx);

#ifdef MGFX_HAS_IMGUI
    window->setImGuiCallback([&demo]() {
        ImGui::Begin("Bevel & Emboss");
        ImGui::Text("FPS: %.1f", ImGui::GetIO().Framerate);
        ImGui::Separator();

        // Style selector
        const char* styleNames[] = { "Outer Bevel", "Inner Bevel", "Emboss", "Pillow Emboss" };
        int styleIdx = static_cast<int>(demo.style());
        if (ImGui::Combo("Style", &styleIdx, styleNames, 4)) {
            demo.style() = static_cast<BevelStyle>(styleIdx);
        }

        ImGui::Separator();
        ImGui::Text("Lighting");

        // Light angle with circular widget would be nice, but slider works
        ImGui::SliderFloat("Light Angle", &demo.lightAngle(), 0.0f, 360.0f, "%.0f°");
        ImGui::SliderFloat("Light Altitude", &demo.lightAltitude(), 0.0f, 90.0f, "%.0f°");

        ImGui::Separator();
        ImGui::Text("Effect");

        ImGui::SliderFloat("Depth", &demo.depth(), 0.5f, 15.0f, "%.1f");
        ImGui::SliderFloat("Size", &demo.size(), 1.0f, 30.0f, "%.0f px");
        ImGui::SliderFloat("Soften", &demo.soften(), 0.0f, 1.0f, "%.2f");

        ImGui::Separator();
        ImGui::Text("Opacity");

        ImGui::SliderFloat("Highlight", &demo.highlightOpacity(), 0.0f, 1.0f, "%.2f");
        ImGui::SliderFloat("Shadow", &demo.shadowOpacity(), 0.0f, 1.0f, "%.2f");

        ImGui::Separator();
        ImGui::TextDisabled("Drag on canvas to change light direction");
        ImGui::TextDisabled("Keys: LEFT/RIGHT style, UP/DOWN depth, +/- size");

        ImGui::End();
    });
#endif

    ctx->run(args.toRunOptions());

    args.stopTracing();
    return 0;
}
