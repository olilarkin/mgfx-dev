/**
 * @file mgfx_js_webgpu.cpp
 * @brief WebGPU JavaScript bindings implementation for MGFX
 *
 * MVP implementation supporting:
 * - navigator.gpu.requestAdapter/requestDevice
 * - device.createShaderModule (WGSL)
 * - device.createRenderPipeline (basic)
 * - device.createCommandEncoder
 * - encoder.beginRenderPass
 * - pass.setPipeline, draw, end
 * - encoder.finish
 * - queue.submit
 * - canvas.getContext('webgpu').getCurrentTexture().createView()
 */

#include "mgfx_js_webgpu.h"
#include "mgfx_window.h"
#include "mgfx_resources.h"
#include "mgfx_log.h"

#include "include/core/SkImage.h"
#include "include/core/SkPixmap.h"

#include <jsengine/jsengine.h>
#include <choc/text/choc_JSON.h>
#include <iostream>
#include <span>
#include <string>

namespace mgfx {

namespace {

// Helper functions for extracting arguments from jsengine::Value with defaults
template<typename T>
T getArg(std::span<const jsengine::Value> args, size_t index, T defaultValue);

template<>
double getArg(std::span<const jsengine::Value> args, size_t index, double defaultValue) {
    if (index < args.size() && !args[index].isNullOrUndefined())
        return args[index].toNumber();
    return defaultValue;
}

template<>
float getArg(std::span<const jsengine::Value> args, size_t index, float defaultValue) {
    if (index < args.size() && !args[index].isNullOrUndefined())
        return static_cast<float>(args[index].toNumber());
    return defaultValue;
}

template<>
int getArg(std::span<const jsengine::Value> args, size_t index, int defaultValue) {
    if (index < args.size() && !args[index].isNullOrUndefined())
        return args[index].toInt32();
    return defaultValue;
}

template<>
bool getArg(std::span<const jsengine::Value> args, size_t index, bool defaultValue) {
    if (index < args.size() && !args[index].isNullOrUndefined())
        return args[index].toBoolean();
    return defaultValue;
}

template<>
int64_t getArg(std::span<const jsengine::Value> args, size_t index, int64_t defaultValue) {
    if (index < args.size() && !args[index].isNullOrUndefined())
        return static_cast<int64_t>(args[index].toNumber());
    return defaultValue;
}

inline std::string getArgStr(std::span<const jsengine::Value> args, size_t index, const char* defaultValue = "") {
    if (index < args.size() && !args[index].isNullOrUndefined())
        return args[index].toString();
    return defaultValue;
}

template<typename Fn>
void registerFunc(jsengine::Context& ctx, const char* name, Fn&& fn) {
    ctx.setGlobal(name, ctx.function(name, std::forward<Fn>(fn)));
}

// String to enum conversions

WGPUTextureFormat stringToTextureFormat(const std::string& format)
{
    if (format == "bgra8unorm") return WGPUTextureFormat_BGRA8Unorm;
    if (format == "rgba8unorm") return WGPUTextureFormat_RGBA8Unorm;
    if (format == "bgra8unorm-srgb") return WGPUTextureFormat_BGRA8UnormSrgb;
    if (format == "rgba8unorm-srgb") return WGPUTextureFormat_RGBA8UnormSrgb;
    if (format == "rgba16float") return WGPUTextureFormat_RGBA16Float;
    if (format == "rgba32float") return WGPUTextureFormat_RGBA32Float;
    if (format == "depth24plus") return WGPUTextureFormat_Depth24Plus;
    if (format == "depth24plus-stencil8") return WGPUTextureFormat_Depth24PlusStencil8;
    if (format == "depth32float") return WGPUTextureFormat_Depth32Float;
    return WGPUTextureFormat_BGRA8Unorm;
}

WGPULoadOp stringToLoadOp(const std::string& op)
{
    if (op == "clear") return WGPULoadOp_Clear;
    if (op == "load") return WGPULoadOp_Load;
    if (op == "undefined") return WGPULoadOp_Undefined;
    return WGPULoadOp_Clear;
}

WGPUStoreOp stringToStoreOp(const std::string& op)
{
    if (op == "store") return WGPUStoreOp_Store;
    if (op == "discard") return WGPUStoreOp_Discard;
    if (op == "undefined") return WGPUStoreOp_Undefined;
    return WGPUStoreOp_Store;
}

WGPUPrimitiveTopology stringToTopology(const std::string& topology)
{
    if (topology == "point-list") return WGPUPrimitiveTopology_PointList;
    if (topology == "line-list") return WGPUPrimitiveTopology_LineList;
    if (topology == "line-strip") return WGPUPrimitiveTopology_LineStrip;
    if (topology == "triangle-list") return WGPUPrimitiveTopology_TriangleList;
    if (topology == "triangle-strip") return WGPUPrimitiveTopology_TriangleStrip;
    return WGPUPrimitiveTopology_TriangleList;
}

// Phase 4: Sampler string-to-enum conversions

WGPUAddressMode stringToAddressMode(const std::string& mode)
{
    if (mode == "repeat") return WGPUAddressMode_Repeat;
    if (mode == "mirror-repeat") return WGPUAddressMode_MirrorRepeat;
    if (mode == "clamp-to-edge") return WGPUAddressMode_ClampToEdge;
    return WGPUAddressMode_ClampToEdge;
}

WGPUFilterMode stringToFilterMode(const std::string& mode)
{
    if (mode == "nearest") return WGPUFilterMode_Nearest;
    if (mode == "linear") return WGPUFilterMode_Linear;
    return WGPUFilterMode_Nearest;
}

WGPUMipmapFilterMode stringToMipmapFilterMode(const std::string& mode)
{
    if (mode == "nearest") return WGPUMipmapFilterMode_Nearest;
    if (mode == "linear") return WGPUMipmapFilterMode_Linear;
    return WGPUMipmapFilterMode_Nearest;
}

WGPUBlendFactor stringToBlendFactor(const std::string& str)
{
    if (str == "zero") return WGPUBlendFactor_Zero;
    if (str == "one") return WGPUBlendFactor_One;
    if (str == "src") return WGPUBlendFactor_Src;
    if (str == "one-minus-src") return WGPUBlendFactor_OneMinusSrc;
    if (str == "src-alpha") return WGPUBlendFactor_SrcAlpha;
    if (str == "one-minus-src-alpha") return WGPUBlendFactor_OneMinusSrcAlpha;
    if (str == "dst") return WGPUBlendFactor_Dst;
    if (str == "one-minus-dst") return WGPUBlendFactor_OneMinusDst;
    if (str == "dst-alpha") return WGPUBlendFactor_DstAlpha;
    if (str == "one-minus-dst-alpha") return WGPUBlendFactor_OneMinusDstAlpha;
    if (str == "src-alpha-saturated") return WGPUBlendFactor_SrcAlphaSaturated;
    if (str == "constant") return WGPUBlendFactor_Constant;
    if (str == "one-minus-constant") return WGPUBlendFactor_OneMinusConstant;
    return WGPUBlendFactor_One;
}

WGPUBlendOperation stringToBlendOperation(const std::string& str)
{
    if (str == "add") return WGPUBlendOperation_Add;
    if (str == "subtract") return WGPUBlendOperation_Subtract;
    if (str == "reverse-subtract") return WGPUBlendOperation_ReverseSubtract;
    if (str == "min") return WGPUBlendOperation_Min;
    if (str == "max") return WGPUBlendOperation_Max;
    return WGPUBlendOperation_Add;
}

WGPUCompareFunction stringToCompareFunction(const std::string& str)
{
    if (str == "never") return WGPUCompareFunction_Never;
    if (str == "less") return WGPUCompareFunction_Less;
    if (str == "equal") return WGPUCompareFunction_Equal;
    if (str == "less-equal") return WGPUCompareFunction_LessEqual;
    if (str == "greater") return WGPUCompareFunction_Greater;
    if (str == "not-equal") return WGPUCompareFunction_NotEqual;
    if (str == "greater-equal") return WGPUCompareFunction_GreaterEqual;
    if (str == "always") return WGPUCompareFunction_Always;
    return WGPUCompareFunction_Always;
}

WGPUStencilOperation stringToStencilOperation(const std::string& str)
{
    if (str == "keep") return WGPUStencilOperation_Keep;
    if (str == "zero") return WGPUStencilOperation_Zero;
    if (str == "replace") return WGPUStencilOperation_Replace;
    if (str == "invert") return WGPUStencilOperation_Invert;
    if (str == "increment-clamp") return WGPUStencilOperation_IncrementClamp;
    if (str == "decrement-clamp") return WGPUStencilOperation_DecrementClamp;
    if (str == "increment-wrap") return WGPUStencilOperation_IncrementWrap;
    if (str == "decrement-wrap") return WGPUStencilOperation_DecrementWrap;
    return WGPUStencilOperation_Keep;
}

WGPUTextureSampleType stringToTextureSampleType(const std::string& type)
{
    if (type == "float") return WGPUTextureSampleType_Float;
    if (type == "unfilterable-float") return WGPUTextureSampleType_UnfilterableFloat;
    if (type == "depth") return WGPUTextureSampleType_Depth;
    if (type == "sint") return WGPUTextureSampleType_Sint;
    if (type == "uint") return WGPUTextureSampleType_Uint;
    return WGPUTextureSampleType_Float;
}

WGPUTextureViewDimension stringToTextureViewDimension(const std::string& dim)
{
    if (dim == "2d") return WGPUTextureViewDimension_2D;
    if (dim == "cube") return WGPUTextureViewDimension_Cube;
    if (dim == "2d-array") return WGPUTextureViewDimension_2DArray;
    if (dim == "3d") return WGPUTextureViewDimension_3D;
    if (dim == "1d") return WGPUTextureViewDimension_1D;
    return WGPUTextureViewDimension_2D;
}

WGPUSamplerBindingType stringToSamplerBindingType(const std::string& type)
{
    if (type == "filtering") return WGPUSamplerBindingType_Filtering;
    if (type == "non-filtering") return WGPUSamplerBindingType_NonFiltering;
    if (type == "comparison") return WGPUSamplerBindingType_Comparison;
    return WGPUSamplerBindingType_Filtering;
}

WGPUStorageTextureAccess stringToStorageTextureAccess(const std::string& access)
{
    if (access == "write-only") return WGPUStorageTextureAccess_WriteOnly;
    if (access == "read-only") return WGPUStorageTextureAccess_ReadOnly;
    if (access == "read-write") return WGPUStorageTextureAccess_ReadWrite;
    return WGPUStorageTextureAccess_WriteOnly;
}

} // anonymous namespace

void WebGPURegistry::cleanup()
{
    // Release shader modules
    for (auto& [id, module] : shaderModules) {
        if (module) wgpuShaderModuleRelease(module);
    }
    shaderModules.clear();

    // Release render pipelines
    for (auto& [id, pipeline] : renderPipelines) {
        if (pipeline) wgpuRenderPipelineRelease(pipeline);
    }
    renderPipelines.clear();

    // Release command encoders
    for (auto& [id, encoder] : commandEncoders) {
        if (encoder) wgpuCommandEncoderRelease(encoder);
    }
    commandEncoders.clear();

    // Render pass encoders are released when end() is called

    // Release texture views
    for (auto& [id, view] : textureViews) {
        if (view) wgpuTextureViewRelease(view);
    }
    textureViews.clear();

    // Release command buffers
    for (auto& [id, buffer] : commandBuffers) {
        if (buffer) wgpuCommandBufferRelease(buffer);
    }
    commandBuffers.clear();

    // Release buffers (Phase 2)
    for (auto& [id, buffer] : buffers) {
        if (buffer) wgpuBufferRelease(buffer);
    }
    buffers.clear();

    // Release bind groups (Phase 2)
    for (auto& [id, bg] : bindGroups) {
        if (bg) wgpuBindGroupRelease(bg);
    }
    bindGroups.clear();

    // Release bind group layouts (Phase 2)
    for (auto& [id, layout] : bindGroupLayouts) {
        if (layout) wgpuBindGroupLayoutRelease(layout);
    }
    bindGroupLayouts.clear();

    // Release pipeline layouts (Phase 2)
    for (auto& [id, layout] : pipelineLayouts) {
        if (layout) wgpuPipelineLayoutRelease(layout);
    }
    pipelineLayouts.clear();

    // Release textures (Phase 3)
    for (auto& [id, tex] : textures) {
        if (tex) wgpuTextureRelease(tex);
    }
    textures.clear();

    // Release samplers (Phase 4)
    for (auto& [id, sampler] : samplers) {
        if (sampler) wgpuSamplerRelease(sampler);
    }
    samplers.clear();

    // Release compute pipelines (Phase 6)
    for (auto& [id, pipeline] : computePipelines) {
        if (pipeline) wgpuComputePipelineRelease(pipeline);
    }
    computePipelines.clear();

    // Compute pass encoders are released when end() is called

    // Release current surface texture view
    if (currentSurfaceTextureView) {
        wgpuTextureViewRelease(currentSurfaceTextureView);
        currentSurfaceTextureView = nullptr;
    }
    currentSurfaceTexture = nullptr;

    nextId = 1;
}

void updateCurrentSurfaceTexture(WebGPURegistry& registry, WGPUSurface surface)
{
    if (!surface) return;

    // Release previous view if any
    if (registry.currentSurfaceTextureView) {
        wgpuTextureViewRelease(registry.currentSurfaceTextureView);
        registry.currentSurfaceTextureView = nullptr;
    }

    // Get current texture from surface
    WGPUSurfaceTexture surfaceTexture{};
    wgpuSurfaceGetCurrentTexture(surface, &surfaceTexture);

    if (surfaceTexture.status == WGPUSurfaceGetCurrentTextureStatus_SuccessOptimal ||
        surfaceTexture.status == WGPUSurfaceGetCurrentTextureStatus_SuccessSuboptimal) {
        registry.currentSurfaceTexture = surfaceTexture.texture;
    } else {
        registry.currentSurfaceTexture = nullptr;
    }
}

void releaseSurfaceTextureView(WebGPURegistry& registry)
{
    if (registry.currentSurfaceTextureView) {
        wgpuTextureViewRelease(registry.currentSurfaceTextureView);
        registry.currentSurfaceTextureView = nullptr;
    }
    registry.currentSurfaceTexture = nullptr;
}

void registerWebGPUBindings(jsengine::Context& jsContext,
                            Window* window,
                            WebGPURegistry& registry,
                            ResourceManager** resources)
{
    // ==========================================================================
    // Native binding functions (prefixed with _gpu_)
    // These are called from the JavaScript preamble wrappers
    // ==========================================================================

    // ---- Adapter/Device ----

    // _gpu_requestAdapter() -> always returns 1 (pass-through to shared device)
    registerFunc(jsContext, "_gpu_requestAdapter", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
        return c.number(1);
    });

