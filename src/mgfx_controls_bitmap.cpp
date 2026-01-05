// MGFX Bitmap Control Rendering Implementation

#include "mgfx_controls_bitmap.h"

namespace mgfx {

// ─────────────────────────────────────────────────────────────────────────────
// BitmapKnob
// ─────────────────────────────────────────────────────────────────────────────

BitmapKnob::BitmapKnob(const Rect& bounds, int paramIdx)
    : BitmapMixin<KnobBase>(bounds, paramIdx)
{
}

void BitmapKnob::draw(Canvas2D& canvas)
{
    if (hasBitmap()) {
        drawBitmap(canvas);
    } else {
        // Fallback: draw a simple circle if no bitmap
        Rect r = bounds();
        float cx = r.midX();
        float cy = r.midY();
        float radius = std::min(r.width(), r.height()) * 0.5f - 2.f;

        canvas.setFillStyle(0xFF333333);  // Dark gray
        canvas.beginPath();
        canvas.arc(cx, cy, radius, 0, 2.f * 3.14159f, false);
        canvas.fill();

        // Draw indicator
        float angle = 135.f + static_cast<float>(value()) * 270.f;
        float rad = (angle - 90.f) * 3.14159f / 180.f;
        float x2 = cx + std::cos(rad) * radius * 0.8f;
        float y2 = cy + std::sin(rad) * radius * 0.8f;

        canvas.setStrokeStyle(0xFFCCCCCC);  // Light gray
        canvas.setLineWidth(2.f);
        canvas.beginPath();
        canvas.moveTo(cx, cy);
        canvas.lineTo(x2, y2);
        canvas.stroke();
    }
}

// ─────────────────────────────────────────────────────────────────────────────
// BitmapSlider
// ─────────────────────────────────────────────────────────────────────────────

BitmapSlider::BitmapSlider(const Rect& bounds, int paramIdx)
    : BitmapMixin<SliderBase>(bounds, paramIdx)
{
}

void BitmapSlider::setTrackBitmap(sk_sp<SkImage> image, float scale)
{
    mTrackImage = std::move(image);
    mTrackScale = scale;
}

void BitmapSlider::setHandleBitmap(sk_sp<SkImage> image, int numFrames, float scale)
{
    mHandleImage = std::move(image);
    mHandleFrames = std::max(1, numFrames);
    mHandleScale = scale;
}

void BitmapSlider::draw(Canvas2D& canvas)
{
    Rect r = bounds();
    bool vertical = (direction() == Direction::Vertical);

    // Draw track
    if (mTrackImage) {
        float trackW = static_cast<float>(mTrackImage->width()) / mTrackScale;
        float trackH = static_cast<float>(mTrackImage->height()) / mTrackScale;

        float x, y;
        if (vertical) {
            x = r.midX() - trackW * 0.5f;
            y = r.top + (r.height() - trackH) * 0.5f;
        } else {
            x = r.left + (r.width() - trackW) * 0.5f;
            y = r.midY() - trackH * 0.5f;
        }

        canvas.drawImage(mTrackImage.get(), x, y);
    } else if (!hasBitmap()) {
        // Fallback track
        float trackWidth = 4.f;
        Rect track = trackBounds();

        if (vertical) {
            float cx = r.midX();
            canvas.setFillStyle(0xFF4D4D4D);  // Medium gray
            canvas.fillRect(cx - trackWidth * 0.5f, track.top,
                           trackWidth, track.height());
        } else {
            float cy = r.midY();
            canvas.setFillStyle(0xFF4D4D4D);  // Medium gray
            canvas.fillRect(track.left, cy - trackWidth * 0.5f,
                           track.width(), trackWidth);
        }
    }

    // Draw handle
    if (mHandleImage) {
        Rect handle = handleBounds();
        int frame = 0;
        if (mHandleFrames > 1) {
            frame = frameForValue(value());
            frame = std::clamp(frame, 0, mHandleFrames - 1);
        }

        int frameW = mHandleImage->width();
        int frameH = mHandleImage->height() / mHandleFrames;

        float srcY = static_cast<float>(frame * frameH);
        float destW = static_cast<float>(frameW) / mHandleScale;
        float destH = static_cast<float>(frameH) / mHandleScale;
        float destX = handle.midX() - destW * 0.5f;
        float destY = handle.midY() - destH * 0.5f;

        canvas.drawImage(mHandleImage.get(),
                        0, srcY,
                        static_cast<float>(frameW),
                        static_cast<float>(frameH),
                        destX, destY, destW, destH);
    } else if (!hasBitmap()) {
        // Fallback handle
        Rect handle = handleBounds();
        float hx = vertical ? r.midX() : handle.midX();
        float hy = vertical ? handle.midY() : r.midY();
        float radius = 8.f;

        canvas.setFillStyle(0xFF999999);  // Gray
        canvas.beginPath();
        canvas.arc(hx, hy, radius, 0, 2.f * 3.14159f, false);
        canvas.fill();

        canvas.setStrokeStyle(0xFFCCCCCC);  // Light gray
        canvas.setLineWidth(1.f);
        canvas.stroke();
    }

    // If using main bitmap (filmstrip slider), draw that instead
    if (hasBitmap() && !mTrackImage && !mHandleImage) {
        drawBitmap(canvas);
    }
}

// ─────────────────────────────────────────────────────────────────────────────
// BitmapButton
// ─────────────────────────────────────────────────────────────────────────────

BitmapButton::BitmapButton(const Rect& bounds)
    : BitmapMixin<ButtonBase>(bounds)
{
}

void BitmapButton::setStates(sk_sp<SkImage> image, float scale)
{
    // Button uses 3 frames: normal, hover, pressed
    setBitmap(std::move(image), 3);
    mScale = scale;
}

void BitmapButton::draw(Canvas2D& canvas)
{
    if (hasBitmap()) {
        int frame = 0;
        if (isPressed()) {
            frame = 2;  // Pressed
        } else if (isMouseOver()) {
            frame = 1;  // Hover
        }
        frame = std::min(frame, numFrames() - 1);
        drawFrameCentered(canvas, frame);
    } else {
        // Fallback
        Rect r = bounds();
        uint32_t bgColor = isPressed() ? 0xFF4D4D4D : 0xFF666666;

        canvas.setFillStyle(bgColor);
        canvas.beginPath();
        canvas.roundRect(r.left, r.top, r.width(), r.height(), 4.f);
        canvas.fill();

        if (isMouseOver() && !isPressed()) {
            canvas.setFillStyle(0x1AFFFFFF);  // White with 10% alpha
            canvas.beginPath();
            canvas.roundRect(r.left, r.top, r.width(), r.height(), 4.f);
            canvas.fill();
        }
    }
}

// ─────────────────────────────────────────────────────────────────────────────
// BitmapSwitch
// ─────────────────────────────────────────────────────────────────────────────

BitmapSwitch::BitmapSwitch(const Rect& bounds, int paramIdx, int numStates)
    : BitmapMixin<SwitchBase>(bounds, paramIdx, numStates)
{
}

void BitmapSwitch::draw(Canvas2D& canvas)
{
    if (hasBitmap()) {
        // Use selected state as frame index
        int frame = selectedState();
        frame = std::clamp(frame, 0, numFrames() - 1);
        drawFrameCentered(canvas, frame);
    } else {
        // Fallback
        Rect r = bounds();
        uint32_t bgColor = isOn() ? 0xFF3399E6 : 0xFF4D4D4D;

        float cr = std::min(r.width(), r.height()) * 0.5f;
        canvas.setFillStyle(bgColor);
        canvas.beginPath();
        canvas.roundRect(r.left, r.top, r.width(), r.height(), cr);
        canvas.fill();

        // Draw toggle indicator
        float handleRadius = r.height() * 0.35f;
        float handleX = isOn() ? r.right - handleRadius - 4.f
                               : r.left + handleRadius + 4.f;
        float handleY = r.midY();

        canvas.setFillStyle(0xFFFFFFFF);  // White
        canvas.beginPath();
        canvas.arc(handleX, handleY, handleRadius, 0, 2.f * 3.14159f, false);
        canvas.fill();
    }
}

} // namespace mgfx
