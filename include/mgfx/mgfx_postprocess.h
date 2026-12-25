#pragma once

#include "mgfx_types.h"
#include <webgpu/webgpu.h>
#include <memory>
#include <string>
#include <vector>
#include <unordered_map>

namespace mgfx {

// Forward declaration
class PostProcessEffect;
class PostProcessPipeline;

// Context passed to effects during processing
struct PostProcessContext {
    WGPUDevice device = nullptr;
    WGPUQueue queue = nullptr;
    int width = 0;
    int height = 0;
    float time = 0.0f;
    WGPUTextureFormat format = WGPUTextureFormat_BGRA8Unorm;
};

// Base class for post-processing effects
class MGFX_API PostProcessEffect {
public:
    virtual ~PostProcessEffect() = default;

    // Effect identification
    virtual const char* name() const = 0;

    // Initialization - called when added to pipeline or on resize
    virtual bool initialize(const PostProcessContext& ctx) = 0;

    // Process the effect: read from input, write to output
    virtual void process(WGPUTextureView input, WGPUTextureView output,
                        WGPUCommandEncoder encoder, const PostProcessContext& ctx) = 0;

    // Enable/disable the effect
    void setEnabled(bool enabled) { enabled_ = enabled; }
    bool isEnabled() const { return enabled_; }

    // Parameter setters - override in derived classes
    virtual void setFloat(const std::string& name, float value);
    virtual void setInt(const std::string& name, int value);
    virtual void setVec2(const std::string& name, float x, float y);
    virtual void setVec3(const std::string& name, float x, float y, float z);
    virtual void setVec4(const std::string& name, float x, float y, float z, float w);

protected:
    friend class PostProcessPipeline;  // Allow pipeline to use helpers
    bool enabled_ = true;

    // Helper to create a render pipeline for full-screen effects
    static WGPURenderPipeline createFullscreenPipeline(
        WGPUDevice device,
        WGPUShaderModule shaderModule,
        WGPUBindGroupLayout bindGroupLayout,
        WGPUTextureFormat outputFormat);

    // Helper to create a sampler
    static WGPUSampler createLinearSampler(WGPUDevice device);
};

// Post-processing pipeline that manages a chain of effects
class MGFX_API PostProcessPipeline {
public:
    // Factory method
    static std::unique_ptr<PostProcessPipeline> Create(
        WGPUDevice device,
        WGPUQueue queue,
        int width,
        int height,
        WGPUTextureFormat format = WGPUTextureFormat_BGRA8Unorm);

    // A retained canvas can use a different format from the presentation surface.
    static std::unique_ptr<PostProcessPipeline> Create(
        WGPUDevice device, WGPUQueue queue, int width, int height,
        WGPUTextureFormat format, WGPUTextureFormat outputFormat);

    ~PostProcessPipeline();

    // Non-copyable
    PostProcessPipeline(const PostProcessPipeline&) = delete;
    PostProcessPipeline& operator=(const PostProcessPipeline&) = delete;

    // Effect management
    void addEffect(std::unique_ptr<PostProcessEffect> effect);
    void removeEffect(const std::string& name);
    void clearEffects();
    PostProcessEffect* getEffect(const std::string& name);
    const std::vector<std::unique_ptr<PostProcessEffect>>& effects() const { return effects_; }

    // Enable/disable entire pipeline
    void setEnabled(bool enabled) { enabled_ = enabled; }
    bool isEnabled() const { return enabled_; }

    // Get the texture that Skia should render to
    // When pipeline is enabled, returns the scene texture
    // When disabled, returns nullptr (render directly to swapchain)
    WGPUTexture sceneTexture() const { return sceneTexture_; }
    WGPUTextureView sceneTextureView() const { return sceneTextureView_; }

    // Process the effect chain and blit result to output
    // outputPass should be the swapchain render pass
    void process(WGPURenderPassEncoder outputPass, float time = 0.0f);

    // Resize internal textures
    bool resize(int width, int height);

    // Set the effective resolution for effects (for when canvas is smaller than window)
    // This affects the resolution passed to shaders but not the texture sizes
    void setEffectResolution(int width, int height);

    // Dimensions (texture size)
    int width() const { return width_; }
    int height() const { return height_; }

    // Effect resolution (may differ from texture size)
    int effectWidth() const { return effectWidth_ > 0 ? effectWidth_ : width_; }
    int effectHeight() const { return effectHeight_ > 0 ? effectHeight_ : height_; }
    WGPUTextureFormat format() const { return format_; }

private:
    PostProcessPipeline(WGPUDevice device, WGPUQueue queue, int width, int height, WGPUTextureFormat format);

    bool initialize(WGPUTextureFormat outputFormat);
    bool createTextures(bool needIntermediates);
    void releaseTextures();
    bool createBlitPipeline(WGPUTextureFormat outputFormat);
    void releaseBlitPipeline();

    WGPUDevice device_ = nullptr;
    WGPUQueue queue_ = nullptr;
    int width_ = 0;
    int height_ = 0;
    int effectWidth_ = 0;   // Effective resolution for effects (0 = use texture size)
    int effectHeight_ = 0;
    WGPUTextureFormat format_ = WGPUTextureFormat_BGRA8Unorm;
    bool enabled_ = true;

    // Scene texture (Skia renders here)
    WGPUTexture sceneTexture_ = nullptr;
    WGPUTextureView sceneTextureView_ = nullptr;

    // Ping-pong buffers for effect chain
    WGPUTexture pingTexture_ = nullptr;
    WGPUTextureView pingView_ = nullptr;
    WGPUTexture pongTexture_ = nullptr;
    WGPUTextureView pongView_ = nullptr;

    // Blit pipeline (for final output to swapchain)
    WGPURenderPipeline blitPipeline_ = nullptr;
    WGPUBindGroupLayout blitLayout_ = nullptr;
    WGPUBindGroup blitBindGroup_ = nullptr;
    WGPUSampler blitSampler_ = nullptr;

    // Effects chain
    std::vector<std::unique_ptr<PostProcessEffect>> effects_;
};

} // namespace mgfx
