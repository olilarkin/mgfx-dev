#pragma once

#include "mgfx_controls_vector.h"
#include "mgfx_knob_morphology.h"
#include "mgfx_knob_material.h"

#include "include/core/SkRefCnt.h"

#include <optional>
#include <vector>

class SkShader;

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

    bool showInnerFace() const { return mShowInnerFace; }
    void setShowInnerFace(bool show) { mShowInnerFace = show; setDirty(); }

    bool showFocusRing() const { return mShowFocusRing; }
    void setShowFocusRing(bool show) { mShowFocusRing = show; setDirty(); }

    float trackRadius() const { return mTrackRadius; }
    void setTrackRadius(float r) { mTrackRadius = r; setDirty(); }

    float bodyScale() const { return mBodyScale; }
    void setBodyScale(float s) { mBodyScale = s; mCachedRadius = 0.f; mScaledPaths.clear(); setDirty(); }

    uint32_t bodyColor() const { return mBodyColor; }
    void setBodyColor(uint32_t color) { mBodyColor = color; setDirty(); }

    uint32_t detailColor() const { return mDetailColor; }
    void setDetailColor(uint32_t color) { mDetailColor = color; setDirty(); }

    bool showDetail() const { return mShowDetail; }
    void setShowDetail(bool show) { mShowDetail = show; setDirty(); }

    uint32_t innerFaceColor() const { return mInnerFaceColor; }
    void setInnerFaceColor(uint32_t color) { mInnerFaceColor = color; setDirty(); }

    void setMaterial(const KnobMaterial& material);
    const KnobMaterial* material() const;
    bool hasMaterial() const { return mMaterial.has_value(); }
    void clearMaterial();

    void setDetailMaterial(const KnobMaterial& material);
    const KnobMaterial* detailMaterial() const;
    bool hasDetailMaterial() const { return mDetailMaterial.has_value(); }
    void clearDetailMaterial();

    void draw(Canvas2D& canvas) override;

    bool onMouseDown(float x, float y, MouseButton btn, Modifiers mods) override;
    bool onMouseUp(float x, float y, MouseButton btn, Modifiers mods) override;
    void onMouseEnter() override;
    void onMouseLeave() override;

private:
    void rebuildScaledPaths(float radius);
    void updateAnimation();
    sk_sp<SkShader> makeShaderForMaterial(const KnobMaterial& mat, float radius, float bodyRad);
    void drawMaterialBody(Canvas2D& canvas, float cx, float cy, float radius, float bodyRad);
    void drawInnerFace(Canvas2D& canvas, float cx, float cy, float innerRadius);

    KnobMorphology mMorphology;
    std::vector<Path2D> mScaledPaths;
    float mCachedRadius = 0.f;
    bool mShowValueArc = true;
    bool mShowIndicator = false;
    bool mShowInnerFace = false;
    bool mShowFocusRing = true;
    float mTrackRadius = 0.f; // 0 = auto (inside inner radius)
    float mBodyScale = 1.f;  // ratio of body to widget bounds (< 1 leaves room for arc outside)
    bool mShowDetail = true;
    uint32_t mBodyColor = 0;
    uint32_t mDetailColor = 0;
    uint32_t mInnerFaceColor = 0;

    std::optional<KnobMaterial> mMaterial;
    std::optional<KnobMaterial> mDetailMaterial;
    RuntimeShader mMaterialShader;
    float mPressAmount = 0.f;
    float mPressTarget = 0.f;
    float mHoverAmount = 0.f;
    float mHoverTarget = 0.f;
};

} // namespace mgfx
