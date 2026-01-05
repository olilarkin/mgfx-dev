// MGFX Vector Control Rendering Implementation

#include "mgfx_controls_vector.h"

#include <cmath>

namespace mgfx {

// Helper to scale color brightness
static uint32_t scaleColor(uint32_t argb, float scale) {
    uint8_t a = (argb >> 24) & 0xFF;
    uint8_t r = static_cast<uint8_t>(std::min(255.f, ((argb >> 16) & 0xFF) * scale));
    uint8_t g = static_cast<uint8_t>(std::min(255.f, ((argb >> 8) & 0xFF) * scale));
    uint8_t b = static_cast<uint8_t>(std::min(255.f, (argb & 0xFF) * scale));
    return (a << 24) | (r << 16) | (g << 8) | b;
}

// ─────────────────────────────────────────────────────────────────────────────
// VectorKnob
// ─────────────────────────────────────────────────────────────────────────────

VectorKnob::VectorKnob(const Rect& bounds, int paramIdx)
    : VectorMixin<KnobBase>(bounds, paramIdx)
{
    // Default style adjustments for knobs
    mStyle.roundness = 1.0f; // Fully round
}

void VectorKnob::draw(Canvas2D& canvas)
{
    Rect r = bounds();
    float cx = r.midX();
    float cy = r.midY();
    float radius = std::min(r.width(), r.height()) * 0.5f;

    // Draw background circle
    canvas.setFillStyle(mStyle.bgColor);
    canvas.beginPath();
    canvas.arc(cx, cy, radius - 2.f, 0, 2.f * 3.14159f, false);
    canvas.fill();

    // Draw track arc (background arc showing full range)
    float trackThickness = mStyle.knobTrackWidth;
    drawArc(canvas, mStyle.knobAngleStart, mStyle.knobAngleEnd,
            trackThickness, mStyle.frameColor);

    // Draw value arc
    float valueAngle = mStyle.knobAngleStart +
                       static_cast<float>(value()) * (mStyle.knobAngleEnd - mStyle.knobAngleStart);
    if (value() > 0.001) {
        drawArc(canvas, mStyle.knobAngleStart, valueAngle,
                trackThickness, mStyle.fgColor);
    }

    // Draw indicator line
    drawKnobIndicator(canvas, value(), 3.f, mStyle.textColor);

    // Draw frame
    if (mStyle.drawFrame) {
        canvas.setStrokeStyle(mStyle.frameColor);
        canvas.setLineWidth(mStyle.frameThickness);
        canvas.beginPath();
        canvas.arc(cx, cy, radius - 2.f, 0, 2.f * 3.14159f, false);
        canvas.stroke();
    }

    // Draw highlight on hover
    if (isMouseOver()) {
        canvas.setFillStyle(mStyle.highlightColor);
        canvas.beginPath();
        canvas.arc(cx, cy, radius - 2.f, 0, 2.f * 3.14159f, false);
        canvas.fill();
    }

    // Draw focus ring
    if (isFocused()) {
        canvas.setStrokeStyle(mStyle.fgColor);
        canvas.setLineWidth(2.f);
        canvas.beginPath();
        canvas.arc(cx, cy, radius, 0, 2.f * 3.14159f, false);
        canvas.stroke();
    }
}

// ─────────────────────────────────────────────────────────────────────────────
// VectorSlider
// ─────────────────────────────────────────────────────────────────────────────

VectorSlider::VectorSlider(const Rect& bounds, int paramIdx)
    : VectorMixin<SliderBase>(bounds, paramIdx)
{
    mStyle.roundness = 0.5f;
}

void VectorSlider::draw(Canvas2D& canvas)
{
    Rect track = trackBounds();
    Rect handle = handleBounds();
    bool vertical = (direction() == Direction::Vertical);

    // Draw track background
    float trackWidth = mStyle.sliderTrackWidth;
    Rect trackRect;
    if (vertical) {
        float cx = bounds().midX();
        trackRect = Rect(cx - trackWidth * 0.5f, track.top,
                         cx + trackWidth * 0.5f, track.bottom);
    } else {
        float cy = bounds().midY();
        trackRect = Rect(track.left, cy - trackWidth * 0.5f,
                         track.right, cy + trackWidth * 0.5f);
    }

    canvas.setFillStyle(mStyle.frameColor);
    float trackCR = trackWidth * 0.5f;
    canvas.beginPath();
    canvas.roundRect(trackRect.left, trackRect.top,
                     trackRect.width(), trackRect.height(), trackCR);
    canvas.fill();

    // Draw filled portion of track
    Rect filledRect;
    if (vertical) {
        float fillTop = track.bottom - static_cast<float>(value()) * track.height();
        filledRect = Rect(trackRect.left, fillTop, trackRect.right, track.bottom);
    } else {
        float fillRight = track.left + static_cast<float>(value()) * track.width();
        filledRect = Rect(track.left, trackRect.top, fillRight, trackRect.bottom);
    }

    if (!filledRect.isEmpty()) {
        canvas.setFillStyle(mStyle.fgColor);
        canvas.beginPath();
        canvas.roundRect(filledRect.left, filledRect.top,
                         filledRect.width(), filledRect.height(), trackCR);
        canvas.fill();
    }

    // Draw handle
    float handleRadius = mStyle.sliderHandleRadius;
    float hx, hy;
    if (vertical) {
        hx = bounds().midX();
        hy = handle.midY();
    } else {
        hx = handle.midX();
        hy = bounds().midY();
    }

    // Handle shadow
    if (mStyle.drawShadow) {
        canvas.setFillStyle(mStyle.shadowColor);
        canvas.beginPath();
        canvas.arc(hx + mStyle.shadowOffset, hy + mStyle.shadowOffset,
                   handleRadius, 0, 2.f * 3.14159f, false);
        canvas.fill();
    }

    // Handle body
    canvas.setFillStyle(mStyle.bgColor);
    canvas.beginPath();
    canvas.arc(hx, hy, handleRadius, 0, 2.f * 3.14159f, false);
    canvas.fill();

    // Handle border
    canvas.setStrokeStyle(isMouseOver() ? mStyle.fgColor : mStyle.frameColor);
    canvas.setLineWidth(2.f);
    canvas.stroke();

    // Focus ring
    if (isFocused()) {
        canvas.setStrokeStyle(mStyle.fgColor);
        canvas.setLineWidth(2.f);
        canvas.beginPath();
        canvas.arc(hx, hy, handleRadius + 3.f, 0, 2.f * 3.14159f, false);
        canvas.stroke();
    }
}

// ─────────────────────────────────────────────────────────────────────────────
// VectorButton
// ─────────────────────────────────────────────────────────────────────────────

VectorButton::VectorButton(const Rect& bounds, const std::string& label)
    : VectorMixin<ButtonBase>(bounds)
    , mLabel(label)
{
    mStyle.roundness = 0.2f;
}

void VectorButton::draw(Canvas2D& canvas)
{
    Rect r = bounds();

    // Pressed state: offset and darker
    uint32_t bgColor = mStyle.bgColor;
    float offsetY = 0.f;
    if (isPressed()) {
        bgColor = scaleColor(bgColor, 0.7f);
        offsetY = 1.f;
    }

    // Draw background
    Rect drawRect = r.translated(0, offsetY);
    canvas.setFillStyle(bgColor);
    float cr = cornerRadius();
    canvas.beginPath();
    canvas.roundRect(drawRect.left, drawRect.top,
                     drawRect.width(), drawRect.height(), cr);
    canvas.fill();

    // Draw frame
    if (mStyle.drawFrame) {
        canvas.setStrokeStyle(isMouseOver() ? mStyle.fgColor : mStyle.frameColor);
        canvas.setLineWidth(mStyle.frameThickness);
        canvas.stroke();
    }

    // Draw highlight on hover (not when pressed)
    if (isMouseOver() && !isPressed()) {
        drawHighlight(canvas, drawRect);
    }

    // Draw label
    if (!mLabel.empty()) {
        canvas.setFillStyle(mStyle.textColor);
        canvas.setFont("14px sans-serif");
        canvas.setTextAlign(TextAlign::Center);
        canvas.setTextBaseline(TextBaseline::Middle);
        canvas.fillText(mLabel.c_str(), drawRect.midX(), drawRect.midY() + offsetY);
    }

    // Focus ring
    if (isFocused()) {
        canvas.setStrokeStyle(mStyle.fgColor);
        canvas.setLineWidth(2.f);
        Rect focusRect = r.padded(-2.f);
        canvas.beginPath();
        canvas.roundRect(focusRect.left, focusRect.top,
                         focusRect.width(), focusRect.height(), cr + 2.f);
        canvas.stroke();
    }
}

// ─────────────────────────────────────────────────────────────────────────────
// VectorSwitch
// ─────────────────────────────────────────────────────────────────────────────

VectorSwitch::VectorSwitch(const Rect& bounds, int paramIdx, int numStates)
    : VectorMixin<SwitchBase>(bounds, paramIdx, numStates)
{
    mStyle.roundness = 1.0f; // Pill shape
}

void VectorSwitch::draw(Canvas2D& canvas)
{
    Rect r = bounds();
    float cr = std::min(r.width(), r.height()) * 0.5f;

    // Draw track
    uint32_t trackColor = isOn() ? mStyle.fgColor : mStyle.bgColor;
    canvas.setFillStyle(trackColor);
    canvas.beginPath();
    canvas.roundRect(r.left, r.top, r.width(), r.height(), cr);
    canvas.fill();

    // Draw frame
    if (mStyle.drawFrame) {
        canvas.setStrokeStyle(mStyle.frameColor);
        canvas.setLineWidth(mStyle.frameThickness);
        canvas.stroke();
    }

    // Draw toggle handle
    float handleRadius = r.height() * 0.4f;
    float handlePadding = r.height() * 0.1f;
    float handleTravel = r.width() - 2.f * handlePadding - 2.f * handleRadius;

    float handleX;
    if (numStates() == 2) {
        handleX = r.left + handlePadding + handleRadius +
                  (isOn() ? handleTravel : 0.f);
    } else {
        float t = static_cast<float>(selectedState()) / (numStates() - 1);
        handleX = r.left + handlePadding + handleRadius + t * handleTravel;
    }
    float handleY = r.midY();

    // Handle shadow
    canvas.setFillStyle(mStyle.shadowColor);
    canvas.beginPath();
    canvas.arc(handleX + 1.f, handleY + 1.f, handleRadius, 0, 2.f * 3.14159f, false);
    canvas.fill();

    // Handle body
    canvas.setFillStyle(mStyle.textColor);
    canvas.beginPath();
    canvas.arc(handleX, handleY, handleRadius, 0, 2.f * 3.14159f, false);
    canvas.fill();

    // Highlight on hover
    if (isMouseOver()) {
        canvas.setFillStyle(mStyle.highlightColor);
        canvas.beginPath();
        canvas.roundRect(r.left, r.top, r.width(), r.height(), cr);
        canvas.fill();
    }

    // Focus ring
    if (isFocused()) {
        canvas.setStrokeStyle(mStyle.fgColor);
        canvas.setLineWidth(2.f);
        Rect focusRect = r.padded(-2.f);
        float focusCR = cr + 2.f;
        canvas.beginPath();
        canvas.roundRect(focusRect.left, focusRect.top,
                         focusRect.width(), focusRect.height(), focusCR);
        canvas.stroke();
    }
}

} // namespace mgfx
