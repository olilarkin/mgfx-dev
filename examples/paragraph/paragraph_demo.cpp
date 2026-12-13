#include "paragraph_demo.h"
#include <mgfx/mgfx_theme.h>

#ifdef MGFX_HAS_GRAPHITE
#include <mgfx/mgfx_canvas.h>
#endif

#ifdef MGFX_HAS_SKPARAGRAPH
#include <mgfx/mgfx_paragraph.h>
#include <mgfx/mgfx_fonts.h>
#endif

#include "include/core/SkCanvas.h"

#include <SDL3/SDL_keycode.h>
#include <cstdio>
#include <algorithm>

// Use theme colors via inline getter struct
// Enables Colors.background syntax while dynamically reading from theme
struct ThemeColors {
    uint32_t background;
    uint32_t backgroundAlt;
    uint32_t text;
    uint32_t textDim;
    uint32_t accent;
    uint32_t red;
    uint32_t orange;
    uint32_t yellow;
    uint32_t green;
    uint32_t blue;
    uint32_t purple;

    static ThemeColors fromTheme() {
        const auto& t = mgfx::theme::current();
        return {
            t.background, t.backgroundAlt, t.text, t.textDim, t.accent,
            t.red, t.orange, t.yellow, t.green, t.cyan, t.purple
        };
    }
};
// Refresh Colors at start of each frame (call refreshThemeColors() in render)
static ThemeColors Colors = ThemeColors::fromTheme();
inline void refreshThemeColors() { Colors = ThemeColors::fromTheme(); }

ParagraphDemo::ParagraphDemo(mgfx::Context& ctx, mgfx::ResourceManager& resources, bool installCallbacks)
    : window_(ctx.windows()[0]), resources_(resources) {
    if (installCallbacks) {
#ifdef MGFX_HAS_GRAPHITE
        window_->setSkiaRenderCallback([this](SkCanvas* canvas) {
            onRender(canvas);
        });
#endif
        window_->setEventCallback([this](const mgfx::Event& event) {
            onEvent(event);
        });
    }

    // Register custom fonts
    registerCustomFonts();

#ifdef MGFX_HAS_SKPARAGRAPH
    // Enumerate system fonts
    systemFonts_ = mgfx::enumerateFontFamilies();
    printf("Found %zu system fonts\n", systemFonts_.size());
#endif
}

ParagraphDemo::~ParagraphDemo() = default;

void ParagraphDemo::registerCustomFonts() {
#ifdef MGFX_HAS_SKPARAGRAPH
    if (fontsRegistered_) return;

    printf("Registering custom fonts...\n");

    // Register bundled fonts
    struct FontDef {
        const char* path;
        const char* family;
    };

    static const FontDef fonts[] = {
        {"res://Roboto-Regular.ttf", "Roboto"},
        {"res://Roboto-Bold.ttf", "Roboto"},
        {"res://DroidSans.ttf", "Droid Sans"},
        {"res://Akronim-Regular.ttf", "Akronim"},
        {"res://Inconsolata-Medium.ttf", "Inconsolata"},
        {"res://SourceCodePro-Regular.ttf", "Source Code Pro"},
    };

    for (const auto& font : fonts) {
        if (resources_.exists(font.path)) {
            bool success = mgfx::ParagraphBuilder::registerFont(resources_, font.path, font.family);
            if (success) {
                printf("  Registered: %s from %s\n", font.family, font.path);
            } else {
                printf("  Failed to register: %s\n", font.path);
            }
        }
    }

    fontsRegistered_ = true;
#endif
}

