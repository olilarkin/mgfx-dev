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

void BitmapKnob::setIndicator(bool enabled, float frac, float radius, uint32_t color)
{
    mIndicatorEnabled = enabled;
    mIndicatorFrac = frac;
    mIndicatorRadius = radius;
    mIndicatorColor = color;
    setDirty(false);
}

void BitmapKnob::draw(Canvas2D& canvas)
{
    if (hasBitmap() && mIndicatorEnabled) {
        // Static artwork + pointer dot (the bitmap does not rotate)
        drawFrameFit(canvas, currentFrame());

        Rect r = bounds();
        float knobRadius = std::min(r.width(), r.height()) * 0.5f;
        float dist = mIndicatorFrac * knobRadius;

        // -135° at value 0 to +135° at value 1, measured from 12 o'clock
        float angle = (-135.f + static_cast<float>(value()) * 270.f) * 3.14159f / 180.f;
        float dotX = r.midX() + std::sin(angle) * dist;
        float dotY = r.midY() - std::cos(angle) * dist;

        // brighten the dot on hover (blend each channel ~40% toward white)
        uint32_t color = mIndicatorColor;
        if (isMouseOver() && !isDisabled()) {
            uint32_t r8 = (color >> 16) & 0xFF, g8 = (color >> 8) & 0xFF, b8 = color & 0xFF;
            r8 += (255 - r8) * 2 / 5; g8 += (255 - g8) * 2 / 5; b8 += (255 - b8) * 2 / 5;
            color = (color & 0xFF000000) | (r8 << 16) | (g8 << 8) | b8;
        }
        canvas.setFillStyle(color);
        canvas.beginPath();
        canvas.arc(dotX, dotY, mIndicatorRadius, 0, 2.f * 3.14159f, false);
        canvas.fill();
        canvas.setStrokeStyle(0xFF000000);
        canvas.setLineWidth(1.f);
        canvas.stroke();
        return;
    }

    if (hasBitmap()) {
        if (numFrames() == 1) {
            // Single frame: rotate the image based on value
            Rect r = bounds();
            float cx = r.midX();
            float cy = r.midY();

            // Calculate scale to fit within bounds
            float frameW = static_cast<float>(mFrameWidth) / mScale;
            float frameH = static_cast<float>(mFrameHeight) / mScale;
            float scaleX = r.width() / frameW;
            float scaleY = r.height() / frameH;
            float fitScale = std::min(scaleX, scaleY);
            float drawW = frameW * fitScale;
            float drawH = frameH * fitScale;

            // Calculate rotation angle: -135° at value=0, +135° at value=1
            float angle = -135.f + static_cast<float>(value()) * 270.f;
            float radians = angle * 3.14159f / 180.f;

            canvas.save();
            canvas.translate(cx, cy);
            canvas.rotate(radians);
            canvas.drawImage(mImage.get(), -drawW * 0.5f, -drawH * 0.5f, drawW, drawH);
            canvas.restore();
        } else {
            // Multi-frame: use filmstrip scaled to fit
            drawFrameFit(canvas, currentFrame());
        }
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

    // Draw track - scale to fit bounds
    if (mTrackImage) {
        float imgW = static_cast<float>(mTrackImage->width()) / mTrackScale;
        float imgH = static_cast<float>(mTrackImage->height()) / mTrackScale;
        bool imgIsVertical = (imgH > imgW);

        if (vertical) {
            // Vertical slider - scale track to fit height, center horizontally
            float scale = r.height() / imgH;
            float drawW = imgW * scale;
            float drawH = r.height();
            float x = r.midX() - drawW * 0.5f;
            float y = r.top;
            canvas.drawImage(mTrackImage.get(), 0, 0,
                            static_cast<float>(mTrackImage->width()),
                            static_cast<float>(mTrackImage->height()),
                            x, y, drawW, drawH);
        } else {
            // Horizontal slider
            if (imgIsVertical) {
                // Rotate vertical image 90° for horizontal slider
                float scale = r.width() / imgH;  // imgH becomes width after rotation
                float drawW = r.width();
                float drawH = imgW * scale;  // imgW becomes height after rotation
                canvas.save();
                canvas.translate(r.midX(), r.midY());
                canvas.rotate(-3.14159f / 2.f);  // -90 degrees
                canvas.drawImage(mTrackImage.get(), 0, 0,
                                static_cast<float>(mTrackImage->width()),
                                static_cast<float>(mTrackImage->height()),
                                -drawH * 0.5f, -drawW * 0.5f, drawH, drawW);
                canvas.restore();
            } else {
                // Already horizontal image
                float scale = r.width() / imgW;
                float drawW = r.width();
                float drawH = imgH * scale;
                float x = r.left;
                float y = r.midY() - drawH * 0.5f;
                canvas.drawImage(mTrackImage.get(), 0, 0,
                                static_cast<float>(mTrackImage->width()),
                                static_cast<float>(mTrackImage->height()),
                                x, y, drawW, drawH);
            }
        }
    } else if (!hasBitmap()) {
        // Fallback track
        float trackWidth = 4.f;
        Rect track = trackBounds();

        if (vertical) {
            float cx = r.midX();
            canvas.setFillStyle(0xFF4D4D4D);
            canvas.fillRect(cx - trackWidth * 0.5f, track.top,
                           trackWidth, track.height());
        } else {
            float cy = r.midY();
            canvas.setFillStyle(0xFF4D4D4D);
            canvas.fillRect(track.left, cy - trackWidth * 0.5f,
                           track.width(), trackWidth);
        }
    }

    // Draw handle - scale proportionally to slider size
    if (mHandleImage) {
        Rect handle = handleBounds();
        int frame = 0;
        if (mHandleFrames > 1) {
            frame = frameForValue(value());
            frame = std::clamp(frame, 0, mHandleFrames - 1);
        }

        int srcFrameW = mHandleImage->width();
        int srcFrameH = mHandleImage->height() / mHandleFrames;
        float imgW = static_cast<float>(srcFrameW) / mHandleScale;
        float imgH = static_cast<float>(srcFrameH) / mHandleScale;
        bool imgIsVertical = (imgH > imgW);

        float srcY = static_cast<float>(frame * srcFrameH);

        if (vertical) {
            // Scale handle to fit width, maintain aspect ratio
            float scale = std::min(r.width() * 0.8f / imgW, handle.height() / imgH);
            float destW = imgW * scale;
            float destH = imgH * scale;
            float destX = r.midX() - destW * 0.5f;
            float destY = handle.midY() - destH * 0.5f;

            canvas.drawImage(mHandleImage.get(),
                            0, srcY,
                            static_cast<float>(srcFrameW),
                            static_cast<float>(srcFrameH),
                            destX, destY, destW, destH);
        } else {
            // Horizontal slider
            if (imgIsVertical) {
                // Rotate vertical handle 90° for horizontal slider
                float scale = std::min(handle.width() / imgH, r.height() * 0.8f / imgW);
                float destW = imgH * scale;  // After rotation
                float destH = imgW * scale;
                float destX = handle.midX();
                float destY = r.midY();

                canvas.save();
                canvas.translate(destX, destY);
                canvas.rotate(-3.14159f / 2.f);
                canvas.drawImage(mHandleImage.get(),
                                0, srcY,
                                static_cast<float>(srcFrameW),
                                static_cast<float>(srcFrameH),
                                -destH * 0.5f, -destW * 0.5f, destH, destW);
                canvas.restore();
            } else {
                // Already horizontal image
                float scale = std::min(handle.width() / imgW, r.height() * 0.8f / imgH);
                float destW = imgW * scale;
                float destH = imgH * scale;
                float destX = handle.midX() - destW * 0.5f;
                float destY = r.midY() - destH * 0.5f;

                canvas.drawImage(mHandleImage.get(),
                                0, srcY,
                                static_cast<float>(srcFrameW),
                                static_cast<float>(srcFrameH),
                                destX, destY, destW, destH);
            }
        }
    } else if (!hasBitmap()) {
        // Fallback handle
        Rect handle = handleBounds();
        float hx = vertical ? r.midX() : handle.midX();
        float hy = vertical ? handle.midY() : r.midY();
        float radius = 8.f;

        canvas.setFillStyle(0xFF999999);
        canvas.beginPath();
        canvas.arc(hx, hy, radius, 0, 2.f * 3.14159f, false);
        canvas.fill();

        canvas.setStrokeStyle(0xFFCCCCCC);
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
    if (image) {
        // Calculate frame count assuming square frames (height / width)
        int frames = image->height() / image->width();
        frames = std::max(3, frames);  // At least 3 for normal/hover/pressed
        setBitmap(std::move(image), frames);
        mScale = scale;
    }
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
        drawFrameFit(canvas, frame);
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
        drawFrameFit(canvas, frame);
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
