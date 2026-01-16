#pragma once

#include "mgfx_postprocess.h"

namespace mgfx {

// ─────────────────────────────────────────────────────────────────────────────
// Vignette Effect - Edge darkening
// ─────────────────────────────────────────────────────────────────────────────

class MGFX_API VignetteEffect : public PostProcessEffect {
public:
    VignetteEffect();
    ~VignetteEffect() override;

    const char* name() const override { return "vignette"; }
    bool initialize(const PostProcessContext& ctx) override;
    void process(WGPUTextureView input, WGPUTextureView output,
                WGPUCommandEncoder encoder, const PostProcessContext& ctx) override;
    void setFloat(const std::string& name, float value) override;

    // Parameters
    float intensity = 0.5f;   // Darkness intensity (0-1)
    float radius = 0.75f;     // Inner radius where vignette starts (0-1)
    float softness = 0.45f;   // Falloff softness (0-1)

private:
    void releaseResources();

    WGPURenderPipeline pipeline_ = nullptr;
    WGPUBindGroupLayout layout_ = nullptr;
    WGPUBuffer uniformBuffer_ = nullptr;
    WGPUSampler sampler_ = nullptr;
    WGPUTextureFormat format_ = WGPUTextureFormat_BGRA8Unorm;
};

// ─────────────────────────────────────────────────────────────────────────────
// Pixelate Effect - Retro pixelation
// ─────────────────────────────────────────────────────────────────────────────

class MGFX_API PixelateEffect : public PostProcessEffect {
public:
    PixelateEffect();
    ~PixelateEffect() override;

    const char* name() const override { return "pixelate"; }
    bool initialize(const PostProcessContext& ctx) override;
    void process(WGPUTextureView input, WGPUTextureView output,
                WGPUCommandEncoder encoder, const PostProcessContext& ctx) override;
    void setFloat(const std::string& name, float value) override;

    // Parameters
    float pixelSize = 8.0f;   // Size of each pixel block

private:
    void releaseResources();

    WGPURenderPipeline pipeline_ = nullptr;
    WGPUBindGroupLayout layout_ = nullptr;
    WGPUBuffer uniformBuffer_ = nullptr;
    WGPUSampler sampler_ = nullptr;
    WGPUTextureFormat format_ = WGPUTextureFormat_BGRA8Unorm;
};

// ─────────────────────────────────────────────────────────────────────────────
// Chromatic Aberration Effect - RGB channel separation
// ─────────────────────────────────────────────────────────────────────────────

class MGFX_API ChromaticAberrationEffect : public PostProcessEffect {
public:
    ChromaticAberrationEffect();
    ~ChromaticAberrationEffect() override;

    const char* name() const override { return "chromatic"; }
    bool initialize(const PostProcessContext& ctx) override;
    void process(WGPUTextureView input, WGPUTextureView output,
                WGPUCommandEncoder encoder, const PostProcessContext& ctx) override;
    void setFloat(const std::string& name, float value) override;

    // Parameters
    float amount = 0.005f;    // Separation amount (0-0.1)
    float angle = 0.0f;       // Direction angle in radians

private:
    void releaseResources();

    WGPURenderPipeline pipeline_ = nullptr;
    WGPUBindGroupLayout layout_ = nullptr;
    WGPUBuffer uniformBuffer_ = nullptr;
    WGPUSampler sampler_ = nullptr;
    WGPUTextureFormat format_ = WGPUTextureFormat_BGRA8Unorm;
};

// ─────────────────────────────────────────────────────────────────────────────
// Color Grade Effect - Color adjustment
// ─────────────────────────────────────────────────────────────────────────────

class MGFX_API ColorGradeEffect : public PostProcessEffect {
public:
    ColorGradeEffect();
    ~ColorGradeEffect() override;

    const char* name() const override { return "colorgrade"; }
    bool initialize(const PostProcessContext& ctx) override;
    void process(WGPUTextureView input, WGPUTextureView output,
                WGPUCommandEncoder encoder, const PostProcessContext& ctx) override;
    void setFloat(const std::string& name, float value) override;

    // Parameters
    float saturation = 1.0f;   // 0 = grayscale, 1 = normal, 2 = oversaturated
    float contrast = 1.0f;     // 0.5 = low contrast, 1 = normal, 2 = high contrast
    float brightness = 0.0f;   // -1 to 1, 0 = normal
    float gamma = 1.0f;        // Gamma correction
    float temperature = 0.0f;  // Color temperature shift (-1 = cool, 1 = warm)

private:
    void releaseResources();

    WGPURenderPipeline pipeline_ = nullptr;
    WGPUBindGroupLayout layout_ = nullptr;
    WGPUBuffer uniformBuffer_ = nullptr;
    WGPUSampler sampler_ = nullptr;
    WGPUTextureFormat format_ = WGPUTextureFormat_BGRA8Unorm;
};

// ─────────────────────────────────────────────────────────────────────────────
// CRT Effect - Retro CRT monitor simulation
// ─────────────────────────────────────────────────────────────────────────────

class MGFX_API CRTEffect : public PostProcessEffect {
public:
    CRTEffect();
    ~CRTEffect() override;

