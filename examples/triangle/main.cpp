#include "triangle_demo.h"
#include "example_app.h"

#ifdef MGFX_HAS_IMGUI
#include <imgui.h>
#endif

int main(int argc, char* argv[]) {
    // Parse command-line arguments
    mgfx::ExampleArgs args;
    if (!mgfx::parseArgs(argc, argv, args, "triangle_demo")) {
        return args.help ? 0 : 1;
    }

    mgfx::Config config;
    config.title = "MGFX Triangle Demo";
    config.width = 640;
    config.height = 480;
#ifdef MGFX_HAS_IMGUI
    config.enableImGui = true;
#endif

    // Apply CLI overrides
    mgfx::applyArgsToConfig(args, config);

    mgfx::Context ctx(config);
    auto* window = ctx.windows()[0];
    TriangleDemo demo(ctx);

    window->setRenderCallback([&](WGPURenderPassEncoder encoder) {
        demo.onRender(encoder);
    });

    window->setEventCallback([&](const mgfx::Event& event) {
        demo.onEvent(event);
    });

#ifdef MGFX_HAS_IMGUI
    bool showDemo = false;
    window->setImGuiCallback([&]() {
        ImGui::Begin("Triangle Demo");
        ImGui::Text("FPS: %.1f", ImGui::GetIO().Framerate);
        ImGui::Checkbox("Show ImGui Demo", &showDemo);
        ImGui::End();
        if (showDemo) ImGui::ShowDemoWindow(&showDemo);
    });
#endif

    ctx.run(mgfx::toRunOptions(args));
    return 0;
}
