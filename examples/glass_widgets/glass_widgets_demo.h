#pragma once

#include <mgfx/mgfx.h>
#include <mgfx/mgfx_widget.h>
#include <mgfx/mgfx_widget_context.h>
#include <mgfx/mgfx_controls.h>
#include <mgfx/mgfx_controls_vector.h>
#include <mgfx/mgfx_shader.h>
#include "include/core/SkShader.h"
#include "include/core/SkImage.h"

namespace mgfx {
class Canvas2D;
}

// ─────────────────────────────────────────────────────────────────────────────
// JellyGlassKnob - Shader-based glass effect knob
// ─────────────────────────────────────────────────────────────────────────────

class JellyGlassKnob : public mgfx::VectorMixin<mgfx::KnobBase> {
public:
    explicit JellyGlassKnob(const mgfx::Rect& bounds, int paramIdx = kNoParameter);

    void draw(mgfx::Canvas2D& canvas) override;

    // Set the background shader for the glass effect
    void setBackgroundShader(sk_sp<SkShader> shader) { backgroundShader_ = std::move(shader); }

    // Set blur intensity (default: 2.0)
    void setBlurIntensity(float blur) { blurIntensity_ = blur; }

    // Set arc color
    void setArcColor(uint32_t color) { mStyle.fgColor = color; }

    // Override mouse events for hover/press animation
    bool onMouseDown(float x, float y, mgfx::MouseButton btn, mgfx::Modifiers mods) override;
    bool onMouseUp(float x, float y, mgfx::MouseButton btn, mgfx::Modifiers mods) override;
    void onMouseEnter() override;
    void onMouseLeave() override;

private:
    void updateAnimation();
    void drawGlassEffect(mgfx::Canvas2D& canvas);
    void drawArcIndicator(mgfx::Canvas2D& canvas);
    void drawPointerIndicator(mgfx::Canvas2D& canvas);

    mgfx::RuntimeShader glassShader_;
    sk_sp<SkShader> backgroundShader_;
    float blurIntensity_ = 2.0f;

    // Animation state
    float pressAmount_ = 0.0f;
    float pressTarget_ = 0.0f;
    float hoverAmount_ = 0.0f;
    float hoverTarget_ = 0.0f;
};

// ─────────────────────────────────────────────────────────────────────────────
// JellyGlassSlider - Shader-based glass effect slider
// ─────────────────────────────────────────────────────────────────────────────

class JellyGlassSlider : public mgfx::VectorMixin<mgfx::SliderBase> {
public:
    explicit JellyGlassSlider(const mgfx::Rect& bounds, int paramIdx = kNoParameter);

    void draw(mgfx::Canvas2D& canvas) override;

    void setBackgroundShader(sk_sp<SkShader> shader) { backgroundShader_ = std::move(shader); }
    void setTrackColor(uint32_t color) { trackColor_ = color; }
    void setHandleColor(uint32_t color) { mStyle.fgColor = color; }

    // Update animation (call each frame)
    void updateAnimation();

    // Override mouse events for hover/press animation
    bool onMouseDown(float x, float y, mgfx::MouseButton btn, mgfx::Modifiers mods) override;
    bool onMouseUp(float x, float y, mgfx::MouseButton btn, mgfx::Modifiers mods) override;
    void onMouseEnter() override;
    void onMouseLeave() override;

private:
    void drawGlassTrack(mgfx::Canvas2D& canvas);
    void drawGlassHandle(mgfx::Canvas2D& canvas);

    mgfx::RuntimeShader trackShader_;
    mgfx::RuntimeShader handleShader_;
    sk_sp<SkShader> backgroundShader_;
    uint32_t trackColor_ = 0x60FFFFFF;

    // Animation state
    float pressAmount_ = 0.0f;
    float pressTarget_ = 0.0f;
    float hoverAmount_ = 0.0f;
    float hoverTarget_ = 0.0f;
};

// ─────────────────────────────────────────────────────────────────────────────
// JellyGlassSwitch - iOS-style animated toggle switch
// ─────────────────────────────────────────────────────────────────────────────

class JellyGlassSwitch : public mgfx::VectorMixin<mgfx::SwitchBase> {
public:
    explicit JellyGlassSwitch(const mgfx::Rect& bounds, int paramIdx = kNoParameter);

    void draw(mgfx::Canvas2D& canvas) override;

    void setBackgroundShader(sk_sp<SkShader> shader) { backgroundShader_ = std::move(shader); }

