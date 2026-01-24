#pragma once

/**
 * @file mgfx_js_webgpu.h
 * @brief WebGPU JavaScript bindings for MGFX
 *
 * Exposes WebGPU API to JavaScript via CHOC's QuickJS integration.
 * Uses ID-based registries (CHOC lacks setPrivateData) to track WebGPU objects.
 */

#include <webgpu/webgpu.h>
#include <map>

namespace choc::javascript {
class Context;
}

namespace mgfx {

class Window;
class ResourceManager;

/**
 * Registry for WebGPU objects created via JavaScript.
 * Stored per-JsContext to avoid global state.
 */
struct WebGPURegistry {
    // Phase 1: Basic rendering
    std::map<int, WGPUShaderModule> shaderModules;
    std::map<int, WGPURenderPipeline> renderPipelines;
    std::map<int, WGPUCommandEncoder> commandEncoders;
    std::map<int, WGPURenderPassEncoder> renderPassEncoders;
    std::map<int, WGPUTextureView> textureViews;
    std::map<int, WGPUCommandBuffer> commandBuffers;

    // Phase 2: Buffers and bind groups
    std::map<int, WGPUBuffer> buffers;
    std::map<int, WGPUBindGroup> bindGroups;
    std::map<int, WGPUBindGroupLayout> bindGroupLayouts;
    std::map<int, WGPUPipelineLayout> pipelineLayouts;

    // Phase 3: Textures (for depth buffers, etc.)
    std::map<int, WGPUTexture> textures;

    // Phase 4: Samplers
    std::map<int, WGPUSampler> samplers;

    // Phase 6: Compute shaders
    std::map<int, WGPUComputePipeline> computePipelines;
    std::map<int, WGPUComputePassEncoder> computePassEncoders;

    int nextId = 1;

    // Current surface texture for getCurrentTexture()
    WGPUTexture currentSurfaceTexture = nullptr;
    WGPUTextureView currentSurfaceTextureView = nullptr;

    // Configured format for canvas context
    WGPUTextureFormat configuredFormat = WGPUTextureFormat_BGRA8Unorm;

    // Flag to track if WebGPU context was configured (indicates WebGPU JS mode)
    bool contextConfigured = false;

    // Cleanup all registered objects
    void cleanup();
};

/**
 * Register WebGPU JavaScript bindings with the given CHOC context.
 *
 * @param jsContext The CHOC JavaScript context
 * @param window The MGFX window (provides device, queue, surface)
 * @param registry The per-context WebGPU object registry
 * @param resources Pointer to ResourceManager pointer (for image loading)
 */
void registerWebGPUBindings(choc::javascript::Context& jsContext,
                            Window* window,
                            WebGPURegistry& registry,
                            ResourceManager** resources = nullptr);

/**
 * Inject the WebGPU JavaScript preamble.
 * Creates navigator.gpu, GPUDevice wrapper classes, etc.
 *
 * @param jsContext The CHOC JavaScript context
 */
void injectWebGPUPreamble(choc::javascript::Context& jsContext);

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

} // namespace mgfx
