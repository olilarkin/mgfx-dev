#include "example_app.h"
#include "video_demo.h"
#include <iostream>

int main(int argc, char* argv[]) {
    mgfx::ArgParser args("video_demo", "Play a movie. Space toggles playback, J/L seek five seconds, 0 rewinds.");
    bool loop = false;
    bool mute = false;
    args.addFlag("loop", 'l', "Loop the movie", &loop);
    args.addFlag("mute", 'm', "Mute audio", &mute);
    if (!args.parse(argc, argv)) return args.help() ? 0 : 1;
    if (args.positionalArgs().size() != 1) {
        std::cerr << "Usage: video_demo [--loop] [--mute] movie.mp4\n";
        return 1;
    }

    mgfx::Config config;
    config.title = "MGFX Video | Space plays or pauses | J/L seek | 0 rewinds";
    config.width = 960;
    config.height = 540;
    args.applyToConfig(config);
    auto ctx = mgfx::Context::Create(config);
    if (!ctx) return 1;

    VideoDemo demo;
    if (!demo.player.open(args.positionalArgs().front(), false)) {
        std::cerr << demo.player.error() << '\n';
        return 1;
    }
    demo.player.setLooping(loop);
    if (mute) demo.player.setVolume(0);
    demo.player.play();
    auto* window = ctx->windows()[0];
    window->setSkiaRenderCallback([&](SkCanvas* canvas) {
        demo.render(canvas);
        if (!demo.player.error().empty()) ctx->quit();
    });
    window->setEventCallback([&](const mgfx::Event& event) {
        if (event.type == mgfx::Event::Type::KeyDown) demo.keyDown(event.key.keycode);
    });
    ctx->run(args.toRunOptions());
    if (!demo.player.error().empty()) {
        std::cerr << demo.player.error() << '\n';
        return 1;
    }
    return 0;
}
