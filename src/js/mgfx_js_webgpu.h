#pragma once

/**
 * @file mgfx_js_webgpu.h
 * @brief WebGPU JavaScript bindings for MGFX
 *
 * Exposes WebGPU API to JavaScript via jsengine (QuickJS-based).
 * Uses private data pattern for: ShaderModule, TextureView, Sampler, Buffer,
 * Texture, RenderPassEncoder, ComputePassEncoder.
 * Uses ID-based registries for: RenderPipeline, ComputePipeline, CommandEncoder,
 * CommandBuffer, BindGroup, BindGroupLayout, PipelineLayout.
 */

#include <webgpu/webgpu.h>
#include "mgfx_postprocess.h"
#include <map>
#include <memory>
#include <string>
#include <vector>
#include <jsengine/jsengine.h>

namespace jsengine {
class Context;
}

namespace mgfx {

class Window;
class ResourceManager;

// ============================================================================
// GPU Object Info Structs (for private data pattern)
// ============================================================================

/// Info struct for GPUShaderModule - stored as private data on JS object
struct GPUShaderModuleInfo {
    struct Compilation;
    WGPUShaderModule module = nullptr;
    std::shared_ptr<Compilation> compilation;
};

/// Info struct for GPUTextureView - stored as private data on JS object
struct GPUTextureViewInfo {
    WGPUTextureView view = nullptr;
    bool ownsView = true;  // If true, will release on GC. If false, ownership is external.
};

/// Info struct for GPUSampler - stored as private data on JS object
struct GPUSamplerInfo {
    WGPUSampler sampler = nullptr;
};

/// Info struct for GPUBuffer - stored as private data on JS object
struct GPUBufferInfo {
    WGPUBuffer buffer = nullptr;
    uint64_t size = 0;
};

/// Info struct for GPUTexture - stored as private data on JS object
struct GPUTextureInfo {
    WGPUTexture texture = nullptr;
    uint32_t width = 0;
    uint32_t height = 0;
    std::string format;
    bool isSurface = false;
};

/// Info struct for GPURenderPassEncoder - stored as private data on JS object
struct GPURenderPassEncoderInfo {
    WGPURenderPassEncoder encoder = nullptr;
};

/// Info struct for GPUComputePassEncoder - stored as private data on JS object
struct GPUComputePassEncoderInfo {
    WGPUComputePassEncoder encoder = nullptr;
};

/// Info struct for GPUCommandEncoder - stored as private data on JS object
struct GPUCommandEncoderInfo {
    WGPUCommandEncoder encoder = nullptr;
};

/// Info struct for GPUCommandBuffer - stored as private data on JS object
struct GPUCommandBufferInfo {
    WGPUCommandBuffer buffer = nullptr;
};

/// Info struct for GPURenderPipeline - stored as private data on JS object
struct GPURenderPipelineInfo {
    WGPURenderPipeline pipeline = nullptr;
};

/// Info struct for GPUComputePipeline - stored as private data on JS object
struct GPUComputePipelineInfo {
    WGPUComputePipeline pipeline = nullptr;
};

/// Info struct for GPUBindGroup - stored as private data on JS object
struct GPUBindGroupInfo {
    WGPUBindGroup bindGroup = nullptr;
};

/// Info struct for GPUBindGroupLayout - stored as private data on JS object
struct GPUBindGroupLayoutInfo {
    WGPUBindGroupLayout layout = nullptr;
};

/// Info struct for GPUPipelineLayout - stored as private data on JS object
struct GPUPipelineLayoutInfo {
    WGPUPipelineLayout layout = nullptr;
};

/**
 * Registry for WebGPU state that cannot use private data pattern.
 * Stored per-JsContext to avoid global state.
 * Note: All WebGPU objects now use private data pattern with JS finalizers.
 * Registry only holds surface state for getCurrentTexture().
 */
struct WebGPURegistry {
    // Current surface texture for getCurrentTexture()
    WGPUTexture currentSurfaceTexture = nullptr;
    WGPUTextureView currentSurfaceTextureView = nullptr;

    // Configured format for canvas context
    WGPUTextureFormat configuredFormat = WGPUTextureFormat_BGRA8Unorm;

    // Flag to track if WebGPU context was configured (indicates WebGPU JS mode)
    bool contextConfigured = false;

    // A context owns its drawing buffer. Presentation must not keep discarded
    // document canvases alive.
    struct CanvasTarget {
        std::unique_ptr<PostProcessPipeline> pipeline;
    };
    std::vector<std::weak_ptr<CanvasTarget>> canvasTargets;
    void finishFrame(Window* window);
    ~WebGPURegistry() { cleanup(); }

    // Cleanup surface state
    void cleanup();
};

/**
 * Register WebGPU JavaScript bindings with the given jsengine context.
 *
 * @param jsContext The jsengine context
 * @param window The MGFX window (provides device, queue, surface)
 * @param registry The per-context WebGPU object registry
 * @param resources Pointer to ResourceManager pointer (for image loading)
 */
void registerWebGPUBindings(jsengine::Context& jsContext,
                            Window* window,
                            WebGPURegistry& registry,
                            ResourceManager** resources = nullptr);

/**
 * Inject the WebGPU JavaScript preamble.
 * Creates navigator.gpu, GPUDevice wrapper classes, etc.
 *
 * @param jsContext The jsengine context
 */
void injectWebGPUPreamble(jsengine::Context& jsContext);

/**
 * Called before rendering to update the current surface texture.
 * Should be called at the start of each frame.
 *
 * @param registry The WebGPU registry
 * @param surface The window's surface
 */
void updateCurrentSurfaceTexture(WebGPURegistry& registry, WGPUSurface surface);

/**
 * Called after rendering to release the current surface texture view.
 *
 * @param registry The WebGPU registry
 */
void releaseSurfaceTextureView(WebGPURegistry& registry);

/**
 * Create a JS GPUTextureView object with private data.
 * The returned object takes ownership of the view (will release on GC).
 * Pass ownsView=false if the view is owned elsewhere (e.g., by an Offscreen3DTexture).
 *
 * @param c The jsengine context
 * @param view The WGPUTextureView handle
 * @param ownsView If true, the object will release the view when GC'd. If false, ownership is external.
 * @return A JS GPUTextureView object
 */
jsengine::Value createGPUTextureViewObject(jsengine::Context& c, WGPUTextureView view, bool ownsView = true);

/**
 * Create a JS GPURenderPassEncoder object with private data.
 * The encoder is released when end() is called, not on GC.
 *
 * @param c The jsengine context
 * @param encoder The WGPURenderPassEncoder handle
 * @return A JS GPURenderPassEncoder object
 */
jsengine::Value createGPURenderPassEncoderObject(jsengine::Context& c, WGPURenderPassEncoder encoder);

} // namespace mgfx
