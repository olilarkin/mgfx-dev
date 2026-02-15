#include "showcase_slides.h"

#include <mgfx.h>

#include "include/core/SkCanvas.h"
#include "include/core/SkPaint.h"
#include "include/core/SkRect.h"
#include "include/core/SkSamplingOptions.h"
#include "include/core/SkShader.h"

#include <algorithm>
#include <cstdio>

namespace mgfx {

// =============================================================================
// ShaderSlide
// =============================================================================

ShaderSlide::ShaderSlide(const SlideConfig& config, ResourceManager& resources)
    : Slide(config), resources_(resources) {
    // Load the shader
    auto result = resources_.loadShader(config.source);
    if (result.ok()) {
        shader_ = std::move(*result);
        std::printf("Loaded shader: %s\n", config.source.c_str());
    } else {
        std::fprintf(stderr, "Failed to load shader %s: %s\n",
                    config.source.c_str(), result.error.c_str());
    }
}

void ShaderSlide::render(SkCanvas* canvas, float localTime, float alpha,
                        float width, float height) {
    // Draw background
    SkPaint bgPaint;
    bgPaint.setColor(config_.backgroundColor);
    canvas->drawRect(SkRect::MakeWH(width, height), bgPaint);

    if (!shader_) {
        return;
    }

    // Set up uniforms
    UniformData uniforms;

    // Standard uniforms
    if (shader_.findUniform("iResolution")) {
        auto* u = shader_.findUniform("iResolution");
        if (u->type == UniformType::Float2) {
            uniforms.set("iResolution", width, height);
        } else {
            uniforms.set("iResolution", width, height, 1.0f);
        }
    }
    if (shader_.findUniform("iTime")) {
        uniforms.set("iTime", localTime);
    }
    if (shader_.findUniform("iMouse")) {
        uniforms.set("iMouse", 0.0f, 0.0f, 0.0f, 0.0f);
    }

    // Custom uniforms from config
    for (const auto& [name, value] : config_.uniforms) {
        uniforms.set(name, value);
    }

    // Create and draw shader
    auto skShader = shader_.makeShader(uniforms);
    if (skShader) {
        SkPaint paint;
        paint.setShader(skShader);
        paint.setAlpha(static_cast<int>(alpha * 255));
        canvas->drawRect(SkRect::MakeWH(width, height), paint);
    }
}

// =============================================================================
// JavaScriptSlide
// =============================================================================

#ifdef MGFX_HAS_JS

JavaScriptSlide::JavaScriptSlide(const SlideConfig& config, Context* ctx,
                                Window* window, ResourceManager& resources)
    : Slide(config), ctx_(ctx), window_(window), resources_(resources) {
}

JavaScriptSlide::~JavaScriptSlide() {
    onExit();
}

void JavaScriptSlide::onEnter(float globalTime) {
    (void)globalTime;

    // Create fresh JS context
    jsCtx_ = std::make_unique<JsContext>(ctx_, window_);
    jsCtx_->setResourceManager(&resources_);

    // Set error callback
    jsCtx_->setErrorCallback([](const std::string& message, const std::string& stack) {
        std::fprintf(stderr, "\n[JS Error] %s\n", message.c_str());
        if (!stack.empty()) {
            std::fprintf(stderr, "%s\n", stack.c_str());
        }
    });

    // Load the script - use executeScript for res:// paths since loadModule uses filesystem
    std::string scriptCode = resources_.loadString(config_.source);
    if (scriptCode.empty()) {
        std::fprintf(stderr, "Failed to load JS source: %s\n", config_.source.c_str());
        jsCtx_.reset();
        return;
    }

    if (!jsCtx_->executeScript(scriptCode, config_.source)) {
        std::fprintf(stderr, "Failed to execute JS: %s\n", config_.source.c_str());
        jsCtx_.reset();
        return;
    }

    startTime_ = std::chrono::steady_clock::now();
    std::printf("Loaded JS: %s\n", config_.source.c_str());
}

void JavaScriptSlide::onExit() {
    jsCtx_.reset();
}

void JavaScriptSlide::render(SkCanvas* canvas, float localTime, float alpha,
                            float width, float height) {
    (void)localTime;

    // Draw background
    SkPaint bgPaint;
    bgPaint.setColor(config_.backgroundColor);
    bgPaint.setAlpha(static_cast<int>(alpha * 255));
    canvas->drawRect(SkRect::MakeWH(width, height), bgPaint);

    if (!jsCtx_) {
        return;
    }

    // Apply HiDPI scaling - JS draws in logical coordinates
    float displayScale = window_->displayScale();
    float actualRatio = static_cast<float>(window_->pixelWidth()) / window_->width();
    float scale = (actualRatio > 1.01f) ? displayScale : 1.0f;

    canvas->save();
    canvas->scale(scale, scale);

    // Create Canvas2D wrapper
    Canvas2D canvas2d(canvas);
    jsCtx_->setCurrentCanvas(&canvas2d);

    // Process timers (setTimeout, setInterval)
    jsCtx_->processTimers();

    // Get timestamp in milliseconds
    auto now = std::chrono::steady_clock::now();
    double timestamp = std::chrono::duration<double, std::milli>(now - startTime_).count();

    // Call requestAnimationFrame callbacks
    jsCtx_->processAnimationFrame(timestamp);

    jsCtx_->setCurrentCanvas(nullptr);
    canvas->restore();
}

bool JavaScriptSlide::onEvent(const Event& event) {
    if (jsCtx_) {
        jsCtx_->dispatchEvent(event);
        return true;  // JS slides typically consume all events
    }
    return false;
}

#endif  // MGFX_HAS_JS

// =============================================================================
// MarkdownSlide
// =============================================================================

#ifdef MGFX_HAS_MARKDOWN

MarkdownSlide::MarkdownSlide(const SlideConfig& config, ResourceManager& resources)
    : Slide(config), resources_(resources) {
    // Create renderer with dark theme, scaled up for presentations
    auto theme = MarkdownTheme::Dark();
    theme.baseFontSize = 32.0f;  // 2x normal size for presentations
    theme.headingSpacingAbove = 48.0f;
    theme.headingSpacingBelow = 16.0f;
    theme.paragraphSpacing = 24.0f;
    theme.listIndent = 48.0f;
    renderer_ = std::make_unique<MarkdownRenderer>(theme);

    // Load markdown content
    markdownContent_ = resources_.loadString(config.source);
    if (markdownContent_.empty()) {
        std::fprintf(stderr, "Failed to load markdown: %s\n", config.source.c_str());
    } else {
        std::printf("Loaded markdown: %s\n", config.source.c_str());
    }
}

void MarkdownSlide::onEnter(float globalTime) {
    (void)globalTime;
    // Re-render blocks will happen on first render with correct width
    lastWidth_ = 0;
}

void MarkdownSlide::render(SkCanvas* canvas, float localTime, float alpha,
                          float width, float height) {
    (void)localTime;

    // Draw background
    SkPaint bgPaint;
    bgPaint.setColor(config_.backgroundColor);
    canvas->drawRect(SkRect::MakeWH(width, height), bgPaint);

    if (markdownContent_.empty() || !renderer_) {
        return;
    }

    // Re-render if width changed
    float contentWidth = width - 80.0f;  // 40px margin each side
    if (contentWidth != lastWidth_) {
        blocks_ = renderer_->render(markdownContent_, contentWidth);
        lastWidth_ = contentWidth;
    }

    // Calculate vertical centering
    float contentHeight = calculateMarkdownHeight(blocks_);
    float startY = std::max(40.0f, (height - contentHeight) / 2.0f);

    // Apply alpha to paint
    canvas->save();
    if (alpha < 1.0f) {
        SkPaint alphaPaint;
        alphaPaint.setAlpha(static_cast<int>(alpha * 255));
        canvas->saveLayerAlpha(nullptr, static_cast<int>(alpha * 255));
    }

    renderer_->paintBlocks(canvas, blocks_, 40.0f, startY);

    if (alpha < 1.0f) {
        canvas->restore();
    }
    canvas->restore();
}

#endif  // MGFX_HAS_MARKDOWN

// =============================================================================
// ImageSlide
// =============================================================================

ImageSlide::ImageSlide(const SlideConfig& config, ResourceManager& resources)
    : Slide(config), resources_(resources) {
    // Load image
    image_ = resources_.loadImage(config.source);
    if (!image_) {
        std::fprintf(stderr, "Failed to load image: %s\n", config.source.c_str());
    } else {
        std::printf("Loaded image: %s\n", config.source.c_str());
    }
}

void ImageSlide::render(SkCanvas* canvas, float localTime, float alpha,
                       float width, float height) {
    (void)localTime;

    // Draw background
    SkPaint bgPaint;
    bgPaint.setColor(config_.backgroundColor);
    canvas->drawRect(SkRect::MakeWH(width, height), bgPaint);

    if (!image_) {
        return;
    }

    float imgW = static_cast<float>(image_->width());
    float imgH = static_cast<float>(image_->height());

    // Calculate destination rect based on fit mode
    SkRect dstRect;
    switch (config_.imageFit) {
        case ImageFit::Fill:
            dstRect = SkRect::MakeWH(width, height);
            break;

        case ImageFit::Cover: {
            float scale = std::max(width / imgW, height / imgH);
            float scaledW = imgW * scale;
            float scaledH = imgH * scale;
            float x = (width - scaledW) / 2.0f;
            float y = (height - scaledH) / 2.0f;
            dstRect = SkRect::MakeXYWH(x, y, scaledW, scaledH);
            break;
        }

        case ImageFit::Contain:
        default: {
            float scale = std::min(width / imgW, height / imgH);
            float scaledW = imgW * scale;
            float scaledH = imgH * scale;
            float x = (width - scaledW) / 2.0f;
            float y = (height - scaledH) / 2.0f;
            dstRect = SkRect::MakeXYWH(x, y, scaledW, scaledH);
            break;
        }
    }

    SkPaint paint;
    paint.setAlpha(static_cast<int>(alpha * 255));

    canvas->drawImageRect(image_, dstRect,
                         SkSamplingOptions(SkFilterMode::kLinear, SkMipmapMode::kLinear),
                         &paint);
}

// =============================================================================
// Factory function
// =============================================================================

std::unique_ptr<Slide> createSlide(const SlideConfig& config,
                                   [[maybe_unused]] Context* ctx,
                                   [[maybe_unused]] Window* window,
                                   ResourceManager& resources) {
    switch (config.type) {
        case SlideType::Shader:
            return std::make_unique<ShaderSlide>(config, resources);

#ifdef MGFX_HAS_JS
        case SlideType::JavaScript:
            return std::make_unique<JavaScriptSlide>(config, ctx, window, resources);
#endif

#ifdef MGFX_HAS_MARKDOWN
        case SlideType::Markdown:
            return std::make_unique<MarkdownSlide>(config, resources);
#endif

        case SlideType::Image:
            return std::make_unique<ImageSlide>(config, resources);

        default:
            std::fprintf(stderr, "Unsupported slide type: %s\n",
                        slideTypeToString(config.type));
            return nullptr;
    }
}

}  // namespace mgfx
