#include "cymatics_gpu_demo.h"
#include "example_app.h"

#include <memory>
#include <string>

#ifdef MGFX_HAS_RTSAN
#include <rtsan_standalone/rtsan_standalone.h>
#endif

int main(int argc, char* argv[]) {
#ifdef MGFX_HAS_RTSAN
    __rtsan::Initialize();
#endif
    mgfx::ArgParser args("cymatics_gpu_demo", "Audio-Reactive 131K GPU Compute Particle & Cymatic Field Visualizer");
    int mode = 0;
    int palette = 0;
    std::string audioPath;
    args.addInt("mode", 'm', "Field mode (0=Chladni, 1=CurlNebula, 2=Attractor, 3=Ferrofluid)", &mode);
    args.addInt("palette", 'p', "Color palette (0=Bio, 1=Solar, 2=Aurora, 3=Prism)", &palette);
    args.addString("audio", 'a', "Audio file to visualize (.wav/.mp3/.ogg/.flac)", &audioPath);
    if (!args.parse(argc, argv)) return args.help() ? 0 : 1;

    mgfx::Config config;
    config.title = "MGFX CYMATICS - 131K WebGPU Compute Audio Visualizer";
    config.width = 1280;
    config.height = 800;
    config.resizable = true;
    args.applyToConfig(config);

    auto ctx = mgfx::Context::Create(config);
    if (!ctx) return 1;

    auto demo = std::make_unique<CymaticsGpuDemo>(*ctx);
    demo->setFieldMode(mode);
    demo->setPalette(palette);
    if (!audioPath.empty()) {
        demo->loadAudioFile(audioPath);
    }

    ctx->run(args.toRunOptions());
    return 0;
}
