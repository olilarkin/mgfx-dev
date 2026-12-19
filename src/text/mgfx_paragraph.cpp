#ifdef MGFX_HAS_SKPARAGRAPH

#include "mgfx_paragraph.h"
#include "mgfx_canvas.h"
#include "mgfx_fonts.h"
#include "mgfx_resources.h"

// SkParagraph headers
#include "modules/skparagraph/include/FontCollection.h"
#include "modules/skparagraph/include/Paragraph.h"
#include "modules/skparagraph/include/ParagraphBuilder.h"
#include "modules/skparagraph/include/ParagraphStyle.h"
#include "modules/skparagraph/include/TextStyle.h"
#include "modules/skparagraph/include/TypefaceFontProvider.h"

// SkUnicode: ICU, or libgrapheme where the Skia build uses it (web)
#include "modules/skunicode/include/SkUnicode.h"
#if defined(SK_UNICODE_LIBGRAPHEME_IMPLEMENTATION)
#include "modules/skunicode/include/SkUnicode_libgrapheme.h"
#else
#include "modules/skunicode/include/SkUnicode_icu.h"
#endif

// Core Skia headers
#include "include/core/SkCanvas.h"
#include "include/core/SkFontMgr.h"
#include "include/core/SkFontStyle.h"
#include "include/core/SkTypeface.h"

// Platform-specific font manager
#if defined(__EMSCRIPTEN__)
// Emscripten: Use empty font manager, fonts loaded via ResourceManager
#include "include/ports/SkFontMgr_empty.h"
#elif defined(__APPLE__)
#include "include/ports/SkFontMgr_mac_ct.h"
#elif defined(_WIN32)
#include "include/ports/SkTypeface_win.h"
#elif defined(__linux__)
// Linux: Use empty font manager to avoid Fontconfig ABI compatibility issues
#endif
#include "include/ports/SkFontMgr_empty.h"  // Fallback

#include <mutex>

namespace mgfx {

namespace {

// Global font manager (singleton, thread-safe)
class FontManager {
public:
    static FontManager& instance() {
        static FontManager mgr;
        return mgr;
    }

    sk_sp<skia::textlayout::FontCollection> collection() {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!collection_) {
            initCollection();
        }
        return collection_;
    }

    void registerTypeface(sk_sp<SkTypeface> typeface, const std::string& familyName) {
        std::lock_guard<std::mutex> lock(mutex_);

        if (!fontProvider_) {
            fontProvider_ = sk_make_sp<skia::textlayout::TypefaceFontProvider>();
        }
        fontProvider_->registerTypeface(std::move(typeface), SkString(familyName.c_str()));

        // Rebuild collection with new font if already initialized
        if (collection_) {
            collection_->setAssetFontManager(fontProvider_);
            collection_->clearCaches();
        }
    }

    sk_sp<SkUnicode> unicode() {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!unicode_) {
#if defined(SK_UNICODE_LIBGRAPHEME_IMPLEMENTATION)
            unicode_ = SkUnicodes::Libgrapheme::Make();
#else
            unicode_ = SkUnicodes::ICU::Make();
#endif
        }
        return unicode_;
    }

private:
    FontManager() = default;

    void initCollection() {
        collection_ = sk_make_sp<skia::textlayout::FontCollection>();

        // Default font manager (system fonts): share the process-wide one rather
        // than building a second (enumerating system fonts takes ~10ms)
        // Name its default family, which is used for families that don't exist,
        // including generic ones like "sans-serif". Otherwise Skia uses the first
        // custom font, so registering any font would restyle that text.
        sk_sp<SkFontMgr> systemFonts = getFontManager();
        SkString defaultFamily;
        if (auto typeface = systemFonts->legacyMakeTypeface(nullptr, SkFontStyle::Normal())) {
            typeface->getFamilyName(&defaultFamily);
        }
        if (defaultFamily.isEmpty()) {
            collection_->setDefaultFontManager(std::move(systemFonts));
        } else {
            collection_->setDefaultFontManager(std::move(systemFonts), defaultFamily.c_str());
        }

        // Set up asset font manager for custom fonts
        if (!fontProvider_) {
            fontProvider_ = sk_make_sp<skia::textlayout::TypefaceFontProvider>();
        }
        collection_->setAssetFontManager(fontProvider_);

        // Enable font fallback for emoji and missing glyphs
        collection_->enableFontFallback();
    }

    std::mutex mutex_;
    sk_sp<skia::textlayout::FontCollection> collection_;
    sk_sp<skia::textlayout::TypefaceFontProvider> fontProvider_;
    sk_sp<SkUnicode> unicode_;
};

