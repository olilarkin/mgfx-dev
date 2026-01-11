#pragma once

#include "mgfx.h"

class SkCanvas;
class SkImage;

// Demonstrates various Skia SkImageFilters (backdrop filters)
// Reference: https://api.skia.org/classSkImageFilters.html
class BackdropDemo {
public:
    explicit BackdropDemo(mgfx::Context& ctx);
    ~BackdropDemo();

    // Non-copyable
    BackdropDemo(const BackdropDemo&) = delete;
    BackdropDemo& operator=(const BackdropDemo&) = delete;

    void onRender(SkCanvas* canvas);
    void onEvent(const mgfx::Event& event);
    bool shouldClose() const { return shouldClose_; }

    // Filter parameters accessible for ImGui
    float blurSigma = 8.0f;
    float shadowOffsetX = 8.0f;
    float shadowOffsetY = 8.0f;
    float shadowBlur = 12.0f;
    float saturation = 0.0f;  // 0 = grayscale, 1 = normal
    float brightness = 0.2f;
    float contrast = 1.5f;
    float dilateRadius = 4.0f;
    float erodeRadius = 4.0f;
    float displaceScale = 30.0f;
    float lightZ = 200.0f;
    float lightIntensity = 1.0f;
    int selectedFilter = 0;
    bool animateBackground = true;

private:
    void drawBackground(SkCanvas* canvas, float width, float height);
    void drawFilterPanel(SkCanvas* canvas, const char* title, int filterIndex,
                         float x, float y, float w, float h);

    mgfx::Window* window_;
    bool shouldClose_ = false;
    float animationTime_ = 0.0f;
    sk_sp<SkImage> noiseImage_;
};
