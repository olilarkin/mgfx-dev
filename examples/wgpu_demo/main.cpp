#include "wgpu_demo.h"
#include "example_app.h"
#include <mgfx/mgfx_log.h>

int main(int argc, char* argv[]) {
    std::string exampleName;
    std::string modelPath;

    mgfx::ArgParser args("wgpu_demo", "WebGPU example browser");
    args.addString("example", 'e', "Select example by name", &exampleName);
    args.addString("model", 'm', "Load glTF model (for Deferred Rendering)", &modelPath);

    if (!args.parse(argc, argv)) return args.help() ? 0 : 1;

    mgfx::Config config;
    config.title = "WebGPU Demo";
    config.width = 1024;
    config.height = 768;
#ifdef MGFX_HAS_IMGUI
    config.enableImGui = true;
#endif
    args.applyToConfig(config);

    auto ctx = mgfx::Context::Create(config);
    if (!ctx) return 1;

    auto* window = ctx->windows()[0];
    WgpuDemo demo(*ctx);

    // Select example by name if specified
    if (!exampleName.empty()) {
        if (!demo.selectExampleByName(exampleName)) {
            mgfx::log::warn("Example '{}' not found", exampleName);
        }
    }

    // Load glTF model if specified
    if (!modelPath.empty()) {
        if (auto* example = demo.currentExample()) {
            if (!example->loadModel(modelPath)) {
                mgfx::log::warn("Failed to load model (example may not support model loading): {}", modelPath);
            }
        }
    }

    window->setRenderCallback([&](WGPURenderPassEncoder encoder) {
        demo.onRender(encoder);
    });

    window->setEventCallback([&](const mgfx::Event& event) {
        demo.onEvent(event);
    });

#ifdef MGFX_HAS_IMGUI
    window->setImGuiCallback([&]() {
        demo.onImGui();
    });
#endif

    ctx->run(args.toRunOptions());

    return 0;
}
