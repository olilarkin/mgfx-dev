#pragma once

#include "mgfx_types.h"
#include "mgfx_shader.h"

#include <cstdint>

namespace mgfx {

struct MGFX_API KnobMaterial {
    uint32_t baseColor = 0xFF2A2A2A;
    uint32_t specularColor = 0xFFFFFFFF;

    float metallic = 0.0f;
    float roughness = 0.5f;
    float bevelSize = 0.15f;

    float lightAngle = -45.f;
    float lightElevation = 45.f;
    float ambientStrength = 0.3f;

    float noiseAmount = 0.0f;
    float rimLight = 0.1f;

    static KnobMaterial DarkPlastic();
    static KnobMaterial BrushedMetal();
    static KnobMaterial Chrome();
    static KnobMaterial SoftRubber();
    static KnobMaterial BlackAnodized();
    static KnobMaterial Cream();
};

MGFX_API RuntimeShader createKnobMaterialShader();

} // namespace mgfx
