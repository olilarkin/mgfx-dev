// Must be defined before cmath for M_PI on Windows
#define _USE_MATH_DEFINES
#include <cmath>

#include "mgfx_canvas.h"
#include "mgfx_fonts.h"
#include "mgfx_resources.h"

#ifdef MGFX_HAS_SVG
#include "mgfx_svg.h"
#endif

#ifdef MGFX_HAS_SKPARAGRAPH
#include "mgfx_paragraph.h"
#endif

#include "include/core/SkCanvas.h"
#include "include/core/SkColor.h"
#include "include/core/SkData.h"
#include "include/core/SkFont.h"
#include "include/core/SkFontMetrics.h"
#include "include/core/SkImage.h"
#include "include/core/SkMatrix.h"
#include "include/core/SkPaint.h"
#include "include/core/SkPath.h"
#include "include/core/SkPathBuilder.h"
#include "include/core/SkPathEffect.h"
#include "include/core/SkRRect.h"
#include "include/core/SkSamplingOptions.h"
#include "include/core/SkShader.h"
#include "include/core/SkSurface.h"
#include "include/core/SkTextBlob.h"
#include "include/core/SkTypeface.h"
#include "include/core/SkFontMgr.h"
#include "include/effects/SkDashPathEffect.h"
#include "include/effects/SkGradient.h"
#include "include/effects/SkImageFilters.h"
#include "include/utils/SkParsePath.h"
#include "include/core/SkPathUtils.h"
#include "include/gpu/graphite/Image.h"
#include "include/pathops/SkPathOps.h"
#include "include/core/SkPathMeasure.h"
#include "include/core/SkStrokeRec.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>
#include <mutex>
#include <span>
#include <stack>
#include <unordered_map>

