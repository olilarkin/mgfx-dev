#pragma once

#ifdef __APPLE__

#include "FilamentWidgetSystem.h"

#include "mgfx_controls.h"

#include <filament/MaterialInstance.h>
#include <filament/IndexBuffer.h>
#include <filament/VertexBuffer.h>

#include <memory>

namespace mgfx::filament_widget {

// MGFX widget that renders a Filament-shaded PBR sphere into its rect via
// the IOSurface bridge. Inherits drag-to-value from `mgfx::KnobBase`; the
// only widget-specific behaviour is the per-frame Filament render in `draw()`.
class PBRKnob : public mgfx::KnobBase {
public:
    PBRKnob(const mgfx::Rect& bounds,
            FilamentWidgetSystem* system,
            int paramIdx = mgfx::ParameterWidget::kNoParameter);
    ~PBRKnob() override;

    void draw(mgfx::Canvas2D& canvas) override;

    void setBaseColor(float r, float g, float b);
    void setRoughness(float r);
    void setMetallic(float m);

    void setCameraElevation(float degrees);
    void setCameraAzimuth(float degrees);
    void setCameraDistance(float dist);
    void setCameraFov(float degrees);

    float cameraElevation() const { return mCamElevDeg; }
    float cameraAzimuth() const { return mCamAzimDeg; }
    float cameraDistance() const { return mCamDist; }
    float cameraFov() const { return mCamFovDeg; }
    float roughness() const { return mRoughness; }
    float metallic() const { return mMetallic; }
    filament::math::float4 baseColor() const { return mBaseColor; }

private:
    void buildKnob();
    void ensureSlotSize();
    void updateCamera();

    FilamentWidgetSystem* mSystem = nullptr;
    std::unique_ptr<Slot> mSlot;

    filament::MaterialInstance* mMaterialInstance = nullptr;
    filament::VertexBuffer* mVb = nullptr;
    filament::IndexBuffer*  mIb = nullptr;
    utils::Entity mKnobEntity;

    int mLastPixelW = 0;
    int mLastPixelH = 0;

    float mCamElevDeg = 50.0f;
    float mCamAzimDeg = 0.0f;
    float mCamDist = 3.8f;
    float mCamFovDeg = 28.0f;

    float mRoughness = 0.25f;
    float mMetallic  = 1.0f;
    filament::math::float4 mBaseColor{0.95f, 0.95f, 0.95f, 1.0f};
};

}  // namespace mgfx::filament_widget

#endif  // __APPLE__
