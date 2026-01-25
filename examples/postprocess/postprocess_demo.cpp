#define _USE_MATH_DEFINES
#include "postprocess_demo.h"
#include "include/core/SkCanvas.h"
#include "include/core/SkPaint.h"
#include "include/core/SkFont.h"
#include <SDL3/SDL_keycode.h>
#include <algorithm>
#include <cmath>

#ifdef MGFX_HAS_IMGUI
#include <imgui.h>
#endif

PostProcessDemo::PostProcessDemo(mgfx::Context& ctx)
    : ctx_(ctx), window_(ctx.windows()[0])
{
    // Create post-process pipeline
    pipeline_ = mgfx::PostProcessPipeline::Create(
        window_->device(),
        window_->queue(),
        window_->pixelWidth(),
        window_->pixelHeight(),
        window_->surfaceFormat()
    );

    // Attach pipeline to window
    window_->setPostProcessPipeline(pipeline_.get());

    // Initialize effects (all disabled initially)
    initEffects();

    // Set up Skia render callback
    window_->setSkiaRenderCallback([this](SkCanvas* canvas) {
        onRender(canvas);
    });

    // Set up event callback
    window_->setEventCallback([this](const mgfx::Event& event) {
        onEvent(event);
    });
}

PostProcessDemo::~PostProcessDemo() {
    // Detach pipeline before destruction (only if window is still valid)
    // Window may have been destroyed when user closed the window during ctx.run()
    auto& windows = ctx_.windows();
    if (std::find(windows.begin(), windows.end(), window_) != windows.end()) {
        window_->setPostProcessPipeline(nullptr);
    }
}

void PostProcessDemo::initEffects() {
    // Add all available effects (disabled by default)
    std::vector<std::string> effectNames = {
        "vignette", "pixelate", "chromatic", "colorgrade",
        "crt", "filmgrain", "bloom"
    };

    for (const auto& name : effectNames) {
        auto effect = mgfx::createEffect(name);
        if (effect) {
            effect->setEnabled(false);
            effectStates_.push_back({false, name});
            pipeline_->addEffect(std::move(effect));
        }
    }

    // Enable vignette by default for visual interest
    if (auto* vignette = pipeline_->getEffect("vignette")) {
        vignette->setEnabled(true);
        effectStates_[0].enabled = true;
    }
}

