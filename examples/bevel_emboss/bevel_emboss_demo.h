#pragma once

#include "mgfx.h"
#include "mgfx_shader.h"

#include "include/core/SkRefCnt.h"

class SkCanvas;
class SkImage;
class SkShader;

// Bevel/emboss style types
enum class BevelStyle {
    OuterBevel = 0,  // Bevel on outer edges
    InnerBevel = 1,  // Bevel on inner edges
    Emboss = 2,      // Standard emboss effect
    Pillow = 3       // Pillow emboss (inverted at edges)
};

class BevelEmbossDemo {
public:
    explicit BevelEmbossDemo(mgfx::Context& ctx);
    ~BevelEmbossDemo();

    // Non-copyable
    BevelEmbossDemo(const BevelEmbossDemo&) = delete;
    BevelEmbossDemo& operator=(const BevelEmbossDemo&) = delete;

    void onRender(SkCanvas* canvas);
    void onEvent(const mgfx::Event& event);
    bool shouldClose() const { return shouldClose_; }

    // Parameter accessors for ImGui
    BevelStyle& style() { return style_; }
    float& lightAngle() { return lightAngle_; }
    float& lightAltitude() { return lightAltitude_; }
    float& depth() { return depth_; }
    float& size() { return size_; }
    float& soften() { return soften_; }
    float& highlightOpacity() { return highlightOpacity_; }
    float& shadowOpacity() { return shadowOpacity_; }

private:
    void createSourceImage(SkCanvas* canvas);
    void compileShaders();
    void nextStyle();
    void prevStyle();

    mgfx::Window* window_;
    bool shouldClose_ = false;
    float animationTime_ = 0.0f;

    // Bevel/emboss parameters
    BevelStyle style_ = BevelStyle::Emboss;
    float lightAngle_ = 135.0f;      // Light angle in degrees (135 = top-left)
    float lightAltitude_ = 30.0f;    // Light elevation in degrees
    float depth_ = 3.0f;             // Bevel depth multiplier
    float size_ = 5.0f;              // Sample radius
    float soften_ = 0.0f;            // Softness (0-1)
    float highlightOpacity_ = 0.75f;
    float shadowOpacity_ = 0.75f;

    // Runtime shader for bevel/emboss effect
    mgfx::RuntimeShader bevelShader_;
    std::string shaderError_;

    // Source content rendered to offscreen surface
    sk_sp<SkImage> sourceImage_;
    sk_sp<SkShader> sourceShader_;

    // Mouse tracking
    float mouseX_ = 0.0f;
    float mouseY_ = 0.0f;
    bool isDragging_ = false;
};