namespace mgfx {

// ============================================================================
// Color Parsing
// ============================================================================

namespace {

// Named CSS colors (subset of common ones)
const std::unordered_map<std::string, uint32_t> kNamedColors = {
    {"transparent", 0x00000000},
    {"black", 0xFF000000},
    {"white", 0xFFFFFFFF},
    {"red", 0xFFFF0000},
    {"green", 0xFF008000},
    {"blue", 0xFF0000FF},
    {"yellow", 0xFFFFFF00},
    {"cyan", 0xFF00FFFF},
    {"magenta", 0xFFFF00FF},
    {"orange", 0xFFFFA500},
    {"purple", 0xFF800080},
    {"pink", 0xFFFFC0CB},
    {"gray", 0xFF808080},
    {"grey", 0xFF808080},
    {"silver", 0xFFC0C0C0},
    {"maroon", 0xFF800000},
    {"olive", 0xFF808000},
    {"lime", 0xFF00FF00},
    {"aqua", 0xFF00FFFF},
    {"teal", 0xFF008080},
    {"navy", 0xFF000080},
    {"fuchsia", 0xFFFF00FF},
};

int hexCharToInt(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return 0;
}

uint32_t parseHexColor(const char* hex) {
    size_t len = strlen(hex);
    if (len == 0) return 0xFF000000;

    if (hex[0] == '#') {
        hex++;
        len--;
    }

    uint32_t r = 0, g = 0, b = 0, a = 255;

    if (len == 3) {
        // #RGB
        r = hexCharToInt(hex[0]) * 17;
        g = hexCharToInt(hex[1]) * 17;
        b = hexCharToInt(hex[2]) * 17;
    } else if (len == 4) {
        // #RGBA
        r = hexCharToInt(hex[0]) * 17;
        g = hexCharToInt(hex[1]) * 17;
        b = hexCharToInt(hex[2]) * 17;
        a = hexCharToInt(hex[3]) * 17;
    } else if (len == 6) {
        // #RRGGBB
        r = hexCharToInt(hex[0]) * 16 + hexCharToInt(hex[1]);
        g = hexCharToInt(hex[2]) * 16 + hexCharToInt(hex[3]);
        b = hexCharToInt(hex[4]) * 16 + hexCharToInt(hex[5]);
    } else if (len == 8) {
        // #RRGGBBAA
        r = hexCharToInt(hex[0]) * 16 + hexCharToInt(hex[1]);
        g = hexCharToInt(hex[2]) * 16 + hexCharToInt(hex[3]);
        b = hexCharToInt(hex[4]) * 16 + hexCharToInt(hex[5]);
        a = hexCharToInt(hex[6]) * 16 + hexCharToInt(hex[7]);
    }

    return (a << 24) | (r << 16) | (g << 8) | b;
}

uint32_t parseRGBColor(const char* str) {
    // Parse rgb(r, g, b) or rgba(r, g, b, a)
    int r = 0, g = 0, b = 0;
    float a = 1.0f;

    if (strncmp(str, "rgba(", 5) == 0) {
        sscanf(str, "rgba(%d,%d,%d,%f)", &r, &g, &b, &a);
    } else if (strncmp(str, "rgb(", 4) == 0) {
        sscanf(str, "rgb(%d,%d,%d)", &r, &g, &b);
    }

    r = std::clamp(r, 0, 255);
    g = std::clamp(g, 0, 255);
    b = std::clamp(b, 0, 255);
    a = std::clamp(a, 0.0f, 1.0f);

    return (static_cast<uint32_t>(a * 255) << 24) |
           (static_cast<uint32_t>(r) << 16) |
           (static_cast<uint32_t>(g) << 8) |
           static_cast<uint32_t>(b);
}

uint32_t parseHSLColor(const char* str) {
    // Parse hsl(h, s%, l%) or hsla(h, s%, l%, a)
    float h = 0.0f, s = 0.0f, l = 0.0f;
    float a = 1.0f;

    if (strncmp(str, "hsla(", 5) == 0) {
        sscanf(str, "hsla(%f,%f%%,%f%%,%f)", &h, &s, &l, &a);
    } else if (strncmp(str, "hsl(", 4) == 0) {
        sscanf(str, "hsl(%f,%f%%,%f%%)", &h, &s, &l);
    }

    h = std::fmod(h, 360.0f);
    if (h < 0.0f) h += 360.0f;
    s = std::clamp(s / 100.0f, 0.0f, 1.0f);
    l = std::clamp(l / 100.0f, 0.0f, 1.0f);
    a = std::clamp(a, 0.0f, 1.0f);

    // Chroma, then the second-largest component for this sixth of the wheel
    const float c = (1.0f - std::fabs(2.0f * l - 1.0f)) * s;
    const float x = c * (1.0f - std::fabs(std::fmod(h / 60.0f, 2.0f) - 1.0f));
    const float m = l - c / 2.0f;

    float r = 0.0f, g = 0.0f, b = 0.0f;
    if (h < 60.0f)       { r = c; g = x; }
    else if (h < 120.0f) { r = x; g = c; }
    else if (h < 180.0f) { g = c; b = x; }
    else if (h < 240.0f) { g = x; b = c; }
    else if (h < 300.0f) { r = x; b = c; }
    else                 { r = c; b = x; }

    auto channel = [m](float v) {
        return static_cast<uint32_t>(std::lround(std::clamp(v + m, 0.0f, 1.0f) * 255.0f));
    };

    return (static_cast<uint32_t>(a * 255) << 24) |
           (channel(r) << 16) |
           (channel(g) << 8) |
           channel(b);
}

SkBlendMode compositeOpToBlendMode(CompositeOperation op) {
    switch (op) {
        case CompositeOperation::SourceOver: return SkBlendMode::kSrcOver;
        case CompositeOperation::SourceIn: return SkBlendMode::kSrcIn;
        case CompositeOperation::SourceOut: return SkBlendMode::kSrcOut;
        case CompositeOperation::SourceAtop: return SkBlendMode::kSrcATop;
        case CompositeOperation::DestinationOver: return SkBlendMode::kDstOver;
        case CompositeOperation::DestinationIn: return SkBlendMode::kDstIn;
        case CompositeOperation::DestinationOut: return SkBlendMode::kDstOut;
        case CompositeOperation::DestinationAtop: return SkBlendMode::kDstATop;
        case CompositeOperation::Lighter: return SkBlendMode::kPlus;
        case CompositeOperation::Copy: return SkBlendMode::kSrc;
        case CompositeOperation::Xor: return SkBlendMode::kXor;
        case CompositeOperation::Multiply: return SkBlendMode::kMultiply;
        case CompositeOperation::Screen: return SkBlendMode::kScreen;
        case CompositeOperation::Overlay: return SkBlendMode::kOverlay;
        case CompositeOperation::Darken: return SkBlendMode::kDarken;
        case CompositeOperation::Lighten: return SkBlendMode::kLighten;
        case CompositeOperation::ColorDodge: return SkBlendMode::kColorDodge;
        case CompositeOperation::ColorBurn: return SkBlendMode::kColorBurn;
        case CompositeOperation::HardLight: return SkBlendMode::kHardLight;
        case CompositeOperation::SoftLight: return SkBlendMode::kSoftLight;
        case CompositeOperation::Difference: return SkBlendMode::kDifference;
        case CompositeOperation::Exclusion: return SkBlendMode::kExclusion;
        case CompositeOperation::Hue: return SkBlendMode::kHue;
        case CompositeOperation::Saturation: return SkBlendMode::kSaturation;
        case CompositeOperation::Color: return SkBlendMode::kColor;
        case CompositeOperation::Luminosity: return SkBlendMode::kLuminosity;
    }
    return SkBlendMode::kSrcOver;
}

SkPaint::Cap lineCapToSkia(LineCap cap) {
    switch (cap) {
        case LineCap::Butt: return SkPaint::kButt_Cap;
        case LineCap::Round: return SkPaint::kRound_Cap;
        case LineCap::Square: return SkPaint::kSquare_Cap;
    }
    return SkPaint::kButt_Cap;
}

SkPaint::Join lineJoinToSkia(LineJoin join) {
    switch (join) {
        case LineJoin::Miter: return SkPaint::kMiter_Join;
        case LineJoin::Round: return SkPaint::kRound_Join;
        case LineJoin::Bevel: return SkPaint::kBevel_Join;
    }
    return SkPaint::kMiter_Join;
}

SkPathFillType fillRuleToSkia(FillRule rule) {
    switch (rule) {
        case FillRule::NonZero: return SkPathFillType::kWinding;
        case FillRule::EvenOdd: return SkPathFillType::kEvenOdd;
    }
    return SkPathFillType::kWinding;
}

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

SkTileMode patternRepeatToTileMode(PatternRepeat repeat, bool isX) {
    switch (repeat) {
        case PatternRepeat::Repeat: return SkTileMode::kRepeat;
        case PatternRepeat::RepeatX: return isX ? SkTileMode::kRepeat : SkTileMode::kDecal;
        case PatternRepeat::RepeatY: return isX ? SkTileMode::kDecal : SkTileMode::kRepeat;
        case PatternRepeat::NoRepeat: return SkTileMode::kDecal;
    }
    return SkTileMode::kRepeat;
}

SkSamplingOptions getSamplingOptions(ImageSmoothingQuality quality, bool enabled) {
    if (!enabled) {
        return SkSamplingOptions(SkFilterMode::kNearest);
    }
    switch (quality) {
        case ImageSmoothingQuality::Low:
            return SkSamplingOptions(SkFilterMode::kLinear);
        case ImageSmoothingQuality::Medium:
            return SkSamplingOptions(SkFilterMode::kLinear, SkMipmapMode::kLinear);
        case ImageSmoothingQuality::High:
            return SkSamplingOptions(SkCubicResampler::Mitchell());
    }
    return SkSamplingOptions(SkFilterMode::kLinear);
}

} // anonymous namespace

uint32_t parseCSSColor(const char* cssColor) {
    if (!cssColor || cssColor[0] == '\0') {
        return 0xFF000000;  // Black
    }

    // Check for hex color
    if (cssColor[0] == '#') {
        return parseHexColor(cssColor);
    }

    // Check for rgb/rgba
    if (strncmp(cssColor, "rgb", 3) == 0) {
        return parseRGBColor(cssColor);
    }

    // Check for hsl/hsla
    if (strncmp(cssColor, "hsl", 3) == 0) {
        return parseHSLColor(cssColor);
    }

    // Check named colors
    std::string name(cssColor);
    std::transform(name.begin(), name.end(), name.begin(), ::tolower);
    auto it = kNamedColors.find(name);
    if (it != kNamedColors.end()) {
        return it->second;
    }

    return 0xFF000000;  // Default to black
}

// ============================================================================
// FillStyle Implementation
// ============================================================================

enum class FillStyleType {
    Color,
    Gradient,
    Pattern
};

struct FillStyle::Impl {
    FillStyleType type = FillStyleType::Color;
    uint32_t color = 0xFF000000;
    sk_sp<SkShader> shader;
};

FillStyle::FillStyle() : impl_(std::make_unique<Impl>()) {}

FillStyle::FillStyle(uint32_t color) : impl_(std::make_unique<Impl>()) {
    impl_->type = FillStyleType::Color;
    impl_->color = color;
}

FillStyle::FillStyle(const char* cssColor) : impl_(std::make_unique<Impl>()) {
    impl_->type = FillStyleType::Color;
    impl_->color = parseCSSColor(cssColor);
}

FillStyle::FillStyle(const CanvasGradient& gradient) : impl_(std::make_unique<Impl>()) {
    impl_->type = FillStyleType::Gradient;
    if (gradient.shader()) {
        impl_->shader = sk_ref_sp(gradient.shader());
    }
}

FillStyle::FillStyle(const CanvasPattern& pattern) : impl_(std::make_unique<Impl>()) {
    impl_->type = FillStyleType::Pattern;
    if (pattern.shader()) {
        impl_->shader = sk_ref_sp(pattern.shader());
    }
}

FillStyle::~FillStyle() = default;

FillStyle::FillStyle(const FillStyle& other) : impl_(std::make_unique<Impl>(*other.impl_)) {}

FillStyle& FillStyle::operator=(const FillStyle& other) {
    if (this != &other) {
        *impl_ = *other.impl_;
    }
    return *this;
}

FillStyle::FillStyle(FillStyle&&) noexcept = default;
FillStyle& FillStyle::operator=(FillStyle&&) noexcept = default;

void FillStyle::applyTo(SkPaint& paint) const {
    if (impl_->type == FillStyleType::Color) {
        paint.setColor(impl_->color);
        paint.setShader(nullptr);
    } else {
        paint.setShader(impl_->shader);
    }
}

// ============================================================================
// CanvasGradient Implementation
// ============================================================================

struct CanvasGradient::Impl {
    bool isRadial = false;
    float x0 = 0, y0 = 0, r0 = 0;
    float x1 = 0, y1 = 0, r1 = 0;
    std::vector<SkColor> colors;
    std::vector<SkScalar> positions;
    sk_sp<SkShader> shader;
};

CanvasGradient::CanvasGradient(float x0, float y0, float x1, float y1)
    : impl_(std::make_unique<Impl>()) {
    impl_->isRadial = false;
    impl_->x0 = x0;
    impl_->y0 = y0;
    impl_->x1 = x1;
    impl_->y1 = y1;
}

CanvasGradient::CanvasGradient(float x0, float y0, float r0, float x1, float y1, float r1)
    : impl_(std::make_unique<Impl>()) {
    impl_->isRadial = true;
    impl_->x0 = x0;
    impl_->y0 = y0;
    impl_->r0 = r0;
    impl_->x1 = x1;
    impl_->y1 = y1;
    impl_->r1 = r1;
}

CanvasGradient::~CanvasGradient() = default;
CanvasGradient::CanvasGradient(CanvasGradient&&) noexcept = default;
CanvasGradient& CanvasGradient::operator=(CanvasGradient&&) noexcept = default;

void CanvasGradient::addColorStop(float offset, uint32_t color) {
    impl_->colors.push_back(color);
    impl_->positions.push_back(std::clamp(offset, 0.0f, 1.0f));
    rebuildShader();
}

void CanvasGradient::addColorStop(float offset, const char* cssColor) {
    addColorStop(offset, parseCSSColor(cssColor));
}

void CanvasGradient::rebuildShader() {
    if (impl_->colors.empty()) {
        impl_->shader = nullptr;
        return;
    }

    // Sort by position
    std::vector<std::pair<float, SkColor>> stops;
    for (size_t i = 0; i < impl_->colors.size(); ++i) {
        stops.emplace_back(impl_->positions[i], impl_->colors[i]);
    }
    std::sort(stops.begin(), stops.end());

    std::vector<SkColor4f> sortedColors;
    std::vector<float> sortedPositions;
    for (const auto& stop : stops) {
        sortedPositions.push_back(stop.first);
        sortedColors.push_back(SkColor4f::FromColor(stop.second));
    }

    SkGradient grad({{sortedColors.data(), sortedColors.size()},
                     {sortedPositions.data(), sortedPositions.size()},
                     SkTileMode::kClamp}, {});
    if (impl_->isRadial) {
        impl_->shader = SkShaders::TwoPointConicalGradient(
            SkPoint::Make(impl_->x0, impl_->y0), impl_->r0,
            SkPoint::Make(impl_->x1, impl_->y1), impl_->r1,
            grad);
    } else {
        SkPoint pts[2] = {
            SkPoint::Make(impl_->x0, impl_->y0),
            SkPoint::Make(impl_->x1, impl_->y1)
        };
        impl_->shader = SkShaders::LinearGradient(pts, grad);
    }
}

SkShader* CanvasGradient::shader() const {
    return impl_->shader.get();
}

// ============================================================================
// CanvasPattern Implementation
// ============================================================================

struct CanvasPattern::Impl {
    sk_sp<SkImage> image;
    PatternRepeat repeat;
    SkMatrix transform = SkMatrix::I();
    sk_sp<SkShader> shader;
};

CanvasPattern::CanvasPattern(SkImage* image, PatternRepeat repeat)
    : impl_(std::make_unique<Impl>()) {
    impl_->image = sk_ref_sp(image);
    impl_->repeat = repeat;
    rebuildShader();
}

CanvasPattern::~CanvasPattern() = default;
CanvasPattern::CanvasPattern(CanvasPattern&&) noexcept = default;
CanvasPattern& CanvasPattern::operator=(CanvasPattern&&) noexcept = default;

void CanvasPattern::setTransform(const TransformMatrix& matrix) {
    impl_->transform = SkMatrix::MakeAll(
        matrix.a, matrix.c, matrix.e,
        matrix.b, matrix.d, matrix.f,
        0, 0, 1);
    rebuildShader();
}

void CanvasPattern::rebuildShader() {
    if (!impl_->image) {
        impl_->shader = nullptr;
        return;
    }

    SkTileMode tmx = patternRepeatToTileMode(impl_->repeat, true);
    SkTileMode tmy = patternRepeatToTileMode(impl_->repeat, false);

    impl_->shader = impl_->image->makeShader(
        tmx, tmy,
        SkSamplingOptions(SkFilterMode::kLinear),
        &impl_->transform);
}

SkShader* CanvasPattern::shader() const {
    return impl_->shader.get();
}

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
    paint.setStrokeCap(lineCapToSkia(cap));
    paint.setStrokeJoin(lineJoinToSkia(join));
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

// ============================================================================
// ImageData Implementation
// ============================================================================

struct ImageData::Impl {
    int width = 0;
    int height = 0;
    std::vector<uint8_t> data;
    uint8_t* externalData = nullptr;
};

ImageData::ImageData(int width, int height) : impl_(std::make_unique<Impl>()) {
    impl_->width = width;
    impl_->height = height;
    impl_->data.resize(static_cast<size_t>(width) * static_cast<size_t>(height) * 4, 0);
}

ImageData::ImageData(uint8_t* data, int width, int height) : impl_(std::make_unique<Impl>()) {
    impl_->width = width;
    impl_->height = height;
    impl_->externalData = data;
}

ImageData::~ImageData() = default;
ImageData::ImageData(ImageData&&) noexcept = default;
ImageData& ImageData::operator=(ImageData&&) noexcept = default;

int ImageData::width() const { return impl_->width; }
int ImageData::height() const { return impl_->height; }

uint8_t* ImageData::data() {
    return impl_->externalData ? impl_->externalData : impl_->data.data();
}

const uint8_t* ImageData::data() const {
    return impl_->externalData ? impl_->externalData : impl_->data.data();
}

size_t ImageData::byteLength() const {
    return static_cast<size_t>(impl_->width) * static_cast<size_t>(impl_->height) * 4;
}

// ============================================================================
// Canvas2D Implementation
// ============================================================================

struct Canvas2DState {
    FillStyle fillStyle{0xFF000000u};
    FillStyle strokeStyle{0xFF000000u};

