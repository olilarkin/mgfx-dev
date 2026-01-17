#include "glass_widgets_demo.h"
#include "mgfx_canvas.h"
#include "mgfx_theme.h"

#include "include/core/SkCanvas.h"
#include "include/core/SkPaint.h"
#include "include/core/SkRect.h"
#include "include/core/SkPath.h"
#include "include/effects/SkGradientShader.h"
#include "include/gpu/graphite/Image.h"

#include <SDL3/SDL_keycode.h>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace fs = std::filesystem;

// ─────────────────────────────────────────────────────────────────────────────
// JellyGlassKnob Implementation
// ─────────────────────────────────────────────────────────────────────────────

JellyGlassKnob::JellyGlassKnob(const mgfx::Rect& bounds, int paramIdx)
    : VectorMixin<mgfx::KnobBase>(bounds, paramIdx) {

    // Load the glass shader from file
    fs::path shaderPath = fs::path(__FILE__).parent_path() / "shaders" / "jelly_glass_knob.sksl";

    std::ifstream file(shaderPath);
    if (file) {
        std::stringstream buffer;
        buffer << file.rdbuf();
        std::string source = buffer.str();

        auto result = mgfx::RuntimeShader::MakeShader(source);
        if (result.ok()) {
            glassShader_ = std::move(*result);
        } else {
            printf("Failed to compile jelly_glass_knob.sksl: %s\n", result.error.c_str());
        }
    } else {
        printf("Failed to load shader: %s\n", shaderPath.string().c_str());
    }

    // Default style
    mStyle.drawFrame = false;
    mStyle.bgColor = 0x00000000;  // Transparent - glass effect provides background
}

void JellyGlassKnob::draw(mgfx::Canvas2D& canvas) {
    updateAnimation();
    // Draw layers in order
    drawGlassEffect(canvas);
    drawArcIndicator(canvas);
    drawPointerIndicator(canvas);
}

void JellyGlassKnob::updateAnimation() {
    const float pressSpeed = 0.18f;
    const float hoverSpeed = 0.12f;

    // Animate press
    if (pressAmount_ < pressTarget_) {
        pressAmount_ = std::min(pressAmount_ + pressSpeed, pressTarget_);
    } else if (pressAmount_ > pressTarget_) {
        pressAmount_ = std::max(pressAmount_ - pressSpeed * 0.6f, pressTarget_);
    }

    // Animate hover (slower, subtler)
    if (hoverAmount_ < hoverTarget_) {
        hoverAmount_ = std::min(hoverAmount_ + hoverSpeed, hoverTarget_);
    } else if (hoverAmount_ > hoverTarget_) {
        hoverAmount_ = std::max(hoverAmount_ - hoverSpeed * 0.5f, hoverTarget_);
    }
}

bool JellyGlassKnob::onMouseDown(float x, float y, mgfx::MouseButton btn, mgfx::Modifiers mods) {
    pressTarget_ = 1.0f;
    setDirty();
    return KnobBase::onMouseDown(x, y, btn, mods);
}

bool JellyGlassKnob::onMouseUp(float x, float y, mgfx::MouseButton btn, mgfx::Modifiers mods) {
    pressTarget_ = 0.0f;
    setDirty();
    return KnobBase::onMouseUp(x, y, btn, mods);
}

void JellyGlassKnob::onMouseEnter() {
    hoverTarget_ = 1.0f;
    setDirty();
    KnobBase::onMouseEnter();
}

void JellyGlassKnob::onMouseLeave() {
    hoverTarget_ = 0.0f;
    setDirty();
    KnobBase::onMouseLeave();
}

void JellyGlassKnob::drawGlassEffect(mgfx::Canvas2D& canvas) {
    if (!glassShader_.isValid() || !backgroundShader_) {
        // Fallback: draw a simple circle
        mgfx::Rect r = bounds();
        float cx = r.midX();
        float cy = r.midY();
        float radius = std::min(r.width(), r.height()) * 0.5f - 8.f;

        canvas.setFillStyle(0x80404040);
        canvas.beginPath();
        canvas.arc(cx, cy, radius, 0, 2.f * 3.14159f, false);
        canvas.fill();
        return;
    }

    SkCanvas* skCanvas = canvas.skCanvas();
    if (!skCanvas) return;

    mgfx::Rect r = bounds();
    float cx = r.midX();
    float cy = r.midY();
    float radius = std::min(r.width(), r.height()) * 0.5f - 8.f;  // Leave room for arc

    // Get pixel scale for HiDPI displays
    float scale = 1.0f;
    SkMatrix ctm = skCanvas->getTotalMatrix();
    scale = ctm.getScaleX();

    // Resolution for shader (use window-relative coordinates)
    float windowWidth = skCanvas->imageInfo().width() / scale;
    float windowHeight = skCanvas->imageInfo().height() / scale;

    // Set up uniforms
    mgfx::UniformData uniforms;
    uniforms.set("iResolution", windowWidth, windowHeight);
    uniforms.set("iCenter", cx, cy);
    uniforms.set("iRadius", radius);
    uniforms.set("blurIntensity", blurIntensity_);
    uniforms.set("iPress", pressAmount_);
    uniforms.set("iHover", hoverAmount_);

    // Create shader with background as child
    std::unordered_map<std::string, sk_sp<SkShader>> children;
    children["iChannel0"] = backgroundShader_;

    auto shader = glassShader_.makeShader(uniforms, children);
    if (!shader) {
        printf("Failed to create glass shader\n");
        return;
    }

    // Draw a circle with the glass shader (grows on interaction)
    SkPaint paint;
    paint.setShader(shader);
    paint.setAntiAlias(true);

    float interact = hoverAmount_ * 0.4f + pressAmount_ * 0.6f;
    float drawRadius = radius * (1.0f + interact * 0.08f);
    skCanvas->drawCircle(cx, cy, drawRadius, paint);
}

void JellyGlassKnob::drawArcIndicator(mgfx::Canvas2D& canvas) {
    mgfx::Rect r = bounds();
    float cx = r.midX();
    float cy = r.midY();
    float knobRadius = std::min(r.width(), r.height()) * 0.5f - 8.f;
    float arcRadius = knobRadius + 6.f;  // Arc sits outside the glass knob

    // Arc angles: 7 o'clock (225) to 5 o'clock (495) = 270 degree sweep
    float startAngle = mStyle.knobAngleStart;  // 225 degrees
    float endAngle = mStyle.knobAngleEnd;      // 495 degrees

    float trackThickness = 4.0f;

    // Draw background track (dimmed)
    canvas.setStrokeStyle(0x40FFFFFF);
    canvas.setLineWidth(trackThickness);
    canvas.setLineCap(mgfx::LineCap::Round);

    float startRad = (startAngle - 90.f) * 3.14159f / 180.f;
    float endRad = (endAngle - 90.f) * 3.14159f / 180.f;

    canvas.beginPath();
    canvas.arc(cx, cy, arcRadius, startRad, endRad, false);
    canvas.stroke();

    // Draw value arc
    if (value() > 0.001) {
        float valueAngle = startAngle + static_cast<float>(value()) * (endAngle - startAngle);
        float valueRad = (valueAngle - 90.f) * 3.14159f / 180.f;

        canvas.setStrokeStyle(mStyle.fgColor);
        canvas.beginPath();
        canvas.arc(cx, cy, arcRadius, startRad, valueRad, false);
        canvas.stroke();
    }
}

