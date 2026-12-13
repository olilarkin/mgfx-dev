#pragma once

#include "mgfx_types.h"
#include <webgpu/webgpu.h>
#include <memory>
#include <functional>
#include <array>

namespace mgfx {

// Callback for rendering the scene to the HDR buffer
// The callback receives a render pass encoder configured for HDR rendering
using BloomSceneRenderCallback = std::function<void(WGPURenderPassEncoder encoder,
                                                      int width, int height)>;

// Configuration for bloom effect
struct BloomConfig {
    float threshold = 0.8f;           // Brightness threshold for bloom extraction
    float intensity = 1.5f;           // Overall bloom intensity (strength)
    int blurPasses = 4;               // Number of blur pyramid levels (1-5)
    bool enableToneMapping = true;    // Apply Reinhard tone mapping
    bool enableGammaCorrection = true;// Apply gamma correction (1/2.2)

    // Blur level weights for composite pass
    // Default: progressively decreasing contribution from smaller mips
    float blurWeights[5] = {0.5f, 0.3f, 0.2f, 0.1f, 0.05f};
};

// Reusable bloom post-processing effect
//
// Usage:
//   1. Create BloomEffect with device, queue, and dimensions
//   2. Call render() each frame with a scene render callback
//   3. The final composited result is rendered to the provided render pass
//
// The bloom pipeline:
//   1. Scene pass: User renders HDR content to internal RGBA16Float texture
//   2. Threshold pass: Extract bright pixels above threshold
//   3. Blur passes: Separable Gaussian blur on downsample pyramid (5 levels)
//   4. Composite pass: Blend original scene + bloom with tone mapping
//
class MGFX_API BloomEffect {
public:
    static constexpr int kMaxBlurLevels = 5;
    static constexpr WGPUTextureFormat kHDRFormat = WGPUTextureFormat_RGBA16Float;

    // Create bloom effect with specified render dimensions
    // The internal textures use RGBA16Float for HDR
    // sampleCount: 1 or 4 for MSAA on scene pass
    static std::unique_ptr<BloomEffect> Create(
        WGPUDevice device,
        WGPUQueue queue,
        int width,
        int height,
        int sampleCount = 1
    );

    ~BloomEffect();

    // Non-copyable
    BloomEffect(const BloomEffect&) = delete;
    BloomEffect& operator=(const BloomEffect&) = delete;

    // Configuration
    const BloomConfig& config() const { return config_; }
    void setConfig(const BloomConfig& config);
    void setThreshold(float threshold);
    void setIntensity(float intensity);
    void setBlurPasses(int passes);

    // Dimensions
    int width() const { return width_; }
    int height() const { return height_; }
    int sampleCount() const { return sampleCount_; }

    // Resize internal textures (call on window resize)
    bool resize(int newWidth, int newHeight);

    // Change MSAA sample count (recreates scene resources)
    void setSampleCount(int sampleCount);

    // Render the full bloom pipeline
    // 1. sceneCallback renders to internal HDR texture (with optional MSAA)
    // 2. Threshold, blur, and composite passes run automatically
    // 3. Result is rendered to outputEncoder (usually the window's render pass)
    void render(
        const BloomSceneRenderCallback& sceneCallback,
        WGPURenderPassEncoder outputEncoder,
        WGPUTextureFormat outputFormat
    );

    // Get the scene texture view (after renderScene)
    WGPUTextureView getSceneTextureView() const { return sceneResolveView_; }

    // Get a specific bloom texture view (after renderBloom)
    WGPUTextureView getBloomTextureView(int level) const;

    // Advanced: Render just the scene pass (for custom pipelines)
    void renderScene(const BloomSceneRenderCallback& sceneCallback,
                     float clearR = 0.0f, float clearG = 0.0f,
                     float clearB = 0.0f, float clearA = 1.0f);

    // Advanced: Render threshold and blur passes (after renderScene)
    void renderBloom();

    // Advanced: Render composite pass to external render pass
    void renderComposite(WGPURenderPassEncoder encoder,
                         WGPUTextureFormat outputFormat);

private:
    BloomEffect(WGPUDevice device, WGPUQueue queue, int width, int height, int sampleCount);

    bool initialize();
    bool createSceneResources();
    void releaseSceneResources();
    bool createPostProcessResources();
    void releasePostProcessResources();
    bool createPipelines();
    void releasePipelines();

    void renderThresholdPass();
    void renderBlurPasses();
    void updateCompositeBindGroup(WGPUTextureFormat outputFormat);
    void ensureCompositePipeline(WGPUTextureFormat outputFormat);

    // Blur pyramid level dimensions (level 0 = half resolution), preserving aspect ratio
    uint32_t levelWidth(int level) const {
        uint32_t w = static_cast<uint32_t>(width_) >> (level + 1);
        return w < 1 ? 1 : w;
    }
    uint32_t levelHeight(int level) const {
        uint32_t h = static_cast<uint32_t>(height_) >> (level + 1);
        return h < 1 ? 1 : h;
    }

    WGPUDevice device_ = nullptr;
    WGPUQueue queue_ = nullptr;
    int width_ = 0;
    int height_ = 0;
    int sampleCount_ = 1;
    BloomConfig config_;

    // Scene textures (HDR)
    WGPUTexture sceneMsaaTexture_ = nullptr;
    WGPUTextureView sceneMsaaView_ = nullptr;
    WGPUTexture sceneResolveTexture_ = nullptr;
    WGPUTextureView sceneResolveView_ = nullptr;
    WGPUTexture sceneDepthTexture_ = nullptr;
    WGPUTextureView sceneDepthView_ = nullptr;

    // Post-process textures
    WGPUTexture thresholdTexture_ = nullptr;
    WGPUTextureView thresholdView_ = nullptr;
    std::array<WGPUTexture, kMaxBlurLevels> blurTexturesA_ = {};
    std::array<WGPUTextureView, kMaxBlurLevels> blurViewsA_ = {};
    std::array<WGPUTexture, kMaxBlurLevels> blurTexturesB_ = {};
    std::array<WGPUTextureView, kMaxBlurLevels> blurViewsB_ = {};

    // Uniform buffers
    WGPUBuffer thresholdUniform_ = nullptr;
    WGPUBuffer blurUniform_ = nullptr;
    WGPUBuffer compositeUniform_ = nullptr;
    WGPUSampler sampler_ = nullptr;

    // Threshold pipeline
    WGPURenderPipeline thresholdPipeline_ = nullptr;
    WGPUBindGroupLayout thresholdLayout_ = nullptr;
    WGPUBindGroup thresholdBindGroup_ = nullptr;

    // Blur pipeline
    WGPURenderPipeline blurPipeline_ = nullptr;
    WGPUBindGroupLayout blurLayout_ = nullptr;
    std::array<WGPUBindGroup, kMaxBlurLevels> blurBindGroupsH_ = {};
    std::array<WGPUBindGroup, kMaxBlurLevels> blurBindGroupsV_ = {};

    // Composite pipeline (created lazily based on output format)
    WGPURenderPipeline compositePipeline_ = nullptr;
    WGPUBindGroupLayout compositeLayout_ = nullptr;
    WGPUBindGroup compositeBindGroup_ = nullptr;
    WGPUTextureFormat currentOutputFormat_ = WGPUTextureFormat_Undefined;
};

} // namespace mgfx
