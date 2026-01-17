#include "stb_voxel_demo.h"
#include "example_app.h"
#include <memory>

int main(int argc, char* argv[]) {
    mgfx::ArgParser args("stb_voxel_demo", "Minecraft-like voxel rendering using stb_voxel_render");
    if (!args.parse(argc, argv)) {
        return args.help() ? 0 : 1;
    }

    mgfx::Config config;
    config.title = "STB Voxel Demo - Minecraft-like Terrain";
    config.width = 1280;
    config.height = 720;
    config.enableImGui = true;
    args.applyToConfig(config);

    auto ctxResult = mgfx::Context::Create(config);
    if (!ctxResult) {
        fprintf(stderr, "Failed to create context: %s\n", ctxResult.error().c_str());
        return 1;
    }

    auto& ctx = *ctxResult;
    auto* window = ctx.windows()[0];

    auto demo = std::make_unique<StbVoxelDemo>(ctx);

    window->setRenderCallback([&](WGPURenderPassEncoder encoder) {
        demo->onRender(encoder);
    });

    window->setEventCallback([&](const mgfx::Event& event) {
        demo->onEvent(event);
    });

    window->setResizeCallback([&](int width, int height) {
        demo->onResize(width, height);
    });

    window->setImGuiCallback([&]() {
        demo->onImGui();
    });

    ctx.setUpdateCallback([&](float deltaTime) {
        demo->onUpdate(deltaTime);
        return !demo->shouldClose();
    });

    args.startTracing();
    ctx.run(args.toRunOptions());
    args.stopTracing();

    return 0;
}
