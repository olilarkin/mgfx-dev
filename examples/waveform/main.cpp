#include "waveform_demo.h"
#include "example_app.h"

int main(int argc, char* argv[]) {
    // Parse command-line arguments
    mgfx::ExampleArgs args;
    if (!mgfx::parseArgs(argc, argv, args, "waveform_demo")) {
        return args.help ? 0 : 1;
    }

    mgfx::Config config;
    config.title = "Waveform Editor Demo";
    config.width = 1200;
    config.height = 600;
    config.resizable = true;

    // Apply CLI overrides
    mgfx::applyArgsToConfig(args, config);

    mgfx::Context ctx(config);
    auto* window = ctx.windows()[0];

    WaveformDemo demo(ctx, window);

    // Load audio file from positional argument if provided
    if (!args.positionalArgs.empty()) {
        demo.loadFile(args.positionalArgs[0]);
    }

    window->setSkiaRenderCallback([&](SkCanvas* canvas) {
        demo.render(canvas);
    });

    window->setEventCallback([&](const mgfx::Event& event) {
        demo.handleEvent(event);
    });

    ctx.run(mgfx::toRunOptions(args));
    return 0;
}
