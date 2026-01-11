#include "backdrop_demo.h"
#include "example_app.h"

#ifdef MGFX_HAS_IMGUI
#include <imgui.h>
#endif

int main(int argc, char* argv[]) {
    mgfx::ArgParser args("backdrop_demo", "Skia Image Filters (Backdrop Effects) Demo");
    if (!args.parse(argc, argv)) return args.help() ? 0 : 1;

    mgfx::Config config;
    config.title = "MGFX Backdrop Filters Demo";
    config.width = 1280;
    config.height = 800;
    config.resizable = true;
#ifdef MGFX_HAS_IMGUI
    config.enableImGui = true;
#endif
    args.applyToConfig(config);

    mgfx::Context ctx(config);
    BackdropDemo demo(ctx);

#ifdef MGFX_HAS_IMGUI
    auto* window = ctx.windows()[0];
    window->setImGuiCallback([&]() {
        ImGui::Begin("Backdrop Filters");
        ImGui::Text("FPS: %.1f", ImGui::GetIO().Framerate);

        ImGui::Separator();
        ImGui::Text("Filter Parameters:");

        ImGui::SliderFloat("Blur Sigma", &demo.blurSigma, 0.5f, 30.0f);

        ImGui::Separator();
        ImGui::Text("Drop Shadow:");
        ImGui::SliderFloat("Shadow X", &demo.shadowOffsetX, -30.0f, 30.0f);
        ImGui::SliderFloat("Shadow Y", &demo.shadowOffsetY, -30.0f, 30.0f);
        ImGui::SliderFloat("Shadow Blur", &demo.shadowBlur, 0.0f, 30.0f);

        ImGui::Separator();
        ImGui::Text("Color Matrix:");
        ImGui::SliderFloat("Saturation", &demo.saturation, 0.0f, 2.0f);
        ImGui::SliderFloat("Brightness", &demo.brightness, -1.0f, 1.0f);
        ImGui::SliderFloat("Contrast", &demo.contrast, 0.0f, 3.0f);

        ImGui::Separator();
        ImGui::Text("Morphology:");
        ImGui::SliderFloat("Dilate Radius", &demo.dilateRadius, 1.0f, 15.0f);
        ImGui::SliderFloat("Erode Radius", &demo.erodeRadius, 1.0f, 15.0f);

        ImGui::Separator();
        ImGui::Text("Displacement:");
        ImGui::SliderFloat("Displace Scale", &demo.displaceScale, 0.0f, 100.0f);

        ImGui::Separator();
        ImGui::Text("Lighting:");
        ImGui::SliderFloat("Light Z", &demo.lightZ, 50.0f, 500.0f);
        ImGui::SliderFloat("Light Intensity", &demo.lightIntensity, 0.0f, 3.0f);

        ImGui::Separator();
        ImGui::Checkbox("Animate Background", &demo.animateBackground);

        ImGui::Separator();
        ImGui::Text("Controls:");
        ImGui::BulletText("Space: Toggle animation");
        ImGui::BulletText("Arrow keys: Navigate filters");

        ImGui::End();
    });
#endif

    ctx.run(args.toRunOptions());
    return 0;
}
