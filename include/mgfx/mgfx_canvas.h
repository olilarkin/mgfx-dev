#pragma once

/**
 * @defgroup Graphics Graphics and Rendering
 * @brief 2D graphics with Canvas2D API and runtime shaders
 *
 * The Graphics module provides HTML5 Canvas-like 2D rendering capabilities
 * including paths, gradients, text, images, and compositing operations.
 * Also includes runtime shader support via SkSL.
 *
 * @see mgfx::Canvas2D
 * @see mgfx::Path2D
 * @see mgfx::CanvasGradient
 * @see mgfx::RuntimeShader
 */

#include "mgfx_types.h"  // for MGFX_API

#include <cstdint>
#include <functional>
#include <memory>
#include <span>
#include <string>
#include <vector>

class SkCanvas;
class SkPaint;
class SkPath;
class SkImage;
class SkShader;

namespace mgfx {

// Forward declarations
class Canvas2D;
class CanvasGradient;
class CanvasPattern;
class Path2D;
class ImageData;
class ResourceManager;
class ScaledImage;
#ifdef MGFX_HAS_SVG
class SVGDocument;
#endif

// Text metrics returned by measureText()
struct TextMetrics {
    float width = 0.0f;
    float actualBoundingBoxLeft = 0.0f;
    float actualBoundingBoxRight = 0.0f;
    float actualBoundingBoxAscent = 0.0f;
    float actualBoundingBoxDescent = 0.0f;
    float fontBoundingBoxAscent = 0.0f;
    float fontBoundingBoxDescent = 0.0f;
    float emHeightAscent = 0.0f;
    float emHeightDescent = 0.0f;
    float hangingBaseline = 0.0f;
    float alphabeticBaseline = 0.0f;
    float ideographicBaseline = 0.0f;
};

// Transformation matrix (DOMMatrix-like)
struct TransformMatrix {
    float a = 1.0f;  // m11 - horizontal scaling
    float b = 0.0f;  // m12 - vertical skewing
    float c = 0.0f;  // m21 - horizontal skewing
    float d = 1.0f;  // m22 - vertical scaling
    float e = 0.0f;  // m41 - horizontal translation (dx)
    float f = 0.0f;  // m42 - vertical translation (dy)

    constexpr TransformMatrix() = default;
    constexpr TransformMatrix(float a, float b, float c, float d, float e, float f)
        : a(a), b(b), c(c), d(d), e(e), f(f) {}
};

// Line cap styles
enum class LineCap {
    Butt,
    Round,
    Square
};

// Line join styles
enum class LineJoin {
    Miter,
    Round,
    Bevel
};

// Text alignment
enum class TextAlign {
    Left,
    Right,
    Center,
    Start,
    End
};

// Text baseline
enum class TextBaseline {
    Top,
    Hanging,
    Middle,
    Alphabetic,
    Ideographic,
    Bottom
};

// Compositing operations (globalCompositeOperation)
enum class CompositeOperation {
    SourceOver,       // Default
    SourceIn,
    SourceOut,
    SourceAtop,
    DestinationOver,
    DestinationIn,
    DestinationOut,
    DestinationAtop,
    Lighter,
    Copy,
    Xor,
    Multiply,
    Screen,
    Overlay,
    Darken,
    Lighten,
    ColorDodge,
    ColorBurn,
    HardLight,
    SoftLight,
    Difference,
    Exclusion,
    Hue,
    Saturation,
    Color,
    Luminosity
};

// Fill rule for paths
enum class FillRule {
    NonZero,
    EvenOdd
};

// Image smoothing quality
enum class ImageSmoothingQuality {
    Low,
    Medium,
    High
};

// Pattern repetition
enum class PatternRepeat {
    Repeat,
    RepeatX,
    RepeatY,
    NoRepeat
};

// Fill/stroke style variant
class MGFX_API FillStyle {
public:
    FillStyle();
    FillStyle(uint32_t color);  // ARGB color
    FillStyle(const char* cssColor);
    FillStyle(const CanvasGradient& gradient);
    FillStyle(const CanvasPattern& pattern);
    ~FillStyle();

    FillStyle(const FillStyle& other);
    FillStyle& operator=(const FillStyle& other);
    FillStyle(FillStyle&& other) noexcept;
    FillStyle& operator=(FillStyle&& other) noexcept;

    void applyTo(SkPaint& paint) const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

// Gradient (linear or radial)
class MGFX_API CanvasGradient {
public:
    ~CanvasGradient();

    // Non-copyable, movable
    CanvasGradient(const CanvasGradient&) = delete;
    CanvasGradient& operator=(const CanvasGradient&) = delete;
    CanvasGradient(CanvasGradient&&) noexcept;
    CanvasGradient& operator=(CanvasGradient&&) noexcept;

