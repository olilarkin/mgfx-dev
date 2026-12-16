#include "rotor_demo.h"

#include "include/core/SkCanvas.h"
#include "include/core/SkPaint.h"
#include "include/core/SkVertices.h"
#include "include/effects/SkImageFilters.h"

#include <algorithm>
#include <cmath>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

namespace rotor {
namespace {
using V = glm::vec3;
constexpr float tau = 6.2831853f;
V radial(float a) {
    return {std::cos(a), 0, std::sin(a)};
}
constexpr V up(0, 1, 0);

Cue at(const Score& s, float time) {
    float t = std::clamp(time * ticks, 0.f, float(seconds * ticks) - .001f);
    int i = int(t);
    auto m = [&](float Cue::* field) { return std::lerp(s[i].*field, s[i + 1].*field, t - i); };
    return {m(&Cue::hz),   m(&Cue::bass), m(&Cue::body), m(&Cue::metal),
            m(&Cue::rasp), m(&Cue::air),  m(&Cue::hit),  m(&Cue::spin)};
}

struct Face {
    float depth;
    SkPoint p[4];
    SkColor color[4];
};

struct Machine {
    glm::mat3 view;
    float zoom, light;
    std::vector<Face> faces;
    SkPoint project(V v) const {
        float scale = zoom / std::max(1.2f, 6.f - v.z);
        return {v.x * scale, v.y * scale};
    }
    void panel(V a, V b, V c, V d, float finish) {
        V corners[] = {view * a, view * b, view * c, view * d};
        V n = glm::normalize(glm::cross(corners[1] - corners[0], corners[3] - corners[0]));
        Face face{};
        for (int i = 0; i < 4; i++) {
            V v = corners[i];
            face.depth += v.z;
            face.p[i] = project(v);
            V r = glm::reflect(glm::normalize(v - V(0, 0, 6)), n);
            // Long softbox reflections and two narrow white strips in a black studio.
            float y = r.y + .22f * r.x;
            float strip = std::max(0.f, 1.f - 8 * std::abs(std::abs(y) - .38f));
            float l = .09f + .45f * std::abs(y) + .19f * r.x + .85f * strip +
                      .63f * std::pow(1.f - std::abs(n.z), 4.f);
            auto byte = [](float x) { return int(std::clamp(x, 0.f, 255.f)); };
            float k = light * finish * std::max(.04f, l);
            face.color[i] = finish < 0
                                ? 0xffff5944
                                : SkColorSetRGB(byte(221 * k), byte(236 * k), byte(255 * k + 5));
        }
        faces.push_back(face);
    }
    void box(V p, V x, V y, V z, float f) {
        for (float sign : {-1.f, 1.f}) {
            V q = p + sign * z;
            panel(q - x - y, q + x - y, q + x + y, q - x + y, f);
            q = p + sign * y;
            panel(q - x - z, q + x - z, q + x + z, q - x + z, f * .76f);
            q = p + sign * x;
            panel(q - y - z, q + y - z, q + y + z, q - y + z, f * .58f);
        }
    }
    void rim(float y, float height, float r, float inner, float f, float phase = 0, int count = 36,
             float gap = 0) {
        for (int i = 0; i < count; i++) {
            V a = radial(phase + tau * i / count), b = radial(phase + tau * (i + 1 - gap) / count);
            V u = up * y, v = up * (y + height);
            panel(u + a * r, u + b * r, v + b * r, v + a * r, f);
            panel(u + a * inner, u + b * inner, v + b * inner, v + a * inner, f * .45f);
            for (V p : {u, v})
                panel(p + a * inner, p + b * inner, p + b * r, p + a * r, f * 1.12f);
            if (gap > 0)
                for (V p : {a, b})
                    panel(u + p * inner, u + p * r, v + p * r, v + p * inner, f * .5f);
        }
    }
    void build(Cue c, float t) {
        float turn = c.spin;
        float piston = .58f + .73f * c.bass;
        rim(-piston, 2 * piston, .34f, .23f, 1.3f);
        rim(-.44f, .88f, .68f, .32f, .54f);
        for (float s : {-1.f, 1.f}) {
            rim(s * piston, .08f * s, .43f, .12f, 1.18f);
            for (int j = 0; j < 5; j++)
                rim(s * (.19f + .068f * j), s * .034f, .78f - .026f * j, .56f,
                    j == 2 ? .4f : 1.04f);
            float h = s * (.55f + c.body * .55f);
            rim(h, .13f * s, .95f, .61f, .9f, s * turn, 12, .055f);
            rim(h + .16f * s, .021f * s, 1.02f, .91f, 1.4f);
            if (t > 95 && c.hit > .3f)
                rim(h + .13f * s, .016f * s, .96f, .94f, -1, turn, 20, .35f);
        }
        int count = t < 64 ? 6 : t < 155 ? 4 : t < 189 ? 3 : 8;
        float fracture = t < 64 ? .28f : t < 155 ? 1.f : t < 189 ? .12f : .77f;
        for (int i = 0; i < count; i++) {
            float a = turn + tau * i / count;
            V x = radial(a), z = radial(a + tau / 4);
            float s = i % 2 ? -1.f : 1.f;
            float reach = .22f + c.metal * 1.5f + c.hit * c.hit * (1.3f + .95f * std::sin(a * 3));
            float lift = fracture * (c.rasp + .5f * c.hit) * s;
            V hub = x * (.89f + c.air * .48f) + up * lift;
            box(hub, x * .115f, up * (.44f + .5f * c.body), z * .125f, .87f);
            V axis = x * reach + up * lift;
            box(hub + axis, axis, up * .036f, z * (.07f + .21f * c.air), 1.32f);
            for (float side : {-1.f, 1.f}) {
                V pin = hub + z * side * .17f;
                box(pin + axis * .78f, axis * .78f, up * .014f, z * .014f, 1.5f);
                box(pin, x * .022f, up * (.52f + fracture * c.hit), z * .022f, 1.2f);
            }
            if (t > 62) {
                V end = hub + axis * 1.86f;
                box(end, x * .043f, up * (.17f + fracture * c.metal), z * .17f, .9f);
                box(end + z * .44f, x * .032f, up * .038f, z * .43f, 1.16f);
            }
        }
        rim(-.1f, .2f, 1.19f, .99f, .87f, -turn, 24, .14f);
    }
    void paint(SkCanvas* canvas, float opacity) {
        std::sort(faces.begin(), faces.end(), [](auto& a, auto& b) { return a.depth < b.depth; });
        std::vector<SkPoint> points;
        std::vector<SkColor> colors;
        points.reserve(faces.size() * 6);
        colors.reserve(faces.size() * 6);
        for (auto& face : faces)
            for (int j : {0, 1, 2, 0, 2, 3}) {
                points.push_back(face.p[j]);
                colors.push_back(face.color[j]);
            }
        auto mesh = SkVertices::MakeCopy(SkVertices::kTriangles_VertexMode, int(points.size()),
                                         points.data(), nullptr, colors.data());
        SkPaint p;
        if (opacity < 1.f) {
            p.setAlphaf(opacity);
            p.setImageFilter(SkImageFilters::Blur(4, 2, nullptr));
            canvas->saveLayer(nullptr, &p);
            p.reset();
        }
        canvas->drawVertices(mesh, SkBlendMode::kDst, p);
        if (opacity < 1.f) {
            canvas->restore();
        } else {
            p.setBlendMode(SkBlendMode::kPlus);
            p.setAlphaf(.26f);
            p.setImageFilter(SkImageFilters::Blur(12, 6, nullptr));
            canvas->drawVertices(mesh, SkBlendMode::kDst, p);
        }
    }
};
}  // namespace

void RotorDemo::draw(SkCanvas* canvas, const Score& score, float time) {
    auto size = canvas->getBaseLayerSize();
    canvas->clear(SK_ColorBLACK);
    if (time < .72f || time >= 233.f)
        return;
    canvas->save();
    canvas->translate(size.width() * .5f, size.height() * .5f);
    float scale = std::min(size.width() / 1280.f, size.height() / 720.f);
    canvas->scale(scale, scale);
    canvas->clipRect(SkRect::MakeLTRB(-640, -290, 640, 290));
    SkPaint p;
    p.setAntiAlias(true);
    auto cue = at(score, time);
    canvas->save();
    canvas->rotate(28 * std::sin(time * .61f) + 8 * cue.hit);
    for (int j = 1; j <= 32; j++) {
        p.setColor(0x05443660);
        p.setStrokeWidth(6.f * j);
        canvas->drawLine(-900, 0, 900, 0, p);
    }
    p.setStrokeWidth(.8f);
    p.setColor(0x608896af);
    for (float y : {-96.f, 96.f})
        canvas->drawLine(-900, y, 900, y, p);
    p.setStyle(SkPaint::kStroke_Style);
    for (int j = -5; j <= 5; j++) {
        float u = j + std::fmod(time * .81f, 1.f);
        float x = 148 * u;
        float r = 65 + cue.body * 100 + 48 * std::sin(time * 2 + u * .81f);
        canvas->drawOval(SkRect::MakeLTRB(x - r * .43f, -r, x + r * .43f, r), p);
    }
    canvas->restore();
    for (float x : {-380.f, 0.f, 380.f}) {
        canvas->drawLine(x - 55, 0, x + 55, 0, p);
        canvas->drawLine(x, -55, x, 55, p);
    }
    for (int trail = 2; trail >= 0; --trail) {
        float t = time - trail * .017f;
        Cue c = at(score, t);
        float tilt = .93f * std::sin(.74f * t) + .48f * c.body;
        float roll = .62f * std::sin(.39f * t) + .26f * c.hit + .37f * c.spin;
        auto rot = glm::rotate(glm::mat4(1), roll, V(0, 0, 1));
        rot = glm::rotate(rot, tilt, V(1, 0, 0));
        rot = glm::rotate(rot, c.spin * .43f, up);
        float zoom = 540 + 240 * std::sin(t * 1.17f) + 330 * c.hit + 180 * c.bass;
        float light = std::min(1.5f, .14f + c.body + c.metal + c.air + .52f * c.hit);
        Machine m{glm::mat3(rot), zoom, light, {}};
        m.build(c, t);
        m.paint(canvas, trail == 0 ? 1.f : .13f + .32f * c.hit);
    }
    p.setStrokeWidth(1);
    p.setColor(0x23000000);
    for (int y = -290; y < 290; y += 3)
        canvas->drawLine(-640, float(y), 640, float(y), p);
    canvas->restore();
}
}  // namespace rotor
