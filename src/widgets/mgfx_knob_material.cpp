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

uniform shader contour;
uniform float iFinish;
uniform float iRelief;
uniform float iGrooves;

float hash(float2 p) {
    float3 q = fract(p.xyx * 0.1031);
    q += dot(q, q.yzx + 33.33);
    return fract((q.x + q.y) * q.z);
}

half4 main(float2 fragCoord) {
    float2 p = (fragCoord - iCenter) / iRadius;
    float r = length(p);
    float2 radial = p / max(r, 0.0001);
    float3 map = contour.eval(p).rgb * 255.0;
    float2 outward = (map.xy - 128.0) / 127.0;
    float distanceIn = (map.z - 16.0) / (3.0 * 186.0);
    float t = clamp(1.0 - distanceIn / max(iBevelSize, 0.0001), 0.0, 1.0);

    // Slope of a rounded shoulder, straight chamfer or softened chisel.
    float slope = t / sqrt(max(1.0 - t*t, 0.025));
    if (iTechnique > 1.5) slope = smoothstep(0.0,0.35,t)*1.25;
    else if (iTechnique > 0.5) slope = step(0.001,t)*1.45;
    slope *= pow(max(t,0.001), iBevelProfile * 0.8);
    float dome = 0.36 * iDomeHeight * smoothstep(iCapSize, iCapSize+0.35, r);
    float2 gradient = p*dome + outward*slope*iBevelDepth*step(0.0001,iBevelSize);
    float angle = atan(p.y, p.x+0.00001);
    float grain = hash(floor(p * min(420.0, iRadius * 1.6))) - 0.5;
    float grooves = min(iGrooves, max(1.0,iRadius*0.28));
    if (iFinish == 7.0) gradient += radial * sin(r*6.283185*grooves)*0.19;
    if (iFinish == 6.0) {
        float a = angle * floor(grooves);
        float b = r * 6.283185 * grooves;
        gradient += 0.44 * (radial*cos(a)*sin(b) + float2(-radial.y,radial.x)*sin(a)*cos(b));
    }
    if (iFinish == 3.0) gradient += grain*0.08;
    float3 N = normalize(float3(gradient*iRelief*(1.0-iPress*0.2), 1.0));
    float3 L = normalize(float3(iLightDir, iLightZ));
    float3 H = normalize(L + float3(0,0,1));
    float diffuse = max(dot(N,L),0.0);
    float rough = clamp(iRoughness,0.0,1.0);
    float spec = pow(max(dot(N,H),0.0), mix(180.0,5.0,rough*rough));
    float3 tint = mix(iSpecColor.rgb, iBaseColor.rgb, iMetallic);
    float3 color = iBaseColor.rgb * mix(iAmbient,1.0,diffuse);
    color += tint * (spec*(1.0-rough*0.82) + pow(1.0-N.z,2.0)*iRimLight);
    color += grain*iNoise;
    float alpha = iBaseColor.a;
    if (iFinish == 1.0) {
        float band = abs(dot(radial, normalize(L.xy+float2(0.0001))));
        float brush = sin(r*min(720.0,iRadius*1.95));
        color += tint * (0.50*band*band+0.07*brush) * smoothstep(0.0,0.08,r);
    } else if (iFinish == 2.0 || iFinish == 5.0) {
        // Analytic studio environment. The light is already in knob space.
        float3 R = reflect(float3(0,0,-1),N);
        float u = dot(R.xy,normalize(L.xy+float2(0.0001)));
        float strip = 1.0-smoothstep(0.03,0.08+rough*0.35,abs(u-0.31));
        float env = 0.12+0.65*smoothstep(-0.15,0.02+rough,u)+0.4*strip;
        if (iFinish == 2.0) color = mix(color, tint*env, 0.83);
        else {
            alpha *= 0.27+0.70*max(t,strip);
            color += float3(0.32*strip+0.3*t);
        }
    } else if (iFinish == 4.0) {
        color += float3(0.11,0.052,0.024)*pow(diffuse,4.0);
    } else if (iFinish == 8.0) {
        color = iBaseColor.rgb + float3(0.26)*(1.0-t);
    }
    color += iHover*0.055;
    return half4(clamp(color,0.0,1.0)*alpha,alpha);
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
    m.baseColor = 0xFF323437;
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
    m.baseColor = 0xFFAAAAAC;
    m.specularColor = 0xFFFFFFFF;
    m.metallic = 0.8f;
    m.roughness = 0.4f;
    m.bevelSize = 0.10f;
    m.lightAngle = -45.f;
    m.lightElevation = 45.f;
    m.ambientStrength = 0.25f;
    m.noiseAmount = 0.045f;
    m.finish = KnobFinish::Brushed;
    m.rimLight = 0.15f;
    return m;
}

KnobMaterial KnobMaterial::Chrome()
{
    KnobMaterial m;
    m.baseColor = 0xFFAAAAAA;
    m.specularColor = 0xFFFFFFFF;
    m.finish = KnobFinish::Chrome;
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
    m.finish = KnobFinish::Rubber;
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

KnobMaterial KnobMaterial::Bakelite()
{
    auto m = DarkPlastic();
    m.baseColor = 0xFF643320;
    m.roughness = .23f;
    m.finish = KnobFinish::Bakelite;
    return m;
}

KnobMaterial KnobMaterial::Acrylic()
{
    auto m = Chrome();
    m.baseColor = 0xFF85D5F5;
    m.shadowOpacity = .2f;
    m.finish = KnobFinish::Acrylic;
    return m;
}

KnobMaterial KnobMaterial::Knurled()
{
    auto m = BrushedMetal();
    m.finish = KnobFinish::Knurled;
    return m;
}

KnobMaterial KnobMaterial::Grooved()
{
    auto m = BlackAnodized();
    m.finish = KnobFinish::Grooved;
    return m;
}

KnobMaterial KnobMaterial::Illuminated()
{
    auto m = Cream();
    m.baseColor = 0xFFFF8428;
    m.finish = KnobFinish::Emissive;
    m.bevelSize = .035f;
    return m;
}

} // namespace mgfx