// Convert our enums to Skia enums
skia::textlayout::TextAlign toSkiaAlign(ParagraphAlign align) {
    switch (align) {
        case ParagraphAlign::Left:    return skia::textlayout::TextAlign::kLeft;
        case ParagraphAlign::Right:   return skia::textlayout::TextAlign::kRight;
        case ParagraphAlign::Center:  return skia::textlayout::TextAlign::kCenter;
        case ParagraphAlign::Justify: return skia::textlayout::TextAlign::kJustify;
        case ParagraphAlign::Start:   return skia::textlayout::TextAlign::kStart;
        case ParagraphAlign::End:     return skia::textlayout::TextAlign::kEnd;
    }
    return skia::textlayout::TextAlign::kLeft;
}

skia::textlayout::TextDirection toSkiaDirection(TextDirection dir) {
    switch (dir) {
        case TextDirection::LeftToRight: return skia::textlayout::TextDirection::kLtr;
        case TextDirection::RightToLeft: return skia::textlayout::TextDirection::kRtl;
    }
    return skia::textlayout::TextDirection::kLtr;
}

skia::textlayout::TextDecoration toSkiaDecoration(TextDecoration dec) {
    int result = 0;
    if ((dec & TextDecoration::Underline) != 0) {
        result |= static_cast<int>(skia::textlayout::TextDecoration::kUnderline);
    }
    if ((dec & TextDecoration::Overline) != 0) {
        result |= static_cast<int>(skia::textlayout::TextDecoration::kOverline);
    }
    if ((dec & TextDecoration::LineThrough) != 0) {
        result |= static_cast<int>(skia::textlayout::TextDecoration::kLineThrough);
    }
    return static_cast<skia::textlayout::TextDecoration>(result);
}

skia::textlayout::TextStyle toSkiaTextStyle(const TextStyleSpan& span) {
    skia::textlayout::TextStyle style;

    // Font family
    std::vector<SkString> families;
    families.push_back(SkString(span.fontFamily.c_str()));
    style.setFontFamilies(std::move(families));

    // Font size
    style.setFontSize(span.fontSize);

    // Font style (bold/italic)
    SkFontStyle fontStyle(
        span.bold ? SkFontStyle::kBold_Weight : SkFontStyle::kNormal_Weight,
        SkFontStyle::kNormal_Width,
        span.italic ? SkFontStyle::kItalic_Slant : SkFontStyle::kUpright_Slant
    );
    style.setFontStyle(fontStyle);

    // Foreground color
    style.setColor(span.color);

    // Decoration
    if (span.decoration != TextDecoration::None) {
        style.setDecoration(toSkiaDecoration(span.decoration));
        style.setDecorationColor(span.decorationColor);
    }

    // Spacing
    style.setLetterSpacing(span.letterSpacing);
    style.setWordSpacing(span.wordSpacing);

    // Background (only if not fully transparent)
    if ((span.backgroundColor & 0xFF000000) != 0) {
        SkPaint bgPaint;
        bgPaint.setColor(span.backgroundColor);
        style.setBackgroundColor(bgPaint);
    }

    return style;
}

} // anonymous namespace

// ============================================================================
// Paragraph Implementation
// ============================================================================

struct Paragraph::Impl {
    std::unique_ptr<skia::textlayout::Paragraph> paragraph;
};

Paragraph::Paragraph(std::unique_ptr<skia::textlayout::Paragraph> paragraph)
    : impl_(std::make_unique<Impl>()) {
    impl_->paragraph = std::move(paragraph);
}

Paragraph::~Paragraph() = default;
Paragraph::Paragraph(Paragraph&&) noexcept = default;
Paragraph& Paragraph::operator=(Paragraph&&) noexcept = default;

void Paragraph::layout(float width) {
    impl_->paragraph->layout(width);
}

void Paragraph::paint(SkCanvas* canvas, float x, float y) {
    impl_->paragraph->paint(canvas, x, y);
}

void Paragraph::paint(Canvas2D& ctx, float x, float y) {
    paint(ctx.skCanvas(), x, y);
}

float Paragraph::height() const {
    return impl_->paragraph->getHeight();
}

float Paragraph::width() const {
    return impl_->paragraph->getMaxWidth();
}

float Paragraph::minIntrinsicWidth() const {
    return impl_->paragraph->getMinIntrinsicWidth();
}

float Paragraph::maxIntrinsicWidth() const {
    return impl_->paragraph->getMaxIntrinsicWidth();
}

float Paragraph::longestLine() const {
    return impl_->paragraph->getLongestLine();
}

float Paragraph::alphabeticBaseline() const {
    return impl_->paragraph->getAlphabeticBaseline();
}

size_t Paragraph::lineCount() const {
    return impl_->paragraph->lineNumber();
}