void ParagraphDemo::onRender(SkCanvas* skCanvas) {
    refreshThemeColors();  // Pick up any theme changes
    animationTime_ += 1.0f / 60.0f;

    // Get display scale on first render
    if (!scaleInitialized_) {
        displayScale_ = window_->effectiveScale();
        scaleInitialized_ = true;
    }

#ifdef MGFX_HAS_GRAPHITE
    mgfx::Canvas2D ctx(skCanvas);

    // Get logical dimensions (already scaled for HiDPI)
    float w = static_cast<float>(ctx.width()) / displayScale_;
    float h = static_cast<float>(ctx.height()) / displayScale_;

    // Apply display scale transform for HiDPI
    ctx.save();
    ctx.scale(displayScale_, displayScale_);

    // Clear background
    ctx.setFillStyle(Colors.background);
    ctx.fillRect(0, 0, w, h);

    // Draw header panel
    ctx.setFillStyle(Colors.backgroundAlt);
    ctx.fillRect(0, 0, w, 60);

    // Title
    ctx.setFillStyle(Colors.accent);
    ctx.setFont("bold 24px sans-serif");
    ctx.fillText("ParagraphBuilder Demo", 20, 40);

    // Demo indicator
    ctx.setFillStyle(Colors.textDim);
    ctx.setFont("16px sans-serif");
    char demoInfo[64];
    snprintf(demoInfo, sizeof(demoInfo), "Demo %d/%d: %s",
             currentDemo_ + 1, kNumDemos, demoNames_[currentDemo_]);
    ctx.setTextAlign(mgfx::TextAlign::Right);
    ctx.fillText(demoInfo, w - 20, 40);
    ctx.setTextAlign(mgfx::TextAlign::Left);

    // Navigation hint at bottom
    ctx.setFillStyle(Colors.textDim);
    ctx.setFont("14px sans-serif");
    ctx.setTextAlign(mgfx::TextAlign::Center);
    ctx.fillText("LEFT/RIGHT arrows to navigate demos", w / 2, h - 20);
    ctx.setTextAlign(mgfx::TextAlign::Left);

    // Content area
    const float margin = 30;
    const float contentWidth = w - margin * 2;
    const float contentY = 80;

#ifdef MGFX_HAS_SKPARAGRAPH
    renderPage(skCanvas, currentDemo_, margin, contentY, contentWidth);
#else
    ctx.setFillStyle(Colors.red);
    ctx.setFont("16px sans-serif");
    ctx.fillText("SkParagraph is not enabled.", margin, contentY);
    ctx.setFillStyle(Colors.textDim);
    ctx.setFont("12px sans-serif");
    ctx.fillText("Build with -DMGFX_ENABLE_SKPARAGRAPH=ON to enable rich text support.", margin, contentY + 26);
#endif

    ctx.restore();

#else
    // No Graphite support
    SkPaint paint;
    paint.setColor(SK_ColorWHITE);
    skCanvas->drawString("Skia Graphite not available", 40, 40, SkFont(), paint);
#endif
}

#ifdef MGFX_HAS_SKPARAGRAPH

void ParagraphDemo::paintParagraph(mgfx::Paragraph& paragraph, SkCanvas* canvas, float x, float y) {
    contentWidth_ = std::max(contentWidth_, paragraph.longestLine());
    paragraph.paint(canvas, x, y);
}

