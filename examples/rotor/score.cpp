#include "rotor_demo.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace rotor {
Score compose() {
    // Twenty 40 ms cues per line. Pitch in semitones above 32 Hz, then five
    // square-root companded band levels. The bass byte also selects the octave pair.
    static constexpr const char* rows[] = {
#include "gestures.inc"
    };
    Score score;
    Cue prev{};
    for (int i = 0; i < seconds * ticks; ++i) {
        const char* p = rows[i / 20] + 6 * (i % 20);
        int packed = p[1] - '0';
        auto level = [](int n) { return float(n * n) / 225.f; };
        Cue c{};
        c.hz = 32.f * std::exp2((p[0] - 'A' + 24 * (packed >> 4)) / 12.f);
        c.bass = level(packed & 15);
        c.body = level(p[2] - 'A');
        c.metal = level(p[3] - 'A');
        c.rasp = level(p[4] - 'A');
        c.air = level(p[5] - 'A');
        c.hit = std::clamp(std::max({c.bass - prev.bass, c.body - prev.body, c.metal - prev.metal,
                                     c.rasp - prev.rasp, c.air - prev.air}) *
                               1.6f,
                           prev.hit * .51f, 1.f);
        c.spin = prev.spin + (.25f + 2 * c.body + 4 * c.hit * c.hit + 2 * c.rasp) / ticks;
        score.push_back(c);
        prev = c;
    }
    score.push_back({});
    return score;
}

mgfx::AudioData renderAudio(const Score& score) {
    mgfx::AudioData audio;
    audio.channels = 2;
    audio.duration = seconds;
    audio.sampleRate = rate;
    audio.samples.resize(2 * rate * seconds);
    constexpr int stride = rate / ticks;
    constexpr float tau = 6.2831853f;
    float sub = 0, carrier = 0, mod = 0, rotor = 0, lastNoise = 0, held = 0;
    uint32_t seed = 113;
    for (int i = 0; i < rate * seconds; ++i) {
        auto& a = score[i / stride];
        auto& b = score[i / stride + 1];
        float f = float(i % stride) / stride;
        auto mix = [f](float x, float y) { return x + (y - x) * f; };
        float lo = mix(a.bass, b.bass), body = mix(a.body, b.body), edge = mix(a.metal, b.metal);
        float grit = mix(a.rasp, b.rasp), air = mix(a.air, b.air), hit = mix(a.hit, b.hit);
        float hz = mix(a.hz, b.hz);
        auto advance = [](float& phase, float freq) {
            phase += freq * (tau / rate);
            if (phase >= tau)
                phase -= tau;
        };
        auto fundamental = [](float h) {
            while (h > 90)
                h *= .5f;
            return h;
        };
        advance(sub, mix(fundamental(a.hz), fundamental(b.hz)) + hit * hit * 53);
        advance(carrier, hz + 42 * edge);
        advance(mod, 67 + hz * (1.41f + grit * 4) + hit * 380);
        advance(rotor, 11 + body * 58 + air * 126);
        seed = 1664525u * seed + 1013904223u;
        float noise = float(seed >> 8) / 8388608.f - 1;
        if (i % (4 + int(a.air * 40)) == 0)
            held = noise;
        float gate = .65f + .35f * std::tanh(5 * std::sin(rotor));
        float bend = std::sin(mod + grit * held * 3);
        float low = lo * std::sin(sub + .38f * std::sin(carrier));
        float growl = body * std::sin(carrier + (1 + edge * 6) * bend);
        float clang = edge * std::sin(5 * carrier + 4 * bend + 2 * std::sin(3 * mod));
        float crack =
            grit * (held + .55f * std::sin(9 * mod + 4 * held)) + air * (noise - lastNoise) * .42f;
        lastNoise = noise;
        float mid =
            .82f * low + .48f * growl + (.34f + .66f * gate) * (.42f * clang + .38f * crack);
        float side = .23f * std::sin(.0013f * i) * (clang - crack) +
                     .13f * edge * std::sin(4 * carrier - mod);
        // Cross-feed short reflections from the opposite channel.
        for (int ch = 0; ch < 2; ch++) {
            int delay = ch ? 1823 : 1249;
            float echo = i >= delay ? audio.samples[2 * (i - delay) + 1 - ch] : 0;
            audio.samples[2 * i + ch] =
                .78f * std::tanh(1.48f * (mid + (ch ? side : -side)) + .29f * echo);
        }
    }
    return audio;
}
}  // namespace rotor