    // _gpu_requestDevice() -> always returns 1 (pass-through to shared device)
    registerFunc(jsContext, "_gpu_requestDevice", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
        return c.number(1);
    });

    // ---- Shader Module ----

    // _device_createShaderModule(wgslCode) -> shader ID
    registerFunc(jsContext, "_device_createShaderModule",
        [window, &registry](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (!window) return c.number(-1);

            auto code = getArgStr(args, 0, "");
            if (code.empty()) {
                log::error("createShaderModule: empty shader code");
                return c.number(-1);
            }

            WGPUDevice device = window->device();
            if (!device) return c.number(-1);

            // Create WGSL shader descriptor
            WGPUShaderSourceWGSL wgslSource{};
            wgslSource.chain.sType = WGPUSType_ShaderSourceWGSL;
            wgslSource.code = {code.c_str(), code.size()};

            WGPUShaderModuleDescriptor desc{};
            desc.nextInChain = &wgslSource.chain;

            WGPUShaderModule module = wgpuDeviceCreateShaderModule(device, &desc);
            if (!module) {
                log::error("Failed to create shader module");
                return c.number(-1);
            }

            int id = registry.nextId++;
            registry.shaderModules[id] = module;
            return c.number(id);
        });

    // ---- Render Pipeline ----

    // _device_createRenderPipeline(vertexModuleId, vertexEntry, fragmentModuleId, fragmentEntry, format)
    registerFunc(jsContext, "_device_createRenderPipeline",
        [window, &registry](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (!window) return c.number(-1);

            int vsId = getArg<int>(args, 0, -1);
            auto vsEntry = getArgStr(args, 1, "main");
            int fsId = getArg<int>(args, 2, -1);
            auto fsEntry = getArgStr(args, 3, "main");
            auto formatStr = getArgStr(args, 4, "bgra8unorm");

            if (vsId < 0 || fsId < 0) {
                log::error("createRenderPipeline: invalid shader module IDs");
                return c.number(-1);
            }

            auto vsIt = registry.shaderModules.find(vsId);
            auto fsIt = registry.shaderModules.find(fsId);
            if (vsIt == registry.shaderModules.end() || fsIt == registry.shaderModules.end()) {
                log::error("createRenderPipeline: shader module not found");
                return c.number(-1);
            }

            WGPUDevice device = window->device();
            if (!device) return c.number(-1);

            WGPUTextureFormat format = stringToTextureFormat(formatStr);

            // Create minimal render pipeline descriptor
            WGPURenderPipelineDescriptor pipelineDesc{};

            // Vertex state
            pipelineDesc.vertex.module = vsIt->second;
            pipelineDesc.vertex.entryPoint = {vsEntry.c_str(), vsEntry.size()};

            // Fragment state
            WGPUColorTargetState colorTarget{};
            colorTarget.format = format;
            colorTarget.writeMask = WGPUColorWriteMask_All;

            WGPUFragmentState fragmentState{};
            fragmentState.module = fsIt->second;
            fragmentState.entryPoint = {fsEntry.c_str(), fsEntry.size()};
            fragmentState.targetCount = 1;
            fragmentState.targets = &colorTarget;
            pipelineDesc.fragment = &fragmentState;

            // Primitive state (defaults)
            pipelineDesc.primitive.topology = WGPUPrimitiveTopology_TriangleList;
            pipelineDesc.primitive.frontFace = WGPUFrontFace_CCW;
            pipelineDesc.primitive.cullMode = WGPUCullMode_None;

            // Multisample state (defaults)
            pipelineDesc.multisample.count = 1;
            pipelineDesc.multisample.mask = 0xFFFFFFFF;

            WGPURenderPipeline pipeline = wgpuDeviceCreateRenderPipeline(device, &pipelineDesc);
            if (!pipeline) {
                log::error("Failed to create render pipeline");
                return c.number(-1);
            }

            int id = registry.nextId++;
            registry.renderPipelines[id] = pipeline;
            return c.number(id);
        });

    // ---- Command Encoder ----

    // _device_createCommandEncoder() -> encoder ID
    registerFunc(jsContext, "_device_createCommandEncoder",
        [window, &registry](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
            if (!window) return c.number(-1);

            WGPUDevice device = window->device();
            if (!device) return c.number(-1);

            WGPUCommandEncoderDescriptor desc{};
            WGPUCommandEncoder encoder = wgpuDeviceCreateCommandEncoder(device, &desc);
            if (!encoder) return c.number(-1);

            int id = registry.nextId++;
            registry.commandEncoders[id] = encoder;
            return c.number(id);
        });

    // _encoder_beginRenderPass(encoderId, viewId, clearR, clearG, clearB, clearA, loadOp, storeOp)
    registerFunc(jsContext, "_encoder_beginRenderPass",
        [&registry](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            int encoderId = getArg<int>(args, 0, -1);
            int viewId = getArg<int>(args, 1, -1);
            double clearR = getArg<double>(args, 2, 0.0);
            double clearG = getArg<double>(args, 3, 0.0);
            double clearB = getArg<double>(args, 4, 0.0);
            double clearA = getArg<double>(args, 5, 1.0);
            auto loadOpStr = getArgStr(args, 6, "clear");
            auto storeOpStr = getArgStr(args, 7, "store");

            auto encIt = registry.commandEncoders.find(encoderId);
            if (encIt == registry.commandEncoders.end()) {
                log::error("beginRenderPass: encoder not found");
                return c.number(-1);
            }

            // Get texture view (could be surface or user-created)
            WGPUTextureView view = nullptr;
            if (viewId == 0) {
                // Special ID 0 means current surface texture view
                view = registry.currentSurfaceTextureView;
            } else {
                auto viewIt = registry.textureViews.find(viewId);
                if (viewIt != registry.textureViews.end()) {
                    view = viewIt->second;
                }
            }

            if (!view) {
                log::error("beginRenderPass: texture view not found");
                return c.number(-1);
            }

            // Create render pass descriptor
            WGPURenderPassColorAttachment colorAttachment{};
            colorAttachment.view = view;
            colorAttachment.loadOp = stringToLoadOp(loadOpStr);
            colorAttachment.storeOp = stringToStoreOp(storeOpStr);
            colorAttachment.clearValue = {clearR, clearG, clearB, clearA};
            colorAttachment.depthSlice = WGPU_DEPTH_SLICE_UNDEFINED;  // Required for 2D textures

            WGPURenderPassDescriptor passDesc{};
            passDesc.colorAttachmentCount = 1;
            passDesc.colorAttachments = &colorAttachment;

            WGPURenderPassEncoder pass = wgpuCommandEncoderBeginRenderPass(encIt->second, &passDesc);
            if (!pass) return c.number(-1);

            int id = registry.nextId++;
            registry.renderPassEncoders[id] = pass;
            return c.number(id);
        });

    // _encoder_beginRenderPassWithMSAA(encoderId, msaaViewId, resolveViewId, clearR, clearG, clearB, clearA, loadOp, storeOp)
    registerFunc(jsContext, "_encoder_beginRenderPassWithMSAA",
        [&registry](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            int encoderId = getArg<int>(args, 0, -1);
            int msaaViewId = getArg<int>(args, 1, -1);
            int resolveViewId = getArg<int>(args, 2, -1);
            double clearR = getArg<double>(args, 3, 0.0);
            double clearG = getArg<double>(args, 4, 0.0);
            double clearB = getArg<double>(args, 5, 0.0);
            double clearA = getArg<double>(args, 6, 1.0);
            auto loadOpStr = getArgStr(args, 7, "clear");
            auto storeOpStr = getArgStr(args, 8, "store");

            auto encIt = registry.commandEncoders.find(encoderId);
            if (encIt == registry.commandEncoders.end()) {
                log::error("beginRenderPassWithMSAA: encoder not found");
                return c.number(-1);
            }

            // Get MSAA texture view
            WGPUTextureView msaaView = nullptr;
            auto msaaViewIt = registry.textureViews.find(msaaViewId);
            if (msaaViewIt != registry.textureViews.end()) {
                msaaView = msaaViewIt->second;
            }
            if (!msaaView) {
                log::error("beginRenderPassWithMSAA: MSAA view not found");
                return c.number(-1);
            }

            // Get resolve texture view
            WGPUTextureView resolveView = nullptr;
            if (resolveViewId == 0) {
                resolveView = registry.currentSurfaceTextureView;
            } else {
                auto resolveViewIt = registry.textureViews.find(resolveViewId);
                if (resolveViewIt != registry.textureViews.end()) {
                    resolveView = resolveViewIt->second;
                }
            }
            if (!resolveView) {
                log::error("beginRenderPassWithMSAA: resolve view not found");
                return c.number(-1);
            }

            // Create render pass descriptor with MSAA resolve
            WGPURenderPassColorAttachment colorAttachment{};
            colorAttachment.view = msaaView;
            colorAttachment.resolveTarget = resolveView;
            colorAttachment.loadOp = stringToLoadOp(loadOpStr);
            colorAttachment.storeOp = WGPUStoreOp_Discard;  // MSAA texture doesn't need to be stored
            colorAttachment.clearValue = {clearR, clearG, clearB, clearA};
            colorAttachment.depthSlice = WGPU_DEPTH_SLICE_UNDEFINED;

            WGPURenderPassDescriptor passDesc{};
            passDesc.colorAttachmentCount = 1;
            passDesc.colorAttachments = &colorAttachment;

            WGPURenderPassEncoder pass = wgpuCommandEncoderBeginRenderPass(encIt->second, &passDesc);
            if (!pass) return c.number(-1);

            int id = registry.nextId++;
            registry.renderPassEncoders[id] = pass;
            return c.number(id);
        });

    // _encoder_beginRenderPassMRT(encoderId, colorAttachmentsJson) -> render pass ID
    registerFunc(jsContext, "_encoder_beginRenderPassMRT",
        [&registry](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            int encoderId = getArg<int>(args, 0, -1);
            auto attachmentsJson = getArgStr(args, 1, "[]");

            auto encIt = registry.commandEncoders.find(encoderId);
            if (encIt == registry.commandEncoders.end()) {
                log::error("beginRenderPassMRT: encoder not found");
                return c.number(-1);
            }

            auto attachmentsValue = choc::json::parse(attachmentsJson);
            if (!attachmentsValue.isArray() || attachmentsValue.size() == 0) {
                log::error("beginRenderPassMRT: colorAttachments must be non-empty array");
                return c.number(-1);
            }

            std::vector<WGPURenderPassColorAttachment> colorAttachments;
            for (uint32_t i = 0; i < attachmentsValue.size(); ++i) {
                auto att = attachmentsValue[i];
                WGPURenderPassColorAttachment colorAttachment{};

                // Get view ID
                int viewId = static_cast<int>(att["viewId"].getWithDefault<int64_t>(-1));
                if (viewId == 0) {
                    colorAttachment.view = registry.currentSurfaceTextureView;
                } else {
                    auto viewIt = registry.textureViews.find(viewId);
                    if (viewIt != registry.textureViews.end()) {
                        colorAttachment.view = viewIt->second;
                    }
                }

                if (!colorAttachment.view) {
                    log::error("beginRenderPassMRT: view not found for attachment {}", i);
                    return c.number(-1);
                }

                // Clear value
                colorAttachment.clearValue = {
                    att["clearR"].getWithDefault<double>(0.0),
                    att["clearG"].getWithDefault<double>(0.0),
                    att["clearB"].getWithDefault<double>(0.0),
                    att["clearA"].getWithDefault<double>(1.0)
                };

                colorAttachment.loadOp = stringToLoadOp(att["loadOp"].toString());
                colorAttachment.storeOp = stringToStoreOp(att["storeOp"].toString());
                colorAttachment.depthSlice = WGPU_DEPTH_SLICE_UNDEFINED;

                colorAttachments.push_back(colorAttachment);
            }

            WGPURenderPassDescriptor passDesc{};
            passDesc.colorAttachmentCount = colorAttachments.size();
            passDesc.colorAttachments = colorAttachments.data();

            WGPURenderPassEncoder pass = wgpuCommandEncoderBeginRenderPass(encIt->second, &passDesc);
            if (!pass) return c.number(-1);

            int id = registry.nextId++;
            registry.renderPassEncoders[id] = pass;
            return c.number(id);
        });

    // _pass_setPipeline(passId, pipelineId)
    registerFunc(jsContext, "_pass_setPipeline",
        [&registry](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            int passId = getArg<int>(args, 0, -1);
            int pipelineId = getArg<int>(args, 1, -1);

            auto passIt = registry.renderPassEncoders.find(passId);
            auto pipeIt = registry.renderPipelines.find(pipelineId);

            if (passIt == registry.renderPassEncoders.end() ||
                pipeIt == registry.renderPipelines.end()) {
                return c.undefined();
            }

            wgpuRenderPassEncoderSetPipeline(passIt->second, pipeIt->second);
            return c.undefined();
        });

    // _pass_draw(passId, vertexCount, instanceCount, firstVertex, firstInstance)
    registerFunc(jsContext, "_pass_draw",
        [&registry](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            int passId = getArg<int>(args, 0, -1);
            int vertexCount = getArg<int>(args, 1, 3);
            int instanceCount = getArg<int>(args, 2, 1);
            int firstVertex = getArg<int>(args, 3, 0);
            int firstInstance = getArg<int>(args, 4, 0);

            auto passIt = registry.renderPassEncoders.find(passId);
            if (passIt == registry.renderPassEncoders.end()) {
                return c.undefined();
            }

            wgpuRenderPassEncoderDraw(passIt->second, vertexCount, instanceCount,
                                       firstVertex, firstInstance);
            return c.undefined();
        });

    // _pass_end(passId)
    registerFunc(jsContext, "_pass_end",
        [&registry](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            int passId = getArg<int>(args, 0, -1);

            auto passIt = registry.renderPassEncoders.find(passId);
            if (passIt == registry.renderPassEncoders.end()) {
                return c.undefined();
            }

            wgpuRenderPassEncoderEnd(passIt->second);
            wgpuRenderPassEncoderRelease(passIt->second);
            registry.renderPassEncoders.erase(passIt);
            return c.undefined();
        });

    // _encoder_finish(encoderId) -> command buffer ID
    registerFunc(jsContext, "_encoder_finish",
        [&registry](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            int encoderId = getArg<int>(args, 0, -1);

            auto encIt = registry.commandEncoders.find(encoderId);
            if (encIt == registry.commandEncoders.end()) {
                return c.number(-1);
            }

            WGPUCommandBufferDescriptor desc{};
            WGPUCommandBuffer cmdBuffer = wgpuCommandEncoderFinish(encIt->second, &desc);

            // Release encoder after finish
            wgpuCommandEncoderRelease(encIt->second);
            registry.commandEncoders.erase(encIt);

            if (!cmdBuffer) return c.number(-1);

            int id = registry.nextId++;
            registry.commandBuffers[id] = cmdBuffer;
            return c.number(id);
        });

    // ---- Queue ----

    // _queue_submit(commandBufferIds...) - submits one or more command buffers
    registerFunc(jsContext, "_queue_submit",
        [window, &registry](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (!window) return c.undefined();

            WGPUQueue queue = window->queue();
            if (!queue) return c.undefined();

            std::vector<WGPUCommandBuffer> buffers;
            for (size_t i = 0; i < args.size(); ++i) {
                int id = getArg<int>(args, i, -1);
                auto it = registry.commandBuffers.find(id);
                if (it != registry.commandBuffers.end() && it->second) {
                    buffers.push_back(it->second);
                }
            }

            if (!buffers.empty()) {
                wgpuQueueSubmit(queue, buffers.size(), buffers.data());
            }

            // Release command buffers after submit
            for (size_t i = 0; i < args.size(); ++i) {
                int id = getArg<int>(args, i, -1);
                auto it = registry.commandBuffers.find(id);
                if (it != registry.commandBuffers.end()) {
                    if (it->second) wgpuCommandBufferRelease(it->second);
                    registry.commandBuffers.erase(it);
                }
            }

            return c.undefined();
        });

    // ---- Canvas Context ----

    // _gpuContext_configure(format) - configures the canvas context
    registerFunc(jsContext, "_gpuContext_configure",
        [&registry](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto formatStr = getArgStr(args, 0, "bgra8unorm");
            registry.configuredFormat = stringToTextureFormat(formatStr);
            registry.contextConfigured = true;  // Mark WebGPU mode as active
            return c.undefined();
        });

    // _gpuContext_getCurrentTexture() -> returns 0 (special marker for surface texture)
    registerFunc(jsContext, "_gpuContext_getCurrentTexture",
        [window, &registry](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
            // Update current surface texture
            if (window) {
                updateCurrentSurfaceTexture(registry, window->surface());
            }
            // Return 0 as special marker for surface texture
            return c.number(0);
        });

    // _texture_createView(textureId) -> view ID
    registerFunc(jsContext, "_texture_createView",
        [window, &registry](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            int textureId = getArg<int>(args, 0, -1);

            WGPUTexture texture = nullptr;
            if (textureId == 0) {
                // Surface texture
                texture = registry.currentSurfaceTexture;
            }
            // TODO: Add support for user-created textures

            if (!texture) {
                return c.number(-1);
            }

            // Create texture view
            WGPUTextureViewDescriptor viewDesc{};
            viewDesc.format = registry.configuredFormat;
            viewDesc.dimension = WGPUTextureViewDimension_2D;
            viewDesc.baseMipLevel = 0;
            viewDesc.mipLevelCount = 1;
            viewDesc.baseArrayLayer = 0;
            viewDesc.arrayLayerCount = 1;
            viewDesc.aspect = WGPUTextureAspect_All;

            WGPUTextureView view = wgpuTextureCreateView(texture, &viewDesc);
            if (!view) return c.number(-1);

            // For surface texture, store in special slot and return 0
            if (textureId == 0) {
                if (registry.currentSurfaceTextureView) {
                    wgpuTextureViewRelease(registry.currentSurfaceTextureView);
                }
                registry.currentSurfaceTextureView = view;
                return c.number(0);
            }

            int id = registry.nextId++;
            registry.textureViews[id] = view;
            return c.number(id);
        });

    // ---- Window dimensions ----

    // _gpu_getCanvasWidth() -> width
    registerFunc(jsContext, "_gpu_getCanvasWidth",
        [window](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
            return c.number(window ? window->pixelWidth() : 800);
        });

    // _gpu_getCanvasHeight() -> height
    registerFunc(jsContext, "_gpu_getCanvasHeight",
        [window](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
            return c.number(window ? window->pixelHeight() : 600);
        });

    // _gpu_getSurfaceFormat() -> format string
    registerFunc(jsContext, "_gpu_getSurfaceFormat",
        [window](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
            if (!window) return c.string("bgra8unorm");
            WGPUTextureFormat format = window->surfaceFormat();
            switch (format) {
                case WGPUTextureFormat_BGRA8Unorm: return c.string("bgra8unorm");
                case WGPUTextureFormat_RGBA8Unorm: return c.string("rgba8unorm");
                case WGPUTextureFormat_BGRA8UnormSrgb: return c.string("bgra8unorm-srgb");
                case WGPUTextureFormat_RGBA8UnormSrgb: return c.string("rgba8unorm-srgb");
                default: return c.string("bgra8unorm");
            }
        });

    // ==========================================================================
    // Phase 2: Buffers and Bind Groups
    // ==========================================================================

    // ---- Buffers ----

    // _device_createBuffer(size, usage, mappedAtCreation) -> buffer ID
    registerFunc(jsContext, "_device_createBuffer",
        [window, &registry](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (!window) return c.number(-1);

            int64_t size = getArg<int64_t>(args,0, 0);
            int usage = getArg<int>(args, 1, 0);
            bool mappedAtCreation = getArg<bool>(args, 2, false);

            if (size <= 0) {
                log::error("createBuffer: invalid size");
                return c.number(-1);
            }

            WGPUDevice device = window->device();
            if (!device) return c.number(-1);

            WGPUBufferDescriptor desc{};
            desc.size = static_cast<uint64_t>(size);
            desc.usage = static_cast<WGPUBufferUsage>(usage);
            desc.mappedAtCreation = mappedAtCreation;

            WGPUBuffer buffer = wgpuDeviceCreateBuffer(device, &desc);
            if (!buffer) {
                log::error("Failed to create buffer");
                return c.number(-1);
            }

            int id = registry.nextId++;
            registry.buffers[id] = buffer;
            return c.number(id);
        });

    // _buffer_destroy(bufferId)
    registerFunc(jsContext, "_buffer_destroy",
        [&registry](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            int bufferId = getArg<int>(args, 0, -1);
            auto it = registry.buffers.find(bufferId);
            if (it != registry.buffers.end()) {
                if (it->second) wgpuBufferRelease(it->second);
                registry.buffers.erase(it);
            }
            return c.undefined();
        });

    // _queue_writeBuffer(bufferId, bufferOffset, dataPtr, dataSize)
    // dataPtr is passed as a pointer from JS ArrayBuffer
    registerFunc(jsContext, "_queue_writeBuffer",
        [window, &registry](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (!window) return c.undefined();

            int bufferId = getArg<int>(args, 0, -1);
            int64_t bufferOffset = getArg<int64_t>(args,1, 0);

            auto bufIt = registry.buffers.find(bufferId);
            if (bufIt == registry.buffers.end()) {
                log::error("writeBuffer: buffer not found");
                return c.undefined();
            }

            // Get the data from jsengine::Value (should be an array of numbers)
            if (args.size() < 3 || !args[2].isArray()) {
                log::error("writeBuffer: data must be an array");
                return c.undefined();
            }

            // Convert array to bytes
            std::vector<uint8_t> data;
            auto dataArg = args[2];
            uint32_t arraySize = dataArg.length();
            data.reserve(arraySize);
            for (uint32_t i = 0; i < arraySize; ++i) {
                auto val = dataArg.getProperty(i);
                data.push_back(static_cast<uint8_t>(val.toNumber()));
            }

            WGPUQueue queue = window->queue();
            if (queue && !data.empty()) {
                wgpuQueueWriteBuffer(queue, bufIt->second,
                                     static_cast<uint64_t>(bufferOffset),
                                     data.data(), data.size());
            }

            return c.undefined();
        });

    // ---- Bind Group Layouts ----

    // _device_createBindGroupLayout(entriesJson) -> layout ID
    registerFunc(jsContext, "_device_createBindGroupLayout",
        [window, &registry](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (!window) return c.number(-1);

            auto entriesJson = getArgStr(args, 0, "[]");
            WGPUDevice device = window->device();
            if (!device) return c.number(-1);

            // Parse JSON entries
            auto entriesValue = choc::json::parse(entriesJson);
            if (!entriesValue.isArray()) {
                log::error("createBindGroupLayout: entries must be an array");
                return c.number(-1);
            }

            std::vector<WGPUBindGroupLayoutEntry> entries;
            for (uint32_t i = 0; i < entriesValue.size(); ++i) {
                auto e = entriesValue[i];
                WGPUBindGroupLayoutEntry entry{};
                entry.binding = static_cast<uint32_t>(e["binding"].getWithDefault<int64_t>(0));
                entry.visibility = static_cast<WGPUShaderStage>(e["visibility"].getWithDefault<int64_t>(0));

                // Check for buffer binding
                if (e.hasObjectMember("buffer")) {
                    auto buf = e["buffer"];
                    entry.buffer.type = WGPUBufferBindingType_Uniform;
                    auto typeStr = buf["type"].toString();
                    if (typeStr == "storage") entry.buffer.type = WGPUBufferBindingType_Storage;
                    else if (typeStr == "read-only-storage") entry.buffer.type = WGPUBufferBindingType_ReadOnlyStorage;
                }

                // Check for texture binding (Phase 4)
                if (e.hasObjectMember("texture")) {
                    auto tex = e["texture"];
                    entry.texture.sampleType = stringToTextureSampleType(tex["sampleType"].toString());
                    entry.texture.viewDimension = stringToTextureViewDimension(tex["viewDimension"].toString());
                    entry.texture.multisampled = tex["multisampled"].getWithDefault<bool>(false);
                }

                // Check for sampler binding (Phase 4)
                if (e.hasObjectMember("sampler")) {
                    auto samp = e["sampler"];
                    entry.sampler.type = stringToSamplerBindingType(samp["type"].toString());
                }

                // Check for storage texture binding (Phase 12)
                if (e.hasObjectMember("storageTexture")) {
                    auto st = e["storageTexture"];
                    entry.storageTexture.access = stringToStorageTextureAccess(
                        st.hasObjectMember("access") ? st["access"].toString() : "write-only");
                    entry.storageTexture.format = stringToTextureFormat(
                        st.hasObjectMember("format") ? st["format"].toString() : "rgba8unorm");
                    entry.storageTexture.viewDimension = stringToTextureViewDimension(
                        st.hasObjectMember("viewDimension") ? st["viewDimension"].toString() : "2d");
                }

                entries.push_back(entry);
            }

            WGPUBindGroupLayoutDescriptor desc{};
            desc.entryCount = entries.size();
            desc.entries = entries.data();

            WGPUBindGroupLayout layout = wgpuDeviceCreateBindGroupLayout(device, &desc);
            if (!layout) {
                log::error("Failed to create bind group layout");
                return c.number(-1);
            }

            int id = registry.nextId++;
            registry.bindGroupLayouts[id] = layout;
            return c.number(id);
        });

    // ---- Pipeline Layouts ----

    // _device_createPipelineLayout(bindGroupLayoutIdsJson) -> layout ID
    registerFunc(jsContext, "_device_createPipelineLayout",
        [window, &registry](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (!window) return c.number(-1);

            auto idsJson = getArgStr(args, 0, "[]");
            WGPUDevice device = window->device();
            if (!device) return c.number(-1);

            auto idsValue = choc::json::parse(idsJson);
            if (!idsValue.isArray()) {
                log::error("createPipelineLayout: bindGroupLayouts must be an array");
                return c.number(-1);
            }

            std::vector<WGPUBindGroupLayout> layouts;
            for (uint32_t i = 0; i < idsValue.size(); ++i) {
                int layoutId = static_cast<int>(idsValue[i].getWithDefault<int64_t>(0));
                auto it = registry.bindGroupLayouts.find(layoutId);
                if (it != registry.bindGroupLayouts.end()) {
                    layouts.push_back(it->second);
                }
            }

            WGPUPipelineLayoutDescriptor desc{};
            desc.bindGroupLayoutCount = layouts.size();
            desc.bindGroupLayouts = layouts.data();

            WGPUPipelineLayout layout = wgpuDeviceCreatePipelineLayout(device, &desc);
            if (!layout) {
                log::error("Failed to create pipeline layout");
                return c.number(-1);
            }

            int id = registry.nextId++;
            registry.pipelineLayouts[id] = layout;
            return c.number(id);
        });

    // ---- Bind Groups ----

    // _device_createBindGroup(layoutId, entriesJson) -> bind group ID
    registerFunc(jsContext, "_device_createBindGroup",
        [window, &registry](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (!window) return c.number(-1);

            int layoutId = getArg<int>(args, 0, -1);
            auto entriesJson = getArgStr(args, 1, "[]");

            auto layoutIt = registry.bindGroupLayouts.find(layoutId);
            if (layoutIt == registry.bindGroupLayouts.end()) {
                log::error("createBindGroup: layout not found");
                return c.number(-1);
            }

            WGPUDevice device = window->device();
            if (!device) return c.number(-1);

            auto entriesValue = choc::json::parse(entriesJson);
            if (!entriesValue.isArray()) {
                log::error("createBindGroup: entries must be an array");
                return c.number(-1);
            }

            std::vector<WGPUBindGroupEntry> entries;
            for (uint32_t i = 0; i < entriesValue.size(); ++i) {
                auto e = entriesValue[i];
                WGPUBindGroupEntry entry{};
                entry.binding = static_cast<uint32_t>(e["binding"].getWithDefault<int64_t>(0));

                // Check for buffer binding
                if (e.hasObjectMember("bufferId")) {
                    int bufferId = static_cast<int>(e["bufferId"].getWithDefault<int64_t>(0));
                    auto bufIt = registry.buffers.find(bufferId);
                    if (bufIt != registry.buffers.end()) {
                        entry.buffer = bufIt->second;
                        entry.offset = static_cast<uint64_t>(e["offset"].getWithDefault<int64_t>(0));
                        entry.size = static_cast<uint64_t>(e["size"].getWithDefault<int64_t>(0));
                    }
                }

                // Check for texture view binding (Phase 4)
                if (e.hasObjectMember("textureViewId")) {
                    int viewId = static_cast<int>(e["textureViewId"].getWithDefault<int64_t>(-1));
                    auto viewIt = registry.textureViews.find(viewId);
                    if (viewIt != registry.textureViews.end()) {
                        entry.textureView = viewIt->second;
                    }
                }

                // Check for sampler binding (Phase 4)
                if (e.hasObjectMember("samplerId")) {
                    int samplerId = static_cast<int>(e["samplerId"].getWithDefault<int64_t>(-1));
                    auto sampIt = registry.samplers.find(samplerId);
                    if (sampIt != registry.samplers.end()) {
                        entry.sampler = sampIt->second;
                    }
                }

                entries.push_back(entry);
            }

            WGPUBindGroupDescriptor desc{};
            desc.layout = layoutIt->second;
            desc.entryCount = entries.size();
            desc.entries = entries.data();

            WGPUBindGroup bindGroup = wgpuDeviceCreateBindGroup(device, &desc);
            if (!bindGroup) {
                log::error("Failed to create bind group");
                return c.number(-1);
            }

            int id = registry.nextId++;
            registry.bindGroups[id] = bindGroup;
            return c.number(id);
        });

    // ---- Render Pass Commands (Phase 2 additions) ----

    // _pass_setVertexBuffer(passId, slot, bufferId, offset, size)
    registerFunc(jsContext, "_pass_setVertexBuffer",
        [&registry](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            int passId = getArg<int>(args, 0, -1);
            int slot = getArg<int>(args, 1, 0);
            int bufferId = getArg<int>(args, 2, -1);
            int64_t offset = getArg<int64_t>(args,3, 0);
            int64_t size = getArg<int64_t>(args,4, 0);  // 0 means whole buffer

            auto passIt = registry.renderPassEncoders.find(passId);
            auto bufIt = registry.buffers.find(bufferId);

            if (passIt == registry.renderPassEncoders.end() ||
                bufIt == registry.buffers.end()) {
                return c.undefined();
            }

            wgpuRenderPassEncoderSetVertexBuffer(
                passIt->second,
                static_cast<uint32_t>(slot),
                bufIt->second,
                static_cast<uint64_t>(offset),
                size > 0 ? static_cast<uint64_t>(size) : WGPU_WHOLE_SIZE
            );

            return c.undefined();
        });

    // _pass_setIndexBuffer(passId, bufferId, format, offset, size)
    registerFunc(jsContext, "_pass_setIndexBuffer",
        [&registry](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            int passId = getArg<int>(args, 0, -1);
            int bufferId = getArg<int>(args, 1, -1);
            auto formatStr = getArgStr(args, 2, "uint16");
            int64_t offset = getArg<int64_t>(args,3, 0);
            int64_t size = getArg<int64_t>(args,4, 0);

            auto passIt = registry.renderPassEncoders.find(passId);
            auto bufIt = registry.buffers.find(bufferId);

            if (passIt == registry.renderPassEncoders.end() ||
                bufIt == registry.buffers.end()) {
                return c.undefined();
            }

            WGPUIndexFormat format = WGPUIndexFormat_Uint16;
            if (formatStr == "uint32") format = WGPUIndexFormat_Uint32;

            wgpuRenderPassEncoderSetIndexBuffer(
                passIt->second,
                bufIt->second,
                format,
                static_cast<uint64_t>(offset),
                size > 0 ? static_cast<uint64_t>(size) : WGPU_WHOLE_SIZE
            );

            return c.undefined();
        });

    // _pass_setBindGroup(passId, index, bindGroupId)
    registerFunc(jsContext, "_pass_setBindGroup",
        [&registry](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            int passId = getArg<int>(args, 0, -1);
            int index = getArg<int>(args, 1, 0);
            int bindGroupId = getArg<int>(args, 2, -1);

            auto passIt = registry.renderPassEncoders.find(passId);
            auto bgIt = registry.bindGroups.find(bindGroupId);

            if (passIt == registry.renderPassEncoders.end() ||
                bgIt == registry.bindGroups.end()) {
                return c.undefined();
            }

            wgpuRenderPassEncoderSetBindGroup(
                passIt->second,
                static_cast<uint32_t>(index),
                bgIt->second,
                0, nullptr  // No dynamic offsets for now
            );

            return c.undefined();
        });

    // _pass_drawIndexed(passId, indexCount, instanceCount, firstIndex, baseVertex, firstInstance)
    registerFunc(jsContext, "_pass_drawIndexed",
        [&registry](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            int passId = getArg<int>(args, 0, -1);
            int indexCount = getArg<int>(args, 1, 0);
            int instanceCount = getArg<int>(args, 2, 1);
            int firstIndex = getArg<int>(args, 3, 0);
            int baseVertex = getArg<int>(args, 4, 0);
            int firstInstance = getArg<int>(args, 5, 0);

            auto passIt = registry.renderPassEncoders.find(passId);
            if (passIt == registry.renderPassEncoders.end()) {
                return c.undefined();
            }

            wgpuRenderPassEncoderDrawIndexed(
                passIt->second,
                static_cast<uint32_t>(indexCount),
                static_cast<uint32_t>(instanceCount),
                static_cast<uint32_t>(firstIndex),
                static_cast<int32_t>(baseVertex),
                static_cast<uint32_t>(firstInstance)
            );

            return c.undefined();
        });

    // _pass_setStencilReference(passId, reference)
    registerFunc(jsContext, "_pass_setStencilReference",
        [&registry](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            int passId = getArg<int>(args, 0, -1);
            uint32_t reference = static_cast<uint32_t>(getArg<int>(args, 1, 0));

            auto it = registry.renderPassEncoders.find(passId);
            if (it == registry.renderPassEncoders.end()) {
                log::error("setStencilReference: render pass not found");
                return c.undefined();
            }

            wgpuRenderPassEncoderSetStencilReference(it->second, reference);
            return c.undefined();
        });

    // _pass_setScissorRect(passId, x, y, width, height)
    registerFunc(jsContext, "_pass_setScissorRect",
        [&registry](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            int passId = getArg<int>(args, 0, -1);
            uint32_t x = static_cast<uint32_t>(getArg<int>(args, 1, 0));
            uint32_t y = static_cast<uint32_t>(getArg<int>(args, 2, 0));
            uint32_t width = static_cast<uint32_t>(getArg<int>(args, 3, 0));
            uint32_t height = static_cast<uint32_t>(getArg<int>(args, 4, 0));

            auto it = registry.renderPassEncoders.find(passId);
            if (it == registry.renderPassEncoders.end()) {
                log::error("setScissorRect: render pass not found");
                return c.undefined();
            }

            wgpuRenderPassEncoderSetScissorRect(it->second, x, y, width, height);
            return c.undefined();
        });

    // _pass_setViewport(passId, x, y, width, height, minDepth, maxDepth)
    registerFunc(jsContext, "_pass_setViewport",
        [&registry](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            int passId = getArg<int>(args, 0, -1);
            float x = getArg<double>(args, 1, 0.0);
            float y = getArg<double>(args, 2, 0.0);
            float width = getArg<double>(args, 3, 0.0);
            float height = getArg<double>(args, 4, 0.0);
            float minDepth = getArg<double>(args, 5, 0.0);
            float maxDepth = getArg<double>(args, 6, 1.0);

            auto it = registry.renderPassEncoders.find(passId);
            if (it == registry.renderPassEncoders.end()) {
                log::error("setViewport: render pass not found");
                return c.undefined();
            }

            wgpuRenderPassEncoderSetViewport(it->second, x, y, width, height, minDepth, maxDepth);
            return c.undefined();
        });

    // ---- Pipeline with vertex buffers ----

    // _device_createRenderPipelineWithBuffers(descJson) -> pipeline ID
    // Supports vertex buffer layouts
    registerFunc(jsContext, "_device_createRenderPipelineWithBuffers",
        [window, &registry](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (!window) return c.number(-1);

            auto descJson = getArgStr(args, 0, "{}");
            WGPUDevice device = window->device();
            if (!device) return c.number(-1);

            auto desc = choc::json::parse(descJson);

            // Get shader modules
            int vsId = static_cast<int>(desc["vertexModuleId"].getWithDefault<int64_t>(0));
            int fsId = static_cast<int>(desc["fragmentModuleId"].getWithDefault<int64_t>(0));
            auto vsEntry = desc["vertexEntry"].toString();
            auto fsEntry = desc["fragmentEntry"].toString();
            auto formatStr = desc["format"].toString();

            auto vsIt = registry.shaderModules.find(vsId);
            auto fsIt = registry.shaderModules.find(fsId);
            if (vsIt == registry.shaderModules.end() || fsIt == registry.shaderModules.end()) {
                log::error("createRenderPipelineWithBuffers: shader module not found");
                return c.number(-1);
            }

            WGPUTextureFormat format = stringToTextureFormat(formatStr);

            // Parse vertex buffer layouts
            std::vector<WGPUVertexBufferLayout> vertexBuffers;
            std::vector<std::vector<WGPUVertexAttribute>> allAttributes;

            if (desc.hasObjectMember("vertexBuffers") && desc["vertexBuffers"].isArray()) {
                auto vbs = desc["vertexBuffers"];
                for (uint32_t i = 0; i < vbs.size(); ++i) {
                    auto vb = vbs[i];
                    WGPUVertexBufferLayout layout{};
                    layout.arrayStride = static_cast<uint64_t>(vb["arrayStride"].getWithDefault<int64_t>(0));
                    layout.stepMode = WGPUVertexStepMode_Vertex;

                    if (vb.hasObjectMember("stepMode")) {
                        auto stepMode = vb["stepMode"].toString();
                        if (stepMode == "instance") layout.stepMode = WGPUVertexStepMode_Instance;
                    }

                    // Parse attributes
                    std::vector<WGPUVertexAttribute> attrs;
                    if (vb.hasObjectMember("attributes") && vb["attributes"].isArray()) {
                        auto attrsArr = vb["attributes"];
                        for (uint32_t j = 0; j < attrsArr.size(); ++j) {
                            auto a = attrsArr[j];
                            WGPUVertexAttribute attr{};
                            attr.shaderLocation = static_cast<uint32_t>(a["shaderLocation"].getWithDefault<int64_t>(0));
                            attr.offset = static_cast<uint64_t>(a["offset"].getWithDefault<int64_t>(0));

                            auto formatName = a["format"].toString();
                            if (formatName == "float32") attr.format = WGPUVertexFormat_Float32;
                            else if (formatName == "float32x2") attr.format = WGPUVertexFormat_Float32x2;
                            else if (formatName == "float32x3") attr.format = WGPUVertexFormat_Float32x3;
                            else if (formatName == "float32x4") attr.format = WGPUVertexFormat_Float32x4;
                            else if (formatName == "uint32") attr.format = WGPUVertexFormat_Uint32;
                            else if (formatName == "sint32") attr.format = WGPUVertexFormat_Sint32;
                            else attr.format = WGPUVertexFormat_Float32;

                            attrs.push_back(attr);
                        }
                    }

                    allAttributes.push_back(std::move(attrs));
                    vertexBuffers.push_back(layout);
                }

                // Set attribute pointers after all are allocated
                for (size_t i = 0; i < vertexBuffers.size(); ++i) {
                    vertexBuffers[i].attributeCount = allAttributes[i].size();
                    vertexBuffers[i].attributes = allAttributes[i].data();
                }
            }

            // Pipeline layout
            WGPUPipelineLayout pipelineLayout = nullptr;
            if (desc.hasObjectMember("layoutId")) {
                int layoutId = static_cast<int>(desc["layoutId"].getWithDefault<int64_t>(0));
                auto it = registry.pipelineLayouts.find(layoutId);
                if (it != registry.pipelineLayouts.end()) {
                    pipelineLayout = it->second;
                }
            }

            // Create pipeline descriptor
            WGPURenderPipelineDescriptor pipelineDesc{};
            pipelineDesc.layout = pipelineLayout;  // nullptr means auto layout

            // Vertex state
            pipelineDesc.vertex.module = vsIt->second;
            pipelineDesc.vertex.entryPoint = {vsEntry.c_str(), vsEntry.size()};
            pipelineDesc.vertex.bufferCount = vertexBuffers.size();
            pipelineDesc.vertex.buffers = vertexBuffers.empty() ? nullptr : vertexBuffers.data();

            // Parse blend state if provided
            WGPUBlendState blendState{};
            bool hasBlend = desc.hasObjectMember("blend");
            if (hasBlend) {
                auto blend = desc["blend"];

                // Color blend
                if (blend.hasObjectMember("color")) {
                    auto color = blend["color"];
                    blendState.color.operation = stringToBlendOperation(
                        color.hasObjectMember("operation") ? color["operation"].toString() : "add");
                    blendState.color.srcFactor = stringToBlendFactor(
                        color.hasObjectMember("srcFactor") ? color["srcFactor"].toString() : "one");
                    blendState.color.dstFactor = stringToBlendFactor(
                        color.hasObjectMember("dstFactor") ? color["dstFactor"].toString() : "zero");
                }

                // Alpha blend
                if (blend.hasObjectMember("alpha")) {
                    auto alpha = blend["alpha"];
                    blendState.alpha.operation = stringToBlendOperation(
                        alpha.hasObjectMember("operation") ? alpha["operation"].toString() : "add");
                    blendState.alpha.srcFactor = stringToBlendFactor(
                        alpha.hasObjectMember("srcFactor") ? alpha["srcFactor"].toString() : "one");
                    blendState.alpha.dstFactor = stringToBlendFactor(
                        alpha.hasObjectMember("dstFactor") ? alpha["dstFactor"].toString() : "zero");
                }
            }

            // Fragment state - support multiple render targets
            std::vector<WGPUColorTargetState> colorTargets;
            std::vector<WGPUBlendState> blendStates;  // Keep blend states alive

            if (desc.hasObjectMember("targets") && desc["targets"].isArray()) {
                // Multiple render targets
                auto targetsArr = desc["targets"];
                blendStates.resize(targetsArr.size());
                for (uint32_t i = 0; i < targetsArr.size(); ++i) {
                    auto t = targetsArr[i];
                    WGPUColorTargetState target{};
                    target.format = stringToTextureFormat(t["format"].toString());
                    target.writeMask = WGPUColorWriteMask_All;

                    // Per-target blend state
                    if (t.hasObjectMember("blend")) {
                        auto blend = t["blend"];
                        if (blend.hasObjectMember("color")) {
                            auto color = blend["color"];
                            blendStates[i].color.operation = stringToBlendOperation(
                                color.hasObjectMember("operation") ? color["operation"].toString() : "add");
                            blendStates[i].color.srcFactor = stringToBlendFactor(
                                color.hasObjectMember("srcFactor") ? color["srcFactor"].toString() : "one");
                            blendStates[i].color.dstFactor = stringToBlendFactor(
                                color.hasObjectMember("dstFactor") ? color["dstFactor"].toString() : "zero");
                        }
                        if (blend.hasObjectMember("alpha")) {
                            auto alpha = blend["alpha"];
                            blendStates[i].alpha.operation = stringToBlendOperation(
                                alpha.hasObjectMember("operation") ? alpha["operation"].toString() : "add");
                            blendStates[i].alpha.srcFactor = stringToBlendFactor(
                                alpha.hasObjectMember("srcFactor") ? alpha["srcFactor"].toString() : "one");
                            blendStates[i].alpha.dstFactor = stringToBlendFactor(
                                alpha.hasObjectMember("dstFactor") ? alpha["dstFactor"].toString() : "zero");
                        }
                        target.blend = &blendStates[i];
                    }
                    colorTargets.push_back(target);
                }
            } else {
                // Single target (backward compatibility)
                WGPUColorTargetState colorTarget{};
                colorTarget.format = format;
                colorTarget.blend = hasBlend ? &blendState : nullptr;
                colorTarget.writeMask = WGPUColorWriteMask_All;
                colorTargets.push_back(colorTarget);
            }

            WGPUFragmentState fragmentState{};
            fragmentState.module = fsIt->second;
            fragmentState.entryPoint = {fsEntry.c_str(), fsEntry.size()};
            fragmentState.targetCount = colorTargets.size();
            fragmentState.targets = colorTargets.data();
            pipelineDesc.fragment = &fragmentState;

            // Primitive state
            pipelineDesc.primitive.topology = WGPUPrimitiveTopology_TriangleList;
            if (desc.hasObjectMember("topology")) {
                pipelineDesc.primitive.topology = stringToTopology(desc["topology"].toString());
            }
            pipelineDesc.primitive.frontFace = WGPUFrontFace_CCW;
            pipelineDesc.primitive.cullMode = WGPUCullMode_None;
            if (desc.hasObjectMember("cullMode")) {
                auto cullStr = desc["cullMode"].toString();
                if (cullStr == "back") pipelineDesc.primitive.cullMode = WGPUCullMode_Back;
                else if (cullStr == "front") pipelineDesc.primitive.cullMode = WGPUCullMode_Front;
            }

            // Depth/stencil state (optional)
            WGPUDepthStencilState depthStencil{};
            bool hasDepth = desc.hasObjectMember("depthStencil");
            if (hasDepth) {
                auto ds = desc["depthStencil"];
                auto depthFormatStr = ds["format"].toString();
                depthStencil.format = stringToTextureFormat(depthFormatStr);
                depthStencil.depthWriteEnabled = WGPUOptionalBool_True;
                depthStencil.depthCompare = WGPUCompareFunction_Less;

                // Depth state
                if (ds.hasObjectMember("depthWriteEnabled")) {
                    depthStencil.depthWriteEnabled = ds["depthWriteEnabled"].getWithDefault<bool>(true)
                        ? WGPUOptionalBool_True : WGPUOptionalBool_False;
                }
                if (ds.hasObjectMember("depthCompare")) {
                    depthStencil.depthCompare = stringToCompareFunction(ds["depthCompare"].toString());
                }

                // Depth bias
                if (ds.hasObjectMember("depthBias")) {
                    depthStencil.depthBias = static_cast<int32_t>(ds["depthBias"].getWithDefault<int64_t>(0));
                }
                if (ds.hasObjectMember("depthBiasSlopeScale")) {
                    depthStencil.depthBiasSlopeScale = static_cast<float>(ds["depthBiasSlopeScale"].getWithDefault<double>(0.0));
                }
                if (ds.hasObjectMember("depthBiasClamp")) {
                    depthStencil.depthBiasClamp = static_cast<float>(ds["depthBiasClamp"].getWithDefault<double>(0.0));
                }

                // Stencil read/write masks
                depthStencil.stencilReadMask = 0xFFFFFFFF;
                depthStencil.stencilWriteMask = 0xFFFFFFFF;
                if (ds.hasObjectMember("stencilReadMask")) {
                    depthStencil.stencilReadMask = static_cast<uint32_t>(ds["stencilReadMask"].getWithDefault<int64_t>(0xFFFFFFFF));
                }
                if (ds.hasObjectMember("stencilWriteMask")) {
                    depthStencil.stencilWriteMask = static_cast<uint32_t>(ds["stencilWriteMask"].getWithDefault<int64_t>(0xFFFFFFFF));
                }

                // Helper to parse stencil face state
                auto parseStencilFace = [](const choc::value::ValueView& face) -> WGPUStencilFaceState {
                    WGPUStencilFaceState state{};
                    state.compare = WGPUCompareFunction_Always;
                    state.failOp = WGPUStencilOperation_Keep;
                    state.depthFailOp = WGPUStencilOperation_Keep;
                    state.passOp = WGPUStencilOperation_Keep;

                    if (face.hasObjectMember("compare")) {
                        state.compare = stringToCompareFunction(face["compare"].toString());
                    }
                    if (face.hasObjectMember("failOp")) {
                        state.failOp = stringToStencilOperation(face["failOp"].toString());
                    }
                    if (face.hasObjectMember("depthFailOp")) {
                        state.depthFailOp = stringToStencilOperation(face["depthFailOp"].toString());
                    }
                    if (face.hasObjectMember("passOp")) {
                        state.passOp = stringToStencilOperation(face["passOp"].toString());
                    }
                    return state;
                };

                // Stencil front face
                if (ds.hasObjectMember("stencilFront")) {
                    depthStencil.stencilFront = parseStencilFace(ds["stencilFront"]);
                } else {
                    // Default stencil state
                    depthStencil.stencilFront.compare = WGPUCompareFunction_Always;
                    depthStencil.stencilFront.failOp = WGPUStencilOperation_Keep;
                    depthStencil.stencilFront.depthFailOp = WGPUStencilOperation_Keep;
                    depthStencil.stencilFront.passOp = WGPUStencilOperation_Keep;
                }

                // Stencil back face
                if (ds.hasObjectMember("stencilBack")) {
                    depthStencil.stencilBack = parseStencilFace(ds["stencilBack"]);
                } else {
                    // Default stencil state
                    depthStencil.stencilBack.compare = WGPUCompareFunction_Always;
                    depthStencil.stencilBack.failOp = WGPUStencilOperation_Keep;
                    depthStencil.stencilBack.depthFailOp = WGPUStencilOperation_Keep;
                    depthStencil.stencilBack.passOp = WGPUStencilOperation_Keep;
                }

                pipelineDesc.depthStencil = &depthStencil;
            }

            // Multisample state
            pipelineDesc.multisample.count = 1;
            pipelineDesc.multisample.mask = 0xFFFFFFFF;
            if (desc.hasObjectMember("multisample")) {
                auto ms = desc["multisample"];
                if (ms.hasObjectMember("count")) {
                    pipelineDesc.multisample.count = static_cast<uint32_t>(ms["count"].getWithDefault<int64_t>(1));
                }
                if (ms.hasObjectMember("mask")) {
                    pipelineDesc.multisample.mask = static_cast<uint32_t>(ms["mask"].getWithDefault<int64_t>(0xFFFFFFFF));
                }
                if (ms.hasObjectMember("alphaToCoverageEnabled")) {
                    pipelineDesc.multisample.alphaToCoverageEnabled = ms["alphaToCoverageEnabled"].getWithDefault<bool>(false);
                }
            }

            WGPURenderPipeline pipeline = wgpuDeviceCreateRenderPipeline(device, &pipelineDesc);
            if (!pipeline) {
                log::error("Failed to create render pipeline with buffers");
                return c.number(-1);
            }

            int id = registry.nextId++;
            registry.renderPipelines[id] = pipeline;
            return c.number(id);
        });

    // _renderPipeline_getBindGroupLayout(pipelineId, groupIndex) -> bind group layout ID
    registerFunc(jsContext, "_renderPipeline_getBindGroupLayout",
        [&registry](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            int pipelineId = getArg<int>(args, 0, -1);
            int groupIndex = getArg<int>(args, 1, 0);

            auto it = registry.renderPipelines.find(pipelineId);
            if (it == registry.renderPipelines.end()) {
                log::error("getBindGroupLayout: render pipeline not found");
                return c.number(-1);
            }

            WGPUBindGroupLayout layout = wgpuRenderPipelineGetBindGroupLayout(it->second, groupIndex);
            if (!layout) {
                log::error("getBindGroupLayout: failed to get layout for group {}", groupIndex);
                return c.number(-1);
            }

            int id = registry.nextId++;
            registry.bindGroupLayouts[id] = layout;
            return c.number(id);
        });

    // ==========================================================================
    // Phase 3: Depth Textures
    // ==========================================================================

    // _device_createTexture(width, height, format, usage, sampleCount, depthOrArrayLayers, mipLevelCount, dimension) -> texture ID
    // Parameters:
    //   width, height: texture dimensions
    //   format: texture format string (e.g., "rgba8unorm", "depth32float")
    //   usage: GPUTextureUsage flags
    //   sampleCount: MSAA sample count (default 1)
    //   depthOrArrayLayers: depth for 3D textures, array layers for 2d-array/cube (default 1)
    //   mipLevelCount: number of mip levels (default 1)
    //   dimension: "2d" (default), "3d", or "1d"
    registerFunc(jsContext, "_device_createTexture",
        [window, &registry](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (!window) return c.number(-1);

            int width = getArg<int>(args, 0, 0);
            int height = getArg<int>(args, 1, 0);
            auto formatStr = getArgStr(args, 2, "depth24plus");
            int usage = getArg<int>(args, 3, 0);
            int sampleCount = getArg<int>(args, 4, 1);
            int depthOrArrayLayers = getArg<int>(args, 5, 1);  // For cube maps: 6, for 2d-array: N layers
            int mipLevelCount = getArg<int>(args, 6, 1);       // For mipmaps
            auto dimensionStr = getArgStr(args, 7, "2d");  // "1d", "2d", or "3d"

            if (width <= 0 || height <= 0 || depthOrArrayLayers <= 0) {
                log::error("createTexture: invalid dimensions");
                return c.number(-1);
            }

            WGPUDevice device = window->device();
            if (!device) return c.number(-1);

            WGPUTextureFormat format = stringToTextureFormat(formatStr);

            // Parse dimension
            WGPUTextureDimension dimension = WGPUTextureDimension_2D;
            if (dimensionStr == "1d") dimension = WGPUTextureDimension_1D;
            else if (dimensionStr == "3d") dimension = WGPUTextureDimension_3D;

            WGPUTextureDescriptor desc{};
            desc.size = {
                static_cast<uint32_t>(width),
                static_cast<uint32_t>(height),
                static_cast<uint32_t>(depthOrArrayLayers)
            };
            desc.mipLevelCount = static_cast<uint32_t>(mipLevelCount);
            desc.sampleCount = static_cast<uint32_t>(sampleCount);
            desc.dimension = dimension;
            desc.format = format;
            desc.usage = static_cast<WGPUTextureUsage>(usage);

            WGPUTexture texture = wgpuDeviceCreateTexture(device, &desc);
            if (!texture) {
                log::error("Failed to create texture {}x{}x{} format={}", width, height, depthOrArrayLayers, formatStr);
                return c.number(-1);
            }

            int id = registry.nextId++;
            registry.textures[id] = texture;
            return c.number(id);
        });

    // _texture_destroy(textureId)
    registerFunc(jsContext, "_texture_destroy",
        [&registry](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            int textureId = getArg<int>(args, 0, -1);
            auto it = registry.textures.find(textureId);
            if (it != registry.textures.end()) {
                if (it->second) wgpuTextureRelease(it->second);
                registry.textures.erase(it);
            }
            // Also remove any views for this texture
            auto viewIt = registry.textureViews.find(textureId);
            if (viewIt != registry.textureViews.end()) {
                if (viewIt->second) wgpuTextureViewRelease(viewIt->second);
                registry.textureViews.erase(viewIt);
            }
            return c.undefined();
        });

    // _texture_createViewForTexture(textureId, format, dimension, baseMipLevel, mipLevelCount, baseArrayLayer, arrayLayerCount, aspect) -> view ID
    // Parameters:
    //   textureId: ID of texture to create view from
    //   format: format string (e.g., "rgba8unorm", "depth32float")
    //   dimension: "2d" (default), "cube", "2d-array", "3d", "cube-array"
    //   baseMipLevel: first mip level to include (default 0)
    //   mipLevelCount: number of mip levels (default 1, use 0 for all remaining)
    //   baseArrayLayer: first array layer (default 0)
    //   arrayLayerCount: number of array layers (default 1, use 0 for all remaining)
    //   aspect: "all" (default), "depth-only", "stencil-only"
    registerFunc(jsContext, "_texture_createViewForTexture",
        [&registry](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            int textureId = getArg<int>(args, 0, -1);
            auto formatStr = getArgStr(args, 1, "");
            auto dimensionStr = getArgStr(args, 2, "2d");
            int baseMipLevel = getArg<int>(args, 3, 0);
            int mipLevelCount = getArg<int>(args, 4, 1);
            int baseArrayLayer = getArg<int>(args, 5, 0);
            int arrayLayerCount = getArg<int>(args, 6, 1);
            auto aspectStr = getArgStr(args, 7, "all");

            auto texIt = registry.textures.find(textureId);
            if (texIt == registry.textures.end() || !texIt->second) {
                log::error("createViewForTexture: texture not found");
                return c.number(-1);
            }

            // Parse view dimension
            WGPUTextureViewDimension dimension = stringToTextureViewDimension(dimensionStr);

            // Parse aspect
            WGPUTextureAspect aspect = WGPUTextureAspect_All;
            if (aspectStr == "depth-only") aspect = WGPUTextureAspect_DepthOnly;
            else if (aspectStr == "stencil-only") aspect = WGPUTextureAspect_StencilOnly;

            WGPUTextureViewDescriptor viewDesc{};
            // Format is optional - if empty, inherit from texture
            if (!formatStr.empty()) {
                viewDesc.format = stringToTextureFormat(formatStr);
            }
            viewDesc.dimension = dimension;
            viewDesc.baseMipLevel = static_cast<uint32_t>(baseMipLevel);
            viewDesc.mipLevelCount = static_cast<uint32_t>(mipLevelCount);
            viewDesc.baseArrayLayer = static_cast<uint32_t>(baseArrayLayer);
            viewDesc.arrayLayerCount = static_cast<uint32_t>(arrayLayerCount);
            viewDesc.aspect = aspect;

            WGPUTextureView view = wgpuTextureCreateView(texIt->second, &viewDesc);
            if (!view) {
                log::error("Failed to create texture view (dim={}, layers={}+{})",
                           dimensionStr, baseArrayLayer, arrayLayerCount);
                return c.number(-1);
            }

            int id = registry.nextId++;
            registry.textureViews[id] = view;
            return c.number(id);
        });

    // _encoder_beginRenderPassWithDepth(encoderId, colorViewId, clearR, clearG, clearB, clearA, loadOp, storeOp, depthViewId, depthClearValue)
    registerFunc(jsContext, "_encoder_beginRenderPassWithDepth",
        [&registry](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            int encoderId = getArg<int>(args, 0, -1);
            int colorViewId = getArg<int>(args, 1, -1);
            double clearR = getArg<double>(args, 2, 0.0);
            double clearG = getArg<double>(args, 3, 0.0);
            double clearB = getArg<double>(args, 4, 0.0);
            double clearA = getArg<double>(args, 5, 1.0);
            auto loadOpStr = getArgStr(args, 6, "clear");
            auto storeOpStr = getArgStr(args, 7, "store");
            int depthViewId = getArg<int>(args, 8, -1);
            double depthClearValue = getArg<double>(args, 9, 1.0);
            // Optional stencil parameters (args 10-13)
            auto depthLoadOpStr = getArgStr(args, 10, "clear");
            auto depthStoreOpStr = getArgStr(args, 11, "store");
            auto stencilLoadOpStr = getArgStr(args, 12, "clear");
            auto stencilStoreOpStr = getArgStr(args, 13, "store");
            int stencilClearValue = getArg<int>(args, 14, 0);

            auto encIt = registry.commandEncoders.find(encoderId);
            if (encIt == registry.commandEncoders.end()) {
                log::error("beginRenderPassWithDepth: encoder not found");
                return c.number(-1);
            }

            // Get color texture view
            WGPUTextureView colorView = nullptr;
            if (colorViewId == 0) {
                colorView = registry.currentSurfaceTextureView;
            } else {
                auto viewIt = registry.textureViews.find(colorViewId);
                if (viewIt != registry.textureViews.end()) {
                    colorView = viewIt->second;
                }
            }

            if (!colorView) {
                log::error("beginRenderPassWithDepth: color view not found");
                return c.number(-1);
            }

            // Get depth texture view
            WGPUTextureView depthView = nullptr;
            auto depthViewIt = registry.textureViews.find(depthViewId);
            if (depthViewIt != registry.textureViews.end()) {
                depthView = depthViewIt->second;
            }

            if (!depthView) {
                log::error("beginRenderPassWithDepth: depth view not found");
                return c.number(-1);
            }

            // Color attachment
            WGPURenderPassColorAttachment colorAttachment{};
            colorAttachment.view = colorView;
            colorAttachment.loadOp = stringToLoadOp(loadOpStr);
            colorAttachment.storeOp = stringToStoreOp(storeOpStr);
            colorAttachment.clearValue = {clearR, clearG, clearB, clearA};
            colorAttachment.depthSlice = WGPU_DEPTH_SLICE_UNDEFINED;

            // Depth/stencil attachment
            WGPURenderPassDepthStencilAttachment depthAttachment{};
            depthAttachment.view = depthView;
            depthAttachment.depthLoadOp = stringToLoadOp(depthLoadOpStr);
            depthAttachment.depthStoreOp = stringToStoreOp(depthStoreOpStr);
            depthAttachment.depthClearValue = static_cast<float>(depthClearValue);
            depthAttachment.stencilLoadOp = stringToLoadOp(stencilLoadOpStr);
            depthAttachment.stencilStoreOp = stringToStoreOp(stencilStoreOpStr);
            depthAttachment.stencilClearValue = static_cast<uint32_t>(stencilClearValue);

            WGPURenderPassDescriptor passDesc{};
            passDesc.colorAttachmentCount = 1;
            passDesc.colorAttachments = &colorAttachment;
            passDesc.depthStencilAttachment = &depthAttachment;

            WGPURenderPassEncoder pass = wgpuCommandEncoderBeginRenderPass(encIt->second, &passDesc);
            if (!pass) return c.number(-1);

            int id = registry.nextId++;
            registry.renderPassEncoders[id] = pass;
            return c.number(id);
        });

    // ==========================================================================
    // Phase 4: Samplers and Texture Data
    // ==========================================================================

    // _device_createSampler(descJson) -> sampler ID
    registerFunc(jsContext, "_device_createSampler",
        [window, &registry](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (!window) return c.number(-1);

            auto descJson = getArgStr(args, 0, "{}");
            WGPUDevice device = window->device();
            if (!device) return c.number(-1);

            auto desc = choc::json::parse(descJson);

            WGPUSamplerDescriptor samplerDesc{};
            samplerDesc.addressModeU = stringToAddressMode(desc["addressModeU"].toString());
            samplerDesc.addressModeV = stringToAddressMode(desc["addressModeV"].toString());
            samplerDesc.addressModeW = stringToAddressMode(desc["addressModeW"].toString());
            samplerDesc.magFilter = stringToFilterMode(desc["magFilter"].toString());
            samplerDesc.minFilter = stringToFilterMode(desc["minFilter"].toString());
            samplerDesc.mipmapFilter = stringToMipmapFilterMode(desc["mipmapFilter"].toString());
            samplerDesc.lodMinClamp = static_cast<float>(desc["lodMinClamp"].getWithDefault<double>(0.0));
            samplerDesc.lodMaxClamp = static_cast<float>(desc["lodMaxClamp"].getWithDefault<double>(32.0));
            samplerDesc.maxAnisotropy = static_cast<uint16_t>(desc["maxAnisotropy"].getWithDefault<int64_t>(1));

            WGPUSampler sampler = wgpuDeviceCreateSampler(device, &samplerDesc);
            if (!sampler) {
                log::error("Failed to create sampler");
                return c.number(-1);
            }

            int id = registry.nextId++;
            registry.samplers[id] = sampler;
            return c.number(id);
        });

    // _sampler_destroy(samplerId)
    registerFunc(jsContext, "_sampler_destroy",
        [&registry](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            int samplerId = getArg<int>(args, 0, -1);
            auto it = registry.samplers.find(samplerId);
            if (it != registry.samplers.end()) {
                if (it->second) wgpuSamplerRelease(it->second);
                registry.samplers.erase(it);
            }
            return c.undefined();
        });

    // _queue_writeTexture(textureId, data, bytesPerRow, width, height, mipLevel, originX, originY, arrayLayer, depthOrArrayLayers)
    // Parameters:
    //   textureId: ID of destination texture
    //   data: array of bytes to write
    //   bytesPerRow: bytes per row in the source data
    //   width, height: size of the region to write
    //   mipLevel: destination mip level (default 0)
    //   originX, originY: destination offset in texture (default 0, 0)
    //   arrayLayer: destination array layer / cube face / depth slice (default 0)
    //   depthOrArrayLayers: number of array layers to write (default 1)
    registerFunc(jsContext, "_queue_writeTexture",
        [window, &registry](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (!window) return c.undefined();

            int textureId = getArg<int>(args, 0, -1);

            auto texIt = registry.textures.find(textureId);
            if (texIt == registry.textures.end()) {
                log::error("writeTexture: texture not found");
                return c.undefined();
            }

            // Get the data array
            if (args.size() < 2 || !args[1].isArray()) {
                log::error("writeTexture: data must be an array");
                return c.undefined();
            }

            // Convert array to bytes
            std::vector<uint8_t> data;
            auto dataArg = args[1];
            uint32_t arraySize = dataArg.length();
            data.reserve(arraySize);
            for (uint32_t i = 0; i < arraySize; ++i) {
                auto val = dataArg.getProperty(i);
                data.push_back(static_cast<uint8_t>(val.toNumber()));
            }

            int bytesPerRow = getArg<int>(args, 2, 0);
            int width = getArg<int>(args, 3, 0);
            int height = getArg<int>(args, 4, 0);
            int mipLevel = getArg<int>(args, 5, 0);
            int originX = getArg<int>(args, 6, 0);
            int originY = getArg<int>(args, 7, 0);
            int arrayLayer = getArg<int>(args, 8, 0);  // z coordinate = array layer / cube face
            int depthOrArrayLayers = getArg<int>(args, 9, 1);

            WGPUQueue queue = window->queue();
            if (!queue || data.empty()) {
                return c.undefined();
            }

            WGPUTexelCopyTextureInfo destination{};
            destination.texture = texIt->second;
            destination.mipLevel = static_cast<uint32_t>(mipLevel);
            destination.origin = {
                static_cast<uint32_t>(originX),
                static_cast<uint32_t>(originY),
                static_cast<uint32_t>(arrayLayer)
            };
            destination.aspect = WGPUTextureAspect_All;

            WGPUTexelCopyBufferLayout dataLayout{};
            dataLayout.offset = 0;
            dataLayout.bytesPerRow = static_cast<uint32_t>(bytesPerRow);
            dataLayout.rowsPerImage = static_cast<uint32_t>(height);

            WGPUExtent3D writeSize{};
            writeSize.width = static_cast<uint32_t>(width);
            writeSize.height = static_cast<uint32_t>(height);
            writeSize.depthOrArrayLayers = static_cast<uint32_t>(depthOrArrayLayers);

            wgpuQueueWriteTexture(queue, &destination, data.data(), data.size(), &dataLayout, &writeSize);

            return c.undefined();
        });

    // ==========================================================================
    // Phase 5: Image Loading
    // ==========================================================================

    // _loadImageData(path) -> { width, height, data: [bytes] }
    registerFunc(jsContext, "_loadImageData",
        [resources](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto path = getArgStr(args, 0, "");
            if (path.empty()) {
                log::warn("loadImageData: empty path");
                return c.undefined();
            }

            // Get ResourceManager (may be null during early initialization)
            ResourceManager* rm = resources ? *resources : nullptr;
            if (!rm) {
                log::warn("loadImageData: no ResourceManager available");
                return c.undefined();
            }

            // Load image via ResourceManager
            auto image = rm->loadImage(path);
            if (!image) {
                log::warn("loadImageData: failed to load '{}'", path);
                return c.undefined();
            }

            int width = image->width();
            int height = image->height();

            // Convert to raster image and extract RGBA pixels
            auto rasterImage = image->makeRasterImage();
            if (!rasterImage) {
                log::warn("loadImageData: failed to convert to raster image");
                return c.undefined();
            }

            SkPixmap pixmap;
            if (!rasterImage->peekPixels(&pixmap)) {
                log::warn("loadImageData: failed to peek pixels");
                return c.undefined();
            }

            // Read pixels as RGBA8 unpremultiplied
            std::vector<uint8_t> pixels(width * height * 4);
            SkImageInfo dstInfo = SkImageInfo::Make(
                width, height, kRGBA_8888_SkColorType, kUnpremul_SkAlphaType);
            if (!pixmap.readPixels(dstInfo, pixels.data(), width * 4, 0, 0)) {
                log::warn("loadImageData: failed to read pixels");
                return c.undefined();
            }

            // Build result object
            auto result = c.object();
            result.setProperty("width", c.number(width));
            result.setProperty("height", c.number(height));

            // Convert pixels to array (same pattern as writeBuffer)
            auto dataArray = c.array();
            uint32_t idx = 0;
            for (uint8_t byte : pixels) {
                dataArray.setProperty(idx++, c.number(byte));
            }
            result.setProperty("data", dataArray);

            return result;
        });

    // ==========================================================================
    // Phase 7: Buffer Mapping (read back compute results)
    // ==========================================================================

    // _buffer_mapAsync(bufferId, mode, offset, size) -> bool (success)
    registerFunc(jsContext, "_buffer_mapAsync",
        [window, &registry](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (!window) return c.boolean(false);

            int bufferId = getArg<int>(args, 0, -1);
            int mode = getArg<int>(args, 1, 0);
            int64_t offset = getArg<int64_t>(args,2, 0);
            int64_t size = getArg<int64_t>(args,3, 0);

            auto bufIt = registry.buffers.find(bufferId);
            if (bufIt == registry.buffers.end()) {
                log::error("mapAsync: buffer not found");
                return c.boolean(false);
            }

            bool mappingSuccess = false;

            WGPUBufferMapCallbackInfo callbackInfo = {};
            callbackInfo.mode = WGPUCallbackMode_WaitAnyOnly;
            callbackInfo.callback = [](WGPUMapAsyncStatus status, WGPUStringView message, void* userdata1, void* userdata2) {
                (void)message;
                (void)userdata2;
                auto* success = static_cast<bool*>(userdata1);
                *success = (status == WGPUMapAsyncStatus_Success);
            };
            callbackInfo.userdata1 = &mappingSuccess;
            callbackInfo.userdata2 = nullptr;

            WGPUFuture future = wgpuBufferMapAsync(
                bufIt->second,
                static_cast<WGPUMapMode>(mode),
                static_cast<size_t>(offset),
                static_cast<size_t>(size),
                callbackInfo
            );

            // Wait for mapping to complete (5 second timeout)
            WGPUFutureWaitInfo waitInfo = {};
            waitInfo.future = future;
            waitInfo.completed = false;

            WGPUWaitStatus waitStatus = wgpuInstanceWaitAny(
                window->instance(),
                1, &waitInfo,
                5000000000ULL  // 5 seconds in nanoseconds
            );

            bool success = (waitStatus == WGPUWaitStatus_Success && waitInfo.completed && mappingSuccess);
            return c.boolean(success);
        });

    // _buffer_getMappedRange(bufferId, offset, size) -> array of bytes
    registerFunc(jsContext, "_buffer_getMappedRange",
        [&registry](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            int bufferId = getArg<int>(args, 0, -1);
            int64_t offset = getArg<int64_t>(args,1, 0);
            int64_t size = getArg<int64_t>(args,2, 0);

            auto bufIt = registry.buffers.find(bufferId);
            if (bufIt == registry.buffers.end()) {
                log::error("getMappedRange: buffer not found");
                return c.undefined();
            }

            const void* data = wgpuBufferGetConstMappedRange(
                bufIt->second,
                static_cast<size_t>(offset),
                static_cast<size_t>(size)
            );

            if (!data) {
                log::error("getMappedRange: failed to get mapped range");
                return c.undefined();
            }

            // Convert to array of bytes
            auto arr = c.array();
            const uint8_t* bytes = static_cast<const uint8_t*>(data);
            for (int64_t i = 0; i < size; i++) {
                arr.setProperty(static_cast<uint32_t>(i), c.number(bytes[i]));
            }
            return arr;
        });

    // _buffer_unmap(bufferId)
    registerFunc(jsContext, "_buffer_unmap",
        [&registry](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            int bufferId = getArg<int>(args, 0, -1);

            auto bufIt = registry.buffers.find(bufferId);
            if (bufIt != registry.buffers.end()) {
                wgpuBufferUnmap(bufIt->second);
            }
            return c.undefined();
        });

    // _encoder_copyBufferToBuffer(encoderId, srcBufferId, srcOffset, dstBufferId, dstOffset, size)
    registerFunc(jsContext, "_encoder_copyBufferToBuffer",
        [&registry](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            int encoderId = getArg<int>(args, 0, -1);
            int srcBufferId = getArg<int>(args, 1, -1);
            int64_t srcOffset = getArg<int64_t>(args,2, 0);
            int dstBufferId = getArg<int>(args, 3, -1);
            int64_t dstOffset = getArg<int64_t>(args,4, 0);
            int64_t size = getArg<int64_t>(args,5, 0);

            auto encIt = registry.commandEncoders.find(encoderId);
            auto srcIt = registry.buffers.find(srcBufferId);
            auto dstIt = registry.buffers.find(dstBufferId);

            if (encIt == registry.commandEncoders.end() ||
                srcIt == registry.buffers.end() ||
                dstIt == registry.buffers.end()) {
                log::error("copyBufferToBuffer: invalid encoder or buffer");
                return c.undefined();
            }

            wgpuCommandEncoderCopyBufferToBuffer(
                encIt->second,
                srcIt->second, static_cast<uint64_t>(srcOffset),
                dstIt->second, static_cast<uint64_t>(dstOffset),
                static_cast<uint64_t>(size)
            );

            return c.undefined();
        });

    // ==========================================================================
    // Phase 6: Compute Shaders
    // ==========================================================================

    // _device_createComputePipeline(shaderModuleId, entryPoint, layoutId) -> pipeline ID
    registerFunc(jsContext, "_device_createComputePipeline",
        [window, &registry](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (!window) return c.number(-1);

            int shaderModuleId = getArg<int>(args, 0, -1);
            auto entryPoint = getArgStr(args, 1, "main");
            int layoutId = getArg<int>(args, 2, 0);  // 0 = auto layout

            auto shaderIt = registry.shaderModules.find(shaderModuleId);
            if (shaderIt == registry.shaderModules.end()) {
                log::error("createComputePipeline: shader module not found");
                return c.number(-1);
            }

            WGPUDevice device = window->device();
            if (!device) return c.number(-1);

            WGPUComputePipelineDescriptor desc{};
            desc.compute.module = shaderIt->second;
            desc.compute.entryPoint = {entryPoint.c_str(), entryPoint.size()};

            if (layoutId > 0) {
                auto layoutIt = registry.pipelineLayouts.find(layoutId);
                if (layoutIt != registry.pipelineLayouts.end()) {
                    desc.layout = layoutIt->second;
                }
            }

            WGPUComputePipeline pipeline = wgpuDeviceCreateComputePipeline(device, &desc);
            if (!pipeline) {
                log::error("Failed to create compute pipeline");
                return c.number(-1);
            }

            int id = registry.nextId++;
            registry.computePipelines[id] = pipeline;
            return c.number(id);
        });

    // _computePipeline_getBindGroupLayout(pipelineId, groupIndex) -> bind group layout ID
    registerFunc(jsContext, "_computePipeline_getBindGroupLayout",
        [&registry](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            int pipelineId = getArg<int>(args, 0, -1);
            int groupIndex = getArg<int>(args, 1, 0);

            auto it = registry.computePipelines.find(pipelineId);
            if (it == registry.computePipelines.end()) {
                log::error("getBindGroupLayout: compute pipeline not found");
                return c.number(-1);
            }

            WGPUBindGroupLayout layout = wgpuComputePipelineGetBindGroupLayout(it->second, groupIndex);
            if (!layout) {
                log::error("getBindGroupLayout: failed to get layout for group {}", groupIndex);
                return c.number(-1);
            }

            int id = registry.nextId++;
            registry.bindGroupLayouts[id] = layout;
            return c.number(id);
        });

    // _encoder_beginComputePass(encoderId) -> compute pass ID
    registerFunc(jsContext, "_encoder_beginComputePass",
        [&registry](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            int encoderId = getArg<int>(args, 0, -1);

            auto encIt = registry.commandEncoders.find(encoderId);
            if (encIt == registry.commandEncoders.end()) {
                log::error("beginComputePass: encoder not found");
                return c.number(-1);
            }

            WGPUComputePassDescriptor desc{};
            WGPUComputePassEncoder pass = wgpuCommandEncoderBeginComputePass(encIt->second, &desc);
            if (!pass) return c.number(-1);

            int id = registry.nextId++;
            registry.computePassEncoders[id] = pass;
            return c.number(id);
        });

    // _computePass_setPipeline(passId, pipelineId)
    registerFunc(jsContext, "_computePass_setPipeline",
        [&registry](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            int passId = getArg<int>(args, 0, -1);
            int pipelineId = getArg<int>(args, 1, -1);

            auto passIt = registry.computePassEncoders.find(passId);
            auto pipeIt = registry.computePipelines.find(pipelineId);

            if (passIt == registry.computePassEncoders.end() ||
                pipeIt == registry.computePipelines.end()) {
                return c.undefined();
            }

            wgpuComputePassEncoderSetPipeline(passIt->second, pipeIt->second);
            return c.undefined();
        });

    // _computePass_setBindGroup(passId, index, bindGroupId)
    registerFunc(jsContext, "_computePass_setBindGroup",
        [&registry](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            int passId = getArg<int>(args, 0, -1);
            int index = getArg<int>(args, 1, 0);
            int bindGroupId = getArg<int>(args, 2, -1);

            auto passIt = registry.computePassEncoders.find(passId);
            auto bgIt = registry.bindGroups.find(bindGroupId);

            if (passIt == registry.computePassEncoders.end() ||
                bgIt == registry.bindGroups.end()) {
                return c.undefined();
            }

            wgpuComputePassEncoderSetBindGroup(passIt->second, index, bgIt->second, 0, nullptr);
            return c.undefined();
        });

    // _computePass_dispatchWorkgroups(passId, x, y, z)
    registerFunc(jsContext, "_computePass_dispatchWorkgroups",
        [&registry](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            int passId = getArg<int>(args, 0, -1);
            int x = getArg<int>(args, 1, 1);
            int y = getArg<int>(args, 2, 1);
            int z = getArg<int>(args, 3, 1);

            auto passIt = registry.computePassEncoders.find(passId);
            if (passIt == registry.computePassEncoders.end()) {
                return c.undefined();
            }

            wgpuComputePassEncoderDispatchWorkgroups(passIt->second, x, y, z);
            return c.undefined();
        });

    // _computePass_end(passId)
    registerFunc(jsContext, "_computePass_end",
        [&registry](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            int passId = getArg<int>(args, 0, -1);

            auto passIt = registry.computePassEncoders.find(passId);
            if (passIt == registry.computePassEncoders.end()) {
                return c.undefined();
            }

            wgpuComputePassEncoderEnd(passIt->second);
            wgpuComputePassEncoderRelease(passIt->second);
            registry.computePassEncoders.erase(passIt);
            return c.undefined();
        });
}