float ParagraphDemo::renderBasicStyling(SkCanvas* canvas, float x, float y, float width) {
    mgfx::ParagraphBuilder builder;

    // Section title
    mgfx::TextStyleSpan title;
    title.fontSize = 28.0f;
    title.color = Colors.accent;
    title.bold = true;
    builder.pushStyle(title);
    builder.addText("Basic Text Styling\n\n");
    builder.pop();

    // Normal, Bold, Italic, Bold Italic
    mgfx::TextStyleSpan normal;
    normal.fontSize = 18.0f;
    normal.color = Colors.text;

    mgfx::TextStyleSpan bold = normal;
    bold.bold = true;

    mgfx::TextStyleSpan italic = normal;
    italic.italic = true;

    mgfx::TextStyleSpan boldItalic = normal;
    boldItalic.bold = true;
    boldItalic.italic = true;

    builder.pushStyle(normal);
    builder.addText("Normal text - ");
    builder.pop();

    builder.pushStyle(bold);
    builder.addText("Bold text - ");
    builder.pop();

    builder.pushStyle(italic);
    builder.addText("Italic text - ");
    builder.pop();

    builder.pushStyle(boldItalic);
    builder.addText("Bold Italic\n\n");
    builder.pop();

    // Different sizes
    mgfx::TextStyleSpan size14;
    size14.fontSize = 14.0f;
    size14.color = Colors.textDim;

    mgfx::TextStyleSpan size18;
    size18.fontSize = 18.0f;
    size18.color = Colors.text;

    mgfx::TextStyleSpan size24;
    size24.fontSize = 24.0f;
    size24.color = Colors.text;

    mgfx::TextStyleSpan size32;
    size32.fontSize = 32.0f;
    size32.color = Colors.accent;

    builder.pushStyle(size14);
    builder.addText("Size 14 - ");
    builder.pop();

    builder.pushStyle(size18);
    builder.addText("Size 18 - ");
    builder.pop();

    builder.pushStyle(size24);
    builder.addText("Size 24 - ");
    builder.pop();

    builder.pushStyle(size32);
    builder.addText("Size 32\n\n");
    builder.pop();

    // Colors
    mgfx::TextStyleSpan colored;
    colored.fontSize = 20.0f;

    colored.color = Colors.red;
    builder.pushStyle(colored);
    builder.addText("Red ");
    builder.pop();

    colored.color = Colors.orange;
    builder.pushStyle(colored);
    builder.addText("Orange ");
    builder.pop();

    colored.color = Colors.yellow;
    builder.pushStyle(colored);
    builder.addText("Yellow ");
    builder.pop();

    colored.color = Colors.green;
    builder.pushStyle(colored);
    builder.addText("Green ");
    builder.pop();

    colored.color = Colors.blue;
    builder.pushStyle(colored);
    builder.addText("Blue ");
    builder.pop();

    colored.color = Colors.purple;
    builder.pushStyle(colored);
    builder.addText("Purple");
    builder.pop();

    auto para = builder.build();
    para->layout(width);
    paintParagraph(*para, canvas, x, y);
    return para->height();
}

