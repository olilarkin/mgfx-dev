#include "stb_voxel_demo.h"
#include "example_app.h"
#include <memory>
#include <chrono>

int main(int argc, char* argv[]) {
    mgfx::ArgParser args("stb_voxel_demo", "Minecraft-like voxel rendering using stb_voxel_render");
    if (!args.parse(argc, argv)) {
        return args.help() ? 0 : 1;
    }

    mgfx::Config config;
    config.title = "STB Voxel Demo - Minecraft-like Terrain";
    config.width = 1280;
    config.height = 720;
#ifdef MGFX_HAS_IMGUI
    config.enableImGui = true;
#endif
    args.applyToConfig(config);

    auto ctx = mgfx::Context::Create(config);
    if (!ctx) return 1;

    auto* window = ctx->windows()[0];
    auto demo = std::make_unique<StbVoxelDemo>(*ctx);

    // Track time for deltaTime calculation
    auto lastFrameTime = std::chrono::steady_clock::now();

    window->setRenderCallback([&](WGPURenderPassEncoder encoder) {
        // Calculate delta time
        auto now = std::chrono::steady_clock::now();
        float deltaTime = std::chrono::duration<float>(now - lastFrameTime).count();
        lastFrameTime = now;

        demo->onUpdate(deltaTime);
        demo->onRender(encoder);
    });

    window->setEventCallback([&](const mgfx::Event& event) {
        demo->onEvent(event);
    });

#ifdef MGFX_HAS_IMGUI
    window->setImGuiCallback([&]() {
        demo->onImGui();
    });
#endif

    args.startTracing();
    ctx->run(args.toRunOptions());
    args.stopTracing();

    return 0;
}
