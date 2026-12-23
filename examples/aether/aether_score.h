#pragma once

#include "mgfx_audio_decode.h"

#include <memory>

namespace aether {

// Composes and synthesizes the 150-second stereo score at 48 kHz: strings,
// glass bells, filtered noise and a double heartbeat at 80 BPM, then echoes,
// a small hall and a soft limiter. Takes a few seconds in a release build.
mgfx::AudioData synthesizeScore();

// The same synthesis in short steps, for platforms without threads.
class ScoreSynthesis {
public:
    ScoreSynthesis();
    ~ScoreSynthesis();
    bool step();             // renders a few milliseconds of work, false once the score is complete
    mgfx::AudioData take();  // the finished score

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace aether
