#include "markdown_demo.h"

#ifdef MGFX_HAS_GRAPHITE
#include "mgfx_canvas.h"
#endif

#ifdef MGFX_HAS_SKPARAGRAPH
#include "mgfx_paragraph.h"
#endif

#include "include/core/SkCanvas.h"
#include "include/core/SkFont.h"

#include <SDL3/SDL_keycode.h>
#include <SDL3/SDL_misc.h>
#include <algorithm>
#include <cstdio>

// Sample markdown content
static const char* kBasicMarkdown = R"(
# Welcome to MGFX Markdown

This is a **bold** statement and this is *italic* text.
You can also combine ***bold and italic*** together.

Here's some `inline code` within a paragraph.

This is a [link to MGFX](https://github.com/example/mgfx) that demonstrates link styling.

---

Normal paragraph text flows naturally and wraps to fit the available width. This demonstrates how the markdown renderer handles longer paragraphs with proper text layout and line breaking.
)";

static const char* kCodeAndLists = R"(
# Code Blocks and Lists

## Unordered Lists

- First item in the list
- Second item with more text
- Third item
  - Nested item one
  - Nested item two
- Fourth item

## Ordered Lists

1. Step one: Initialize the system
2. Step two: Configure settings
3. Step three: Run the application
4. Step four: Verify output

## Code Block

```cpp
#include "mgfx.h"

int main() {
    mgfx::Context ctx;
    auto* window = ctx.createWindow({
        .title = "Hello MGFX",
        .width = 800,
        .height = 600
    });
    ctx.run();
    return 0;
}
```

That's how you create a basic MGFX application!
)";

static const char* kHeadingsAndQuotes = R"(
# Heading Level 1

This is text under heading 1.

## Heading Level 2

This is text under heading 2.

### Heading Level 3

This is text under heading 3.

#### Heading Level 4

This is text under heading 4.

##### Heading Level 5

This is text under heading 5.

###### Heading Level 6

This is text under heading 6.

---

## Blockquotes

> This is a blockquote. It's styled differently to stand out from normal text.
> Blockquotes can span multiple lines.

> **Note:** You can use **bold** and *italic* inside blockquotes too.

Regular text after the blockquote continues normally.
)";

static const char* kFullDocument = R"(
# MGFX Graphics Framework

**MGFX** is a modern, multi-window WebGPU graphics framework designed for building high-performance graphics applications and plugins.

## Key Features

- **WebGPU-based rendering** with Skia 2D graphics
- **Multi-window support** with per-window callbacks
- **Plugin-friendly** architecture for DAW integration
- **Cross-platform** support (macOS, Windows, Linux, Web)

## Quick Start

Here's a minimal example to get you started:

```cpp
#include "mgfx.h"

int main() {
    mgfx::Context ctx;
    auto* window = ctx.createWindow({
        .title = "My App",
        .width = 800,
        .height = 600
    });

    window->setSkiaRenderCallback([](SkCanvas* canvas) {
        // Your rendering code here
    });

    ctx.run();
    return 0;
}
```

## Architecture

The framework consists of several key components:

1. **Context** - Manages WebGPU instance and windows
2. **Window** - Individual window with rendering callbacks
3. **Canvas2D** - HTML5-like 2D drawing API
4. **Paragraph** - Rich text layout and rendering

> **Tip:** Use the `Canvas2D` API for simple 2D graphics, or access the raw `SkCanvas` for full Skia capabilities.

### Dependencies

MGFX uses the following libraries:

- *SDL3* for window management
- *Skia* for 2D graphics
- *Dawn* for WebGPU implementation
- *cmark* for Markdown parsing

---

For more information, visit the [documentation](https://github.com/example/mgfx).

*Built with love and caffeine.*
)";

MarkdownDemo::MarkdownDemo(mgfx::Context& ctx, mgfx::ResourceManager& resources)
    : ctx_(&ctx), window_(ctx.windows()[0]), resources_(resources) {

#ifdef MGFX_HAS_GRAPHITE
    window_->setSkiaRenderCallback([this](SkCanvas* canvas) {
        onRender(canvas);
    });
#endif

    window_->setEventCallback([this](const mgfx::Event& event) {
        onEvent(event);
    });

    // Register fonts
    registerCustomFonts();

#ifdef MGFX_HAS_SKPARAGRAPH
    // Create renderer - theme will be set by updateTheme()
    renderer_ = std::make_unique<mgfx::MarkdownRenderer>(mgfx::MarkdownTheme::Light());
    updateTheme();
#endif
}

MarkdownDemo::~MarkdownDemo() = default;

void MarkdownDemo::updateTheme() {
#ifdef MGFX_HAS_SKPARAGRAPH
    if (!renderer_) return;

    bool useDark = false;

    switch (themeMode_) {
        case ThemeMode::Auto:
            // Follow system theme
            useDark = (ctx_->systemTheme() == mgfx::SystemTheme::Dark);
            break;
        case ThemeMode::Light:
            useDark = false;
            break;
        case ThemeMode::Dark:
            useDark = true;
            break;
    }

    if (useDark) {
        renderer_->setTheme(mgfx::MarkdownTheme::Dark());
    } else {
        renderer_->setTheme(mgfx::MarkdownTheme::Light());
    }
#endif
}