    float globalAlpha = 1.0f;
    CompositeOperation compositeOp = CompositeOperation::SourceOver;

    float lineWidth = 1.0f;
    LineCap lineCap = LineCap::Butt;
    LineJoin lineJoin = LineJoin::Miter;
    float miterLimit = 10.0f;
    std::vector<float> lineDash;
    float lineDashOffset = 0.0f;

    std::string font = "10px sans-serif";
    sk_sp<SkTypeface> typeface;
    float fontSize = 10.0f;
    std::string fontFamily = "sans-serif";  // Extracted font family for SkParagraph
    TextAlign textAlign = TextAlign::Start;
    TextBaseline textBaseline = TextBaseline::Alphabetic;

    float shadowBlur = 0.0f;
    uint32_t shadowColor = 0x00000000;
    float shadowOffsetX = 0.0f;
    float shadowOffsetY = 0.0f;

    bool imageSmoothingEnabled = true;
    ImageSmoothingQuality imageSmoothingQuality = ImageSmoothingQuality::Low;
};

// Helper to create a default typeface using the system font manager
inline sk_sp<SkTypeface> makeDefaultTypeface() {
    return getFontManager()->matchFamilyStyle(nullptr, SkFontStyle::Normal());
}

// Process-global registry for fonts registered via Canvas2D::registerFont.
// Consulted by parseFont() before the system font manager, keyed by the
// normalized (lowercased, unquoted, first comma-separated entry) family name.
namespace {

std::mutex& fontRegistryMutex() {
    static std::mutex m;
    return m;
}

std::map<std::string, sk_sp<SkTypeface>>& fontRegistry() {
    static std::map<std::string, sk_sp<SkTypeface>> reg;
    return reg;
}

std::string normalizeFamilyName(const char* family) {
    std::string s = family ? family : "";
    if (size_t comma = s.find(','); comma != std::string::npos) {
        s.resize(comma);  // first entry of a fallback list
    }
    std::erase_if(s, [](char c) { return c == '"' || c == '\''; });
    // trim
    size_t b = s.find_first_not_of(" \t");
    size_t e = s.find_last_not_of(" \t");
    s = (b == std::string::npos) ? std::string() : s.substr(b, e - b + 1);
    std::transform(s.begin(), s.end(), s.begin(), ::tolower);
    return s;
}

sk_sp<SkTypeface> findRegisteredTypeface(const std::string& family) {
    std::lock_guard<std::mutex> lock(fontRegistryMutex());
    auto& reg = fontRegistry();
    auto it = reg.find(normalizeFamilyName(family.c_str()));
    return it != reg.end() ? it->second : nullptr;
}

} // namespace

struct Canvas2D::Impl {
    SkCanvas* canvas = nullptr;
    SkMatrix baseTransform;  // Initial transform (for HiDPI scaling)
    SkPathBuilder currentPathBuilder;
    mutable SkPath currentPathCache;
    mutable bool currentPathDirty = true;
    std::stack<Canvas2DState> stateStack;
    Canvas2DState state;