    // Add a color stop
    void addColorStop(float offset, uint32_t color);
    void addColorStop(float offset, const char* cssColor);

    // Get Skia shader
    SkShader* shader() const;

private:
    friend class Canvas2D;
    CanvasGradient(float x0, float y0, float x1, float y1);           // Linear
    CanvasGradient(float x0, float y0, float r0, float x1, float y1, float r1);  // Radial

    void rebuildShader();

    struct Impl;
    std::unique_ptr<Impl> impl_;
};

// Pattern (repeated image)
class MGFX_API CanvasPattern {
public:
    ~CanvasPattern();

    // Non-copyable, movable
    CanvasPattern(const CanvasPattern&) = delete;
    CanvasPattern& operator=(const CanvasPattern&) = delete;
    CanvasPattern(CanvasPattern&&) noexcept;
    CanvasPattern& operator=(CanvasPattern&&) noexcept;

    // Set pattern transformation
    void setTransform(const TransformMatrix& matrix);

    // Get Skia shader
    SkShader* shader() const;

private:
    friend class Canvas2D;
    CanvasPattern(SkImage* image, PatternRepeat repeat);

    void rebuildShader();

    struct Impl;
    std::unique_ptr<Impl> impl_;
};

// Path fill rule for boolean operations
enum class PathFillType {
    Winding,   // Non-zero winding rule (default)
    EvenOdd,   // Even-odd rule
    InverseWinding,
    InverseEvenOdd
};

// Path operation types for boolean operations
enum class PathOp {
    Difference,        // Subtract path2 from path1
    Intersect,         // Intersection of path1 and path2
    Union,             // Union of path1 and path2
    XOR,               // Exclusive or of path1 and path2
    ReverseDifference  // Subtract path1 from path2
};

// Bounding box structure
struct PathBounds {
    float left = 0;
    float top = 0;
    float right = 0;
    float bottom = 0;

    float width() const { return right - left; }
    float height() const { return bottom - top; }
};

// 2D path (Path2D equivalent)
class MGFX_API Path2D {
public:
    Path2D();
    Path2D(const Path2D& other);
    Path2D(const char* svgPath);  // SVG path data string
    ~Path2D();

    Path2D& operator=(const Path2D& other);
    Path2D(Path2D&&) noexcept;
    Path2D& operator=(Path2D&&) noexcept;

    // === Basic path operations ===
    void closePath();
    void moveTo(float x, float y);
    void lineTo(float x, float y);
    void bezierCurveTo(float cp1x, float cp1y, float cp2x, float cp2y, float x, float y);
    void quadraticCurveTo(float cpx, float cpy, float x, float y);
    void arc(float x, float y, float radius, float startAngle, float endAngle, bool counterclockwise = false);
    void arcTo(float x1, float y1, float x2, float y2, float radius);
    void ellipse(float x, float y, float radiusX, float radiusY, float rotation,
                 float startAngle, float endAngle, bool counterclockwise = false);
    void rect(float x, float y, float width, float height);
    void roundRect(float x, float y, float width, float height, float radii);
    void roundRect(float x, float y, float width, float height, float radii[4]);

    // === Conic curves (weighted quadratic - precise circles/ellipses) ===
    // Weight of 1.0 is equivalent to quadraticCurveTo
    // Weight < 1.0 creates elliptical curves, weight > 1.0 creates hyperbolic curves
    void conicTo(float cpx, float cpy, float x, float y, float weight);

    // === Relative path commands (relative to current point) ===
    void rMoveTo(float dx, float dy);
    void rLineTo(float dx, float dy);
    void rQuadraticCurveTo(float dcpx, float dcpy, float dx, float dy);
    void rBezierCurveTo(float dcp1x, float dcp1y, float dcp2x, float dcp2y, float dx, float dy);
    void rConicTo(float dcpx, float dcpy, float dx, float dy, float weight);

    // === Add primitives directly ===
    void addCircle(float cx, float cy, float radius);
    void addOval(float x, float y, float width, float height);
    void addArc(float x, float y, float width, float height, float startAngle, float sweepAngle);
    void addPolygon(std::span<const float> points, bool close);

    // === Add another path ===
    void addPath(const Path2D& path);
    void addPath(const Path2D& path, const TransformMatrix& transform);

    // === Path queries ===
    bool isEmpty() const;
    PathBounds getBounds() const;
    PathBounds getTightBounds() const;  // More accurate but slower
    bool getLastPoint(float& x, float& y) const;
    int countPoints() const;
    int countVerbs() const;
    bool contains(float x, float y) const;  // Point-in-path test

    // === Fill type ===
    PathFillType getFillType() const;
    void setFillType(PathFillType fillType);

    // === Path modifications ===
    void reset();  // Clear path
    void transform(const TransformMatrix& matrix);
    void offset(float dx, float dy);
    void reverse();

