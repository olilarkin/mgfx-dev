#pragma once

#include "mgfx.h"
#include <webgpu/webgpu.h>

// Forward declaration
struct NVGcontext;
struct DemoData;

class NanoVGDemo {
public:
    explicit NanoVGDemo(mgfx::Context& ctx);
    ~NanoVGDemo();

    // Non-copyable
    NanoVGDemo(const NanoVGDemo&) = delete;
    NanoVGDemo& operator=(const NanoVGDemo&) = delete;

    void onRender(WGPURenderPassEncoder encoder);
    void onEvent(const mgfx::Event& event);
    void onImGui();
    bool shouldClose() const { return shouldClose_; }

private:
    mgfx::Window* window_;
    NVGcontext* vg_ = nullptr;
    DemoData* demoData_ = nullptr;
    bool shouldClose_ = false;

    // Animation state
    float time_ = 0.0f;
    float mx_ = 0.0f;
    float my_ = 0.0f;

    // Demo options
    bool blowup_ = false;

    // Load demo assets with correct paths for this project
    int loadAssets();
    void freeAssets();
};
