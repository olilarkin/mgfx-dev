#include "infinite_demo.h"

#include "include/core/SkCanvas.h"
#include "include/core/SkPaint.h"
#include "include/core/SkShader.h"

#include <cmath>
#include <cstdio>
#include <numbers>

mgfx::AudioData InfiniteDemo::compose() {
    constexpr int rate = 48000, period = octave * rate, frames = duration * rate;
    constexpr double tau = 2 * std::numbers::pi;
    mgfx::AudioData audio;
    audio.channels = 2;
    audio.sampleRate = rate;
    audio.duration = duration;
    audio.samples.resize(2 * frames);
    // Integrate an exponential frequency ramp. At the wrap each voice takes
    // over the next voice's phase, with the outer voices fading to silence.
    for (int i = 0; i < period; ++i) {
        double u = double(i) / period;
        double left = 0, right = 0;
        for (int k = -4; k < 4; ++k) {
            double x = k + u;
            double phase = tau * 220 * octave / std::numbers::ln2 * std::exp2(x);
            double gain = .088 * std::exp(-.54 * x * x);
            double pan = .36 * std::sin(2.4 * x);
            double s = gain * std::sin(phase);
            left += s * (1 - pan);
            right += s * (1 + pan);
        }
        for (int j = i; j < frames; j += period) {
            double swell = .84 + .16 * std::cos(tau * j / frames);
            audio.samples[2 * j] = float(left * swell);
            audio.samples[2 * j + 1] = float(right * swell);
        }
    }
    // A second Shepard scale, articulated. Wrap the resonances and their
    // stereo reflections into the beginning of the buffer.
    constexpr int step = period / 12;
    for (int n = 0; n < frames / step; ++n) {
        double pan = .55 * std::sin(tau * n / 12);
        double level = n % 4 == 0 ? .125 : .048;
        for (int k = -2; k < 3; ++k) {
            double x = k + (n % 12) / 12.;
            double delta = tau * 440 * std::exp2(x) / rate;
            double gain = level * std::exp(-1.1 * x * x);
            for (int i = 0; i < 2 * rate; ++i) {
                double t = double(i) / rate, a = delta * i;
                double s = gain * (1 - std::exp(-320 * t)) * std::exp(-4 * t) *
                           (std::sin(a) + .21 * std::sin(2.013 * a) * std::exp(-8 * t));
                int j = 2 * ((n * step + i) % frames);
                int echo = (j + step) % (2 * frames);
                audio.samples[j] += float(s * (1 - pan));
                audio.samples[j + 1] += float(s * (1 + pan));
                audio.samples[echo] += float(.32 * s * (1 + pan));
                audio.samples[echo + 1] += float(.32 * s * (1 - pan));
            }
        }
    }
    return audio;
}

bool InfiniteDemo::init() {
    auto result = mgfx::RuntimeShader::MakeShader(R"(
uniform float2 size;
uniform float time;

// Distances from the three edges, in units of one half-beam.
// Each face turns a corner and becomes the inside of the next beam.
float face(float a, float b, float c) {
    return min(max(a-1.,1.-b), max(max(1.-b,b-2.),2.-c));
}

float4 main(float2 pixel) {
    float span = min(size.x, size.y);
    float2 uv = (pixel-.5*size)/span;
    float angle = .16*sin(1.57079633*time);
    float2 p = float2(cos(angle)*uv.x + sin(angle)*uv.y,
                     -sin(angle)*uv.x + cos(angle)*uv.y);
    p.y -= .102;
    float3 ink = float3(.033,.044,.058);
    float3 col = ink + .041*exp(-4.*dot(uv,uv));
    float cycle = fract(time);
    float zoom = cycle - .155*sin(6.2831853*cycle);
    float scale = .089*exp2(2.*zoom);
    float beat = exp(-5.*fract(12.*time));
    float travel = 3.*cycle;
    float2 start = float2(0.,-4.618802);
    float2 end = float2(4.,2.309401);
    float2 ball = mix(start,end,fract(travel));
    if (travel >= 1.) ball = mix(end,end*float2(-1,1),fract(travel));
    if (travel >= 2.) ball = mix(end*float2(-1,1),start,fract(travel));

    for (int i=0; i<5; ++i) {
        float2 q = p/scale;
        float aa = 1.15/(span*scale);
        float a = 3.666667-q.x+.57735027*q.y;
        float b = 3.666667-1.15470054*q.y;
        float c = 11.-a-b;
        float outer = max(-min(a,min(b,c)),max(a,max(b,c))-10.);
        float d = max(outer,min(a,min(b,c))-2.);
        // The largest level can still touch a widescreen viewport at the
        // octave boundary. Fade it out before recycling it at the centre.
        float visibility = smoothstep(.0015,.018,scale)*(1.-smoothstep(.19,.35,scale));
        if (d < aa) {
            float3 faces = float3(face(a,b,c),face(b,c,a),face(c,a,b));
            float3 weights = 1.-smoothstep(float3(-aa*.5),float3(aa*.5),faces);
            float light = dot(weights,float3(.885,.54,.265))/max(.001,dot(weights,float3(1)));
            float corner = min(abs(a-2.)+abs(b-2.),min(abs(b-2.)+abs(c-2.),abs(c-2.)+abs(a-2.)));
            light *= 1. + .027*q.x - .26*exp(-corner*.72);
            float3 stone = float3(1.,.992,.945)*light;
            float dist = length(q-ball);
            stone += float3(.46,.106,.036)*exp(-dist*1.7);
            col = mix(col,stone,visibility*(1.-smoothstep(-aa*.5,aa*.5,d)));
        }
        float2 v = q-ball;
        float r = .34+.064*beat;
        float red = 1.-smoothstep(r-aa*.5,r+aa*.5,length(v));
        float3 enamel = float3(1.,.19,.058) * (1.-.55*v.y);
        enamel += .59*exp(-75.*dot(v+.11,v+.11));
        col = mix(col,enamel,visibility*red);
        scale *= .25;
    }
    float grain = fract(52.982*fract(dot(pixel,float2(.06711056,.00583715))));
    return float4(col+.024*(grain-.5),1.);
}
)");
    if (!result.ok()) {
        std::fprintf(stderr, "%s\n", result.error.c_str());
        return false;
    }
    shader = std::move(*result);
    return true;
}

void InfiniteDemo::draw(SkCanvas* canvas, float seconds) {
    auto size = canvas->getBaseLayerSize();
    mgfx::UniformData data;
    data.set("size", float(size.width()), float(size.height()));
    data.set("time", seconds / octave);
    SkPaint paint;
    paint.setShader(shader.makeShader(data));
    canvas->drawPaint(paint);
}
