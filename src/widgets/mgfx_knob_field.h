#pragma once

#include "mgfx_knob_morphology.h"
#include "include/core/SkShader.h"

namespace skgpu::graphite {
class Recorder;
}

namespace mgfx::knob_detail {

// In knob-local coordinates, one unit is the outer radius.
sk_sp<SkShader> contourMap(const Path2D& path, skgpu::graphite::Recorder* recorder);

} // namespace mgfx::knob_detail
