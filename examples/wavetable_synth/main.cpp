#include "wavetable_synth_demo.h"
#include "example_app.h"

#ifdef MGFX_HAS_RTSAN
#include <rtsan_standalone/rtsan_standalone.h>
#endif

int main(int argc, char* argv[]) {
#ifdef MGFX_HAS_RTSAN
    __rtsan::Initialize();
#endif
    mgfx::ArgParser args("wavetable_synth_demo", "AURA 3D Wavetable Synthesizer Plugin UI (WebGPU 3D + Skia Graphite)");
    int presetIdx = -1;
    args.addInt("preset", 'p', "Initial preset index (0-4)", &presetIdx);
    if (!args.parse(argc, argv)) return args.help() ? 0 : 1;

    mgfx::Config config;
    config.title = "MGFX AURA - 3D Wavetable Synthesizer";
    config.width = 1280;
    config.height = 800;
    config.resizable = true;
    args.applyToConfig(config);

    auto ctx = mgfx::Context::Create(config);
    if (!ctx) return 1;

    auto demo = std::make_unique<WavetableSynthDemo>(*ctx);
    if (presetIdx >= 0) {
        demo->setPreset(presetIdx);
    }
    ctx->run(args.toRunOptions());
    return 0;
}
