// MGFX SVG Controls Implementation

#include "mgfx_controls_svg.h"

#include <algorithm>
#include <cmath>

namespace mgfx {

// ─────────────────────────────────────────────────────────────────────────────
// SVGKnob
// ─────────────────────────────────────────────────────────────────────────────

SVGKnob::SVGKnob(const Rect& bounds, int paramIdx)
    : SVGMixin<KnobBase>(bounds, paramIdx)
{
}

void SVGKnob::draw(Canvas2D& canvas)
{
    if (hasSVG()) {
        // Calculate rotation angle based on value
        float angle = mStartAngle + static_cast<float>(value()) * mRotationRange;
        drawSVGRotatedFit(canvas, angle);  // Use fit version to scale to bounds
    } else {
        // Fallback: draw a simple knob indicator
        Rect r = bounds();
        float cx = r.midX();
        float cy = r.midY();
        float radius = std::min(r.width(), r.height()) * 0.4f;

        canvas.setFillStyle(0xFF404040);
        canvas.beginPath();
        canvas.arc(cx, cy, radius, 0, 2.f * 3.14159f, false);
        canvas.fill();

        float angle = mStartAngle + static_cast<float>(value()) * mRotationRange;
        float rad = angle * 3.14159f / 180.f;
        float x2 = cx + std::cos(rad) * radius * 0.7f;
        float y2 = cy + std::sin(rad) * radius * 0.7f;

        canvas.setStrokeStyle(0xFFFFFFFF);
        canvas.setLineWidth(2.f);
        canvas.beginPath();
        canvas.moveTo(cx, cy);
        canvas.lineTo(x2, y2);
        canvas.stroke();
    }
}

// ─────────────────────────────────────────────────────────────────────────────
// SVGSlider
// ─────────────────────────────────────────────────────────────────────────────

SVGSlider::SVGSlider(const Rect& bounds, int paramIdx)
    : SVGMixin<SliderBase>(bounds, paramIdx)
{
}

void SVGSlider::draw(Canvas2D& canvas)
{
    Rect r = bounds();

    // Draw track SVG if set
    if (mTrackSVG && *mTrackSVG) {
        canvas.drawSVG(*mTrackSVG, r.left, r.top, r.width(), r.height());
    }

    // Draw handle SVG if set
    if (mHandleSVG && *mHandleSVG) {
        float handleW = mHandleSVG->intrinsicWidth();
        float handleH = mHandleSVG->intrinsicHeight();

        // If SVG has no intrinsic size, use a portion of bounds
        if (handleW == 0) handleW = r.width() * 0.3f;
        if (handleH == 0) handleH = r.height() * 0.1f;

        float handleX, handleY;

        if (direction() == Direction::Vertical) {
            // Vertical slider: handle moves up/down
            float trackLength = r.height() - handleH;
            float handlePos = static_cast<float>(1.0 - value()) * trackLength;
            handleX = r.left + (r.width() - handleW) * 0.5f;
            handleY = r.top + handlePos;
        } else {
            // Horizontal slider: handle moves left/right
            float trackLength = r.width() - handleW;
            float handlePos = static_cast<float>(value()) * trackLength;
            handleX = r.left + handlePos;
            handleY = r.top + (r.height() - handleH) * 0.5f;
        }

        canvas.drawSVG(*mHandleSVG, handleX, handleY, handleW, handleH);
    }
}

// ─────────────────────────────────────────────────────────────────────────────
// SVGButton
// ─────────────────────────────────────────────────────────────────────────────

SVGButton::SVGButton(const Rect& bounds)
    : SVGMixin<ButtonBase>(bounds)
{
}

void SVGButton::setPressedSVG(SVGDocument svg)
{
    mPressedSVG = std::make_shared<SVGDocument>(std::move(svg));
    setDirty();
}

void SVGButton::setPressedSVG(std::shared_ptr<SVGDocument> svg)
{
    mPressedSVG = std::move(svg);
    setDirty();
}

void SVGButton::draw(Canvas2D& canvas)
{
    // Check for multi-frame mode first
    if (numFrames() >= 2) {
        int frame = 0;
        if (isPressed()) {
            frame = 2;
        } else if (isMouseOver()) {
            frame = 1;
        }
        frame = std::min(frame, numFrames() - 1);
        drawFrameSVG(canvas, frame);
        return;
    }

    // Single SVG mode with optional pressed state
    if (isPressed() && mPressedSVG && *mPressedSVG) {
        Rect r = bounds();
        canvas.drawSVG(*mPressedSVG, r.left, r.top, r.width(), r.height());
    } else if (hasSVG()) {
        drawSVGFit(canvas);
    }
}

// ─────────────────────────────────────────────────────────────────────────────
// SVGSwitch
// ─────────────────────────────────────────────────────────────────────────────

SVGSwitch::SVGSwitch(const Rect& bounds, int paramIdx, int numStates)
    : SVGMixin<SwitchBase>(bounds, paramIdx, numStates)
{
}

void SVGSwitch::draw(Canvas2D& canvas)
{
    if (numFrames() > 0) {
        // Use frame SVGs
        int frame = currentFrame();
        drawFrameSVG(canvas, frame);
    } else if (hasSVG()) {
        // Fallback to single SVG
        drawSVGFit(canvas);
    }
}

} // namespace mgfx
