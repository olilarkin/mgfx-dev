#pragma once

// MGFX SVG Control Rendering
//
// Template mixin that adds SVG rendering to control base classes.
// SVG documents can be rotated (knobs), positioned (sliders), or selected by
// frame (multi-state switches).
//
// Usage:
//   auto* knob = container->createChild<SVGKnob>(bounds, paramIdx);
//   knob->setSVG(myKnobSVG);

#include "mgfx_canvas.h"
#include "mgfx_controls.h"
#include "mgfx_svg.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <type_traits>
#include <vector>

namespace mgfx {

// ─────────────────────────────────────────────────────────────────────────────
// SVGMixin - Template Mixin for SVG Rendering
// ─────────────────────────────────────────────────────────────────────────────

/// Template mixin that adds SVG rendering capabilities to a control base.
///
/// Supports single SVG (rotated for knobs) or multiple SVGs (frames for switches).
template<typename Base>
class SVGMixin : public Base {
public:
    using Base::Base;

    // ─────────────────────────────────────────────────────────────────────────
    // Single SVG Configuration
    // ─────────────────────────────────────────────────────────────────────────

    /// Set a single SVG document (will be moved).
    void setSVG(SVGDocument svg) {
        mSVG = std::make_shared<SVGDocument>(std::move(svg));
        this->setDirty();
    }

    /// Set a shared SVG document.
    void setSVG(std::shared_ptr<SVGDocument> svg) {
        mSVG = std::move(svg);
        this->setDirty();
    }

    /// Get the SVG document.
    std::shared_ptr<SVGDocument> svg() const { return mSVG; }

    /// Check if an SVG is set.
    bool hasSVG() const { return mSVG && *mSVG; }

    // ─────────────────────────────────────────────────────────────────────────
    // Multi-Frame SVG Configuration
    // ─────────────────────────────────────────────────────────────────────────

    /// Set multiple SVG frames (for switches).
    void setFrameSVGs(std::vector<std::shared_ptr<SVGDocument>> frames) {
        mFrames = std::move(frames);
        this->setDirty();
    }

    /// Add a frame SVG.
    void addFrameSVG(SVGDocument svg) {
        mFrames.push_back(std::make_shared<SVGDocument>(std::move(svg)));
        this->setDirty();
    }

    /// Add a shared frame SVG.
    void addFrameSVG(std::shared_ptr<SVGDocument> svg) {
        mFrames.push_back(std::move(svg));
        this->setDirty();
    }

    /// Get frame count.
    int numFrames() const { return static_cast<int>(mFrames.size()); }

    /// Get frame SVG.
    std::shared_ptr<SVGDocument> frameSVG(int index) const {
        if (index >= 0 && index < static_cast<int>(mFrames.size())) {
            return mFrames[index];
        }
        return nullptr;
    }

    // ─────────────────────────────────────────────────────────────────────────
    // Track/Handle SVG Configuration (for sliders)
    // ─────────────────────────────────────────────────────────────────────────

    /// Set track SVG (slider background).
    void setTrackSVG(SVGDocument svg) {
        mTrackSVG = std::make_shared<SVGDocument>(std::move(svg));
        this->setDirty();
    }

    void setTrackSVG(std::shared_ptr<SVGDocument> svg) {
        mTrackSVG = std::move(svg);
        this->setDirty();
    }

    std::shared_ptr<SVGDocument> trackSVG() const { return mTrackSVG; }

    /// Set handle SVG (slider thumb).
    void setHandleSVG(SVGDocument svg) {
        mHandleSVG = std::make_shared<SVGDocument>(std::move(svg));
        this->setDirty();
    }

    void setHandleSVG(std::shared_ptr<SVGDocument> svg) {
        mHandleSVG = std::move(svg);
        this->setDirty();
    }

    std::shared_ptr<SVGDocument> handleSVG() const { return mHandleSVG; }

    // ─────────────────────────────────────────────────────────────────────────
    // Drawing Helpers
    // ─────────────────────────────────────────────────────────────────────────

    /// Draw the SVG centered in bounds.
    void drawSVGCentered(Canvas2D& canvas) {
        if (!mSVG || !*mSVG) return;

        Rect r = this->bounds();
        float svgW = mSVG->intrinsicWidth();
        float svgH = mSVG->intrinsicHeight();

        // If SVG has no intrinsic size, use container size
        if (svgW == 0 || svgH == 0) {
            mSVG->setContainerSize(r.width(), r.height());
            svgW = r.width();
            svgH = r.height();
        }

        float x = r.left + (r.width() - svgW) * 0.5f;
        float y = r.top + (r.height() - svgH) * 0.5f;

        canvas.drawSVG(*mSVG, x, y);
    }

    /// Draw the SVG scaled to fit bounds.
    void drawSVGFit(Canvas2D& canvas) {
        if (!mSVG || !*mSVG) return;

        Rect r = this->bounds();
        canvas.drawSVG(*mSVG, r.left, r.top, r.width(), r.height());
    }