void PostProcessDemo::drawScene(SkCanvas* canvas) {
    int w = window_->pixelWidth();
    int h = window_->pixelHeight();

    // Draw gradient background
    SkPaint bgPaint;
    for (int y = 0; y < h; y += 4) {
        float t = static_cast<float>(y) / static_cast<float>(h);
        uint8_t r = static_cast<uint8_t>(20 + 30 * t);
        uint8_t g = static_cast<uint8_t>(30 + 40 * t);
        uint8_t b = static_cast<uint8_t>(60 + 60 * t);
        bgPaint.setColor(SkColorSetARGB(255, r, g, b));
        canvas->drawRect(SkRect::MakeXYWH(0, static_cast<float>(y), static_cast<float>(w), 4), bgPaint);
    }

    // Draw animated shapes
    float t = animationTime_;
    SkPaint paint;
    paint.setAntiAlias(true);

    // Rotating squares
    for (int i = 0; i < 5; i++) {
        float angle = t * 0.5f + static_cast<float>(i) * static_cast<float>(M_PI) * 0.4f;
        float x = static_cast<float>(w) * 0.5f + cosf(angle) * static_cast<float>(w) * 0.2f;
        float y = static_cast<float>(h) * 0.5f + sinf(angle) * static_cast<float>(h) * 0.2f;
        float size = 40 + 20 * sinf(t + static_cast<float>(i));

        canvas->save();
        canvas->translate(x, y);
        canvas->rotate(angle * 180.0f / static_cast<float>(M_PI));

        // Glow effect (bright colors for bloom to catch)
        uint8_t hue = static_cast<uint8_t>((i * 51 + static_cast<int>(t * 20)) % 256);
        paint.setColor(SkColorSetARGB(255,
            static_cast<U8CPU>(128 + 127 * sinf(hue * 0.0245f)),
            static_cast<U8CPU>(128 + 127 * sinf(hue * 0.0245f + 2.094f)),
            static_cast<U8CPU>(128 + 127 * sinf(hue * 0.0245f + 4.189f))));
        canvas->drawRect(SkRect::MakeXYWH(-size/2, -size/2, size, size), paint);

        canvas->restore();
    }

    // Bright circles (good for bloom testing)
    for (int i = 0; i < 8; i++) {
        float angle = t * 0.3f + static_cast<float>(i) * static_cast<float>(M_PI) * 0.25f;
        float radius = static_cast<float>(w) * 0.3f + sinf(t * 0.7f + static_cast<float>(i)) * static_cast<float>(w) * 0.1f;
        float x = static_cast<float>(w) * 0.5f + cosf(angle) * radius;
        float y = static_cast<float>(h) * 0.5f + sinf(angle) * radius;

        // Bright white/yellow for bloom
        paint.setColor(SkColorSetARGB(200, 255, 255, 200));
        canvas->drawCircle(x, y, 15 + 5 * sinf(t * 2 + static_cast<float>(i)), paint);
    }

    // Central pulsing circle (very bright for bloom)
    paint.setColor(SK_ColorWHITE);
    float starSize = 30 + 20 * sinf(t * 1.5f);
    canvas->drawCircle(static_cast<float>(w) * 0.5f, static_cast<float>(h) * 0.5f, starSize, paint);

    // Smaller orbiting bright dots
    for (int i = 0; i < 6; i++) {
        float angle = t * 0.8f + static_cast<float>(i) * static_cast<float>(M_PI) / 3.0f;
        float orbitRadius = starSize * 1.5f;
        float px = static_cast<float>(w) * 0.5f + cosf(angle) * orbitRadius;
        float py = static_cast<float>(h) * 0.5f + sinf(angle) * orbitRadius;
        canvas->drawCircle(px, py, 8, paint);
    }

    // Draw scanlines reference grid (useful for CRT effect testing)
    paint.setColor(SkColorSetARGB(30, 255, 255, 255));
    paint.setStrokeWidth(1);
    paint.setStyle(SkPaint::kStroke_Style);
    for (int x = 100; x < w; x += 100) {
        canvas->drawLine(static_cast<SkScalar>(x), 0, static_cast<SkScalar>(x), static_cast<SkScalar>(h), paint);
    }
    for (int y = 100; y < h; y += 100) {
        canvas->drawLine(0, static_cast<SkScalar>(y), static_cast<SkScalar>(w), static_cast<SkScalar>(y), paint);
    }
    paint.setStyle(SkPaint::kFill_Style);

    // Title text - use actual pixel/logical ratio for Windows DPI virtualization
    float displayScale = window_->displayScale();
    float actualRatio = static_cast<float>(window_->pixelWidth()) / window_->width();
    float scale = (actualRatio > 1.01f) ? displayScale : 1.0f;
    SkFont font;
    font.setSize(24 * scale);
    paint.setColor(SK_ColorWHITE);
    canvas->drawString("Post-Processing Demo", 20, 40, font, paint);
}

void PostProcessDemo::onRender(SkCanvas* canvas) {
    // Update animation time
    if (animateScene_) {
        animationTime_ += 1.0f / 60.0f * sceneSpeed_;
    }

    // Update post-process time for effects that use it
    window_->setPostProcessTime(animationTime_);

    // Draw the scene
    drawScene(canvas);
}

void PostProcessDemo::onEvent(const mgfx::Event& event) {
    if (event.type == mgfx::Event::Type::WindowCloseRequested) {
        shouldClose_ = true;
    } else if (event.type == mgfx::Event::Type::KeyDown) {
        auto keycode = event.key.keycode;

        // Number keys toggle effects
        if (keycode >= static_cast<int32_t>(SDLK_1) && keycode <= static_cast<int32_t>(SDLK_7)) {
            size_t idx = static_cast<size_t>(keycode - static_cast<int32_t>(SDLK_1));
            if (idx < effectStates_.size()) {
                effectStates_[idx].enabled = !effectStates_[idx].enabled;
                if (auto* effect = pipeline_->getEffect(effectStates_[idx].name)) {
                    effect->setEnabled(effectStates_[idx].enabled);
                }
            }
        }
        // Space toggles entire pipeline
        else if (keycode == SDLK_SPACE) {
            pipeline_->setEnabled(!pipeline_->isEnabled());
        }
        // P toggles animation
        else if (keycode == SDLK_P) {
            animateScene_ = !animateScene_;
        }
    }
}