float ParagraphDemo::renderFontFamilies(SkCanvas* canvas, float x, float y, float width) {
    float currentY = y;

    // Title
    {
        mgfx::ParagraphBuilder builder;
        mgfx::TextStyleSpan style;
        style.fontSize = 28.0f;
        style.color = Colors.accent;
        style.bold = true;
        builder.pushStyle(style);
        builder.addText("Font Families");
        auto para = builder.build();
        para->layout(width);
        paintParagraph(*para, canvas, x, currentY);
        currentY += para->height() + 10;
    }

    // Custom bundled fonts section
    {
        mgfx::ParagraphBuilder builder;
        mgfx::TextStyleSpan style;
        style.fontSize = 14.0f;
        style.color = Colors.orange;
        style.bold = true;
        builder.pushStyle(style);
        builder.addText("Custom Bundled Fonts (loaded via registerFont)");
        auto para = builder.build();
        para->layout(width);
        paintParagraph(*para, canvas, x, currentY);
        currentY += para->height() + 10;
    }

    // Bundled fonts
    struct FontInfo {
        const char* name;
        const char* style;
    };

    static const FontInfo bundledFonts[] = {
        {"Roboto", "Sans-serif (Google)"},
        {"Droid Sans", "Sans-serif (Android)"},
        {"Akronim", "Display (Decorative)"},
        {"Inconsolata", "Monospace (Coding)"},
        {"Source Code Pro", "Monospace (Adobe)"},
    };

    const char* sampleText = "The quick brown fox jumps over the lazy dog.";

    for (const auto& font : bundledFonts) {
        // Font name label
        {
            mgfx::ParagraphBuilder builder;
            mgfx::TextStyleSpan accentStyle;
            accentStyle.fontSize = 11.0f;
            accentStyle.color = Colors.accent;
            builder.pushStyle(accentStyle);
            builder.addText(font.name);
            builder.pop();

            mgfx::TextStyleSpan dimStyle;
            dimStyle.fontSize = 11.0f;
            dimStyle.color = Colors.textDim;
            builder.pushStyle(dimStyle);
            builder.addText(" \xE2\x80\x94 ");  // em dash
            builder.addText(font.style);

            auto para = builder.build();
            para->layout(width);
            paintParagraph(*para, canvas, x, currentY);
            currentY += para->height() + 2;
        }

        // Sample text in font
        {
            mgfx::ParagraphBuilder builder;
            mgfx::TextStyleSpan style;
            style.fontFamily = font.name;
            style.fontSize = 20.0f;
            style.color = Colors.text;
            builder.pushStyle(style);
            builder.addText(sampleText);

            auto para = builder.build();
            para->layout(width);
            paintParagraph(*para, canvas, x, currentY);
            currentY += para->height() + 10;
        }
    }

    currentY += 15;

    // System fonts section
    {
        mgfx::ParagraphBuilder builder;
        mgfx::TextStyleSpan style;
        style.fontSize = 14.0f;
        style.color = Colors.blue;
        style.bold = true;
        builder.pushStyle(style);
        builder.addText("System Fonts (platform-native)");
        auto para = builder.build();
        para->layout(width);
        paintParagraph(*para, canvas, x, currentY);
        currentY += para->height() + 10;
    }

    // System fonts (platform-specific)
    static const FontInfo systemFonts[] = {
#ifdef __APPLE__
        {"Helvetica Neue", "Sans-serif (Swiss)"},
        {"Avenir", "Sans-serif (Geometric)"},
        {"Times New Roman", "Serif (Old Style)"},
        {"Georgia", "Serif (Transitional)"},
        {"Menlo", "Monospace (Coding)"},
        {"American Typewriter", "Slab Serif"},
#elif _WIN32
        {"Segoe UI", "Sans-serif (Windows)"},
        {"Arial", "Sans-serif (Classic)"},
        {"Times New Roman", "Serif (Old Style)"},
        {"Georgia", "Serif (Transitional)"},
        {"Consolas", "Monospace (Coding)"},
        {"Cambria", "Serif (Modern)"},
#else
        {"DejaVu Sans", "Sans-serif (Linux)"},
        {"Liberation Sans", "Sans-serif (Metric)"},
        {"Liberation Serif", "Serif (Metric)"},
        {"DejaVu Serif", "Serif (Linux)"},
        {"DejaVu Sans Mono", "Monospace (Linux)"},
        {"Liberation Mono", "Monospace (Metric)"},
#endif
    };

    for (const auto& font : systemFonts) {
        // Font name label
        {
            mgfx::ParagraphBuilder builder;
            mgfx::TextStyleSpan accentStyle;
            accentStyle.fontSize = 11.0f;
            accentStyle.color = Colors.accent;
            builder.pushStyle(accentStyle);
            builder.addText(font.name);
            builder.pop();

            mgfx::TextStyleSpan dimStyle;
            dimStyle.fontSize = 11.0f;
            dimStyle.color = Colors.textDim;
            builder.pushStyle(dimStyle);
            builder.addText(" \xE2\x80\x94 ");
            builder.addText(font.style);

            auto para = builder.build();
            para->layout(width);
            paintParagraph(*para, canvas, x, currentY);
            currentY += para->height() + 2;
        }

        // Sample text in font
        {
            mgfx::ParagraphBuilder builder;
            mgfx::TextStyleSpan style;
            style.fontFamily = font.name;
            style.fontSize = 20.0f;
            style.color = Colors.text;
            builder.pushStyle(style);
            builder.addText(sampleText);

            auto para = builder.build();
            para->layout(width);
            paintParagraph(*para, canvas, x, currentY);
            currentY += para->height() + 12;
        }
    }
    return currentY - y;
}

float ParagraphDemo::renderTextAlignment(SkCanvas* canvas, float x, float y, float width) {
    float currentY = y;

    // Title
    {
        mgfx::ParagraphBuilder builder;
        mgfx::TextStyleSpan style;
        style.fontSize = 28.0f;
        style.color = Colors.accent;
        style.bold = true;
        builder.pushStyle(style);
        builder.addText("Text Alignment");
        auto para = builder.build();
        para->layout(width);
        paintParagraph(*para, canvas, x, currentY);
        currentY += para->height() + 20;
    }

    const char* sampleText = "The quick brown fox jumps over the lazy dog. "
                              "This sentence demonstrates text alignment and word wrapping behavior.";

    struct AlignInfo {
        const char* name;
        mgfx::ParagraphAlign align;
    };

    static const AlignInfo alignments[] = {
        {"LEFT", mgfx::ParagraphAlign::Left},
        {"CENTER", mgfx::ParagraphAlign::Center},
        {"RIGHT", mgfx::ParagraphAlign::Right},
        {"JUSTIFY", mgfx::ParagraphAlign::Justify},
    };

    for (const auto& alignment : alignments) {
        // Label
        {
            mgfx::ParagraphBuilder builder;
            mgfx::TextStyleSpan style;
            style.fontSize = 14.0f;
            style.color = Colors.textDim;
            style.bold = true;
            builder.pushStyle(style);
            builder.addText(alignment.name);
            auto para = builder.build();
            para->layout(width);
            paintParagraph(*para, canvas, x, currentY);
            currentY += para->height() + 5;
        }

        // Aligned text
        {
            mgfx::ParagraphStyleConfig config;
            config.textAlign = alignment.align;
            mgfx::ParagraphBuilder builder(config);

            mgfx::TextStyleSpan style;
            style.fontSize = 16.0f;
            style.color = Colors.text;
            builder.pushStyle(style);
            builder.addText(sampleText);

            auto para = builder.build();
            para->layout(width);
            paintParagraph(*para, canvas, x, currentY);
            currentY += para->height() + 20;
        }
    }
    return currentY - y;
}