    /// Draw the SVG rotated around center (at intrinsic size).
    void drawSVGRotated(Canvas2D& canvas, float angleDegrees) {
        if (!mSVG || !*mSVG) return;

        Rect r = this->bounds();
        float cx = r.midX();
        float cy = r.midY();

        float svgW = mSVG->intrinsicWidth();
        float svgH = mSVG->intrinsicHeight();

        // If SVG has no intrinsic size, use container size
        if (svgW == 0 || svgH == 0) {
            mSVG->setContainerSize(r.width(), r.height());
            svgW = r.width();
            svgH = r.height();
        }

        canvas.save();
        canvas.translate(cx, cy);
        canvas.rotate(angleDegrees * 3.14159265f / 180.f);
        canvas.translate(-svgW * 0.5f, -svgH * 0.5f);
        canvas.drawSVG(*mSVG, 0, 0);
        canvas.restore();
    }

    /// Draw the SVG rotated around center, scaled to fit bounds.
    void drawSVGRotatedFit(Canvas2D& canvas, float angleDegrees) {
        if (!mSVG || !*mSVG) return;

        Rect r = this->bounds();
        float cx = r.midX();
        float cy = r.midY();

        float svgW = mSVG->intrinsicWidth();
        float svgH = mSVG->intrinsicHeight();

        // If SVG has no intrinsic size, use container size
        if (svgW == 0 || svgH == 0) {
            svgW = r.width();
            svgH = r.height();
        }

        // Calculate scale to fit within bounds
        float scaleX = r.width() / svgW;
        float scaleY = r.height() / svgH;
        float fitScale = std::min(scaleX, scaleY);
        float drawW = svgW * fitScale;
        float drawH = svgH * fitScale;

        canvas.save();
        canvas.translate(cx, cy);
        canvas.rotate(angleDegrees * 3.14159265f / 180.f);
        canvas.drawSVG(*mSVG, -drawW * 0.5f, -drawH * 0.5f, drawW, drawH);
        canvas.restore();
    }

    /// Draw frame SVG by index.
    void drawFrameSVG(Canvas2D& canvas, int frame) {
        if (frame < 0 || frame >= static_cast<int>(mFrames.size())) return;

        auto& svg = mFrames[frame];
        if (!svg || !*svg) return;

        Rect r = this->bounds();
        canvas.drawSVG(*svg, r.left, r.top, r.width(), r.height());
    }

    /// Get frame index for value.
    int frameForValue(double value) const {
        if (mFrames.empty()) return 0;
        int numF = static_cast<int>(mFrames.size());
        int frame = static_cast<int>(value * (numF - 1) + 0.5);
        return std::clamp(frame, 0, numF - 1);
    }

    /// Get current frame based on widget value.
    int currentFrame() const {
        if constexpr (std::is_base_of_v<ParameterWidget, Base>) {
            return frameForValue(this->value());
        } else {
            return 0;
        }
    }

protected:
    std::shared_ptr<SVGDocument> mSVG;
    std::vector<std::shared_ptr<SVGDocument>> mFrames;
    std::shared_ptr<SVGDocument> mTrackSVG;
    std::shared_ptr<SVGDocument> mHandleSVG;
};

// ─────────────────────────────────────────────────────────────────────────────
// Ready-to-Use SVG Controls
// ─────────────────────────────────────────────────────────────────────────────

/// SVG-rendered rotary knob control.
///
/// The SVG is rotated based on the knob value. Use setSVG() to set
/// the knob graphic that will be rotated.
class MGFX_API SVGKnob : public SVGMixin<KnobBase> {
public:
    explicit SVGKnob(const Rect& bounds, int paramIdx = kNoParameter);

    /// Rotation range in degrees (default: 270)
    float rotationRange() const { return mRotationRange; }
    void setRotationRange(float degrees) { mRotationRange = degrees; setDirty(); }

    /// Start angle in degrees (default: -135, pointing lower-left)
    float startAngle() const { return mStartAngle; }
    void setStartAngle(float degrees) { mStartAngle = degrees; setDirty(); }

    void draw(Canvas2D& canvas) override;

private:
    float mRotationRange = 270.f;
    float mStartAngle = -135.f;
};

/// SVG-rendered linear slider control.
///
/// Use setTrackSVG() and setHandleSVG() to set the track and handle graphics.
class MGFX_API SVGSlider : public SVGMixin<SliderBase> {
public:
    explicit SVGSlider(const Rect& bounds, int paramIdx = kNoParameter);

    void draw(Canvas2D& canvas) override;
};

/// SVG-rendered button control.
///
/// Use setSVG() for normal state, or addFrameSVG() for multiple states
/// (normal, hover, pressed).
class MGFX_API SVGButton : public SVGMixin<ButtonBase> {
public:
    explicit SVGButton(const Rect& bounds);

    /// Set pressed state SVG (optional).
    void setPressedSVG(SVGDocument svg);
    void setPressedSVG(std::shared_ptr<SVGDocument> svg);

    void draw(Canvas2D& canvas) override;

private:
    std::shared_ptr<SVGDocument> mPressedSVG;
};

/// SVG-rendered switch control.
///
/// Use addFrameSVG() to add SVGs for each switch state.
class MGFX_API SVGSwitch : public SVGMixin<SwitchBase> {
public:
    explicit SVGSwitch(const Rect& bounds, int paramIdx = kNoParameter,
                       int numStates = 2);

    void draw(Canvas2D& canvas) override;
};

} // namespace mgfx
