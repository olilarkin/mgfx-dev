#include "signal_demo.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace signal_art {
// Sixteenths at 120 BPM. Each row describes a different instrument's accents.
Score compose(int piece) {
    constexpr unsigned kicks[] = {0x0901, 0x1111, 0x0401, 0x4941};
    constexpr unsigned ticks[] = {0xb4a4, 0x4444, 0x4040, 0xa92a};
    constexpr unsigned tones[] = {0x2048, 0x5295, 0x0921, 0x24a5};
    constexpr int roots[][6] = {
        {0, 0, -1, 5, 0, -7}, {0, 3, -2, -5, 7, 0}, {-5, 0, 2, -2, 5, -5}, {0, -5, 3, -2, 7, 0}};
    constexpr int melody[] = {0, 7, 12, 15, 19, 14, 7, 3, 12, 19, 22, 14, 15, 7, 2, 10};
    Score score;
    // Work in 64ths. Quantize once, including stereo delay taps, for both renderers.
    auto emit = [&](Voice voice, int pulse, float hz, float level, float pan) {
        int sample = (pulse * rate + 16) / 32;
        score.push_back({voice, sample, hz, level, pan});
        if (voice != Tone && voice != Tick)
            return;
        for (int e = 1; e <= 2; ++e) {
            sample += int(.375f * rate + .5f);
            if (sample >= length * rate)
                break;
            level *= piece == 0 ? .19f : .32f;
            pan = -pan;
            score.push_back({voice, sample, hz, level, pan});
        }
    };
    for (int step = 0; step < length * 8; ++step) {
        int bar = step / 16, i = step % 16, section = bar / 4, pulse = step * 4;
        unsigned bit = 1u << i;
        float root = 55.f * std::exp2((roots[piece][section] + (bar % 4 == 3 ? -2 : 0)) / 12.f);
        float pan = .78f * std::sin(step * 2.4f + .4f);
        bool intro = bar < 2, drop = section == 3, peak = section == 4, ending = bar >= 22;
        bool fill = bar % 4 == 3 && i >= 12;
        if (bar == 23 && i >= 5)
            continue;
        if (!drop && !fill &&
            ((intro || ending) ? i == 0 : ((kicks[piece] & bit) || (peak && i == 14 && bar % 2))))
            emit(Kick, pulse, root, (piece == 2 ? .4f : .62f) * (i == 0 ? 1.f : .82f), 0);
        if (i == 0 && piece != 0 && (!ending || bar == 22))
            emit(Wash, pulse, root * 2, (piece == 2 || drop) ? .17f : .09f, pan);
        if (!intro && !drop && !ending &&
            (i == 0 || (piece != 2 && (i == 6 || i == 11)) || (peak && i == 9)))
            emit(Bass, pulse, root * (i == 6 ? 1.5f : i == 9 ? 2.f : 1.f), .32f, pan * .21f);
        if (!ending && ((ticks[piece] & bit) || (peak && i % 4 == 3) || fill) &&
            (!intro || i % 4 == 2) && (!drop || fill)) {
            int repeat = fill ? (peak ? 4 : 2) : 1;
            for (int j = 0; j < repeat; ++j)
                emit(Tick, pulse + j * 4 / repeat, 2300.f + 151 * i + j * 370,
                     .18f / (1 + .38f * j), j % 2 ? -pan : pan);
        }
        unsigned motif = tones[piece];
        if (section == 2)
            motif = ((motif << 3) | (motif >> 13)) & 65535u;
        if (peak)
            motif |= 0x4242;
        if ((drop ? (i == 0 || i == 7 || i == 12) : bool(motif & bit)) && (!ending || i < 8)) {
            int index = (i + bar % 4 * 3 + section * 5) % 16;
            if (section == 5)
                index = 15 - index;
            float hz = root * (piece == 0 ? 16.f : 4.f) * std::exp2(melody[index] / 12.f);
            if (drop)
                hz *= .5f;
            emit(Tone, pulse, hz, piece == 0 ? .095f : .19f, -pan);
            if ((piece == 2 && !intro) || (section == 2 && i % 2 == 0))
                emit(Tone, pulse + (piece == 2 ? 0 : 3), hz * 1.501f, .095f, pan);
        }
    }
    std::stable_sort(score.begin(), score.end(),
                     [](auto& a, auto& b) { return a.sample < b.sample; });
    return score;
}

mgfx::AudioData synthesize(const Score* scores, int first, int pieces) {
    mgfx::AudioData audio;
    audio.channels = 2;
    audio.sampleRate = rate;
    audio.duration = float(pieces * length);
    constexpr int frames = rate * length;
    audio.samples.resize(2 * pieces * frames);
    for (int p = 0; p < pieces; ++p) {
        int piece = (first + p) % count;
        float* out = audio.samples.data() + 2 * p * frames;
        uint32_t seed = 123;
        for (auto n : scores[piece]) {
            int start = n.sample;
            float decay = piece == 0 ? 42.f : piece == 2 ? 2.7f : piece == 1 ? 7.f : 12.f;
            const float durations[] = {.55f, .08f, 7 / decay, .57f, 3.8f};
            int end = std::min(frames - start, int(rate * durations[n.voice]));
            for (int j = 0; j < end; ++j) {
                float t = float(j) / rate, a = 6.2831853f * n.hz * t;
                float s = 0;
                switch (n.voice) {
                    case Kick:
                        s = std::sin(a + 21 * (1 - std::exp(-52 * t))) * std::exp(-10 * t);
                        break;
                    case Tick:
                        seed = seed * 1664525u + 1013904223u;
                        s = (float(seed >> 8) / 16777216.f - .5f + .6f * std::sin(a)) *
                            std::exp(-105 * t);
                        break;
                    case Bass:
                        if (piece == 3)
                            a += 2.6f * std::sin(2 * a) * std::exp(-8 * t);
                        s = std::tanh(1.7f * std::sin(a) + .32f * std::sin(3 * a)) *
                            std::exp(-5 * t) * (1 - std::exp(-24 * t));
                        break;
                    case Tone:
                        s = std::sin(a + (piece == 3 ? 4.f : 1.3f) * std::sin(a * 2.01f) *
                                             std::exp(-22 * t)) *
                            std::exp(-decay * t);
                        break;
                    case Wash:
                        s = (std::sin(a) + .55f * std::sin(a * 1.501f) +
                             .4f * std::sin(a * 2.008f)) *
                            std::sin(3.14159265f * t / 3.8f) * std::exp(-.65f * t);
                        break;
                }
                s *= n.level * std::min({1.f, j / 32.f, (end - j) / 128.f});
                int k = start + j;
                out[2 * k] += s * (1 - n.pan);
                out[2 * k + 1] += s * (1 + n.pan);
            }
        }
        for (int k = 0; k < frames * 2; ++k) {
            out[k] = .84f * std::tanh(out[k]) * std::min(1.f, (frames * 2 - k) / float(rate / 2));
        }
    }
    return audio;
}
}  // namespace signal_art
