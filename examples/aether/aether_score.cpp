// Aether score in D minor. Offline stereo synthesizer, 80 BPM.
// Ported from the original build-time tool: the app now renders it into
// memory on a worker thread (between frames on the web) and plays it as the
// presentation clock.
// Original Aether (Swift, AppKit, Metal) by Ivan Fioravanti:
// https://github.com/ivanfioravanti/aether
#include "aether_score.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <coroutine>
#include <cstdint>
#include <exception>
#include <vector>

#ifdef _MSC_VER
#pragma warning(disable : 4244 4305)  // the synthesis mixes float and double freely
#endif

namespace aether {
namespace {

constexpr int rate = 48000, frames = 150 * rate;
constexpr double tau = 6.283185307179586, beat = .75;

struct Pair { float left = 0, right = 0; };

float smooth(float f) { f = std::clamp(f, 0.f, 1.f); return f * f * (3 - 2 * f); }
double frequency(int midi) { return 440 * std::exp2((midi - 69) / 12.); }

// A coroutine that pauses at every co_await std::suspend_always.
struct Steps {
    struct promise_type {
        Steps get_return_object() { return Steps(std::coroutine_handle<promise_type>::from_promise(*this)); }
        std::suspend_always initial_suspend() noexcept { return {}; }
        std::suspend_always final_suspend() noexcept { return {}; }
        void return_void() {}
        void unhandled_exception() { std::terminate(); }
    };
    explicit Steps(std::coroutine_handle<promise_type> h) : handle(h) {}
    Steps(const Steps&) = delete;
    Steps& operator=(const Steps&) = delete;
    ~Steps() { handle.destroy(); }
    bool next() {
        if (!handle.done()) handle.resume();
        return !handle.done();
    }
    std::coroutine_handle<promise_type> handle;
};

struct Synth {
    std::vector<Pair> mix = std::vector<Pair>(frames);
    uint32_t seed = 48267;

    float noise() {
        seed = seed * 1664525u + 1013904223u;
        return (seed >> 8) * (2.f / 16777216) - 1;
    }
    void put(int i, float level, float pan) {
        mix[size_t(i)].left += level * (1 - pan);
        mix[size_t(i)].right += level * (1 + pan);
    }

