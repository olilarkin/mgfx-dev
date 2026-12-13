#pragma once

#include <mgfx/mgfx.h>
#include <mgfx/mgfx_resources.h>

#ifdef MGFX_HAS_SKPARAGRAPH
#include <mgfx/mgfx_markdown.h>
#endif

#include <string>
#include <vector>

class MarkdownDemo {
public:
    MarkdownDemo(mgfx::Context& ctx, mgfx::ResourceManager& resources);
    ~MarkdownDemo();

    bool shouldClose() const { return shouldClose_; }

    /// Theme mode for manual override
    enum class ThemeMode { Auto, Light, Dark };

private:
    void onRender(SkCanvas* canvas);
    void onEvent(const mgfx::Event& event);
    void registerCustomFonts();
    void updateTheme();  ///< Update renderer theme based on mode and system theme

    mgfx::Context* ctx_ = nullptr;
    mgfx::Window* window_ = nullptr;
    mgfx::ResourceManager& resources_;

#ifdef MGFX_HAS_SKPARAGRAPH
    std::unique_ptr<mgfx::MarkdownRenderer> renderer_;
    std::vector<mgfx::MarkdownBlock> blocks_;
#endif

    // Sample markdown documents
    static constexpr int kNumDemos = 4;
    int currentDemo_ = 0;
    [[maybe_unused]] const char* demoNames_[kNumDemos] = {
        "Basic Markdown",
        "Code & Lists",
        "Headings & Quotes",
        "Full Document"
    };

    // Scroll state
    float scrollY_ = 0;
    float contentHeight_ = 0;
    [[maybe_unused]] float viewportHeight_ = 0;

    // Display
    float displayScale_ = 1.0f;
    bool scaleInitialized_ = false;
    bool fontsRegistered_ = false;
    bool shouldClose_ = false;

    // Theme
    ThemeMode themeMode_ = ThemeMode::Auto;
};