float ParagraphDemo::renderDecorations(SkCanvas* canvas, float x, float y, float width) {
    mgfx::ParagraphBuilder builder;

    // Title
    mgfx::TextStyleSpan title;
    title.fontSize = 28.0f;
    title.color = Colors.accent;
    title.bold = true;
    builder.pushStyle(title);
    builder.addText("Text Decorations\n\n");
    builder.pop();

    mgfx::TextStyleSpan normal;
    normal.fontSize = 20.0f;
    normal.color = Colors.text;

    mgfx::TextStyleSpan dim;
    dim.fontSize = 20.0f;
    dim.color = Colors.textDim;

    // Underline
    mgfx::TextStyleSpan underline = normal;
    underline.decoration = mgfx::TextDecoration::Underline;
    builder.pushStyle(underline);
    builder.addText("Underlined text");
    builder.pop();

    builder.pushStyle(dim);
    builder.addText(" - useful for links\n\n");
    builder.pop();

    // Strikethrough
    mgfx::TextStyleSpan strikethrough = normal;
    strikethrough.decoration = mgfx::TextDecoration::LineThrough;
    builder.pushStyle(strikethrough);
    builder.addText("Strikethrough text");
    builder.pop();

    builder.pushStyle(dim);
    builder.addText(" - for deleted content\n\n");
    builder.pop();

    // Overline
    mgfx::TextStyleSpan overline = normal;
    overline.decoration = mgfx::TextDecoration::Overline;
    builder.pushStyle(overline);
    builder.addText("Overlined text");
    builder.pop();

    builder.pushStyle(dim);
    builder.addText(" - less common\n\n");
    builder.pop();

    // Colored decoration
    mgfx::TextStyleSpan coloredUnderline = normal;
    coloredUnderline.decoration = mgfx::TextDecoration::Underline;
    coloredUnderline.decorationColor = Colors.red;
    builder.pushStyle(coloredUnderline);
    builder.addText("Colored underline");
    builder.pop();

    builder.pushStyle(dim);
    builder.addText(" - for emphasis\n\n");
    builder.pop();

    // Letter spacing
    mgfx::TextStyleSpan wideSpacing = normal;
    wideSpacing.letterSpacing = 5.0f;
    builder.pushStyle(wideSpacing);
    builder.addText("WIDE LETTER SPACING");
    builder.pop();

    builder.pushStyle(dim);
    builder.addText("\n\n");
    builder.pop();

    // Background color
    mgfx::TextStyleSpan highlighted;
    highlighted.fontSize = 20.0f;
    highlighted.color = Colors.background;
    highlighted.backgroundColor = Colors.yellow;
    builder.pushStyle(highlighted);
    builder.addText(" Highlighted text ");
    builder.pop();

    builder.pushStyle(dim);
    builder.addText(" - with background color");
    builder.pop();

    auto para = builder.build();
    para->layout(width);
    paintParagraph(*para, canvas, x, y);
    return para->height();
}

