#include "mgfx_knob_material.h"

#include <cmath>

namespace mgfx {

static const char* kKnobMaterialSkSL = R"(
uniform float2 iCenter;
uniform float  iRadius;
uniform float4 iBaseColor;
uniform float4 iSpecColor;
uniform float  iMetallic;
uniform float  iRoughness;
uniform float  iBevelSize;
uniform float  iBevelDepth;
uniform float  iBevelProfile;
uniform float  iTechnique;
uniform float  iDomeHeight;
uniform float  iCapSize;
uniform float2 iLightDir;
uniform float  iLightZ;
uniform float  iAmbient;
uniform float  iNoise;
uniform float  iRimLight;
uniform float  iHover;
uniform float  iPress;

float hash(vec2 p) {
    vec3 p3 = fract(vec3(p.xyx) * 0.1031);
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.x + p3.y) * p3.z);
}

float noise2d(vec2 p) {
    vec2 i = floor(p);
    vec2 f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    float a = hash(i);
    float b = hash(i + vec2(1.0, 0.0));
    float c = hash(i + vec2(0.0, 1.0));
    float d = hash(i + vec2(1.0, 1.0));
    return mix(mix(a, b, f.x), mix(c, d, f.x), f.y);
}

// Bevel profile curve: maps t (0-1 across bevel) to height factor (1 at inner edge, 0 at outer)
// profile < 0: concave (cove), profile == 0: linear, profile > 0: convex (round)
float bevelCurve(float t, float profile) {
    if (profile > 0.01) {
        // Convex: round outward (Photoshop "Round" contour)
        float p = profile;
        return pow(1.0 - t, 1.0 + p * 2.0);
    } else if (profile < -0.01) {
        // Concave: cove inward
        float p = -profile;
        return 1.0 - pow(t, 1.0 + p * 2.0);
    }
    // Linear
    return 1.0 - t;
}

vec4 main(vec2 fragCoord) {
    vec2 p = fragCoord - iCenter;
    float dist = length(p) / iRadius;

    if (dist > 1.0) {
        return vec4(0.0);
    }

    float d = clamp(dist, 0.0, 0.999);
    float bevelStart = 1.0 - iBevelSize;
    float inBevel = step(bevelStart, d);
    float t = clamp((d - bevelStart) / max(iBevelSize, 0.001), 0.0, 1.0);

    // Dome height profile: capSize blends from hemisphere (0) to flat cylinder (1)
    float domeH = mix(sqrt(1.0 - d * d), 1.0, iCapSize);
    float bevelH = mix(sqrt(1.0 - bevelStart * bevelStart), 1.0, iCapSize);

    float h;
    if (d > bevelStart) {
        float curve = bevelCurve(t, iBevelProfile);

        if (iTechnique < 0.5) {
            h = bevelH * curve;
        } else if (iTechnique < 1.5) {
            h = bevelH * (1.0 - t);
        } else {
            float st = smoothstep(0.0, 0.15, t);
            h = bevelH * (1.0 - st);
        }
    } else {
        h = domeH;
    }

    h *= iDomeHeight;
    h *= 1.0 - iPress * 0.15;

    // Surface normal
    vec2 pn = p / iRadius;
    float nx = -pn.x / max(h, 0.01);
    float ny = -pn.y / max(h, 0.01);

    if (d > bevelStart) {
        float baseFactor = 2.0 + iBevelSize * 4.0;
        float depthFactor = baseFactor * iBevelDepth;

        if (iTechnique > 0.5 && iTechnique < 1.5) {
            // Chisel Hard: very sharp normals at the crease
            float crease = 1.0 - smoothstep(0.0, 0.03, t);
            depthFactor *= (1.0 + crease * 3.0);
        } else if (iTechnique > 1.5) {
            // Chisel Soft: moderately sharp
            float crease = 1.0 - smoothstep(0.0, 0.12, t);
            depthFactor *= (1.0 + crease * 1.5);
        }

        nx *= depthFactor;
        ny *= depthFactor;
    }

    vec3 N = normalize(vec3(nx, ny, 1.0));

    vec3 L = normalize(vec3(iLightDir.x, iLightDir.y, iLightZ));
    vec3 V = vec3(0.0, 0.0, 1.0);
    vec3 H = normalize(L + V);

    float NdotL = max(dot(N, L), 0.0);
    vec3 diffuse = iBaseColor.rgb * (iAmbient + (1.0 - iAmbient) * NdotL);

    float shininess = mix(8.0, 256.0, 1.0 - iRoughness);
    float NdotH = max(dot(N, H), 0.0);
    float spec = pow(NdotH, shininess);
    float spec2 = pow(NdotH, max(shininess * 0.25, 2.0)) * 0.3;
    float specTotal = spec + spec2 * iRoughness;

    vec3 specColor = mix(iSpecColor.rgb, iBaseColor.rgb, iMetallic);
    vec3 specContrib = specColor * specTotal * (1.0 - iRoughness * 0.7);

    float NdotV = max(dot(N, V), 0.0);
    float fresnel = pow(1.0 - NdotV, 3.0) * iRimLight;
    vec3 rim = specColor * fresnel;

    vec3 noiseContrib = vec3(0.0);
    if (iNoise > 0.001) {
        float n = noise2d(fragCoord * 2.0) * 2.0 - 1.0;
        noiseContrib = vec3(n * iNoise * 0.5);
    }

    float hoverBoost = iHover * 0.08;

    vec3 color = diffuse + specContrib + rim + noiseContrib + hoverBoost;
    color = clamp(color, 0.0, 1.0);

    float alpha = smoothstep(1.0, 0.98, dist);

    return vec4(color * alpha, alpha);
}
)";

