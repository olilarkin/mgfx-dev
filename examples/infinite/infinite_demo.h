#pragma once
#include "mgfx_audio_decode.h"
#include "mgfx_shader.h"

class SkCanvas;
class InfiniteDemo {
public:
    static constexpr int octave = 8, duration = 4 * octave;
    static mgfx::AudioData compose();
    bool init();
    void draw(SkCanvas* canvas, float seconds);

private:
    mgfx::RuntimeShader shader;
};
