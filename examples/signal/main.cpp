#include "mgfx_player.h"

#include "example_app.h"
#include "signal_demo.h"

#include <SDL3/SDL_keycode.h>

#include <cmath>
#include <cstdio>
#include <fstream>
#include <memory>

int main(int argc, char** argv) {
    using namespace signal_art;
    int piece = 0, offset = 0, delay = 0;
    std::string pcm;
    mgfx::ArgParser args("signal_demo", "SIGNAL / 1-4 select, Space pause, F fullscreen, Esc exit");
    args.addInt("piece", 'p', "Loop one movement (1-4), default cycles all", &piece);
    args.addInt("offset", '\0', "Start at this millisecond within the program", &offset);
    args.addInt("visual-delay", '\0', "Live picture delay in milliseconds (-500 to 500)", &delay);
    args.addString("pcm", '\0', "Export stereo 44100 Hz float PCM and exit", &pcm);
    if (!args.parse(argc, argv))
        return args.help() ? 0 : 1;
    int pieces = piece ? 1 : count;
    if (piece < 0 || piece > count || offset < 0 || offset >= 1000 * pieces * length ||
        delay < -500 || delay > 500 || args.videoFPS() <= 0) {
        std::fprintf(stderr, "Check --piece, --offset --visual-delay and --fps\n");
        return 1;
    }
    int first = piece ? piece - 1 : 0;
    Score scores[count];
    for (int i = 0; i < count; ++i)
        scores[i] = compose(i);
    if (!pcm.empty()) {
        auto audio = synthesize(scores, first, pieces);
        std::ofstream file(pcm, std::ios::binary);
        file.write(reinterpret_cast<const char*>(audio.samples.data()),
                   audio.samples.size() * sizeof(float));
        file.close();
        return file ? 0 : 1;
    }
    mgfx::Config config;
    config.title = "SIGNAL   /   1–4   select     SPACE   hold     F   fullscreen";
    config.width = 1280;
    config.height = 720;
    config.resizable = true;
    args.applyToConfig(config);
    auto ctx = mgfx::Context::Create(config);
    if (!ctx)
        return 1;
    auto* window = ctx->windows()[0];
    SignalDemo demo;
    if (!demo.init())
        return 1;
    std::unique_ptr<mgfx::AudioPlayer> player;
    float start = offset * .001f;
    if (args.video().empty() && args.screenshot().empty()) {
        player = std::make_unique<mgfx::AudioPlayer>();
        if (!player->isValid() || !player->loadFromAudioData(synthesize(scores, first, pieces))) {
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
        float t = player ? player->position() : start + float(frame) / args.videoFPS();
        if (player && delay != 0) {
            float duration = float(length * pieces);
            t = std::fmod(t - delay * .001f + duration, duration);
        }
        int index = (first + int(t / length) % pieces) % count;
        demo.draw(canvas, index, std::fmod(t, float(length)), scores[index]);
        ++frame;
    });
    window->setEventCallback([&](const mgfx::Event& event) {
        if (event.type != mgfx::Event::Type::KeyDown || event.key.repeat)
            return;
        auto key = SDL_Keycode(event.key.keycode);
        if (key == SDLK_ESCAPE)
            ctx->quit();
        if (key == SDLK_F)
            window->setFullscreen(!window->isFullscreen());
        if (!player)
            return;
        if (key == SDLK_SPACE) {
            if (player->isPlaying())
                player->pause();
            else
                player->play();
        }
        if (key >= SDLK_1 && key <= SDLK_4) {
            if (pieces == 1) {
                first = int(key - SDLK_1);
                if (!player->loadFromAudioData(synthesize(scores, first, 1))) {
                    ctx->quit();
                    return;
                }
            }
            player->seek(pieces == 1 ? 0.f : float(key - SDLK_1) * length);
            player->play();
        }
    });
    ctx->run(args.toRunOptions());
}
