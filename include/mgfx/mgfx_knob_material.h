#pragma once

#include "mgfx_types.h"
#include "mgfx_shader.h"

#include <cstdint>

namespace mgfx {

enum class BevelTechnique {
    Smooth = 0,
    ChiselHard = 1,
    ChiselSoft = 2,
};

enum class KnobFinish { Plain, Brushed, Chrome, Rubber, Bakelite, Acrylic, Knurled, Grooved, Emissive };

struct MGFX_API KnobMaterial {
    uint32_t baseColor = 0xFF2A2A2A;
    uint32_t specularColor = 0xFFFFFFFF;

    float metallic = 0.0f;
    float roughness = 0.5f;

    float bevelSize = 0.15f;
    float bevelDepth = 1.0f;
    float bevelProfile = 0.0f;
    BevelTechnique bevelTechnique = BevelTechnique::Smooth;
    float domeHeight = 1.0f;
    float capSize = 0.0f;

    float lightAngle = -45.f;
    float lightElevation = 45.f;
    float ambientStrength = 0.3f;

    float noiseAmount = 0.0f;
    float rimLight = 0.1f;

    float shadowOpacity = 0.6f;
    float shadowBlur = 12.f;
    float shadowDistance = 8.f;

    KnobFinish finish = KnobFinish::Plain;
    float relief = 1.f; // negative for engraving, zero for paint
    float grooves = 28.f;

    bool operator==(const KnobMaterial&) const = default;
    static KnobMaterial DarkPlastic();
    static KnobMaterial BrushedMetal();
    static KnobMaterial Chrome();
    static KnobMaterial SoftRubber();
    static KnobMaterial BlackAnodized();
    static KnobMaterial Cream();
    static KnobMaterial Bakelite();
    static KnobMaterial Acrylic();
    static KnobMaterial Knurled();
    static KnobMaterial Grooved();
    static KnobMaterial Illuminated();
};

MGFX_API RuntimeShader createKnobMaterialShader();

} // namespace mgfx
