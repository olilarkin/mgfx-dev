#include "mgfx_knob_procedural.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <vector>

namespace mgfx {
namespace {

constexpr float pi = std::numbers::pi_v<float>;

Path2D circle(float radius) {
    Path2D p;
    p.addCircle(0, 0, radius);
    return p;
}

struct Point {
    float x, y;
};

Path2D roundedPolygon(const std::vector<Point>& points, float radius) {
    Path2D p;
    for (size_t i = 0; i < points.size(); ++i) {
        auto v = points[i];
        auto toward = [&](Point other) {
            float dx = other.x - v.x, dy = other.y - v.y;
            float t = std::min(.49f, radius / std::max(.00001f, std::hypot(dx, dy)));
            return Point{v.x + t * dx, v.y + t * dy};
        };
        auto a = toward(points[(i + points.size() - 1) % points.size()]);
        auto b = toward(points[(i + 1) % points.size()]);
        if (i == 0)
            p.moveTo(a.x, a.y);
        else
            p.lineTo(a.x, a.y);
        if (radius > 0)
            p.quadraticCurveTo(v.x, v.y, b.x, b.y);
    }
    p.closePath();
    return p;
}

// Construct a continuous perimeter. Cutting isolated triangles from a
// circle leaves slivers at the outer edge, especially at low tooth counts.
Path2D perimeter(const ProceduralKnobParams& p, float r) {
    if (p.shape == KnobShape::ChickenHead) {
        return roundedPolygon({{0, -r},
                               {.27f * r, -.38f * r},
                               {.35f * r, .74f * r},
                               {0, .9f * r},
                               {-.35f * r, .74f * r},
                               {-.27f * r, -.38f * r}},
                              p.edgeRounding);
    }
    if (p.shape == KnobShape::Asymmetric) {
        Path2D path;
        path.moveTo(0, -r);
        path.bezierCurveTo(.36f * r, -r, .81f * r, -.22f * r, .81f * r, .1f * r);
        path.bezierCurveTo(.81f * r, 1.18f * r, -.81f * r, 1.18f * r, -.81f * r, .1f * r);
        path.bezierCurveTo(-.81f * r, -.22f * r, -.36f * r, -r, 0, -r);
        path.closePath();
        return path;
    }
    if (p.numTeeth <= 0 || p.toothDepth <= 0)
        return circle(r);
    int n = std::min(p.numTeeth, 128);
    float pitch = 2 * pi / n, duty = std::clamp(p.toothDuty, .02f, .98f);
    float depth = std::clamp(p.toothDepth, 0.f, .75f);
    std::vector<Point> v;
    auto add = [&](float a, float amount) {
        float radius = r * (1 - amount * depth);
        v.push_back({radius * std::sin(a), -radius * std::cos(a)});
    };
    int steps = std::max(8, 256 / n);
    for (int i = 0; i < n; ++i) {
        float a = (i - .5f * duty) * pitch;
        for (int j = 0; j < steps; ++j)
            add(a + pitch * duty * j / steps, 0);
        a += pitch * duty;
        float width = pitch * (1 - duty);
        if (p.toothShape == EdgeFeatureShape::Rectangular) {
            add(a, 0);
            for (int j = 0; j <= steps; ++j)
                add(a + width * j / steps, 1);
        } else if (p.toothShape == EdgeFeatureShape::Triangular) {
            add(a, 0);
            add(a + width * .5f, 1);
        } else {
            for (int j = 0; j < steps; ++j) {
                float t = float(j) / steps;
                float f = std::sin(pi * t);
                if (p.toothShape == EdgeFeatureShape::Rounded)
                    f = std::sqrt(4 * t * (1 - t));
                if (p.toothShape == EdgeFeatureShape::Sinusoidal)
                    f *= f;
                if (p.toothShape == EdgeFeatureShape::Scalloped)
                    f = 1 - std::sqrt(std::max(0.f, 1 - f * f * .96f));
                add(a + width * t, f);
            }
        }
    }
    return roundedPolygon(v, p.edgeRounding);
}

Path2D pointer(const ProceduralKnobParams& p, float r) {
    Path2D path;
    float w = r * p.pointerWidth, top = -r * (1 - p.pointerInset), length = r * p.pointerSize;
    switch (p.pointer) {
        case PointerStyle::Notch: {
            float radii[] = {0.f, 0.f, r * p.cornerRadius, r * p.cornerRadius};
            path.roundRect(-w, -1.02f, 2 * w, 1.02f - r + length, radii);
            break;
        }
        case PointerStyle::Line:
            path.roundRect(-w * .5f, top, w, length, r * p.cornerRadius);
            break;
        case PointerStyle::Dot:
            path.addCircle(0, top + length * .4f, length * .4f);
            break;
        case PointerStyle::Arrow:
            return roundedPolygon({{0, top}, {w, top + length}, {-w, top + length}},
                                  p.cornerRadius);
        case PointerStyle::None:
            break;
    }
    return path;
}
}  // namespace

KnobMorphology buildProceduralKnob(const ProceduralKnobParams& p) {
    KnobMorphology m;
    float r = p.hasSkirt ? 1 - std::clamp(p.skirtWidth, 0.f, .5f) : 1;
    auto outer = perimeter(p, r);
    auto mark = pointer(p, r);
    bool notch = p.pointer == PointerStyle::Notch;
    auto cut = [&](Path2D path) { return notch ? Path2D::subtract(path, mark) : path; };
    if (p.hasSkirt)
        m.addLayer(cut(circle(1)), MorphologyLayerRole::Skirt);
    auto body = cut(outer);
    m.addLayer(body, MorphologyLayerRole::Body);
    if (p.gripWidth > 0)
        m.addLayer(Path2D::subtract(body, circle(r * (1 - p.gripWidth))),
                   MorphologyLayerRole::Grip);
    if (p.capRadius > 0)
        m.addLayer(Path2D::intersect(body, circle(r * p.capRadius)), MorphologyLayerRole::Cap);
    if (!notch && !mark.isEmpty())
        m.addLayer(Path2D::intersect(body, mark), MorphologyLayerRole::Detail);
    m.setInnerRadiusRatio(r * p.innerRadiusRatio);
    m.setName("Procedural");
    return m;
}
}  // namespace mgfx
