#pragma once

#include <array>
#include <cmath>

namespace aether {

// The 150-second loop: ten scenes and the transitions between them.
struct Cycle {
    static constexpr double duration = 150.0;
    static constexpr int count = 10;
    static constexpr std::array<const char*, count> chapters = {
        "Origin", "Galaxy", "Iris", "Ocean", "Whale",
        "Flock", "Metropolis", "Mercury", "Heart", "Resonance"};
    static constexpr std::array<double, count> cues = {0, 9, 23, 38, 53, 68, 83, 98, 113, 128};
    struct Range { double lower, upper; };
    static constexpr std::array<Range, count> changes = {{
        {0.8, 8.6}, {14, 21}, {29, 36}, {44, 51}, {59, 66},
        {74, 81}, {89, 96}, {104, 111}, {119, 125}, {139, 149}}};

    static double wrap(double seconds) { return seconds - duration * std::floor(seconds / duration); }

    // Source scene, destination scene, transition fraction, time.
    struct Stage { float from, to, fraction, time; };
    static Stage stage(double time) {
        const double t = wrap(time);
        for (int i = 0; i < count; ++i) {
            const auto& c = changes[static_cast<size_t>(i)];
            if (t < c.upper) {
                const double u = std::max(0.0, (t - c.lower) / (c.upper - c.lower));
                return {float(i), float((i + 1) % count), float(u), float(t)};
            }
        }
        return {0, 1, 0, float(t)};
    }
    static int index(double t) {
        const Stage s = stage(t);
        return int(s.fraction < 0.5f ? s.from : s.to);
    }
};

} // namespace aether