    // String banks share a slow vibrato but drift independently in pitch and pan.
    Steps strings(double start, double duration, int midi, float level, float pan) {
        double f = frequency(midi), phase = tau * noise(), velocity = f * tau / rate;
        double wobble = noise() * tau;
        int first = int(rate * start), last = std::min(frames, first + int(duration * rate));
        for (int i = first; i < last; i++) {
            if ((i - first) % (rate / 2) == 0) co_await std::suspend_always{};
            float t = float(i - first) / rate;
            float a = smooth(t / 2.41f) * smooth((duration - t) / 3.25f);
            float v = std::sin(.62 * t + wobble);
            phase += velocity * (1. + .0013 * v + .00078 * std::sin(3.34 * t + wobble));
            float body = std::sin(phase) + .194 * std::sin(2 * phase + .36 * v)
                       + (.118 + .08 * v) * std::sin(phase * 3 + .7) + .049 * std::sin(phase * 4);
            put(i, body * level * a * (.91 + .09 * v), pan);
        }
    }
    void glass(double start, int note, float level, float pan, float decay = 1.27f) {
        double f = frequency(note), phase = 0;
        int first = int(start * rate), last = std::min(frames, first + int(6 * decay * rate));
        for (int i = first; i < last; i++) {
            float t = float(i - first) / rate;
            float e = std::exp(-t / decay);
            float a = smooth(t / .013f) * e;
            phase += tau * f / rate;
            float bell = std::sin(phase + .24 * e * std::sin(phase * 2.003))
                       + .261 * e * std::sin(phase * 2.001) + .129 * e * e * std::sin(phase * 3.012)
                       + .081 * e * e * e * std::sin(phase * 5.11);
            put(i, level * bell * a, pan);
        }
    }
    void thump(double start, float level, double f, float duration) {
        int first = int(start * rate), last = std::min(frames, first + int(duration * rate));
        double phase = 0;
        for (int i = first; i < last; i++) {
            float t = float(i - first) / rate;
            float env = smooth(t / .016) * std::exp(-5.8 * t / duration) * smooth((duration - t) / .05);
            phase += tau * f * (1. + 1.12 * std::exp(-24. * t)) / rate;
            put(i, level * env * (std::sin(phase) + .32 * std::sin(2 * phase) + .093 * std::sin(3 * phase)), 0);
        }
    }
    void air(double start, double length, float level, float pan, float filter) {
        float low = 0, high = 0;
        int first = int(start * rate), last = std::min(frames, first + int(length * rate));
        for (int i = first; i < last; i++) {
            float u = (i - first) / (length * rate);
            float env = smooth(u * 1.49f) * smooth((1 - u) * 3.03f);
            low += (noise() - low) * filter * (.37f + env * 1.13f);
            high += .017f * (low - high);
            put(i, (low - high) * env * level, pan * (1.7f * u - .85f));
        }
    }
    Steps song() {
        // Each five-beat measure lasts 3.75 s. Two measures per voicing.
        static const int chords[][6] = {
            {26, 45, 50, 57, 64, 65}, {22, 41, 50, 57, 60, 65}, {29, 41, 48, 57, 60, 67}, {24, 43, 48, 55, 62, 64},
            {26, 45, 50, 57, 64, 69}, {22, 46, 53, 57, 60, 65}, {19, 43, 50, 58, 62, 69}, {26, 45, 50, 57, 64, 65},
            {22, 41, 50, 57, 60, 65}, {24, 43, 48, 55, 62, 67}, {26, 38, 45, 53, 57, 64}, {29, 41, 48, 57, 60, 67},
            {22, 41, 46, 53, 60, 62}, {21, 40, 45, 52, 59, 64}, {26, 38, 45, 53, 57, 64}, {22, 41, 50, 57, 60, 65},
            {19, 43, 50, 55, 58, 62}, {24, 43, 48, 55, 62, 64}, {26, 45, 50, 53, 57, 64}, {26, 38, 45, 50, 57, 62}};
        static const int melody[][5] = {{74, 81, 76, 77, 69}, {72, 74, 69, 65, 62}, {69, 72, 79, 77, 76}, {67, 74, 76, 72, 67}};
        for (int bar = 0; bar < 20; bar++) {
            double start = 10 * bar * beat;
            const auto& c = chords[bar];
            float weight = bar == 0 ? .51f : (bar >= 18 ? .67f : 1.f);
            for (auto s = strings(start, 10.63, c[0], .131 * weight, 0); s.next();) co_await std::suspend_always{};
            for (int n = 1; n <= 5; n++) {
                float val = (n < 3 ? .045 : .026) * weight;
                for (auto s = strings(start + .033 * n, 10.18, c[n], val, -.48); s.next();) co_await std::suspend_always{};
                for (auto s = strings(start + .14 + .06 * n, 10.07, c[n], val, .48); s.next();) co_await std::suspend_always{};
            }
            if (bar < 19) {
                thump(start + .126, .161, frequency(c[0]), 2.52);
                if (bar > 0) air(start - 2.91, 4.32, .083, (bar % 2 ? 1 : -1), .126);
                co_await std::suspend_always{};
            }
            const double pattern[] = {0, 2.5, 4, 6.5, 8};
            for (int n = 0; n < 5; n++) {
                if (bar == 0 || bar == 19 || (bar % 2 && n == 3)) continue;
                int note = melody[bar % 4][n];
                if (bar >= 12) note = c[1 + (n * 3) % 5] + 12;
                float amp = (n == 0 ? .103f : .054f);
                if (bar == 6 || bar == 7 || bar >= 15) amp *= .48;
                glass(start + pattern[n] * beat, note, amp, .36 * noise(), 1.43);
                co_await std::suspend_always{};
            }
            if (bar >= 8 && bar <= 13) {
                const int arpeggio[] = {1, 3, 4, 2, 5, 3, 4, 2, 3, 5};
                for (int n = 0; n < 20; n++) {
                    int note = c[arpeggio[n % 10]];
                    glass(start + n * beat * .5, note + (n % 5 == 0 ? 0 : 12), n % 5 == 0 ? .075 : .034,
                          (n % 2 ? .49 : -.49), .225);
                    if (n % 4 == 0 && bar >= 10) thump(start + n * beat * .5, .23, frequency(c[0]), .59);
                    co_await std::suspend_always{};
                }
            }
        }
        // The spark, surf, low calls and double pulse mirror the visual events.
        glass(.072, 86, .079, -.08, 2.48);
        glass(.82, 81, .084, .19, 2.93);
        glass(2.32, 76, .067, -.13, 2.76);
        for (int i = 0; i < 6; i++) {
            air(32 + i * 3.85, 6.1, .116, i % 2 ? 1 : -1, .078);
            co_await std::suspend_always{};
        }
        for (int i = 0; i < 3; i++) {
            double phase = 0;
            for (int n = 0; n < rate * 5; n++) {
                double u = double(n) / (rate * 5);
                phase += tau * frequency(i == 1 ? 50 : 45) * (1 + .124 * std::sin(u * 4.9)) / rate;
                put(rate * (48 + i * 4) + n, .074 * std::sin(phase + .63 * std::sin(phase * 2)) * smooth(u * 4) * smooth(2. - 2. * u),
                    .31 * std::cos(u * 4));
            }
            co_await std::suspend_always{};
        }
        for (int i = 0; i < 21; i++) {
            double t = 111 + 1.5 * i;
            float a = .312 * smooth((i + 1) * .25f) * smooth((21 - i) * .22f);
            thump(t + .165, a, 48, .473);
            thump(t + .435, a * .67, 67, .326);
            co_await std::suspend_always{};
        }
        glass(142.57, 69, .099, -.21, 1.53);
        glass(144.07, 74, .08, .17, 1.91);
        glass(146.28, 86, .042, 0, 1.68);
    }

