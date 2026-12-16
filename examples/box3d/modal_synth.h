#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <glm/glm.hpp>

namespace sculpture {

// Each strike contributes the responses of both contacting bodies. All mode
// shapes and filter coefficients are evaluated on the simulation thread.
struct Strike {
    static constexpr int rate = 48000;
    struct Mode {
        float a, b, drive;
        float y1 = 0, y2 = 0;
    };
    // Two objects, each with eight bending modes and three longitudinal modes.
    std::array<Mode, 22> modes{};
    int count = 0;
    float left = 0, right = 0;
    int age = 0;
    int contactSamples = 0;

    void addMode(float hz, float t60, float gain) {
        if (hz > 10000 || std::abs(gain) < 0.001f || count == int(modes.size()))
            return;
        // Poles at r exp(±i w). After t60 seconds the amplitude is 0.001.
        const float r = std::exp(-6.907755f / (rate * std::max(t60, 0.03f)));
        const float w = 6.2831853f * hz / rate;
        modes[count++] = {2 * r * std::cos(w), -r * r, gain * r * std::sin(w)};
    }

    void floor(float x, float z) {
        addMode(91, 0.115f, 0.34f * std::cos(0.25f * x));
        addMode(157, 0.093f, 0.32f * std::sin(0.63f * z));
        addMode(331, 0.063f, -0.28f * std::cos(0.86f * z));
        addMode(713, 0.052f, 0.24f * std::sin(1.43f * x));
    }

    // Free-free beam displacement at the strike, evaluated from the nearer
    // end for numerical stability. Odd modes vanish at the midpoint.
    static float shape(int i, float x) {
        constexpr float roots[] = {4.73004f, 7.85320f, 10.99561f, 14.13717f};
        constexpr float sigma[] = {0.982502f, 1.000777f, 0.999966f, 1.0000014f};
        float z = roots[i] * 0.5f * (1.f - std::min(std::abs(x), 1.f));
        float y = std::cosh(z) + std::cos(z) - sigma[i] * (std::sinh(z) + std::sin(z));
        return (i % 2 && x < 0 ? -0.5f : 0.5f) * y;
    }

    void wood(glm::vec3 half, glm::vec3 point, glm::vec3 normal, uint32_t id, bool supported) {
        // The long axis is the beam. Two transverse dimensions give two
        // bending families. Scale the model to tabletop-sized wood pieces.
        int axis = half.x >= half.y ? 0 : 1;
        if (half.z > half[axis])
            axis = 2;
        const float length = 2 * half[axis];
        const float x = point[axis] / half[axis];
        // Fixed grain variation per piece, never a new random pitch per hit.
        const float grain = 0.93f + 0.14f * float((id * 2654435761u) >> 16) / 65535.f;
        const float sustain = supported ? 0.68f : 1.f;
        for (int k = 1; k <= 2; ++k) {
            const int bend = (axis + k) % 3;
            const float h = 2 * half[bend];
            const float force = 0.14f + 0.86f * std::abs(normal[bend]);
            // Thin-beam scaling h/L² with a high-mode correction for
            // shear and rotary inertia in the thicker blocks.
            constexpr float ratios[] = {1.f, 2.7565f, 5.4039f, 8.933f};
            for (int i = 0; i < 4; ++i) {
                float ratio = ratios[i];
                float hz = 1750.f * grain * h * ratio /
                           (length * std::sqrt(length * length + 9 * h * h * ratio));
                float decay = sustain * 0.205f / (1.f + hz * 0.0007f + 0.13f * i);
                // Small wooden pieces radiate low frequencies inefficiently.
                float radiation = hz / (hz + 320.f);
                addMode(hz, decay, force * shape(i, x) * radiation / (1.f + 0.16f * i));
            }
        }
        for (int k = 0; k < 3; ++k) {
            float speed = k == axis ? 1900.f : 1020.f;
            float displacement = std::sin(1.5707963f * point[k] / half[k]);
            addMode(speed * grain / (2 * half[k]), 0.059f * sustain,
                    (0.24f + 0.38f * std::abs(normal[k])) * displacement);
        }
    }

    void excite(float amplitude, float speed, float pan, int delay) {
        // Shorter contact under a hard strike excites more high modes.
        contactSamples = int(4 + 22.f / (1.f + 0.6f * speed));
        age = -delay;
        float gain = 0.042f * amplitude / (amplitude + 4.5f);
        left = gain * std::sqrt(0.5f * (1.f - pan));
        right = gain * std::sqrt(0.5f * (1.f + pan));
    }
};

class ModalSynth {
public:
    void trigger(const Strike& strike) {
        for (auto& voice : voices_) {
            if (voice.count == 0) {
                voice = strike;
                return;
            }
        }
        // At saturation leave existing decays intact instead of cutting voices.
    }

    void render(float* stereo, int frames) {
        std::fill_n(stereo, frames * 2, 0.f);
        for (auto& v : voices_) {
            if (!v.count)
                continue;
            for (int frame = 0; frame < frames; ++frame) {
                int t = v.age++;
                if (t < 0)
                    continue;
                if (t >= Strike::rate / 4) {
                    v.count = 0;
                    break;
                }
                // Unit-area, finite-duration contact force into the resonators.
                float force = 0;
                if (t < v.contactSamples)
                    force = (1.f - std::cos(6.2831853f * t / v.contactSamples)) / v.contactSamples;
                float sample = 0;
                for (int j = 0; j < v.count; ++j) {
                    auto& m = v.modes[j];
                    float y = m.a * m.y1 + m.b * m.y2 + m.drive * force;
                    m.y2 = m.y1;
                    m.y1 = y;
                    sample += y;
                }
                stereo[2 * frame] += v.left * sample;
                stereo[2 * frame + 1] += v.right * sample;
            }
        }
        // Sparse early reflections from opposite sides of the stage.
        for (int i = 0; i < 2 * frames; i += 2) {
            const auto& a = history_[(cursor_ + 2048 - 541) % 2048];
            const auto& b = history_[(cursor_ + 2048 - 887) % 2048];
            const auto& c = history_[(cursor_ + 2048 - 1549) % 2048];
            history_[cursor_] = {stereo[i], stereo[i + 1]};
            for (int ch = 0; ch < 2; ++ch) {
                float v = stereo[i + ch] + 0.15f * a[1 - ch] + 0.09f * b[ch] - 0.065f * c[1 - ch];
                stereo[i + ch] = v / std::sqrt(1.f + 4.f * v * v);
            }
            cursor_ = (cursor_ + 1) % 2048;
        }
    }

private:
    std::array<Strike, 48> voices_{};
    std::array<std::array<float, 2>, 2048> history_{};
    size_t cursor_ = 0;
};

}  // namespace sculpture
