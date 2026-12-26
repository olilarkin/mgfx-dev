#pragma once

#include "mgfx_types.h"

#include <array>

namespace mgfx::detail {

// Scratch and pipelines persist for the lifetime of a static cloud.
class SplatGpuSort {
public:
    SplatGpuSort() = default;
    ~SplatGpuSort();
    SplatGpuSort(const SplatGpuSort&) = delete;
    SplatGpuSort& operator=(const SplatGpuSort&) = delete;

    bool init(WGPUDevice device, WGPUQueue queue, WGPUBuffer instances, WGPUBuffer indices,
              uint32_t count, const WGPULimits& limits);
    bool submit(WGPUQueue queue, const std::array<float, 3>& direction);

private:
    WGPUDevice device_ = nullptr;
    uint32_t blocks_ = 0;
    WGPUBuffer pairs_[2]{};
    WGPUBuffer counts_ = nullptr;
    WGPUBuffer direction_ = nullptr;
    WGPUBuffer shifts_ = nullptr;
    WGPUBindGroup groups_[4]{};
    WGPUComputePipeline stages_[4]{};
};

} // namespace mgfx::detail