void MarkdownDemo::registerCustomFonts() {
#ifdef MGFX_HAS_SKPARAGRAPH
    if (fontsRegistered_) return;

    printf("Registering custom fonts...\n");

    struct FontDef {
        const char* path;
        const char* family;
    };

    static const FontDef fonts[] = {
        {"res://Roboto-Regular.ttf", "Roboto"},
        {"res://Roboto-Bold.ttf", "Roboto"},
        {"res://Inconsolata-Medium.ttf", "Inconsolata"},
        {"res://SourceCodePro-Regular.ttf", "Source Code Pro"},
    };

    for (const auto& font : fonts) {
        if (resources_.exists(font.path)) {
            bool success = mgfx::ParagraphBuilder::registerFont(resources_, font.path, font.family);
            if (success) {
                printf("  Registered: %s\n", font.family);
            }
        }
    }

    fontsRegistered_ = true;
#endif
}

void MarkdownDemo::onRender(SkCanvas* skCanvas) {
    // Use actual pixel/logical ratio to handle Windows DPI virtualization
    if (!scaleInitialized_) {
        float actualRatio = static_cast<float>(window_->pixelWidth()) / window_->width();
        displayScale_ = (actualRatio > 1.01f) ? window_->displayScale() : 1.0f;
        scaleInitialized_ = true;
    }

#ifdef MGFX_HAS_GRAPHITE
    mgfx::Canvas2D ctx(skCanvas);

    float w = static_cast<float>(ctx.width()) / displayScale_;
    float h = static_cast<float>(ctx.height()) / displayScale_;
    viewportHeight_ = h - 100; // Subtract header and footer

    // Determine if we're using dark theme
    bool isDark = false;
    switch (themeMode_) {
        case ThemeMode::Auto:
            isDark = (ctx_->systemTheme() == mgfx::SystemTheme::Dark);
            break;
        case ThemeMode::Light:
            isDark = false;
            break;
        case ThemeMode::Dark:
            isDark = true;
            break;
    }

    ctx.save();
    ctx.scale(displayScale_, displayScale_);

    // Clear background
    ctx.setFillStyle(isDark ? "#1e1e1e" : "#ffffff");
    ctx.fillRect(0, 0, w, h);

    // Header
    ctx.setFillStyle(isDark ? "#2d2d2d" : "#f8f9fa");
    ctx.fillRect(0, 0, w, 60);
    // Header border
    ctx.setFillStyle(isDark ? "#404040" : "#e9ecef");
    ctx.fillRect(0, 59, w, 1);

    ctx.setFillStyle(isDark ? "#58a6ff" : "#0969da");
    ctx.setFont("bold 24px sans-serif");
    ctx.fillText("Markdown Renderer Demo", 20, 40);

    // Demo indicator
    ctx.setFillStyle(isDark ? "#8b949e" : "#57606a");
    ctx.setFont("16px sans-serif");
    char demoInfo[64];
    snprintf(demoInfo, sizeof(demoInfo), "Demo %d/%d: %s",
             currentDemo_ + 1, kNumDemos, demoNames_[currentDemo_]);
    ctx.setTextAlign(mgfx::TextAlign::Right);
    ctx.fillText(demoInfo, w - 20, 40);
    ctx.setTextAlign(mgfx::TextAlign::Left);

    // Theme mode indicator
    const char* themeModeStr = nullptr;
    switch (themeMode_) {
        case ThemeMode::Auto:  themeModeStr = "Auto"; break;
        case ThemeMode::Light: themeModeStr = "Light"; break;
        case ThemeMode::Dark:  themeModeStr = "Dark"; break;
    }
    ctx.setFillStyle(isDark ? "#6e7681" : "#666666");
    ctx.setFont("12px sans-serif");
    ctx.fillText(themeModeStr, 20, h - 35);

    // Navigation hint
    ctx.setFillStyle(isDark ? "#6e7681" : "#666666");
    ctx.setFont("14px sans-serif");
    ctx.setTextAlign(mgfx::TextAlign::Center);
    ctx.fillText("LEFT/RIGHT: switch demo | UP/DOWN/SCROLL: navigate | T: theme", w / 2, h - 20);
    ctx.setTextAlign(mgfx::TextAlign::Left);

#ifdef MGFX_HAS_SKPARAGRAPH
    // Content area
    const float margin = 30;
    const float contentWidth = w - margin * 2;
    const float contentTop = 80;
    const float contentBottom = h - 50;

    // Clip to content area
    ctx.save();
    ctx.beginPath();
    ctx.rect(margin - 5, contentTop, contentWidth + 10, contentBottom - contentTop);
    ctx.clip();

    // Get current markdown
    const char* markdown = nullptr;
    switch (currentDemo_) {
        case 0: markdown = kBasicMarkdown; break;
        case 1: markdown = kCodeAndLists; break;
        case 2: markdown = kHeadingsAndQuotes; break;
        case 3: markdown = kFullDocument; break;
    }

    if (markdown && renderer_) {
        // Render markdown
        blocks_ = renderer_->render(markdown, contentWidth);
        contentHeight_ = mgfx::calculateMarkdownHeight(blocks_);

        // Clamp scroll
        float maxScroll = std::max(0.0f, contentHeight_ - viewportHeight_);
        scrollY_ = std::clamp(scrollY_, 0.0f, maxScroll);

        // Paint blocks with scroll offset
        renderer_->paintBlocks(skCanvas, blocks_, margin, contentTop - scrollY_);
    }

    ctx.restore();

    // Scroll indicator
    if (contentHeight_ > viewportHeight_) {
        float scrollbarHeight = (viewportHeight_ / contentHeight_) * (contentBottom - contentTop);
        float scrollbarY = contentTop + (scrollY_ / contentHeight_) * (contentBottom - contentTop);

        ctx.setFillStyle(isDark ? "rgba(255, 255, 255, 0.1)" : "rgba(0, 0, 0, 0.1)");
        ctx.fillRect(w - 10, contentTop, 4, contentBottom - contentTop);

        ctx.setFillStyle(isDark ? "rgba(255, 255, 255, 0.3)" : "rgba(0, 0, 0, 0.3)");
        ctx.fillRect(w - 10, scrollbarY, 4, scrollbarHeight);
    }
#else
    ctx.setFillStyle("#ff6666");
    ctx.setFont("16px sans-serif");
    ctx.fillText("SkParagraph is not enabled.", 30, 100);
    ctx.setFillStyle("#888888");
    ctx.setFont("12px sans-serif");
    ctx.fillText("Build with -DMGFX_ENABLE_SKPARAGRAPH=ON", 30, 126);
#endif

    ctx.restore();
#else
    SkPaint paint;
    paint.setColor(SK_ColorWHITE);
    skCanvas->drawString("Skia Graphite not available", 40, 40, SkFont(), paint);
#endif
}

