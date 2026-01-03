#include "paragraph_demo.h"

#ifdef MGFX_HAS_GRAPHITE
#include "mgfx_canvas.h"
#endif

#ifdef MGFX_HAS_SKPARAGRAPH
#include "mgfx_paragraph.h"
#endif

#include "include/core/SkCanvas.h"

ParagraphDemo::ParagraphDemo(mgfx::Context& ctx) : ctx_(ctx) {
#ifdef MGFX_HAS_GRAPHITE
    ctx_.setSkiaRenderCallback([this](SkCanvas* canvas) {
        onRender(canvas);
    });
#endif

    ctx_.setEventCallback([this](const mgfx::Event& event) {
        onEvent(event);
    });
}

ParagraphDemo::~ParagraphDemo() = default;

void ParagraphDemo::onRender(SkCanvas* skCanvas) {
    animationTime_ += 1.0f / 60.0f;

    // Get display scale on first render
    if (!scaleInitialized_) {
        if (auto* window = ctx_.primaryWindow()) {
            displayScale_ = window->displayScale();
            scaleInitialized_ = true;
        }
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
    ctx.setFillStyle("#1a1a2e");
    ctx.fillRect(0, 0, w, h);

    float y = 30;
    const float margin = 30;
    const float contentWidth = w - margin * 2;

    // Title
    ctx.setFillStyle("#ffffff");
    ctx.setFont("28px sans-serif");
    ctx.fillText("SkParagraph Demo", margin, y);
    y += 20;

    // Display scale info
    ctx.setFillStyle("#666666");
    ctx.setFont("12px sans-serif");
    char scaleInfo[64];
    snprintf(scaleInfo, sizeof(scaleInfo), "Display scale: %.1fx | Window: %.0f x %.0f", displayScale_, w, h);
    ctx.fillText(scaleInfo, margin, y);
    y += 30;

#ifdef MGFX_HAS_SKPARAGRAPH
    // Demo 1: Basic text with emoji
    {
        ctx.setFillStyle("#888888");
        ctx.setFont("12px sans-serif");
        ctx.fillText("1. Basic text with emoji (using Canvas2D.fillText):", margin, y);
        y += 22;

        ctx.setFillStyle("#ffffff");
        ctx.setFont("20px sans-serif");
        // This uses SkParagraph under the hood when MGFX_HAS_SKPARAGRAPH is defined
        ctx.fillText("Hello World! \xF0\x9F\x8C\x8D \xF0\x9F\x9A\x80 Welcome to MGFX!", margin, y);
        y += 40;
    }

    // Demo 2: Styled text spans using ParagraphBuilder
    {
        ctx.setFillStyle("#888888");
        ctx.setFont("12px sans-serif");
        ctx.fillText("2. Rich styled text (using ParagraphBuilder):", margin, y);
        y += 24;

        mgfx::ParagraphBuilder builder;

        // Regular text
        mgfx::TextStyleSpan regular;
        regular.fontSize = 16.0f;
        regular.color = 0xFFCCCCCC;

        // Bold text
        mgfx::TextStyleSpan bold = regular;
        bold.bold = true;
        bold.color = 0xFFFFFFFF;

        // Colored text
        mgfx::TextStyleSpan green = regular;
        green.color = 0xFF00FF88;

        // Underlined text
        mgfx::TextStyleSpan underlined = regular;
        underlined.decoration = mgfx::TextDecoration::Underline;
        underlined.decorationColor = 0xFF4488FF;

        builder.pushStyle(regular);
        builder.addText("This is ");
        builder.pop();

        builder.pushStyle(bold);
        builder.addText("bold");
        builder.pop();

        builder.pushStyle(regular);
        builder.addText(", this is ");
        builder.pop();

        builder.pushStyle(green);
        builder.addText("colored");
        builder.pop();

        builder.pushStyle(regular);
        builder.addText(", and this is ");
        builder.pop();

        builder.pushStyle(underlined);
        builder.addText("underlined");
        builder.pop();

        builder.pushStyle(regular);
        builder.addText(" text.");

        auto para = builder.build();
        para->layout(contentWidth);
        para->paint(ctx, margin, y);
        y += para->height() + 24;
    }

    // Demo 3: Multi-line text with word wrap
    {
        ctx.setFillStyle("#888888");
        ctx.setFont("12px sans-serif");
        ctx.fillText("3. Multi-line text with word wrap:", margin, y);
        y += 24;

        mgfx::ParagraphStyleConfig config;
        config.textAlign = mgfx::ParagraphAlign::Left;

        mgfx::ParagraphBuilder builder(config);

        mgfx::TextStyleSpan style;
        style.fontSize = 14.0f;
        style.color = 0xFFAAAAAA;

        builder.pushStyle(style);
        builder.addText(
            "Lorem ipsum dolor sit amet, consectetur adipiscing elit. "
            "Sed do eiusmod tempor incididunt ut labore et dolore magna aliqua. "
            "Ut enim ad minim veniam, quis nostrud exercitation ullamco laboris "
            "nisi ut aliquip ex ea commodo consequat.");

        auto para = builder.build();
        para->layout(contentWidth);
        para->paint(ctx, margin, y);
        y += para->height() + 24;
    }

    // Demo 4: Text with ellipsis
    {
        ctx.setFillStyle("#888888");
        ctx.setFont("12px sans-serif");
        ctx.fillText("4. Text with ellipsis (max 2 lines):", margin, y);
        y += 24;

        mgfx::ParagraphStyleConfig config;
        config.maxLines = 2;
        config.ellipsis = "...";

        mgfx::ParagraphBuilder builder(config);

        mgfx::TextStyleSpan style;
        style.fontSize = 14.0f;
        style.color = 0xFFFFAA00;

        builder.pushStyle(style);
        builder.addText(
            "This is a very long text that will be truncated after two lines. "
            "The ellipsis will appear at the end to indicate that there is more content. "
            "Users can see that the text continues beyond what is visible. "
            "This is useful for preview text in UI elements.");

        auto para = builder.build();
        para->layout(contentWidth * 0.7f);  // Narrower width to force wrapping
        para->paint(ctx, margin, y);
        y += para->height() + 24;
    }

    // Demo 5: Different alignments
    {
        ctx.setFillStyle("#888888");
        ctx.setFont("12px sans-serif");
        ctx.fillText("5. Text alignment (Left, Center, Right):", margin, y);
        y += 24;

        const char* alignments[] = {"Left aligned", "Center aligned", "Right aligned"};
        mgfx::ParagraphAlign aligns[] = {
            mgfx::ParagraphAlign::Left,
            mgfx::ParagraphAlign::Center,
            mgfx::ParagraphAlign::Right
        };

        for (int i = 0; i < 3; i++) {
            mgfx::ParagraphStyleConfig config;
            config.textAlign = aligns[i];

            mgfx::ParagraphBuilder builder(config);

            mgfx::TextStyleSpan style;
            style.fontSize = 13.0f;
            style.color = 0xFFFFFFFF;

            builder.pushStyle(style);
            builder.addText(alignments[i]);

            auto para = builder.build();
            para->layout(contentWidth);
            para->paint(ctx, margin, y);
            y += para->height() + 4;
        }
        y += 16;
    }

    // Demo 6: Emoji showcase
    {
        ctx.setFillStyle("#888888");
        ctx.setFont("12px sans-serif");
        ctx.fillText("6. Emoji rendering:", margin, y);
        y += 24;

        mgfx::ParagraphBuilder builder;

        mgfx::TextStyleSpan style;
        style.fontSize = 24.0f;
        style.color = 0xFFFFFFFF;

        builder.pushStyle(style);
        builder.addText(
            "\xF0\x9F\x98\x80 \xF0\x9F\x98\x8D \xF0\x9F\x8E\x89 "  // Grinning, heart eyes, party
            "\xF0\x9F\x8E\xB8 \xF0\x9F\x8E\xB9 \xF0\x9F\x8E\xBA "  // Guitar, piano, trumpet
            "\xF0\x9F\x8C\x88 \xF0\x9F\x8C\x99 \xE2\xAD\x90 "      // Rainbow, moon, star
            "\xF0\x9F\x8D\x95 \xF0\x9F\x8D\x94 \xF0\x9F\x8D\x9F"   // Pizza, hamburger, fries
        );

        auto para = builder.build();
        para->layout(contentWidth);
        para->paint(ctx, margin, y);
        y += para->height() + 10;
    }

#else
    // SkParagraph not enabled
    ctx.setFillStyle("#ff6666");
    ctx.setFont("16px sans-serif");
    ctx.fillText("SkParagraph is not enabled.", margin, y);
    y += 26;
    ctx.setFillStyle("#888888");
    ctx.setFont("12px sans-serif");
    ctx.fillText("Build with -DMGFX_ENABLE_SKPARAGRAPH=ON to enable rich text support.", margin, y);
#endif

    ctx.restore();  // Restore from display scale transform

#else
    // No Graphite support
    SkPaint paint;
    paint.setColor(SK_ColorWHITE);
    skCanvas->drawString("Skia Graphite not available", 40, 40, SkFont(), paint);
#endif
}

void ParagraphDemo::onEvent(const mgfx::Event& event) {
    if (event.type == mgfx::Event::Type::WindowCloseRequested) {
        shouldClose_ = true;
    }
}
