#include "mgfx_controls_morphology.h"

#include <cmath>

namespace mgfx {

static constexpr float kPi = 3.14159265f;

MorphologyKnob::MorphologyKnob(const Rect& bounds, int paramIdx)
    : VectorMixin<KnobBase>(bounds, paramIdx)
{
    mStyle.roundness = 1.0f;
}

void MorphologyKnob::setMorphology(KnobMorphologyPreset preset)
{
    mMorphology = knobMorphology(preset);
    mCachedRadius = 0.f;
    setDirty();
}

void MorphologyKnob::setMorphology(const KnobMorphology& morphology)
{
    mMorphology = morphology;
    mCachedRadius = 0.f;
    setDirty();
}

void MorphologyKnob::rebuildScaledPath(float radius)
{
    if (std::abs(radius - mCachedRadius) > 0.5f && mMorphology.isValid()) {
        mScaledPath = mMorphology.scaledPath(radius);
        mCachedRadius = radius;
    }
}

void MorphologyKnob::draw(Canvas2D& canvas)
{
    Rect r = bounds();
    float cx = r.midX();
    float cy = r.midY();
    float radius = std::min(r.width(), r.height()) * 0.5f - 2.f;
    float innerRadius = radius * mMorphology.innerRadiusRatio();

    float angle = mStyle.knobAngleStart
                  + static_cast<float>(value()) * (mStyle.knobAngleEnd - mStyle.knobAngleStart);
    // Body rotation: angle is degrees clockwise from 12 o'clock, which maps
    // directly to canvas.rotate() (no -90 offset needed, unlike arc drawing).
    float bodyRad = angle * kPi / 180.f;

    if (mMorphology.isValid()) {
        rebuildScaledPath(radius);

        uint32_t body = mBodyColor ? mBodyColor : mStyle.fgColor;
        canvas.save();
        canvas.translate(cx, cy);
        canvas.rotate(bodyRad);
        canvas.setFillStyle(body);
        canvas.fill(mScaledPath);
        canvas.restore();
    } else {
        canvas.setFillStyle(mStyle.bgColor);
        canvas.beginPath();
        canvas.arc(cx, cy, radius, 0, 2.f * kPi, false);
        canvas.fill();
    }

    uint32_t face = mInnerFaceColor ? mInnerFaceColor : mStyle.bgColor;
    canvas.setFillStyle(face);
    canvas.beginPath();
    canvas.arc(cx, cy, innerRadius, 0, 2.f * kPi, false);
    canvas.fill();

    if (mShowValueArc) {
        float trackThickness = mStyle.knobTrackWidth;
        float arcRadius = innerRadius - trackThickness * 0.5f - 2.f;
        if (arcRadius > 4.f) {
            float startRad = (mStyle.knobAngleStart - 90.f) * kPi / 180.f;
            float endRad = (mStyle.knobAngleEnd - 90.f) * kPi / 180.f;
            float valueRad = (angle - 90.f) * kPi / 180.f;

            canvas.setStrokeStyle(mStyle.frameColor);
            canvas.setLineWidth(trackThickness);
            canvas.setLineCap(LineCap::Round);
            canvas.beginPath();
            canvas.arc(cx, cy, arcRadius, startRad, endRad, false);
            canvas.stroke();

            if (value() > 0.001) {
                canvas.setStrokeStyle(mStyle.fgColor);
                canvas.setLineWidth(trackThickness);
                canvas.setLineCap(LineCap::Round);
                canvas.beginPath();
                canvas.arc(cx, cy, arcRadius, startRad, valueRad, false);
                canvas.stroke();
            }
        }
    }

    if (mShowIndicator) {
        drawKnobIndicator(canvas, value(), 2.f, mStyle.textColor);
    }

    if (isMouseOver()) {
        canvas.setFillStyle(mStyle.highlightColor);
        canvas.beginPath();
        canvas.arc(cx, cy, innerRadius, 0, 2.f * kPi, false);
        canvas.fill();
    }

    if (isFocused()) {
        canvas.setStrokeStyle(mStyle.fgColor);
        canvas.setLineWidth(2.f);
        canvas.beginPath();
        canvas.arc(cx, cy, radius + 2.f, 0, 2.f * kPi, false);
        canvas.stroke();
    }
}

} // namespace mgfx
