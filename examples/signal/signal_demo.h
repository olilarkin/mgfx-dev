#pragma once
#include "mgfx_audio_decode.h"
#include "mgfx_shader.h"

#include <vector>

class SkCanvas;
namespace signal_art {
constexpr int length = 48, count = 4, rate = 44100;
enum Voice { Kick, Tick, Tone, Bass, Wash };
struct Note {
    Voice voice;
    int sample;
    float hz, level, pan;
};
using Score = std::vector<Note>;
Score compose(int piece);
mgfx::AudioData synthesize(const Score* scores, int first, int pieces);

class SignalDemo {
    mgfx::RuntimeShader raster;

public:
    bool init();
    void draw(SkCanvas* canvas, int piece, float time, const Score& score);
};
}  // namespace signal_art
