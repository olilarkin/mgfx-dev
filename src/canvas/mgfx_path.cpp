#define _USE_MATH_DEFINES
#include <cmath>

#include "mgfx_canvas_stroke.h"
#include "include/core/SkMatrix.h"
#include "include/core/SkPath.h"
#include "include/core/SkPathBuilder.h"
#include "include/core/SkPathUtils.h"
#include "include/core/SkRRect.h"
#include "include/core/SkString.h"
#include "include/pathops/SkPathOps.h"
#include "include/utils/SkParsePath.h"

namespace mgfx {
namespace {

SkPathFillType pathFillTypeToSkia(PathFillType fillType) {
    switch (fillType) {
        case PathFillType::Winding: return SkPathFillType::kWinding;
        case PathFillType::EvenOdd: return SkPathFillType::kEvenOdd;
        case PathFillType::InverseWinding: return SkPathFillType::kInverseWinding;
        case PathFillType::InverseEvenOdd: return SkPathFillType::kInverseEvenOdd;
    }
    return SkPathFillType::kWinding;
}

PathFillType skiaToPathFillType(SkPathFillType fillType) {
    switch (fillType) {
        case SkPathFillType::kWinding: return PathFillType::Winding;
        case SkPathFillType::kEvenOdd: return PathFillType::EvenOdd;
        case SkPathFillType::kInverseWinding: return PathFillType::InverseWinding;
        case SkPathFillType::kInverseEvenOdd: return PathFillType::InverseEvenOdd;
    }
    return PathFillType::Winding;
}

SkPathOp pathOpToSkia(PathOp op) {
    switch (op) {
        case PathOp::Difference: return kDifference_SkPathOp;
        case PathOp::Intersect: return kIntersect_SkPathOp;
        case PathOp::Union: return kUnion_SkPathOp;
        case PathOp::XOR: return kXOR_SkPathOp;
        case PathOp::ReverseDifference: return kReverseDifference_SkPathOp;
    }
    return kUnion_SkPathOp;
}

} // namespace

// ============================================================================
// Path2D Implementation
// ============================================================================

struct Path2D::Impl {
    SkPathBuilder builder;
    mutable SkPath cachedPath;
    mutable bool pathDirty = true;

    SkPath& getPath() const {
        if (pathDirty) {
            cachedPath = builder.snapshot();
            pathDirty = false;
        }
        return cachedPath;
    }

