#include "vortex_demo.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace vortex {
Score compose() {
    Score score;
    // Sixteenths at 120 BPM. Delay taps are notes too, so they also move the image.
    constexpr int roots[] = {0, -3, 5, 2, 0, -3, -5, -5};
    constexpr int motif[] = {24, 31, 38, 27, 34, 31, 39, 38};
    for (int bar = 0; bar < 16; ++bar) {
        const float root = 55.f * std::exp2(roots[bar / 2] / 12.f);
        const bool quiet = bar == 7 || bar == 15;
        for (int step = 0; step < 16; ++step) {
            int at = (16 * bar + step) * (rate / 8);
            if (step % 4 == 0 && (!quiet || step == 0))
                score.push_back({Kick, at, 48, .64f, 0});
            if (!quiet && (step == 2 || step == 6 || step == 10 || step == 13))
                score.push_back({Sub, at, root * (step == 13 ? 1.5f : 1.f), .31f, 0});
            if (bar >= 4 && !quiet && (step % 4 == 2 || (bar >= 8 && step % 4 == 3)))
                score.push_back({Hat, at, 7050, step % 2 ? .045f : .11f, step % 2 ? -.4f : .4f});
            if (step == 0 || step == 7 || (step == 12 && !quiet) ||
                (bar >= 8 && bar < 14 && (step == 3 || step == 10))) {
                int index = (bar * 3 + step / 3) % 8;
                if (bar >= 12)
                    index = 7 - index;
                float hz = root * std::exp2(motif[index] / 12.f);
                float pan = index % 2 ? -.58f : .58f;
                score.push_back({Bell, at, hz, .19f, pan});
                score.push_back({Bell, (at + 3 * rate / 8) % frames, hz, .068f, -pan});
            }
        }
    }
    return score;
}

mgfx::AudioData renderAudio(const Score& score) {
    mgfx::AudioData audio;
    audio.channels = 2;
    audio.sampleRate = rate;
    audio.duration = seconds;
    audio.samples.resize(2 * frames);
    uint32_t seed = 17;
    constexpr int lengths[] = {rate / 2, rate / 3, 2 * rate, rate / 10};
    for (auto n : score) {
        int length = lengths[n.voice];
        for (int i = 0; i < length; ++i) {
            float t = float(i) / rate;
            float phase = 6.2831853f * n.hz * t;
            float s = 0;
            switch (n.voice) {
                case Kick:
                    s = std::sin(phase + 15 * (1 - std::exp(-64 * t))) * std::exp(-11 * t);
                    break;
                case Sub:
                    s = std::tanh(1.6f * std::sin(phase) + .42f * std::sin(phase * 2)) *
                        (1 - std::exp(-80 * t)) * std::exp(-7 * t);
                    break;
                case Bell:
                    s = (std::sin(phase + 2.3f * std::sin(phase * 2.01f) * std::exp(-14 * t)) +
                         .34f * std::sin(phase * 1.003f)) *
                        std::exp(-3.8f * t);
                    break;
                case Hat:
                    seed = seed * 1664525u + 1013904223u;
                    s = (float(seed >> 8) / 8388608.f - 1 + .4f * std::sin(phase)) *
                        std::exp(-65 * t);
                    break;
            }
            s *= n.gain * std::min({1.f, i / 48.f, (length - i) / 600.f});
            // Carry decays over the loop boundary.
            int k = 2 * ((n.start + i) % frames);
            audio.samples[k] += s * (1 - n.pan);
            audio.samples[k + 1] += s * (1 + n.pan);
        }
    }
    for (float& sample : audio.samples)
        sample = .9f * std::tanh(sample);
    return audio;
}
}  // namespace vortex