    SkPath& getCurrentPath() const {
        if (currentPathDirty) {
            currentPathCache = currentPathBuilder.snapshot();
            currentPathDirty = false;
        }
        return currentPathCache;
    }

    void markPathDirty() {
        currentPathDirty = true;
    }

    SkPaint makeFillPaint() const {
        SkPaint paint;
        paint.setAntiAlias(true);
        paint.setStyle(SkPaint::kFill_Style);
        state.fillStyle.applyTo(paint);
        paint.setAlphaf(paint.getAlphaf() * state.globalAlpha);
        paint.setBlendMode(compositeOpToBlendMode(state.compositeOp));
        applyShadow(paint);
        return paint;
    }

    SkPaint makeStrokePaint() const {
        SkPaint paint;
        paint.setAntiAlias(true);
        paint.setStyle(SkPaint::kStroke_Style);
        state.strokeStyle.applyTo(paint);
        paint.setAlphaf(paint.getAlphaf() * state.globalAlpha);
        paint.setBlendMode(compositeOpToBlendMode(state.compositeOp));
        paint.setStrokeWidth(state.lineWidth);
        paint.setStrokeCap(lineCapToSkia(state.lineCap));
        paint.setStrokeJoin(lineJoinToSkia(state.lineJoin));
        paint.setStrokeMiter(state.miterLimit);

        if (!state.lineDash.empty()) {
            paint.setPathEffect(SkDashPathEffect::Make(
                SkSpan<const SkScalar>(state.lineDash.data(), state.lineDash.size()),
                state.lineDashOffset));
        }

        applyShadow(paint);
        return paint;
    }

    void applyShadow(SkPaint& paint) const {
        if (state.shadowBlur > 0 || state.shadowOffsetX != 0 || state.shadowOffsetY != 0) {
            SkColor shadowSkColor = state.shadowColor;
            if (SkColorGetA(shadowSkColor) > 0) {
                auto filter = SkImageFilters::DropShadow(
                    state.shadowOffsetX, state.shadowOffsetY,
                    state.shadowBlur / 2.0f, state.shadowBlur / 2.0f,
                    shadowSkColor, nullptr);
                paint.setImageFilter(filter);
            }
        }
    }

    SkFont makeFont() const {
        SkFont font(state.typeface, state.fontSize);
        font.setSubpixel(true);
        font.setEdging(SkFont::Edging::kSubpixelAntiAlias);
        return font;
    }