RuntimeShader createKnobMaterialShader()
{
    auto result = RuntimeShader::MakeShader(kKnobMaterialSkSL);
    if (result.ok()) {
        return std::move(*result);
    }
    printf("Failed to compile knob material shader: %s\n", result.error.c_str());
    return RuntimeShader();
}

KnobMaterial KnobMaterial::DarkPlastic()
{
    KnobMaterial m;
    m.baseColor = 0xFF1A1A1A;
    m.specularColor = 0xFFFFFFFF;
    m.metallic = 0.0f;
    m.roughness = 0.6f;
    m.bevelSize = 0.12f;
    m.lightAngle = -45.f;
    m.lightElevation = 45.f;
    m.ambientStrength = 0.3f;
    m.noiseAmount = 0.02f;
    m.rimLight = 0.1f;
    return m;
}

KnobMaterial KnobMaterial::BrushedMetal()
{
    KnobMaterial m;
    m.baseColor = 0xFF888888;
    m.specularColor = 0xFFFFFFFF;
    m.metallic = 0.8f;
    m.roughness = 0.4f;
    m.bevelSize = 0.10f;
    m.lightAngle = -45.f;
    m.lightElevation = 45.f;
    m.ambientStrength = 0.25f;
    m.noiseAmount = 0.15f;
    m.rimLight = 0.15f;
    return m;
}

KnobMaterial KnobMaterial::Chrome()
{
    KnobMaterial m;
    m.baseColor = 0xFFAAAAAA;
    m.specularColor = 0xFFFFFFFF;
    m.metallic = 1.0f;
    m.roughness = 0.05f;
    m.bevelSize = 0.08f;
    m.lightAngle = -45.f;
    m.lightElevation = 45.f;
    m.ambientStrength = 0.2f;
    m.noiseAmount = 0.0f;
    m.rimLight = 0.25f;
    return m;
}

KnobMaterial KnobMaterial::SoftRubber()
{
    KnobMaterial m;
    m.baseColor = 0xFF222222;
    m.specularColor = 0xFF888888;
    m.metallic = 0.0f;
    m.roughness = 0.95f;
    m.bevelSize = 0.20f;
    m.lightAngle = -45.f;
    m.lightElevation = 45.f;
    m.ambientStrength = 0.35f;
    m.noiseAmount = 0.05f;
    m.rimLight = 0.05f;
    return m;
}

KnobMaterial KnobMaterial::BlackAnodized()
{
    KnobMaterial m;
    m.baseColor = 0xFF1C1C1C;
    m.specularColor = 0xFFCCCCCC;
    m.metallic = 0.6f;
    m.roughness = 0.3f;
    m.bevelSize = 0.10f;
    m.lightAngle = -45.f;
    m.lightElevation = 45.f;
    m.ambientStrength = 0.25f;
    m.noiseAmount = 0.03f;
    m.rimLight = 0.15f;
    return m;
}

KnobMaterial KnobMaterial::Cream()
{
    KnobMaterial m;
    m.baseColor = 0xFFE8DCC8;
    m.specularColor = 0xFFFFFFFF;
    m.metallic = 0.0f;
    m.roughness = 0.7f;
    m.bevelSize = 0.12f;
    m.lightAngle = -45.f;
    m.lightElevation = 45.f;
    m.ambientStrength = 0.35f;
    m.noiseAmount = 0.01f;
    m.rimLight = 0.08f;
    return m;
}

} // namespace mgfx
