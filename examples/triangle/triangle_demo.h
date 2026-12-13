#pragma once

#include <mgfx/mgfx.h>
#include <webgpu/webgpu.h>

class TriangleDemo {
public:
    explicit TriangleDemo(mgfx::Context& ctx);
    ~TriangleDemo();

    // Non-copyable
    TriangleDemo(const TriangleDemo&) = delete;
    TriangleDemo& operator=(const TriangleDemo&) = delete;

    void onRender(WGPURenderPassEncoder encoder);
    void onEvent(const mgfx::Event& event);
    bool shouldClose() const { return shouldClose_; }

private:
    mgfx::Context& ctx_;
    mgfx::Window* window_;

    WGPUShaderModule shaderModule_ = nullptr;
    WGPURenderPipeline pipeline_ = nullptr;
    bool shouldClose_ = false;

    void createPipeline();
};