    // === Boolean operations ===
    bool op(const Path2D& other, PathOp operation);
    static Path2D unite(const Path2D& path1, const Path2D& path2);
    static Path2D intersect(const Path2D& path1, const Path2D& path2);
    static Path2D subtract(const Path2D& path1, const Path2D& path2);
    static Path2D exclude(const Path2D& path1, const Path2D& path2);  // XOR

    // === Path simplification ===
    bool simplify();  // Remove overlapping contours

    // === Stroke to fill conversion ===
    Path2D strokeToFill(float strokeWidth, LineCap cap = LineCap::Butt,
                        LineJoin join = LineJoin::Miter, float miterLimit = 4.0f) const;

    // === Export ===
    std::string toSVGString() const;

    // === Raw data access ===
    // Get all points in the path
    std::vector<std::pair<float, float>> getPoints() const;

    // Get underlying Skia path
    SkPath* skPath() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

// Pixel data (ImageData equivalent)
class MGFX_API ImageData {
public:
    ImageData(int width, int height);
    ImageData(uint8_t* data, int width, int height);  // Does not take ownership
    ~ImageData();

    // Non-copyable, movable
    ImageData(const ImageData&) = delete;
    ImageData& operator=(const ImageData&) = delete;
    ImageData(ImageData&&) noexcept;
    ImageData& operator=(ImageData&&) noexcept;

    int width() const;
    int height() const;
    uint8_t* data();
    const uint8_t* data() const;
    size_t byteLength() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

// HTML5 Canvas 2D rendering context
class MGFX_API Canvas2D {
public:
    // Create from an SkCanvas (typically from mgfx's Skia render callback)
    explicit Canvas2D(SkCanvas* canvas);
    ~Canvas2D();

    // Non-copyable, movable
    Canvas2D(const Canvas2D&) = delete;
    Canvas2D& operator=(const Canvas2D&) = delete;
    Canvas2D(Canvas2D&&) noexcept;
    Canvas2D& operator=(Canvas2D&&) noexcept;

    // Get dimensions
    int width() const;
    int height() const;

    // === State ===
    void save();
    void restore();
    void reset();

    // === Transformations ===
    void scale(float x, float y);
    void rotate(float angle);  // Radians
    void translate(float x, float y);
    void transform(float a, float b, float c, float d, float e, float f);
    void setTransform(float a, float b, float c, float d, float e, float f);
    void setTransform(const TransformMatrix& matrix);
    TransformMatrix getTransform() const;
    void resetTransform();

    // === Compositing ===
    float globalAlpha() const;
    void setGlobalAlpha(float alpha);

    CompositeOperation globalCompositeOperation() const;
    void setGlobalCompositeOperation(CompositeOperation op);

    // === Image smoothing ===
    bool imageSmoothingEnabled() const;
    void setImageSmoothingEnabled(bool enabled);

    ImageSmoothingQuality imageSmoothingQuality() const;
    void setImageSmoothingQuality(ImageSmoothingQuality quality);

    // === Fill and stroke styles ===
    void setFillStyle(uint32_t color);  // ARGB
    void setFillStyle(const char* cssColor);
    void setFillStyle(const CanvasGradient& gradient);
    void setFillStyle(const CanvasPattern& pattern);

    void setStrokeStyle(uint32_t color);  // ARGB
    void setStrokeStyle(const char* cssColor);
    void setStrokeStyle(const CanvasGradient& gradient);
    void setStrokeStyle(const CanvasPattern& pattern);

    // === Shadows ===
    float shadowBlur() const;
    void setShadowBlur(float blur);

    uint32_t shadowColor() const;
    void setShadowColor(uint32_t color);
    void setShadowColor(const char* cssColor);

    float shadowOffsetX() const;
    void setShadowOffsetX(float offset);

    float shadowOffsetY() const;
    void setShadowOffsetY(float offset);

    // === Line styles ===
    float lineWidth() const;
    void setLineWidth(float width);

    LineCap lineCap() const;
    void setLineCap(LineCap cap);

    LineJoin lineJoin() const;
    void setLineJoin(LineJoin join);

    float miterLimit() const;
    void setMiterLimit(float limit);

    std::vector<float> getLineDash() const;
    void setLineDash(const std::vector<float>& segments);

    float lineDashOffset() const;
    void setLineDashOffset(float offset);

    // === Text styles ===
    std::string font() const;
    void setFont(const char* font);

    /// Register an in-memory font (TTF/OTF bytes) under a family name, so
    /// setFont("17px MyFamily") resolves to it instead of a system font.
    /// The registry is process-global (all Canvas2D instances) and a family
    /// can be re-registered to replace its typeface. Bold/italic keywords in
    /// the font shorthand are ignored for registered families (one face per
    /// name — register "MyFamily Bold" separately if needed).
    /// @return false if the bytes could not be decoded as a font.
    static bool registerFont(const void* data, size_t length, const char* familyName);

