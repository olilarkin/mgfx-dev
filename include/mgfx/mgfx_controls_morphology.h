#pragma once

#include "mgfx_controls_vector.h"
#include "mgfx_knob_material.h"
#include "mgfx_knob_morphology.h"

#include "include/core/SkRefCnt.h"

#include <array>
#include <optional>
#include <vector>

class SkShader;
namespace skgpu::graphite {
class Recorder;
}

namespace mgfx {

class MGFX_API MorphologyKnob : public VectorMixin<KnobBase> {
public:
    explicit MorphologyKnob(const Rect& bounds, int paramIdx = kNoParameter);

    ~MorphologyKnob() override;
    void setMorphology(KnobMorphologyPreset preset);
    void setMorphology(const KnobMorphology& morphology);
    const KnobMorphology& morphology() const { return mMorphology; }

    bool showValueArc() const { return mShowValueArc; }
    void setShowValueArc(bool show) {
        mShowValueArc = show;
        setDirty(false);
    }

    bool showIndicator() const { return mShowIndicator; }
    void setShowIndicator(bool show) {
        mShowIndicator = show;
        setDirty(false);
    }

    bool showInnerFace() const { return mShowInnerFace; }
    void setShowInnerFace(bool show) {
        mShowInnerFace = show;
        setDirty(false);
    }

    bool showFocusRing() const { return mShowFocusRing; }
    void setShowFocusRing(bool show) {
        mShowFocusRing = show;
        setDirty(false);
    }

    float trackRadius() const { return mTrackRadius; }
    void setTrackRadius(float r) {
        mTrackRadius = r;
        setDirty(false);
    }

    float bodyScale() const { return mBodyScale; }
    void setBodyScale(float s) {
        if (mBodyScale == s)
            return;
        mBodyScale = s;
        mCachedRadius = 0.f;
        mScaledPaths.clear();
        setDirty(false);
    }

    uint32_t bodyColor() const { return mBodyColor; }
    void setBodyColor(uint32_t color) {
        mBodyColor = color;
        setDirty(false);
    }

    uint32_t detailColor() const { return mDetailColor; }
    void setDetailColor(uint32_t color) {
        mDetailColor = color;
        setDirty(false);
    }

    bool showDetail() const { return mShowDetail; }
    void setShowDetail(bool show) {
        mShowDetail = show;
        setDirty(false);
    }

    uint32_t innerFaceColor() const { return mInnerFaceColor; }
    void setInnerFaceColor(uint32_t color) {
        mInnerFaceColor = color;
        setDirty(false);
    }

    void setMaterial(const KnobMaterial& material);
    const KnobMaterial* material() const;
    bool hasMaterial() const { return mMaterial.has_value(); }
    void clearMaterial();

    // Unassigned solid layers inherit the body. Details default to flat ink.
    void setLayerMaterial(MorphologyLayerRole role, const KnobMaterial& material);
    void clearLayerMaterial(MorphologyLayerRole role);
    const KnobMaterial* layerMaterial(MorphologyLayerRole role) const;

    void setDetailMaterial(const KnobMaterial& material);
    const KnobMaterial* detailMaterial() const;
    bool hasDetailMaterial() const { return detailMaterial() != nullptr; }
    void clearDetailMaterial();

    void draw(Canvas2D& canvas) override;
    // Render a size proof without changing hit bounds, focus or animation state.
    void drawPreview(Canvas2D& canvas, const Rect& rect);

    bool onMouseDown(float x, float y, MouseButton btn, Modifiers mods) override;
    bool onMouseUp(float x, float y, MouseButton btn, Modifiers mods) override;
    void onMouseEnter() override;
    void onMouseLeave() override;

private:
    void drawAt(Canvas2D& canvas, const Rect& rect, bool interactive);
    void rebuildScaledPaths(float radius);
    void updateAnimation();
    sk_sp<SkShader> makeShaderForMaterial(const KnobMaterial& mat, float radius, float bodyRad,
                                          int layer);
    void drawMaterialBody(Canvas2D& canvas, float cx, float cy, float radius, float bodyRad);
    void drawInnerFace(Canvas2D& canvas, float cx, float cy, float innerRadius);

    KnobMorphology mMorphology;
    std::vector<Path2D> mScaledPaths;
    float mCachedRadius = 0.f;
    bool mShowValueArc = true;
    bool mShowIndicator = false;
    bool mShowInnerFace = false;
    bool mShowFocusRing = true;
    float mTrackRadius = 0.f;  // 0 = auto (inside inner radius)
    float mBodyScale = 1.f;    // ratio of body to widget bounds (< 1 leaves room for arc outside)
    bool mShowDetail = true;
    uint32_t mBodyColor = 0;
    uint32_t mDetailColor = 0;
    uint32_t mInnerFaceColor = 0;

    std::optional<KnobMaterial> mMaterial;
    std::array<std::optional<KnobMaterial>, static_cast<size_t>(MorphologyLayerRole::Count)>
        mLayers;
    std::vector<sk_sp<SkShader>> mContours;
    skgpu::graphite::Recorder* mContourRecorder = nullptr;  // Non-owning cache key, null for raster
    RuntimeShader mMaterialShader;
    float mPressAmount = 0.f;
    float mPressTarget = 0.f;
    float mHoverAmount = 0.f;
    float mHoverTarget = 0.f;
};

}  // namespace mgfx