std::vector<ParagraphLineMetrics> Paragraph::getLineMetrics() const {
    std::vector<skia::textlayout::LineMetrics> skMetrics;
    impl_->paragraph->getLineMetrics(skMetrics);

    std::vector<ParagraphLineMetrics> result;
    result.reserve(skMetrics.size());

    for (const auto& m : skMetrics) {
        result.push_back({
            static_cast<float>(m.fAscent),
            static_cast<float>(m.fDescent),
            static_cast<float>(m.fHeight),
            static_cast<float>(m.fWidth),
            static_cast<float>(m.fLeft),
            m.fStartIndex,
            m.fEndIndex
        });
    }

    return result;
}

size_t Paragraph::getGlyphPositionAtCoordinate(float x, float y) const {
    auto pos = impl_->paragraph->getGlyphPositionAtCoordinate(x, y);
    return pos.position;
}

std::vector<Paragraph::TextRect> Paragraph::getRectsForRange(size_t start, size_t end) const {
    std::vector<TextRect> result;
    auto boxes = impl_->paragraph->getRectsForRange(
        start, end,
        skia::textlayout::RectHeightStyle::kTight,
        skia::textlayout::RectWidthStyle::kTight);
    result.reserve(boxes.size());
    for (const auto& box : boxes) {
        result.push_back({
            box.rect.fLeft,
            box.rect.fTop,
            box.rect.width(),
            box.rect.height()
        });
    }
    return result;
}

// ============================================================================
// ParagraphBuilder Implementation
// ============================================================================

struct ParagraphBuilder::Impl {
    ParagraphStyleConfig config;
    std::unique_ptr<skia::textlayout::ParagraphBuilder> builder;
    sk_sp<skia::textlayout::FontCollection> fontCollection;

    void ensureBuilder() {
        if (builder) return;

        fontCollection = FontManager::instance().collection();

        skia::textlayout::ParagraphStyle style;
        style.setTextAlign(toSkiaAlign(config.textAlign));
        style.setTextDirection(toSkiaDirection(config.textDirection));

        if (config.maxLines != SIZE_MAX) {
            style.setMaxLines(config.maxLines);
        }
        if (!config.ellipsis.empty()) {
            style.setEllipsis(SkString(config.ellipsis.c_str()));
        }

        // Line height
        if (config.lineHeightMultiplier != 1.0f) {
            skia::textlayout::StrutStyle strut;
            strut.setStrutEnabled(true);
            strut.setHeightOverride(true);
            strut.setHeight(config.lineHeightMultiplier);
            style.setStrutStyle(strut);
        }

        // Get unicode instance
        auto unicode = FontManager::instance().unicode();

        builder = skia::textlayout::ParagraphBuilder::make(style, fontCollection, unicode);
    }
};

ParagraphBuilder::ParagraphBuilder(const ParagraphStyleConfig& style)
    : impl_(std::make_unique<Impl>()) {
    impl_->config = style;
}

ParagraphBuilder::~ParagraphBuilder() = default;
ParagraphBuilder::ParagraphBuilder(ParagraphBuilder&&) noexcept = default;
ParagraphBuilder& ParagraphBuilder::operator=(ParagraphBuilder&&) noexcept = default;

void ParagraphBuilder::pushStyle(const TextStyleSpan& style) {
    impl_->ensureBuilder();
    impl_->builder->pushStyle(toSkiaTextStyle(style));
}

void ParagraphBuilder::pop() {
    if (impl_->builder) {
        impl_->builder->pop();
    }
}

void ParagraphBuilder::addText(const char* text) {
    impl_->ensureBuilder();
    impl_->builder->addText(text);
}

void ParagraphBuilder::addText(const std::string& text) {
    addText(text.c_str());
}

void ParagraphBuilder::addText(std::string_view text) {
    impl_->ensureBuilder();
    impl_->builder->addText(text.data(), text.size());
}

std::unique_ptr<Paragraph> ParagraphBuilder::build() {
    impl_->ensureBuilder();
    auto skParagraph = impl_->builder->Build();
    return std::unique_ptr<Paragraph>(new Paragraph(std::move(skParagraph)));
}

void ParagraphBuilder::reset() {
    impl_->builder.reset();
}

void ParagraphBuilder::registerFont(sk_sp<SkTypeface> typeface, const std::string& familyName) {
    FontManager::instance().registerTypeface(std::move(typeface), familyName);
}

bool ParagraphBuilder::registerFont(ResourceManager& resources,
                                    std::string_view path,
                                    const std::string& familyName) {
    auto typeface = resources.loadTypeface(path);
    if (!typeface) return false;

    registerFont(std::move(typeface), familyName);
    return true;
}

sk_sp<skia::textlayout::FontCollection> ParagraphBuilder::fontCollection() {
    return FontManager::instance().collection();
}

} // namespace mgfx

#endif // MGFX_HAS_SKPARAGRAPH
