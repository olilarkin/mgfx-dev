#include "../examples/box3d/modal_synth.h"

#include <cstdio>
#include <vector>

using sculpture::ModalSynth;
using sculpture::Strike;

static Strike plank(float length, float x) {
    Strike s;
    s.wood({length / 2, 0.22f, 0.42f}, {x, 0.22f, 0}, {0, 1, 0}, 7, false);
    s.excite(4, 5, 0.7f, 12);
    return s;
}

int main() {
    auto end = plank(2.5f, 1.25f);
    auto center = plank(2.5f, 0);
    auto shorter = plank(1.6f, 0.8f);
    if (!center.count || center.count >= end.count || std::abs(Strike::shape(1, 0)) > 1e-4f) {
        std::puts("A center hit should suppress antisymmetric bending modes");
        return 1;
    }
    auto frequency = [](Strike::Mode mode) {
        return std::acos(mode.a / (2 * std::sqrt(-mode.b))) * Strike::rate / 6.2831853f;
    };
    if (!(frequency(shorter.modes[0]) > frequency(end.modes[0]))) {
        std::puts("A shorter plank should ring higher");
        return 1;
    }

    constexpr int frames = Strike::rate / 2;
    std::vector<float> whole(2 * frames), chunks(2 * frames);
    ModalSynth synth;
    synth.trigger(end);
    synth.render(whole.data(), frames);
    synth.trigger(end);
    for (int i = 0; i < frames; i += 127)
        synth.render(chunks.data() + 2 * i, std::min(frames - i, 127));
    if (whole != chunks) {
        std::puts("Audio changed with callback size");
        return 1;
    }
    double left = 0, right = 0, tail = 0;
    for (int i = 0; i < frames; ++i) {
        float l = whole[2 * i], r = whole[2 * i + 1];
        if (i < 12 && (l != 0 || r != 0))
            return 1;
        left += l * l;
        right += r * r;
        if (i >= frames / 3)
            tail += l * l + r * r;
    }
    if (!(left > 0 && right > left && tail < (left + right) * 0.001)) {
        std::puts("Expected a right-panned strike followed by decay");
        return 1;
    }

    // Simultaneous hits beyond the voice limit must stay bounded and settle.
    for (int i = 0; i < 100; ++i)
        synth.trigger(end);
    synth.render(whole.data(), frames);
    for (float v : whole)
        if (!std::isfinite(v) || std::abs(v) > 0.501f)
            return 1;
    synth.render(whole.data(), frames);
    for (float v : whole)
        if (v != 0)
            return 1;
    return 0;
}