void JellyGlassKnob::drawPointerIndicator(mgfx::Canvas2D& canvas) {
    mgfx::Rect r = bounds();
    float cx = r.midX();
    float cy = r.midY();
    float radius = std::min(r.width(), r.height()) * 0.5f - 8.f;

    // Calculate pointer angle based on value
    float startAngle = mStyle.knobAngleStart;
    float endAngle = mStyle.knobAngleEnd;
    float angle = startAngle + static_cast<float>(value()) * (endAngle - startAngle);
    float rad = (angle - 90.f) * 3.14159f / 180.f;

    // Pointer from 30% to 85% of radius (within the glass)
    float innerR = radius * 0.3f;
    float outerR = radius * 0.85f;

    float x1 = cx + std::cos(rad) * innerR;
    float y1 = cy + std::sin(rad) * innerR;
    float x2 = cx + std::cos(rad) * outerR;
    float y2 = cy + std::sin(rad) * outerR;

    // Draw pointer with white glow effect
    canvas.setStrokeStyle(0xFFFFFFFF);
    canvas.setLineWidth(3.0f);
    canvas.setLineCap(mgfx::LineCap::Round);
    canvas.beginPath();
    canvas.moveTo(x1, y1);
    canvas.lineTo(x2, y2);
    canvas.stroke();

    // Draw focus ring when focused
    if (isFocused()) {
        float focusRadius = radius + 12.f;  // Outside the arc indicator
        canvas.setStrokeStyle(0xFFFFFFFF);
        canvas.setLineWidth(2.f);
        canvas.beginPath();
        canvas.arc(cx, cy, focusRadius, 0, 2.f * 3.14159f, false);
        canvas.stroke();
    }
}

// ─────────────────────────────────────────────────────────────────────────────
// JellyGlassSlider Implementation
// ─────────────────────────────────────────────────────────────────────────────

JellyGlassSlider::JellyGlassSlider(const mgfx::Rect& bounds, int paramIdx)
    : VectorMixin<mgfx::SliderBase>(bounds, paramIdx) {

    // Load the track shader
    fs::path trackPath = fs::path(__FILE__).parent_path() / "shaders" / "glass_track.sksl";
    std::ifstream trackFile(trackPath);
    if (trackFile) {
        std::stringstream buffer;
        buffer << trackFile.rdbuf();
        auto result = mgfx::RuntimeShader::MakeShader(buffer.str());
        if (result.ok()) {
            trackShader_ = std::move(*result);
        } else {
            printf("Failed to compile glass_track.sksl: %s\n", result.error.c_str());
        }
    }

    // Load the handle shader
    fs::path handlePath = fs::path(__FILE__).parent_path() / "shaders" / "glass_handle.sksl";
    std::ifstream handleFile(handlePath);
    if (handleFile) {
        std::stringstream buffer;
        buffer << handleFile.rdbuf();
        auto result = mgfx::RuntimeShader::MakeShader(buffer.str());
        if (result.ok()) {
            handleShader_ = std::move(*result);
        } else {
            printf("Failed to compile glass_handle.sksl: %s\n", result.error.c_str());
        }
    }

    // Configure slider
    setDirection(Direction::Horizontal);
    setHandleSize(36.0f);
    mStyle.drawFrame = false;
}

void JellyGlassSlider::draw(mgfx::Canvas2D& canvas) {
    updateAnimation();
    drawGlassTrack(canvas);
    drawGlassHandle(canvas);
}

void JellyGlassSlider::updateAnimation() {
    const float pressSpeed = 0.18f;
    const float hoverSpeed = 0.12f;

    // Animate press
    if (pressAmount_ < pressTarget_) {
        pressAmount_ = std::min(pressAmount_ + pressSpeed, pressTarget_);
    } else if (pressAmount_ > pressTarget_) {
        pressAmount_ = std::max(pressAmount_ - pressSpeed * 0.6f, pressTarget_);
    }

    // Animate hover (slower, subtler)
    if (hoverAmount_ < hoverTarget_) {
        hoverAmount_ = std::min(hoverAmount_ + hoverSpeed, hoverTarget_);
    } else if (hoverAmount_ > hoverTarget_) {
        hoverAmount_ = std::max(hoverAmount_ - hoverSpeed * 0.5f, hoverTarget_);
    }
}

bool JellyGlassSlider::onMouseDown(float x, float y, mgfx::MouseButton btn, mgfx::Modifiers mods) {
    pressTarget_ = 1.0f;
    setDirty();
    return SliderBase::onMouseDown(x, y, btn, mods);
}

bool JellyGlassSlider::onMouseUp(float x, float y, mgfx::MouseButton btn, mgfx::Modifiers mods) {
    pressTarget_ = 0.0f;
    setDirty();
    return SliderBase::onMouseUp(x, y, btn, mods);
}

void JellyGlassSlider::onMouseEnter() {
    hoverTarget_ = 1.0f;
    setDirty();
    SliderBase::onMouseEnter();
}

void JellyGlassSlider::onMouseLeave() {
    hoverTarget_ = 0.0f;
    setDirty();
    SliderBase::onMouseLeave();
}

void JellyGlassSlider::drawGlassTrack(mgfx::Canvas2D& canvas) {
    if (!trackShader_.isValid() || !backgroundShader_) {
        // Fallback
        mgfx::Rect r = bounds();
        float trackHeight = 12.0f;
        float trackY = r.midY() - trackHeight / 2.0f;
        canvas.setFillStyle(0x40FFFFFF);
        canvas.beginPath();
        canvas.roundRect(r.left, trackY, r.width(), trackHeight, trackHeight / 2.0f);
        canvas.fill();
        return;
    }

    SkCanvas* skCanvas = canvas.skCanvas();
    if (!skCanvas) return;

    mgfx::Rect r = bounds();
    float trackHeight = 16.0f;
    float trackY = r.midY() - trackHeight / 2.0f;
    float cornerRadius = trackHeight / 2.0f;

    float windowWidth = static_cast<float>(skCanvas->imageInfo().width());
    float windowHeight = static_cast<float>(skCanvas->imageInfo().height());
    float scale = skCanvas->getTotalMatrix().getScaleX();
    windowWidth /= scale;
    windowHeight /= scale;

    mgfx::UniformData uniforms;
    uniforms.set("iResolution", windowWidth, windowHeight);
    uniforms.set("iRect", r.left, trackY, r.width(), trackHeight);
    uniforms.set("iRadius", cornerRadius);

    std::unordered_map<std::string, sk_sp<SkShader>> children;
    children["iChannel0"] = backgroundShader_;

    auto shader = trackShader_.makeShader(uniforms, children);
    if (shader) {
        SkPaint paint;
        paint.setShader(shader);
        paint.setAntiAlias(true);

        SkRect trackRect = SkRect::MakeXYWH(r.left, trackY, r.width(), trackHeight);
        skCanvas->drawRoundRect(trackRect, cornerRadius, cornerRadius, paint);
    }
}

void JellyGlassSlider::drawGlassHandle(mgfx::Canvas2D& canvas) {
    if (!handleShader_.isValid() || !backgroundShader_) {
        // Fallback
        mgfx::Rect hb = handleBounds();
        float cx = hb.midX();
        float cy = hb.midY();
        float radius = std::min(hb.width(), hb.height()) / 2.0f;
        canvas.setFillStyle(0xFFFFFFFF);
        canvas.beginPath();
        canvas.arc(cx, cy, radius, 0, 2.f * 3.14159f, false);
        canvas.fill();
        return;
    }

    SkCanvas* skCanvas = canvas.skCanvas();
    if (!skCanvas) return;

    mgfx::Rect hb = handleBounds();
    float cx = hb.midX();
    float cy = hb.midY();
    float radius = std::min(hb.width(), hb.height()) / 2.0f;

    float windowWidth = static_cast<float>(skCanvas->imageInfo().width());
    float windowHeight = static_cast<float>(skCanvas->imageInfo().height());
    float scale = skCanvas->getTotalMatrix().getScaleX();
    windowWidth /= scale;
    windowHeight /= scale;

    mgfx::UniformData uniforms;
    uniforms.set("iResolution", windowWidth, windowHeight);
    uniforms.set("iCenter", cx, cy);
    uniforms.set("iRadius", radius);
    uniforms.set("iPress", pressAmount_);
    uniforms.set("iHover", hoverAmount_);

    std::unordered_map<std::string, sk_sp<SkShader>> children;
    children["iChannel0"] = backgroundShader_;

    auto shader = handleShader_.makeShader(uniforms, children);
    if (shader) {
        SkPaint paint;
        paint.setShader(shader);
        paint.setAntiAlias(true);
        // Draw larger on interaction to account for growth
        float interact = hoverAmount_ * 0.5f + pressAmount_ * 0.5f;
        float drawRadius = radius * (1.0f + interact * 0.15f);
        skCanvas->drawCircle(cx, cy, drawRadius, paint);
    }

    // Draw focus ring when focused
    if (isFocused()) {
        float focusRadius = radius + 5.f;
        canvas.setStrokeStyle(0xFFFFFFFF);
        canvas.setLineWidth(2.f);
        canvas.beginPath();
        canvas.arc(cx, cy, focusRadius, 0, 2.f * 3.14159f, false);
        canvas.stroke();
    }
}

