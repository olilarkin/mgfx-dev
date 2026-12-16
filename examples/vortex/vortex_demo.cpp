#include "vortex_demo.h"

#include "include/core/SkCanvas.h"
#include "include/core/SkPaint.h"
#include "include/core/SkShader.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace vortex {
namespace {
constexpr char source[] = R"(
uniform float2 size;
uniform float time;
uniform float3 pulse;
uniform float4 leftBell;
uniform float4 rightBell;

float ripple(float2 p, float4 note) {
    float d = length(p - note.xy) - 1.65*note.z;
    return note.w * exp(-30.0*d*d) * cos(24.0*d);
}

half4 main(float2 xy) {
    float cycle = time * 0.19634954;
    float scale = min(size.x, size.y);
    float2 p = (xy - size*0.5) * (2.0/scale);
    float2 center = float2(0.35*sin(2.0*cycle), 0.19*sin(3.0*cycle));
    p -= center;
    float r = max(length(p), 0.001);
    float a = atan(p.y, p.x + 0.00001);
    float z = log(r);
    float wave = ripple(p,leftBell) + ripple(p,rightBell);
    float petals = smoothstep(4.0,9.0,time)*(1.0-smoothstep(14.0,19.0,time));
    float tiles = smoothstep(13.0,17.0,time)*(1.0-smoothstep(23.0,28.0,time));
    float curl = sin(4.0*z - 8.0*cycle);
    float warp = sin(5.0*a + 3.0*z + 4.0*cycle);
    float twist = 18.0 + 5.0*sin(cycle);
    float u = 10.0*a + twist*z - 24.0*cycle + 1.5*curl
            + (0.32 + 2.8*petals)*warp + 1.15*wave
            + 1.35*pulse.x*exp(-1.25*r);
    float v = 7.0*a - 13.0*z + 16.0*cycle + 1.6*sin(3.0*a + 4.0*cycle);
    // A counter-spiral pinches the ribbons, then reverses their polarity.
    float crosswave = sin(v);
    float field = cos(u)*mix(1.0,crosswave,tiles)
                + (1.0-tiles)*(0.64*crosswave + 0.2*pulse.y);
    float aa = 25.0/(scale*r);
    float ink = smoothstep(-aa,aa,field);
    // Fine white filaments inside the black bands.
    float width = 0.065 + 0.09*pulse.z;
    float line = 1.0-smoothstep(width,width+aa,abs(sin(u)));
    ink += (1.0-ink)*line*(1.0-smoothstep(0.05,0.28,aa))*(0.6+0.4*cos(v));
    ink = mix(0.5,ink,1.0-smoothstep(0.7,1.8,aa));
    return half4(half3(0.015+0.965*ink),1);
}
)";
}  // namespace

bool VortexDemo::init() {
    auto result = mgfx::RuntimeShader::MakeShader(source);
    if (!result.ok()) {
        std::fprintf(stderr, "%s\n", result.error.c_str());
        return false;
    }
    shader = std::move(*result);
    return true;
}

void VortexDemo::draw(SkCanvas* canvas, const Score& score, float time) {
    struct Ring {
        float x = 0, y = 0, age = 0, amplitude = 0;
    };
    Ring bells[2];
    float hits[4] = {};
    constexpr float decay[] = {11, 7, 3.8f, 27};
    int now = int(std::round(time * rate));
    for (auto n : score) {
        float age = float((now - n.start + frames) % frames) / rate;
        if (age > 2)
            continue;
        float level = std::exp(-decay[n.voice] * age);
        if (n.voice == Hat)
            level *= n.gain / .11f;
        if (n.voice == Sub)
            level *= 1 - std::exp(-80 * age);
        if (n.voice == Bell) {
            Ring& ring = bells[n.pan > 0];
            float amplitude = level * n.gain / .19f;
            if (amplitude > ring.amplitude)
                ring = {n.pan, .38f - n.hz / 800, age, amplitude};
        } else {
            hits[n.voice] = std::max(hits[n.voice], level);
        }
    }
    auto size = canvas->getBaseLayerSize();
    mgfx::UniformData data;
    data.set("size", float(size.width()), float(size.height()));
    data.set("time", time);
    data.set("pulse", hits[Kick], hits[Sub], hits[Hat]);
    for (int i = 0; i < 2; ++i) {
        auto b = bells[i];
        data.set(i ? "rightBell" : "leftBell", b.x, b.y, b.age, b.amplitude);
    }
    SkPaint paint;
    paint.setShader(shader.makeShader(data));
    canvas->drawPaint(paint);
}
}  // namespace vortex