float ParagraphDemo::renderTruncation(SkCanvas* canvas, float x, float y, float width) {
    float currentY = y;

    // Title
    {
        mgfx::ParagraphBuilder builder;
        mgfx::TextStyleSpan style;
        style.fontSize = 28.0f;
        style.color = Colors.accent;
        style.bold = true;
        builder.pushStyle(style);
        builder.addText("Text Truncation");
        auto para = builder.build();
        para->layout(width);
        paintParagraph(*para, canvas, x, currentY);
        currentY += para->height() + 20;
    }

    const char* longText = "This is a very long text that will be truncated after "
                           "a certain number of lines. The ParagraphBuilder supports "
                           "setting a maximum line count with an ellipsis character "
                           "to indicate that the text has been cut off.";

    for (int maxLines = 1; maxLines <= 4; maxLines++) {
        // Label
        {
            mgfx::ParagraphBuilder builder;
            mgfx::TextStyleSpan style;
            style.fontSize = 14.0f;
            style.color = Colors.textDim;
            style.bold = true;
            builder.pushStyle(style);
            char label[32];
            snprintf(label, sizeof(label), "MAX %d LINE%s", maxLines, maxLines > 1 ? "S" : "");
            builder.addText(label);
            auto para = builder.build();
            para->layout(width);
            paintParagraph(*para, canvas, x, currentY);
            currentY += para->height() + 5;
        }

        // Truncated text
        {
            mgfx::ParagraphStyleConfig config;
            config.maxLines = maxLines;
            config.ellipsis = "...";
            mgfx::ParagraphBuilder builder(config);

            mgfx::TextStyleSpan style;
            style.fontSize = 16.0f;
            style.color = Colors.text;
            builder.pushStyle(style);
            builder.addText(longText);

            auto para = builder.build();
            para->layout(width);
            paintParagraph(*para, canvas, x, currentY);
            currentY += para->height() + 15;
        }
    }
    return currentY - y;
}