// ─────────────────────────────────────────────────────────────────────────────
// JellyGlassSwitch Implementation
// ─────────────────────────────────────────────────────────────────────────────

JellyGlassSwitch::JellyGlassSwitch(const mgfx::Rect& bounds, int paramIdx)
    : VectorMixin<mgfx::SwitchBase>(bounds, paramIdx) {

    // Load the track shader
    fs::path trackPath = fs::path(__FILE__).parent_path() / "shaders" / "glass_switch_track.sksl";
    std::ifstream trackFile(trackPath);
    if (trackFile) {
        std::stringstream buffer;
        buffer << trackFile.rdbuf();
        auto result = mgfx::RuntimeShader::MakeShader(buffer.str());
        if (result.ok()) {
            trackShader_ = std::move(*result);
        } else {
            printf("Failed to compile glass_switch_track.sksl: %s\n", result.error.c_str());
        }
    }

    // Load the thumb shader (reuse handle shader)
    fs::path thumbPath = fs::path(__FILE__).parent_path() / "shaders" / "glass_handle.sksl";
    std::ifstream thumbFile(thumbPath);
    if (thumbFile) {
        std::stringstream buffer;
        buffer << thumbFile.rdbuf();
        auto result = mgfx::RuntimeShader::MakeShader(buffer.str());
        if (result.ok()) {
            thumbShader_ = std::move(*result);
        } else {
            printf("Failed to compile glass_handle.sksl for switch: %s\n", result.error.c_str());
        }
    }

    // Initialize thumb position based on initial value
    thumbPosition_ = static_cast<float>(value());

    mStyle.drawFrame = false;
}

void JellyGlassSwitch::draw(mgfx::Canvas2D& canvas) {
    updateAnimation();
    drawGlassTrack(canvas);
    drawGlassThumb(canvas);
}

void JellyGlassSwitch::updateAnimation() {
    const float pressSpeed = 0.18f;
    const float hoverSpeed = 0.12f;
    const float thumbSpeed = 0.15f;

    // Animate press
    if (pressAmount_ < pressTarget_) {
        pressAmount_ = std::min(pressAmount_ + pressSpeed, pressTarget_);
    } else if (pressAmount_ > pressTarget_) {
        pressAmount_ = std::max(pressAmount_ - pressSpeed * 0.6f, pressTarget_);
    }

    // Animate hover
    if (hoverAmount_ < hoverTarget_) {
        hoverAmount_ = std::min(hoverAmount_ + hoverSpeed, hoverTarget_);
    } else if (hoverAmount_ > hoverTarget_) {
        hoverAmount_ = std::max(hoverAmount_ - hoverSpeed * 0.5f, hoverTarget_);
    }

    // Animate thumb position toward value
    float targetPos = static_cast<float>(value());
    if (thumbPosition_ < targetPos) {
        thumbPosition_ = std::min(thumbPosition_ + thumbSpeed, targetPos);
    } else if (thumbPosition_ > targetPos) {
        thumbPosition_ = std::max(thumbPosition_ - thumbSpeed, targetPos);
    }
}

bool JellyGlassSwitch::onMouseDown(float x, float y, mgfx::MouseButton btn, mgfx::Modifiers mods) {
    pressTarget_ = 1.0f;
    setDirty();
    return SwitchBase::onMouseDown(x, y, btn, mods);
}

bool JellyGlassSwitch::onMouseUp(float x, float y, mgfx::MouseButton btn, mgfx::Modifiers mods) {
    pressTarget_ = 0.0f;
    setDirty();
    return SwitchBase::onMouseUp(x, y, btn, mods);
}

void JellyGlassSwitch::onMouseEnter() {
    hoverTarget_ = 1.0f;
    setDirty();
    SwitchBase::onMouseEnter();
}

void JellyGlassSwitch::onMouseLeave() {
    hoverTarget_ = 0.0f;
    setDirty();
    SwitchBase::onMouseLeave();
}

void JellyGlassSwitch::drawGlassTrack(mgfx::Canvas2D& canvas) {
    if (!trackShader_.isValid() || !backgroundShader_) {
        // Fallback: simple rounded rect
        mgfx::Rect r = bounds();
        float cornerRadius = r.height() / 2.0f;
        uint32_t color = (value() > 0.5) ? 0xFF34C759 : 0xFF787880;
        canvas.setFillStyle(color);
        canvas.beginPath();
        canvas.roundRect(r.left, r.top, r.width(), r.height(), cornerRadius);
        canvas.fill();
        return;
    }

    SkCanvas* skCanvas = canvas.skCanvas();
    if (!skCanvas) return;

    mgfx::Rect r = bounds();
    float cornerRadius = r.height() / 2.0f;

    float windowWidth = static_cast<float>(skCanvas->imageInfo().width());
    float windowHeight = static_cast<float>(skCanvas->imageInfo().height());
    float scale = skCanvas->getTotalMatrix().getScaleX();
    windowWidth /= scale;
    windowHeight /= scale;

    mgfx::UniformData uniforms;
    uniforms.set("iResolution", windowWidth, windowHeight);
    uniforms.set("iRect", r.left, r.top, r.width(), r.height());
    uniforms.set("iRadius", cornerRadius);
    uniforms.set("iOn", thumbPosition_);
    uniforms.set("iHover", hoverAmount_);
    uniforms.set("iPress", pressAmount_);

    std::unordered_map<std::string, sk_sp<SkShader>> children;
    children["iChannel0"] = backgroundShader_;

    auto shader = trackShader_.makeShader(uniforms, children);
    if (shader) {
        SkPaint paint;
        paint.setShader(shader);
        paint.setAntiAlias(true);

        SkRect trackRect = SkRect::MakeXYWH(r.left, r.top, r.width(), r.height());
        skCanvas->drawRoundRect(trackRect, cornerRadius, cornerRadius, paint);
    }
}

void JellyGlassSwitch::drawGlassThumb(mgfx::Canvas2D& canvas) {
    if (!thumbShader_.isValid() || !backgroundShader_) {
        // Fallback: simple circle
        mgfx::Rect r = bounds();
        float thumbRadius = (r.height() - 4.0f) / 2.0f;
        float thumbX = r.left + thumbRadius + 2.0f +
                       thumbPosition_ * (r.width() - thumbRadius * 2.0f - 4.0f);
        float thumbY = r.midY();

        canvas.setFillStyle(0xFFFFFFFF);
        canvas.beginPath();
        canvas.arc(thumbX, thumbY, thumbRadius, 0, 2.f * 3.14159f, false);
        canvas.fill();
        return;
    }

    SkCanvas* skCanvas = canvas.skCanvas();
    if (!skCanvas) return;

    mgfx::Rect r = bounds();
    float thumbRadius = (r.height() - 4.0f) / 2.0f;
    float padding = 2.0f;

    // Calculate thumb center position (animated)
    float minX = r.left + thumbRadius + padding;
    float maxX = r.right - thumbRadius - padding;
    float cx = minX + thumbPosition_ * (maxX - minX);
    float cy = r.midY();

    // Thumb grows slightly when pressed
    float interact = hoverAmount_ * 0.5f + pressAmount_ * 0.5f;
    float drawRadius = thumbRadius * (1.0f + interact * 0.1f);

    float windowWidth = static_cast<float>(skCanvas->imageInfo().width());
    float windowHeight = static_cast<float>(skCanvas->imageInfo().height());
    float scale = skCanvas->getTotalMatrix().getScaleX();
    windowWidth /= scale;
    windowHeight /= scale;

    mgfx::UniformData uniforms;
    uniforms.set("iResolution", windowWidth, windowHeight);
    uniforms.set("iCenter", cx, cy);
    uniforms.set("iRadius", thumbRadius);
    uniforms.set("iPress", pressAmount_);
    uniforms.set("iHover", hoverAmount_);

    std::unordered_map<std::string, sk_sp<SkShader>> children;
    children["iChannel0"] = backgroundShader_;

    auto shader = thumbShader_.makeShader(uniforms, children);
    if (shader) {
        SkPaint paint;
        paint.setShader(shader);
        paint.setAntiAlias(true);
        skCanvas->drawCircle(cx, cy, drawRadius, paint);
    }

    // Draw focus ring around the whole switch when focused
    if (isFocused()) {
        mgfx::Rect focusRect = r.padded(-3.f);
        float cornerRadius = r.height() / 2.0f + 3.f;
        canvas.setStrokeStyle(0xFFFFFFFF);
        canvas.setLineWidth(2.f);
        canvas.beginPath();
        canvas.roundRect(focusRect.left, focusRect.top, focusRect.width(), focusRect.height(), cornerRadius);
        canvas.stroke();
    }
}

