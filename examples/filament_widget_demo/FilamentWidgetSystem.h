#pragma once

// Per-window host for Filament-rendered MGFX widgets.
//
// Owns a single `filament::Engine` shared by every PBR widget in the window,
// loads the IBL once, and registers a post-Skia/Graphite-submit callback that
// ends IOSurface access for every widget that rendered this frame.
//
// Each widget creates its own `Slot` (bridge + SwapChain + Renderer + Scene +
// View + Camera) so it can render into its own IOSurface and have its own
// scene contents. Widgets call `registerActive(slot)` after they sample the
// bridge image so the host knows to call `endAccess()` for them once Skia
// has submitted.

#ifdef __APPLE__

#include "mgfx_iosurface_texture.h"

#include <filament/Camera.h>
#include <filament/Engine.h>
#include <filament/IndirectLight.h>
#include <filament/LightManager.h>
#include <filament/Material.h>
#include <filament/Renderer.h>
#include <filament/Scene.h>
#include <filament/Skybox.h>
#include <filament/SwapChain.h>
#include <filament/View.h>

#include <math/vec3.h>

#include <utils/Entity.h>

#include <memory>
#include <string>
#include <vector>

namespace mgfx { class Window; }

namespace mgfx::filament_widget {

struct Slot {
    std::unique_ptr<mgfx::IOSurfaceTexture> bridge;
    filament::SwapChain* swapChain = nullptr;
    filament::Renderer* renderer = nullptr;
    filament::Scene* scene = nullptr;
    filament::View* view = nullptr;
    filament::Camera* camera = nullptr;
    utils::Entity cameraEntity;
};

class FilamentWidgetSystem {
public:
    // `iblPrefix` is the cmgen --deploy basename: loads `<prefix>_ibl.ktx`
    // and `<prefix>_skybox.ktx`. Pass empty to skip IBL (widgets will look
    // black under metallic shading; not recommended).
    FilamentWidgetSystem(mgfx::Window* window,
                         const std::string& iblPrefix,
                         float iblIntensity = 30000.0f);
    ~FilamentWidgetSystem();

    FilamentWidgetSystem(const FilamentWidgetSystem&) = delete;
    FilamentWidgetSystem& operator=(const FilamentWidgetSystem&) = delete;

    filament::Engine* engine() const { return mEngine; }
    filament::IndirectLight* indirectLight() const { return mIndirectLight; }
    filament::Skybox* skybox() const { return mSkybox; }
    mgfx::Window* window() const { return mWindow; }

    void setIblIntensity(float intensity);
    float iblIntensity() const { return mIblIntensity; }
    void setIblRotation(float degrees);
    float iblRotation() const { return mIblRotationDeg; }

    void setSunEnabled(bool enabled);
    bool sunEnabled() const { return mSunEnabled; }
    void setSunIntensity(float intensity);
    float sunIntensity() const { return mSunIntensity; }
    void setSunDirection(filament::math::float3 dir);
    filament::math::float3 sunDirection() const { return mSunDir; }
    void setSunColor(filament::math::float3 color);
    filament::math::float3 sunColor() const { return mSunColor; }

    void setExposure(float aperture, float shutterSpeed, float sensitivity);
    float exposureAperture() const { return mAperture; }
    float exposureShutter() const { return mShutter; }
    float exposureSensitivity() const { return mSensitivity; }

    filament::Material* sphereMaterial() const { return mSphereMaterial; }

    // Build / tear down a per-widget rendering slot.
    std::unique_ptr<Slot> createSlot(int pixelW, int pixelH);
    void destroySlot(std::unique_ptr<Slot> slot);

    // Widgets call this immediately after `bridge->beginAccess()` so the
    // host can issue the matching `endAccess()` once Skia/Graphite has
    // submitted its WGPU commands.
    void registerActive(Slot* slot);

private:
    void loadIbl(const std::string& prefix, float intensity);
    void compileSphereMaterial();

    mgfx::Window* mWindow = nullptr;
    filament::Engine* mEngine = nullptr;
    filament::IndirectLight* mIndirectLight = nullptr;
    filament::Skybox* mSkybox = nullptr;
    filament::Material* mSphereMaterial = nullptr;

    utils::Entity mSunEntity;
    bool mSunEnabled = false;
    float mSunIntensity = 80000.0f;
    filament::math::float3 mSunDir{0.0f, -1.0f, -0.5f};
    filament::math::float3 mSunColor{1.0f, 1.0f, 1.0f};

    float mAperture = 16.0f;
    float mShutter = 1.0f / 15.0f;
    float mSensitivity = 800.0f;

    float mIblIntensity = 5000.0f;
    float mIblRotationDeg = 0.0f;
    std::vector<Slot*> mActiveThisFrame;
    std::vector<Slot*> mAllSlots;
};

}  // namespace mgfx::filament_widget

#endif  // __APPLE__
