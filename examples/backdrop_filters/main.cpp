#include "backdrop_demo.h"
#include "example_app.h"

#ifdef MGFX_HAS_IMGUI
#include <imgui.h>
#endif

int main(int argc, char* argv[]) {
    mgfx::ArgParser args("backdrop_demo", "Skia Image Filters (Backdrop Effects) Demo");
    int filterIndex = 0;
    args.addInt("filter", 'e', "Select filter by index (0-20)", &filterIndex);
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

    // Apply filter selection from CLI
    if (filterIndex >= 0 && filterIndex <= 20) {
        demo.selectedFilter = filterIndex;
    }

#ifdef MGFX_HAS_IMGUI
    // Filter names for ImGui combo
    static const char* filterNames[] = {
        "Blur (Gaussian)",
        "Drop Shadow",
        "Grayscale",
        "Brightness",
        "Contrast",
        "Sepia",
        "Invert",
        "Hue Rotate",
        "Dilate",
        "Erode",
        "Displacement Map",
        "Point Light (Diffuse)",
        "Point Light (Specular)",
        "Spot Light (Diffuse)",
        "Compose (Blur + Shadow)",
        "Blend (Multiply)",
        "Blend (Screen)",
        "Matrix Transform",
        "Tile",
        "Magnifier",
        "Offset",
    };

    auto* window = ctx.windows()[0];
    window->setImGuiCallback([&]() {
        ImGui::Begin("Backdrop Filters");
        ImGui::Text("FPS: %.1f", ImGui::GetIO().Framerate);

        ImGui::Separator();

        // Filter selector
        ImGui::Combo("Filter", &demo.selectedFilter, filterNames, IM_ARRAYSIZE(filterNames));

        if (ImGui::Button("<< Prev")) demo.prevFilter();
        ImGui::SameLine();
        if (ImGui::Button("Next >>")) demo.nextFilter();

        ImGui::Separator();

        // Show only relevant parameters for the current filter
        switch (demo.selectedFilter) {
            case 0:  // Blur
                ImGui::SliderFloat("Blur Sigma", &demo.blurSigma, 0.5f, 30.0f);
                break;

            case 1:  // Drop Shadow
                ImGui::SliderFloat("Shadow X", &demo.shadowOffsetX, -30.0f, 30.0f);
                ImGui::SliderFloat("Shadow Y", &demo.shadowOffsetY, -30.0f, 30.0f);
                ImGui::SliderFloat("Shadow Blur", &demo.shadowBlur, 0.0f, 30.0f);
                break;

            case 2:  // Grayscale
                ImGui::SliderFloat("Saturation", &demo.saturation, 0.0f, 1.0f);
                ImGui::Text("0 = grayscale, 1 = normal");
                break;

            case 3:  // Brightness
                ImGui::SliderFloat("Brightness", &demo.brightness, -1.0f, 1.0f);
                break;

            case 4:  // Contrast
                ImGui::SliderFloat("Contrast", &demo.contrast, 0.0f, 3.0f);
                break;

            case 5:  // Sepia
            case 6:  // Invert
            case 7:  // Hue Rotate
                ImGui::Text("(Animated - no parameters)");
                break;

            case 8:  // Dilate
                ImGui::SliderFloat("Dilate Radius", &demo.dilateRadius, 1.0f, 15.0f);
                break;

            case 9:  // Erode
                ImGui::SliderFloat("Erode Radius", &demo.erodeRadius, 1.0f, 15.0f);
                break;

            case 10:  // Displacement Map
                ImGui::SliderFloat("Displace Scale", &demo.displaceScale, 0.0f, 100.0f);
                break;

            case 11:  // Point Light Diffuse
            case 12:  // Point Light Specular
            case 13:  // Spot Light Diffuse
                ImGui::SliderFloat("Light Z", &demo.lightZ, 50.0f, 500.0f);
                ImGui::SliderFloat("Light Intensity", &demo.lightIntensity, 0.0f, 3.0f);
                break;

            case 14:  // Compose
            case 15:  // Blend Multiply
            case 16:  // Blend Screen
            case 17:  // Matrix Transform
            case 18:  // Tile
            case 19:  // Magnifier
            case 20:  // Offset
                ImGui::Text("(Animated - no parameters)");
                break;
        }

        ImGui::Separator();
        ImGui::Checkbox("Animate Background", &demo.animateBackground);

        ImGui::Separator();
        ImGui::Text("Keyboard:");
        ImGui::BulletText("Left/Right: Change filter");
        ImGui::BulletText("Space: Toggle animation");

        ImGui::End();
    });
#endif

    ctx.run(args.toRunOptions());
    return 0;
}