// ─────────────────────────────────────────────────────────────────────────────
// JellyGlassButton Implementation
// ─────────────────────────────────────────────────────────────────────────────

JellyGlassButton::JellyGlassButton(const mgfx::Rect& bounds)
    : VectorMixin<mgfx::ButtonBase>(bounds) {

    // Load the button shader
    fs::path buttonPath = fs::path(__FILE__).parent_path() / "shaders" / "glass_button.sksl";
    std::ifstream buttonFile(buttonPath);
    if (buttonFile) {
        std::stringstream buffer;
        buffer << buttonFile.rdbuf();
        auto result = mgfx::RuntimeShader::MakeShader(buffer.str());
        if (result.ok()) {
            buttonShader_ = std::move(*result);
        } else {
            printf("Failed to compile glass_button.sksl: %s\n", result.error.c_str());
        }
    }

    mStyle.drawFrame = false;
}

void JellyGlassButton::draw(mgfx::Canvas2D& canvas) {
    updateAnimation();
    drawGlassBody(canvas);
}

void JellyGlassButton::updateAnimation() {
    const float pressSpeed = 0.25f;   // Fast squish on press
    const float releaseSpeed = 0.12f; // Slower bounce-back release
    const float hoverSpeed = 0.15f;

    // Animate press with different speeds for press vs release
    if (pressAmount_ < pressTarget_) {
        pressAmount_ = std::min(pressAmount_ + pressSpeed, pressTarget_);
    } else if (pressAmount_ > pressTarget_) {
        // Bounce-back effect on release
        float overshoot = pressAmount_ - pressTarget_;
        pressAmount_ = std::max(pressAmount_ - releaseSpeed * (1.0f + overshoot), pressTarget_);
    }

    // Animate hover
    if (hoverAmount_ < hoverTarget_) {
        hoverAmount_ = std::min(hoverAmount_ + hoverSpeed, hoverTarget_);
    } else if (hoverAmount_ > hoverTarget_) {
        hoverAmount_ = std::max(hoverAmount_ - hoverSpeed * 0.6f, hoverTarget_);
    }

    // Keep animating while values are changing
    if (pressAmount_ != pressTarget_ || hoverAmount_ != hoverTarget_) {
        setDirty();
    }
}

bool JellyGlassButton::onMouseDown(float x, float y, mgfx::MouseButton btn, mgfx::Modifiers mods) {
    pressTarget_ = 1.0f;
    setDirty();
    return ButtonBase::onMouseDown(x, y, btn, mods);
}

bool JellyGlassButton::onMouseUp(float x, float y, mgfx::MouseButton btn, mgfx::Modifiers mods) {
    pressTarget_ = 0.0f;
    setDirty();
    return ButtonBase::onMouseUp(x, y, btn, mods);
}

void JellyGlassButton::onMouseEnter() {
    hoverTarget_ = 1.0f;
    setDirty();
    ButtonBase::onMouseEnter();
}

void JellyGlassButton::onMouseLeave() {
    hoverTarget_ = 0.0f;
    setDirty();
    ButtonBase::onMouseLeave();
}

bool JellyGlassButton::onKeyDown(mgfx::WidgetKey key, mgfx::Modifiers mods) {
    if (key == mgfx::WidgetKey::Space || key == mgfx::WidgetKey::Enter) {
        pressTarget_ = 1.0f;
        setDirty();
    }
    return ButtonBase::onKeyDown(key, mods);
}

bool JellyGlassButton::onKeyUp(mgfx::WidgetKey key, mgfx::Modifiers mods) {
    if (key == mgfx::WidgetKey::Space || key == mgfx::WidgetKey::Enter) {
        pressTarget_ = 0.0f;
        setDirty();
    }
    return ButtonBase::onKeyUp(key, mods);
}

void JellyGlassButton::drawGlassBody(mgfx::Canvas2D& canvas) {
    if (!buttonShader_.isValid() || !backgroundShader_) {
        // Fallback: simple rounded rect
        mgfx::Rect r = bounds();
        float cornerRadius = std::min(r.width(), r.height()) * 0.25f;

        // Apply squish effect in fallback too
        float squish = 1.0f - pressAmount_ * 0.08f;
        float cx = r.midX();
        float cy = r.midY();
        float hw = r.width() * 0.5f * squish;
        float hh = r.height() * 0.5f * squish;

        canvas.setFillStyle(0x80FFFFFF);
        canvas.beginPath();
        canvas.roundRect(cx - hw, cy - hh, hw * 2, hh * 2, cornerRadius * squish);
        canvas.fill();

        // Draw label
        if (!label_.empty()) {
            canvas.setFillStyle(0xFFFFFFFF);
            canvas.setTextAlign(mgfx::TextAlign::Center);
            canvas.setFont("bold 14px sans-serif");
            canvas.fillText(label_.c_str(), cx, cy + 5);
        }
        return;
    }

    SkCanvas* skCanvas = canvas.skCanvas();
    if (!skCanvas) return;

    mgfx::Rect r = bounds();
    float cornerRadius = std::min(r.width(), r.height()) * 0.25f;

    float windowWidth = static_cast<float>(skCanvas->imageInfo().width());
    float windowHeight = static_cast<float>(skCanvas->imageInfo().height());
    float scale = skCanvas->getTotalMatrix().getScaleX();
    windowWidth /= scale;
    windowHeight /= scale;

    mgfx::UniformData uniforms;
    uniforms.set("iResolution", windowWidth, windowHeight);
    uniforms.set("iRect", r.left, r.top, r.width(), r.height());
    uniforms.set("iRadius", cornerRadius);
    uniforms.set("iPress", pressAmount_);
    uniforms.set("iHover", hoverAmount_);

    std::unordered_map<std::string, sk_sp<SkShader>> children;
    children["iChannel0"] = backgroundShader_;

    auto shader = buttonShader_.makeShader(uniforms, children);
    if (shader) {
        SkPaint paint;
        paint.setShader(shader);
        paint.setAntiAlias(true);
        skCanvas->drawRoundRect(
            SkRect::MakeXYWH(r.left, r.top, r.width(), r.height()),
            cornerRadius, cornerRadius, paint
        );
    }

    // Draw label centered
    if (!label_.empty()) {
        // Label scales with squish
        float labelScale = 1.0f - pressAmount_ * 0.05f;
        canvas.save();

        float cx = r.midX();
        float cy = r.midY();
        canvas.translate(cx, cy);
        canvas.scale(labelScale, labelScale);
        canvas.translate(-cx, -cy);

        canvas.setFillStyle(0xFFFFFFFF);
        canvas.setTextAlign(mgfx::TextAlign::Center);
        canvas.setFont("bold 14px sans-serif");
        canvas.fillText(label_.c_str(), cx, cy + 5);

        canvas.restore();
    }

    // Draw focus ring when focused
    if (isFocused()) {
        mgfx::Rect focusRect = r.padded(-3.f);
        canvas.setStrokeStyle(0xFFFFFFFF);
        canvas.setLineWidth(2.f);
        canvas.beginPath();
        canvas.roundRect(focusRect.left, focusRect.top, focusRect.width(), focusRect.height(), cornerRadius + 3.f);
        canvas.stroke();
    }
}

