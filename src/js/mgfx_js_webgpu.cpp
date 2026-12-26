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
#include "mgfx_gaussian_splat.h"
#include "mgfx_window.h"
#include "mgfx_resources.h"
#include "mgfx_log.h"

#include "include/core/SkImage.h"
#include "include/core/SkData.h"
#include "include/core/SkPixmap.h"

#include <jsengine/jsengine.h>
#include <choc/text/choc_JSON.h>
#include <algorithm>
#include <atomic>
#include <cstring>
#include <iostream>
#include <memory>
#include <span>
#include <string>
#include <unordered_map>
#include <vector>

namespace mgfx {

// Request diagnostics lazily. The module and Dawn callback share the result,
// so the callback can safely outlive the script without holding any JS values.
struct GPUShaderModuleInfo::Compilation {
    struct Message {
        std::string text;
        WGPUCompilationMessageType type;
        uint64_t lineNum, linePos, offset, length;
    };
    std::vector<Message> messages;
    bool success = false;
    std::atomic<bool> ready{false};

    static void complete(WGPUCompilationInfoRequestStatus status, const WGPUCompilationInfo* info,
                         void* data, void*) {
        std::unique_ptr<std::shared_ptr<Compilation>> owner(static_cast<std::shared_ptr<Compilation>*>(data));
        auto& result = **owner;
        result.success = status == WGPUCompilationInfoRequestStatus_Success && info;
        if (result.success) {
            result.messages.reserve(info->messageCount);
            for (size_t i = 0; i < info->messageCount; ++i) {
                const auto& m = info->messages[i];
                Message message{{}, m.type, m.lineNum, m.linePos, m.offset, m.length};
                if (m.message.data) {
                    if (m.message.length == WGPU_STRLEN) message.text = m.message.data;
                    else message.text.assign(m.message.data, m.message.length);
                }
#ifdef WGPU_DAWN_COMPILATION_MESSAGE_UTF16_INIT
                // Native locations count UTF-8 bytes. JS indexes UTF-16 code units.
                for (auto* chain = m.nextInChain; chain; chain = chain->next) {
                    if (chain->sType != WGPUSType_DawnCompilationMessageUtf16) continue;
                    const auto* utf16 = reinterpret_cast<const WGPUDawnCompilationMessageUtf16*>(chain);
                    message.linePos = utf16->linePos;
                    message.offset = utf16->offset;
                    message.length = utf16->length;
                }
#endif
                result.messages.push_back(std::move(message));
            }
        }
        result.ready.store(true, std::memory_order_release);
    }
};

namespace {

// Dawn may complete a pop immediately, on another thread, or after the
// script has been unloaded. Never retain JS values in the callback.
struct ScopeResult {
    std::atomic<bool> ready{false};
    WGPUPopErrorScopeStatus status{};
    WGPUErrorType type{};
    std::string message;
};

struct ErrorScopes {
    WGPUDevice device = nullptr;
    size_t depth = 0;
    uint32_t nextId = 0;
    std::unordered_map<uint32_t, std::shared_ptr<ScopeResult>> pending;

    void pop(WGPUPopErrorScopeCallbackInfo callback) {
        wgpuDevicePopErrorScope(device, callback);
        if (--depth == 0) {
            wgpuDeviceRelease(device);
            device = nullptr;
        }
    }

