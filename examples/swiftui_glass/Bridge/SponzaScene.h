#pragma once
#include "deferred_settings.h"
#include <webgpu/webgpu.h>
#include <memory>
#include <string>

namespace mgfx { class Context; }
class DeferredRenderingExample;

// Owns the existing WebGPU renderer without exposing its example helpers to
// the Objective-C++ bridge (other examples define some of the same helpers).
class SponzaScene {
public:
    SponzaScene(mgfx::Context& context, const std::string& path);
    ~SponzaScene();
    bool loaded() const;
    float timeOfDay() const;
    void applySettings(const MGFXDeferredSettings& settings, bool resetCamera);
    void update(float dt);
    void render(WGPURenderPassEncoder pass);
    void look(float x, float y);
    void zoom(float amount);
    void move(int direction, bool pressed);
    void clearInput();
private:
    std::unique_ptr<DeferredRenderingExample> renderer_;
    bool firstPerson_ = true;
};
