#pragma once

// Skia Graphite (WebGPU/Dawn) Backend
//
// This module provides the Graphite implementation of SkiaBackend for WebGPU-based
// rendering. It works on:
// - macOS with Metal (via Dawn)
// - Windows with D3D12/Vulkan (via Dawn)
// - Linux with Vulkan (via Dawn)
//
// Note: WebAssembly requires Ganesh/WebGL instead, as Graphite WASM support
// requires building Dawn for WASM which has compatibility issues.

#include "mgfx_skia.h"

#ifdef MGFX_HAS_GRAPHITE

#include "mgfx_graphite.h"
#include <webgpu/webgpu.h>

namespace mgfx {

class Window;
class Context;

// Graphite (WebGPU/Dawn) implementation of SkiaBackend
class MGFX_API GraphiteBackend : public SkiaBackend {
public:
    // Create a Graphite backend for the given window
    // Uses the shared GraphiteContext from the MGFX Context
    static std::unique_ptr<GraphiteBackend> Create(Context& context, Window* window);

    ~GraphiteBackend() override;

    // SkiaBackend interface
    void renderFrame(const SkiaRenderCallback& callback) override;
    void handleResize(int width, int height) override;
    const char* backendName() const override { return "Graphite/Dawn"; }
    bool isGraphite() const override { return true; }
    bool isGanesh() const override { return false; }
    int surfaceWidth() const override { return surfaceWidth_; }
    int surfaceHeight() const override { return surfaceHeight_; }

    // Access to underlying Skia context (for advanced usage)
    GraphiteContext* graphiteContext() const;
    GraphiteRecorder* graphiteRecorder() const { return recorder_.get(); }

private:
    explicit GraphiteBackend(Context& context, Window* window);
    bool initialize();

    Context& context_;
    Window* window_;
    std::unique_ptr<GraphiteRecorder> recorder_;
    int surfaceWidth_ = 0;
    int surfaceHeight_ = 0;
};

} // namespace mgfx

#endif // MGFX_HAS_GRAPHITE
