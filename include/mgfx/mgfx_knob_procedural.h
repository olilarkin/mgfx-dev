#pragma once

#include "mgfx_knob_morphology.h"

namespace mgfx {

enum class EdgeFeatureShape {
    Rectangular = 0,
    Rounded = 1,
    Triangular = 2,
    Sinusoidal = 3,
    Scalloped,
};

enum class KnobShape { Round, ChickenHead, Asymmetric };

enum class PointerStyle {
    None = 0,
    Notch = 1,
    Line = 2,
    Dot = 3,
    Arrow = 4,
};

struct MGFX_API ProceduralKnobParams {
    int numTeeth = 0;
    float toothDepth = 0.15f;
    float toothDuty = 0.5f;
    EdgeFeatureShape toothShape = EdgeFeatureShape::Rectangular;

    float cornerRadius = 0.f;

    PointerStyle pointer = PointerStyle::Notch;
    float pointerSize = 0.15f;
    float pointerWidth = 0.08f;

    bool hasSkirt = false;
    float skirtWidth = 0.12f;

    float innerRadiusRatio = 0.75f;
    KnobShape shape = KnobShape::Round;
    float edgeRounding = 0.f;
    float capRadius = 0.f; // zero omits the cap
    float gripWidth = 0.f;
    float pointerInset = .08f;
    bool operator==(const ProceduralKnobParams&) const = default;
};

MGFX_API KnobMorphology buildProceduralKnob(const ProceduralKnobParams& params);

} // namespace mgfx
