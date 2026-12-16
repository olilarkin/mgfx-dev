#include "signal_demo.h"

#include "include/core/SkCanvas.h"
#include "include/core/SkPaint.h"
#include "include/core/SkShader.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace signal_art {
namespace {
constexpr char source[] = R"(
uniform float2 size;
uniform float time;
uniform float4 hits;
uniform float pitch;
uniform float wash;
uniform float pan;
uniform float section;
uniform int piece;
float hash(float n) { return fract(sin(mod(n,831.0)*43.137)*2176.47); }
float paper(float2 p) {
    float row=floor(p.y*96.);
    float jump=hash(row+floor(time*8.))-.5;
    float x=p.x+jump*(.012+hits.y*.45)*step(.58,hash(row+100.));
    float y=p.y;
    float r=.30+.025*sin(time*2.)+.043*hits.x+.028*hits.w;
    if(section==3.) r=.13+.067*hits.z;
    float cut=sqrt(max(0.,r*r-y*y));
    float phase=section;
    float a=abs(x);
    float h=hash(floor((x+time*.035)*310.));
    float g=hash(floor((x-time*.06)*89.)+floor(time*2.));
    float ink=0.;
    if(abs(y)<r) {
        float u=x;
        if(phase==1.) u=abs(x)-.21;
        if(phase==2.) u=x+.13*sin(y*14.+time*3.);
        if(phase==3.) u=x+.12*sign(x)*sin(time*4.);
        if(phase==4.) u=abs(fract(x*2.5+.5)-.5)*.68+.06*cos(22.*y+time);
        if(phase==5.) u=x*(1.+.8*smoothstep(40.,48.,time));
        float d=abs(u)-cut;
        float stripes=sin(535.*y+5.*sin(16.*u+time*3.)+13.*cos(11.*d+time));
        ink=(.15+.82*smoothstep(-.25,.25,stripes))*step(d,0.);
        if(abs(d)<.003) ink=1.;
        if(d>0. && abs(y)<.025+.24*g*g+.07*hits.z && a<.73)
            ink=max(ink,step(.49,h)*(.33+.67*g));
    }
    if(abs(y)<.002+.014*hits.x && a<.8) ink=1.-ink;
    if(abs(y-.27*jump)<.005*hits.y) ink=1.;
    if(abs(abs(y)-.397)<.002 && a<.78) ink=.46;
    if(abs(abs(y)-.409)<.008 && fract(x*64.)<.12 && a<.78) ink=.7;
    if(abs(y+.366)<.008 && abs(x-.72*sin(time*.8))<.021) ink=1.;
    if(abs(y-.365)<.009 && a<.78 && hash(floor(x*82.)+floor(time*4.))>.84) ink=.86;
    return ink;
}
float3 ribbon(float2 p) {
    float3 light=float3(0.);
    float chapter=section;
    for(int i=0;i<3;i++) {
        float k=float(i);
        float x=p.x+hits.y*.04*sign(p.y)*pan;
        float t=time*1.95+k*2.094;
        float y=.214*sin(x*5.+t)+.094*cos(x*9.-time*2.+k);
        if(chapter==1.) y=.29*sin(t+abs(x)*8.)*(1.-abs(x));
        if(chapter==2.) y=.23*cos(10.*length(p)+t);
        if(chapter==3.) y=.31*sin(3.*x+t)*cos(8.*x-time);
        if(chapter==4.) y=.22*sin(x*11.+t)*cos(x*4.-time)+.13*sin(t);
        if(chapter==5.) y=.31*sin(4.*x+t)*(1.-smoothstep(41.,48.,time));
        float d=abs(p.y-y*(1.+.22*hits.x)+hits.w*.05*cos(6.*x+t));
        float w=.044+.032*sin(x*7.-t)+.023*hits.z;
        float power=exp(-d/(w+.007))+.42*exp(-abs(d-w)*175.);
        power*=.66+.8*hits.x+1.3*exp(-abs(x-.67*sin(pitch*8.))*15.)*hits.z;
        float3 tint=i==0?float3(1.,.026,.105):(i==1?float3(.01,.62,1.):float3(1.,.235,.006));
        if(chapter>=2.) tint=tint.gbr;
        if(chapter==3. && i!=1) power*=.12;
        light+=tint*power*(.83+.45*wash);
    }
    return light;
}
// Bend the print around two moving lenses. The checker pattern and its
// negative share the same coordinates so their edges stay registered.
float3 optic(float2 p) {
    float a=.19*sin(.58*time)+wash*.12;
    float2 q=float2(p.x*cos(a)-p.y*sin(a),p.x*sin(a)+p.y*cos(a));
    float spacing=.31+.09*cos(.73*time);
    float2 center=float2(spacing,-.12*sin(time*.89));
    float2 left=q+center, right=q-center;
    float r=min(length(left),length(right));
    float2 warp=left*exp(-9.*dot(left,left))+right*exp(-9.*dot(right,right));
    float2 u=q+warp*(1.16+.30*hits.w);
    float x=u.x+.046*sin(8.*u.y+time);
    float y=u.y+.036*cos(8.*u.x-time);
    float f=sin(106.*x+time);
    float mask=length(p-float2(pan*.42,0.));
    float phase=1.35*hits.z*exp(-6.*mask*mask);
    float rings=sin(103.*r-1.6*time+phase);
    if(section==1.) f=sin(64.*x+phase)*cos(64.*y);
    if(section==2.) f=rings*sin(45.*x+time);
    if(section==3.) {
        float2 w=p+.15*float2(sin(time),cos(.74*time));
        f=sin(112.*length(w)-time+phase+4.*sin(4.*w.x+time));
    }
    if(section==4.) {
        float twist=2.7*exp(-4.*dot(p,p))*(.8+.28*sin(.9*time));
        float2 z=float2(x*cos(twist)-y*sin(twist),x*sin(twist)+y*cos(twist));
        f=sin(62.*z.x+phase)*cos(62.*z.y);
    }
    if(section==5.) f=sin(105.*mix(x,p.x,smoothstep(40.,48.,time))+phase);
    float disc=length(p)-(.29+.041*hits.x+.018*sin(time));
    float ink=smoothstep(-.075,.075,f);
    ink=mix(1.-ink,ink,smoothstep(-.001,.001,disc));
    if(abs(disc)<.004) ink=0.;
    return mix(float3(.038,.034,.029),float3(.93,.905,.82),ink);
}
half4 main(float2 xy) {
    float2 p=(xy-.5*size)/min(size.y,size.x*.72);
    float3 color;
    if(piece==0) {
        float2 aa=float2(.25/size.y,0.);
        color=float3(.009+.245*(paper(p+aa)+paper(p-aa)+paper(p+aa.yx)+paper(p-aa.yx)));
    } else if(piece==2) {
        float2 aa=float2(.25/size.y,0.);
        color=.25*(optic(p+aa)+optic(p-aa)+optic(p+aa.yx)+optic(p-aa.yx));
    } else {
        float grid=84.;
        float2 cell=(floor(p*grid)+.5)/grid;
        float d=length(fract(p*grid)-.5);
        float3 l=ribbon(cell);
        float3 bloom=ribbon(p);
        color=.012+(.17+.37*exp(-5.*d*d))*bloom+2.35*l*(1.-smoothstep(.21,.36,d));
        color+=.32*l*l*exp(-22.*d*d);
        color*=1.-smoothstep(.31,.52,abs(p.y));
    }
    return half4(color,1.);
}
)";

