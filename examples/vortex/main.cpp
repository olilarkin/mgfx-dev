#include "mgfx_player.h"

#include "example_app.h"
#include "vortex_demo.h"

#include <SDL3/SDL_keycode.h>

#include <cmath>
#include <cstdio>
#include <fstream>
#include <memory>

int main(int argc, char** argv) {
    using namespace vortex;
    mgfx::ArgParser args("vortex_demo", "VORTEX / Space pause, F fullscreen, Esc exit");
    int offset = 0, delay = 0;
    std::string pcm;
    args.addInt("offset", '\0', "Start time in milliseconds (0-31999)", &offset);
    args.addInt("visual-delay", '\0', "Live picture delay in milliseconds (-500 to 500)", &delay);
    args.addString("pcm", '\0', "Write one cycle of stereo 48 kHz float PCM and exit", &pcm);
    if (!args.parse(argc, argv))
        return args.help() ? 0 : 1;
    if (offset < 0 || offset >= seconds * 1000 || delay < -500 || delay > 500 ||
        args.videoFPS() <= 0) {
        std::fprintf(stderr, "Check --offset, --visual-delay and --fps\n");
        return 1;
    }
    const auto score = compose();
    if (!pcm.empty()) {
        auto audio = renderAudio(score);
        std::ofstream file(pcm, std::ios::binary);
        const auto* data = reinterpret_cast<const char*>(audio.samples.data());
        const auto bytes = audio.samples.size() * sizeof(float);
        const auto split = offset * (rate / 1000) * 2 * sizeof(float);
        file.write(data + split, bytes - split);
        file.write(data, split);
        file.close();
        return file ? 0 : 1;
    }

    mgfx::Config config;
    config.title = "VORTEX   /   SPACE   pause     F   fullscreen     ESC   exit";
    config.width = 1280;
    config.height = 720;
    config.resizable = true;
    args.applyToConfig(config);
    auto ctx = mgfx::Context::Create(config);
    if (!ctx)
        return 1;
    auto* window = ctx->windows()[0];
    VortexDemo demo;
    if (!demo.init())
        return 1;
    std::unique_ptr<mgfx::AudioPlayer> player;
    const float start = offset * .001f;
    if (args.video().empty() && args.screenshot().empty()) {
        player = std::make_unique<mgfx::AudioPlayer>();
        if (!player->isValid() || !player->loadFromAudioData(renderAudio(score))) {
            std::fprintf(stderr, "Audio unavailable: %s\n", player->lastError().c_str());
            return 1;
        }
        player->setLooping(true);
        player->seek(start);
    }
    int frame = 0;
    window->setSkiaRenderCallback([&](SkCanvas* canvas) {
        if (player && frame == 0)
            player->play();
        float t =
            player ? player->position() - delay * .001f : start + float(frame) / args.videoFPS();
        demo.draw(canvas, score, std::fmod(t + seconds, float(seconds)));
        ++frame;
    });
    window->setEventCallback([&](const mgfx::Event& e) {
        if (e.type != mgfx::Event::Type::KeyDown || e.key.repeat)
            return;
        switch (SDL_Keycode(e.key.keycode)) {
            case SDLK_ESCAPE:
                ctx->quit();
                break;
            case SDLK_F:
                window->setFullscreen(!window->isFullscreen());
                break;
            case SDLK_SPACE:
                if (player) {
                    if (player->isPlaying())
                        player->pause();
                    else
                        player->play();
                }
                break;
        }
    });
    ctx->run(args.toRunOptions());
}
