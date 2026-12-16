#include "mgfx_player.h"

#include "example_app.h"
#include "infinite_demo.h"

#include <SDL3/SDL_keycode.h>

#include <cstdio>
#include <fstream>
#include <memory>

int main(int argc, char** argv) {
    mgfx::ArgParser args("infinite_demo", "Infinite / Space pause, F fullscreen, Esc exit");
    std::string pcm;
    args.addString("pcm", '\0', "Write one loop as stereo float PCM at 48000 Hz", &pcm);
    if (!args.parse(argc, argv))
        return args.help() ? 0 : 1;
    if (!pcm.empty()) {
        auto audio = InfiniteDemo::compose();
        std::ofstream out(pcm, std::ios::binary);
        out.write(reinterpret_cast<const char*>(audio.samples.data()),
                  audio.samples.size() * sizeof(float));
        out.close();
        return out ? 0 : 1;
    }
    mgfx::Config config;
    config.title = "Infinite    /    Space pause    F fullscreen";
    config.width = 1280;
    config.height = 800;
    config.resizable = true;
    args.applyToConfig(config);
    auto ctx = mgfx::Context::Create(config);
    if (!ctx || args.videoFPS() <= 0)
        return 1;
    auto* window = ctx->windows()[0];
    InfiniteDemo demo;
    if (!demo.init())
        return 1;
    std::unique_ptr<mgfx::AudioPlayer> player;
    if (args.video().empty() && args.screenshot().empty()) {
        player = std::make_unique<mgfx::AudioPlayer>();
        if (!player->isValid() || !player->loadFromAudioData(InfiniteDemo::compose())) {
            std::fprintf(stderr, "Audio unavailable: %s\n", player->lastError().c_str());
            return 1;
        }
        player->setLooping(true);
    }
    int frame = 0;
    window->setSkiaRenderCallback([&](SkCanvas* canvas) {
        if (player && frame == 0)
            player->play();
        demo.draw(canvas, player ? player->position() : float(frame) / args.videoFPS());
        ++frame;
    });
    window->setEventCallback([&](const mgfx::Event& e) {
        if (e.type != mgfx::Event::Type::KeyDown || e.key.repeat)
            return;
        auto key = SDL_Keycode(e.key.keycode);
        if (key == SDLK_ESCAPE)
            ctx->quit();
        if (key == SDLK_F)
            window->setFullscreen(!window->isFullscreen());
        if (key == SDLK_SPACE && player) {
            if (player->isPlaying())
                player->pause();
            else
                player->play();
        }
    });
    ctx->run(args.toRunOptions());
}