    const char* name() const override { return "crt"; }
    bool initialize(const PostProcessContext& ctx) override;
    void process(WGPUTextureView input, WGPUTextureView output,
                WGPUCommandEncoder encoder, const PostProcessContext& ctx) override;
    void setFloat(const std::string& name, float value) override;

    // Parameters
    float scanlineIntensity = 0.3f;      // Scanline darkness (0-1)
    float curvature = 0.02f;             // Screen curvature (0-0.1)
    float chromaticAberration = 0.003f;  // RGB separation
    float vignetteIntensity = 0.3f;      // Edge darkening
    float flickerIntensity = 0.02f;      // Screen flicker
    float noiseIntensity = 0.05f;        // Static noise

private:
    void releaseResources();

    WGPURenderPipeline pipeline_ = nullptr;
    WGPUBindGroupLayout layout_ = nullptr;
    WGPUBuffer uniformBuffer_ = nullptr;
    WGPUSampler sampler_ = nullptr;
    WGPUTextureFormat format_ = WGPUTextureFormat_BGRA8Unorm;
};

// ─────────────────────────────────────────────────────────────────────────────
// Film Grain Effect - Animated noise overlay
// ─────────────────────────────────────────────────────────────────────────────

class MGFX_API FilmGrainEffect : public PostProcessEffect {
public:
    FilmGrainEffect();
    ~FilmGrainEffect() override;

    const char* name() const override { return "filmgrain"; }
    bool initialize(const PostProcessContext& ctx) override;
    void process(WGPUTextureView input, WGPUTextureView output,
                WGPUCommandEncoder encoder, const PostProcessContext& ctx) override;
    void setFloat(const std::string& name, float value) override;

    // Parameters
    float intensity = 0.1f;    // Grain intensity (0-1)
    float speed = 15.0f;       // Animation speed
    bool colored = false;      // True for colored grain, false for monochrome

private:
    void releaseResources();

    WGPURenderPipeline pipeline_ = nullptr;
    WGPUBindGroupLayout layout_ = nullptr;
    WGPUBuffer uniformBuffer_ = nullptr;
    WGPUSampler sampler_ = nullptr;
    WGPUTextureFormat format_ = WGPUTextureFormat_BGRA8Unorm;
};

// ─────────────────────────────────────────────────────────────────────────────
// Bloom Effect (Post-Process) - Glow on bright areas
// Note: This is a simplified single-pass bloom for the post-process chain.
// For full HDR bloom with multi-pass blur, use mgfx::BloomEffect directly.
// ─────────────────────────────────────────────────────────────────────────────

class MGFX_API BloomPostEffect : public PostProcessEffect {
public:
    BloomPostEffect();
    ~BloomPostEffect() override;

    const char* name() const override { return "bloom"; }
    bool initialize(const PostProcessContext& ctx) override;
    void process(WGPUTextureView input, WGPUTextureView output,
                WGPUCommandEncoder encoder, const PostProcessContext& ctx) override;
    void setFloat(const std::string& name, float value) override;
    void setInt(const std::string& name, int value) override;

    // Parameters
    float threshold = 0.8f;    // Brightness threshold for bloom
    float intensity = 1.0f;    // Bloom strength
    int blurPasses = 3;        // Number of blur iterations

private:
    void releaseResources();

    // Threshold extraction pass
    WGPURenderPipeline thresholdPipeline_ = nullptr;
    WGPUBindGroupLayout thresholdLayout_ = nullptr;

    // Blur passes (horizontal and vertical)
    WGPURenderPipeline blurPipeline_ = nullptr;
    WGPUBindGroupLayout blurLayout_ = nullptr;

    // Composite pass
    WGPURenderPipeline compositePipeline_ = nullptr;
    WGPUBindGroupLayout compositeLayout_ = nullptr;

    // Textures for bloom
    WGPUTexture thresholdTexture_ = nullptr;
    WGPUTextureView thresholdView_ = nullptr;
    WGPUTexture blurTextureA_ = nullptr;
    WGPUTextureView blurViewA_ = nullptr;
    WGPUTexture blurTextureB_ = nullptr;
    WGPUTextureView blurViewB_ = nullptr;

    WGPUBuffer uniformBuffer_ = nullptr;
    WGPUSampler sampler_ = nullptr;
    WGPUTextureFormat format_ = WGPUTextureFormat_BGRA8Unorm;
    int width_ = 0;
    int height_ = 0;
};

// ─────────────────────────────────────────────────────────────────────────────
// Factory functions
// ─────────────────────────────────────────────────────────────────────────────

// Create an effect by name (for JS API)
MGFX_API std::unique_ptr<PostProcessEffect> createEffect(const std::string& name);

} // namespace mgfx
