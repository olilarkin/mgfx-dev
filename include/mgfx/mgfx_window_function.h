#pragma once

// Window functions for FFT/spectral analysis.
// Standalone header with no dependencies on the widget system.

#include <cmath>
#include <cstddef>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

namespace mgfx {

/// Window function types for FFT.
enum class WindowType {
    Rectangular,
    Hann,
    Hamming,
    BlackmanHarris
};

/// Fill a buffer with window function coefficients.
/// @param output Destination buffer (size N)
/// @param N Window length
/// @param type Window function type
/// @note Can be called once and cached. The coefficients can then be applied
///       by multiplying: samples[i] *= window[i]
inline void computeWindow(float* output, size_t N, WindowType type) {
    for (size_t i = 0; i < N; ++i) {
        float x = static_cast<float>(i) / static_cast<float>(N - 1);
        switch (type) {
            case WindowType::Rectangular:
                output[i] = 1.0f;
                break;
            case WindowType::Hann:
                output[i] = 0.5f * (1.0f - std::cos(2.0f * static_cast<float>(M_PI) * x));
                break;
            case WindowType::Hamming:
                output[i] = 0.54f - 0.46f * std::cos(2.0f * static_cast<float>(M_PI) * x);
                break;
            case WindowType::BlackmanHarris:
                output[i] = 0.35875f
                    - 0.48829f * std::cos(2.0f * static_cast<float>(M_PI) * x)
                    + 0.14128f * std::cos(4.0f * static_cast<float>(M_PI) * x)
                    - 0.01168f * std::cos(6.0f * static_cast<float>(M_PI) * x);
                break;
        }
    }
}

} // namespace mgfx