// ─────────────────────────────────────────────────────────────────────────────
// GlassWidgetsDemo Implementation
// ─────────────────────────────────────────────────────────────────────────────

// Layout constants
namespace {
    constexpr float kKnobSize = 100.0f;
    constexpr float kKnobSpacing = 40.0f;
    constexpr float kSliderWidth = 280.0f;
    constexpr float kSliderHeight = 40.0f;
    constexpr float kSwitchWidth = 56.0f;
    constexpr float kSwitchHeight = 32.0f;
    constexpr float kButtonWidth = 100.0f;
    constexpr float kButtonHeight = 40.0f;
}

GlassWidgetsDemo::GlassWidgetsDemo(mgfx::Context& ctx)
    : window_(ctx.windows()[0]) {

#ifdef MGFX_HAS_GRAPHITE
    // Create widget context
    widgetContext_ = std::make_unique<mgfx::WidgetContext>(window_);

    // Create the background shader first
    createBackgroundShader();

    // Load the glass panel shader for about popup
    fs::path panelPath = fs::path(__FILE__).parent_path() / "shaders" / "glass_panel.sksl";
    std::ifstream panelFile(panelPath);
    if (panelFile) {
        std::stringstream buffer;
        buffer << panelFile.rdbuf();
        auto result = mgfx::RuntimeShader::MakeShader(buffer.str());
        if (result.ok()) {
            panelShader_ = std::move(*result);
        } else {
            printf("Failed to compile glass_panel.sksl: %s\n", result.error.c_str());
        }
    }

    // Create the widget tree
    createWidgets();

    // Set up Skia render callback
    window_->setSkiaRenderCallback([this](SkCanvas* canvas) {
        onRender(canvas);
    });
#endif

    // Set up event callback
    window_->setEventCallback([this](const mgfx::Event& event) {
        onEvent(event);
    });
}

GlassWidgetsDemo::~GlassWidgetsDemo() = default;

void GlassWidgetsDemo::createBackgroundShader() {
    // Define multiple background shader options
    struct ShaderDef {
        const char* name;
        const char* source;
    };

    std::vector<ShaderDef> shaderDefs = {
        // 1. Subtle Plasma (original, muted)
        {"Subtle Plasma", R"(
            uniform float2 iResolution;
            uniform float iTime;
            vec4 main(vec2 fragCoord) {
                float time = iTime * 0.5;
                vec2 uv = (fragCoord.xy / iResolution.xx - 0.5) * 6.0;
                float i0 = 1.0, i1 = 1.0, i2 = 2.0, i4 = 1.0;
                for (int s = 0; s < 5; s++) {
                    vec2 r = vec2(cos(uv.y * i0 - i4 + time / i1), sin(uv.x * i0 - i4 + time / i1)) / i2;
                    r += vec2(-r.y, r.x) * 0.3;
                    uv.xy += r;
                    i0 *= 1.93; i1 *= 1.15; i2 *= 1.8; i4 += 0.05 + 0.1 * time * i1;
                }
                float red = sin(uv.x - time) * 0.15 + 0.2;
                float green = sin((uv.x + uv.y + sin(time * 0.5)) * 0.5) * 0.15 + 0.15;
                float blue = sin(uv.y + time) * 0.2 + 0.35;
                return vec4(red, green, blue, 1.0);
            }
        )"},

        // 2. Neon Plasma (vibrant)
        {"Neon Plasma", R"(
            uniform float iTime;
            uniform float2 iResolution;
            vec4 main(vec2 fragCoord) {
                vec2 p = -1.0 + 2.0 * fragCoord.xy / iResolution.xy;
                float x = p.x, y = p.y;
                float mov0 = x + y + cos(sin(iTime) * 2.0) * 100.0 + sin(x / 100.0) * 1000.0;
                float mov1 = y / 0.9 + iTime;
                float mov2 = x / 0.2;
                float c1 = abs(sin(mov1 + iTime) / 2.0 + mov2 / 2.0 - mov1 - mov2 + iTime);
                float c2 = abs(sin(c1 + sin(mov0 / 1000.0 + iTime) + sin(y / 40.0 + iTime) + sin((x + y) / 100.0) * 3.0));
                float c3 = abs(sin(c2 + cos(mov1 + mov2 + c2) + cos(mov2) + sin(x / 1000.0)));
                return vec4(c1 * 0.7, c2 * 0.7, c3 * 0.8, 1.0);
            }
        )"},

        // 3. Metaballs
        {"Metaballs", R"(
            uniform float2 iResolution;
            uniform float iTime;
            float smin(float a, float b, float k) {
                float h = clamp(0.5 + 0.5 * (b - a) / k, 0.0, 1.0);
                return mix(b, a, h) - k * h * (1.0 - h);
            }
            float sdCircle(vec2 p, vec2 center, float radius) {
                return length(p - center) - radius;
            }
            vec4 main(vec2 fragCoord) {
                vec2 uv = fragCoord / iResolution.xy;
                vec2 p = (fragCoord * 2.0 - iResolution.xy) / min(iResolution.x, iResolution.y);
                float t = iTime * 0.8;
                vec2 c1 = vec2(sin(t * 1.1) * 0.6, cos(t * 0.9) * 0.6);
                vec2 c2 = vec2(sin(t * 0.8 + 2.0) * 0.7, cos(t * 1.2 + 1.0) * 0.5);
                vec2 c3 = vec2(sin(t * 1.3 + 4.0) * 0.5, cos(t * 0.7 + 2.0) * 0.7);
                vec2 c4 = vec2(sin(t * 0.6 + 1.0) * 0.8, cos(t * 1.0 + 3.0) * 0.4);
                float d1 = sdCircle(p, c1, 0.3);
                float d2 = sdCircle(p, c2, 0.25);
                float d3 = sdCircle(p, c3, 0.35);
                float d4 = sdCircle(p, c4, 0.2);
                float k = 0.5;
                float d = smin(smin(smin(d1, d2, k), d3, k), d4, k);
                float pixelSize = 2.0 / min(iResolution.x, iResolution.y);
                float edge = smoothstep(pixelSize, -pixelSize, d);
                float glow = smoothstep(0.3, -0.1, d);
                vec3 col1 = vec3(0.1, 0.4, 0.8);
                vec3 col2 = vec3(0.8, 0.2, 0.5);
                vec3 col = mix(col1, col2, uv.y + sin(t) * 0.2);
                col = mix(vec3(0.05, 0.05, 0.1), col, glow);
                col = mix(col, vec3(1.0), edge * 0.3);
                return vec4(col, 1.0);
            }
        )"},

        // 4. Lava Flow
        {"Lava Flow", R"(
            uniform float2 iResolution;
            uniform float iTime;
            float noise(vec2 p) {
                return fract(sin(dot(p, vec2(12.9898, 78.233))) * 43758.5453);
            }
            float smoothNoise(vec2 p) {
                vec2 i = floor(p);
                vec2 f = fract(p);
                f = f * f * (3.0 - 2.0 * f);
                float a = noise(i);
                float b = noise(i + vec2(1.0, 0.0));
                float c = noise(i + vec2(0.0, 1.0));
                float d = noise(i + vec2(1.0, 1.0));
                return mix(mix(a, b, f.x), mix(c, d, f.x), f.y);
            }
            float fbm(vec2 p) {
                float v = 0.0;
                float a = 0.5;
                for (int i = 0; i < 5; i++) {
                    v += a * smoothNoise(p);
                    p *= 2.0;
                    a *= 0.5;
                }
                return v;
            }
            vec4 main(vec2 fragCoord) {
                vec2 uv = fragCoord / iResolution.xy;
                float t = iTime * 0.4;
                vec2 flow = vec2(t * 0.5, t * 0.3);
                float n1 = fbm(uv * 4.0 + flow);
                float n2 = fbm(uv * 6.0 - flow * 0.7);
                float n = n1 * 0.6 + n2 * 0.4;
                n = pow(n, 1.5);
                vec3 hot = vec3(1.0, 0.9, 0.3);
                vec3 warm = vec3(1.0, 0.4, 0.1);
                vec3 cool = vec3(0.3, 0.05, 0.02);
                vec3 dark = vec3(0.1, 0.02, 0.01);
                vec3 col;
                if (n > 0.6) col = mix(warm, hot, (n - 0.6) / 0.4);
                else if (n > 0.35) col = mix(cool, warm, (n - 0.35) / 0.25);
                else col = mix(dark, cool, n / 0.35);
                float glow = smoothstep(0.5, 0.8, n) * 0.3;
                col += vec3(1.0, 0.5, 0.1) * glow;
                return vec4(col, 1.0);
            }
        )"},

        // 5. Galaxy
        {"Galaxy", R"(
            uniform float2 iResolution;
            uniform float iTime;
            float hash(vec2 p) {
                return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453);
            }
            vec4 main(vec2 fragCoord) {
                vec2 uv = (fragCoord - 0.5 * iResolution.xy) / min(iResolution.x, iResolution.y);
                float t = iTime * 0.5;
                // Rotate the whole galaxy slowly
                float rot = t * 0.3;
                float c = cos(rot), s = sin(rot);
                uv = vec2(uv.x * c - uv.y * s, uv.x * s + uv.y * c);
                // Spiral arms
                float angle = atan(uv.y, uv.x);
                float radius = length(uv);
                float spiral = sin(angle * 3.0 - radius * 8.0 + t);
                spiral = spiral * 0.5 + 0.5;
                spiral *= exp(-radius * 2.0);
                // Pulsing core glow
                float corePulse = 1.0 + sin(t * 2.0) * 0.15;
                float core = exp(-radius * 5.0) * corePulse;
                // Stars with twinkling
                vec2 starUV = uv * 50.0;
                float stars = 0.0;
                for (int i = 0; i < 3; i++) {
                    vec2 gridPos = floor(starUV);
                    float h = hash(gridPos + float(i) * 100.0);
                    if (h > 0.97) {
                        vec2 starPos = gridPos + 0.5 + (hash(gridPos.yx) - 0.5) * 0.8;
                        float d = length(starUV - starPos);
                        float twinkle = sin(iTime * 3.0 + h * 100.0) * 0.4 + 0.6;
                        stars += smoothstep(0.3, 0.0, d) * twinkle;
                    }
                    starUV *= 1.5;
                }
                // Colors
                vec3 coreColor = vec3(1.0, 0.85, 0.6);
                vec3 armColor = vec3(0.5, 0.4, 0.9);
                vec3 bgColor = vec3(0.02, 0.02, 0.06);
                vec3 col = bgColor;
                col += armColor * spiral * 0.7;
                col += coreColor * core * 0.9;
                col += vec3(0.9, 0.95, 1.0) * stars * 0.6;
                return vec4(col, 1.0);
            }
        )"},

        // 6. Aurora
        {"Aurora", R"(
            uniform float2 iResolution;
            uniform float iTime;
            vec4 main(vec2 fragCoord) {
                vec2 uv = fragCoord / iResolution.xy;
                float t = iTime * 0.4;
                // Create flowing aurora bands
                float y = uv.y;
                float band1 = sin(uv.x * 3.0 + t + sin(uv.x * 5.0 + t * 0.5) * 0.5) * 0.15 + 0.5;
                float band2 = sin(uv.x * 4.0 - t * 0.7 + cos(uv.x * 3.0 + t) * 0.3) * 0.12 + 0.55;
                float band3 = sin(uv.x * 2.5 + t * 0.5 + sin(uv.x * 6.0 - t * 0.3) * 0.4) * 0.18 + 0.45;
                float glow1 = smoothstep(0.15, 0.0, abs(y - band1));
                float glow2 = smoothstep(0.12, 0.0, abs(y - band2));
                float glow3 = smoothstep(0.1, 0.0, abs(y - band3));
                vec3 green = vec3(0.1, 0.8, 0.3);
                vec3 cyan = vec3(0.1, 0.6, 0.8);
                vec3 purple = vec3(0.5, 0.2, 0.7);
                vec3 col = vec3(0.02, 0.02, 0.05);  // Dark sky
                col += green * glow1 * 0.6;
                col += cyan * glow2 * 0.5;
                col += purple * glow3 * 0.4;
                // Add subtle stars
                float stars = fract(sin(dot(floor(uv * 200.0), vec2(12.9898, 78.233))) * 43758.5453);
                col += vec3(stars > 0.998 ? 0.3 : 0.0);
                return vec4(col, 1.0);
            }
        )"},
    };

    // Compile all shaders
    for (const auto& def : shaderDefs) {
        auto result = mgfx::RuntimeShader::MakeShader(def.source);
        if (result.ok()) {
            backgroundShaders_.push_back(std::move(*result));
            shaderNames_.push_back(def.name);
        } else {
            printf("Failed to compile %s shader: %s\n", def.name, result.error.c_str());
        }
    }
}