    struct Delay {
        std::vector<float> ring;
        int head = 0;
        float lp = 0;
        Delay(int length) : ring(size_t(length)) {}
        float tick(float input, float fb, float damp) {
            float v = ring[size_t(head)];
            lp += (v - lp) * damp;
            ring[size_t(head)] = input + lp * fb;
            if (++head == int(ring.size())) head = 0;
            return v;
        }
    };
    Steps master() {
        Delay echoL(27007), echoR(36007);
        std::array<Delay, 8> hall = {2719, 3011, 3457, 3833, 4027, 4441, 4951, 5387};
        float peak = .01f, l = 0, r = 0;
        for (int i = 0; i < frames; i++) {
            if (i % (rate / 4) == 0) co_await std::suspend_always{};
            auto& s = mix[size_t(i)];
            float wetL = echoL.tick(s.right, .32f, .35f), wetR = echoR.tick(s.left, .35f, .39f);
            s.left += .26f * wetL;
            s.right += .26f * wetR;
            l += .021f * (s.left - l);
            r += .021f * (s.right - r);
            for (size_t j = 0; j < 8; j++) {
                float v = hall[j].tick((j % 2 ? s.right - r : s.left - l), .866f, .48f);
                if (j % 2) wetL += v * .76f; else wetR += v * .76f;
            }
            float e = smooth(float(i) / (rate * .035f)) * smooth(float(frames - i) / (rate * 3.84f));
            s.left = std::tanh((s.left + .174f * wetL) * 1.54f) * e;
            s.right = std::tanh((s.right + .174f * wetR) * 1.54f) * e;
            peak = std::max({peak, std::abs(s.left), std::abs(s.right)});
        }
        for (auto& s : mix) { s.left *= .864f / peak; s.right *= .864f / peak; }
    }
};

} // namespace

struct ScoreSynthesis::Impl {
    Synth synth;
    Steps song = synth.song();
    Steps master = synth.master();
};

ScoreSynthesis::ScoreSynthesis() : impl_(std::make_unique<Impl>()) {}
ScoreSynthesis::~ScoreSynthesis() = default;

bool ScoreSynthesis::step() {
    return impl_->song.next() || impl_->master.next();
}

mgfx::AudioData ScoreSynthesis::take() {
    const auto& mix = impl_->synth.mix;
    mgfx::AudioData audio;
    audio.channels = 2;
    audio.sampleRate = rate;
    audio.duration = float(frames) / rate;
    audio.samples.resize(size_t(frames) * 2);
    for (size_t i = 0; i < mix.size(); ++i) {
        audio.samples[2 * i] = mix[i].left;
        audio.samples[2 * i + 1] = mix[i].right;
    }
    return audio;
}

mgfx::AudioData synthesizeScore() {
    ScoreSynthesis synthesis;
    while (synthesis.step()) {}
    return synthesis.take();
}

} // namespace aether
