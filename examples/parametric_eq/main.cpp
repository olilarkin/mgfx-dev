#include "parametric_eq_demo.h"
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
    mgfx::ArgParser args("parametric_eq_demo", "CLARITY Studio Parametric EQ & Stereo Field Suite");
    std::string audioPath;
    int presetIdx = -1;
    args.addString("audio", 'a', "Audio file to process (.wav/.mp3/.ogg/.flac)", &audioPath);
    args.addInt("preset", 'p', "Initial EQ preset index (0-4)", &presetIdx);
    if (!args.parse(argc, argv)) return args.help() ? 0 : 1;

    mgfx::Config config;
    config.title = "MGFX CLARITY - Parametric EQ & Stereo Mastering Suite";
    config.width = 1320;
    config.height = 780;
    config.resizable = true;
    args.applyToConfig(config);

    auto ctx = mgfx::Context::Create(config);
    if (!ctx) return 1;

    auto demo = std::make_unique<ParametricEqDemo>(*ctx);
    if (presetIdx >= 0) {
        demo->setPreset(presetIdx);
    }
    if (!audioPath.empty()) {
        demo->loadAudioFile(audioPath);
    }

    ctx->run(args.toRunOptions());
    return 0;
}