    ~ErrorScopes() {
        // A failed script must not leave the shared device capturing errors
        // across reloads. Outstanding pops own their callback state separately.
        WGPUPopErrorScopeCallbackInfo discard{};
        discard.mode = WGPUCallbackMode_AllowSpontaneous;
        discard.callback = [](WGPUPopErrorScopeStatus, WGPUErrorType, WGPUStringView, void*, void*) {};
        while (depth) pop(discard);
    }
};

#ifdef __EMSCRIPTEN__
// Buffer maps that _buffer_mapAsync() started: 0 (pending), 1 (mapped), 2 (failed)
std::unordered_map<WGPUBuffer, std::shared_ptr<int>>& pendingBufferMaps() {
    static std::unordered_map<WGPUBuffer, std::shared_ptr<int>> maps;
    return maps;
}
#endif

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
    if (format == "r8uint") return WGPUTextureFormat_R8Uint;
    if (format == "r8sint") return WGPUTextureFormat_R8Sint;
    if (format == "r16uint") return WGPUTextureFormat_R16Uint;
    if (format == "r16sint") return WGPUTextureFormat_R16Sint;
    if (format == "r32uint") return WGPUTextureFormat_R32Uint;
    if (format == "r32sint") return WGPUTextureFormat_R32Sint;
    if (format == "r8unorm") return WGPUTextureFormat_R8Unorm;
    if (format == "r8snorm") return WGPUTextureFormat_R8Snorm;
    if (format == "r16float") return WGPUTextureFormat_R16Float;
    if (format == "r32float") return WGPUTextureFormat_R32Float;
    if (format == "rg8uint") return WGPUTextureFormat_RG8Uint;
    if (format == "rg8sint") return WGPUTextureFormat_RG8Sint;
    if (format == "rg16uint") return WGPUTextureFormat_RG16Uint;
    if (format == "rg16sint") return WGPUTextureFormat_RG16Sint;
    if (format == "rg32uint") return WGPUTextureFormat_RG32Uint;
    if (format == "rg32sint") return WGPUTextureFormat_RG32Sint;
    if (format == "rg8unorm") return WGPUTextureFormat_RG8Unorm;
    if (format == "rg8snorm") return WGPUTextureFormat_RG8Snorm;
    if (format == "rg16float") return WGPUTextureFormat_RG16Float;
    if (format == "rg32float") return WGPUTextureFormat_RG32Float;
    if (format == "rgba8uint") return WGPUTextureFormat_RGBA8Uint;
    if (format == "rgba8sint") return WGPUTextureFormat_RGBA8Sint;
    if (format == "rgba16uint") return WGPUTextureFormat_RGBA16Uint;
    if (format == "rgba16sint") return WGPUTextureFormat_RGBA16Sint;
    if (format == "rgba32uint") return WGPUTextureFormat_RGBA32Uint;
    if (format == "rgba32sint") return WGPUTextureFormat_RGBA32Sint;
    if (format == "rg11b10ufloat") return WGPUTextureFormat_RG11B10Ufloat;
    if (format == "rgba16float") return WGPUTextureFormat_RGBA16Float;
    if (format == "rgba32float") return WGPUTextureFormat_RGBA32Float;
    if (format == "depth24plus") return WGPUTextureFormat_Depth24Plus;
    if (format == "stencil8") return WGPUTextureFormat_Stencil8;
    if (format == "depth24plus-stencil8") return WGPUTextureFormat_Depth24PlusStencil8;
    if (format == "depth32float") return WGPUTextureFormat_Depth32Float;
    return WGPUTextureFormat_BGRA8Unorm;
}

// A null view lets Dawn infer the unique entry point for this stage.
WGPUStringView shaderEntry(const std::string& name)
{
    if (name.empty()) return {nullptr, WGPU_STRLEN};
    return {name.c_str(), name.size()};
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

WGPUVertexFormat vertexFormat(const std::string& name)
{
    static const std::unordered_map<std::string, WGPUVertexFormat> formats = {
        {"float32", WGPUVertexFormat_Float32},
        {"float32x2", WGPUVertexFormat_Float32x2},
        {"float32x3", WGPUVertexFormat_Float32x3},
        {"float32x4", WGPUVertexFormat_Float32x4},
        {"uint32", WGPUVertexFormat_Uint32},
        {"uint32x2", WGPUVertexFormat_Uint32x2},
        {"uint32x3", WGPUVertexFormat_Uint32x3},
        {"uint32x4", WGPUVertexFormat_Uint32x4},
        {"sint32", WGPUVertexFormat_Sint32},
        {"sint32x2", WGPUVertexFormat_Sint32x2},
        {"sint32x3", WGPUVertexFormat_Sint32x3},
        {"sint32x4", WGPUVertexFormat_Sint32x4},
        {"uint8x2", WGPUVertexFormat_Uint8x2},
        {"uint8x4", WGPUVertexFormat_Uint8x4},
        {"sint8x2", WGPUVertexFormat_Sint8x2},
        {"sint8x4", WGPUVertexFormat_Sint8x4},
        {"unorm8x2", WGPUVertexFormat_Unorm8x2},
        {"unorm8x4", WGPUVertexFormat_Unorm8x4},
        {"snorm8x2", WGPUVertexFormat_Snorm8x2},
        {"snorm8x4", WGPUVertexFormat_Snorm8x4},
        {"uint16x2", WGPUVertexFormat_Uint16x2},
        {"uint16x4", WGPUVertexFormat_Uint16x4},
        {"sint16x2", WGPUVertexFormat_Sint16x2},
        {"sint16x4", WGPUVertexFormat_Sint16x4},
        {"unorm16x2", WGPUVertexFormat_Unorm16x2},
        {"unorm16x4", WGPUVertexFormat_Unorm16x4},
        {"snorm16x2", WGPUVertexFormat_Snorm16x2},
        {"snorm16x4", WGPUVertexFormat_Snorm16x4},
        {"float16x2", WGPUVertexFormat_Float16x2},
        {"float16x4", WGPUVertexFormat_Float16x4},
    };
    auto it = formats.find(name);
    return it != formats.end() ? it->second : static_cast<WGPUVertexFormat>(0);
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

// Class IDs for WebGPU objects (registered during registerWebGPUBindings)
jsengine::ClassID gpuShaderModuleClassId = jsengine::InvalidClassID;
jsengine::ClassID gpuTextureViewClassId = jsengine::InvalidClassID;
jsengine::ClassID gpuSamplerClassId = jsengine::InvalidClassID;
jsengine::ClassID gpuBufferClassId = jsengine::InvalidClassID;
jsengine::ClassID gpuTextureClassId = jsengine::InvalidClassID;
jsengine::ClassID gpuRenderPassEncoderClassId = jsengine::InvalidClassID;
jsengine::ClassID gpuComputePassEncoderClassId = jsengine::InvalidClassID;
jsengine::ClassID gpuCommandEncoderClassId = jsengine::InvalidClassID;
jsengine::ClassID gpuCommandBufferClassId = jsengine::InvalidClassID;
jsengine::ClassID gpuRenderPipelineClassId = jsengine::InvalidClassID;
jsengine::ClassID gpuComputePipelineClassId = jsengine::InvalidClassID;
jsengine::ClassID gpuBindGroupClassId = jsengine::InvalidClassID;
jsengine::ClassID gpuBindGroupLayoutClassId = jsengine::InvalidClassID;
jsengine::ClassID gpuPipelineLayoutClassId = jsengine::InvalidClassID;

// Helper to resolve texture view from private data
// Returns the actual WGPUTextureView, using currentSurfaceTextureView if info->view is nullptr
WGPUTextureView resolveTextureView(GPUTextureViewInfo* info, WebGPURegistry& registry)
{
    if (!info) return nullptr;
    // nullptr view means surface texture view
    if (info->view) return info->view;
    return registry.currentSurfaceTextureView;
}

} // anonymous namespace

void WebGPURegistry::cleanup()
{
    releaseSurfaceTextureView(*this);
    canvasTargets.clear();
}

// A document canvas retains its pixels between frames, including when the
// application renders just once. Present it at the SDL surface resolution.
void WebGPURegistry::finishFrame(Window* window)
{
    std::erase_if(canvasTargets, [](const auto& target) { return target.expired(); });
    uint64_t totalWidth = 0;
    for (const auto& ref : canvasTargets) {
        if (auto target = ref.lock(); target && target->pipeline)
            totalWidth += target->pipeline->width();
    }
    if (window && totalWidth) {
        updateCurrentSurfaceTexture(*this, window->surface());
        if (!currentSurfaceTexture) return;
        currentSurfaceTextureView = wgpuTextureCreateView(currentSurfaceTexture, nullptr);
        if (!currentSurfaceTextureView) {
            releaseSurfaceTextureView(*this);
            return;
        }
        auto encoder = wgpuDeviceCreateCommandEncoder(window->device(), nullptr);
        WGPURenderPassColorAttachment attachment{};
        attachment.view = currentSurfaceTextureView;
        attachment.depthSlice = WGPU_DEPTH_SLICE_UNDEFINED;
        attachment.loadOp = WGPULoadOp_Clear;
        attachment.storeOp = WGPUStoreOp_Store;
        WGPURenderPassDescriptor desc{};
        desc.colorAttachmentCount = 1;
        desc.colorAttachments = &attachment;
        auto pass = wgpuCommandEncoderBeginRenderPass(encoder, &desc);
        // MGFX has a single window and no CSS layout engine. Tile document
        // canvases horizontally in proportion to their drawing buffer widths.
        const auto width = wgpuTextureGetWidth(currentSurfaceTexture);
        const auto height = wgpuTextureGetHeight(currentSurfaceTexture);
        uint64_t offset = 0;
        uint32_t left = 0;
        for (const auto& ref : canvasTargets) {
            auto target = ref.lock();
            if (!target || !target->pipeline) continue;
            offset += target->pipeline->width();
            const auto right = static_cast<uint32_t>(offset * width / totalWidth);
            if (right == left) continue;
            wgpuRenderPassEncoderSetViewport(pass, static_cast<float>(left), 0,
                static_cast<float>(right - left), static_cast<float>(height), 0, 1);
            target->pipeline->process(pass);
            left = right;
        }
        wgpuRenderPassEncoderEnd(pass);
        wgpuRenderPassEncoderRelease(pass);
        auto commands = wgpuCommandEncoderFinish(encoder, nullptr);
        wgpuQueueSubmit(window->queue(), 1, &commands);
        wgpuCommandBufferRelease(commands);
        wgpuCommandEncoderRelease(encoder);
    }
    releaseSurfaceTextureView(*this);
}

void updateCurrentSurfaceTexture(WebGPURegistry& registry, WGPUSurface surface)
{
    if (!surface) return;

    releaseSurfaceTextureView(registry);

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
    if (registry.currentSurfaceTexture) wgpuTextureRelease(registry.currentSurfaceTexture);
    registry.currentSurfaceTexture = nullptr;
}

void registerWebGPUBindings(jsengine::Context& jsContext,
                            Window* primaryWindow,
                            WebGPURegistry& registry,
                            ResourceManager** resources)
{
    // ==========================================================================
    // Register WebGPU classes with private data support
    // ==========================================================================

    // The binding functions can outlive the primary window.
    const WindowRef window(primaryWindow);
    gpuShaderModuleClassId = jsContext.registerClass("GPUShaderModule", [](void* data) {
        auto* info = static_cast<GPUShaderModuleInfo*>(data);
        if (info && info->module) {
            wgpuShaderModuleRelease(info->module);
        }
        delete info;
    });

    gpuTextureViewClassId = jsContext.registerClass("GPUTextureView", [](void* data) {
        auto* info = static_cast<GPUTextureViewInfo*>(data);
        if (info) {
            // Only release if we own the view (not borrowed from e.g., Offscreen3DTexture)
            if (info->view && info->ownsView) {
                wgpuTextureViewRelease(info->view);
            }
            delete info;
        }
    });

    gpuSamplerClassId = jsContext.registerClass("GPUSampler", [](void* data) {
        auto* info = static_cast<GPUSamplerInfo*>(data);
        if (info && info->sampler) {
            wgpuSamplerRelease(info->sampler);
        }
        delete info;
    });

    gpuBufferClassId = jsContext.registerClass("GPUBuffer", [](void* data) {
        auto* info = static_cast<GPUBufferInfo*>(data);
        if (info && info->buffer) {
            wgpuBufferRelease(info->buffer);
        }
        delete info;
    });

    gpuTextureClassId = jsContext.registerClass("GPUTexture", [](void* data) {
        auto* info = static_cast<GPUTextureInfo*>(data);
        if (info && info->texture) {
            wgpuTextureRelease(info->texture);
        }
        delete info;
    });

    gpuRenderPassEncoderClassId = jsContext.registerClass("GPURenderPassEncoder", [](void* data) {
        auto* info = static_cast<GPURenderPassEncoderInfo*>(data);
        // Note: encoder is released when end() is called, so we don't release here
        // Just clean up the info struct
        delete info;
    });

    gpuComputePassEncoderClassId = jsContext.registerClass("GPUComputePassEncoder", [](void* data) {
        auto* info = static_cast<GPUComputePassEncoderInfo*>(data);
        // Note: encoder is released when end() is called, so we don't release here
        delete info;
    });

    gpuCommandEncoderClassId = jsContext.registerClass("GPUCommandEncoder", [](void* data) {
        auto* info = static_cast<GPUCommandEncoderInfo*>(data);
        if (info->encoder) {
            wgpuCommandEncoderRelease(info->encoder);
        }
        delete info;
    });

    gpuCommandBufferClassId = jsContext.registerClass("GPUCommandBuffer", [](void* data) {
        auto* info = static_cast<GPUCommandBufferInfo*>(data);
        if (info->buffer) {
            wgpuCommandBufferRelease(info->buffer);
        }
        delete info;
    });

    gpuRenderPipelineClassId = jsContext.registerClass("GPURenderPipeline", [](void* data) {
        auto* info = static_cast<GPURenderPipelineInfo*>(data);
        if (info->pipeline) {
            wgpuRenderPipelineRelease(info->pipeline);
        }
        delete info;
    });

    gpuComputePipelineClassId = jsContext.registerClass("GPUComputePipeline", [](void* data) {
        auto* info = static_cast<GPUComputePipelineInfo*>(data);
        if (info->pipeline) {
            wgpuComputePipelineRelease(info->pipeline);
        }
        delete info;
    });

    gpuBindGroupClassId = jsContext.registerClass("GPUBindGroup", [](void* data) {
        auto* info = static_cast<GPUBindGroupInfo*>(data);
        if (info->bindGroup) {
            wgpuBindGroupRelease(info->bindGroup);
        }
        delete info;
    });

    gpuBindGroupLayoutClassId = jsContext.registerClass("GPUBindGroupLayout", [](void* data) {
        auto* info = static_cast<GPUBindGroupLayoutInfo*>(data);
        if (info->layout) {
            wgpuBindGroupLayoutRelease(info->layout);
        }
        delete info;
    });

    gpuPipelineLayoutClassId = jsContext.registerClass("GPUPipelineLayout", [](void* data) {
        auto* info = static_cast<GPUPipelineLayoutInfo*>(data);
        if (info->layout) {
            wgpuPipelineLayoutRelease(info->layout);
        }
        delete info;
    });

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

    // ---- Error scopes (one shared device per script runtime) ----
    auto scopes = std::make_shared<ErrorScopes>();
    registerFunc(jsContext, "_device_pushErrorScope",
        [window, scopes](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (!window || !window->device()) return c.boolean(false);
            const auto filter = getArgStr(args, 0);
            WGPUErrorFilter nativeFilter;
            if (filter == "validation") nativeFilter = WGPUErrorFilter_Validation;
            else if (filter == "out-of-memory") nativeFilter = WGPUErrorFilter_OutOfMemory;
            else if (filter == "internal") nativeFilter = WGPUErrorFilter_Internal;
            else return c.boolean(false);
            if (scopes->depth == 0) {
                scopes->device = window->device();
                wgpuDeviceAddRef(scopes->device);
            }
            wgpuDevicePushErrorScope(scopes->device, nativeFilter);
            ++scopes->depth;
            return c.boolean(true);
        });

    registerFunc(jsContext, "_device_popErrorScope",
        [scopes](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
            if (!scopes->depth) return c.null();
            do { ++scopes->nextId; } while (scopes->pending.contains(scopes->nextId));
            const auto id = scopes->nextId;
            auto result = std::make_shared<ScopeResult>();
            scopes->pending.emplace(id, result);
            WGPUPopErrorScopeCallbackInfo callback{};
            callback.mode = WGPUCallbackMode_AllowSpontaneous;
            callback.userdata1 = new std::shared_ptr<ScopeResult>(result);
            callback.callback = [](WGPUPopErrorScopeStatus status, WGPUErrorType type,
                                   WGPUStringView message, void* data, void*) {
                std::unique_ptr<std::shared_ptr<ScopeResult>> owner(static_cast<std::shared_ptr<ScopeResult>*>(data));
                auto& out = **owner;
                out.status = status;
                out.type = type;
                if (message.data) {
                    if (message.length == WGPU_STRLEN) out.message = message.data;
                    else out.message.assign(message.data, message.length);
                }
                out.ready.store(true, std::memory_order_release);
            };
            scopes->pop(callback);
            return c.number(id);
        });

    registerFunc(jsContext, "_device_takeErrorScope",
        [scopes](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            const auto it = scopes->pending.find(static_cast<uint32_t>(getArg<int>(args, 0, 0)));
            if (it == scopes->pending.end()) return c.object();
            const auto& result = *it->second;
            if (!result.ready.load(std::memory_order_acquire)) return c.undefined();
            const char* type = "operation";
            if (result.status == WGPUPopErrorScopeStatus_Success) {
                switch (result.type) {
                    case WGPUErrorType_NoError:
                        scopes->pending.erase(it);
                        return c.null();
                    case WGPUErrorType_Validation: type = "validation"; break;
                    case WGPUErrorType_OutOfMemory: type = "out-of-memory"; break;
                    case WGPUErrorType_Internal: type = "internal"; break;
                    default: break;
                }
            }
            auto out = c.object();
            out.setProperty("type", c.string(type));
            out.setProperty("message", c.string(result.message));
            scopes->pending.erase(it);
            return out;
        });

    const auto splatClass = jsContext.registerClass("GaussianSplatRenderer", [](void* data) {
        delete static_cast<GaussianSplatRenderer*>(data);
    });
    registerFunc(jsContext, "_gpu_createSplats",
        [window, splatClass](jsengine::Context& c, jsengine::Value,
                             std::span<const jsengine::Value> args) {
            if (!window || args.size() < 3) return c.string("Expected a GPU window and splat data");
            const auto format = stringToTextureFormat(args[2].toString());
            const auto kind = args[1].toString();
            const auto mode = getArgStr(args, 3, "auto");
            const auto sort = mode == "cpu" ? GaussianSplatSort::CPU :
                              mode == "gpu" ? GaussianSplatSort::GPU : GaussianSplatSort::Auto;
            size_t length = 0;
            auto* bytes = static_cast<const uint8_t*>(args[0].getArrayBufferData(&length));
            if (!bytes || !length) return c.string("Empty Gaussian splat data");
            std::vector<GaussianSplat> model;
            std::string error;
            if (kind == "float32") {
                static_assert(sizeof(GaussianSplat) == 14 * sizeof(float));
                if (length % sizeof(GaussianSplat)) return c.string("Expected 14 floats per splat");
                model.resize(length / sizeof(GaussianSplat));
                std::memcpy(model.data(), bytes, length);
            } else {
                auto source = kind == "ply" ? GaussianSplatFormat::Ply : GaussianSplatFormat::Splat;
                model = decodeGaussianSplats({bytes, length}, source, error);
                if (model.empty()) return c.string(error);
            }
            auto renderer = GaussianSplatRenderer::Create(window->device(), format, model, error, sort);
            if (!renderer) return c.string(error);
            auto obj = c.newInstance(splatClass);
            obj.setProperty("count", c.number(static_cast<double>(model.size())));
            const bool gpu = renderer->sortMode() == GaussianSplatSort::GPU;
            obj.setProperty("sortMode", c.string(gpu ? "gpu" : "cpu"));
            obj.setPrivateData(renderer.release());
            return obj;
        });

    registerFunc(jsContext, "_gpu_drawSplats",
        [window](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (!window || args.size() < 3) return c.boolean(false);
            const float width = getArg<float>(args, 3, 0), height = getArg<float>(args, 4, 0);
            const float scale = getArg<float>(args, 5, 1), opacity = getArg<float>(args, 6, 1);
            auto* renderer = args[0].getPrivateData<GaussianSplatRenderer>();
            auto* pass = args[1].getPrivateData<GPURenderPassEncoderInfo>();
            size_t length = 0;
            auto* data = args[2].getArrayBufferData(&length);
            std::array<float, 16> matrix;
            if (!renderer || !pass || !data || length != sizeof(matrix)) return c.boolean(false);
            std::memcpy(matrix.data(), data, length);
            return c.boolean(renderer->draw(pass->encoder, matrix, width, height, scale, opacity));
        });

    // ---- Shader Module ----

    // _device_createShaderModule(wgslCode) -> GPUShaderModule object (with private data)
    registerFunc(jsContext, "_device_createShaderModule",
        [window](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (!window) return c.null();

            auto code = getArgStr(args, 0, "");

            WGPUDevice device = window->device();
            if (!device) return c.null();

            // Create WGSL shader descriptor
            WGPUShaderSourceWGSL wgslSource{};
            wgslSource.chain.sType = WGPUSType_ShaderSourceWGSL;
            wgslSource.code = {code.c_str(), code.size()};

            WGPUShaderModuleDescriptor desc{};
            desc.nextInChain = &wgslSource.chain;

            WGPUShaderModule module = wgpuDeviceCreateShaderModule(device, &desc);
            if (!module) {
                log::error("Failed to create shader module");
                return c.null();
            }

            // Create JS object with private data
            auto* info = new GPUShaderModuleInfo();
            info->module = module;
            auto obj = c.newInstance(gpuShaderModuleClassId);
            obj.setPrivateData(info);
            return obj;
        });

    registerFunc(jsContext, "_shaderModule_getCompilationInfo",
        [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto* shader = args.empty() ? nullptr : args[0].getPrivateData<GPUShaderModuleInfo>();
            if (!shader || !shader->module) return c.null();

            using Compilation = GPUShaderModuleInfo::Compilation;
            auto& result = shader->compilation;
            if (!result) {
                result = std::make_shared<Compilation>();
                WGPUCompilationInfoCallbackInfo callback{};
                callback.mode = WGPUCallbackMode_AllowSpontaneous;
                callback.userdata1 = new std::shared_ptr<Compilation>(result);
                callback.callback = Compilation::complete;
                wgpuShaderModuleGetCompilationInfo(shader->module, callback);
            }
            if (!result->ready.load(std::memory_order_acquire)) return c.undefined();
            if (!result->success) return c.null();

            auto messages = c.array();
            uint32_t index = 0;
            for (const auto& m : result->messages) {
                auto obj = c.object();
                const char* type = m.type == WGPUCompilationMessageType_Error ? "error"
                    : m.type == WGPUCompilationMessageType_Warning ? "warning" : "info";
                obj.setProperty("type", c.string(type));
                obj.setProperty("message", c.string(m.text));
                obj.setProperty("lineNum", c.number(m.lineNum));
                obj.setProperty("linePos", c.number(m.linePos));
                obj.setProperty("offset", c.number(m.offset));
                obj.setProperty("length", c.number(m.length));
                messages.setProperty(index++, obj);
            }
            return messages;
        });

    // ---- Command Encoder ----

    // _device_createCommandEncoder() -> GPUCommandEncoder object
    registerFunc(jsContext, "_device_createCommandEncoder",
        [window](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
            if (!window) return c.null();

            WGPUDevice device = window->device();
            if (!device) return c.null();

            WGPUCommandEncoderDescriptor desc{};
            WGPUCommandEncoder encoder = wgpuDeviceCreateCommandEncoder(device, &desc);
            if (!encoder) return c.null();

            auto* info = new GPUCommandEncoderInfo();
            info->encoder = encoder;
            auto obj = c.newInstance(gpuCommandEncoderClassId);
            obj.setPrivateData(info);
            return obj;
        });

    // _encoder_beginRenderPass(encoderNative, viewObj, clearR, clearG, clearB, clearA, loadOp, storeOp)
    // encoderNative is a GPUCommandEncoder object with private data
    // viewObj is a GPUTextureView object with private data
    // Returns GPURenderPassEncoder object with private data
    registerFunc(jsContext, "_encoder_beginRenderPass",
        [&registry](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto* encInfo = args.size() > 0 ? args[0].getPrivateData<GPUCommandEncoderInfo>() : nullptr;
            auto* viewInfo = args.size() > 1 ? args[1].getPrivateData<GPUTextureViewInfo>() : nullptr;
            double clearR = getArg<double>(args, 2, 0.0);
            double clearG = getArg<double>(args, 3, 0.0);
            double clearB = getArg<double>(args, 4, 0.0);
            double clearA = getArg<double>(args, 5, 1.0);
            auto loadOpStr = getArgStr(args, 6, "clear");
            auto storeOpStr = getArgStr(args, 7, "store");

            if (!encInfo || !encInfo->encoder) {
                log::error("beginRenderPass: encoder not found");
                return c.null();
            }

            // Get texture view from private data
            WGPUTextureView view = resolveTextureView(viewInfo, registry);

            if (!view) {
                log::error("beginRenderPass: texture view not found");
                return c.null();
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

            WGPURenderPassEncoder pass = wgpuCommandEncoderBeginRenderPass(encInfo->encoder, &passDesc);
            if (!pass) return c.null();

            // Create JS object with private data
            auto* info = new GPURenderPassEncoderInfo();
            info->encoder = pass;
            auto obj = c.newInstance(gpuRenderPassEncoderClassId);
            obj.setPrivateData(info);
            return obj;
        });

    // _encoder_beginRenderPassWithMSAA(encoderNative, msaaViewObj, resolveViewObj, clearR, clearG, clearB, clearA, loadOp, storeOp)
    // encoderNative is a GPUCommandEncoder object with private data
    // msaaViewObj and resolveViewObj are GPUTextureView objects with private data
    // Returns GPURenderPassEncoder object with private data
    registerFunc(jsContext, "_encoder_beginRenderPassWithMSAA",
        [&registry](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto* encInfo = args.size() > 0 ? args[0].getPrivateData<GPUCommandEncoderInfo>() : nullptr;
            auto* msaaViewInfo = args.size() > 1 ? args[1].getPrivateData<GPUTextureViewInfo>() : nullptr;
            auto* resolveViewInfo = args.size() > 2 ? args[2].getPrivateData<GPUTextureViewInfo>() : nullptr;
            double clearR = getArg<double>(args, 3, 0.0);
            double clearG = getArg<double>(args, 4, 0.0);
            double clearB = getArg<double>(args, 5, 0.0);
            double clearA = getArg<double>(args, 6, 1.0);
            auto loadOpStr = getArgStr(args, 7, "clear");
            auto storeOpStr = getArgStr(args, 8, "store");

            if (!encInfo || !encInfo->encoder) {
                log::error("beginRenderPassWithMSAA: encoder not found");
                return c.null();
            }

            // Get MSAA texture view from private data
            WGPUTextureView msaaView = resolveTextureView(msaaViewInfo, registry);
            if (!msaaView) {
                log::error("beginRenderPassWithMSAA: MSAA view not found");
                return c.null();
            }

            // Get resolve texture view from private data
            WGPUTextureView resolveView = resolveTextureView(resolveViewInfo, registry);
            if (!resolveView) {
                log::error("beginRenderPassWithMSAA: resolve view not found");
                return c.null();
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

            WGPURenderPassEncoder pass = wgpuCommandEncoderBeginRenderPass(encInfo->encoder, &passDesc);
            if (!pass) return c.null();

            // Create JS object with private data
            auto* info = new GPURenderPassEncoderInfo();
            info->encoder = pass;
            auto obj = c.newInstance(gpuRenderPassEncoderClassId);
            obj.setPrivateData(info);
            return obj;
        });

    // _encoder_beginRenderPassMRT(encoderNative, passJson, view0, view1, ...) -> GPURenderPassEncoder
    // encoderNative is a GPUCommandEncoder object with private data
    // View objects passed as additional args (arg2 onwards), JSON uses "viewIndex",
    // "resolveIndex" and the depth attachment's "viewIndex" to reference them.
    // passJson is {"colorAttachments": [...], "depthStencilAttachment": {...}} or,
    // without depth, just the colorAttachments array.
    // Returns GPURenderPassEncoder object with private data
    registerFunc(jsContext, "_encoder_beginRenderPassMRT",
        [&registry](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto* encInfo = args.size() > 0 ? args[0].getPrivateData<GPUCommandEncoderInfo>() : nullptr;
            auto passJson = getArgStr(args, 1, "[]");

            if (!encInfo || !encInfo->encoder) {
                log::error("beginRenderPassMRT: encoder not found");
                return c.null();
            }

            auto passValue = choc::json::parse(passJson);
            choc::value::ValueView attachmentsValue = passValue.isObject() && passValue.hasObjectMember("colorAttachments")
                ? passValue["colorAttachments"] : passValue.getView();
            if (!attachmentsValue.isArray() || attachmentsValue.size() == 0) {
                log::error("beginRenderPassMRT: colorAttachments must be non-empty array");
                return c.null();
            }

            // viewIndex maps to args[2 + viewIndex]; a negative index means none
            auto viewAt = [&](int64_t viewIndex) -> WGPUTextureView {
                if (viewIndex < 0 || 2 + size_t(viewIndex) >= args.size()) return nullptr;
                return resolveTextureView(args[2 + size_t(viewIndex)].getPrivateData<GPUTextureViewInfo>(), registry);
            };

            std::vector<WGPURenderPassColorAttachment> colorAttachments;
            for (uint32_t i = 0; i < attachmentsValue.size(); ++i) {
                auto att = attachmentsValue[i];
                WGPURenderPassColorAttachment colorAttachment{};
                // A null entry leaves this color target unused
                if (att.isVoid() || (att.isObject() && att.hasObjectMember("unused"))) {
                    colorAttachment.depthSlice = WGPU_DEPTH_SLICE_UNDEFINED;
                    colorAttachments.push_back(colorAttachment);
                    continue;
                }

                colorAttachment.depthSlice = static_cast<uint32_t>(
                    att["depthSlice"].getWithDefault<int64_t>(WGPU_DEPTH_SLICE_UNDEFINED));
                colorAttachment.view = viewAt(att["viewIndex"].getWithDefault<int64_t>(i));  // default to index i
                if (!colorAttachment.view) {
                    log::error("beginRenderPassMRT: view not found for attachment {}", i);
                    return c.null();
                }

                // MSAA resolve target
                int64_t resolveIndex = att["resolveIndex"].getWithDefault<int64_t>(-1);
                if (resolveIndex >= 0) {
                    colorAttachment.resolveTarget = viewAt(resolveIndex);
                    if (!colorAttachment.resolveTarget) {
                        log::error("beginRenderPassMRT: resolve target not found for attachment {}", i);
                        return c.null();
                    }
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

                colorAttachments.push_back(colorAttachment);
            }

            WGPURenderPassDescriptor passDesc{};
            passDesc.colorAttachmentCount = colorAttachments.size();
            passDesc.colorAttachments = colorAttachments.data();

            // Depth/stencil attachment, with the same defaults as the single-target path
            WGPURenderPassDepthStencilAttachment depthAttachment{};
            if (passValue.isObject() && passValue.hasObjectMember("depthStencilAttachment")) {
                auto depth = passValue["depthStencilAttachment"];
                depthAttachment.view = viewAt(depth["viewIndex"].getWithDefault<int64_t>(-1));
                if (!depthAttachment.view) {
                    log::error("beginRenderPassMRT: depth view not found");
                    return c.null();
                }
                depthAttachment.depthLoadOp = stringToLoadOp(depth["depthLoadOp"].getWithDefault<std::string>("undefined"));
                depthAttachment.depthStoreOp = stringToStoreOp(depth["depthStoreOp"].getWithDefault<std::string>("undefined"));
                depthAttachment.depthClearValue = static_cast<float>(depth["depthClearValue"].getWithDefault<double>(1.0));
                depthAttachment.depthReadOnly = depth["depthReadOnly"].getWithDefault<bool>(false);
                depthAttachment.stencilLoadOp = stringToLoadOp(depth["stencilLoadOp"].getWithDefault<std::string>("undefined"));
                depthAttachment.stencilStoreOp = stringToStoreOp(depth["stencilStoreOp"].getWithDefault<std::string>("undefined"));
                depthAttachment.stencilClearValue = static_cast<uint32_t>(depth["stencilClearValue"].getWithDefault<int64_t>(0));
                depthAttachment.stencilReadOnly = depth["stencilReadOnly"].getWithDefault<bool>(false);
                passDesc.depthStencilAttachment = &depthAttachment;
            }

            WGPURenderPassEncoder pass = wgpuCommandEncoderBeginRenderPass(encInfo->encoder, &passDesc);
            if (!pass) return c.null();

            // Create JS object with private data
            auto* info = new GPURenderPassEncoderInfo();
            info->encoder = pass;
            auto obj = c.newInstance(gpuRenderPassEncoderClassId);
            obj.setPrivateData(info);
            return obj;
        });

    // _pass_setPipeline(passNative, pipelineNative)
    // passNative is a GPURenderPassEncoder object with private data
    // pipelineNative is a GPURenderPipeline object with private data
    registerFunc(jsContext, "_pass_setPipeline",
        [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto* passInfo = args.size() > 0 ? args[0].getPrivateData<GPURenderPassEncoderInfo>() : nullptr;
            auto* pipeInfo = args.size() > 1 ? args[1].getPrivateData<GPURenderPipelineInfo>() : nullptr;

            if (!passInfo || !passInfo->encoder ||
                !pipeInfo || !pipeInfo->pipeline) {
                return c.undefined();
            }

            wgpuRenderPassEncoderSetPipeline(passInfo->encoder, pipeInfo->pipeline);
            return c.undefined();
        });

    // _pass_draw(passNative, vertexCount, instanceCount, firstVertex, firstInstance)
    registerFunc(jsContext, "_pass_draw",
        [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto* passInfo = args.size() > 0 ? args[0].getPrivateData<GPURenderPassEncoderInfo>() : nullptr;
            int vertexCount = getArg<int>(args, 1, 3);
            int instanceCount = getArg<int>(args, 2, 1);
            int firstVertex = getArg<int>(args, 3, 0);
            int firstInstance = getArg<int>(args, 4, 0);

            if (!passInfo || !passInfo->encoder) {
                return c.undefined();
            }

            wgpuRenderPassEncoderDraw(passInfo->encoder, vertexCount, instanceCount,
                                       firstVertex, firstInstance);
            return c.undefined();
        });

    // _pass_end(passNative)
    registerFunc(jsContext, "_pass_end",
        [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto* passInfo = args.size() > 0 ? args[0].getPrivateData<GPURenderPassEncoderInfo>() : nullptr;

            if (!passInfo || !passInfo->encoder) {
                return c.undefined();
            }

            wgpuRenderPassEncoderEnd(passInfo->encoder);
            wgpuRenderPassEncoderRelease(passInfo->encoder);
            passInfo->encoder = nullptr;  // Prevent finalizer from double-releasing
            return c.undefined();
        });

    // _encoder_finish(encoderNative) -> GPUCommandBuffer object
    // encoderNative is a GPUCommandEncoder object with private data
    // Returns GPUCommandBuffer object with private data
    registerFunc(jsContext, "_encoder_finish",
        [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto* encInfo = args.size() > 0 ? args[0].getPrivateData<GPUCommandEncoderInfo>() : nullptr;

            if (!encInfo || !encInfo->encoder) {
                return c.null();
            }

            WGPUCommandBufferDescriptor desc{};
            WGPUCommandBuffer cmdBuffer = wgpuCommandEncoderFinish(encInfo->encoder, &desc);

            // Release encoder after finish and mark as consumed
            wgpuCommandEncoderRelease(encInfo->encoder);
            encInfo->encoder = nullptr;  // Prevent finalizer from double-releasing

            if (!cmdBuffer) return c.null();

            auto* bufInfo = new GPUCommandBufferInfo();
            bufInfo->buffer = cmdBuffer;
            auto obj = c.newInstance(gpuCommandBufferClassId);
            obj.setPrivateData(bufInfo);
            return obj;
        });

    // ---- Queue ----

    // _queue_submit(commandBufferNatives...) - submits one or more command buffers
    // Each arg is a GPUCommandBuffer object with private data
    registerFunc(jsContext, "_queue_submit",
        [window](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (!window) return c.undefined();

            WGPUQueue queue = window->queue();
            if (!queue) return c.undefined();

            std::vector<WGPUCommandBuffer> buffers;
            std::vector<GPUCommandBufferInfo*> infos;
            for (size_t i = 0; i < args.size(); ++i) {
                auto* bufInfo = args[i].getPrivateData<GPUCommandBufferInfo>();
                if (bufInfo && bufInfo->buffer) {
                    buffers.push_back(bufInfo->buffer);
                    infos.push_back(bufInfo);
                }
            }

            if (!buffers.empty()) {
                wgpuQueueSubmit(queue, buffers.size(), buffers.data());
            }

            // Release command buffers after submit and mark as consumed
            for (auto* info : infos) {
                wgpuCommandBufferRelease(info->buffer);
                info->buffer = nullptr;  // Prevent finalizer from double-releasing
            }

            return c.undefined();
        });

    // ---- Canvas Context ----

    using CanvasHandle = std::shared_ptr<WebGPURegistry::CanvasTarget>;
    const auto canvasClass = jsContext.registerClass("GPUCanvasContext", [](void* data) {
        delete static_cast<CanvasHandle*>(data);
    });
    registerFunc(jsContext, "_gpuContext_configure",
        [&registry, canvasClass](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (!getArg<bool>(args, 1, false)) {
                registry.surfaceConfigured = true;
                registry.configuredFormat = stringToTextureFormat(getArgStr(args, 0, "bgra8unorm"));
                return c.null();
            }
            auto target = std::make_shared<WebGPURegistry::CanvasTarget>();
            registry.canvasTargets.emplace_back(target);
            auto obj = c.newInstance(canvasClass);
            obj.setPrivateData(new CanvasHandle(std::move(target)));
            return obj;
        });

    registerFunc(jsContext, "_gpuContext_unconfigure",
        [&registry](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (args.empty() || args[0].isNullOrUndefined()) {
                releaseSurfaceTextureView(registry);
                registry.surfaceConfigured = false;
            } else if (auto* handle = args[0].getPrivateData<CanvasHandle>()) {
                // Stop presenting this canvas immediately, even before JS garbage collection.
                handle->reset();
            }
            return c.undefined();
        });

    registerFunc(jsContext, "_gpuContext_getCurrentTexture",
        [window, &registry](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (!window) return c.null();
            if (args.empty() || args[0].isNullOrUndefined()) {
                updateCurrentSurfaceTexture(registry, window->surface());
                return c.number(0); // direct SDL surface marker
            }
            auto* handle = args[0].getPrivateData<CanvasHandle>();
            const int width = getArg<int>(args, 1, 0);
            const int height = getArg<int>(args, 2, 0);
            if (!handle || !*handle || width <= 0 || height <= 0) return c.null();
            auto& target = (*handle)->pipeline;
            const auto format = getArgStr(args, 3, "bgra8unorm");
            const auto nativeFormat = stringToTextureFormat(format);
            if (!target || target->format() != nativeFormat) {
                target = PostProcessPipeline::Create(window->device(), window->queue(), width, height,
                                                     nativeFormat, window->surfaceFormat());
            } else if (target->width() != width || target->height() != height) {
                if (!target->resize(width, height)) target.reset();
            }
            if (!target) return c.null();

            // Views and copies refer to the acquired texture even if another
            // canvas is acquired or resized before commands are submitted.
            auto* info = new GPUTextureInfo();
            info->texture = target->sceneTexture();
            wgpuTextureAddRef(info->texture);
            info->width = static_cast<uint32_t>(width);
            info->height = static_cast<uint32_t>(height);
            info->format = format;
            info->isSurface = true;
            auto obj = c.newInstance(gpuTextureClassId);
            obj.setPrivateData(info);
            return obj;
        });

    registerFunc(jsContext, "_texture_createView",
        [&registry](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
            if (!registry.currentSurfaceTexture) return c.null();
            WGPUTextureViewDescriptor viewDesc{};
            viewDesc.format = registry.configuredFormat;
            viewDesc.dimension = WGPUTextureViewDimension_2D;
            viewDesc.mipLevelCount = 1;
            viewDesc.arrayLayerCount = 1;
            viewDesc.aspect = WGPUTextureAspect_All;
            auto view = wgpuTextureCreateView(registry.currentSurfaceTexture, &viewDesc);
            if (!view) return c.null();
            if (registry.currentSurfaceTextureView)
                wgpuTextureViewRelease(registry.currentSurfaceTextureView);
            registry.currentSurfaceTextureView = view;
            auto obj = c.newInstance(gpuTextureViewClassId);
            obj.setPrivateData(new GPUTextureViewInfo());
            return obj;
        });

    // Only expose capabilities that are enabled on the shared device and
    // supported by the bindings. The adapter may support additional features.
    registerFunc(jsContext, "_gpu_getFeatures",
        [window](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
            auto result = c.array();
            WGPUDevice device = window ? window->device() : nullptr;
            if (!device) return result;
            uint32_t index = 0;
            auto add = [&](WGPUFeatureName feature, const char* name) {
                if (wgpuDeviceHasFeature(device, feature))
                    result.setProperty(index++, c.string(name));
            };
            add(WGPUFeatureName_CoreFeaturesAndLimits, "core-features-and-limits");
            add(WGPUFeatureName_Float32Filterable, "float32-filterable");
            add(WGPUFeatureName_Float32Blendable, "float32-blendable");
            add(WGPUFeatureName_RG11B10UfloatRenderable, "rg11b10ufloat-renderable");
            return result;
        });

    // ---- Window dimensions ----

    registerFunc(jsContext, "_gpu_getLimits",
        [window](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
            auto result = c.object();
            WGPULimits limits{};
            if (window && window->device() && wgpuDeviceGetLimits(window->device(), &limits) == WGPUStatus_Success) {
                result.setProperty("maxComputeWorkgroupsPerDimension", c.number(limits.maxComputeWorkgroupsPerDimension));
                result.setProperty("maxTextureDimension2D", c.number(limits.maxTextureDimension2D));
                result.setProperty("maxSampledTexturesPerShaderStage", c.number(limits.maxSampledTexturesPerShaderStage));
                result.setProperty("maxSamplersPerShaderStage", c.number(limits.maxSamplersPerShaderStage));
                result.setProperty("minUniformBufferOffsetAlignment", c.number(limits.minUniformBufferOffsetAlignment));
                result.setProperty("maxBufferSize", c.number(static_cast<double>(limits.maxBufferSize)));
                result.setProperty("maxStorageBufferBindingSize", c.number(static_cast<double>(limits.maxStorageBufferBindingSize)));
                result.setProperty("maxUniformBufferBindingSize", c.number(static_cast<double>(limits.maxUniformBufferBindingSize)));
            }
            return result;
        });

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

    // _device_createBuffer(size, usage, mappedAtCreation) -> GPUBuffer object (with private data)
    registerFunc(jsContext, "_device_createBuffer",
        [window](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (!window) return c.null();

            int64_t size = getArg<int64_t>(args,0, 0);
            int usage = getArg<int>(args, 1, 0);
            bool mappedAtCreation = getArg<bool>(args, 2, false);

            if (size <= 0) {
                log::error("createBuffer: invalid size");
                return c.null();
            }

            WGPUDevice device = window->device();
            if (!device) return c.null();

            WGPUBufferDescriptor desc{};
            desc.size = static_cast<uint64_t>(size);
            desc.usage = static_cast<WGPUBufferUsage>(usage);
            desc.mappedAtCreation = mappedAtCreation;

            WGPUBuffer buffer = wgpuDeviceCreateBuffer(device, &desc);
            if (!buffer) {
                log::error("Failed to create buffer");
                return c.null();
            }

            // Create JS object with private data
            auto* info = new GPUBufferInfo();
            info->buffer = buffer;
            info->size = static_cast<uint64_t>(size);
            auto obj = c.newInstance(gpuBufferClassId);
            obj.setPrivateData(info);
            return obj;
        });

    // _buffer_destroy(bufferNative) - releases the buffer
    // Note: With private data pattern, destroy() sets buffer to null so finalizer won't double-release
    registerFunc(jsContext, "_buffer_destroy",
        [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto* info = args.size() > 0 ? args[0].getPrivateData<GPUBufferInfo>() : nullptr;
            if (info && info->buffer) {
                wgpuBufferRelease(info->buffer);
                info->buffer = nullptr;  // Prevent finalizer from double-releasing
            }
            return c.undefined();
        });

    // _queue_writeBuffer(bufferNative, bufferOffset, data)
    registerFunc(jsContext, "_queue_writeBuffer",
        [window](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (!window) return c.undefined();

            auto* bufInfo = args.size() > 0 ? args[0].getPrivateData<GPUBufferInfo>() : nullptr;
            int64_t bufferOffset = getArg<int64_t>(args, 1, 0);

            if (!bufInfo || !bufInfo->buffer) {
                log::error("writeBuffer: buffer not found");
                return c.undefined();
            }

            if (args.size() < 3) return c.undefined();
            size_t length = 0;
            auto* data = args[2].getArrayBufferData(&length);
            if (data && length && window->queue()) {
                wgpuQueueWriteBuffer(window->queue(), bufInfo->buffer,
                                     static_cast<uint64_t>(bufferOffset), data, length);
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
                return c.null();
            }

            auto* info = new GPUBindGroupLayoutInfo();
            info->layout = layout;
            auto obj = c.newInstance(gpuBindGroupLayoutClassId);
            obj.setPrivateData(info);
            return obj;
        });

    // ---- Pipeline Layouts ----

    // _device_createPipelineLayout(bindGroupLayout0, bindGroupLayout1, ...) -> GPUPipelineLayout
    // All args are native GPUBindGroupLayout objects
    registerFunc(jsContext, "_device_createPipelineLayout",
        [window](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (!window) return c.null();

            WGPUDevice device = window->device();
            if (!device) return c.null();

            std::vector<WGPUBindGroupLayout> layouts;
            for (size_t i = 0; i < args.size(); ++i) {
                auto* layoutInfo = args[i].getPrivateData<GPUBindGroupLayoutInfo>();
                if (layoutInfo && layoutInfo->layout) {
                    layouts.push_back(layoutInfo->layout);
                }
            }

            WGPUPipelineLayoutDescriptor desc{};
            desc.bindGroupLayoutCount = layouts.size();
            desc.bindGroupLayouts = layouts.data();

            WGPUPipelineLayout layout = wgpuDeviceCreatePipelineLayout(device, &desc);
            if (!layout) {
                log::error("Failed to create pipeline layout");
                return c.null();
            }

            auto* info = new GPUPipelineLayoutInfo();
            info->layout = layout;
            auto obj = c.newInstance(gpuPipelineLayoutClassId);
            obj.setPrivateData(info);
            return obj;
        });

    // ---- Bind Groups ----

    // _device_createBindGroup(layoutNative, entriesJson, ...nativeObjects) -> GPUBindGroup
    // layoutNative is a GPUBindGroupLayout object
    // nativeObjects are passed as additional args (buffers, texture views, samplers)
    // JSON entries reference them by index using bufferIndex, textureViewIndex, samplerIndex
    registerFunc(jsContext, "_device_createBindGroup",
        [window, &registry](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (!window) return c.null();

            auto* layoutInfo = args.size() > 0 ? args[0].getPrivateData<GPUBindGroupLayoutInfo>() : nullptr;
            auto entriesJson = getArgStr(args, 1, "[]");

            if (!layoutInfo || !layoutInfo->layout) {
                log::error("createBindGroup: layout not found");
                return c.null();
            }

            WGPUDevice device = window->device();
            if (!device) return c.null();

            auto entriesValue = choc::json::parse(entriesJson);
            if (!entriesValue.isArray()) {
                log::error("createBindGroup: entries must be an array");
                return c.null();
            }

            std::vector<WGPUBindGroupEntry> entries;
            for (uint32_t i = 0; i < entriesValue.size(); ++i) {
                auto e = entriesValue[i];
                WGPUBindGroupEntry entry{};
                entry.binding = static_cast<uint32_t>(e["binding"].getWithDefault<int64_t>(0));

                // Check for buffer binding (via index into additional args)
                if (e.hasObjectMember("bufferIndex")) {
                    int bufIndex = static_cast<int>(e["bufferIndex"].getWithDefault<int64_t>(-1));
                    size_t argIndex = 2 + bufIndex;  // args[0]=layoutId, args[1]=entriesJson, args[2+]=objects
                    if (bufIndex >= 0 && argIndex < args.size()) {
                        auto* bufInfo = args[argIndex].getPrivateData<GPUBufferInfo>();
                        if (bufInfo && bufInfo->buffer) {
                            entry.buffer = bufInfo->buffer;
                            entry.offset = static_cast<uint64_t>(e["offset"].getWithDefault<int64_t>(0));
                            entry.size = static_cast<uint64_t>(e["size"].getWithDefault<int64_t>(0));
                        }
                    }
                }

                // Check for texture view binding (via index into additional args)
                if (e.hasObjectMember("textureViewIndex")) {
                    int viewIndex = static_cast<int>(e["textureViewIndex"].getWithDefault<int64_t>(-1));
                    size_t argIndex = 2 + viewIndex;  // args[0]=layoutId, args[1]=entriesJson, args[2+]=objects
                    if (viewIndex >= 0 && argIndex < args.size()) {
                        auto* viewInfo = args[argIndex].getPrivateData<GPUTextureViewInfo>();
                        if (viewInfo) {
                            entry.textureView = resolveTextureView(viewInfo, registry);
                        }
                    }
                }

                // Check for sampler binding (via index into additional args)
                if (e.hasObjectMember("samplerIndex")) {
                    int sampIndex = static_cast<int>(e["samplerIndex"].getWithDefault<int64_t>(-1));
                    size_t argIndex = 2 + sampIndex;  // args[0]=layoutId, args[1]=entriesJson, args[2+]=objects
                    if (sampIndex >= 0 && argIndex < args.size()) {
                        auto* sampInfo = args[argIndex].getPrivateData<GPUSamplerInfo>();
                        if (sampInfo && sampInfo->sampler) {
                            entry.sampler = sampInfo->sampler;
                        }
                    }
                }

                entries.push_back(entry);
            }

            WGPUBindGroupDescriptor desc{};
            desc.layout = layoutInfo->layout;
            desc.entryCount = entries.size();
            desc.entries = entries.data();

            WGPUBindGroup bindGroup = wgpuDeviceCreateBindGroup(device, &desc);
            if (!bindGroup) {
                log::error("Failed to create bind group");
                return c.null();
            }

            auto* info = new GPUBindGroupInfo();
            info->bindGroup = bindGroup;
            auto obj = c.newInstance(gpuBindGroupClassId);
            obj.setPrivateData(info);
            return obj;
        });

    // ---- Render Pass Commands (Phase 2 additions) ----

    // _pass_setVertexBuffer(passNative, slot, bufferNative, offset, size)
    registerFunc(jsContext, "_pass_setVertexBuffer",
        [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto* passInfo = args.size() > 0 ? args[0].getPrivateData<GPURenderPassEncoderInfo>() : nullptr;
            int slot = getArg<int>(args, 1, 0);
            auto* bufInfo = args.size() > 2 ? args[2].getPrivateData<GPUBufferInfo>() : nullptr;
            int64_t offset = getArg<int64_t>(args, 3, 0);
            int64_t size = getArg<int64_t>(args, 4, 0);  // 0 means whole buffer

            if (!passInfo || !passInfo->encoder ||
                !bufInfo || !bufInfo->buffer) {
                return c.undefined();
            }

            wgpuRenderPassEncoderSetVertexBuffer(
                passInfo->encoder,
                static_cast<uint32_t>(slot),
                bufInfo->buffer,
                static_cast<uint64_t>(offset),
                size > 0 ? static_cast<uint64_t>(size) : WGPU_WHOLE_SIZE
            );

            return c.undefined();
        });

    // _pass_setIndexBuffer(passNative, bufferNative, format, offset, size)
    registerFunc(jsContext, "_pass_setIndexBuffer",
        [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto* passInfo = args.size() > 0 ? args[0].getPrivateData<GPURenderPassEncoderInfo>() : nullptr;
            auto* bufInfo = args.size() > 1 ? args[1].getPrivateData<GPUBufferInfo>() : nullptr;
            auto formatStr = getArgStr(args, 2, "uint16");
            int64_t offset = getArg<int64_t>(args, 3, 0);
            int64_t size = getArg<int64_t>(args, 4, 0);

            if (!passInfo || !passInfo->encoder ||
                !bufInfo || !bufInfo->buffer) {
                return c.undefined();
            }

            WGPUIndexFormat format = WGPUIndexFormat_Uint16;
            if (formatStr == "uint32") format = WGPUIndexFormat_Uint32;

            wgpuRenderPassEncoderSetIndexBuffer(
                passInfo->encoder,
                bufInfo->buffer,
                format,
                static_cast<uint64_t>(offset),
                size > 0 ? static_cast<uint64_t>(size) : WGPU_WHOLE_SIZE
            );

            return c.undefined();
        });

    // _pass_setBindGroup(passNative, index, bindGroupNative)
    registerFunc(jsContext, "_pass_setBindGroup",
        [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto* passInfo = args.size() > 0 ? args[0].getPrivateData<GPURenderPassEncoderInfo>() : nullptr;
            int index = getArg<int>(args, 1, 0);
            auto* bgInfo = args.size() > 2 ? args[2].getPrivateData<GPUBindGroupInfo>() : nullptr;

            if (!passInfo || !passInfo->encoder ||
                !bgInfo || !bgInfo->bindGroup) {
                return c.undefined();
            }

            wgpuRenderPassEncoderSetBindGroup(
                passInfo->encoder,
                static_cast<uint32_t>(index),
                bgInfo->bindGroup,
                0, nullptr  // No dynamic offsets for now
            );

            return c.undefined();
        });

    // _pass_drawIndexed(passNative, indexCount, instanceCount, firstIndex, baseVertex, firstInstance)
    registerFunc(jsContext, "_pass_drawIndexed",
        [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto* passInfo = args.size() > 0 ? args[0].getPrivateData<GPURenderPassEncoderInfo>() : nullptr;
            int indexCount = getArg<int>(args, 1, 0);
            int instanceCount = getArg<int>(args, 2, 1);
            int firstIndex = getArg<int>(args, 3, 0);
            int baseVertex = getArg<int>(args, 4, 0);
            int firstInstance = getArg<int>(args, 5, 0);

            if (!passInfo || !passInfo->encoder) {
                return c.undefined();
            }

            wgpuRenderPassEncoderDrawIndexed(
                passInfo->encoder,
                static_cast<uint32_t>(indexCount),
                static_cast<uint32_t>(instanceCount),
                static_cast<uint32_t>(firstIndex),
                static_cast<int32_t>(baseVertex),
                static_cast<uint32_t>(firstInstance)
            );

            return c.undefined();
        });

    // _pass_setStencilReference(passNative, reference)
    registerFunc(jsContext, "_pass_setStencilReference",
        [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto* passInfo = args.size() > 0 ? args[0].getPrivateData<GPURenderPassEncoderInfo>() : nullptr;
            uint32_t reference = static_cast<uint32_t>(getArg<int>(args, 1, 0));

            if (!passInfo || !passInfo->encoder) {
                log::error("setStencilReference: render pass not found");
                return c.undefined();
            }

            wgpuRenderPassEncoderSetStencilReference(passInfo->encoder, reference);
            return c.undefined();
        });

    // _pass_setScissorRect(passNative, x, y, width, height)
    registerFunc(jsContext, "_pass_setScissorRect",
        [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto* passInfo = args.size() > 0 ? args[0].getPrivateData<GPURenderPassEncoderInfo>() : nullptr;
            uint32_t x = static_cast<uint32_t>(getArg<int>(args, 1, 0));
            uint32_t y = static_cast<uint32_t>(getArg<int>(args, 2, 0));
            uint32_t width = static_cast<uint32_t>(getArg<int>(args, 3, 0));
            uint32_t height = static_cast<uint32_t>(getArg<int>(args, 4, 0));

            if (!passInfo || !passInfo->encoder) {
                log::error("setScissorRect: render pass not found");
                return c.undefined();
            }

            wgpuRenderPassEncoderSetScissorRect(passInfo->encoder, x, y, width, height);
            return c.undefined();
        });

    // _pass_setViewport(passNative, x, y, width, height, minDepth, maxDepth)
    registerFunc(jsContext, "_pass_setViewport",
        [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto* passInfo = args.size() > 0 ? args[0].getPrivateData<GPURenderPassEncoderInfo>() : nullptr;
            float x = getArg<double>(args, 1, 0.0);
            float y = getArg<double>(args, 2, 0.0);
            float width = getArg<double>(args, 3, 0.0);
            float height = getArg<double>(args, 4, 0.0);
            float minDepth = getArg<double>(args, 5, 0.0);
            float maxDepth = getArg<double>(args, 6, 1.0);

            if (!passInfo || !passInfo->encoder) {
                log::error("setViewport: render pass not found");
                return c.undefined();
            }

            wgpuRenderPassEncoderSetViewport(passInfo->encoder, x, y, width, height, minDepth, maxDepth);
            return c.undefined();
        });

    // ---- Pipeline with vertex buffers ----

    // _device_createRenderPipeline(descJson, vertexModule, fragmentModule, pipelineLayoutNative?)
    // vertexModule, fragmentModule: GPUShaderModule objects with private data
    // pipelineLayoutNative: optional GPUPipelineLayout object with private data (null for auto layout)
    // Returns GPURenderPipeline object with private data
    registerFunc(jsContext, "_device_createRenderPipeline",
        [window](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (!window) return c.null();

            auto descJson = getArgStr(args, 0, "{}");
            // Extract shader modules from args 1 and 2 (native objects with private data)
            auto* vsInfo = args.size() > 1 ? args[1].getPrivateData<GPUShaderModuleInfo>() : nullptr;
            auto* fsInfo = args.size() > 2 ? args[2].getPrivateData<GPUShaderModuleInfo>() : nullptr;
            // Optional pipeline layout from arg 3
            auto* layoutInfo = args.size() > 3 ? args[3].getPrivateData<GPUPipelineLayoutInfo>() : nullptr;

            if (!vsInfo || !vsInfo->module || (fsInfo && !fsInfo->module)) {
                log::error("createRenderPipeline: invalid shader module");
                return c.null();
            }

            WGPUDevice device = window->device();
            if (!device) return c.null();

            auto desc = choc::json::parse(descJson);

            auto vsEntry = desc["vertexEntry"].toString();
            auto fsEntry = desc["fragmentEntry"].toString();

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
                            attr.format = vertexFormat(formatName);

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

            // Pipeline layout from native arg (nullptr means auto layout)
            WGPUPipelineLayout pipelineLayout = nullptr;
            if (layoutInfo && layoutInfo->layout) {
                pipelineLayout = layoutInfo->layout;
            }

            // Create pipeline descriptor
            WGPURenderPipelineDescriptor pipelineDesc{};
            pipelineDesc.layout = pipelineLayout;  // nullptr means auto layout

            // Vertex state
            pipelineDesc.vertex.module = vsInfo->module;
            pipelineDesc.vertex.entryPoint = shaderEntry(vsEntry);
            pipelineDesc.vertex.bufferCount = vertexBuffers.size();
            pipelineDesc.vertex.buffers = vertexBuffers.empty() ? nullptr : vertexBuffers.data();

            // Keep each target's blend state alive through pipeline creation.
            // Empty arrays are depth-only and null entries leave a slot unused.
            auto targets = desc["targets"];
            std::vector<WGPUColorTargetState> colorTargets(targets.size());
            std::vector<WGPUBlendState> blendStates(targets.size());
            auto component = [](choc::value::ValueView value) {
                WGPUBlendComponent result{};
                result.operation = stringToBlendOperation(
                    value.hasObjectMember("operation") ? value["operation"].toString() : "add");
                result.srcFactor = stringToBlendFactor(
                    value.hasObjectMember("srcFactor") ? value["srcFactor"].toString() : "one");
                result.dstFactor = stringToBlendFactor(
                    value.hasObjectMember("dstFactor") ? value["dstFactor"].toString() : "zero");
                return result;
            };
            for (uint32_t i = 0; i < targets.size(); ++i) {
                auto t = targets[i];
                if (t.isVoid()) continue;
                auto& target = colorTargets[i];
                target.format = stringToTextureFormat(t["format"].toString());
                target.writeMask = static_cast<WGPUColorWriteMask>(
                    t["writeMask"].getWithDefault<int64_t>(WGPUColorWriteMask_All));
                if (t["blend"].isObject()) {
                    auto blend = t["blend"];
                    blendStates[i].color = component(blend["color"]);
                    blendStates[i].alpha = component(blend["alpha"]);
                    target.blend = &blendStates[i];
                }
            }

            WGPUFragmentState fragmentState{};
            fragmentState.module = fsInfo ? fsInfo->module : nullptr;
            fragmentState.entryPoint = shaderEntry(fsEntry);
            fragmentState.targetCount = colorTargets.size();
            fragmentState.targets = colorTargets.empty() ? nullptr : colorTargets.data();
            pipelineDesc.fragment = fsInfo ? &fragmentState : nullptr;

            // Primitive state
            pipelineDesc.primitive.topology = WGPUPrimitiveTopology_TriangleList;
            if (desc.hasObjectMember("topology")) {
                pipelineDesc.primitive.topology = stringToTopology(desc["topology"].toString());
            }
            pipelineDesc.primitive.frontFace = desc["frontFace"].toString() == "cw"
                ? WGPUFrontFace_CW : WGPUFrontFace_CCW;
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
                log::error("Failed to create render pipeline");
                return c.null();
            }

            auto* pipeInfo = new GPURenderPipelineInfo();
            pipeInfo->pipeline = pipeline;
            auto obj = c.newInstance(gpuRenderPipelineClassId);
            obj.setPrivateData(pipeInfo);
            return obj;
        });

    // _renderPipeline_getBindGroupLayout(pipelineNative, groupIndex) -> GPUBindGroupLayout object
    // pipelineNative is a GPURenderPipeline object with private data
    registerFunc(jsContext, "_renderPipeline_getBindGroupLayout",
        [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto* pipeInfo = args.size() > 0 ? args[0].getPrivateData<GPURenderPipelineInfo>() : nullptr;
            int groupIndex = getArg<int>(args, 1, 0);

            if (!pipeInfo || !pipeInfo->pipeline) {
                log::error("getBindGroupLayout: render pipeline not found");
                return c.null();
            }

            WGPUBindGroupLayout layout = wgpuRenderPipelineGetBindGroupLayout(pipeInfo->pipeline, groupIndex);
            if (!layout) {
                log::error("getBindGroupLayout: failed to get layout for group {}", groupIndex);
                return c.null();
            }

            auto* layoutInfo = new GPUBindGroupLayoutInfo();
            layoutInfo->layout = layout;
            auto obj = c.newInstance(gpuBindGroupLayoutClassId);
            obj.setPrivateData(layoutInfo);
            return obj;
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
        [window](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (!window) return c.null();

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
                return c.null();
            }

            WGPUDevice device = window->device();
            if (!device) return c.null();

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
                return c.null();
            }

            // Create JS object with private data
            auto* info = new GPUTextureInfo();
            info->texture = texture;
            info->width = static_cast<uint32_t>(width);
            info->height = static_cast<uint32_t>(height);
            info->format = formatStr;
            auto obj = c.newInstance(gpuTextureClassId);
            obj.setPrivateData(info);
            return obj;
        });

    // _texture_destroy(textureNative) - releases the texture
    registerFunc(jsContext, "_texture_destroy",
        [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto* info = args.size() > 0 ? args[0].getPrivateData<GPUTextureInfo>() : nullptr;
            if (info && info->texture) {
                wgpuTextureRelease(info->texture);
                info->texture = nullptr;  // Prevent finalizer from double-releasing
            }
            return c.undefined();
        });

    // _texture_createViewForTexture(textureNative, format, dimension, baseMipLevel, mipLevelCount, baseArrayLayer, arrayLayerCount, aspect) -> GPUTextureView
    // Parameters:
    //   textureNative: GPUTexture object with private data
    //   format: format string (e.g., "rgba8unorm", "depth32float")
    //   dimension: "2d" (default), "cube", "2d-array", "3d", "cube-array"
    //   baseMipLevel: first mip level to include (default 0)
    //   mipLevelCount: number of mip levels (default 1, use 0 for all remaining)
    //   baseArrayLayer: first array layer (default 0)
    //   arrayLayerCount: number of array layers (default 1, use 0 for all remaining)
    //   aspect: "all" (default), "depth-only", "stencil-only"
    registerFunc(jsContext, "_texture_createViewForTexture",
        [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto* texInfo = args.size() > 0 ? args[0].getPrivateData<GPUTextureInfo>() : nullptr;
            auto formatStr = getArgStr(args, 1, "");
            auto dimensionStr = getArgStr(args, 2, "2d");
            int baseMipLevel = getArg<int>(args, 3, 0);
            int mipLevelCount = getArg<int>(args, 4, 1);
            int baseArrayLayer = getArg<int>(args, 5, 0);
            int arrayLayerCount = getArg<int>(args, 6, 1);
            auto aspectStr = getArgStr(args, 7, "all");

            if (!texInfo || !texInfo->texture) {
                log::error("createViewForTexture: texture not found");
                return c.null();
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

            WGPUTextureView view = wgpuTextureCreateView(texInfo->texture, &viewDesc);
            if (!view) {
                log::error("Failed to create texture view (dim={}, layers={}+{})",
                           dimensionStr, baseArrayLayer, arrayLayerCount);
                return c.null();
            }

            // Return object with private data
            auto* info = new GPUTextureViewInfo();
            info->view = view;
            auto obj = c.newInstance(gpuTextureViewClassId);
            obj.setPrivateData(info);
            return obj;
        });

    // _encoder_beginRenderPassWithDepth(encoderNative, colorViewObj, clearR, clearG, clearB, clearA, loadOp, storeOp, depthViewObj, depthClearValue)
    // encoderNative is a GPUCommandEncoder object with private data
    // colorViewObj and depthViewObj are GPUTextureView objects with private data
    registerFunc(jsContext, "_encoder_beginRenderPassWithDepth",
        [&registry](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto* encInfo = args.size() > 0 ? args[0].getPrivateData<GPUCommandEncoderInfo>() : nullptr;
            auto* colorViewInfo = args.size() > 1 ? args[1].getPrivateData<GPUTextureViewInfo>() : nullptr;
            double clearR = getArg<double>(args, 2, 0.0);
            double clearG = getArg<double>(args, 3, 0.0);
            double clearB = getArg<double>(args, 4, 0.0);
            double clearA = getArg<double>(args, 5, 1.0);
            auto loadOpStr = getArgStr(args, 6, "clear");
            auto storeOpStr = getArgStr(args, 7, "store");
            auto* depthViewInfo = args.size() > 8 ? args[8].getPrivateData<GPUTextureViewInfo>() : nullptr;
            double depthClearValue = getArg<double>(args, 9, 1.0);
            // Optional depth/stencil parameters (10-14) and MSAA resolve target (15)
            auto depthLoadOpStr = getArgStr(args, 10, "clear");
            auto depthStoreOpStr = getArgStr(args, 11, "store");
            auto stencilLoadOpStr = getArgStr(args, 12, "clear");
            auto stencilStoreOpStr = getArgStr(args, 13, "store");
            int stencilClearValue = getArg<int>(args, 14, 0);

            if (!encInfo || !encInfo->encoder) {
                log::error("beginRenderPassWithDepth: encoder not found");
                return c.null();
            }

            // Get color texture view from private data
            WGPUTextureView colorView = resolveTextureView(colorViewInfo, registry);
            if (!colorView && !args[1].isNullOrUndefined()) {
                log::error("beginRenderPassWithDepth: color view not found");
                return c.null();
            }

            // Get depth texture view from private data
            WGPUTextureView depthView = resolveTextureView(depthViewInfo, registry);
            if (!depthView) {
                log::error("beginRenderPassWithDepth: depth view not found");
                return c.null();
            }

            // Color attachment
            WGPURenderPassColorAttachment colorAttachment{};
            colorAttachment.view = colorView;
            colorAttachment.loadOp = stringToLoadOp(loadOpStr);
            colorAttachment.storeOp = stringToStoreOp(storeOpStr);
            colorAttachment.clearValue = {clearR, clearG, clearB, clearA};
            colorAttachment.depthSlice = WGPU_DEPTH_SLICE_UNDEFINED;

            if (args.size() > 15 && !args[15].isNullOrUndefined()) {
                auto* resolve = args[15].getPrivateData<GPUTextureViewInfo>();
                colorAttachment.resolveTarget = resolveTextureView(resolve, registry);
                if (!colorAttachment.resolveTarget) return c.null();
            }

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
            passDesc.colorAttachmentCount = colorView ? 1 : 0;
            passDesc.colorAttachments = colorView ? &colorAttachment : nullptr;
            passDesc.depthStencilAttachment = &depthAttachment;

            WGPURenderPassEncoder pass = wgpuCommandEncoderBeginRenderPass(encInfo->encoder, &passDesc);
            if (!pass) return c.null();

            // Create JS object with private data
            auto* info = new GPURenderPassEncoderInfo();
            info->encoder = pass;
            auto obj = c.newInstance(gpuRenderPassEncoderClassId);
            obj.setPrivateData(info);
            return obj;
        });

    // ==========================================================================
    // Phase 4: Samplers and Texture Data
    // ==========================================================================

    // _device_createSampler(descJson) -> GPUSampler object (with private data)
    registerFunc(jsContext, "_device_createSampler",
        [window](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (!window) return c.null();

            auto descJson = getArgStr(args, 0, "{}");
            WGPUDevice device = window->device();
            if (!device) return c.null();

            auto desc = choc::json::parse(descJson);

            WGPUSamplerDescriptor samplerDesc{};
            samplerDesc.addressModeU = stringToAddressMode(desc["addressModeU"].toString());
            samplerDesc.addressModeV = stringToAddressMode(desc["addressModeV"].toString());
            samplerDesc.addressModeW = stringToAddressMode(desc["addressModeW"].toString());
            if (desc.hasObjectMember("compare"))
                samplerDesc.compare = stringToCompareFunction(desc["compare"].toString());
            samplerDesc.magFilter = stringToFilterMode(desc["magFilter"].toString());
            samplerDesc.minFilter = stringToFilterMode(desc["minFilter"].toString());
            samplerDesc.mipmapFilter = stringToMipmapFilterMode(desc["mipmapFilter"].toString());
            samplerDesc.lodMinClamp = static_cast<float>(desc["lodMinClamp"].getWithDefault<double>(0.0));
            samplerDesc.lodMaxClamp = static_cast<float>(desc["lodMaxClamp"].getWithDefault<double>(32.0));
            samplerDesc.maxAnisotropy = static_cast<uint16_t>(desc["maxAnisotropy"].getWithDefault<int64_t>(1));

            WGPUSampler sampler = wgpuDeviceCreateSampler(device, &samplerDesc);
            if (!sampler) {
                log::error("Failed to create sampler");
                return c.null();
            }

            // Create JS object with private data
            auto* info = new GPUSamplerInfo();
            info->sampler = sampler;
            auto obj = c.newInstance(gpuSamplerClassId);
            obj.setPrivateData(info);
            return obj;
        });

    // _sampler_destroy(samplerNative) - releases the sampler
    registerFunc(jsContext, "_sampler_destroy",
        [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto* info = args.size() > 0 ? args[0].getPrivateData<GPUSamplerInfo>() : nullptr;
            if (info && info->sampler) {
                wgpuSamplerRelease(info->sampler);
                info->sampler = nullptr;  // Prevent finalizer from double-releasing
            }
            return c.undefined();
        });

    // _queue_writeTexture(textureNative, data, bytesPerRow, width, height, mipLevel, originX, originY, arrayLayer, depthOrArrayLayers)
    // Parameters:
    //   textureNative: GPUTexture object with private data
    //   data: ArrayBuffer of bytes to write
    //   bytesPerRow: bytes per row in the source data
    //   width, height: size of the region to write
    //   mipLevel: destination mip level (default 0)
    //   originX, originY: destination offset in texture (default 0, 0)
    //   arrayLayer: destination array layer / cube face / depth slice (default 0)
    //   depthOrArrayLayers: number of array layers to write (default 1)
    registerFunc(jsContext, "_queue_writeTexture",
        [window](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (!window) return c.undefined();

            auto* texInfo = args.size() > 0 ? args[0].getPrivateData<GPUTextureInfo>() : nullptr;

            if (!texInfo || !texInfo->texture) {
                log::error("writeTexture: texture not found");
                return c.undefined();
            }

            if (args.size() < 2) return c.undefined();
            size_t length = 0;
            auto* data = args[1].getArrayBufferData(&length);
            int bytesPerRow = getArg<int>(args, 2, 0);
            int width = getArg<int>(args, 3, 0);
            int height = getArg<int>(args, 4, 0);
            int mipLevel = getArg<int>(args, 5, 0);
            int originX = getArg<int>(args, 6, 0);
            int originY = getArg<int>(args, 7, 0);
            int arrayLayer = getArg<int>(args, 8, 0);  // z coordinate = array layer / cube face
            int depthOrArrayLayers = getArg<int>(args, 9, 1);

            WGPUQueue queue = window->queue();
            if (!queue || !data || !length) {
                return c.undefined();
            }

            WGPUTexelCopyTextureInfo destination{};
            destination.texture = texInfo->texture;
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
            dataLayout.rowsPerImage = static_cast<uint32_t>(getArg<int>(args, 10, height));

            WGPUExtent3D writeSize{};
            writeSize.width = static_cast<uint32_t>(width);
            writeSize.height = static_cast<uint32_t>(height);
            writeSize.depthOrArrayLayers = static_cast<uint32_t>(depthOrArrayLayers);

            wgpuQueueWriteTexture(queue, &destination, data, length, &dataLayout, &writeSize);

            return c.undefined();
        });

    // ==========================================================================
    // Phase 5: Image Loading
    // ==========================================================================

    // _loadImageData(path) -> { width, height, data: [bytes] }
    registerFunc(jsContext, "_loadImageData",
        [resources](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (args.empty()) return c.undefined();
            sk_sp<SkImage> image;
            if (args[0].isArrayBuffer()) {
                size_t size = 0;
                auto* bytes = args[0].getArrayBufferData(&size);
                if (bytes && size)
                    image = SkImages::DeferredFromEncodedData(SkData::MakeWithCopy(bytes, size));
            } else if (resources && *resources) {
                image = (*resources)->loadImage(args[0].toString());
            }
            if (!image) return c.undefined();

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
            std::vector<uint8_t> pixels(static_cast<size_t>(width) * height * 4);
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

            result.setProperty("data", c.newArrayBuffer(pixels.data(), pixels.size()));

            return result;
        });

    // ==========================================================================
    // Phase 7: Buffer Mapping (read back compute results)
    // ==========================================================================

    // _buffer_mapAsync(bufferNative, mode, offset, size) -> bool (success)
    registerFunc(jsContext, "_buffer_mapAsync",
        [window](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (!window) return c.boolean(false);

            auto* bufInfo = args.size() > 0 ? args[0].getPrivateData<GPUBufferInfo>() : nullptr;
            int mode = getArg<int>(args, 1, 0);
            int64_t offset = getArg<int64_t>(args, 2, 0);
            int64_t size = getArg<int64_t>(args, 3, 0);

            if (!bufInfo || !bufInfo->buffer) {
                log::error("mapAsync: buffer not found");
                return c.boolean(false);
            }

#ifdef __EMSCRIPTEN__
            // The browser's main thread cannot wait for the map to complete:
            // start it and return undefined, for GPUBuffer.mapAsync() to poll
            // _buffer_mapState() until it has.
            auto state = std::make_shared<int>(0);
            pendingBufferMaps()[bufInfo->buffer] = state;

            WGPUBufferMapCallbackInfo callbackInfo = {};
            callbackInfo.mode = WGPUCallbackMode_AllowSpontaneous;
            callbackInfo.callback = [](WGPUMapAsyncStatus status, WGPUStringView message, void* userdata1, void* userdata2) {
                (void)message;
                (void)userdata2;
                auto* pending = static_cast<std::shared_ptr<int>*>(userdata1);
                **pending = (status == WGPUMapAsyncStatus_Success) ? 1 : 2;
                delete pending;
            };
            callbackInfo.userdata1 = new std::shared_ptr<int>(state);
            callbackInfo.userdata2 = nullptr;

            wgpuBufferMapAsync(
                bufInfo->buffer,
                static_cast<WGPUMapMode>(mode),
                static_cast<size_t>(offset),
                static_cast<size_t>(size),
                callbackInfo
            );
            return c.undefined();
#else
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
                bufInfo->buffer,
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
#endif
        });

    // _buffer_mapState(bufferNative) -> 0 (pending), 1 (mapped) or 2 (failed):
    // the outcome of a _buffer_mapAsync() call that returned undefined
    registerFunc(jsContext, "_buffer_mapState",
        [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto* bufInfo = args.size() > 0 ? args[0].getPrivateData<GPUBufferInfo>() : nullptr;
            int state = 2;
#ifdef __EMSCRIPTEN__
            if (bufInfo && bufInfo->buffer) {
                auto& pending = pendingBufferMaps();
                if (auto it = pending.find(bufInfo->buffer); it != pending.end()) {
                    state = *it->second;
                    if (state != 0) {
                        pending.erase(it);
                    }
                }
            }
#else
            (void)bufInfo;
#endif
            return c.number(state);
        });

    // _buffer_getMappedRange(bufferNative, offset, size) -> ArrayBuffer
    registerFunc(jsContext, "_buffer_getMappedRange",
        [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto* bufInfo = args.size() > 0 ? args[0].getPrivateData<GPUBufferInfo>() : nullptr;
            int64_t offset = getArg<int64_t>(args, 1, 0);
            int64_t size = getArg<int64_t>(args, 2, 0);

            if (!bufInfo || !bufInfo->buffer) {
                log::error("getMappedRange: buffer not found");
                return c.undefined();
            }

            const void* data = wgpuBufferGetConstMappedRange(
                bufInfo->buffer,
                static_cast<size_t>(offset),
                static_cast<size_t>(size)
            );

            if (!data) {
                log::error("getMappedRange: failed to get mapped range");
                return c.undefined();
            }

            return c.newArrayBuffer(data, static_cast<size_t>(size));
        });

    // JS holds a copy so a retained ArrayBuffer never points at unmapped memory.
    registerFunc(jsContext, "_buffer_writeMappedRange",
        [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (args.size() < 3) return c.undefined();
            auto* info = args[0].getPrivateData<GPUBufferInfo>();
            size_t size = 0;
            auto* src = args[2].getArrayBufferData(&size);
            if (info && info->buffer && src && size) {
                auto offset = static_cast<size_t>(getArg<int64_t>(args, 1, 0));
                if (auto* dst = wgpuBufferGetMappedRange(info->buffer, offset, size))
                    std::memcpy(dst, src, size);
            }
            return c.undefined();
        });

    // _buffer_unmap(bufferNative)
    registerFunc(jsContext, "_buffer_unmap",
        [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto* bufInfo = args.size() > 0 ? args[0].getPrivateData<GPUBufferInfo>() : nullptr;

            if (bufInfo && bufInfo->buffer) {
                wgpuBufferUnmap(bufInfo->buffer);
            }
            return c.undefined();
        });

    // Three.js copies its scene color into a texture before rendering
    // transmissive glTF materials. Argument zero on a texture means canvas.
    registerFunc(jsContext, "_encoder_copyTexture",
        [&registry](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (args.size() < 15) return c.undefined();
            auto* encoder = args[0].getPrivateData<GPUCommandEncoderInfo>();
            if (!encoder || !encoder->encoder) return c.undefined();
            auto number = [&](size_t i) { return static_cast<uint32_t>(getArg<int64_t>(args, i, 0)); };
            auto texture = [&](size_t i) {
                WGPUTexelCopyTextureInfo info{};
                if (args[i].isNumber()) {
                    info.texture = registry.currentSurfaceTexture;
                } else if (auto* tex = args[i].getPrivateData<GPUTextureInfo>()) {
                    info.texture = tex->texture;
                }
                info.mipLevel = number(i + 1);
                info.origin = {number(i + 2), number(i + 3), number(i + 4)};
                info.aspect = WGPUTextureAspect_All;
                return info;
            };
            const auto src = texture(1);
            const WGPUExtent3D size{number(11), number(12), number(13)};
            if (!src.texture) return c.undefined();
            if (args[14].toBoolean()) {
                auto* buffer = args[6].getPrivateData<GPUBufferInfo>();
                if (!buffer || !buffer->buffer) return c.undefined();
                WGPUTexelCopyBufferInfo dst{};
                dst.buffer = buffer->buffer;
                dst.layout.offset = static_cast<uint64_t>(getArg<int64_t>(args, 7, 0));
                dst.layout.bytesPerRow = number(8);
                dst.layout.rowsPerImage = number(9);
                wgpuCommandEncoderCopyTextureToBuffer(encoder->encoder, &src, &dst, &size);
            } else {
                const auto dst = texture(6);
                if (dst.texture) wgpuCommandEncoderCopyTextureToTexture(encoder->encoder, &src, &dst, &size);
            }
            return c.undefined();
        });

    // _encoder_copyBufferToBuffer(encoderNative, srcBufferNative, srcOffset, dstBufferNative, dstOffset, size)
    // encoderNative is a GPUCommandEncoder object with private data
    registerFunc(jsContext, "_encoder_copyBufferToBuffer",
        [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto* encInfo = args.size() > 0 ? args[0].getPrivateData<GPUCommandEncoderInfo>() : nullptr;
            auto* srcBufInfo = args.size() > 1 ? args[1].getPrivateData<GPUBufferInfo>() : nullptr;
            int64_t srcOffset = getArg<int64_t>(args, 2, 0);
            auto* dstBufInfo = args.size() > 3 ? args[3].getPrivateData<GPUBufferInfo>() : nullptr;
            int64_t dstOffset = getArg<int64_t>(args, 4, 0);
            int64_t size = getArg<int64_t>(args, 5, 0);

            if (!encInfo || !encInfo->encoder ||
                !srcBufInfo || !srcBufInfo->buffer ||
                !dstBufInfo || !dstBufInfo->buffer) {
                log::error("copyBufferToBuffer: invalid encoder or buffer");
                return c.undefined();
            }

            wgpuCommandEncoderCopyBufferToBuffer(
                encInfo->encoder,
                srcBufInfo->buffer, static_cast<uint64_t>(srcOffset),
                dstBufInfo->buffer, static_cast<uint64_t>(dstOffset),
                static_cast<uint64_t>(size)
            );

            return c.undefined();
        });

    // ==========================================================================
    // Phase 6: Compute Shaders
    // ==========================================================================

    // _device_createComputePipeline(shaderModule, entryPoint, pipelineLayoutNative?) -> GPUComputePipeline object
    // shaderModule is a native GPUShaderModule object with private data
    // pipelineLayoutNative is optional GPUPipelineLayout object with private data (null for auto layout)
    registerFunc(jsContext, "_device_createComputePipeline",
        [window](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (!window) return c.null();

            // Extract shader module from private data
            auto* shaderInfo = args.size() > 0 ? args[0].getPrivateData<GPUShaderModuleInfo>() : nullptr;
            auto entryPoint = getArgStr(args, 1, "main");
            // Optional pipeline layout from arg 2
            auto* layoutInfo = args.size() > 2 ? args[2].getPrivateData<GPUPipelineLayoutInfo>() : nullptr;

            if (!shaderInfo || !shaderInfo->module) {
                log::error("createComputePipeline: invalid shader module");
                return c.null();
            }

            WGPUDevice device = window->device();
            if (!device) return c.null();

            WGPUComputePipelineDescriptor desc{};
            desc.compute.module = shaderInfo->module;
            desc.compute.entryPoint = shaderEntry(entryPoint);

            if (layoutInfo && layoutInfo->layout) {
                desc.layout = layoutInfo->layout;
            }

            WGPUComputePipeline pipeline = wgpuDeviceCreateComputePipeline(device, &desc);
            if (!pipeline) {
                log::error("Failed to create compute pipeline");
                return c.null();
            }

            auto* pipeInfo = new GPUComputePipelineInfo();
            pipeInfo->pipeline = pipeline;
            auto obj = c.newInstance(gpuComputePipelineClassId);
            obj.setPrivateData(pipeInfo);
            return obj;
        });

    // _computePipeline_getBindGroupLayout(pipelineNative, groupIndex) -> GPUBindGroupLayout object
    // pipelineNative is a GPUComputePipeline object with private data
    registerFunc(jsContext, "_computePipeline_getBindGroupLayout",
        [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto* pipeInfo = args.size() > 0 ? args[0].getPrivateData<GPUComputePipelineInfo>() : nullptr;
            int groupIndex = getArg<int>(args, 1, 0);

            if (!pipeInfo || !pipeInfo->pipeline) {
                log::error("getBindGroupLayout: compute pipeline not found");
                return c.null();
            }

            WGPUBindGroupLayout layout = wgpuComputePipelineGetBindGroupLayout(pipeInfo->pipeline, groupIndex);
            if (!layout) {
                log::error("getBindGroupLayout: failed to get layout for group {}", groupIndex);
                return c.null();
            }

            auto* layoutInfo = new GPUBindGroupLayoutInfo();
            layoutInfo->layout = layout;
            auto obj = c.newInstance(gpuBindGroupLayoutClassId);
            obj.setPrivateData(layoutInfo);
            return obj;
        });

    // _encoder_beginComputePass(encoderNative) -> GPUComputePassEncoder object
    // encoderNative is a GPUCommandEncoder object with private data
    registerFunc(jsContext, "_encoder_beginComputePass",
        [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto* encInfo = args.size() > 0 ? args[0].getPrivateData<GPUCommandEncoderInfo>() : nullptr;

            if (!encInfo || !encInfo->encoder) {
                log::error("beginComputePass: encoder not found");
                return c.null();
            }

            WGPUComputePassDescriptor desc{};
            WGPUComputePassEncoder pass = wgpuCommandEncoderBeginComputePass(encInfo->encoder, &desc);
            if (!pass) return c.null();

            // Create JS object with private data
            auto* info = new GPUComputePassEncoderInfo();
            info->encoder = pass;
            auto obj = c.newInstance(gpuComputePassEncoderClassId);
            obj.setPrivateData(info);
            return obj;
        });

    // _computePass_setPipeline(passNative, pipelineNative)
    // passNative is a GPUComputePassEncoder object with private data
    // pipelineNative is a GPUComputePipeline object with private data
    registerFunc(jsContext, "_computePass_setPipeline",
        [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto* passInfo = args.size() > 0 ? args[0].getPrivateData<GPUComputePassEncoderInfo>() : nullptr;
            auto* pipeInfo = args.size() > 1 ? args[1].getPrivateData<GPUComputePipelineInfo>() : nullptr;

            if (!passInfo || !passInfo->encoder ||
                !pipeInfo || !pipeInfo->pipeline) {
                return c.undefined();
            }

            wgpuComputePassEncoderSetPipeline(passInfo->encoder, pipeInfo->pipeline);
            return c.undefined();
        });

    // _computePass_setBindGroup(passNative, index, bindGroupNative)
    registerFunc(jsContext, "_computePass_setBindGroup",
        [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto* passInfo = args.size() > 0 ? args[0].getPrivateData<GPUComputePassEncoderInfo>() : nullptr;
            int index = getArg<int>(args, 1, 0);
            auto* bgInfo = args.size() > 2 ? args[2].getPrivateData<GPUBindGroupInfo>() : nullptr;

            if (!passInfo || !passInfo->encoder ||
                !bgInfo || !bgInfo->bindGroup) {
                return c.undefined();
            }

            wgpuComputePassEncoderSetBindGroup(passInfo->encoder, index, bgInfo->bindGroup, 0, nullptr);
            return c.undefined();
        });

    // _computePass_dispatchWorkgroups(passNative, x, y, z)
    registerFunc(jsContext, "_computePass_dispatchWorkgroups",
        [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto* passInfo = args.size() > 0 ? args[0].getPrivateData<GPUComputePassEncoderInfo>() : nullptr;
            int x = getArg<int>(args, 1, 1);
            int y = getArg<int>(args, 2, 1);
            int z = getArg<int>(args, 3, 1);

            if (!passInfo || !passInfo->encoder) {
                return c.undefined();
            }

            wgpuComputePassEncoderDispatchWorkgroups(passInfo->encoder, x, y, z);
            return c.undefined();
        });

    // _computePass_end(passNative)
    registerFunc(jsContext, "_computePass_end",
        [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto* passInfo = args.size() > 0 ? args[0].getPrivateData<GPUComputePassEncoderInfo>() : nullptr;

            if (!passInfo || !passInfo->encoder) {
                return c.undefined();
            }

            wgpuComputePassEncoderEnd(passInfo->encoder);
            wgpuComputePassEncoderRelease(passInfo->encoder);
            passInfo->encoder = nullptr;  // Prevent finalizer from double-releasing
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
    constructor(native) {
        this._native = native;
    }
}

class GPUTexture {
    constructor(native, width, height, format, isSurface = false) {
        this._native = native;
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
        if (this._isSurface && this._native === 0) {
            // Only the direct SDL surface uses a late-bound view.
            const native = _texture_createView(0);  // 0 = surface texture marker
            return new GPUTextureView(native);
        } else {
            if (!this._native) return null;
            // User-created texture with full descriptor support
            // Parameters: format, dimension, baseMipLevel, mipLevelCount, baseArrayLayer, arrayLayerCount, aspect
            const format = descriptor.format || this.format;
            const dimension = descriptor.dimension || this.dimension;
            const baseMipLevel = descriptor.baseMipLevel || 0;
            const mipLevelCount = descriptor.mipLevelCount ?? (this.mipLevelCount - baseMipLevel);
            const baseArrayLayer = descriptor.baseArrayLayer || 0;
            const arrayLayerCount = descriptor.arrayLayerCount ?? (dimension === 'cube' ? 6 :
                dimension.endsWith('-array') ? this.depthOrArrayLayers - baseArrayLayer : 1);
            const aspect = descriptor.aspect || 'all';

            const native = _texture_createViewForTexture(
                this._native, format, dimension, baseMipLevel, mipLevelCount,
                baseArrayLayer, arrayLayerCount, aspect
            );
            return new GPUTextureView(native);
        }
    }
    destroy() {
        if (!this._isSurface && this._native) {
            _texture_destroy(this._native);
            this._native = null;
        }
    }
}

class GPUBuffer {
    constructor(native, size, mapped) {
        this._mapOffset = 0;
        this._mapSize = mapped ? size : undefined;
        this._writable = !!mapped;
        this._native = native;
        this.size = size;
        this._mappedRanges = [];
    }
    destroy() {
        if (this._native) {
            _buffer_destroy(this._native);
            this._native = null;
        }
    }
    get mapState() {
        if (!this._native) return 'unmapped';
        if (this._pendingMap) return 'pending';
        return this._mapSize === undefined ? 'unmapped' : 'mapped';
    }
    async mapAsync(mode, offset = 0, size) {
        if (!this._native) throw new Error('Buffer destroyed');
        const actualSize = size !== undefined ? size : this.size - offset;
        let success = _buffer_mapAsync(this._native, mode, offset, actualSize);
        if (success === undefined) {
            // Where the map cannot be waited for (in a browser) it completes
            // on a later frame
            this._pendingMap = true;
            success = await new Promise((resolve) => {
                const poll = () => {
                    const state = this._native ? _buffer_mapState(this._native) : 2;
                    if (state === 0) {
                        setTimeout(poll, 0);
                    } else {
                        resolve(state === 1);
                    }
                };
                poll();
            });
            this._pendingMap = false;
        }
        if (!success) {
            throw new Error('Failed to map buffer');
        }
        this._writable = mode === GPUMapMode.WRITE;
        this._mapOffset = offset;
        this._mapSize = actualSize;
    }
    getMappedRange(offset = 0, size) {
        if (!this._native) throw new Error('Buffer destroyed');
        const end = this._mapOffset + this._mapSize;
        const length = size === undefined ? end - offset : size;
        if (this._mapSize === undefined || offset < this._mapOffset || length < 0 || offset + length > end)
            throw new RangeError('Invalid mapped range');
        const data = this._writable ? new ArrayBuffer(length)
            : _buffer_getMappedRange(this._native, offset, length);
        if (!data) throw new Error('Failed to get mapped range');
        if (this._writable) this._mappedRanges.push({offset, data});
        return data;
    }
    unmap() {
        if (this._native) {
            for (const {offset, data} of this._mappedRanges)
                _buffer_writeMappedRange(this._native, offset, data);
            _buffer_unmap(this._native);
        }
        this._mappedRanges = [];
        this._mapOffset = undefined;
        this._mapSize = undefined;
    }
}

class GPUBindGroupLayout {
    constructor(native) {
        this._native = native;
    }
}

class GPUBindGroup {
    constructor(native) {
        this._native = native;
    }
}

class GPUSampler {
    constructor(native) {
        this._native = native;
    }
    destroy() {
        if (this._native) {
            _sampler_destroy(this._native);
            this._native = null;
        }
    }
}

class GPUComputePipeline {
    constructor(native) {
        this._native = native;
    }
    getBindGroupLayout(index) {
        if (!this._native) return null;
        const native = _computePipeline_getBindGroupLayout(this._native, index);
        return new GPUBindGroupLayout(native);
    }
}

class GPUComputePassEncoder {
    constructor(native) {
        this._native = native;
    }
    setPipeline(pipeline) {
        if (!this._native || !pipeline._native) return;
        _computePass_setPipeline(this._native, pipeline._native);
    }
    setBindGroup(index, bindGroup, dynamicOffsets) {
        if (!this._native || !bindGroup._native) return;
        _computePass_setBindGroup(this._native, index, bindGroup._native);
    }
    dispatchWorkgroups(x, y = 1, z = 1) {
        if (!this._native) return;
        _computePass_dispatchWorkgroups(this._native, x, y, z);
    }
    end() {
        if (!this._native) return;
        _computePass_end(this._native);
    }
}

class GPUPipelineLayout {
    constructor(native) {
        this._native = native;
    }
}

// Record supported bundle commands and replay them through the native pass.
// This also keeps their resource wrappers alive for repeated mipmap passes.
class GPURenderBundleEncoder {
    constructor() { this.commands = []; }
    setPipeline(...args) { this.commands.push(pass => pass.setPipeline(...args)); }
    setBindGroup(...args) { this.commands.push(pass => pass.setBindGroup(...args)); }
    setVertexBuffer(...args) { this.commands.push(pass => pass.setVertexBuffer(...args)); }
    setIndexBuffer(...args) { this.commands.push(pass => pass.setIndexBuffer(...args)); }
    draw(...args) { this.commands.push(pass => pass.draw(...args)); }
    drawIndexed(...args) { this.commands.push(pass => pass.drawIndexed(...args)); }
    finish() {
        const bundle = this.commands;
        this.commands = null;
        return bundle;
    }
}

globalThis.GaussianSplatRenderer = class GaussianSplatRenderer {
    #native;
    constructor(data, format = navigator.gpu.getPreferredCanvasFormat(), sort = 'auto') {
        if (!['auto', 'cpu', 'gpu'].includes(sort)) throw TypeError('Invalid splat sort mode');
        if (!['bgra8unorm', 'rgba8unorm', 'bgra8unorm-srgb', 'rgba8unorm-srgb',
              'rgba16float'].includes(format)) throw TypeError('Invalid splat target format');
        let kind;
        if (data instanceof Float32Array) {
            kind = 'float32';
            data = data.byteLength === data.buffer.byteLength ? data.buffer : data.slice().buffer;
        } else if (data instanceof ArrayBuffer) {
            const magic = new Uint8Array(data, 0, Math.min(4, data.byteLength));
            kind = magic[0] === 112 && magic[1] === 108 && magic[2] === 121 &&
                (magic[3] === 10 || magic[3] === 13) ? 'ply' : 'splat';
        } else {
            throw TypeError('Expected PLY or .splat bytes, or a Float32Array');
        }
        const result = _gpu_createSplats(data, kind, format, sort);
        if (typeof result === 'string') throw Error(result);
        this.#native = result;
    }
    get count() { return this.#native?.count ?? 0; }
    get sortMode() { return this.#native?.sortMode; }
    draw(pass, modelToClip, width, height, scale = 1, opacity = 1) {
        if (!this.#native) throw Error('GaussianSplatRenderer was destroyed');
        if (!(pass instanceof GPURenderPassEncoder) || !pass._native ||
            !(modelToClip instanceof Float32Array) || modelToClip.length !== 16)
            throw TypeError('Expected an active render pass and a 4x4 Float32Array');
        const matrix = modelToClip.buffer.byteLength === 64 ? modelToClip : modelToClip.slice();
        if (!_gpu_drawSplats(this.#native, pass._native, matrix.buffer, width, height, scale, opacity))
            throw Error('Invalid splat render pass, matrix, viewport, scale or opacity');
    }
    destroy() { this.#native = null; }
};

class GPURenderPassEncoder {
    executeBundles(bundles) {
        for (const commands of bundles)
            for (const command of commands) command(this);
    }
    constructor(native) {
        this._native = native;
    }
    setPipeline(pipeline) {
        if (!this._native || !pipeline._native) return;
        _pass_setPipeline(this._native, pipeline._native);
    }
    setVertexBuffer(slot, buffer, offset = 0, size) {
        if (!this._native || !buffer._native) return;
        _pass_setVertexBuffer(this._native, slot, buffer._native, offset, size || buffer.size);
    }
    setIndexBuffer(buffer, format, offset = 0, size) {
        if (!this._native || !buffer._native) return;
        _pass_setIndexBuffer(this._native, buffer._native, format, offset, size || buffer.size);
    }
    setBindGroup(index, bindGroup, dynamicOffsets) {
        if (!this._native || !bindGroup._native) return;
        _pass_setBindGroup(this._native, index, bindGroup._native);
    }
    draw(vertexCount, instanceCount = 1, firstVertex = 0, firstInstance = 0) {
        if (!this._native) return;
        _pass_draw(this._native, vertexCount, instanceCount, firstVertex, firstInstance);
    }
    drawIndexed(indexCount, instanceCount = 1, firstIndex = 0, baseVertex = 0, firstInstance = 0) {
        if (!this._native) return;
        _pass_drawIndexed(this._native, indexCount, instanceCount, firstIndex, baseVertex, firstInstance);
    }
    setStencilReference(reference) {
        if (!this._native) return;
        _pass_setStencilReference(this._native, reference);
    }
    setScissorRect(x, y, width, height) {
        if (!this._native) return;
        _pass_setScissorRect(this._native, x, y, width, height);
    }
    setViewport(x, y, width, height, minDepth = 0, maxDepth = 1) {
        if (!this._native) return;
        _pass_setViewport(this._native, x, y, width, height, minDepth, maxDepth);
    }
    end() {
        if (!this._native) return;
        _pass_end(this._native);
    }
}

class GPUCommandBuffer {
    constructor(native) {
        this._native = native;
    }
}
)JS"
// Keep each part of the preamble below MSVC's 16 KiB literal limit.
R"JS(
class GPUCommandEncoder {
    constructor(native) {
        this._native = native;
    }
    beginRenderPass(descriptor) {
        if (!this._native) return null;
        // The general descriptor path carries a depth slice per color target,
        // including slice zero and passes with a separate depth attachment.
        if (descriptor.colorAttachments.length > 1 || descriptor.colorAttachments[0]?.depthSlice !== undefined) {
            // Pass views, resolve targets and the depth view as separate args;
            // the JSON refers to them by index
            const views = [];
            const addView = v => (views.push(v._native), views.length - 1);
            const colorAttachments = descriptor.colorAttachments.map(att => {
                if (!att) return { unused: true };
                if (att.depthSlice !== undefined &&
                    (!Number.isInteger(att.depthSlice) || att.depthSlice < 0 || att.depthSlice >= 0xffffffff))
                    throw new TypeError('Invalid WebGPU depthSlice');
                const cv = att.clearValue;
                const c = Array.isArray(cv) ? {r: cv[0], g: cv[1], b: cv[2], a: cv[3]}
                    : cv || { r: 0, g: 0, b: 0, a: 1 };
                return {
                    viewIndex: addView(att.view),
                    depthSlice: att.depthSlice,
                    resolveIndex: att.resolveTarget ? addView(att.resolveTarget) : -1,
                    clearR: c.r, clearG: c.g, clearB: c.b, clearA: c.a,
                    loadOp: att.loadOp || 'clear',
                    storeOp: att.storeOp || 'store'
                };
            });
            const pass = { colorAttachments };
            const depthAtt = descriptor.depthStencilAttachment;
            if (depthAtt) {
                pass.depthStencilAttachment = {
                    viewIndex: addView(depthAtt.view),
                    depthClearValue: depthAtt.depthClearValue ?? 1.0,
                    depthLoadOp: depthAtt.depthLoadOp ?? 'undefined',
                    depthStoreOp: depthAtt.depthStoreOp ?? 'undefined',
                    depthReadOnly: !!depthAtt.depthReadOnly,
                    stencilLoadOp: depthAtt.stencilLoadOp || 'undefined',
                    stencilStoreOp: depthAtt.stencilStoreOp || 'undefined',
                    stencilClearValue: depthAtt.stencilClearValue ?? 0,
                    stencilReadOnly: !!depthAtt.stencilReadOnly
                };
            }
            const passNative = _encoder_beginRenderPassMRT(this._native, JSON.stringify(pass), ...views);
            return new GPURenderPassEncoder(passNative);
        }

        const colorAtt = descriptor.colorAttachments[0] ?? {};
        const view = colorAtt.view;
        const cv = colorAtt.clearValue;
        const clearValue = Array.isArray(cv) ? {r: cv[0], g: cv[1], b: cv[2], a: cv[3]}
            : cv || { r: 0, g: 0, b: 0, a: 1 };
        const loadOp = colorAtt.loadOp || 'clear';
        const storeOp = colorAtt.storeOp || 'store';

        // Check for MSAA resolve target
        const resolveTarget = colorAtt.resolveTarget;
        if (resolveTarget && !descriptor.depthStencilAttachment) {
            const passNative = _encoder_beginRenderPassWithMSAA(
                this._native,
                view._native,
                resolveTarget._native,
                clearValue.r, clearValue.g, clearValue.b, clearValue.a,
                loadOp, storeOp
            );
            return new GPURenderPassEncoder(passNative);
        }

        // Check for depth/stencil attachment
        const depthAtt = descriptor.depthStencilAttachment;
        if (depthAtt) {
            const depthClearValue = depthAtt.depthClearValue !== undefined ? depthAtt.depthClearValue : 1.0;
            const depthLoadOp = depthAtt.depthLoadOp ?? 'undefined';
            const depthStoreOp = depthAtt.depthStoreOp ?? 'undefined';
            const stencilLoadOp = depthAtt.stencilLoadOp || 'undefined';
            const stencilStoreOp = depthAtt.stencilStoreOp || 'undefined';
            const stencilClearValue = depthAtt.stencilClearValue !== undefined ? depthAtt.stencilClearValue : 0;
            const passNative = _encoder_beginRenderPassWithDepth(
                this._native,
                view?._native,
                clearValue.r, clearValue.g, clearValue.b, clearValue.a,
                loadOp, storeOp,
                depthAtt.view._native,
                depthClearValue,
                depthLoadOp, depthStoreOp,
                stencilLoadOp, stencilStoreOp,
                stencilClearValue, resolveTarget?._native
            );
            return new GPURenderPassEncoder(passNative);
        }

        const passNative = _encoder_beginRenderPass(
            this._native,
            view._native,
            clearValue.r, clearValue.g, clearValue.b, clearValue.a,
            loadOp, storeOp
        );
        return new GPURenderPassEncoder(passNative);
    }
    beginComputePass(descriptor) {
        if (!this._native) return null;
        const passNative = _encoder_beginComputePass(this._native);
        return new GPUComputePassEncoder(passNative);
    }
    _copyTexture(source, destination, size, toBuffer) {
        const texture = t => {
            const o = t.origin || {};
            return [t.texture._native, t.mipLevel ?? 0, o.x ?? o[0] ?? 0, o.y ?? o[1] ?? 0, o.z ?? o[2] ?? 0];
        };
        const target = toBuffer ? [destination.buffer._native, destination.offset ?? 0,
            destination.bytesPerRow ?? 0xffffffff, destination.rowsPerImage ?? 0xffffffff, 0] : texture(destination);
        _encoder_copyTexture(this._native, ...texture(source), ...target,
            size.width ?? size[0], size.height ?? size[1] ?? 1, size.depthOrArrayLayers ?? size[2] ?? 1, toBuffer);
    }
    copyTextureToTexture(source, destination, size) { this._copyTexture(source, destination, size, false); }
    copyTextureToBuffer(source, destination, size) { this._copyTexture(source, destination, size, true); }
    copyBufferToBuffer(source, sourceOffset, destination, destinationOffset, size) {
        if (!this._native || !source._native || !destination._native) return;
        _encoder_copyBufferToBuffer(
            this._native,
            source._native, sourceOffset,
            destination._native, destinationOffset,
            size
        );
    }
    finish() {
        if (!this._native) return null;
        const cmdBufNative = _encoder_finish(this._native);
        this._native = null;  // Encoder is consumed after finish
        return new GPUCommandBuffer(cmdBufNative);
    }
}

class GPURenderPipeline {
    constructor(native) {
        this._native = native;
    }
    getBindGroupLayout(index) {
        if (!this._native) return null;
        const native = _renderPipeline_getBindGroupLayout(this._native, index);
        return new GPUBindGroupLayout(native);
    }
}
)JS"
// Split string literal for MSVC 16KB limit (C2026)
R"JS(
class GPUShaderModule {
    constructor(native) {
        this._native = native;
    }
    async getCompilationInfo() {
        let messages;
        while ((messages = _shaderModule_getCompilationInfo(this._native)) === undefined)
            await new Promise(resolve => setTimeout(resolve, 0));
        if (messages === null)
            throw Object.assign(new Error('WebGPU compilation info unavailable'), {name: 'OperationError'});
        for (const message of messages) Object.freeze(message);
        return Object.freeze({messages: Object.freeze(messages)});
    }
}

class GPUQueue {
    submit(commandBuffers) {
        const natives = commandBuffers.map(buf => buf._native).filter(n => n);
        _queue_submit(...natives);
    }
    writeBuffer(buffer, bufferOffset, data, dataOffset = 0, size) {
        if (!buffer._native) return;
        if (Array.isArray(data)) data = new Uint8Array(data);
        const unit = data.BYTES_PER_ELEMENT || 1;
        const start = dataOffset * unit;
        const length = size === undefined ? data.byteLength - start : size * unit;
        if (start < 0 || length < 0 || start + length > data.byteLength)
            throw new RangeError('writeBuffer range');
        const source = ArrayBuffer.isView(data) ? data.buffer : data;
        const offset = (data.byteOffset || 0) + start;
        _queue_writeBuffer(buffer._native, bufferOffset,
            offset === 0 && length === source.byteLength ? source : source.slice(offset, offset + length));
    }
    copyExternalImageToTexture(source, destination, size) {
        const image = source.source._pixels ? source.source._pixels() : loadImageData(source.source.src);
        const width = size.width ?? size[0], height = size.height ?? size[1];
        const x = source.origin?.x ?? source.origin?.[0] ?? 0;
        const y = source.origin?.y ?? source.origin?.[1] ?? 0;
        if (!image || x < 0 || y < 0 || x + width > image.width || y + height > image.height)
            throw new RangeError('Invalid source image region');
        const pixels = new Uint8Array(width * height * 4);
        for (let row = 0; row < height; row++) {
            const start = ((y + (source.flipY ? height - 1 - row : row)) * image.width + x) * 4;
            pixels.set(image.data.subarray(start, start + width * 4), row * width * 4);
        }
        // ImageBitmap and Skia pixel reads are RGBA. writeTexture takes raw
        // bytes in the destination format, often BGRA for a canvas texture.
        const bgra = destination.texture.format.startsWith('bgra8');
        if (bgra || destination.premultipliedAlpha) {
            for (let i = 0; i < pixels.length; i += 4) {
                if (bgra) {
                    const red = pixels[i];
                    pixels[i] = pixels[i + 2];
                    pixels[i + 2] = red;
                }
                if (destination.premultipliedAlpha) {
                    const alpha = pixels[i + 3] / 255;
                    for (let j = 0; j < 3; j++) pixels[i+j] = Math.round(pixels[i+j] * alpha);
                }
            }
        }
        this.writeTexture(destination, pixels, {bytesPerRow: width * 4}, size);
    }
    writeTexture(destination, data, dataLayout, size) {
        if (Array.isArray(data)) data = new Uint8Array(data);
        const source = ArrayBuffer.isView(data) ? data.buffer : data;
        const offset = (data.byteOffset || 0) + (dataLayout.offset || 0);
        const end = (data.byteOffset || 0) + data.byteLength;
        const bytes = offset === 0 && end === source.byteLength ? source : source.slice(offset, end);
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

        if (!destination.texture._native) return;
        _queue_writeTexture(
            destination.texture._native, bytes, bytesPerRow, width, height, mipLevel,
            originX, originY, arrayLayer, depthOrArrayLayers, dataLayout.rowsPerImage ?? height
        );
    }
}

class GPUError {
    constructor(message) {
        Object.defineProperty(this, 'message', {value: String(message), enumerable: true});
    }
}
class GPUValidationError extends GPUError {}
class GPUOutOfMemoryError extends GPUError {}
class GPUInternalError extends GPUError {}
Object.assign(globalThis, {GPUError, GPUValidationError, GPUOutOfMemoryError, GPUInternalError});

// Live reload pauses all wrappers sharing this runtime's native scope stack.
// Save pop tokens without starting JS jobs in the suspended runtime. On
// rollback, reopen filters in order and preserve the first captured error.
const _gpuScopes = [];
globalThis._mgfxSuspendGPUScopes = () => {
    for (let i = _gpuScopes.length - 1; i >= 0; --i)
        _gpuScopes[i].saved.push(_device_popErrorScope());
};
globalThis._mgfxResumeGPUScopes = () => {
    for (const scope of _gpuScopes) _device_pushErrorScope(scope.filter);
};

class GPUDevice {
    constructor(features) {
        this.queue = new GPUQueue();
        this.limits = _gpu_getLimits();
        this.features = features;
        this.lost = new Promise(resolve => { this._lose = resolve; });
    }
    destroy() {
        // Only the JS handle belongs to the caller. The native device is
        // shared with the host and other windows for the Context's lifetime.
        this.queue = null;
        this._lose({reason: 'destroyed', message: 'Device destroyed'});
    }
    pushErrorScope(filter) {
        if (filter !== 'validation' && filter !== 'out-of-memory' && filter !== 'internal')
            throw new TypeError('Invalid WebGPU error filter');
        if (!_device_pushErrorScope(filter)) throw new Error('WebGPU device unavailable');
        _gpuScopes.push({filter, saved: []});
    }
    async popErrorScope() {
        const scope = _gpuScopes.pop();
        if (!scope)
            throw Object.assign(new Error('No WebGPU error scope to pop'), {name: 'OperationError'});
        scope.saved.push(_device_popErrorScope());
        let first = null;
        for (const id of scope.saved) {
            let result;
            while ((result = _device_takeErrorScope(id)) === undefined)
                await new Promise(resolve => setTimeout(resolve, 0));
            first ??= result;
        }
        if (first === null) return null;
        switch (first.type) {
            case 'validation': return new GPUValidationError(first.message);
            case 'out-of-memory': return new GPUOutOfMemoryError(first.message);
            case 'internal': return new GPUInternalError(first.message);
            default: throw Object.assign(new Error(first.message || 'WebGPU error scope failed'), {name: 'OperationError'});
        }
    }
    createShaderModule(descriptor) {
        const native = _device_createShaderModule(descriptor.code);
        return new GPUShaderModule(native);
    }
    async createRenderPipelineAsync(descriptor) { return this.createRenderPipeline(descriptor); }
    createRenderPipeline(descriptor) {
        const vertex = descriptor.vertex;
        const fragment = descriptor.fragment;
        const ds = descriptor.depthStencil;
        // Keep the entire target list, including empty arrays and unused slots.
        const config = {
            vertexEntry: vertex.entryPoint ?? '',
            vertexBuffers: vertex.buffers || [],
            fragmentEntry: fragment?.entryPoint ?? '',
            targets: fragment ? (fragment.targets ?? [{format: 'bgra8unorm'}]) : [],
            topology: descriptor.primitive?.topology || 'triangle-list',
            frontFace: descriptor.primitive?.frontFace || 'ccw',
            cullMode: descriptor.primitive?.cullMode || 'none',
            multisample: descriptor.multisample
        };
        if (ds) {
            config.depthStencil = {
                ...ds,
                depthWriteEnabled: ds.depthWriteEnabled ?? (ds.format !== 'stencil8'),
                depthCompare: ds.depthCompare ?? (ds.format === 'stencil8' ? 'always' : 'less')
            };
        }
        const native = _device_createRenderPipeline(
            JSON.stringify(config),
            vertex.module._native,
            fragment?.module._native,
            descriptor.layout?._native || null
        );
        return new GPURenderPipeline(native);
    }
    createComputePipeline(descriptor) {
        const compute = descriptor.compute;
        const native = _device_createComputePipeline(
            compute.module._native,
            compute.entryPoint ?? '',
            descriptor.layout?._native || null
        );
        return new GPUComputePipeline(native);
    }
    createTexture(descriptor) {
        const sampleCount = descriptor.sampleCount || 1;
        const width = descriptor.size.width || descriptor.size[0];
        const height = descriptor.size.height || descriptor.size[1];
        // Support depthOrArrayLayers from size (WebGPU spec: size can be [w,h,d] or {width,height,depthOrArrayLayers})
        const depthOrArrayLayers = descriptor.size.depthOrArrayLayers || descriptor.size[2] || 1;
        const mipLevelCount = descriptor.mipLevelCount || 1;
        const dimension = descriptor.dimension || '2d';

        const native = _device_createTexture(
            width,
            height,
            descriptor.format,
            descriptor.usage,
            sampleCount,
            depthOrArrayLayers,
            mipLevelCount,
            dimension
        );
        if (!native) return null;
        const tex = new GPUTexture(native, width, height, descriptor.format, false);
        tex.sampleCount = sampleCount;
        tex.depthOrArrayLayers = depthOrArrayLayers;
        tex.mipLevelCount = mipLevelCount;
        tex.dimension = dimension;
        return tex;
    }
    createRenderBundleEncoder() { return new GPURenderBundleEncoder(); }
    createCommandEncoder(descriptor) {
        const native = _device_createCommandEncoder();
        return new GPUCommandEncoder(native);
    }
    createBuffer(descriptor) {
        const native = _device_createBuffer(
            descriptor.size,
            descriptor.usage,
            descriptor.mappedAtCreation || false
        );
        if (!native) return null;
        return new GPUBuffer(native, descriptor.size, descriptor.mappedAtCreation);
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
        const native = _device_createBindGroupLayout(JSON.stringify(entries));
        return new GPUBindGroupLayout(native);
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
            compare: descriptor.compare,
            maxAnisotropy: descriptor.maxAnisotropy || 1
        };
        const native = _device_createSampler(JSON.stringify(desc));
        if (!native) return null;
        return new GPUSampler(native);
    }
    createPipelineLayout(descriptor) {
        // Pass native bind group layouts as separate args
        const layoutNatives = descriptor.bindGroupLayouts.map(l => l._native).filter(n => n);
        const native = _device_createPipelineLayout(...layoutNatives);
        return new GPUPipelineLayout(native);
    }
    createBindGroup(descriptor) {
        // Collect native objects as separate args (passed after JSON)
        // All native objects share a single array with indices referencing them
        const nativeObjects = [];
        const entries = descriptor.entries.map(e => {
            const entry = { binding: e.binding };
            const res = e.resource;

            // Buffer resource: { buffer, offset?, size? }
            if (res.buffer) {
                if (!res.buffer._native) return entry;  // Buffer destroyed
                entry.bufferIndex = nativeObjects.length;
                nativeObjects.push(res.buffer._native);
                entry.offset = res.offset || 0;
                entry.size = res.size || res.buffer.size;
            }
            // Texture view resource
            else if (res instanceof GPUTextureView) {
                entry.textureViewIndex = nativeObjects.length;
                nativeObjects.push(res._native);
            }
            // Sampler resource
            else if (res instanceof GPUSampler) {
                if (!res._native) return entry;  // Sampler destroyed
                entry.samplerIndex = nativeObjects.length;
                nativeObjects.push(res._native);
            }

            return entry;
        });
        const native = _device_createBindGroup(descriptor.layout._native, JSON.stringify(entries), ...nativeObjects);
        return new GPUBindGroup(native);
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
)JS"
// Split string literal for MSVC 16KB limit (C2026)
R"JS(
class GPUAdapter {
    constructor() { this.features = new Set(_gpu_getFeatures()); this.limits = _gpu_getLimits(); }
    async requestDevice(descriptor) {
        const available = new Set(_gpu_getFeatures());
        const features = new Set(descriptor?.requiredFeatures ?? []);
        for (const feature of features) {
            if (!available.has(feature)) throw new TypeError('Unsupported WebGPU feature: ' + feature);
        }
        if (available.has('core-features-and-limits')) features.add('core-features-and-limits');
        _gpu_requestDevice();
        return new GPUDevice(features);
    }
}

class GPUCanvasContext {
    constructor() {
        this._configured = false;
        this._format = 'bgra8unorm';
    }
    configure(config) {
        this._format = config.format || 'bgra8unorm';
        if (!this._target) this._target = _gpuContext_configure(this._format, this._retain);
        this._texture = null;
        this._configured = true;
    }
    unconfigure() {
        if (this._configured) _gpuContext_unconfigure(this._target);
        this._target = this._texture = null;
        this._configured = false;
    }
    getCurrentTexture() {
        if (!this._configured) throw new Error('WebGPU canvas is not configured');
        const {width, height} = this.canvas;
        if (this._target && this._texture?.width === width && this._texture.height === height)
            return this._texture;
        const native = _gpuContext_getCurrentTexture(this._target, width, height, this._format);
        if (native === null) throw new Error('WebGPU canvas texture unavailable');
        this._texture = new GPUTexture(native, width, height, this._format, true);
        return this._texture;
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
        const native = _offscreen3d_getColorView(this._native);
        if (!native) return null;
        return new GPUTextureView(native);
    }

    // Begin a render pass targeting this offscreen texture
    // Returns a GPURenderPassEncoder
    beginRenderPass(encoder, options = {}) {
        if (!this._native || !encoder._native) return null;
        const clearColor = options.clearColor || [0, 0, 0, 1];
        const loadOp = options.loadOp || 'clear';
        const storeOp = options.storeOp || 'store';

        const passNative = _offscreen3d_beginRenderPass(
            this._native,
            encoder._native,
            clearColor[0], clearColor[1], clearColor[2], clearColor[3],
            loadOp, storeOp
        );

        if (!passNative) return null;
        return new GPURenderPassEncoder(passNative);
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
)JS"
R"JS(
// Three tests texture sources with instanceof even when no video is used.
globalThis.VideoFrame = class VideoFrame {
    constructor() { throw new Error('VideoFrame decoding is unavailable'); }
};

// A browser canvas may request a different resolution from the SDL surface.
const _canvasPrototype = {
    get isConnected() { return this === _surfaceCanvas || _attachedCanvases.has(this); },
    get width() { return this._width ?? _gpu_getCanvasWidth(); },
    set width(value) { this._width = Math.max(1, Math.floor(value)); },
    get height() { return this._height ?? _gpu_getCanvasHeight(); },
    set height(value) { this._height = Math.max(1, Math.floor(value)); },
    get clientWidth() { return window.innerWidth; },
    get clientHeight() { return window.innerHeight; },
    getBoundingClientRect() {
        return {left: 0, top: 0, width: this.clientWidth, height: this.clientHeight,
                right: this.clientWidth, bottom: this.clientHeight, x: 0, y: 0};
    },
    getContext(type, options) {
        if (type !== 'webgpu' || !navigator.gpu) return canvas.getContext.call(this, type, options);
        if (!this._context) {
            this._context = new GPUCanvasContext();
            this._context.canvas = this;
            this._context._retain = true;
        }
        return this._context;
    },
    addEventListener(type, cb) {
        if (type !== 'wheel') return canvas.addEventListener(type, cb);
        // SDL reports wheel steps with positive Y upward. Browser clients
        // expect pixels with positive Y downward.
        this._wheel ??= new Map();
        if (!this._wheel.has(cb)) {
            this._wheel.set(cb, canvas.addEventListener(type, event => {
                event.deltaMode = 0;
                event.deltaX *= 100;
                event.deltaY *= -100;
                cb(event);
            }));
        }
        return this._wheel.get(cb);
    },
    removeEventListener(type, cb) {
        if (type === 'wheel' && this._wheel?.has(cb)) {
            canvas.removeEventListener(type, this._wheel.get(cb));
            this._wheel.delete(cb);
        } else {
            canvas.removeEventListener(type, cb);
        }
    },
    setAttribute(name, value) { this[name] = String(value); },
    remove() { _attachedCanvases.delete(this); },
    getRootNode() { return document; },
    setPointerCapture(id) { this._capture = id; },
    hasPointerCapture(id) { return this._capture === id; },
    releasePointerCapture(id) { if (this._capture === id) delete this._capture; },
    dispatchEvent: canvas.dispatchEvent
};
function _createDocumentCanvas() {
    return Object.assign(Object.create(_canvasPrototype), {style: {}});
}
const _surfaceCanvas = _createDocumentCanvas();
const _attachedCanvases = new Set();
_webgpuContext.canvas = _surfaceCanvas;
globalThis.HTMLImageElement = Image;
globalThis.document = {
    body: { appendChild(element) {
        if (_canvasPrototype.isPrototypeOf(element)) _attachedCanvases.add(element);
        return element;
    }, removeChild(element) {
        if (!_attachedCanvases.delete(element)) throw Error('Canvas is not attached');
        return element;
    } },
    createElement(tag) {
        if (tag.toLowerCase() === 'img') return new Image();
        if (tag.toLowerCase() === 'canvas') return _createDocumentCanvas();
        throw new Error('Unsupported element: ' + tag);
    },
    createElementNS(ns, tag) { return this.createElement(tag); },
    getElementById(id) {
        for (const el of _attachedCanvases) if (el.id === id) return el;
        return id === (_surfaceCanvas.id || 'canvas') ? _surfaceCanvas : null;
    },
    querySelectorAll(selector) {
        return selector === 'canvas' ? [..._attachedCanvases] : [];
    },
    querySelector(selector) {
        if (selector.startsWith('#')) return this.getElementById(selector.slice(1));
        return selector === 'canvas' ? (_attachedCanvases.values().next().value ?? _surfaceCanvas) : null;
    },
    addEventListener: canvas.addEventListener,
    dispatchEvent: canvas.dispatchEvent,
    removeEventListener: canvas.removeEventListener
};
_canvasPrototype.ownerDocument = window.document = document;
// The document has one layout box. Its physical size follows SDL, independent
// of changes to the canvas drawing buffer made inside a resize callback.
globalThis.ResizeObserver = window.ResizeObserver = class ResizeObserver {
    constructor(callback) {
        this._callback = callback;
    }
    observe(target) {
        if (!_canvasPrototype.isPrototypeOf(target)) throw new TypeError('Expected a document canvas');
        if (this._listener) return;
        this._target = target;
        const notify = () => {
            if (this._pending != null) return;
            this._pending = requestAnimationFrame(() => {
                this._pending = null;
                const rect = target.getBoundingClientRect();
                const width = _gpu_getCanvasWidth(), height = _gpu_getCanvasHeight();
                const size = [rect.width, rect.height, width, height].join(',');
                if (size === this._size) return;
                this._size = size;
                const box = [{inlineSize: rect.width, blockSize: rect.height}];
                this._callback([{
                    target, contentRect: rect, contentBoxSize: box, borderBoxSize: box,
                    devicePixelContentBoxSize: [{inlineSize: width, blockSize: height}]
                }], this);
            });
        };
        this._listener = window.addEventListener('resize', notify);
        notify();
    }
    unobserve(target) {
        if (target === this._target) this.disconnect();
    }
    disconnect() {
        if (this._listener) window.removeEventListener('resize', this._listener);
        if (this._pending != null) cancelAnimationFrame(this._pending);
        this._target = this._listener = this._pending = this._size = null;
    }
};
globalThis.self = globalThis;
Object.assign(globalThis, {window, addEventListener: window.addEventListener,
    removeEventListener: window.removeEventListener});
for (const name of ['innerWidth', 'innerHeight', 'devicePixelRatio'])
    Object.defineProperty(globalThis, name, {get: () => window[name]});
Object.assign(globalThis, {GPUShaderStage, GPUBufferUsage, GPUTextureUsage, GPUMapMode});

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

jsengine::Value createGPUTextureViewObject(jsengine::Context& c, WGPUTextureView view, bool ownsView)
{
    if (!view) return c.null();

    auto* info = new GPUTextureViewInfo();
    info->view = view;
    info->ownsView = ownsView;

    auto obj = c.newInstance(gpuTextureViewClassId);
    obj.setPrivateData(info);
    return obj;
}

jsengine::Value createGPURenderPassEncoderObject(jsengine::Context& c, WGPURenderPassEncoder encoder)
{
    if (!encoder) return c.null();

    auto* info = new GPURenderPassEncoderInfo();
    info->encoder = encoder;

    auto obj = c.newInstance(gpuRenderPassEncoderClassId);
    obj.setPrivateData(info);
    return obj;
}

} // namespace mgfx