void GlassWidgetsDemo::createWidgets() {
    auto* root = widgetContext_->root();

    // Get window dimensions
    float w = static_cast<float>(window_->width());
    float h = static_cast<float>(window_->height());

    // Calculate layout - 3 knobs centered horizontally, slider below
    float totalWidth = 3 * kKnobSize + 2 * kKnobSpacing;
    float startX = (w - totalWidth) / 2.f;
    float knobY = h * 0.3f - kKnobSize / 2.f;  // Upper third

    // Knob 1 - Cyan arc
    mgfx::Rect knob1Bounds(startX, knobY, startX + kKnobSize, knobY + kKnobSize);
    knob1_ = root->createChild<JellyGlassKnob>(knob1Bounds);
    knob1_->setValue(value1_);
    knob1_->setArcColor(0xFF00AAFF);  // Cyan
    knob1_->setBackgroundShader(backgroundShader_);
    knob1_->setName("knob-1");
    knob1_->setTag(1);
    knob1_->setActionFunc([this](mgfx::Widget* w) {
        value1_ = static_cast<JellyGlassKnob*>(w)->value();
    });

    // Knob 2 - Orange arc
    float knob2X = startX + kKnobSize + kKnobSpacing;
    mgfx::Rect knob2Bounds(knob2X, knobY, knob2X + kKnobSize, knobY + kKnobSize);
    knob2_ = root->createChild<JellyGlassKnob>(knob2Bounds);
    knob2_->setValue(value2_);
    knob2_->setArcColor(0xFFFF6600);  // Orange
    knob2_->setBackgroundShader(backgroundShader_);
    knob2_->setName("knob-2");
    knob2_->setTag(2);
    knob2_->setActionFunc([this](mgfx::Widget* w) {
        value2_ = static_cast<JellyGlassKnob*>(w)->value();
    });

    // Knob 3 - Green arc
    float knob3X = startX + 2 * (kKnobSize + kKnobSpacing);
    mgfx::Rect knob3Bounds(knob3X, knobY, knob3X + kKnobSize, knobY + kKnobSize);
    knob3_ = root->createChild<JellyGlassKnob>(knob3Bounds);
    knob3_->setValue(value3_);
    knob3_->setArcColor(0xFF00FF66);  // Green
    knob3_->setBackgroundShader(backgroundShader_);
    knob3_->setName("knob-3");
    knob3_->setTag(3);
    knob3_->setActionFunc([this](mgfx::Widget* w) {
        value3_ = static_cast<JellyGlassKnob*>(w)->value();
    });

    // Slider - centered below knobs
    float sliderX = (w - kSliderWidth) / 2.f;
    float sliderY = h * 0.58f - kSliderHeight / 2.f;
    mgfx::Rect sliderBounds(sliderX, sliderY, sliderX + kSliderWidth, sliderY + kSliderHeight);
    slider_ = root->createChild<JellyGlassSlider>(sliderBounds);
    slider_->setValue(sliderValue_);
    slider_->setBackgroundShader(backgroundShader_);
    slider_->setName("slider");
    slider_->setTag(4);
    slider_->setActionFunc([this](mgfx::Widget* w) {
        sliderValue_ = static_cast<JellyGlassSlider*>(w)->value();
    });

    // Switches - below slider, horizontally centered with labels
    float switchY = h * 0.78f - kSwitchHeight / 2.f;
    float switchSpacing = 100.0f;
    float switchTotalWidth = 2 * kSwitchWidth + switchSpacing;
    float switch1X = (w - switchTotalWidth) / 2.f;

    // Switch 1 (on by default)
    mgfx::Rect switch1Bounds(switch1X, switchY, switch1X + kSwitchWidth, switchY + kSwitchHeight);
    switch1_ = root->createChild<JellyGlassSwitch>(switch1Bounds);
    switch1_->setValue(switch1Value_ ? 1.0 : 0.0);
    switch1_->setBackgroundShader(backgroundShader_);
    switch1_->setName("switch-1");
    switch1_->setTag(5);
    switch1_->setActionFunc([this](mgfx::Widget* w) {
        switch1Value_ = static_cast<JellyGlassSwitch*>(w)->value() > 0.5;
    });

    // Switch 2 (off by default)
    float switch2X = switch1X + kSwitchWidth + switchSpacing;
    mgfx::Rect switch2Bounds(switch2X, switchY, switch2X + kSwitchWidth, switchY + kSwitchHeight);
    switch2_ = root->createChild<JellyGlassSwitch>(switch2Bounds);
    switch2_->setValue(switch2Value_ ? 1.0 : 0.0);
    switch2_->setBackgroundShader(backgroundShader_);
    switch2_->setName("switch-2");
    switch2_->setTag(6);
    switch2_->setActionFunc([this](mgfx::Widget* w) {
        switch2Value_ = static_cast<JellyGlassSwitch*>(w)->value() > 0.5;
    });

    // Button - centered below the switches
    float buttonX = (w - kButtonWidth) / 2.f;
    float buttonY = switchY + kSwitchHeight + 30.f;
    mgfx::Rect buttonBounds(buttonX, buttonY, buttonX + kButtonWidth, buttonY + kButtonHeight);
    button_ = root->createChild<JellyGlassButton>(buttonBounds);
    button_->setBackgroundShader(backgroundShader_);
    button_->setLabel("PRESS ME");
    button_->setName("button");
    button_->setTag(7);
    button_->setActionFunc([](mgfx::Widget*) {
        printf("Button pressed!\n");
    });

    // Set initial focus on first knob
    widgetContext_->setFocus(knob1_);
}

