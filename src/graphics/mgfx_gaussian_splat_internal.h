#pragma once

#include "mgfx_gaussian_splat.h"
#include <cmath>

namespace mgfx::detail {

inline bool validSplat(const GaussianSplat& s) {
    for (float v : s.center) if (!std::isfinite(v)) return false;
    for (float v : s.scale) if (!std::isfinite(v) || v < 0) return false;
    for (float v : s.color) if (!(v >= 0 && v <= 1)) return false;
    float norm = 0;
    for (float v : s.rotation) norm += v * v;
    return norm > 0 && std::isfinite(norm);
}

} // namespace mgfx::detail