float ParagraphDemo::renderEmoji(SkCanvas* canvas, float x, float y, float width) {
    float currentY = y;

    // Title
    {
        mgfx::ParagraphBuilder builder;
        mgfx::TextStyleSpan style;
        style.fontSize = 28.0f;
        style.color = Colors.accent;
        style.bold = true;
        builder.pushStyle(style);
        builder.addText("Emoji Rendering");
        auto para = builder.build();
        para->layout(width);
        paintParagraph(*para, canvas, x, currentY);
        currentY += para->height() + 20;
    }

    struct EmojiSection {
        const char* label;
        const char* text;
    };

    static const EmojiSection sections[] = {
        {"Faces", "\xF0\x9F\x98\x80 \xF0\x9F\x98\x83 \xF0\x9F\x98\x84 \xF0\x9F\x98\x81 "
                  "\xF0\x9F\x98\x86 \xF0\x9F\x98\x85 \xF0\x9F\xA4\xA3 \xF0\x9F\x98\x82 "
                  "\xF0\x9F\x99\x82 \xF0\x9F\x98\x8A \xF0\x9F\x98\x87 \xF0\x9F\xA5\xB0"},
        {"Animals", "\xF0\x9F\x90\xB6 \xF0\x9F\x90\xB1 \xF0\x9F\x90\xAD \xF0\x9F\x90\xB9 "
                    "\xF0\x9F\x90\xB0 \xF0\x9F\xA6\x8A \xF0\x9F\x90\xBB \xF0\x9F\x90\xBC "
                    "\xF0\x9F\x90\xA8 \xF0\x9F\x90\xAF \xF0\x9F\xA6\x81 \xF0\x9F\x90\xAE"},
        {"Food", "\xF0\x9F\x8D\x8E \xF0\x9F\x8D\x90 \xF0\x9F\x8D\x8A \xF0\x9F\x8D\x8B "
                 "\xF0\x9F\x8D\x8C \xF0\x9F\x8D\x89 \xF0\x9F\x8D\x87 \xF0\x9F\x8D\x93 "
                 "\xF0\x9F\x8D\x95 \xF0\x9F\x8D\x94 \xF0\x9F\x8D\x9F \xF0\x9F\x8C\xAE"},
        {"Travel", "\xF0\x9F\x9A\x97 \xF0\x9F\x9A\x95 \xF0\x9F\x9A\x99 \xF0\x9F\x9A\x8C "
                   "\xF0\x9F\x9A\x8E \xF0\x9F\x9A\x93 \xF0\x9F\x9A\x91 \xF0\x9F\x9A\x92 "
                   "\xE2\x9C\x88\xEF\xB8\x8F \xF0\x9F\x9A\x80 \xF0\x9F\x9B\xB8 \xF0\x9F\x9A\x82"},
        {"Symbols", "\xE2\x9D\xA4\xEF\xB8\x8F \xF0\x9F\xA7\xA1 \xF0\x9F\x92\x9B \xF0\x9F\x92\x9A "
                    "\xF0\x9F\x92\x99 \xF0\x9F\x92\x9C \xE2\xAD\x90 \xF0\x9F\x8C\x9F "
                    "\xE2\x9C\xA8 \xF0\x9F\x94\xA5 \xF0\x9F\x8E\x89 \xF0\x9F\x8E\xB5"},
    };

    for (const auto& section : sections) {
        // Label
        {
            mgfx::ParagraphBuilder builder;
            mgfx::TextStyleSpan style;
            style.fontSize = 12.0f;
            style.color = Colors.textDim;
            builder.pushStyle(style);
            builder.addText(section.label);
            auto para = builder.build();
            para->layout(width);
            paintParagraph(*para, canvas, x, currentY);
            currentY += para->height() + 2;
        }

        // Emoji
        {
            mgfx::ParagraphBuilder builder;
            mgfx::TextStyleSpan style;
            style.fontSize = 24.0f;
            style.color = Colors.text;
            builder.pushStyle(style);
            builder.addText(section.text);
            auto para = builder.build();
            para->layout(width);
            paintParagraph(*para, canvas, x, currentY);
            currentY += para->height() + 10;
        }
    }

    // Mixed text with emoji
    currentY += 10;
    {
        mgfx::ParagraphBuilder builder;
        mgfx::TextStyleSpan label;
        label.fontSize = 14.0f;
        label.color = Colors.textDim;
        label.bold = true;
        builder.pushStyle(label);
        builder.addText("Mixed Text with Emoji:\n");
        builder.pop();

        mgfx::TextStyleSpan text;
        text.fontSize = 18.0f;
        text.color = Colors.text;
        builder.pushStyle(text);
        builder.addText("Hello World! \xF0\x9F\x91\x8B How are you today? \xF0\x9F\x98\x8A "
                        "Let's code! \xF0\x9F\x92\xBB");

        auto para = builder.build();
        para->layout(width);
        paintParagraph(*para, canvas, x, currentY);
        currentY += para->height();
    }
    return currentY - y;
}

#endif // MGFX_HAS_SKPARAGRAPH

float ParagraphDemo::renderPage(SkCanvas* canvas, int page, float x, float y, float width) {
    refreshThemeColors();
    // Alignment and truncation demonstrate the full layout column. Other pages
    // report their actual text width so a native host can center the sample.
    contentWidth_ = (page == 2 || page == 4) ? width : 0;
#ifdef MGFX_HAS_SKPARAGRAPH
    switch (page) {
        case 0: return renderBasicStyling(canvas, x, y, width);
        case 1: return renderFontFamilies(canvas, x, y, width);
        case 2: return renderTextAlignment(canvas, x, y, width);
        case 3: return renderDecorations(canvas, x, y, width);
        case 4: return renderTruncation(canvas, x, y, width);
        case 5: return renderEmoji(canvas, x, y, width);
    }
#else
    (void)canvas; (void)page; (void)x; (void)y; (void)width;
#endif
    return 0;
}

void ParagraphDemo::onEvent(const mgfx::Event& event) {
    switch (event.type) {
        case mgfx::Event::Type::WindowCloseRequested:
            shouldClose_ = true;
            break;

        case mgfx::Event::Type::KeyDown:
            if (event.key.keycode == SDLK_ESCAPE) {
                shouldClose_ = true;
            } else if (event.key.keycode == SDLK_LEFT) {
                currentDemo_ = (currentDemo_ - 1 + kNumDemos) % kNumDemos;
            } else if (event.key.keycode == SDLK_RIGHT) {
                currentDemo_ = (currentDemo_ + 1) % kNumDemos;
            }
            break;

        default:
            break;
    }
}