void GlassWidgetsDemo::onRender(SkCanvas* skCanvas) {
    // Apply display scale for HiDPI support
    // Use actual pixel/logical ratio to handle Windows DPI virtualization
    float displayScale = window_->displayScale();
    float actualRatio = static_cast<float>(window_->pixelWidth()) / window_->width();
    float scale = (actualRatio > 1.01f) ? displayScale : 1.0f;
    skCanvas->save();
    skCanvas->scale(scale, scale);

    float w = static_cast<float>(window_->width());
    float h = static_cast<float>(window_->height());

    // Update time for animation (slower for subtle effect)
    time_ += 0.005f;

    // Create animated background shader from current selection
    if (!backgroundShaders_.empty() && backgroundShaders_[currentShaderIndex_].isValid()) {
        mgfx::UniformData uniforms;
        uniforms.set("iResolution", w, h);
        uniforms.set("iTime", time_);
        backgroundShader_ = backgroundShaders_[currentShaderIndex_].makeShader(uniforms);

        // Update all controls with new animated background
        if (knob1_) knob1_->setBackgroundShader(backgroundShader_);
        if (knob2_) knob2_->setBackgroundShader(backgroundShader_);
        if (knob3_) knob3_->setBackgroundShader(backgroundShader_);
        if (slider_) slider_->setBackgroundShader(backgroundShader_);
        if (switch1_) switch1_->setBackgroundShader(backgroundShader_);
        if (switch2_) switch2_->setBackgroundShader(backgroundShader_);
        if (button_) button_->setBackgroundShader(backgroundShader_);
    }

    // Draw background
    if (backgroundShader_) {
        SkPaint bgPaint;
        bgPaint.setShader(backgroundShader_);
        skCanvas->drawRect(SkRect::MakeWH(w, h), bgPaint);
    } else {
        skCanvas->clear(SkColorSetRGB(30, 35, 45));
    }

    // Create Canvas2D wrapper for widget rendering
    mgfx::Canvas2D ctx(skCanvas);

    // Draw title
    ctx.setFillStyle(0xFFFFFFFF);
    ctx.setFont("bold 22px sans-serif");
    ctx.setTextAlign(mgfx::TextAlign::Center);
    ctx.fillText("Jelly Glass Controls", w / 2.f, 35);

    // Draw subtitle
    ctx.setFont("13px sans-serif");
    ctx.setFillStyle(0xAAFFFFFF);
    ctx.fillText("Shader-based liquid glass effect with refraction", w / 2.f, 55);

    // Draw value labels under each knob
    ctx.setFont("12px monospace");
    ctx.setFillStyle(0xFFFFFFFF);

    if (knob1_) {
        char buf[32];
        snprintf(buf, sizeof(buf), "%.0f%%", value1_ * 100);
        ctx.fillText(buf, knob1_->bounds().midX(), knob1_->bounds().bottom + 20);
    }
    if (knob2_) {
        char buf[32];
        snprintf(buf, sizeof(buf), "%.0f%%", value2_ * 100);
        ctx.fillText(buf, knob2_->bounds().midX(), knob2_->bounds().bottom + 20);
    }
    if (knob3_) {
        char buf[32];
        snprintf(buf, sizeof(buf), "%.0f%%", value3_ * 100);
        ctx.fillText(buf, knob3_->bounds().midX(), knob3_->bounds().bottom + 20);
    }

    // Draw slider value
    if (slider_) {
        char buf[32];
        snprintf(buf, sizeof(buf), "%.0f%%", sliderValue_ * 100);
        ctx.fillText(buf, slider_->bounds().midX(), slider_->bounds().bottom + 18);
    }

    // Draw switch labels
    if (switch1_) {
        ctx.fillText(switch1Value_ ? "ON" : "OFF",
                     switch1_->bounds().midX(), switch1_->bounds().bottom + 18);
    }
    if (switch2_) {
        ctx.fillText(switch2Value_ ? "ON" : "OFF",
                     switch2_->bounds().midX(), switch2_->bounds().bottom + 18);
    }

    // Draw all widgets
    if (widgetContext_) {
        widgetContext_->drawAll(ctx);
    }

    // Draw current shader name
    ctx.setFont("12px sans-serif");
    ctx.setFillStyle(0xAAFFFFFF);
    std::string shaderInfo = "Background: " + (shaderNames_.empty() ? "None" : shaderNames_[currentShaderIndex_]);
    ctx.setTextAlign(mgfx::TextAlign::Left);
    ctx.fillText(shaderInfo.c_str(), 15, h - 35);

    // Draw instructions at bottom
    ctx.setFont("11px sans-serif");
    ctx.setFillStyle(0x80FFFFFF);
    ctx.setTextAlign(mgfx::TextAlign::Center);
    ctx.fillText("[ ] or 1-6 to change background  |  Tab to focus  |  Arrow keys to adjust  |  ? for about", w / 2.f, h - 15);

    // Draw about popup on top of everything
    drawAboutPopup(skCanvas, w, h);

    // Restore canvas state
    skCanvas->restore();
}