void MarkdownDemo::onEvent(const mgfx::Event& event) {
    switch (event.type) {
        case mgfx::Event::Type::WindowCloseRequested:
            shouldClose_ = true;
            break;

        case mgfx::Event::Type::SystemThemeChanged:
            // Only update if in Auto mode
            if (themeMode_ == ThemeMode::Auto) {
                updateTheme();
            }
            break;

        case mgfx::Event::Type::KeyDown:
            if (event.key.keycode == SDLK_ESCAPE) {
                shouldClose_ = true;
            } else if (event.key.keycode == SDLK_LEFT) {
                currentDemo_ = (currentDemo_ - 1 + kNumDemos) % kNumDemos;
                scrollY_ = 0;
            } else if (event.key.keycode == SDLK_RIGHT) {
                currentDemo_ = (currentDemo_ + 1) % kNumDemos;
                scrollY_ = 0;
            } else if (event.key.keycode == SDLK_UP) {
                scrollY_ -= 40;
            } else if (event.key.keycode == SDLK_DOWN) {
                scrollY_ += 40;
            } else if (event.key.keycode == SDLK_HOME) {
                scrollY_ = 0;
            } else if (event.key.keycode == SDLK_END) {
                scrollY_ = contentHeight_;
            } else if (event.key.keycode == SDLK_T) {
                // Cycle theme mode: Auto -> Light -> Dark -> Auto
                switch (themeMode_) {
                    case ThemeMode::Auto:
                        themeMode_ = ThemeMode::Light;
                        break;
                    case ThemeMode::Light:
                        themeMode_ = ThemeMode::Dark;
                        break;
                    case ThemeMode::Dark:
                        themeMode_ = ThemeMode::Auto;
                        break;
                }
                updateTheme();
            }
            break;

        case mgfx::Event::Type::MouseWheel:
            scrollY_ -= event.wheel.y * 30;
            break;

#ifdef MGFX_HAS_SKPARAGRAPH
        case mgfx::Event::Type::MouseMotion: {
            // SDL3 coordinates are already in logical window coordinates
            float x = event.motion.x;
            float y = event.motion.y;

            // Content area constants (must match onRender)
            const float margin = 30;
            const float contentTop = 80;
            float contentY = contentTop - scrollY_;

            // Change cursor based on whether we're over a link
            if (mgfx::hitTestLink(blocks_, x, y, margin, contentY)) {
                window_->setCursor(mgfx::CursorType::Hand);
            } else {
                window_->setCursor(mgfx::CursorType::Arrow);
            }
            break;
        }

        case mgfx::Event::Type::MouseButtonDown:
            if (event.button.button == 1) {  // Left click
                // SDL3 coordinates are already in logical window coordinates
                float x = event.button.x;
                float y = event.button.y;

                // Content area constants (must match onRender)
                const float margin = 30;
                const float contentTop = 80;
                float contentY = contentTop - scrollY_;

                // Hit test for links
                if (const std::string* url = mgfx::hitTestLink(blocks_, x, y, margin, contentY)) {
                    SDL_OpenURL(url->c_str());
                }
            }
            break;
#endif

        default:
            break;
    }
}
