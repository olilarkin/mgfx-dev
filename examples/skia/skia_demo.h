#pragma once

#include "src/mgfx.h"
#include <webgpu/webgpu.h>
#include "include/core/SkBitmap.h"

class SkiaDemo {
public:
    explicit SkiaDemo(mgfx::Context& ctx);
    ~SkiaDemo();

    // Non-copyable
    SkiaDemo(const SkiaDemo&) = delete;
    SkiaDemo& operator=(const SkiaDemo&) = delete;

    void onRender(WGPURenderPassEncoder encoder);
    void onEvent(const mgfx::Event& event);
    bool shouldClose() const { return shouldClose_; }

    static constexpr int kWidth = 816;
    static constexpr int kHeight = 464;

private:
    mgfx::Context& ctx_;
    SkBitmap bitmap_;

    // WebGPU resources
    WGPUShaderModule shaderModule_ = nullptr;
    WGPUTexture texture_ = nullptr;
    WGPUTextureView textureView_ = nullptr;
    WGPUSampler sampler_ = nullptr;
    WGPUBindGroupLayout bindGroupLayout_ = nullptr;
    WGPUBindGroup bindGroup_ = nullptr;
    WGPUPipelineLayout pipelineLayout_ = nullptr;
    WGPURenderPipeline pipeline_ = nullptr;
    bool shouldClose_ = false;

    void createTexture();
    void createPipeline();
};