void GlassWidgetsDemo::drawAboutPopup(SkCanvas* skCanvas, float w, float h) {
    // Animate opacity
    const float speed = 0.12f;
    if (aboutOpacity_ < aboutOpacityTarget_) {
        aboutOpacity_ = std::min(aboutOpacity_ + speed, aboutOpacityTarget_);
    } else if (aboutOpacity_ > aboutOpacityTarget_) {
        aboutOpacity_ = std::max(aboutOpacity_ - speed, aboutOpacityTarget_);
        if (aboutOpacity_ <= 0.0f) return;
    }
    if (aboutOpacity_ <= 0.0f) return;

    // Dim background
    SkPaint dimPaint;
    dimPaint.setColor(SkColorSetARGB(static_cast<int>(aboutOpacity_ * 120), 0, 0, 0));
    skCanvas->drawRect(SkRect::MakeWH(w, h), dimPaint);

    // Panel dimensions
    float panelW = 320.0f;
    float panelH = 200.0f;
    float panelX = (w - panelW) / 2.0f;
    float panelY = (h - panelH) / 2.0f;
    float cornerRadius = 20.0f;

    // Draw glass panel
    if (panelShader_.isValid() && backgroundShader_) {
        mgfx::UniformData uniforms;
        uniforms.set("iResolution", w, h);
        uniforms.set("iRect", panelX, panelY, panelW, panelH);
        uniforms.set("iRadius", cornerRadius);
        uniforms.set("iOpacity", aboutOpacity_);

        std::unordered_map<std::string, sk_sp<SkShader>> children;
        children["iChannel0"] = backgroundShader_;

        auto shader = panelShader_.makeShader(uniforms, children);
        if (shader) {
            SkPaint paint;
            paint.setShader(shader);
            paint.setAntiAlias(true);
            SkRect rect = SkRect::MakeXYWH(panelX, panelY, panelW, panelH);
            skCanvas->drawRoundRect(rect, cornerRadius, cornerRadius, paint);
        }
    }

    // Draw text content
    mgfx::Canvas2D ctx(skCanvas);
    int alpha = static_cast<int>(aboutOpacity_ * 255);

    ctx.setTextAlign(mgfx::TextAlign::Center);
    ctx.setFont("bold 20px sans-serif");
    ctx.setFillStyle((alpha << 24) | 0xFFFFFF);
    ctx.fillText("Jelly Glass Controls", w / 2.0f, panelY + 45);

    ctx.setFont("13px sans-serif");
    ctx.setFillStyle((alpha << 24) | 0xCCCCCC);
    ctx.fillText("Shader-based liquid glass UI demo", w / 2.0f, panelY + 75);
    ctx.fillText("demonstrating refraction, blur, and", w / 2.0f, panelY + 95);
    ctx.fillText("animated lighting effects.", w / 2.0f, panelY + 115);

    ctx.setFont("11px sans-serif");
    ctx.setFillStyle((alpha << 24) | 0x888888);
    ctx.fillText("Press Escape or click outside to close", w / 2.0f, panelY + panelH - 25);
}

// Helper to convert SDL keycodes to WidgetKey
namespace {
mgfx::WidgetKey sdlToWidgetKey(int32_t keycode) {
    switch (keycode) {
        case SDLK_TAB: return mgfx::WidgetKey::Tab;
        case SDLK_RETURN: return mgfx::WidgetKey::Enter;
        case SDLK_SPACE: return mgfx::WidgetKey::Space;
        case SDLK_ESCAPE: return mgfx::WidgetKey::Escape;
        case SDLK_UP: return mgfx::WidgetKey::Up;
        case SDLK_DOWN: return mgfx::WidgetKey::Down;
        case SDLK_LEFT: return mgfx::WidgetKey::Left;
        case SDLK_RIGHT: return mgfx::WidgetKey::Right;
        default: return mgfx::WidgetKey::Unknown;
    }
}
} // namespace

void GlassWidgetsDemo::onEvent(const mgfx::Event& event) {
    if (!widgetContext_) return;

    switch (event.type) {
        case mgfx::Event::Type::KeyDown: {
            // Handle Escape to close popup
            if (event.key.keycode == SDLK_ESCAPE) {
                if (showAbout_) {
                    showAbout_ = false;
                    aboutOpacityTarget_ = 0.0f;
                    return;
                }
            }
            // Handle Shift+? to show about popup
            if (event.key.keycode == SDLK_SLASH &&
                (event.key.mod & mgfx::KeyMod::Shift) != mgfx::KeyMod::None) {
                showAbout_ = true;
                aboutOpacityTarget_ = 1.0f;
                return;
            }
            // Handle [ and ] to cycle through background shaders
            if (event.key.keycode == SDLK_LEFTBRACKET && !backgroundShaders_.empty()) {
                currentShaderIndex_ = (currentShaderIndex_ - 1 + static_cast<int>(backgroundShaders_.size()))
                                      % static_cast<int>(backgroundShaders_.size());
                return;
            }
            if (event.key.keycode == SDLK_RIGHTBRACKET && !backgroundShaders_.empty()) {
                currentShaderIndex_ = (currentShaderIndex_ + 1) % static_cast<int>(backgroundShaders_.size());
                return;
            }
            // Handle number keys 1-6 for direct shader selection
            auto keycode = static_cast<uint32_t>(event.key.keycode);
            if (keycode >= SDLK_1 && keycode <= SDLK_6) {
                int idx = static_cast<int>(keycode - SDLK_1);
                if (idx < static_cast<int>(backgroundShaders_.size())) {
                    currentShaderIndex_ = idx;
                }
                return;
            }
            // Don't pass keys to widgets when popup is visible
            if (showAbout_) return;

            mgfx::Modifiers mods;
            mods.shift = (event.key.mod & mgfx::KeyMod::Shift) != mgfx::KeyMod::None;
            mods.ctrl = (event.key.mod & mgfx::KeyMod::Ctrl) != mgfx::KeyMod::None;
            mods.alt = (event.key.mod & mgfx::KeyMod::Alt) != mgfx::KeyMod::None;
            mods.gui = (event.key.mod & mgfx::KeyMod::Gui) != mgfx::KeyMod::None;
            widgetContext_->dispatchKeyDown(sdlToWidgetKey(event.key.keycode), mods);
            break;
        }
        case mgfx::Event::Type::MouseButtonDown: {
            // Handle click outside popup to close
            if (showAbout_) {
                float panelW = 320.0f, panelH = 200.0f;
                float panelX = (static_cast<float>(window_->width()) - panelW) / 2.0f;
                float panelY = (static_cast<float>(window_->height()) - panelH) / 2.0f;
                if (event.button.x < panelX || event.button.x > panelX + panelW ||
                    event.button.y < panelY || event.button.y > panelY + panelH) {
                    showAbout_ = false;
                    aboutOpacityTarget_ = 0.0f;
                }
                return;  // Don't pass clicks to widgets when popup is visible
            }

            mgfx::Modifiers mods;
            mods.shift = (event.key.mod & mgfx::KeyMod::Shift) != mgfx::KeyMod::None;
            mods.ctrl = (event.key.mod & mgfx::KeyMod::Ctrl) != mgfx::KeyMod::None;
            mods.alt = (event.key.mod & mgfx::KeyMod::Alt) != mgfx::KeyMod::None;
            mods.gui = (event.key.mod & mgfx::KeyMod::Gui) != mgfx::KeyMod::None;
            widgetContext_->dispatchMouseDown(
                event.button.x, event.button.y,
                static_cast<mgfx::MouseButton>(1 << (event.button.button - 1)), mods
            );
            break;
        }
        case mgfx::Event::Type::MouseButtonUp: {
            // Don't pass clicks to widgets when popup is visible
            if (showAbout_) return;

            mgfx::Modifiers mods;
            mods.shift = (event.key.mod & mgfx::KeyMod::Shift) != mgfx::KeyMod::None;
            mods.ctrl = (event.key.mod & mgfx::KeyMod::Ctrl) != mgfx::KeyMod::None;
            mods.alt = (event.key.mod & mgfx::KeyMod::Alt) != mgfx::KeyMod::None;
            mods.gui = (event.key.mod & mgfx::KeyMod::Gui) != mgfx::KeyMod::None;
            widgetContext_->dispatchMouseUp(
                event.button.x, event.button.y,
                static_cast<mgfx::MouseButton>(1 << (event.button.button - 1)), mods
            );
            break;
        }
        case mgfx::Event::Type::MouseMotion: {
            // Don't pass mouse motion to widgets when popup is visible
            if (showAbout_) return;

            mgfx::Modifiers mods;
            widgetContext_->dispatchMouseMove(event.motion.x, event.motion.y, mods);
            break;
        }
        case mgfx::Event::Type::MouseWheel: {
            // Don't pass wheel to widgets when popup is visible
            if (showAbout_) return;

            mgfx::Modifiers mods;
            widgetContext_->dispatchMouseWheel(
                event.wheel.mouseX, event.wheel.mouseY,
                event.wheel.x, event.wheel.y,
                mods
            );
            break;
        }
        default:
            break;
    }
}
