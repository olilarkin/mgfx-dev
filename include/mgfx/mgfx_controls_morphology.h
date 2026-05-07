#pragma once

#include "mgfx_controls_vector.h"
#include "mgfx_knob_morphology.h"

namespace mgfx {

class MGFX_API MorphologyKnob : public VectorMixin<KnobBase> {
public:
    explicit MorphologyKnob(const Rect& bounds, int paramIdx = kNoParameter);

    void setMorphology(KnobMorphologyPreset preset);
    void setMorphology(const KnobMorphology& morphology);
    const KnobMorphology& morphology() const { return mMorphology; }

    bool showValueArc() const { return mShowValueArc; }
    void setShowValueArc(bool show) { mShowValueArc = show; setDirty(); }

    bool showIndicator() const { return mShowIndicator; }
    void setShowIndicator(bool show) { mShowIndicator = show; setDirty(); }

    uint32_t bodyColor() const { return mBodyColor; }
    void setBodyColor(uint32_t color) { mBodyColor = color; setDirty(); }

    uint32_t innerFaceColor() const { return mInnerFaceColor; }
    void setInnerFaceColor(uint32_t color) { mInnerFaceColor = color; setDirty(); }

    void draw(Canvas2D& canvas) override;

private:
    void rebuildScaledPath(float radius);

    KnobMorphology mMorphology;
    Path2D mScaledPath;
    float mCachedRadius = 0.f;
    bool mShowValueArc = true;
    bool mShowIndicator = true;
    uint32_t mBodyColor = 0;
    uint32_t mInnerFaceColor = 0;
};

} // namespace mgfx