    TextAlign textAlign() const;
    void setTextAlign(TextAlign align);

    TextBaseline textBaseline() const;
    void setTextBaseline(TextBaseline baseline);

    // === Gradients and patterns ===
    CanvasGradient createLinearGradient(float x0, float y0, float x1, float y1);
    CanvasGradient createRadialGradient(float x0, float y0, float r0, float x1, float y1, float r1);
    CanvasPattern createPattern(SkImage* image, PatternRepeat repeat = PatternRepeat::Repeat);

    // === Rectangles ===
    void clearRect(float x, float y, float width, float height);
    void fillRect(float x, float y, float width, float height);
    void strokeRect(float x, float y, float width, float height);

    // === Path operations (current path) ===
    void beginPath();
    void closePath();
    void moveTo(float x, float y);
    void lineTo(float x, float y);
    void bezierCurveTo(float cp1x, float cp1y, float cp2x, float cp2y, float x, float y);
    void quadraticCurveTo(float cpx, float cpy, float x, float y);
    void arc(float x, float y, float radius, float startAngle, float endAngle, bool counterclockwise = false);
    void arcTo(float x1, float y1, float x2, float y2, float radius);
    void ellipse(float x, float y, float radiusX, float radiusY, float rotation,
                 float startAngle, float endAngle, bool counterclockwise = false);
    void rect(float x, float y, float width, float height);
    void roundRect(float x, float y, float width, float height, float radii);
    void roundRect(float x, float y, float width, float height, float radii[4]);

    // === Drawing paths ===
    void fill(FillRule rule = FillRule::NonZero);
    void fill(const Path2D& path, FillRule rule = FillRule::NonZero);
    void stroke();
    void stroke(const Path2D& path);
    void clip(FillRule rule = FillRule::NonZero);
    void clip(const Path2D& path, FillRule rule = FillRule::NonZero);

    // === Path queries ===
    bool isPointInPath(float x, float y, FillRule rule = FillRule::NonZero) const;
    bool isPointInPath(const Path2D& path, float x, float y, FillRule rule = FillRule::NonZero) const;
    bool isPointInStroke(float x, float y) const;
    bool isPointInStroke(const Path2D& path, float x, float y) const;

    // === Text ===
    void fillText(const char* text, float x, float y);
    void fillText(const char* text, float x, float y, float maxWidth);
    void strokeText(const char* text, float x, float y);
    void strokeText(const char* text, float x, float y, float maxWidth);
    TextMetrics measureText(const char* text) const;

    // === Images ===
    void drawImage(SkImage* image, float dx, float dy);
    void drawImage(SkImage* image, float dx, float dy, float dWidth, float dHeight);
    void drawImage(SkImage* image, float sx, float sy, float sWidth, float sHeight,
                   float dx, float dy, float dWidth, float dHeight);

    // === Resource-aware image drawing ===
    // Convenience methods that load images via ResourceManager

    /// Draw image from resource path at position
    void drawImage(ResourceManager& resources, std::string_view path, float dx, float dy);

    /// Draw image from resource path at position with size
    void drawImage(ResourceManager& resources, std::string_view path,
                   float dx, float dy, float dWidth, float dHeight);

    /// Draw scaled image (HiDPI-aware) at position using logical dimensions
    void drawImage(const ScaledImage& image, float dx, float dy);

    /// Draw scaled image (HiDPI-aware) at position with size
    void drawImage(const ScaledImage& image, float dx, float dy, float dWidth, float dHeight);

#ifdef MGFX_HAS_SVG
    // === SVG drawing ===

    /// Draw SVG document at position (using intrinsic size)
    void drawSVG(const SVGDocument& svg, float dx, float dy);

    /// Draw SVG document at position with specific size
    void drawSVG(SVGDocument& svg, float dx, float dy, float dWidth, float dHeight);

    /// Draw SVG from resource path at position (using intrinsic size)
    void drawSVG(ResourceManager& resources, std::string_view path, float dx, float dy);

    /// Draw SVG from resource path at position with specific size
    void drawSVG(ResourceManager& resources, std::string_view path,
                 float dx, float dy, float dWidth, float dHeight);
#endif

    // === Pixel manipulation ===
    ImageData createImageData(int width, int height) const;
    ImageData getImageData(int sx, int sy, int sw, int sh) const;
    void putImageData(const ImageData& imageData, int dx, int dy);
    void putImageData(const ImageData& imageData, int dx, int dy,
                      int dirtyX, int dirtyY, int dirtyWidth, int dirtyHeight);

    // === Direct SkCanvas access (for advanced use) ===
    SkCanvas* skCanvas() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

// Utility: Parse CSS color string to ARGB
MGFX_API uint32_t parseCSSColor(const char* cssColor);

} // namespace mgfx
