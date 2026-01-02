#include "skia_demo.h"

#ifdef MGFX_HAS_IMGUI
#include <imgui.h>
#endif

int main(int argc, char* argv[]) {
    (void)argc;
    (void)argv;

    mgfx::Config config;
    config.title = "MGFX Skia Demo";
    config.width = SkiaDemo::kWidth;
    config.height = SkiaDemo::kHeight;
#ifdef MGFX_HAS_IMGUI
    config.enableImGui = true;
#endif

    mgfx::Context ctx(config);
    SkiaDemo demo(ctx);

    ctx.setRenderCallback([&](WGPURenderPassEncoder encoder) {
        demo.onRender(encoder);
    });

    ctx.setEventCallback([&](const mgfx::Event& event) {
        demo.onEvent(event);
    });

#ifdef MGFX_HAS_IMGUI
    bool showDemo = false;
    ctx.setImGuiCallback([&]() {
        ImGui::Begin("Skia Demo");
        ImGui::Text("FPS: %.1f", ImGui::GetIO().Framerate);
        ImGui::Checkbox("Show ImGui Demo", &showDemo);
        ImGui::End();
        if (showDemo) ImGui::ShowDemoWindow(&showDemo);
    });
#endif

    ctx.run();

    return 0;
}