struct Point {
    float x, y, z;
    void turn(float yaw, float tilt) {
        float u = x * std::cos(yaw) - z * std::sin(yaw);
        z = x * std::sin(yaw) + z * std::cos(yaw);
        x = u;
        float v = y * std::cos(tilt) - z * std::sin(tilt);
        z = y * std::sin(tilt) + z * std::cos(tilt);
        y = v;
    }
    SkPoint project() const {
        float s = 810 / (4.7f - z);
        return {x * s, y * s};
    }
};

struct Accent {
    Voice voice;
    float x, y, age, strength;
};

// Keep overlapping notes separate. Pitch selects a row, stereo position a column.
void accents(SkCanvas* c, int piece, const std::vector<Accent>& active) {
    SkPaint paint;
    paint.setAntiAlias(true);
    paint.setBlendMode(piece == 1 ? SkBlendMode::kPlus : SkBlendMode::kDifference);
    for (auto a : active) {
        float x = a.x, y = a.y, age = a.age;
        if (a.voice == Wash && piece == 2)
            continue;
        paint.setColor(SK_ColorWHITE);
        paint.setAlphaf(std::min(1.f, a.strength * 1.35f));
        paint.setStyle(SkPaint::kFill_Style);
        if (piece == 0) {
            if (a.voice == Tone) {
                float w = .007f + .022f * a.strength;
                c->drawRect(SkRect::MakeXYWH(x - w, -.385f, 2 * w, .77f), paint);
            } else if (a.voice == Tick) {
                c->drawRect(SkRect::MakeXYWH(x - .19f, y, .38f, .009f), paint);
                c->drawRect(SkRect::MakeXYWH(x - .012f, .352f, .024f, .024f), paint);
            } else {
                float h = .008f + .012f * a.strength;
                for (float side : {-1.f, 1.f})
                    c->drawRect(SkRect::MakeXYWH(-.76f, side * (.04f + age), 1.52f, h), paint);
            }
        } else if (piece == 1) {
            constexpr SkColor colors[] = {0xffff5732, 0xfffffadc, 0xff38faff, 0xffff1c81,
                                          0xff6351ff};
            paint.setColor(colors[a.voice]);
            int row = int(std::floor(y * 84)), col = int(std::floor(x * 84));
            int width = a.voice == Kick ? 65 : a.voice == Wash ? 43 : a.voice == Tick ? 3 : 12;
            for (int i = -width; i <= width; ++i) {
                float weight = 1.f - std::abs(i) / float(width + 1);
                int u = col + i, v = row;
                if (a.voice == Tone || a.voice == Tick) {
                    u = col;
                    v += i;
                } else
                    v += int(age * 48) * (a.voice == Bass ? 1 : -1);
                paint.setAlphaf(std::min(1.f, weight * a.strength * 1.6f));
                c->drawCircle((u + .5f) / 84, (v + .5f) / 84, .005f, paint);
            }
        } else {
            paint.setStyle(SkPaint::kStroke_Style);
            paint.setStrokeWidth(a.voice == Tick ? .009f : .018f + .025f * a.strength);
            float r = .035f + age * (a.voice == Kick ? 1.6f : a.voice == Wash ? .18f : .51f);
            if (a.voice == Tick)
                c->drawRect(SkRect::MakeLTRB(x - r, y - r, x + r, y + r), paint);
            else
                c->drawCircle(x, y, r, paint);
        }
    }
}