    void parseFont(const char* fontStr) {
        // Simple font parsing: "size family" or "style size family"
        // e.g., "12px Arial", "bold 16px sans-serif", "italic bold 24px serif"
        state.font = fontStr;

        // Check for bold/italic keywords (case-insensitive)
        std::string fontLower = fontStr;
        std::transform(fontLower.begin(), fontLower.end(), fontLower.begin(), ::tolower);
        bool isBold = fontLower.find("bold") != std::string::npos;
        bool isItalicFont = fontLower.find("italic") != std::string::npos ||
                           fontLower.find("oblique") != std::string::npos;

        // Extract size
        const char* px = strstr(fontStr, "px");
        if (px) {
            const char* start = px - 1;
            while (start > fontStr && (isdigit(*(start - 1)) || *(start - 1) == '.')) {
                start--;
            }
            state.fontSize = static_cast<float>(atof(start));

            // Extract font family (everything after "px ")
            const char* familyStart = px + 2;  // Skip "px"
            while (*familyStart == ' ') familyStart++;  // Skip spaces
            if (*familyStart != '\0') {
                state.fontFamily = familyStart;
            } else {
                state.fontFamily = "sans-serif";
            }
        } else {
            state.fontFamily = "sans-serif";
        }

        // Fonts registered via Canvas2D::registerFont win over system fonts
        // (one face per family — style keywords don't select a variant).
        if (auto registered = findRegisteredTypeface(state.fontFamily)) {
            state.typeface = std::move(registered);
            return;
        }

        // Create typeface from font family using cached font manager
        auto fontMgr = getFontManager();
        // Determine font style based on parsed keywords
        SkFontStyle skFontStyle = SkFontStyle::Normal();
        if (isBold && isItalicFont) {
            skFontStyle = SkFontStyle::BoldItalic();
        } else if (isBold) {
            skFontStyle = SkFontStyle::Bold();
        } else if (isItalicFont) {
            skFontStyle = SkFontStyle::Italic();
        }

        state.typeface = fontMgr->matchFamilyStyle(state.fontFamily.c_str(), skFontStyle);
        if (!state.typeface) {
            // Fall back to default system font
            state.typeface = fontMgr->matchFamilyStyle(nullptr, skFontStyle);
        }
    }

#ifdef MGFX_HAS_SKPARAGRAPH
    // Helper: render text using SkParagraph for better emoji/complex text support
    void fillTextWithParagraph(const char* text, float x, float y, uint32_t color) {
        TextStyleSpan style;
        style.fontFamily = state.fontFamily;
        style.fontSize = state.fontSize;
        style.color = color;

        ParagraphBuilder builder;
        builder.pushStyle(style);
        builder.addText(text);
        auto para = builder.build();

        // Layout with a large width (single line)
        para->layout(100000.0f);

        // Adjust for alignment
        float dx = 0;
        float textWidth = para->longestLine();
        switch (state.textAlign) {
            case TextAlign::Left:
            case TextAlign::Start:
                dx = 0;
                break;
            case TextAlign::Right:
            case TextAlign::End:
                dx = -textWidth;
                break;
            case TextAlign::Center:
                dx = -textWidth / 2;
                break;
        }

        // y is where the chosen baseline goes: dy is how far below it the
        // alphabetic baseline is, which is `baseline` below the line's top
        float dy = 0;
        float baseline = para->alphabeticBaseline();
        switch (state.textBaseline) {
            case TextBaseline::Top:
                dy = baseline;
                break;
            case TextBaseline::Hanging:
                dy = baseline * 0.8f;
                break;
            case TextBaseline::Middle:
                dy = -para->height() / 2 + baseline;
                break;
            case TextBaseline::Alphabetic:
                dy = 0;
                break;
            case TextBaseline::Ideographic:
                dy = baseline - para->height();
                break;
            case TextBaseline::Bottom:
                dy = baseline - para->height();
                break;
        }

        para->paint(canvas, x + dx, y + dy - baseline);
    }
#endif
};

Canvas2D::Canvas2D(SkCanvas* canvas) : impl_(std::make_unique<Impl>()) {
    impl_->canvas = canvas;
    impl_->baseTransform = canvas ? canvas->getTotalMatrix() : SkMatrix::I();
    impl_->state.typeface = makeDefaultTypeface();
}

Canvas2D::~Canvas2D() = default;
Canvas2D::Canvas2D(Canvas2D&&) noexcept = default;
Canvas2D& Canvas2D::operator=(Canvas2D&&) noexcept = default;

int Canvas2D::width() const {
    if (!impl_->canvas) return 0;
    return impl_->canvas->imageInfo().width();
}

int Canvas2D::height() const {
    if (!impl_->canvas) return 0;
    return impl_->canvas->imageInfo().height();
}

// === State ===

void Canvas2D::save() {
    impl_->stateStack.push(impl_->state);
    impl_->canvas->save();
}

void Canvas2D::restore() {
    if (!impl_->stateStack.empty()) {
        impl_->state = impl_->stateStack.top();
        impl_->stateStack.pop();
    }
    impl_->canvas->restore();
}

void Canvas2D::reset() {
    impl_->state = Canvas2DState{};
    impl_->state.typeface = makeDefaultTypeface();
    while (!impl_->stateStack.empty()) {
        impl_->stateStack.pop();
    }
    impl_->currentPathBuilder.reset();
    impl_->markPathDirty();
    impl_->canvas->resetMatrix();
}

// === Transformations ===

void Canvas2D::scale(float x, float y) {
    impl_->canvas->scale(x, y);
}

void Canvas2D::rotate(float angle) {
    impl_->canvas->rotate(angle * 180.0f / static_cast<float>(M_PI));
}

void Canvas2D::translate(float x, float y) {
    impl_->canvas->translate(x, y);
}

void Canvas2D::transform(float a, float b, float c, float d, float e, float f) {
    SkMatrix m = SkMatrix::MakeAll(a, c, e, b, d, f, 0, 0, 1);
    impl_->canvas->concat(m);
}

void Canvas2D::setTransform(float a, float b, float c, float d, float e, float f) {
    // Apply the specified transform on top of the base transform
    // This preserves HiDPI scaling while allowing JS to set its own transform
    SkMatrix m = SkMatrix::MakeAll(a, c, e, b, d, f, 0, 0, 1);
    SkMatrix combined = SkMatrix::Concat(impl_->baseTransform, m);
    impl_->canvas->setMatrix(combined);
}

void Canvas2D::setTransform(const TransformMatrix& matrix) {
    setTransform(matrix.a, matrix.b, matrix.c, matrix.d, matrix.e, matrix.f);
}

TransformMatrix Canvas2D::getTransform() const {
    SkMatrix m = impl_->canvas->getTotalMatrix();
    return TransformMatrix{
        m.getScaleX(), m.getSkewY(),
        m.getSkewX(), m.getScaleY(),
        m.getTranslateX(), m.getTranslateY()
    };
}

void Canvas2D::resetTransform() {
    // Reset to the base transform, not identity (preserves HiDPI scaling)
    impl_->canvas->setMatrix(impl_->baseTransform);
}

// === Compositing ===

float Canvas2D::globalAlpha() const {
    return impl_->state.globalAlpha;
}

void Canvas2D::setGlobalAlpha(float alpha) {
    impl_->state.globalAlpha = std::clamp(alpha, 0.0f, 1.0f);
}

CompositeOperation Canvas2D::globalCompositeOperation() const {
    return impl_->state.compositeOp;
}

void Canvas2D::setGlobalCompositeOperation(CompositeOperation op) {
    impl_->state.compositeOp = op;
}

// === Image smoothing ===

bool Canvas2D::imageSmoothingEnabled() const {
    return impl_->state.imageSmoothingEnabled;
}

void Canvas2D::setImageSmoothingEnabled(bool enabled) {
    impl_->state.imageSmoothingEnabled = enabled;
}

ImageSmoothingQuality Canvas2D::imageSmoothingQuality() const {
    return impl_->state.imageSmoothingQuality;
}

void Canvas2D::setImageSmoothingQuality(ImageSmoothingQuality quality) {
    impl_->state.imageSmoothingQuality = quality;
}

// === Fill and stroke styles ===

void Canvas2D::setFillStyle(uint32_t color) {
    impl_->state.fillStyle = FillStyle(color);
}

void Canvas2D::setFillStyle(const char* cssColor) {
    impl_->state.fillStyle = FillStyle(cssColor);
}

void Canvas2D::setFillStyle(const CanvasGradient& gradient) {
    impl_->state.fillStyle = FillStyle(gradient);
}

void Canvas2D::setFillStyle(const CanvasPattern& pattern) {
    impl_->state.fillStyle = FillStyle(pattern);
}

void Canvas2D::setStrokeStyle(uint32_t color) {
    impl_->state.strokeStyle = FillStyle(color);
}

void Canvas2D::setStrokeStyle(const char* cssColor) {
    impl_->state.strokeStyle = FillStyle(cssColor);
}

void Canvas2D::setStrokeStyle(const CanvasGradient& gradient) {
    impl_->state.strokeStyle = FillStyle(gradient);
}

void Canvas2D::setStrokeStyle(const CanvasPattern& pattern) {
    impl_->state.strokeStyle = FillStyle(pattern);
}

// === Shadows ===

float Canvas2D::shadowBlur() const {
    return impl_->state.shadowBlur;
}

void Canvas2D::setShadowBlur(float blur) {
    impl_->state.shadowBlur = std::max(0.0f, blur);
}

uint32_t Canvas2D::shadowColor() const {
    return impl_->state.shadowColor;
}

void Canvas2D::setShadowColor(uint32_t color) {
    impl_->state.shadowColor = color;
}

void Canvas2D::setShadowColor(const char* cssColor) {
    impl_->state.shadowColor = parseCSSColor(cssColor);
}

float Canvas2D::shadowOffsetX() const {
    return impl_->state.shadowOffsetX;
}

void Canvas2D::setShadowOffsetX(float offset) {
    impl_->state.shadowOffsetX = offset;
}

float Canvas2D::shadowOffsetY() const {
    return impl_->state.shadowOffsetY;
}

void Canvas2D::setShadowOffsetY(float offset) {
    impl_->state.shadowOffsetY = offset;
}

// === Line styles ===

float Canvas2D::lineWidth() const {
    return impl_->state.lineWidth;
}

void Canvas2D::setLineWidth(float width) {
    impl_->state.lineWidth = std::max(0.0f, width);
}

LineCap Canvas2D::lineCap() const {
    return impl_->state.lineCap;
}

void Canvas2D::setLineCap(LineCap cap) {
    impl_->state.lineCap = cap;
}

LineJoin Canvas2D::lineJoin() const {
    return impl_->state.lineJoin;
}

void Canvas2D::setLineJoin(LineJoin join) {
    impl_->state.lineJoin = join;
}

float Canvas2D::miterLimit() const {
    return impl_->state.miterLimit;
}

void Canvas2D::setMiterLimit(float limit) {
    impl_->state.miterLimit = std::max(0.0f, limit);
}

std::vector<float> Canvas2D::getLineDash() const {
    return impl_->state.lineDash;
}

void Canvas2D::setLineDash(const std::vector<float>& segments) {
    impl_->state.lineDash = segments;
    // Canvas spec: if odd number, duplicate to make even
    if (impl_->state.lineDash.size() % 2 == 1) {
        impl_->state.lineDash.insert(
            impl_->state.lineDash.end(),
            segments.begin(), segments.end());
    }
}

float Canvas2D::lineDashOffset() const {
    return impl_->state.lineDashOffset;
}

void Canvas2D::setLineDashOffset(float offset) {
    impl_->state.lineDashOffset = offset;
}

// === Text styles ===

std::string Canvas2D::font() const {
    return impl_->state.font;
}

void Canvas2D::setFont(const char* font) {
    impl_->parseFont(font);
}

bool Canvas2D::registerFont(const void* data, size_t length, const char* familyName) {
    if (!data || !length) {
        return false;
    }
    std::string key = normalizeFamilyName(familyName);
    if (key.empty()) {
        return false;
    }
    sk_sp<SkData> bytes = SkData::MakeWithCopy(data, length);
    sk_sp<SkTypeface> typeface = getFontManager()->makeFromData(std::move(bytes));
    if (!typeface) {
        return false;
    }
    std::lock_guard<std::mutex> lock(fontRegistryMutex());
    fontRegistry()[key] = std::move(typeface);
    return true;
}

TextAlign Canvas2D::textAlign() const {
    return impl_->state.textAlign;
}

void Canvas2D::setTextAlign(TextAlign align) {
    impl_->state.textAlign = align;
}

TextBaseline Canvas2D::textBaseline() const {
    return impl_->state.textBaseline;
}

void Canvas2D::setTextBaseline(TextBaseline baseline) {
    impl_->state.textBaseline = baseline;
}

// === Gradients and patterns ===

CanvasGradient Canvas2D::createLinearGradient(float x0, float y0, float x1, float y1) {
    return CanvasGradient(x0, y0, x1, y1);
}

CanvasGradient Canvas2D::createRadialGradient(float x0, float y0, float r0, float x1, float y1, float r1) {
    return CanvasGradient(x0, y0, r0, x1, y1, r1);
}

// Helper to ensure image is GPU-backed for Graphite rendering
static sk_sp<SkImage> ensureTextureImage(SkCanvas* canvas, SkImage* image) {
    if (!image) return nullptr;

    // Check if already a texture image
    if (image->isTextureBacked()) {
        return sk_ref_sp(image);
    }

    // Get the Graphite recorder from the canvas
    auto* recorder = canvas->recorder();
    if (!recorder) {
        // No recorder available, return original image (will work for CPU canvas)
        return sk_ref_sp(image);
    }

    // Convert to GPU texture
    return SkImages::TextureFromImage(recorder, image);
}

CanvasPattern Canvas2D::createPattern(SkImage* image, PatternRepeat repeat) {
    // Graphite draws nothing with a shader of an image that is not a texture
    // (a decoded file is not one), so the pattern is made from a texture
    return CanvasPattern(ensureTextureImage(impl_->canvas, image).get(), repeat);
}

// === Rectangles ===

void Canvas2D::clearRect(float x, float y, float w, float h) {
    SkPaint paint;
    paint.setBlendMode(SkBlendMode::kClear);
    impl_->canvas->drawRect(SkRect::MakeXYWH(x, y, w, h), paint);
}

void Canvas2D::fillRect(float x, float y, float w, float h) {
    impl_->canvas->drawRect(SkRect::MakeXYWH(x, y, w, h), impl_->makeFillPaint());
}

void Canvas2D::strokeRect(float x, float y, float w, float h) {
    impl_->canvas->drawRect(SkRect::MakeXYWH(x, y, w, h), impl_->makeStrokePaint());
}

// === Path operations ===

void Canvas2D::beginPath() {
    impl_->currentPathBuilder.reset();
    impl_->markPathDirty();
}

void Canvas2D::closePath() {
    impl_->currentPathBuilder.close();
    impl_->markPathDirty();
}

void Canvas2D::moveTo(float x, float y) {
    impl_->currentPathBuilder.moveTo(x, y);
    impl_->markPathDirty();
}

void Canvas2D::lineTo(float x, float y) {
    impl_->currentPathBuilder.lineTo(x, y);
    impl_->markPathDirty();
}

void Canvas2D::bezierCurveTo(float cp1x, float cp1y, float cp2x, float cp2y, float x, float y) {
    impl_->currentPathBuilder.cubicTo(cp1x, cp1y, cp2x, cp2y, x, y);
    impl_->markPathDirty();
}

void Canvas2D::quadraticCurveTo(float cpx, float cpy, float x, float y) {
    impl_->currentPathBuilder.quadTo(cpx, cpy, x, y);
    impl_->markPathDirty();
}

void Canvas2D::arc(float x, float y, float radius, float startAngle, float endAngle, bool counterclockwise) {
    float sweepAngle = endAngle - startAngle;
    if (counterclockwise) {
        if (sweepAngle > 0) sweepAngle -= 2.0f * static_cast<float>(M_PI);
    } else {
        if (sweepAngle < 0) sweepAngle += 2.0f * static_cast<float>(M_PI);
    }

    float startDeg = startAngle * 180.0f / static_cast<float>(M_PI);
    float sweepDeg = sweepAngle * 180.0f / static_cast<float>(M_PI);

    SkRect oval = SkRect::MakeLTRB(x - radius, y - radius, x + radius, y + radius);

    // Move to start point of arc
    float sx = x + radius * std::cos(startAngle);
    float sy = y + radius * std::sin(startAngle);

    SkPath& currentPath = impl_->getCurrentPath();
    if (currentPath.isEmpty()) {
        impl_->currentPathBuilder.moveTo(sx, sy);
    } else {
        // Line to start of arc if path already has content
        impl_->currentPathBuilder.lineTo(sx, sy);
    }

    // Check if this is a full circle (or nearly full)
    // Skia's arcTo doesn't handle 360 degree sweeps well, so split into two arcs
    float absSweep = std::abs(sweepDeg);
    if (absSweep >= 359.9f) {
        // Split into two 180-degree arcs for full circle
        float halfSweep = sweepDeg / 2.0f;
        impl_->currentPathBuilder.arcTo(oval, startDeg, halfSweep, false);
        impl_->currentPathBuilder.arcTo(oval, startDeg + halfSweep, halfSweep, false);
    } else {
        impl_->currentPathBuilder.arcTo(oval, startDeg, sweepDeg, false);
    }
    impl_->markPathDirty();
}

void Canvas2D::arcTo(float x1, float y1, float x2, float y2, float radius) {
    impl_->currentPathBuilder.arcTo(SkPoint::Make(x1, y1), SkPoint::Make(x2, y2), radius);
    impl_->markPathDirty();
}

void Canvas2D::ellipse(float x, float y, float radiusX, float radiusY, float rotation,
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

    impl_->currentPathBuilder.addPath(ellipsePath);
    impl_->markPathDirty();
}

void Canvas2D::rect(float x, float y, float w, float h) {
    impl_->currentPathBuilder.addRect(SkRect::MakeXYWH(x, y, w, h));
    impl_->markPathDirty();
}

void Canvas2D::roundRect(float x, float y, float w, float h, float radii) {
    impl_->currentPathBuilder.addRRect(SkRRect::MakeRectXY(
        SkRect::MakeXYWH(x, y, w, h), radii, radii));
    impl_->markPathDirty();
}

void Canvas2D::roundRect(float x, float y, float w, float h, float radii[4]) {
    SkVector corners[4] = {
        {radii[0], radii[0]},
        {radii[1], radii[1]},
        {radii[2], radii[2]},
        {radii[3], radii[3]}
    };
    SkRRect rrect;
    rrect.setRectRadii(SkRect::MakeXYWH(x, y, w, h), corners);
    impl_->currentPathBuilder.addRRect(rrect);
    impl_->markPathDirty();
}

// === Drawing paths ===

void Canvas2D::fill(FillRule rule) {
    SkPath path = impl_->getCurrentPath();
    path.setFillType(fillRuleToSkia(rule));
    impl_->canvas->drawPath(path, impl_->makeFillPaint());
}

void Canvas2D::fill(const Path2D& path, FillRule rule) {
    SkPath skPath = *path.skPath();
    skPath.setFillType(fillRuleToSkia(rule));
    impl_->canvas->drawPath(skPath, impl_->makeFillPaint());
}

void Canvas2D::stroke() {
    impl_->canvas->drawPath(impl_->getCurrentPath(), impl_->makeStrokePaint());
}

void Canvas2D::stroke(const Path2D& path) {
    impl_->canvas->drawPath(*path.skPath(), impl_->makeStrokePaint());
}

void Canvas2D::clip(FillRule rule) {
    SkPath path = impl_->getCurrentPath();
    path.setFillType(fillRuleToSkia(rule));
    impl_->canvas->clipPath(path, true);
}

void Canvas2D::clip(const Path2D& path, FillRule rule) {
    SkPath skPath = *path.skPath();
    skPath.setFillType(fillRuleToSkia(rule));
    impl_->canvas->clipPath(skPath, true);
}

// === Path queries ===

bool Canvas2D::isPointInPath(float x, float y, FillRule rule) const {
    SkPath path = impl_->getCurrentPath();
    path.setFillType(fillRuleToSkia(rule));
    return path.contains(x, y);
}

bool Canvas2D::isPointInPath(const Path2D& path, float x, float y, FillRule rule) const {
    SkPath skPath = *path.skPath();
    skPath.setFillType(fillRuleToSkia(rule));
    return skPath.contains(x, y);
}

bool Canvas2D::isPointInStroke(float x, float y) const {
    SkPaint paint = impl_->makeStrokePaint();
    SkPath strokedPath = skpathutils::FillPathWithPaint(impl_->getCurrentPath(), paint);
    return strokedPath.contains(x, y);
}

bool Canvas2D::isPointInStroke(const Path2D& path, float x, float y) const {
    SkPaint paint = impl_->makeStrokePaint();
    SkPath strokedPath = skpathutils::FillPathWithPaint(*path.skPath(), paint);
    return strokedPath.contains(x, y);
}

// === Text ===

void Canvas2D::fillText(const char* text, float x, float y) {
#ifdef MGFX_HAS_SKPARAGRAPH
    // Use SkParagraph for better emoji and complex text rendering
    // Extract fill color from current fill style
    uint32_t color = 0xFFFFFFFF;  // Default white
    SkPaint fillPaint = impl_->makeFillPaint();
    color = fillPaint.getColor();

    impl_->fillTextWithParagraph(text, x, y, color);
#else
    SkFont font = impl_->makeFont();
    SkPaint paint = impl_->makeFillPaint();

    // Adjust position based on text alignment
    SkRect bounds;
    font.measureText(text, strlen(text), SkTextEncoding::kUTF8, &bounds);

    float dx = 0;
    switch (impl_->state.textAlign) {
        case TextAlign::Left:
        case TextAlign::Start:
            dx = 0;
            break;
        case TextAlign::Right:
        case TextAlign::End:
            dx = -bounds.width();
            break;
        case TextAlign::Center:
            dx = -bounds.width() / 2;
            break;
    }

    // Adjust for baseline
    SkFontMetrics metrics;
    font.getMetrics(&metrics);

    float dy = 0;
    switch (impl_->state.textBaseline) {
        case TextBaseline::Top:
            dy = -metrics.fAscent;
            break;
        case TextBaseline::Hanging:
            dy = -metrics.fAscent * 0.8f;
            break;
        case TextBaseline::Middle:
            dy = (metrics.fDescent - metrics.fAscent) / 2 - metrics.fDescent;
            break;
        case TextBaseline::Alphabetic:
            dy = 0;
            break;
        case TextBaseline::Ideographic:
            dy = -metrics.fDescent;
            break;
        case TextBaseline::Bottom:
            dy = -metrics.fDescent;
            break;
    }

    impl_->canvas->drawString(text, x + dx, y + dy, font, paint);
#endif
}

void Canvas2D::fillText(const char* text, float x, float y, float maxWidth) {
    SkFont font = impl_->makeFont();
    SkRect bounds;
    font.measureText(text, strlen(text), SkTextEncoding::kUTF8, &bounds);

    if (bounds.width() > maxWidth && maxWidth > 0) {
        float scale = maxWidth / bounds.width();
        impl_->canvas->save();
        impl_->canvas->scale(scale, 1.0f);
        fillText(text, x / scale, y);
        impl_->canvas->restore();
    } else {
        fillText(text, x, y);
    }
}

void Canvas2D::strokeText(const char* text, float x, float y) {
    SkFont font = impl_->makeFont();
    SkPaint paint = impl_->makeStrokePaint();

    SkRect bounds;
    font.measureText(text, strlen(text), SkTextEncoding::kUTF8, &bounds);

    float dx = 0;
    switch (impl_->state.textAlign) {
        case TextAlign::Left:
        case TextAlign::Start:
            dx = 0;
            break;
        case TextAlign::Right:
        case TextAlign::End:
            dx = -bounds.width();
            break;
        case TextAlign::Center:
            dx = -bounds.width() / 2;
            break;
    }

    SkFontMetrics metrics;
    font.getMetrics(&metrics);

    float dy = 0;
    switch (impl_->state.textBaseline) {
        case TextBaseline::Top:
            dy = -metrics.fAscent;
            break;
        case TextBaseline::Hanging:
            dy = -metrics.fAscent * 0.8f;
            break;
        case TextBaseline::Middle:
            dy = (metrics.fDescent - metrics.fAscent) / 2 - metrics.fDescent;
            break;
        case TextBaseline::Alphabetic:
            dy = 0;
            break;
        case TextBaseline::Ideographic:
            dy = -metrics.fDescent;
            break;
        case TextBaseline::Bottom:
            dy = -metrics.fDescent;
            break;
    }

    impl_->canvas->drawString(text, x + dx, y + dy, font, paint);
}

void Canvas2D::strokeText(const char* text, float x, float y, float maxWidth) {
    SkFont font = impl_->makeFont();
    SkRect bounds;
    font.measureText(text, strlen(text), SkTextEncoding::kUTF8, &bounds);

    if (bounds.width() > maxWidth && maxWidth > 0) {
        float scale = maxWidth / bounds.width();
        impl_->canvas->save();
        impl_->canvas->scale(scale, 1.0f);
        strokeText(text, x / scale, y);
        impl_->canvas->restore();
    } else {
        strokeText(text, x, y);
    }
}

TextMetrics Canvas2D::measureText(const char* text) const {
    SkFont font = impl_->makeFont();
    SkRect bounds;
    float width = font.measureText(text, strlen(text), SkTextEncoding::kUTF8, &bounds);

    SkFontMetrics metrics;
    font.getMetrics(&metrics);

    TextMetrics result;
    result.width = width;
    result.actualBoundingBoxLeft = -bounds.left();
    result.actualBoundingBoxRight = bounds.right();
    result.actualBoundingBoxAscent = -bounds.top();
    result.actualBoundingBoxDescent = bounds.bottom();
    result.fontBoundingBoxAscent = -metrics.fAscent;
    result.fontBoundingBoxDescent = metrics.fDescent;
    result.emHeightAscent = -metrics.fAscent;
    result.emHeightDescent = metrics.fDescent;
    result.hangingBaseline = -metrics.fAscent * 0.8f;
    result.alphabeticBaseline = 0;
    result.ideographicBaseline = metrics.fDescent;

    return result;
}

// === Images ===

void Canvas2D::drawImage(SkImage* image, float dx, float dy) {
    if (!image) return;

    sk_sp<SkImage> gpuImage = ensureTextureImage(impl_->canvas, image);
    if (!gpuImage) return;

    SkSamplingOptions sampling = getSamplingOptions(
        impl_->state.imageSmoothingQuality,
        impl_->state.imageSmoothingEnabled);

    SkPaint paint;
    paint.setAlphaf(impl_->state.globalAlpha);
    paint.setBlendMode(compositeOpToBlendMode(impl_->state.compositeOp));

    impl_->canvas->drawImage(gpuImage.get(), dx, dy, sampling, &paint);
}

void Canvas2D::drawImage(SkImage* image, float dx, float dy, float dWidth, float dHeight) {
    if (!image) return;

    sk_sp<SkImage> gpuImage = ensureTextureImage(impl_->canvas, image);
    if (!gpuImage) return;

    SkSamplingOptions sampling = getSamplingOptions(
        impl_->state.imageSmoothingQuality,
        impl_->state.imageSmoothingEnabled);

    SkPaint paint;
    paint.setAlphaf(impl_->state.globalAlpha);
    paint.setBlendMode(compositeOpToBlendMode(impl_->state.compositeOp));

    SkRect dst = SkRect::MakeXYWH(dx, dy, dWidth, dHeight);
    impl_->canvas->drawImageRect(gpuImage.get(), dst, sampling, &paint);
}

void Canvas2D::drawImage(SkImage* image, float sx, float sy, float sWidth, float sHeight,
                         float dx, float dy, float dWidth, float dHeight) {
    if (!image) return;

    sk_sp<SkImage> gpuImage = ensureTextureImage(impl_->canvas, image);
    if (!gpuImage) return;

    SkSamplingOptions sampling = getSamplingOptions(
        impl_->state.imageSmoothingQuality,
        impl_->state.imageSmoothingEnabled);

    SkPaint paint;
    paint.setAlphaf(impl_->state.globalAlpha);
    paint.setBlendMode(compositeOpToBlendMode(impl_->state.compositeOp));

    SkRect src = SkRect::MakeXYWH(sx, sy, sWidth, sHeight);
    SkRect dst = SkRect::MakeXYWH(dx, dy, dWidth, dHeight);
    impl_->canvas->drawImageRect(gpuImage.get(), src, dst, sampling, &paint, SkCanvas::kFast_SrcRectConstraint);
}

// === Resource-aware image drawing ===

void Canvas2D::drawImage(ResourceManager& resources, std::string_view path, float dx, float dy) {
    auto image = resources.loadImage(path);
    if (image) {
        drawImage(image.get(), dx, dy);
    }
}

void Canvas2D::drawImage(ResourceManager& resources, std::string_view path,
                         float dx, float dy, float dWidth, float dHeight) {
    auto image = resources.loadImage(path);
    if (image) {
        drawImage(image.get(), dx, dy, dWidth, dHeight);
    }
}

void Canvas2D::drawImage(const ScaledImage& image, float dx, float dy) {
    if (image) {
        // Draw at logical size (image dimensions / scale)
        float w = static_cast<float>(image.width());
        float h = static_cast<float>(image.height());
        drawImage(image.get(), dx, dy, w, h);
    }
}

void Canvas2D::drawImage(const ScaledImage& image, float dx, float dy, float dWidth, float dHeight) {
    if (image) {
        drawImage(image.get(), dx, dy, dWidth, dHeight);
    }
}

#ifdef MGFX_HAS_SVG
// === SVG drawing ===

void Canvas2D::drawSVG(const SVGDocument& svg, float dx, float dy) {
    if (!svg) return;

    impl_->canvas->save();
    impl_->canvas->translate(dx, dy);
    svg.render(impl_->canvas);
    impl_->canvas->restore();
}

void Canvas2D::drawSVG(SVGDocument& svg, float dx, float dy, float dWidth, float dHeight) {
    if (!svg) return;

    // For SVGs with percentage dimensions (width="100%" height="100%"),
    // we need to set the container size to the target size before rendering
    svg.setContainerSize(dWidth, dHeight);

    // Calculate scale to fit SVG into destination rect
    float intrinsicW = svg.intrinsicWidth();
    float intrinsicH = svg.intrinsicHeight();
    float scaleX = (intrinsicW > 0) ? dWidth / intrinsicW : 1.0f;
    float scaleY = (intrinsicH > 0) ? dHeight / intrinsicH : 1.0f;

    impl_->canvas->save();
    impl_->canvas->translate(dx, dy);
    impl_->canvas->scale(scaleX, scaleY);
    svg.render(impl_->canvas);
    impl_->canvas->restore();
}

void Canvas2D::drawSVG(ResourceManager& resources, std::string_view path, float dx, float dy) {
    SVGDocument svg = resources.loadSVG(path);
    drawSVG(svg, dx, dy);
}

void Canvas2D::drawSVG(ResourceManager& resources, std::string_view path,
                       float dx, float dy, float dWidth, float dHeight) {
    SVGDocument svg = resources.loadSVG(path);
    drawSVG(svg, dx, dy, dWidth, dHeight);
}
#endif

// === Pixel manipulation ===

ImageData Canvas2D::createImageData(int width, int height) const {
    return ImageData(width, height);
}

ImageData Canvas2D::getImageData(int sx, int sy, int sw, int sh) const {
    ImageData imageData(sw, sh);

    SkImageInfo info = SkImageInfo::Make(sw, sh, kRGBA_8888_SkColorType, kUnpremul_SkAlphaType);
    impl_->canvas->readPixels(info, imageData.data(), sw * 4, sx, sy);

    return imageData;
}

void Canvas2D::putImageData(const ImageData& imageData, int dx, int dy) {
    SkImageInfo info = SkImageInfo::Make(
        imageData.width(), imageData.height(),
        kRGBA_8888_SkColorType, kUnpremul_SkAlphaType);

    impl_->canvas->writePixels(info, imageData.data(), imageData.width() * 4, dx, dy);
}

void Canvas2D::putImageData(const ImageData& imageData, int dx, int dy,
                            int dirtyX, int dirtyY, int dirtyWidth, int dirtyHeight) {
    // Clamp dirty rect to image bounds
    dirtyX = std::max(0, dirtyX);
    dirtyY = std::max(0, dirtyY);
    dirtyWidth = std::min(dirtyWidth, imageData.width() - dirtyX);
    dirtyHeight = std::min(dirtyHeight, imageData.height() - dirtyY);

    if (dirtyWidth <= 0 || dirtyHeight <= 0) return;

    size_t rowBytes = static_cast<size_t>(imageData.width()) * 4;
    const uint8_t* pixels = imageData.data() + dirtyY * rowBytes + dirtyX * 4;

    SkImageInfo dirtyInfo = SkImageInfo::Make(
        dirtyWidth, dirtyHeight,
        kRGBA_8888_SkColorType, kUnpremul_SkAlphaType);

    impl_->canvas->writePixels(dirtyInfo, pixels, rowBytes, dx + dirtyX, dy + dirtyY);
}

// === Direct access ===

SkCanvas* Canvas2D::skCanvas() const {
    return impl_->canvas;
}

} // namespace mgfx
