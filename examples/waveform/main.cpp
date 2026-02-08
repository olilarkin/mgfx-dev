#include "waveform_demo.h"
#include "example_app.h"

#ifdef MGFX_HAS_RTSAN
#include <rtsan_standalone/rtsan_standalone.h>
#endif

int main(int argc, char* argv[]) {
#ifdef MGFX_HAS_RTSAN
    __rtsan::Initialize();
#endif
    mgfx::ArgParser args("waveform_demo", "Waveform Editor Demo");
    if (!args.parse(argc, argv)) return args.help() ? 0 : 1;

    mgfx::Config config;
    config.title = "Waveform Editor Demo";
    config.width = 1200;
    config.height = 500;
    config.resizable = true;

    args.applyToConfig(config);

    auto ctx = mgfx::Context::Create(config);
    auto* window = ctx->windows()[0];

    WaveformDemo demo(*ctx, window);

    // Load audio file from positional argument if provided
    if (!args.positionalArgs().empty()) {
        demo.loadFile(args.positionalArgs()[0]);
    }

    window->setSkiaRenderCallback([&](SkCanvas* canvas) {
        demo.render(canvas);
    });

    window->setEventCallback([&](const mgfx::Event& event) {
        demo.handleEvent(event);
    });

    ctx->run(args.toRunOptions());
    return 0;
}