    void markDirty() {
        pathDirty = true;
    }
};

Path2D::Path2D() : impl_(std::make_unique<Impl>()) {}

Path2D::Path2D(const Path2D& other) : impl_(std::make_unique<Impl>()) {
    impl_->builder = SkPathBuilder(other.impl_->getPath());
    impl_->markDirty();
}

Path2D::Path2D(const char* svgPath) : impl_(std::make_unique<Impl>()) {
    SkPath path;
    SkParsePath::FromSVGString(svgPath, &path);
    impl_->builder = SkPathBuilder(path);
    impl_->markDirty();
}

Path2D::~Path2D() = default;

Path2D& Path2D::operator=(const Path2D& other) {
    if (this != &other) {
        impl_->builder = SkPathBuilder(other.impl_->getPath());
        impl_->markDirty();
    }
    return *this;
}

Path2D::Path2D(Path2D&&) noexcept = default;
Path2D& Path2D::operator=(Path2D&&) noexcept = default;

void Path2D::closePath() {
    impl_->builder.close();
    impl_->markDirty();
}

void Path2D::moveTo(float x, float y) {
    impl_->builder.moveTo(x, y);
    impl_->markDirty();
}

void Path2D::lineTo(float x, float y) {
    impl_->builder.lineTo(x, y);
    impl_->markDirty();
}

void Path2D::bezierCurveTo(float cp1x, float cp1y, float cp2x, float cp2y, float x, float y) {
    impl_->builder.cubicTo(cp1x, cp1y, cp2x, cp2y, x, y);
    impl_->markDirty();
}

void Path2D::quadraticCurveTo(float cpx, float cpy, float x, float y) {
    impl_->builder.quadTo(cpx, cpy, x, y);
    impl_->markDirty();
}

void Path2D::arc(float x, float y, float radius, float startAngle, float endAngle, bool counterclockwise) {
    float sweepAngle = endAngle - startAngle;
    if (counterclockwise) {
        if (sweepAngle > 0) {
            sweepAngle -= 2.0f * static_cast<float>(M_PI);
        }
    } else {
        if (sweepAngle < 0) {
            sweepAngle += 2.0f * static_cast<float>(M_PI);
        }
    }

    float startDeg = startAngle * 180.0f / static_cast<float>(M_PI);
    float sweepDeg = sweepAngle * 180.0f / static_cast<float>(M_PI);

    SkRect oval = SkRect::MakeLTRB(x - radius, y - radius, x + radius, y + radius);

    SkPath& currentPath = impl_->getPath();
    if (currentPath.isEmpty()) {
        float sx = x + radius * std::cos(startAngle);
        float sy = y + radius * std::sin(startAngle);
        impl_->builder.moveTo(sx, sy);
    }

    impl_->builder.arcTo(oval, startDeg, sweepDeg, false);
    impl_->markDirty();
}

void Path2D::arcTo(float x1, float y1, float x2, float y2, float radius) {
    impl_->builder.arcTo(SkPoint::Make(x1, y1), SkPoint::Make(x2, y2), radius);
    impl_->markDirty();
}

void Path2D::ellipse(float x, float y, float radiusX, float radiusY, float rotation,
                     float startAngle, float endAngle, bool counterclockwise) {
    float sweepAngle = endAngle - startAngle;
    if (counterclockwise) {
        if (sweepAngle > 0) sweepAngle -= 2.0f * static_cast<float>(M_PI);
    } else {
        if (sweepAngle < 0) sweepAngle += 2.0f * static_cast<float>(M_PI);
    }

    SkMatrix transform;
    transform.setRotate(rotation * 180.0f / static_cast<float>(M_PI), x, y);

    SkPathBuilder ellipseBuilder;
    SkRect oval = SkRect::MakeLTRB(x - radiusX, y - radiusY, x + radiusX, y + radiusY);

    float startDeg = startAngle * 180.0f / static_cast<float>(M_PI);
    float sweepDeg = sweepAngle * 180.0f / static_cast<float>(M_PI);

    // As in arc(), Skia reduces a 360-degree arcTo sweep to zero.
    if (std::abs(sweepDeg) >= 359.9f) {
        float halfSweep = sweepDeg / 2.0f;
        ellipseBuilder.arcTo(oval, startDeg, halfSweep, true);
        ellipseBuilder.arcTo(oval, startDeg + halfSweep, halfSweep, false);
    } else {
        ellipseBuilder.arcTo(oval, startDeg, sweepDeg, true);
    }
    SkPath ellipsePath = ellipseBuilder.detach(&transform);

    impl_->builder.addPath(ellipsePath);
    impl_->markDirty();
}

void Path2D::rect(float x, float y, float width, float height) {
    impl_->builder.addRect(SkRect::MakeXYWH(x, y, width, height));
    impl_->markDirty();
}

void Path2D::roundRect(float x, float y, float width, float height, float radii) {
    impl_->builder.addRRect(SkRRect::MakeRectXY(
        SkRect::MakeXYWH(x, y, width, height), radii, radii));
    impl_->markDirty();
}

void Path2D::roundRect(float x, float y, float width, float height, float radii[4]) {
    SkVector corners[4] = {
        {radii[0], radii[0]},
        {radii[1], radii[1]},
        {radii[2], radii[2]},
        {radii[3], radii[3]}
    };
    SkRRect rrect;
    rrect.setRectRadii(SkRect::MakeXYWH(x, y, width, height), corners);
    impl_->builder.addRRect(rrect);
    impl_->markDirty();
}

void Path2D::addPath(const Path2D& path) {
    impl_->builder.addPath(path.impl_->getPath());
    impl_->markDirty();
}

void Path2D::addPath(const Path2D& path, const TransformMatrix& transform) {
    SkMatrix matrix = SkMatrix::MakeAll(
        transform.a, transform.c, transform.e,
        transform.b, transform.d, transform.f,
        0, 0, 1);
    impl_->builder.addPath(path.impl_->getPath(), matrix);
    impl_->markDirty();
}

// === Conic curves ===
void Path2D::conicTo(float cpx, float cpy, float x, float y, float weight) {
    impl_->builder.conicTo(cpx, cpy, x, y, weight);
    impl_->markDirty();
}

// === Relative path commands ===
void Path2D::rMoveTo(float dx, float dy) {
    impl_->builder.rMoveTo(dx, dy);
    impl_->markDirty();
}

void Path2D::rLineTo(float dx, float dy) {
    impl_->builder.rLineTo(dx, dy);
    impl_->markDirty();
}

void Path2D::rQuadraticCurveTo(float dcpx, float dcpy, float dx, float dy) {
    impl_->builder.rQuadTo(dcpx, dcpy, dx, dy);
    impl_->markDirty();
}

void Path2D::rBezierCurveTo(float dcp1x, float dcp1y, float dcp2x, float dcp2y, float dx, float dy) {
    impl_->builder.rCubicTo(dcp1x, dcp1y, dcp2x, dcp2y, dx, dy);
    impl_->markDirty();
}

void Path2D::rConicTo(float dcpx, float dcpy, float dx, float dy, float weight) {
    impl_->builder.rConicTo(dcpx, dcpy, dx, dy, weight);
    impl_->markDirty();
}

// === Add primitives directly ===
void Path2D::addCircle(float cx, float cy, float radius) {
    impl_->builder.addCircle(cx, cy, radius);
    impl_->markDirty();
}

void Path2D::addOval(float x, float y, float width, float height) {
    impl_->builder.addOval(SkRect::MakeXYWH(x, y, width, height));
    impl_->markDirty();
}

void Path2D::addArc(float x, float y, float width, float height, float startAngle, float sweepAngle) {
    // Convert radians to degrees for Skia
    float startDeg = startAngle * 180.0f / static_cast<float>(M_PI);
    float sweepDeg = sweepAngle * 180.0f / static_cast<float>(M_PI);
    impl_->builder.addArc(SkRect::MakeXYWH(x, y, width, height), startDeg, sweepDeg);
    impl_->markDirty();
}

void Path2D::addPolygon(std::span<const float> points, bool close) {
    // points contains x,y pairs, so point count is size/2
    size_t pointCount = points.size() / 2;
    if (pointCount < 2) return;
    std::vector<SkPoint> skPoints;
    skPoints.reserve(pointCount);
    for (size_t i = 0; i < pointCount; ++i) {
        skPoints.push_back(SkPoint::Make(points[i * 2], points[i * 2 + 1]));
    }
    impl_->builder.addPolygon(SkSpan<const SkPoint>(skPoints), close);
    impl_->markDirty();
}

// === Path queries ===
bool Path2D::isEmpty() const {
    return impl_->getPath().isEmpty();
}

PathBounds Path2D::getBounds() const {
    SkRect bounds = impl_->getPath().getBounds();
    return {bounds.fLeft, bounds.fTop, bounds.fRight, bounds.fBottom};
}

PathBounds Path2D::getTightBounds() const {
    SkRect bounds = impl_->getPath().computeTightBounds();
    return {bounds.fLeft, bounds.fTop, bounds.fRight, bounds.fBottom};
}

bool Path2D::getLastPoint(float& x, float& y) const {
    SkPoint pt;
    if (impl_->getPath().getLastPt(&pt)) {
        x = pt.fX;
        y = pt.fY;
        return true;
    }
    return false;
}

int Path2D::countPoints() const {
    return impl_->getPath().countPoints();
}

int Path2D::countVerbs() const {
    return impl_->getPath().countVerbs();
}

bool Path2D::contains(float x, float y) const {
    return impl_->getPath().contains(x, y);
}

// === Fill type ===
PathFillType Path2D::getFillType() const {
    return skiaToPathFillType(impl_->getPath().getFillType());
}

void Path2D::setFillType(PathFillType fillType) {
    impl_->builder.setFillType(pathFillTypeToSkia(fillType));
    impl_->markDirty();
}

// === Path modifications ===
void Path2D::reset() {
    impl_->builder.reset();
    impl_->markDirty();
}

void Path2D::transform(const TransformMatrix& matrix) {
    SkMatrix m = SkMatrix::MakeAll(
        matrix.a, matrix.c, matrix.e,
        matrix.b, matrix.d, matrix.f,
        0, 0, 1);
    SkPath transformed = impl_->getPath().makeTransform(m);
    impl_->builder = SkPathBuilder(transformed);
    impl_->markDirty();
}

void Path2D::offset(float dx, float dy) {
    SkMatrix m = SkMatrix::Translate(dx, dy);
    SkPath offsetPath = impl_->getPath().makeTransform(m);
    impl_->builder = SkPathBuilder(offsetPath);
    impl_->markDirty();
}

void Path2D::reverse() {
    // Build reversed path by iterating through verbs/points in reverse
    const SkPath& path = impl_->getPath();
    SkPathBuilder reversed;

    // Collect all contours with their verbs and points
    struct Contour {
        std::vector<SkPath::Verb> verbs;
        std::vector<SkPoint> points;
        std::vector<float> conicWeights;
    };
    std::vector<Contour> contours;
    Contour current;

    SkPath::Iter iter(path, false);
    SkPoint pts[4];
    SkPath::Verb verb;

    while ((verb = iter.next(pts)) != SkPath::kDone_Verb) {
        if (verb == SkPath::kMove_Verb && !current.verbs.empty()) {
            contours.push_back(std::move(current));
            current = Contour();
        }
        current.verbs.push_back(verb);
        switch (verb) {
            case SkPath::kMove_Verb: current.points.push_back(pts[0]); break;
            case SkPath::kLine_Verb: current.points.push_back(pts[1]); break;
            case SkPath::kQuad_Verb: current.points.push_back(pts[1]); current.points.push_back(pts[2]); break;
            case SkPath::kConic_Verb:
                current.points.push_back(pts[1]); current.points.push_back(pts[2]);
                current.conicWeights.push_back(iter.conicWeight());
                break;
            case SkPath::kCubic_Verb: current.points.push_back(pts[1]); current.points.push_back(pts[2]); current.points.push_back(pts[3]); break;
            case SkPath::kClose_Verb: break;
            default: break;
        }
    }
    if (!current.verbs.empty()) {
        contours.push_back(std::move(current));
    }

    // Build path from contours in reverse order
    for (auto cit = contours.rbegin(); cit != contours.rend(); ++cit) {
        const auto& c = *cit;
        if (c.verbs.empty()) continue;

        // Find starting point (last point of contour)
        int ptIdx = (int)c.points.size() - 1;
        int conicIdx = (int)c.conicWeights.size() - 1;

        if (ptIdx >= 0) {
            reversed.moveTo(c.points[ptIdx--]);
        }

        // Process verbs in reverse (skip move and close)
        for (int i = (int)c.verbs.size() - 1; i >= 0; --i) {
            switch (c.verbs[i]) {
                case SkPath::kLine_Verb:
                    if (ptIdx >= 0) reversed.lineTo(c.points[ptIdx--]);
                    break;
                case SkPath::kQuad_Verb:
                    if (ptIdx >= 1) { reversed.quadTo(c.points[ptIdx], c.points[ptIdx-1]); ptIdx -= 2; }
                    break;
                case SkPath::kConic_Verb:
                    if (ptIdx >= 1 && conicIdx >= 0) {
                        reversed.conicTo(c.points[ptIdx], c.points[ptIdx-1], c.conicWeights[conicIdx--]);
                        ptIdx -= 2;
                    }
                    break;
                case SkPath::kCubic_Verb:
                    if (ptIdx >= 2) { reversed.cubicTo(c.points[ptIdx], c.points[ptIdx-1], c.points[ptIdx-2]); ptIdx -= 3; }
                    break;
                case SkPath::kClose_Verb:
                    reversed.close();
                    break;
                default: break;
            }
        }
    }

    impl_->builder = std::move(reversed);
    impl_->markDirty();
}

// === Boolean operations ===
bool Path2D::op(const Path2D& other, PathOp operation) {
    SkPath result;
    if (Op(impl_->getPath(), other.impl_->getPath(), pathOpToSkia(operation), &result)) {
        impl_->builder = SkPathBuilder(result);
        impl_->markDirty();
        return true;
    }
    return false;
}

Path2D Path2D::unite(const Path2D& path1, const Path2D& path2) {
    Path2D result(path1);
    result.op(path2, PathOp::Union);
    return result;
}

Path2D Path2D::intersect(const Path2D& path1, const Path2D& path2) {
    Path2D result(path1);
    result.op(path2, PathOp::Intersect);
    return result;
}

Path2D Path2D::subtract(const Path2D& path1, const Path2D& path2) {
    Path2D result(path1);
    result.op(path2, PathOp::Difference);
    return result;
}

Path2D Path2D::exclude(const Path2D& path1, const Path2D& path2) {
    Path2D result(path1);
    result.op(path2, PathOp::XOR);
    return result;
}

// === Path simplification ===
bool Path2D::simplify() {
    SkPath result;
    if (Simplify(impl_->getPath(), &result)) {
        impl_->builder = SkPathBuilder(result);
        impl_->markDirty();
        return true;
    }
    return false;
}

// === Stroke to fill conversion ===
Path2D Path2D::strokeToFill(float strokeWidth, LineCap cap, LineJoin join, float miterLimit) const {
    SkPaint paint;
    paint.setStyle(SkPaint::kStroke_Style);
    paint.setStrokeWidth(strokeWidth);
    paint.setStrokeCap(detail::lineCapToSkia(cap));
    paint.setStrokeJoin(detail::lineJoinToSkia(join));
    paint.setStrokeMiter(miterLimit);

    SkPath strokedPath = skpathutils::FillPathWithPaint(impl_->getPath(), paint);
    Path2D result;
    result.impl_->builder = SkPathBuilder(strokedPath);
    result.impl_->markDirty();
    return result;
}

// === Export ===
std::string Path2D::toSVGString() const {
    return SkParsePath::ToSVGString(impl_->getPath()).c_str();
}

// === Raw data access ===
std::vector<std::pair<float, float>> Path2D::getPoints() const {
    const SkPath& path = impl_->getPath();
    int count = path.countPoints();
    std::vector<std::pair<float, float>> points;
    points.reserve(count);

    std::vector<SkPoint> skPoints(count);
    path.getPoints(SkSpan<SkPoint>(skPoints));

    for (const auto& pt : skPoints) {
        points.emplace_back(pt.fX, pt.fY);
    }
    return points;
}

SkPath* Path2D::skPath() const {
    return &impl_->getPath();
}

} // namespace mgfx
