#pragma once

/**
 * @file showcase_slides.h
 * @brief Concrete slide type implementations
 */

#include "showcase_slide.h"

#include <mgfx/mgfx_shader.h>
#include <mgfx/mgfx_resources.h>

#ifdef MGFX_HAS_JS
#include <mgfx/mgfx_js.h>
#include <mgfx/mgfx_canvas.h>
#endif

#ifdef MGFX_HAS_MARKDOWN
#include <mgfx/mgfx_markdown.h>
#endif

#include "include/core/SkImage.h"
#include "include/core/SkRefCnt.h"

#include <chrono>
#include <memory>

namespace mgfx {

/**
 * @brief Shader slide - renders SkSL runtime shaders
 *
 * Supports standard uniforms (iTime, iResolution, iMouse) plus custom uniforms
 * defined in the slide configuration.
 */
class ShaderSlide : public Slide {
public:
    ShaderSlide(const SlideConfig& config, ResourceManager& resources);

    void render(SkCanvas* canvas, float localTime, float alpha,
               float width, float height) override;

private:
    RuntimeShader shader_;
    ResourceManager& resources_;
};

#ifdef MGFX_HAS_JS
/**
 * @brief JavaScript slide - runs JS Canvas2D scripts
 *
 * Creates a fresh JsContext for each slide activation, allowing scripts
 * to use the full Canvas2D API with requestAnimationFrame support.
 */
class JavaScriptSlide : public Slide {
public:
    JavaScriptSlide(const SlideConfig& config, Context* ctx, Window* window,
                   ResourceManager& resources);
    ~JavaScriptSlide() override;

    void onEnter(float globalTime) override;
    void onExit() override;
    void render(SkCanvas* canvas, float localTime, float alpha,
               float width, float height) override;
    bool onEvent(const Event& event) override;

private:
    Context* ctx_;
    Window* window_;
    ResourceManager& resources_;
    std::unique_ptr<JsContext> jsCtx_;
    std::chrono::steady_clock::time_point startTime_;
};
#endif

#ifdef MGFX_HAS_MARKDOWN
/**
 * @brief Markdown slide - renders rich text content
 *
 * Uses MarkdownRenderer for CommonMark-compliant text rendering with
 * customizable themes.
 */
class MarkdownSlide : public Slide {
public:
    MarkdownSlide(const SlideConfig& config, ResourceManager& resources);

    void onEnter(float globalTime) override;
    void render(SkCanvas* canvas, float localTime, float alpha,
               float width, float height) override;

private:
    ResourceManager& resources_;
    std::unique_ptr<MarkdownRenderer> renderer_;
    std::vector<MarkdownBlock> blocks_;
    std::string markdownContent_;
    float lastWidth_ = 0;
};
#endif

/**
 * @brief Image slide - displays static images
 *
 * Supports contain, cover, and fill scaling modes for flexible image presentation.
 */
class ImageSlide : public Slide {
public:
    ImageSlide(const SlideConfig& config, ResourceManager& resources);

    void render(SkCanvas* canvas, float localTime, float alpha,
               float width, float height) override;

private:
    ResourceManager& resources_;
    sk_sp<SkImage> image_;
};

}  // namespace mgfx
