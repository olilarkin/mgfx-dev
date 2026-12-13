#pragma once

#include "mgfx_types.h"  // for MGFX_API
#include <functional>
#include <memory>
#include <webgpu/webgpu.h>

class SkCanvas;
class SkSurface;

namespace skgpu::graphite {
class Context;
class Recorder;
class Recording;
}

namespace mgfx {

class Context;
class Window;

// SkiaRenderCallback is defined in mgfx_types.h (when MGFX_HAS_GRAPHITE is set)

// Wraps a Skia Graphite Recorder for per-window rendering
class MGFX_API GraphiteRecorder {
public:
    ~GraphiteRecorder();

    // Non-copyable
    GraphiteRecorder(const GraphiteRecorder&) = delete;
    GraphiteRecorder& operator=(const GraphiteRecorder&) = delete;

    // Movable
    GraphiteRecorder(GraphiteRecorder&&) noexcept;
    GraphiteRecorder& operator=(GraphiteRecorder&&) noexcept;

    // Get the underlying Skia Recorder
    skgpu::graphite::Recorder* recorder() const;

    // Create an SkSurface that renders to the current swapchain texture
    // Returns nullptr on failure
    std::unique_ptr<SkSurface> makeSwapchainSurface(WGPUTexture swapchainTexture,
                                                     int width, int height,
                                                     WGPUTextureFormat format);

    // Snap a recording from this recorder and submit to the Graphite context
    // Set syncToCpu=true if there are subsequent render passes (like ImGui) that
    // need to read from this texture - this ensures Skia work completes first
    void snapAndSubmit(bool syncToCpu = false);

private:
    friend class GraphiteContext;
    explicit GraphiteRecorder(skgpu::graphite::Context* ctx);

    struct Impl;
    std::unique_ptr<Impl> impl_;
};

// Wraps a Skia Graphite Context, shared across all windows
class MGFX_API GraphiteContext {
public:
    // Create from WebGPU device/queue (typically from mgfx::Context)
    static std::unique_ptr<GraphiteContext> Create(WGPUInstance instance,
                                                    WGPUDevice device,
                                                    WGPUQueue queue);

    ~GraphiteContext();

    // Non-copyable
    GraphiteContext(const GraphiteContext&) = delete;
    GraphiteContext& operator=(const GraphiteContext&) = delete;

    // Movable
    GraphiteContext(GraphiteContext&&) noexcept;
    GraphiteContext& operator=(GraphiteContext&&) noexcept;

    // Create a recorder for a window
    std::unique_ptr<GraphiteRecorder> makeRecorder();

    // Submit a recording to the GPU
    void submit(std::unique_ptr<skgpu::graphite::Recording> recording);

    // Check if there's pending GPU work
    bool hasUnfinishedGpuWork() const;

    // Get the underlying Skia Graphite Context
    skgpu::graphite::Context* context() const;

private:
    explicit GraphiteContext(std::unique_ptr<skgpu::graphite::Context> ctx);

    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace mgfx
