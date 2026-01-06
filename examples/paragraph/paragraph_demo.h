#pragma once

#include "mgfx.h"
#include "mgfx_resources.h"

#include <string>
#include <vector>

class SkCanvas;

class ParagraphDemo {
public:
    explicit ParagraphDemo(mgfx::Context& ctx, mgfx::ResourceManager& resources);
    ~ParagraphDemo();

    ParagraphDemo(const ParagraphDemo&) = delete;
    ParagraphDemo& operator=(const ParagraphDemo&) = delete;

    void onRender(SkCanvas* canvas);
    void onEvent(const mgfx::Event& event);
    bool shouldClose() const { return shouldClose_; }

private:
    void registerCustomFonts();

    // Demo pages
    void renderBasicStyling(SkCanvas* canvas, float x, float y, float width);
    void renderFontFamilies(SkCanvas* canvas, float x, float y, float width);
    void renderTextAlignment(SkCanvas* canvas, float x, float y, float width);
    void renderDecorations(SkCanvas* canvas, float x, float y, float width);
    void renderTruncation(SkCanvas* canvas, float x, float y, float width);
    void renderEmoji(SkCanvas* canvas, float x, float y, float width);

    mgfx::Window* window_;
    mgfx::ResourceManager& resources_;
    bool shouldClose_ = false;
    float animationTime_ = 0.0f;
    float displayScale_ = 1.0f;
    bool scaleInitialized_ = false;
    bool fontsRegistered_ = false;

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
