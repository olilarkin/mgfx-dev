#pragma once
#include "mgfx_audio_decode.h"
#include "mgfx_shader.h"

#include <vector>

class SkCanvas;
namespace vortex {
constexpr int rate = 48000, seconds = 32, frames = rate * seconds;
enum Voice { Kick, Sub, Bell, Hat };
struct Note {
    Voice voice;
    int start;
    float hz, gain, pan;
};
using Score = std::vector<Note>;
Score compose();
mgfx::AudioData renderAudio(const Score& score);

class VortexDemo {
    mgfx::RuntimeShader shader;

public:
    bool init();
    void draw(SkCanvas* canvas, const Score& score, float time);
};
}  // namespace vortex
