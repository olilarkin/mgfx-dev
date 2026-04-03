#include "mnist_demo.h"
#include "example_app.h"
#include "mgfx_onnx.h"

#ifdef MGFX_HAS_IMGUI
#include <imgui.h>
#endif

#include <iostream>

int main(int argc, char* argv[])
{
    mgfx::ArgParser args("mnist_demo", "MNIST digit recognition with ONNX Runtime");
    std::string provider = "auto";
    args.addString("provider", 'p', "Execution provider: cpu, webgpu, auto", &provider);
    if (!args.parse(argc, argv)) return args.help() ? 0 : 1;

    // Parse provider
    mgfx::onnx::Provider ep = mgfx::onnx::Provider::Auto;
    if (provider == "cpu") {
        ep = mgfx::onnx::Provider::CPU;
    } else if (provider == "webgpu") {
        ep = mgfx::onnx::Provider::WebGPU;
    }

    std::cout << "ONNX Runtime " << mgfx::onnx::version() << std::endl;
    std::cout << "WebGPU EP available: " << (mgfx::onnx::isWebGPUAvailable() ? "yes" : "no") << std::endl;

    mgfx::Config config;
    config.title = "MNIST Digit Recognition";
    config.width = 600;
    config.height = 500;
    config.resizable = false;
#ifdef MGFX_HAS_IMGUI
    config.enableImGui = false;
#endif
    args.applyToConfig(config);

    auto ctx = mgfx::Context::Create(config);
    if (!ctx) return 1;

    MnistDemo demo(*ctx, ep);

    ctx->run(args.toRunOptions());
    return 0;
}
