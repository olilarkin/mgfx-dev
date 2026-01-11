#pragma once

/**
 * @defgroup Text Text Rendering
 * @brief Text rendering, paragraph layout, and text input
 *
 * The Text module provides rich text rendering capabilities using
 * Skia's SkParagraph library, including styled text, paragraph layout,
 * BiDi support, and text input widgets.
 *
 * @see mgfx::ParagraphBuilder
 * @see mgfx::TextStyle
 * @see mgfx::TextInput
 */

#ifdef MGFX_HAS_SKPARAGRAPH

#include "mgfx_types.h"

#include <memory>
#include <string>
#include <string_view>
#include <vector>
#include <cstdint>
#include <cstddef>

// Forward declarations - Skia types
class SkCanvas;
class SkTypeface;
template <typename T> class sk_sp;

namespace skia::textlayout {
class FontCollection;
class Paragraph;
class ParagraphBuilder;
}

namespace mgfx {

// Forward declarations
class Canvas2D;
class ResourceManager;

// Text direction
enum class TextDirection {
    LeftToRight,
    RightToLeft
};

// Text decoration flags (can be combined with |)
enum class TextDecoration : uint32_t {
    None        = 0,
    Underline   = 1,
    Overline    = 2,
    LineThrough = 4
};

inline TextDecoration operator|(TextDecoration a, TextDecoration b) {
    return static_cast<TextDecoration>(static_cast<uint32_t>(a) | static_cast<uint32_t>(b));
}

inline uint32_t operator&(TextDecoration a, TextDecoration b) {
    return static_cast<uint32_t>(a) & static_cast<uint32_t>(b);
}

// Paragraph text alignment
enum class ParagraphAlign {
    Left,
    Right,
    Center,
    Justify,
    Start,  // LTR: left, RTL: right
    End     // LTR: right, RTL: left
};

// Text style for styled text spans
struct MGFX_API TextStyleSpan {
    std::string fontFamily = "sans-serif";
    float fontSize = 14.0f;
    uint32_t color = 0xFFFFFFFF;          // ARGB
    bool bold = false;
    bool italic = false;
    TextDecoration decoration = TextDecoration::None;
    uint32_t decorationColor = 0xFFFFFFFF; // ARGB
    float letterSpacing = 0.0f;
    float wordSpacing = 0.0f;
    uint32_t backgroundColor = 0x00000000; // ARGB (0 = transparent)
};

// Paragraph style (paragraph-level settings)
struct MGFX_API ParagraphStyleConfig {
    ParagraphAlign textAlign = ParagraphAlign::Left;
    TextDirection textDirection = TextDirection::LeftToRight;
    size_t maxLines = SIZE_MAX;  // SIZE_MAX = unlimited
    std::string ellipsis;        // Empty = no ellipsis
    float lineHeightMultiplier = 1.0f;
};

// Line metrics info
struct MGFX_API ParagraphLineMetrics {
    float ascent;
    float descent;
    float height;
    float width;
    float left;
    size_t startIndex;
    size_t endIndex;
};

// Built paragraph ready for layout and painting
class MGFX_API Paragraph {
public:
    ~Paragraph();

    // Non-copyable, movable
    Paragraph(const Paragraph&) = delete;
    Paragraph& operator=(const Paragraph&) = delete;
    Paragraph(Paragraph&&) noexcept;
    Paragraph& operator=(Paragraph&&) noexcept;

    // Layout the paragraph for a given width
    void layout(float width);

    // Paint to SkCanvas at position
    void paint(SkCanvas* canvas, float x, float y);

    // Paint to Canvas2D at position
    void paint(Canvas2D& ctx, float x, float y);

    // Metrics (valid after layout())
    float height() const;
    float width() const;
    float minIntrinsicWidth() const;
    float maxIntrinsicWidth() const;
    float longestLine() const;
    float alphabeticBaseline() const;

    // Line info
    size_t lineCount() const;
    std::vector<ParagraphLineMetrics> getLineMetrics() const;

    // Hit testing - returns character index at coordinate
    size_t getGlyphPositionAtCoordinate(float x, float y) const;

    // Get bounding rectangles for a character range
    // Returns vector of {x, y, width, height} for each line segment
    struct TextRect {
        float x, y, width, height;
    };
    std::vector<TextRect> getRectsForRange(size_t start, size_t end) const;

private:
    friend class ParagraphBuilder;
    explicit Paragraph(std::unique_ptr<skia::textlayout::Paragraph> paragraph);

    struct Impl;
    std::unique_ptr<Impl> impl_;
};

// Builder for creating styled paragraphs
class MGFX_API ParagraphBuilder {
public:
    // Create with optional paragraph style
    explicit ParagraphBuilder(const ParagraphStyleConfig& style = {});
    ~ParagraphBuilder();

    // Non-copyable, movable
    ParagraphBuilder(const ParagraphBuilder&) = delete;
    ParagraphBuilder& operator=(const ParagraphBuilder&) = delete;
    ParagraphBuilder(ParagraphBuilder&&) noexcept;
    ParagraphBuilder& operator=(ParagraphBuilder&&) noexcept;

    // Style stack operations
    void pushStyle(const TextStyleSpan& style);
    void pop();

    // Add text (UTF-8)
    void addText(const char* text);
    void addText(const std::string& text);
    void addText(std::string_view text);

    // Build the paragraph (can be called multiple times)
    std::unique_ptr<Paragraph> build();

    // Reset builder for reuse
    void reset();

    // === Font Registration (static, shared across all builders) ===

    /// Register a custom typeface with a family name
    static void registerFont(sk_sp<SkTypeface> typeface, const std::string& familyName);

    /// Convenience: load and register a font from ResourceManager
    /// Returns true if successful
    static bool registerFont(ResourceManager& resources,
                             std::string_view path,
                             const std::string& familyName);

    /// Get the shared font collection (for advanced use)
    static sk_sp<skia::textlayout::FontCollection> fontCollection();

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace mgfx

#endif // MGFX_HAS_SKPARAGRAPH
