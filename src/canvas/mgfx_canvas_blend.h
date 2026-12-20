#pragma once

#include "mgfx_canvas.h"
#include "include/core/SkBlendMode.h"

namespace mgfx {

inline SkBlendMode compositeOpToBlendMode(CompositeOperation op) {
    switch (op) {
        case CompositeOperation::SourceOver: return SkBlendMode::kSrcOver;
        case CompositeOperation::SourceIn: return SkBlendMode::kSrcIn;
        case CompositeOperation::SourceOut: return SkBlendMode::kSrcOut;
        case CompositeOperation::SourceAtop: return SkBlendMode::kSrcATop;
        case CompositeOperation::DestinationOver: return SkBlendMode::kDstOver;
        case CompositeOperation::DestinationIn: return SkBlendMode::kDstIn;
        case CompositeOperation::DestinationOut: return SkBlendMode::kDstOut;
        case CompositeOperation::DestinationAtop: return SkBlendMode::kDstATop;
        case CompositeOperation::Lighter: return SkBlendMode::kPlus;
        case CompositeOperation::Copy: return SkBlendMode::kSrc;
        case CompositeOperation::Xor: return SkBlendMode::kXor;
        case CompositeOperation::Multiply: return SkBlendMode::kMultiply;
        case CompositeOperation::Screen: return SkBlendMode::kScreen;
        case CompositeOperation::Overlay: return SkBlendMode::kOverlay;
        case CompositeOperation::Darken: return SkBlendMode::kDarken;
        case CompositeOperation::Lighten: return SkBlendMode::kLighten;
        case CompositeOperation::ColorDodge: return SkBlendMode::kColorDodge;
        case CompositeOperation::ColorBurn: return SkBlendMode::kColorBurn;
        case CompositeOperation::HardLight: return SkBlendMode::kHardLight;
        case CompositeOperation::SoftLight: return SkBlendMode::kSoftLight;
        case CompositeOperation::Difference: return SkBlendMode::kDifference;
        case CompositeOperation::Exclusion: return SkBlendMode::kExclusion;
        case CompositeOperation::Hue: return SkBlendMode::kHue;
        case CompositeOperation::Saturation: return SkBlendMode::kSaturation;
        case CompositeOperation::Color: return SkBlendMode::kColor;
        case CompositeOperation::Luminosity: return SkBlendMode::kLuminosity;
    }
    return SkBlendMode::kSrcOver;
}

} // namespace mgfx
