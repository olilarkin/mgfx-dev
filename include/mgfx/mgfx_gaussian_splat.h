#pragma once

#include "mgfx_types.h"

#include <array>
#include <memory>
#include <span>
#include <vector>

namespace mgfx {

/// Position, standard deviations, scalar-first quaternion and straight RGBA in [0,1].
struct GaussianSplat {
    std::array<float, 3> center{};
    std::array<float, 3> scale{1, 1, 1};
    std::array<float, 4> rotation{1, 0, 0, 0};
    std::array<float, 4> color{1, 1, 1, 1};
};

enum class GaussianSplatFormat { Ply, Splat };

/// Decode standard 3DGS PLY (DC color) or 32-byte .splat records. On failure
/// returns an empty vector and describes the error. No coordinate conversion.
MGFX_API std::vector<GaussianSplat> decodeGaussianSplats(std::span<const uint8_t> bytes,
                                                         GaussianSplatFormat format,
                                                         std::string& error);

enum class GaussianSplatSort { Auto, CPU, GPU };

/// One static cloud per renderer. The device must outlive the renderer.
class MGFX_API GaussianSplatRenderer {
public:
    /// Copies the model. The pass must have one single-sampled color attachment and no depth.
    static std::unique_ptr<GaussianSplatRenderer> Create(
        WGPUDevice device, WGPUTextureFormat format, std::span<const GaussianSplat> model,
        std::string& error, GaussianSplatSort sort = GaussianSplatSort::Auto);
    ~GaussianSplatRenderer();

    /// Actual backend after resolving Auto.
    GaussianSplatSort sortMode() const;

    /// Queue a stable far-to-near sort by the linear part of the clip Z row.
    /// Returns the borrowed uint32 index buffer (storage and copy source) or
    /// null on failure. Submit consumers before sorting another view. draw()
    /// calls this automatically and reuses the result for unchanged directions.
    WGPUBuffer sort(const std::array<float, 3>& direction);

    /// Column-major model-to-clip matrix, WebGPU depth (near 0, far 1).
    /// Width and height in physical pixels. Submit before drawing another view
    /// with this renderer, as the uniform and index buffers are reused.
    bool draw(WGPURenderPassEncoder pass, std::span<const float, 16> modelToClip,
              float width, float height, float scale = 1, float opacity = 1);

private:
    GaussianSplatRenderer();
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace mgfx