void injectWebGPUPreamble(jsengine::Context& jsContext)
{
    const char* preamble = R"JS(
// ==========================================================================
// WebGPU Constants
// ==========================================================================
const GPUBufferUsage = {
    MAP_READ: 0x0001,
    MAP_WRITE: 0x0002,
    COPY_SRC: 0x0004,
    COPY_DST: 0x0008,
    INDEX: 0x0010,
    VERTEX: 0x0020,
    UNIFORM: 0x0040,
    STORAGE: 0x0080,
    INDIRECT: 0x0100,
    QUERY_RESOLVE: 0x0200
};

const GPUTextureUsage = {
    COPY_SRC: 0x01,
    COPY_DST: 0x02,
    TEXTURE_BINDING: 0x04,
    STORAGE_BINDING: 0x08,
    RENDER_ATTACHMENT: 0x10
};

const GPUShaderStage = {
    VERTEX: 0x1,
    FRAGMENT: 0x2,
    COMPUTE: 0x4
};

const GPUMapMode = {
    READ: 0x0001,
    WRITE: 0x0002
};

const GPUColorWrite = {
    RED: 0x1,
    GREEN: 0x2,
    BLUE: 0x4,
    ALPHA: 0x8,
    ALL: 0xF
};

// ==========================================================================
// WebGPU Wrapper Classes
// ==========================================================================

class GPUTextureView {
    constructor(id) {
        this._id = id;
    }
}

class GPUTexture {
    constructor(id, width, height, format, isSurface = false) {
        this._id = id;
        this.width = width;
        this.height = height;
        this.format = format;
        this._isSurface = isSurface;
        // Extended properties for texture arrays/cubes
        this.depthOrArrayLayers = 1;
        this.mipLevelCount = 1;
        this.dimension = '2d';
    }
    createView(descriptor = {}) {
        if (this._isSurface) {
            // Surface texture uses special view creation
            const viewId = _texture_createView(this._id);
            return new GPUTextureView(viewId);
        } else {
            // User-created texture with full descriptor support
            // Parameters: format, dimension, baseMipLevel, mipLevelCount, baseArrayLayer, arrayLayerCount, aspect
            const format = descriptor.format || this.format;
            const dimension = descriptor.dimension || '2d';
            const baseMipLevel = descriptor.baseMipLevel || 0;
            const mipLevelCount = descriptor.mipLevelCount !== undefined ? descriptor.mipLevelCount : 1;
            const baseArrayLayer = descriptor.baseArrayLayer || 0;
            const arrayLayerCount = descriptor.arrayLayerCount !== undefined ? descriptor.arrayLayerCount : 1;
            const aspect = descriptor.aspect || 'all';

            const viewId = _texture_createViewForTexture(
                this._id, format, dimension, baseMipLevel, mipLevelCount,
                baseArrayLayer, arrayLayerCount, aspect
            );
            return new GPUTextureView(viewId);
        }
    }
    destroy() {
        if (!this._isSurface) {
            _texture_destroy(this._id);
        }
    }
}

class GPUBuffer {
    constructor(id, size) {
        this._id = id;
        this.size = size;
        this._mappedRanges = [];
    }
    destroy() {
        _buffer_destroy(this._id);
    }
    async mapAsync(mode, offset = 0, size) {
        const actualSize = size !== undefined ? size : this.size - offset;
        const success = _buffer_mapAsync(this._id, mode, offset, actualSize);
        if (!success) {
            throw new Error('Failed to map buffer');
        }
        this._mapOffset = offset;
        this._mapSize = actualSize;
    }
    getMappedRange(offset = 0, size) {
        const actualOffset = this._mapOffset + offset;
        const actualSize = size !== undefined ? size : this._mapSize - offset;
        const bytes = _buffer_getMappedRange(this._id, actualOffset, actualSize);
        if (!bytes) {
            throw new Error('Failed to get mapped range');
        }
        // Convert to ArrayBuffer
        const arrayBuffer = new ArrayBuffer(actualSize);
        const view = new Uint8Array(arrayBuffer);
        for (let i = 0; i < actualSize; i++) {
            view[i] = bytes[i];
        }
        this._mappedRanges.push(arrayBuffer);
        return arrayBuffer;
    }
    unmap() {
        _buffer_unmap(this._id);
        this._mappedRanges = [];
        this._mapOffset = undefined;
        this._mapSize = undefined;
    }
}

class GPUBindGroupLayout {
    constructor(id) {
        this._id = id;
    }
}

class GPUBindGroup {
    constructor(id) {
        this._id = id;
    }
}

class GPUSampler {
    constructor(id) {
        this._id = id;
    }
    destroy() {
        _sampler_destroy(this._id);
    }
}

class GPUComputePipeline {
    constructor(id) {
        this._id = id;
    }
    getBindGroupLayout(index) {
        const layoutId = _computePipeline_getBindGroupLayout(this._id, index);
        return new GPUBindGroupLayout(layoutId);
    }
}

class GPUComputePassEncoder {
    constructor(id) {
        this._id = id;
    }
    setPipeline(pipeline) {
        _computePass_setPipeline(this._id, pipeline._id);
    }
    setBindGroup(index, bindGroup, dynamicOffsets) {
        _computePass_setBindGroup(this._id, index, bindGroup._id);
    }
    dispatchWorkgroups(x, y = 1, z = 1) {
        _computePass_dispatchWorkgroups(this._id, x, y, z);
    }
    end() {
        _computePass_end(this._id);
    }
}

class GPUPipelineLayout {
    constructor(id) {
        this._id = id;
    }
}

class GPURenderPassEncoder {
    constructor(id) {
        this._id = id;
    }
    setPipeline(pipeline) {
        _pass_setPipeline(this._id, pipeline._id);
    }
    setVertexBuffer(slot, buffer, offset = 0, size) {
        _pass_setVertexBuffer(this._id, slot, buffer._id, offset, size || buffer.size);
    }
    setIndexBuffer(buffer, format, offset = 0, size) {
        _pass_setIndexBuffer(this._id, buffer._id, format, offset, size || buffer.size);
    }
    setBindGroup(index, bindGroup, dynamicOffsets) {
        _pass_setBindGroup(this._id, index, bindGroup._id);
    }
    draw(vertexCount, instanceCount = 1, firstVertex = 0, firstInstance = 0) {
        _pass_draw(this._id, vertexCount, instanceCount, firstVertex, firstInstance);
    }
    drawIndexed(indexCount, instanceCount = 1, firstIndex = 0, baseVertex = 0, firstInstance = 0) {
        _pass_drawIndexed(this._id, indexCount, instanceCount, firstIndex, baseVertex, firstInstance);
    }
    setStencilReference(reference) {
        _pass_setStencilReference(this._id, reference);
    }
    setScissorRect(x, y, width, height) {
        _pass_setScissorRect(this._id, x, y, width, height);
    }
    setViewport(x, y, width, height, minDepth = 0, maxDepth = 1) {
        _pass_setViewport(this._id, x, y, width, height, minDepth, maxDepth);
    }
    end() {
        _pass_end(this._id);
    }
}

class GPUCommandBuffer {
    constructor(id) {
        this._id = id;
    }
}

class GPUCommandEncoder {
    constructor(id) {
        this._id = id;
    }
    beginRenderPass(descriptor) {
        // Check for multiple render targets
        if (descriptor.colorAttachments.length > 1) {
            const attachments = descriptor.colorAttachments.map(att => {
                const cv = att.clearValue || { r: 0, g: 0, b: 0, a: 1 };
                return {
                    viewId: att.view._id,
                    clearR: cv.r, clearG: cv.g, clearB: cv.b, clearA: cv.a,
                    loadOp: att.loadOp || 'clear',
                    storeOp: att.storeOp || 'store'
                };
            });
            const passId = _encoder_beginRenderPassMRT(this._id, JSON.stringify(attachments));
            return new GPURenderPassEncoder(passId);
        }

        const colorAtt = descriptor.colorAttachments[0];
        const view = colorAtt.view;
        const clearValue = colorAtt.clearValue || { r: 0, g: 0, b: 0, a: 1 };
        const loadOp = colorAtt.loadOp || 'clear';
        const storeOp = colorAtt.storeOp || 'store';

        // Check for MSAA resolve target
        const resolveTarget = colorAtt.resolveTarget;
        if (resolveTarget) {
            const passId = _encoder_beginRenderPassWithMSAA(
                this._id,
                view._id,
                resolveTarget._id,
                clearValue.r, clearValue.g, clearValue.b, clearValue.a,
                loadOp, storeOp
            );
            return new GPURenderPassEncoder(passId);
        }

        // Check for depth/stencil attachment
        const depthAtt = descriptor.depthStencilAttachment;
        if (depthAtt) {
            const depthClearValue = depthAtt.depthClearValue !== undefined ? depthAtt.depthClearValue : 1.0;
            const depthLoadOp = depthAtt.depthLoadOp || 'clear';
            const depthStoreOp = depthAtt.depthStoreOp || 'store';
            const stencilLoadOp = depthAtt.stencilLoadOp || 'undefined';
            const stencilStoreOp = depthAtt.stencilStoreOp || 'undefined';
            const stencilClearValue = depthAtt.stencilClearValue !== undefined ? depthAtt.stencilClearValue : 0;
            const passId = _encoder_beginRenderPassWithDepth(
                this._id,
                view._id,
                clearValue.r, clearValue.g, clearValue.b, clearValue.a,
                loadOp, storeOp,
                depthAtt.view._id,
                depthClearValue,
                depthLoadOp, depthStoreOp,
                stencilLoadOp, stencilStoreOp,
                stencilClearValue
            );
            return new GPURenderPassEncoder(passId);
        }

        const passId = _encoder_beginRenderPass(
            this._id,
            view._id,
            clearValue.r, clearValue.g, clearValue.b, clearValue.a,
            loadOp, storeOp
        );
        return new GPURenderPassEncoder(passId);
    }
    beginComputePass(descriptor) {
        const passId = _encoder_beginComputePass(this._id);
        return new GPUComputePassEncoder(passId);
    }
    copyBufferToBuffer(source, sourceOffset, destination, destinationOffset, size) {
        _encoder_copyBufferToBuffer(
            this._id,
            source._id, sourceOffset,
            destination._id, destinationOffset,
            size
        );
    }
    finish() {
        const cmdBufId = _encoder_finish(this._id);
        return new GPUCommandBuffer(cmdBufId);
    }
}

class GPURenderPipeline {
    constructor(id) {
        this._id = id;
    }
    getBindGroupLayout(index) {
        const layoutId = _renderPipeline_getBindGroupLayout(this._id, index);
        return new GPUBindGroupLayout(layoutId);
    }
}

class GPUShaderModule {
    constructor(id) {
        this._id = id;
    }
}

class GPUQueue {
    submit(commandBuffers) {
        const ids = commandBuffers.map(buf => buf._id);
        _queue_submit(...ids);
    }
    writeBuffer(buffer, bufferOffset, data, dataOffset = 0, size) {
        // Convert TypedArray to byte array for native function
        let bytes;
        if (data instanceof ArrayBuffer) {
            bytes = Array.from(new Uint8Array(data));
        } else if (ArrayBuffer.isView(data)) {
            // TypedArray (Float32Array, Uint8Array, etc.)
            const byteArray = new Uint8Array(data.buffer, data.byteOffset, data.byteLength);
            bytes = Array.from(byteArray);
        } else if (Array.isArray(data)) {
            bytes = data;
        } else {
            console.warn('writeBuffer: unsupported data type');
            return;
        }

        // Apply dataOffset and size
        if (dataOffset > 0 || size !== undefined) {
            const actualSize = size !== undefined ? size : bytes.length - dataOffset;
            bytes = bytes.slice(dataOffset, dataOffset + actualSize);
        }

        _queue_writeBuffer(buffer._id, bufferOffset, bytes);
    }
    writeTexture(destination, data, dataLayout, size) {
        // Convert TypedArray to byte array for native function
        let bytes;
        if (data instanceof ArrayBuffer) {
            bytes = Array.from(new Uint8Array(data));
        } else if (ArrayBuffer.isView(data)) {
            const byteArray = new Uint8Array(data.buffer, data.byteOffset, data.byteLength);
            bytes = Array.from(byteArray);
        } else if (Array.isArray(data)) {
            bytes = data;
        } else {
            console.warn('writeTexture: unsupported data type');
            return;
        }

        const width = size.width || size[0];
        const height = size.height || size[1];
        const depthOrArrayLayers = size.depthOrArrayLayers || size[2] || 1;
        const bytesPerRow = dataLayout.bytesPerRow;
        const mipLevel = destination.mipLevel || 0;
        // Support origin for array layer / cube face / depth slice selection
        const origin = destination.origin || {};
        const originX = origin.x || origin[0] || 0;
        const originY = origin.y || origin[1] || 0;
        const arrayLayer = origin.z || origin[2] || 0;  // z = array layer for 2d-array/cube textures

        _queue_writeTexture(
            destination.texture._id, bytes, bytesPerRow, width, height, mipLevel,
            originX, originY, arrayLayer, depthOrArrayLayers
        );
    }
}

class GPUDevice {
    constructor() {
        this.queue = new GPUQueue();
    }
    createShaderModule(descriptor) {
        const id = _device_createShaderModule(descriptor.code);
        return new GPUShaderModule(id);
    }
    createRenderPipeline(descriptor) {
        const vertex = descriptor.vertex;
        const fragment = descriptor.fragment;
        const format = fragment?.targets?.[0]?.format || 'bgra8unorm';

        // Check if vertex buffers, depth stencil, cull mode, explicit layout, blend, multisample, or MRT are specified - use extended function
        const hasVertexBuffers = vertex.buffers && vertex.buffers.length > 0;
        const hasDepthStencil = descriptor.depthStencil;
        const hasCullMode = descriptor.primitive?.cullMode;
        const hasLayout = descriptor.layout && descriptor.layout._id;
        const hasBlend = fragment?.targets?.[0]?.blend;
        const hasMultisample = descriptor.multisample;
        const hasMRT = fragment?.targets?.length > 1;

        if (hasVertexBuffers || hasDepthStencil || hasCullMode || hasLayout || hasBlend || hasMultisample || hasMRT) {
            const pipelineConfig = {
                vertexModuleId: vertex.module._id,
                vertexEntry: vertex.entryPoint || 'main',
                vertexBuffers: vertex.buffers || [],
                fragmentModuleId: fragment.module._id,
                fragmentEntry: fragment.entryPoint || 'main',
                format: format,
                topology: descriptor.primitive?.topology || 'triangle-list',
                layoutId: descriptor.layout?._id,
                cullMode: descriptor.primitive?.cullMode || 'none'
            };

            if (hasDepthStencil) {
                const ds = descriptor.depthStencil;
                pipelineConfig.depthStencil = {
                    format: ds.format,
                    depthWriteEnabled: ds.depthWriteEnabled !== false,
                    depthCompare: ds.depthCompare || 'less',
                    // Depth bias
                    depthBias: ds.depthBias,
                    depthBiasSlopeScale: ds.depthBiasSlopeScale,
                    depthBiasClamp: ds.depthBiasClamp,
                    // Stencil masks
                    stencilReadMask: ds.stencilReadMask,
                    stencilWriteMask: ds.stencilWriteMask,
                    // Stencil front/back face state
                    stencilFront: ds.stencilFront,
                    stencilBack: ds.stencilBack
                };
            }

            if (hasBlend) {
                pipelineConfig.blend = fragment.targets[0].blend;
            }

            if (hasMultisample) {
                pipelineConfig.multisample = descriptor.multisample;
            }

            // Multiple render targets
            if (hasMRT) {
                pipelineConfig.targets = fragment.targets;
            }

            const id = _device_createRenderPipelineWithBuffers(JSON.stringify(pipelineConfig));
            return new GPURenderPipeline(id);
        }

        // Simple pipeline without vertex buffers
        const id = _device_createRenderPipeline(
            vertex.module._id,
            vertex.entryPoint || 'main',
            fragment.module._id,
            fragment.entryPoint || 'main',
            format
        );
        return new GPURenderPipeline(id);
    }
    createComputePipeline(descriptor) {
        const compute = descriptor.compute;
        const layoutId = descriptor.layout?._id || 0;
        const id = _device_createComputePipeline(
            compute.module._id,
            compute.entryPoint || 'main',
            layoutId
        );
        return new GPUComputePipeline(id);
    }
    createTexture(descriptor) {
        const sampleCount = descriptor.sampleCount || 1;
        const width = descriptor.size.width || descriptor.size[0];
        const height = descriptor.size.height || descriptor.size[1];
        // Support depthOrArrayLayers from size (WebGPU spec: size can be [w,h,d] or {width,height,depthOrArrayLayers})
        const depthOrArrayLayers = descriptor.size.depthOrArrayLayers || descriptor.size[2] || 1;
        const mipLevelCount = descriptor.mipLevelCount || 1;
        const dimension = descriptor.dimension || '2d';

        const id = _device_createTexture(
            width,
            height,
            descriptor.format,
            descriptor.usage,
            sampleCount,
            depthOrArrayLayers,
            mipLevelCount,
            dimension
        );
        const tex = new GPUTexture(id, width, height, descriptor.format, false);
        tex.sampleCount = sampleCount;
        tex.depthOrArrayLayers = depthOrArrayLayers;
        tex.mipLevelCount = mipLevelCount;
        tex.dimension = dimension;
        return tex;
    }
    createCommandEncoder(descriptor) {
        const id = _device_createCommandEncoder();
        return new GPUCommandEncoder(id);
    }
    createBuffer(descriptor) {
        const id = _device_createBuffer(
            descriptor.size,
            descriptor.usage,
            descriptor.mappedAtCreation || false
        );
        return new GPUBuffer(id, descriptor.size);
    }
    createBindGroupLayout(descriptor) {
        const entries = descriptor.entries.map(e => {
            const entry = {
                binding: e.binding,
                visibility: e.visibility
            };
            if (e.buffer) entry.buffer = e.buffer;
            if (e.texture) entry.texture = e.texture;
            if (e.sampler) entry.sampler = e.sampler;
            if (e.storageTexture) entry.storageTexture = e.storageTexture;
            return entry;
        });
        const id = _device_createBindGroupLayout(JSON.stringify(entries));
        return new GPUBindGroupLayout(id);
    }
    createSampler(descriptor = {}) {
        const desc = {
            addressModeU: descriptor.addressModeU || 'clamp-to-edge',
            addressModeV: descriptor.addressModeV || 'clamp-to-edge',
            addressModeW: descriptor.addressModeW || 'clamp-to-edge',
            magFilter: descriptor.magFilter || 'nearest',
            minFilter: descriptor.minFilter || 'nearest',
            mipmapFilter: descriptor.mipmapFilter || 'nearest',
            lodMinClamp: descriptor.lodMinClamp || 0,
            lodMaxClamp: descriptor.lodMaxClamp || 32,
            maxAnisotropy: descriptor.maxAnisotropy || 1
        };
        const id = _device_createSampler(JSON.stringify(desc));
        return new GPUSampler(id);
    }
    createPipelineLayout(descriptor) {
        const layoutIds = descriptor.bindGroupLayouts.map(l => l._id);
        const id = _device_createPipelineLayout(JSON.stringify(layoutIds));
        return new GPUPipelineLayout(id);
    }
    createBindGroup(descriptor) {
        const entries = descriptor.entries.map(e => {
            const entry = { binding: e.binding };
            const res = e.resource;

            // Buffer resource: { buffer, offset?, size? }
            if (res.buffer) {
                entry.bufferId = res.buffer._id;
                entry.offset = res.offset || 0;
                entry.size = res.size || res.buffer.size;
            }
            // Texture view resource
            else if (res instanceof GPUTextureView) {
                entry.textureViewId = res._id;
            }
            // Sampler resource
            else if (res instanceof GPUSampler) {
                entry.samplerId = res._id;
            }

            return entry;
        });
        const id = _device_createBindGroup(descriptor.layout._id, JSON.stringify(entries));
        return new GPUBindGroup(id);
    }
    // Phase 5: Create texture directly from image file
    createTextureFromImage(path, options = {}) {
        const imageData = loadImageData(path);
        if (!imageData) return null;

        const texture = this.createTexture({
            size: { width: imageData.width, height: imageData.height },
            format: options.format || 'rgba8unorm',
            usage: GPUTextureUsage.TEXTURE_BINDING | GPUTextureUsage.COPY_DST,
        });

        this.queue.writeTexture(
            { texture },
            imageData.data,
            { bytesPerRow: imageData.width * 4 },
            { width: imageData.width, height: imageData.height }
        );

        return texture;
    }
}

// ==========================================================================
// Phase 5: Image Loading Helpers
// ==========================================================================

// Load image and return pixel data for WebGPU textures
function loadImageData(path) {
    const result = _loadImageData(path);
    if (!result) {
        console.warn('loadImageData: failed to load ' + path);
        return null;
    }
    return {
        width: result.width,
        height: result.height,
        data: new Uint8Array(result.data)
    };
}

class GPUAdapter {
    constructor() {}
    requestDevice(descriptor) {
        _gpu_requestDevice();
        return Promise.resolve(new GPUDevice());
    }
}

class GPUCanvasContext {
    constructor() {
        this._configured = false;
        this._format = 'bgra8unorm';
    }
    configure(config) {
        this._format = config.format || 'bgra8unorm';
        _gpuContext_configure(this._format);
        this._configured = true;
    }
    getCurrentTexture() {
        const textureId = _gpuContext_getCurrentTexture();
        return new GPUTexture(textureId, _gpu_getCanvasWidth(), _gpu_getCanvasHeight(), this._format, true);
    }
    getPreferredFormat() {
        return _gpu_getSurfaceFormat();
    }
}

// ==========================================================================
// Offscreen3DTexture - Render WebGPU 3D content and draw to Canvas 2D
// ==========================================================================
class Offscreen3DTexture {
    constructor(native) {
        this._native = native;
    }

    // Dimensions
    get width() { return this._native ? _offscreen3d_getWidth(this._native) : 0; }
    get height() { return this._native ? _offscreen3d_getHeight(this._native) : 0; }
    get sampleCount() { return this._native ? _offscreen3d_getSampleCount(this._native) : 1; }

    // Get color texture view for WebGPU rendering
    getColorView() {
        if (!this._native) return null;
        const viewId = _offscreen3d_getColorViewId(this._native);
        if (viewId < 0) return null;
        return new GPUTextureView(viewId);
    }

    // Begin a render pass targeting this offscreen texture
    // Returns a GPURenderPassEncoder
    beginRenderPass(encoder, options = {}) {
        if (!this._native) return null;
        const clearColor = options.clearColor || [0, 0, 0, 1];
        const loadOp = options.loadOp || 'clear';
        const storeOp = options.storeOp || 'store';

        const passId = _offscreen3d_beginRenderPass(
            this._native,
            encoder._id,
            clearColor[0], clearColor[1], clearColor[2], clearColor[3],
            loadOp, storeOp
        );

        if (passId < 0) return null;
        return new GPURenderPassEncoder(passId);
    }

    // Resize the texture
    resize(width, height) {
        if (!this._native) return false;
        return _offscreen3d_resize(this._native, width, height);
    }

    // Update internal SkImage for drawing to canvas
    // Must be called after WebGPU rendering and before drawImage
    updateImage() {
        if (!this._native) return false;
        return _offscreen3d_updateImage(this._native);
    }

    // Draw to canvas (must call updateImage() first after rendering)
    // Supports same signatures as ctx.drawImage():
    //   draw(ctx, dx, dy)
    //   draw(ctx, dx, dy, dWidth, dHeight)
    //   draw(ctx, sx, sy, sWidth, sHeight, dx, dy, dWidth, dHeight)
    draw(ctx, ...args) {
        if (!this._native) return;
        _offscreen3d_drawImage(this._native, ...args);
    }

    // Cleanup
    destroy() {
        if (!this._native) return;
        _offscreen3d_destroy(this._native);
        this._native = null;
    }
}

// Factory function to create offscreen 3D textures
function createOffscreen3DTexture(width, height, options = {}) {
    const format = options.format || 'bgra8unorm';
    const sampleCount = options.sampleCount || 1;
    const depth = options.depth !== false;  // Default true

    const native = _offscreen3d_create(width, height, format, sampleCount, depth);
    if (!native) return null;
    return new Offscreen3DTexture(native);
}

// ==========================================================================
// navigator.gpu
// ==========================================================================
if (typeof navigator === 'undefined') {
    globalThis.navigator = {};
}

navigator.gpu = {
    requestAdapter(options) {
        _gpu_requestAdapter();
        return Promise.resolve(new GPUAdapter());
    },
    getPreferredCanvasFormat() {
        return _gpu_getSurfaceFormat();
    }
};

// ==========================================================================
// Extend canvas with getContext('webgpu') support
// ==========================================================================
const _originalGetContext = canvas.getContext?.bind(canvas);
const _webgpuContext = new GPUCanvasContext();

canvas.getContext = function(type) {
    if (type === 'webgpu') {
        return _webgpuContext;
    }
    // Fall back to original (2D) context
    if (_originalGetContext) {
        return _originalGetContext(type);
    }
    return null;
};
)JS";

    try {
        jsContext.eval(preamble, "webgpu-preamble");
    } catch (const std::exception& e) {
        log::error("Failed to inject WebGPU preamble: {}", e.what());
    }
}

} // namespace mgfx