void crystal(SkCanvas* c, float t, float kick, float tick, float tone, float pitch, float bass,
             float wash, const std::vector<Accent>& active) {
    std::vector<SkPoint> lights[4];
    constexpr SkColor colors[] = {0xff172049, 0xff5634ff, 0xffff126e, 0xff27ffcf};
    for (int i = -8; i <= 8; ++i)
        for (int j = -8; j <= 8; ++j)
            for (int k = -8; k <= 8; ++k) {
                Point p = {i * .145f, j * .145f, k * .145f};
                float dist = std::sqrt(p.x * p.x + p.y * p.y + p.z * p.z);
                float wave = std::sin(dist * 8 - t * 6 + kick + bass);
                float plane = std::abs(p.y - .7f * std::sin(t * 3 + p.x * 2 + p.z + tone * .45f));
                int group = wave > .82f ? 1 : 0;
                if (plane < .095f + .086f * kick)
                    group = 2;
                if (std::abs(p.x - .84f * std::cos(t * 2 + pitch)) < .07f &&
                    (wave > 0 || tick > .45f))
                    group = 3;
                float angle = t * .47f + wash * .22f + p.y * (.34f + .34f * std::sin(t * .89f));
                p.turn(angle, .45f * std::sin(t * .93f) - .36f);
                // Fold the lattice onto a spherical shell during the breakdown.
                float shell = std::clamp(std::min((t - 7.f) * .5f, (21.f - t) * .5f), 0.f, 1.f);
                float size = (.91f + .08f * kick + .075f * wave) *
                             std::lerp(1.f, 1.56f / std::max(.1f, dist), shell);
                p.x *= size;
                p.y *= size;
                p.z *= size;
                // Unroll each layer around a ring, then split it into two satellite clouds.
                float fold = std::clamp(std::min((t - 21.f) * .5f, (39.f - t) * .5f), 0.f, 1.f);
                float theta = i * .3696f + t * .71f;
                float radius = 1.33f + .049f * j + .1f * bass;
                Point ring = {radius * std::cos(theta), k * .051f + .23f * std::sin(theta * 3 + t),
                              radius * std::sin(theta)};
                ring.turn(t * .28f, .8f * std::sin(t * .72f));
                float split = std::clamp(std::min(t - 31.f, 41.f - t), 0.f, 1.f);
                p.x =
                    std::lerp(p.x, ring.x, fold) * (1 - .5f * split) + (k < 0 ? -1.f : 1.f) * split;
                p.y = std::lerp(p.y, ring.y, fold);
                p.z = std::lerp(p.z, ring.z, fold);
                auto point = p.project();
                for (auto a : active) {
                    float dx = point.x() / 800 - a.x * .58f, dy = point.y() / 800 - a.y;
                    float r = .026f + a.age * .67f;
                    if (std::abs(dx * dx + dy * dy - r * r) < (.004f + .12f * r) * a.strength)
                        group = a.voice == Tick || a.voice == Tone ? 3 : 2;
                }
                lights[group].push_back(point);
            }
    SkPaint pen;
    pen.setAntiAlias(true);
    pen.setStrokeCap(SkPaint::kRound_Cap);
    pen.setBlendMode(SkBlendMode::kPlus);
    constexpr float widths[] = {36, 18, 9, 5, 2.4f};
    constexpr float alpha[] = {.028f, .073f, .22f, .9f, .83f};
    for (int i = 0; i < 4; ++i)
        for (int pass = 0; pass < 5; ++pass) {
            if (i == 0 && pass != 3)
                continue;
            pen.setColor(pass == 4 ? SK_ColorWHITE : colors[i]);
            pen.setAlphaf(alpha[pass]);
            pen.setStrokeWidth(i == 0 ? 2.3f : widths[pass] * (1 + .22f * tone));
            c->drawPoints(SkCanvas::kPoints_PointMode, {lights[i].data(), lights[i].size()}, pen);
        }
}
}  // namespace

