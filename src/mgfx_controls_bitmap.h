#pragma once

// MGFX Bitmap Control Rendering
//
// Template mixin that adds bitmap/sprite rendering to control base classes.
// Similar to iPlug2's IBitmapBase but with Skia image handling.
//
// Supports filmstrip (vertical stack of frames) and multi-image sprites.
//
// Usage:
//   auto* knob = container->createChild<BitmapKnob>(bounds, paramIdx);
//   knob->setBitmap(myKnobImage, 128);  // 128 frames in filmstrip

#include "mgfx_canvas.h"
#include "mgfx_controls.h"

#include "include/core/SkImage.h"

#include <algorithm>
#include <cmath>
#include <type_traits>

namespace mgfx {

// ─────────────────────────────────────────────────────────────────────────────
// BitmapMixin - Template Mixin for Bitmap Rendering
// ─────────────────────────────────────────────────────────────────────────────

/// Template mixin that adds bitmap rendering capabilities to a control base.
///
/// Supports filmstrip images (vertical stack of frames) where each frame
/// represents a different control state/position.
template<typename Base>
class BitmapMixin : public Base {
public:
    using Base::Base;

    // ─────────────────────────────────────────────────────────────────────────
    // Bitmap Configuration
    // ─────────────────────────────────────────────────────────────────────────

    /// Set the bitmap with a specified number of frames.
    /// @param image The filmstrip image (frames stacked vertically)
    /// @param numFrames Number of frames in the filmstrip
    void setBitmap(sk_sp<SkImage> image, int numFrames = 1) {
        mImage = std::move(image);
        mNumFrames = std::max(1, numFrames);
        mScale = 1.0f;

        if (mImage) {
            mFrameWidth = mImage->width();
            mFrameHeight = mImage->height() / mNumFrames;
        }
    }

    /// Set a scaled bitmap for HiDPI displays.
    /// @param image The filmstrip image
    /// @param numFrames Number of frames
    /// @param scale Display scale (e.g., 2.0 for @2x)
    void setScaledBitmap(sk_sp<SkImage> image, int numFrames, float scale) {
        setBitmap(std::move(image), numFrames);
        mScale = scale;
    }

    /// Get the current bitmap.
    sk_sp<SkImage> bitmap() const { return mImage; }

    /// Get the number of frames.
    int numFrames() const { return mNumFrames; }

    /// Get the display scale.
    float scale() const { return mScale; }

    /// Check if a bitmap is set.
    bool hasBitmap() const { return mImage != nullptr; }

    // ─────────────────────────────────────────────────────────────────────────
    // Frame Selection
    // ─────────────────────────────────────────────────────────────────────────

    /// Get the frame index for a normalized value [0,1].
    int frameForValue(double value) const {
        if (mNumFrames <= 1) return 0;
        int frame = static_cast<int>(value * (mNumFrames - 1) + 0.5);
        return std::clamp(frame, 0, mNumFrames - 1);
    }

    /// Get the current frame based on widget value.
    int currentFrame() const {
        // Assumes Base has a value() method (ParameterWidget)
        if constexpr (std::is_base_of_v<ParameterWidget, Base>) {
            return frameForValue(this->value());
        } else {
            return 0;
        }
    }

    // ─────────────────────────────────────────────────────────────────────────
    // Drawing Helpers
    // ─────────────────────────────────────────────────────────────────────────

    /// Draw the bitmap frame corresponding to the current value.
    void drawBitmap(Canvas2D& canvas) {
        if (!mImage) return;

        int frame = currentFrame();
        drawFrame(canvas, frame);
    }

    /// Draw a specific frame.
    void drawFrame(Canvas2D& canvas, int frame) {
        if (!mImage) return;

        frame = std::clamp(frame, 0, mNumFrames - 1);

        Rect dest = this->bounds();
        float srcY = static_cast<float>(frame * mFrameHeight);

        // Use the 9-arg drawImage for source rect support
        canvas.drawImage(mImage.get(),
                        0, srcY,  // source x, y
                        static_cast<float>(mFrameWidth),
                        static_cast<float>(mFrameHeight),
                        dest.left, dest.top,
                        static_cast<float>(mFrameWidth) / mScale,
                        static_cast<float>(mFrameHeight) / mScale);
    }

    /// Draw frame centered in bounds.
    void drawFrameCentered(Canvas2D& canvas, int frame) {
        if (!mImage) return;

        frame = std::clamp(frame, 0, mNumFrames - 1);

        float frameW = static_cast<float>(mFrameWidth) / mScale;
        float frameH = static_cast<float>(mFrameHeight) / mScale;

        Rect dest = this->bounds();
        float x = dest.left + (dest.width() - frameW) * 0.5f;
        float y = dest.top + (dest.height() - frameH) * 0.5f;

        float srcY = static_cast<float>(frame * mFrameHeight);
        canvas.drawImage(mImage.get(),
                        0, srcY,
                        static_cast<float>(mFrameWidth),
                        static_cast<float>(mFrameHeight),
                        x, y, frameW, frameH);
    }

