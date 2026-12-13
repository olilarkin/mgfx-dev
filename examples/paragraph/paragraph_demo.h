#pragma once

#include <mgfx/mgfx.h>
#include <mgfx/mgfx_resources.h>

#include <string>
#include <vector>

class SkCanvas;
namespace mgfx { class Paragraph; }

class ParagraphDemo {
public:
    explicit ParagraphDemo(mgfx::Context& ctx, mgfx::ResourceManager& resources, bool installCallbacks = true);
    ~ParagraphDemo();

    ParagraphDemo(const ParagraphDemo&) = delete;
    ParagraphDemo& operator=(const ParagraphDemo&) = delete;

    void onRender(SkCanvas* canvas);
    // Draw a page in logical coordinates and return its laid-out height.
    float renderPage(SkCanvas* canvas, int page, float x, float y, float width);
    float contentWidth() const { return contentWidth_; }
    void onEvent(const mgfx::Event& event);
    bool shouldClose() const { return shouldClose_; }

private:
    void registerCustomFonts();
    void paintParagraph(mgfx::Paragraph& paragraph, SkCanvas* canvas, float x, float y);

    // Demo pages
    float renderBasicStyling(SkCanvas* canvas, float x, float y, float width);
    float renderFontFamilies(SkCanvas* canvas, float x, float y, float width);
    float renderTextAlignment(SkCanvas* canvas, float x, float y, float width);
    float renderDecorations(SkCanvas* canvas, float x, float y, float width);
    float renderTruncation(SkCanvas* canvas, float x, float y, float width);
    float renderEmoji(SkCanvas* canvas, float x, float y, float width);

    mgfx::Window* window_;
    mgfx::ResourceManager& resources_;
    bool shouldClose_ = false;
    float animationTime_ = 0.0f;
    float displayScale_ = 1.0f;
    bool scaleInitialized_ = false;
    bool fontsRegistered_ = false;
    float contentWidth_ = 0;

    // Demo navigation
    int currentDemo_ = 0;
    static constexpr int kNumDemos = 6;
    const char* demoNames_[kNumDemos] = {
        "Basic Styling",
        "Font Families",
        "Text Alignment",
        "Decorations",
        "Truncation",
        "Emoji"
    };

    // System fonts (populated on init)
    std::vector<std::string> systemFonts_;
};
