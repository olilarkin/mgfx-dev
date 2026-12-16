#pragma once

#include <webgpu/webgpu.h>

#include <array>
#include <cstdint>
#include <string>

namespace aether {

// Matches `Params` in aether.wgsl.
struct Params {
    float stage[4] = {};             // source, destination, fraction, time
    float screen[4] = {};            // width, height, aspect, resolution scale
    float view[4] = {0, 0, 1, 0};    // yaw, pitch, zoom, time step
    float hand[4] = {};              // cursor (screen units), force, physics state
    float optics[4] = {};            // reserved
};

// The GPU half of Aether: a compute pass places 2,097,152 grains, an instanced
// pass splats them additively into an HDR target, then atmosphere, a seven-level
// bloom and a tone-mapping pass produce an RGBA8 image.
class Renderer {
public:
    static constexpr uint32_t kCount = 1u << 21;

    Renderer(WGPUDevice device, WGPUQueue queue);
    ~Renderer();
    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;

    bool init(const std::string& wgsl);
    bool valid() const { return evolve_ != nullptr; }

    // Encodes and submits one frame. Returns the RGBA8 output texture
    // (TextureBinding | RenderAttachment | CopySrc), owned by the renderer.
    WGPUTexture render(double time, const float view[4], const float hand[4], int width, int height);

private:
    void resize(int width, int height);
    void releaseTargets();

    WGPUDevice device_;
    WGPUQueue queue_;
    WGPUShaderModule module_ = nullptr;
    WGPUComputePipeline evolve_ = nullptr;
    WGPURenderPipeline matter_ = nullptr, sky_ = nullptr, down_ = nullptr, up_ = nullptr, finish_ = nullptr;
    WGPUBuffer grains_ = nullptr, springs_ = nullptr, params_ = nullptr;
    WGPUSampler sampler_ = nullptr;
    WGPUBindGroup evolveGroup_ = nullptr, matterGroup_ = nullptr, skyGroup_ = nullptr, finishGroup_ = nullptr;

    static constexpr int kGlowLevels = 7;
    struct Target {
        WGPUTexture texture = nullptr;
        WGPUTextureView view = nullptr;
    };
    Target hdr_, nebula_, output_;
    std::array<Target, kGlowLevels> glow_;
    std::array<WGPUBindGroup, kGlowLevels> downGroups_ = {};
    std::array<WGPUBindGroup, kGlowLevels> upGroups_ = {};
    int width_ = 0, height_ = 0;
};

} // namespace aether