    /// Draw frame scaled to fit bounds (maintaining aspect ratio, centered).
    void drawFrameFit(Canvas2D& canvas, int frame) {
        if (!mImage) return;

        frame = std::clamp(frame, 0, mNumFrames - 1);

        float frameW = static_cast<float>(mFrameWidth) / mScale;
        float frameH = static_cast<float>(mFrameHeight) / mScale;

        Rect dest = this->bounds();

        // Calculate scale to fit within bounds
        float scaleX = dest.width() / frameW;
        float scaleY = dest.height() / frameH;
        float fitScale = std::min(scaleX, scaleY);

        float drawW = frameW * fitScale;
        float drawH = frameH * fitScale;

        // Center in bounds
        float x = dest.left + (dest.width() - drawW) * 0.5f;
        float y = dest.top + (dest.height() - drawH) * 0.5f;

        float srcY = static_cast<float>(frame * mFrameHeight);
        canvas.drawImage(mImage.get(),
                        0, srcY,
                        static_cast<float>(mFrameWidth),
                        static_cast<float>(mFrameHeight),
                        x, y, drawW, drawH);
    }

protected:
    sk_sp<SkImage> mImage;
    int mNumFrames = 1;
    int mFrameWidth = 0;
    int mFrameHeight = 0;
    float mScale = 1.0f;
};

// ─────────────────────────────────────────────────────────────────────────────
// Ready-to-Use Bitmap Controls
// ─────────────────────────────────────────────────────────────────────────────

/// Bitmap-rendered rotary knob control.
class MGFX_API BitmapKnob : public BitmapMixin<KnobBase> {
public:
    explicit BitmapKnob(const Rect& bounds, int paramIdx = kNoParameter);

    /// Optional pointer-dot indicator for STATIC single-frame artwork
    /// (iPlug2-style knobs whose bitmap does not rotate). When enabled, the
    /// single-frame bitmap is drawn unrotated and a filled dot is drawn at the
    /// value angle (-135deg at 0 to +135deg at 1, measured from 12 o'clock).
    /// @param enabled Draw the dot (and stop rotating the bitmap)
    /// @param frac    Dot centre distance from knob centre, as a fraction of
    ///                the knob radius (min(bounds.w, bounds.h) / 2)
    /// @param radius  Dot radius in logical px
    /// @param color   Dot fill color (0xAARRGGBB); outlined 1px black
    void setIndicator(bool enabled, float frac = 0.55f, float radius = 3.0f,
                      uint32_t color = 0xFFFF9200);

    void draw(Canvas2D& canvas) override;

private:
    bool mIndicatorEnabled = false;
    float mIndicatorFrac = 0.55f;
    float mIndicatorRadius = 3.0f;
    uint32_t mIndicatorColor = 0xFFFF9200;
};

/// Bitmap-rendered linear slider control.
class MGFX_API BitmapSlider : public BitmapMixin<SliderBase> {
public:
    explicit BitmapSlider(const Rect& bounds, int paramIdx = kNoParameter);

    /// Set separate track and handle bitmaps.
    void setTrackBitmap(sk_sp<SkImage> image, float scale = 1.0f);
    void setHandleBitmap(sk_sp<SkImage> image, int numFrames = 1, float scale = 1.0f);

    void draw(Canvas2D& canvas) override;

private:
    sk_sp<SkImage> mTrackImage;
    sk_sp<SkImage> mHandleImage;
    int mHandleFrames = 1;
    int mHandleWidth = 0;
    int mHandleHeight = 0;
    float mTrackScale = 1.0f;
    float mHandleScale = 1.0f;
};

/// Bitmap-rendered button control.
class MGFX_API BitmapButton : public BitmapMixin<ButtonBase> {
public:
    explicit BitmapButton(const Rect& bounds);

    /// Set bitmap with frames for: normal, hover, pressed.
    void setStates(sk_sp<SkImage> image, float scale = 1.0f);

    void draw(Canvas2D& canvas) override;
};

/// Bitmap-rendered switch control.
class MGFX_API BitmapSwitch : public BitmapMixin<SwitchBase> {
public:
    explicit BitmapSwitch(const Rect& bounds, int paramIdx = kNoParameter,
                          int numStates = 2);

    void draw(Canvas2D& canvas) override;
};

} // namespace mgfx
