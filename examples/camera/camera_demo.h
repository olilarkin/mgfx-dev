#pragma once

#include <mgfx/mgfx.h>
#include <mgfx/mgfx_camera.h>
#include <webgpu/webgpu.h>
#include <vector>
#include <string>

class CameraDemo {
public:
    // Available post-processing effects
    enum class Effect {
        None,
        Grayscale,
        Sepia,
        Invert,
        Vignette,
        Pixelate,
        EdgeDetect,
        Posterize,
        ChromaticAberration,
        Count
    };

    static const char* effectName(Effect e);

    explicit CameraDemo(mgfx::Context& ctx);
    ~CameraDemo();

    // Non-copyable
    CameraDemo(const CameraDemo&) = delete;
    CameraDemo& operator=(const CameraDemo&) = delete;

    void onUpdate(float deltaTime);
    void onRender(WGPURenderPassEncoder encoder);
    void onImGui();
    bool onEvent(const mgfx::Event& event);

    bool shouldClose() const { return shouldClose_; }

private:
    void createPipeline();
    void createBindGroup();
    void createEffectPipelines();
    void openCamera(int index);

    mgfx::Context& ctx_;
    mgfx::Window* window_;
    mgfx::Camera camera_;

    // Available cameras
    std::vector<mgfx::Camera::Info> cameras_;
    int selectedCamera_ = 0;

    // Current effect
    Effect currentEffect_ = Effect::None;
    float effectStrength_ = 1.0f;
    int pixelateSize_ = 8;

    // WebGPU resources for fullscreen quad rendering
    WGPUShaderModule shaderModule_ = nullptr;
    WGPURenderPipeline pipeline_ = nullptr;
    WGPUBindGroupLayout bindGroupLayout_ = nullptr;
    WGPUBindGroup bindGroup_ = nullptr;
    WGPUSampler sampler_ = nullptr;

    // Effect pipelines (one per effect)
    WGPUShaderModule effectShaders_[static_cast<int>(Effect::Count)] = {};
    WGPURenderPipeline effectPipelines_[static_cast<int>(Effect::Count)] = {};
    WGPUBindGroupLayout effectBindGroupLayout_ = nullptr;
    WGPUBuffer effectUniformBuffer_ = nullptr;

    // Placeholder texture (shown before camera frame)
    WGPUTexture placeholderTexture_ = nullptr;
    WGPUTextureView placeholderTextureView_ = nullptr;

    bool shouldClose_ = false;
    bool hasFrame_ = false;
};
