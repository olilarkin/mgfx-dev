#pragma once
#include "mgfx_audio_decode.h"

#include <vector>

class SkCanvas;
namespace rotor {
constexpr int rate = 48000, seconds = 235, ticks = 25;
struct Cue {
    float hz, bass, body, metal, rasp, air, hit, spin;
};
using Score = std::vector<Cue>;
Score compose();
mgfx::AudioData renderAudio(const Score& score);

class RotorDemo {
public:
    void draw(SkCanvas* canvas, const Score& score, float time);
};
}  // namespace rotor
