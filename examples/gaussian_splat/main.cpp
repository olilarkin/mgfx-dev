#include "gaussian_splat_demo.h"
#include "example_app.h"

int main(int argc, char* argv[]) {
    mgfx::ArgParser args("gaussian_splat_demo", "WebGPU Gaussian splat viewer");
    std::string path;
    float yaw = 0, pitch = 0, zoom = 1;
    args.addString("model", 'm', "3DGS .ply or .splat file (default: procedural knot)", &path);
    args.addFloat("yaw", 0, "Horizontal angle in degrees", &yaw);
    args.addFloat("pitch", 0, "Vertical angle in degrees", &pitch);
    args.addFloat("zoom", 'z', "Initial magnification", &zoom);
    if (!args.parse(argc, argv)) return args.help() ? 0 : 1;

    mgfx::Config config;
    config.title = "MGFX Gaussian splats  |  Drag to orbit, scroll to zoom, R to reset";
    config.width = 960;
    config.height = 720;
    config.resizable = true;
    args.applyToConfig(config);
    auto ctx = mgfx::Context::Create(config);
    if (!ctx) return 1;
    auto* window = ctx->windows()[0];
    GaussianSplatDemo demo;
    if (!demo.init(*window, path, yaw, pitch, zoom)) return 1;
    window->setRenderCallback([&](WGPURenderPassEncoder pass) { demo.render(pass); });
    window->setEventCallback([&](const mgfx::Event& e) { demo.event(e); });
    ctx->run(args.toRunOptions());
    return 0;
}
