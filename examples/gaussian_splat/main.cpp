#include "gaussian_splat_demo.h"
#include "example_app.h"
#include <iostream>

int main(int argc, char* argv[]) {
    mgfx::ArgParser args("gaussian_splat_demo", "WebGPU Gaussian splat viewer");
    std::string path, sort = "auto";
    args.addString("sort", 0, "Depth sorting: auto, cpu or gpu", &sort);
    float yaw = 0, pitch = 0, zoom = 1;
    args.addString("model", 'm', "3DGS .ply or .splat file (default: procedural knot)", &path);
    args.addFloat("yaw", 0, "Horizontal angle in degrees", &yaw);
    args.addFloat("pitch", 0, "Vertical angle in degrees", &pitch);
    args.addFloat("zoom", 'z', "Initial magnification", &zoom);
#ifndef __EMSCRIPTEN__
    bool compare = false;
    int count = 0;
    args.addFlag("compare-sorts", 0, "Verify and time CPU/GPU sorting offscreen", &compare);
    args.addInt("count", 0, "Use a seeded synthetic cloud for --compare-sorts", &count);
#endif
    if (!args.parse(argc, argv)) return args.help() ? 0 : 1;

    if (sort != "auto" && sort != "cpu" && sort != "gpu") {
        std::cerr << "Expected --sort auto, cpu or gpu\n";
        return 1;
    }
    auto mode = sort == "gpu" ? mgfx::GaussianSplatSort::GPU :
                sort == "cpu" ? mgfx::GaussianSplatSort::CPU : mgfx::GaussianSplatSort::Auto;

    mgfx::Config config;
    config.title = "MGFX Gaussian splats  |  Drag to orbit, scroll to zoom, R to reset";
    config.width = 960;
    config.height = 720;
    config.resizable = true;
    args.applyToConfig(config);
#ifndef __EMSCRIPTEN__
    if (compare) config.hidden = true;
    if (compare && args.wasProvided("frames") && args.frames() < 2) {
        std::cerr << "Use at least two frames to change the view between sorts\n";
        return 1;
    }
    if (args.wasProvided("count") && (count <= 0 || !compare || !path.empty())) {
        std::cerr << "Use --count with --compare-sorts and without --model\n";
        return 1;
    }
#endif
    auto ctx = mgfx::Context::Create(config);
    if (!ctx) return 1;
    auto* window = ctx->windows()[0];
    GaussianSplatDemo demo;
#ifndef __EMSCRIPTEN__
    if (compare) return demo.benchmark(*window, path, count, args.frames()) ? 0 : 1;
#endif
    if (!demo.init(*window, path, yaw, pitch, zoom, mode)) return 1;
    window->setRenderCallback([&](WGPURenderPassEncoder pass) { demo.render(pass); });
    window->setEventCallback([&](const mgfx::Event& e) { demo.event(e); });
    ctx->run(args.toRunOptions());
    return 0;
}