#ifdef MGFX_HAS_IMGUI
void PostProcessDemo::onImGui() {
    ImGui::Begin("Post-Processing Controls");

    ImGui::Text("FPS: %.1f", ImGui::GetIO().Framerate);
    ImGui::Separator();

    // Master enable
    bool pipelineEnabled = pipeline_->isEnabled();
    if (ImGui::Checkbox("Enable Post-Processing (Space)", &pipelineEnabled)) {
        pipeline_->setEnabled(pipelineEnabled);
    }
    ImGui::Separator();

    // Scene controls
    ImGui::Checkbox("Animate Scene (P)", &animateScene_);
    ImGui::SliderFloat("Animation Speed", &sceneSpeed_, 0.1f, 3.0f);
    ImGui::Separator();

    // Effect toggles and parameters
    ImGui::Text("Effects (toggle with 1-7):");

    // Vignette
    if (ImGui::CollapsingHeader("1. Vignette")) {
        if (auto* effect = static_cast<mgfx::VignetteEffect*>(pipeline_->getEffect("vignette"))) {
            bool enabled = effect->isEnabled();
            if (ImGui::Checkbox("Enable##vignette", &enabled)) {
                effect->setEnabled(enabled);
                effectStates_[0].enabled = enabled;
            }
            if (ImGui::SliderFloat("Intensity##vig", &effect->intensity, 0.0f, 1.0f)) {
                effect->setFloat("intensity", effect->intensity);
            }
            if (ImGui::SliderFloat("Radius##vig", &effect->radius, 0.0f, 1.0f)) {
                effect->setFloat("radius", effect->radius);
            }
            if (ImGui::SliderFloat("Softness##vig", &effect->softness, 0.0f, 1.0f)) {
                effect->setFloat("softness", effect->softness);
            }
        }
    }

    // Pixelate
    if (ImGui::CollapsingHeader("2. Pixelate")) {
        if (auto* effect = static_cast<mgfx::PixelateEffect*>(pipeline_->getEffect("pixelate"))) {
            bool enabled = effect->isEnabled();
            if (ImGui::Checkbox("Enable##pixelate", &enabled)) {
                effect->setEnabled(enabled);
                effectStates_[1].enabled = enabled;
            }
            if (ImGui::SliderFloat("Pixel Size", &effect->pixelSize, 1.0f, 32.0f)) {
                effect->setFloat("pixelSize", effect->pixelSize);
            }
        }
    }

    // Chromatic Aberration
    if (ImGui::CollapsingHeader("3. Chromatic Aberration")) {
        if (auto* effect = static_cast<mgfx::ChromaticAberrationEffect*>(pipeline_->getEffect("chromatic"))) {
            bool enabled = effect->isEnabled();
            if (ImGui::Checkbox("Enable##chromatic", &enabled)) {
                effect->setEnabled(enabled);
                effectStates_[2].enabled = enabled;
            }
            if (ImGui::SliderFloat("Amount", &effect->amount, 0.0f, 0.05f)) {
                effect->setFloat("amount", effect->amount);
            }
            float angleDeg = effect->angle * 180.0f / static_cast<float>(M_PI);
            if (ImGui::SliderFloat("Angle", &angleDeg, 0.0f, 360.0f)) {
                effect->angle = angleDeg * static_cast<float>(M_PI) / 180.0f;
                effect->setFloat("angle", effect->angle);
            }
        }
    }

    // Color Grade
    if (ImGui::CollapsingHeader("4. Color Grade")) {
        if (auto* effect = static_cast<mgfx::ColorGradeEffect*>(pipeline_->getEffect("colorgrade"))) {
            bool enabled = effect->isEnabled();
            if (ImGui::Checkbox("Enable##colorgrade", &enabled)) {
                effect->setEnabled(enabled);
                effectStates_[3].enabled = enabled;
            }
            if (ImGui::SliderFloat("Saturation", &effect->saturation, 0.0f, 2.0f)) {
                effect->setFloat("saturation", effect->saturation);
            }
            if (ImGui::SliderFloat("Contrast", &effect->contrast, 0.5f, 2.0f)) {
                effect->setFloat("contrast", effect->contrast);
            }
            if (ImGui::SliderFloat("Brightness", &effect->brightness, -1.0f, 1.0f)) {
                effect->setFloat("brightness", effect->brightness);
            }
            if (ImGui::SliderFloat("Gamma", &effect->gamma, 0.5f, 2.0f)) {
                effect->setFloat("gamma", effect->gamma);
            }
            if (ImGui::SliderFloat("Temperature", &effect->temperature, -1.0f, 1.0f)) {
                effect->setFloat("temperature", effect->temperature);
            }
        }
    }

    // CRT
    if (ImGui::CollapsingHeader("5. CRT")) {
        if (auto* effect = static_cast<mgfx::CRTEffect*>(pipeline_->getEffect("crt"))) {
            bool enabled = effect->isEnabled();
            if (ImGui::Checkbox("Enable##crt", &enabled)) {
                effect->setEnabled(enabled);
                effectStates_[4].enabled = enabled;
            }
            if (ImGui::SliderFloat("Scanlines", &effect->scanlineIntensity, 0.0f, 1.0f)) {
                effect->setFloat("scanlineIntensity", effect->scanlineIntensity);
            }
            if (ImGui::SliderFloat("Curvature", &effect->curvature, 0.0f, 0.1f)) {
                effect->setFloat("curvature", effect->curvature);
            }
            if (ImGui::SliderFloat("Chromatic##crt", &effect->chromaticAberration, 0.0f, 0.02f)) {
                effect->setFloat("chromaticAberration", effect->chromaticAberration);
            }
            if (ImGui::SliderFloat("Vignette##crt", &effect->vignetteIntensity, 0.0f, 1.0f)) {
                effect->setFloat("vignetteIntensity", effect->vignetteIntensity);
            }
            if (ImGui::SliderFloat("Flicker", &effect->flickerIntensity, 0.0f, 0.1f)) {
                effect->setFloat("flickerIntensity", effect->flickerIntensity);
            }
            if (ImGui::SliderFloat("Noise##crt", &effect->noiseIntensity, 0.0f, 0.2f)) {
                effect->setFloat("noiseIntensity", effect->noiseIntensity);
            }
        }
    }

    // Film Grain
    if (ImGui::CollapsingHeader("6. Film Grain")) {
        if (auto* effect = static_cast<mgfx::FilmGrainEffect*>(pipeline_->getEffect("filmgrain"))) {
            bool enabled = effect->isEnabled();
            if (ImGui::Checkbox("Enable##filmgrain", &enabled)) {
                effect->setEnabled(enabled);
                effectStates_[5].enabled = enabled;
            }
            if (ImGui::SliderFloat("Intensity##grain", &effect->intensity, 0.0f, 0.5f)) {
                effect->setFloat("intensity", effect->intensity);
            }
            if (ImGui::SliderFloat("Speed##grain", &effect->speed, 1.0f, 30.0f)) {
                effect->setFloat("speed", effect->speed);
            }
            if (ImGui::Checkbox("Colored Grain", &effect->colored)) {
                effect->setFloat("colored", effect->colored ? 1.0f : 0.0f);
            }
        }
    }

    // Bloom
    if (ImGui::CollapsingHeader("7. Bloom")) {
        if (auto* effect = static_cast<mgfx::BloomPostEffect*>(pipeline_->getEffect("bloom"))) {
            bool enabled = effect->isEnabled();
            if (ImGui::Checkbox("Enable##bloom", &enabled)) {
                effect->setEnabled(enabled);
                effectStates_[6].enabled = enabled;
            }
            if (ImGui::SliderFloat("Threshold", &effect->threshold, 0.0f, 1.0f)) {
                effect->setFloat("threshold", effect->threshold);
            }
            if (ImGui::SliderFloat("Intensity##bloom", &effect->intensity, 0.0f, 3.0f)) {
                effect->setFloat("intensity", effect->intensity);
            }
            if (ImGui::SliderInt("Blur Passes", &effect->blurPasses, 1, 8)) {
                effect->setInt("blurPasses", effect->blurPasses);
            }
        }
    }

    ImGui::End();
}
#endif