    // Override for animation
    bool onMouseDown(float x, float y, mgfx::MouseButton btn, mgfx::Modifiers mods) override;
    bool onMouseUp(float x, float y, mgfx::MouseButton btn, mgfx::Modifiers mods) override;
    void onMouseEnter() override;
    void onMouseLeave() override;

private:
    void updateAnimation();
    void drawGlassTrack(mgfx::Canvas2D& canvas);
    void drawGlassThumb(mgfx::Canvas2D& canvas);

    mgfx::RuntimeShader trackShader_;
    mgfx::RuntimeShader thumbShader_;
    sk_sp<SkShader> backgroundShader_;

    // Animation state
    float thumbPosition_ = 0.0f;   // 0 = off (left), 1 = on (right)
    float pressAmount_ = 0.0f;
    float pressTarget_ = 0.0f;
    float hoverAmount_ = 0.0f;
    float hoverTarget_ = 0.0f;
};

// ─────────────────────────────────────────────────────────────────────────────
// JellyGlassButton - Squidgey momentary button with press animation
// ─────────────────────────────────────────────────────────────────────────────

class JellyGlassButton : public mgfx::VectorMixin<mgfx::ButtonBase> {
public:
    explicit JellyGlassButton(const mgfx::Rect& bounds);

    void draw(mgfx::Canvas2D& canvas) override;

    void setBackgroundShader(sk_sp<SkShader> shader) { backgroundShader_ = std::move(shader); }

    // Set the button label
    void setLabel(const std::string& label) { label_ = label; }

    // Ensure button is focusable
    bool isFocusable() const override { return !isDisabled() && !isHidden(); }

    // Override for animation
    bool onMouseDown(float x, float y, mgfx::MouseButton btn, mgfx::Modifiers mods) override;
    bool onMouseUp(float x, float y, mgfx::MouseButton btn, mgfx::Modifiers mods) override;
    void onMouseEnter() override;
    void onMouseLeave() override;
    bool onKeyDown(mgfx::WidgetKey key, mgfx::Modifiers mods) override;
    bool onKeyUp(mgfx::WidgetKey key, mgfx::Modifiers mods) override;

private:
    void updateAnimation();
    void drawGlassBody(mgfx::Canvas2D& canvas);

    mgfx::RuntimeShader buttonShader_;
    sk_sp<SkShader> backgroundShader_;
    std::string label_;

    // Animation state
    float pressAmount_ = 0.0f;
    float pressTarget_ = 0.0f;
    float hoverAmount_ = 0.0f;
    float hoverTarget_ = 0.0f;
};

// ─────────────────────────────────────────────────────────────────────────────
// GlassWidgetsDemo - Demo with glass widgets
// ─────────────────────────────────────────────────────────────────────────────

class GlassWidgetsDemo {
public:
    explicit GlassWidgetsDemo(mgfx::Context& ctx);
    ~GlassWidgetsDemo();

    // Non-copyable
    GlassWidgetsDemo(const GlassWidgetsDemo&) = delete;
    GlassWidgetsDemo& operator=(const GlassWidgetsDemo&) = delete;

    // Access widget context for --list-widgets
    mgfx::WidgetContext* widgetContext() { return widgetContext_.get(); }

private:
    void onRender(SkCanvas* canvas);
    void onEvent(const mgfx::Event& event);
    void createWidgets();
    void createBackgroundShader();
    void drawAboutPopup(SkCanvas* canvas, float w, float h);

    mgfx::Window* window_;
    std::unique_ptr<mgfx::WidgetContext> widgetContext_;

    // Animated background for glass effect - multiple shader options
    std::vector<mgfx::RuntimeShader> backgroundShaders_;
    std::vector<std::string> shaderNames_;
    int currentShaderIndex_ = 0;
    sk_sp<SkShader> backgroundShader_;
    float time_ = 0.0f;

    // Knobs
    JellyGlassKnob* knob1_ = nullptr;
    JellyGlassKnob* knob2_ = nullptr;
    JellyGlassKnob* knob3_ = nullptr;

    // Slider
    JellyGlassSlider* slider_ = nullptr;

    // Switches
    JellyGlassSwitch* switch1_ = nullptr;
    JellyGlassSwitch* switch2_ = nullptr;

    // Button
    JellyGlassButton* button_ = nullptr;

    // Control values
    double value1_ = 0.25;
    double value2_ = 0.5;
    double value3_ = 0.75;
    double sliderValue_ = 0.5;
    bool switch1Value_ = true;
    bool switch2Value_ = false;

    // About popup
    mgfx::RuntimeShader panelShader_;
    bool showAbout_ = false;
    float aboutOpacity_ = 0.0f;
    float aboutOpacityTarget_ = 0.0f;
};