bool SignalDemo::init() {
    auto result = mgfx::RuntimeShader::MakeShader(source);
    if (!result.ok()) {
        std::fprintf(stderr, "%s\n", result.error.c_str());
        return false;
    }
    raster = std::move(*result);
    return true;
}

void SignalDemo::draw(SkCanvas* canvas, int piece, float time, const Score& score) {
    float hits[5] = {}, pitch = 0, pan = 0;
    std::vector<Accent> active;
    const int sample = int(std::round(time * rate));
    constexpr float reference[] = {.62f, .18f, .19f, .32f, .17f};
    const float falls[] = {10, 30, piece == 2 ? 3.f : piece == 0 ? 19.f : 9.f, 5, 1};
    for (auto n : score) {
        if (n.sample > sample)
            break;
        float age = float(sample - n.sample) / rate;
        if (age > 3.8f)
            continue;
        float env = std::exp(-falls[n.voice] * age);
        if (n.voice == Wash)
            env = std::sin(age * .826735f) * std::exp(-.65f * age) * 2.5f;
        float strength = env * std::sqrt(n.level / reference[n.voice]);
        if (strength < .018f)
            continue;
        if (strength > hits[n.voice]) {
            hits[n.voice] = strength;
            if (n.voice == Tone) {
                pitch = n.hz / 880;
                pan = n.pan;
            }
        }
        float y =
            n.voice == Kick ? 0.f : std::clamp(.24f - .09f * std::log2(n.hz / 100), -.32f, .32f);
        active.push_back({n.voice, n.pan * .69f, y, age, strength});
    }
    auto size = canvas->getBaseLayerSize();
    float w = float(size.width()), h = float(size.height());
    canvas->clear(0xff020308);
    if (piece < 3) {
        mgfx::UniformData data;
        data.set("size", w, h);
        data.set("time", time);
        data.set("section", std::floor(time / 8));
        data.set("piece", piece);
        data.set("pitch", pitch);
        data.set("pan", pan);
        data.set("wash", hits[Wash]);
        data.set("hits", hits[Kick], hits[Tick], hits[Tone], hits[Bass]);
        SkPaint paint;
        paint.setShader(raster.makeShader(data));
        canvas->drawPaint(paint);
    }
    canvas->save();
    canvas->translate(w * .5f, h * .5f);
    if (piece == 3) {
        float s = std::min(w / 1100, h / 800);
        canvas->scale(s, s);
        crystal(canvas, time, hits[Kick], hits[Tick], hits[Tone], pitch, hits[Bass], hits[Wash],
                active);
    } else {
        float s = std::min(h, w * .72f);
        canvas->scale(s, s);
        accents(canvas, piece, active);
    }
    canvas->restore();
}
}  // namespace signal_art
