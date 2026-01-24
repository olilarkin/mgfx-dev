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
#include "mgfx_log.h"

#include <choc/javascript/choc_javascript_QuickJS.h>
#include <iostream>
#include <string>

namespace mgfx {

namespace {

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
    return WGPULoadOp_Clear;
}

WGPUStoreOp stringToStoreOp(const std::string& op)
{
    if (op == "store") return WGPUStoreOp_Store;
    if (op == "discard") return WGPUStoreOp_Discard;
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

void registerWebGPUBindings(choc::javascript::Context& jsContext,
                            Window* window,
                            WebGPURegistry& registry)
{
    // ==========================================================================
    // Native binding functions (prefixed with _gpu_)
    // These are called from the JavaScript preamble wrappers
    // ==========================================================================

    // ---- Adapter/Device ----

    // _gpu_requestAdapter() -> always returns 1 (pass-through to shared device)
    jsContext.registerFunction("_gpu_requestAdapter", [](choc::javascript::ArgumentList) {
        return choc::value::createInt32(1);
    });

    // _gpu_requestDevice() -> always returns 1 (pass-through to shared device)
    jsContext.registerFunction("_gpu_requestDevice", [](choc::javascript::ArgumentList) {
        return choc::value::createInt32(1);
    });

    // ---- Shader Module ----

    // _device_createShaderModule(wgslCode) -> shader ID
    jsContext.registerFunction("_device_createShaderModule",
        [window, &registry](choc::javascript::ArgumentList args) {
            if (!window) return choc::value::createInt32(-1);

            auto code = args.get<std::string>(0, "");
            if (code.empty()) {
                log::error("createShaderModule: empty shader code");
                return choc::value::createInt32(-1);
            }

            WGPUDevice device = window->device();
            if (!device) return choc::value::createInt32(-1);

            // Create WGSL shader descriptor
            WGPUShaderSourceWGSL wgslSource{};
            wgslSource.chain.sType = WGPUSType_ShaderSourceWGSL;
            wgslSource.code = {code.c_str(), code.size()};

            WGPUShaderModuleDescriptor desc{};
            desc.nextInChain = &wgslSource.chain;

            WGPUShaderModule module = wgpuDeviceCreateShaderModule(device, &desc);
            if (!module) {
                log::error("Failed to create shader module");
                return choc::value::createInt32(-1);
            }

            int id = registry.nextId++;
            registry.shaderModules[id] = module;
            return choc::value::createInt32(id);
        });

    // ---- Render Pipeline ----

    // _device_createRenderPipeline(vertexModuleId, vertexEntry, fragmentModuleId, fragmentEntry, format)
    jsContext.registerFunction("_device_createRenderPipeline",
        [window, &registry](choc::javascript::ArgumentList args) {
            if (!window) return choc::value::createInt32(-1);

            int vsId = args.get<int>(0, -1);
            auto vsEntry = args.get<std::string>(1, "main");
            int fsId = args.get<int>(2, -1);
            auto fsEntry = args.get<std::string>(3, "main");
            auto formatStr = args.get<std::string>(4, "bgra8unorm");

            if (vsId < 0 || fsId < 0) {
                log::error("createRenderPipeline: invalid shader module IDs");
                return choc::value::createInt32(-1);
            }

            auto vsIt = registry.shaderModules.find(vsId);
            auto fsIt = registry.shaderModules.find(fsId);
            if (vsIt == registry.shaderModules.end() || fsIt == registry.shaderModules.end()) {
                log::error("createRenderPipeline: shader module not found");
                return choc::value::createInt32(-1);
            }

            WGPUDevice device = window->device();
            if (!device) return choc::value::createInt32(-1);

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
                return choc::value::createInt32(-1);
            }

            int id = registry.nextId++;
            registry.renderPipelines[id] = pipeline;
            return choc::value::createInt32(id);
        });

    // ---- Command Encoder ----

    // _device_createCommandEncoder() -> encoder ID
    jsContext.registerFunction("_device_createCommandEncoder",
        [window, &registry](choc::javascript::ArgumentList) {
            if (!window) return choc::value::createInt32(-1);

            WGPUDevice device = window->device();
            if (!device) return choc::value::createInt32(-1);

            WGPUCommandEncoderDescriptor desc{};
            WGPUCommandEncoder encoder = wgpuDeviceCreateCommandEncoder(device, &desc);
            if (!encoder) return choc::value::createInt32(-1);

            int id = registry.nextId++;
            registry.commandEncoders[id] = encoder;
            return choc::value::createInt32(id);
        });

    // _encoder_beginRenderPass(encoderId, viewId, clearR, clearG, clearB, clearA, loadOp, storeOp)
    jsContext.registerFunction("_encoder_beginRenderPass",
        [&registry](choc::javascript::ArgumentList args) {
            int encoderId = args.get<int>(0, -1);
            int viewId = args.get<int>(1, -1);
            double clearR = args.get<double>(2, 0.0);
            double clearG = args.get<double>(3, 0.0);
            double clearB = args.get<double>(4, 0.0);
            double clearA = args.get<double>(5, 1.0);
            auto loadOpStr = args.get<std::string>(6, "clear");
            auto storeOpStr = args.get<std::string>(7, "store");

            auto encIt = registry.commandEncoders.find(encoderId);
            if (encIt == registry.commandEncoders.end()) {
                log::error("beginRenderPass: encoder not found");
                return choc::value::createInt32(-1);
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
                return choc::value::createInt32(-1);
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
            if (!pass) return choc::value::createInt32(-1);

            int id = registry.nextId++;
            registry.renderPassEncoders[id] = pass;
            return choc::value::createInt32(id);
        });

    // _pass_setPipeline(passId, pipelineId)
    jsContext.registerFunction("_pass_setPipeline",
        [&registry](choc::javascript::ArgumentList args) {
            int passId = args.get<int>(0, -1);
            int pipelineId = args.get<int>(1, -1);

            auto passIt = registry.renderPassEncoders.find(passId);
            auto pipeIt = registry.renderPipelines.find(pipelineId);

            if (passIt == registry.renderPassEncoders.end() ||
                pipeIt == registry.renderPipelines.end()) {
                return choc::value::Value();
            }

            wgpuRenderPassEncoderSetPipeline(passIt->second, pipeIt->second);
            return choc::value::Value();
        });

    // _pass_draw(passId, vertexCount, instanceCount, firstVertex, firstInstance)
    jsContext.registerFunction("_pass_draw",
        [&registry](choc::javascript::ArgumentList args) {
            int passId = args.get<int>(0, -1);
            int vertexCount = args.get<int>(1, 3);
            int instanceCount = args.get<int>(2, 1);
            int firstVertex = args.get<int>(3, 0);
            int firstInstance = args.get<int>(4, 0);

            auto passIt = registry.renderPassEncoders.find(passId);
            if (passIt == registry.renderPassEncoders.end()) {
                return choc::value::Value();
            }

            wgpuRenderPassEncoderDraw(passIt->second, vertexCount, instanceCount,
                                       firstVertex, firstInstance);
            return choc::value::Value();
        });

    // _pass_end(passId)
    jsContext.registerFunction("_pass_end",
        [&registry](choc::javascript::ArgumentList args) {
            int passId = args.get<int>(0, -1);

            auto passIt = registry.renderPassEncoders.find(passId);
            if (passIt == registry.renderPassEncoders.end()) {
                return choc::value::Value();
            }

            wgpuRenderPassEncoderEnd(passIt->second);
            wgpuRenderPassEncoderRelease(passIt->second);
            registry.renderPassEncoders.erase(passIt);
            return choc::value::Value();
        });

    // _encoder_finish(encoderId) -> command buffer ID
    jsContext.registerFunction("_encoder_finish",
        [&registry](choc::javascript::ArgumentList args) {
            int encoderId = args.get<int>(0, -1);

            auto encIt = registry.commandEncoders.find(encoderId);
            if (encIt == registry.commandEncoders.end()) {
                return choc::value::createInt32(-1);
            }

            WGPUCommandBufferDescriptor desc{};
            WGPUCommandBuffer cmdBuffer = wgpuCommandEncoderFinish(encIt->second, &desc);

            // Release encoder after finish
            wgpuCommandEncoderRelease(encIt->second);
            registry.commandEncoders.erase(encIt);

            if (!cmdBuffer) return choc::value::createInt32(-1);

            int id = registry.nextId++;
            registry.commandBuffers[id] = cmdBuffer;
            return choc::value::createInt32(id);
        });

    // ---- Queue ----

    // _queue_submit(commandBufferIds...) - submits one or more command buffers
    jsContext.registerFunction("_queue_submit",
        [window, &registry](choc::javascript::ArgumentList args) {
            if (!window) return choc::value::Value();

            WGPUQueue queue = window->queue();
            if (!queue) return choc::value::Value();

            std::vector<WGPUCommandBuffer> buffers;
            for (size_t i = 0; i < args.size(); ++i) {
                int id = args.get<int>(static_cast<int>(i), -1);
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
                int id = args.get<int>(static_cast<int>(i), -1);
                auto it = registry.commandBuffers.find(id);
                if (it != registry.commandBuffers.end()) {
                    if (it->second) wgpuCommandBufferRelease(it->second);
                    registry.commandBuffers.erase(it);
                }
            }

            return choc::value::Value();
        });

    // ---- Canvas Context ----

    // _gpuContext_configure(format) - configures the canvas context
    jsContext.registerFunction("_gpuContext_configure",
        [&registry](choc::javascript::ArgumentList args) {
            auto formatStr = args.get<std::string>(0, "bgra8unorm");
            registry.configuredFormat = stringToTextureFormat(formatStr);
            registry.contextConfigured = true;  // Mark WebGPU mode as active
            return choc::value::Value();
        });

    // _gpuContext_getCurrentTexture() -> returns 0 (special marker for surface texture)
    jsContext.registerFunction("_gpuContext_getCurrentTexture",
        [window, &registry](choc::javascript::ArgumentList) {
            // Update current surface texture
            if (window) {
                updateCurrentSurfaceTexture(registry, window->surface());
            }
            // Return 0 as special marker for surface texture
            return choc::value::createInt32(0);
        });

    // _texture_createView(textureId) -> view ID
    jsContext.registerFunction("_texture_createView",
        [window, &registry](choc::javascript::ArgumentList args) {
            int textureId = args.get<int>(0, -1);

            WGPUTexture texture = nullptr;
            if (textureId == 0) {
                // Surface texture
                texture = registry.currentSurfaceTexture;
            }
            // TODO: Add support for user-created textures

            if (!texture) {
                return choc::value::createInt32(-1);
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
            if (!view) return choc::value::createInt32(-1);

            // For surface texture, store in special slot and return 0
            if (textureId == 0) {
                if (registry.currentSurfaceTextureView) {
                    wgpuTextureViewRelease(registry.currentSurfaceTextureView);
                }
                registry.currentSurfaceTextureView = view;
                return choc::value::createInt32(0);
            }

            int id = registry.nextId++;
            registry.textureViews[id] = view;
            return choc::value::createInt32(id);
        });

    // ---- Window dimensions ----

    // _gpu_getCanvasWidth() -> width
    jsContext.registerFunction("_gpu_getCanvasWidth",
        [window](choc::javascript::ArgumentList) {
            return choc::value::createInt32(window ? window->pixelWidth() : 800);
        });

    // _gpu_getCanvasHeight() -> height
    jsContext.registerFunction("_gpu_getCanvasHeight",
        [window](choc::javascript::ArgumentList) {
            return choc::value::createInt32(window ? window->pixelHeight() : 600);
        });

    // _gpu_getSurfaceFormat() -> format string
    jsContext.registerFunction("_gpu_getSurfaceFormat",
        [window](choc::javascript::ArgumentList) {
            if (!window) return choc::value::createString("bgra8unorm");
            WGPUTextureFormat format = window->surfaceFormat();
            switch (format) {
                case WGPUTextureFormat_BGRA8Unorm: return choc::value::createString("bgra8unorm");
                case WGPUTextureFormat_RGBA8Unorm: return choc::value::createString("rgba8unorm");
                case WGPUTextureFormat_BGRA8UnormSrgb: return choc::value::createString("bgra8unorm-srgb");
                case WGPUTextureFormat_RGBA8UnormSrgb: return choc::value::createString("rgba8unorm-srgb");
                default: return choc::value::createString("bgra8unorm");
            }
        });
}

void injectWebGPUPreamble(choc::javascript::Context& jsContext)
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
    constructor(id, width, height) {
        this._id = id;
        this.width = width;
        this.height = height;
    }
    createView(descriptor) {
        const viewId = _texture_createView(this._id);
        return new GPUTextureView(viewId);
    }
    destroy() {
        // Surface textures shouldn't be destroyed by user code
    }
}

class GPURenderPassEncoder {
    constructor(id) {
        this._id = id;
    }
    setPipeline(pipeline) {
        _pass_setPipeline(this._id, pipeline._id);
    }
    draw(vertexCount, instanceCount = 1, firstVertex = 0, firstInstance = 0) {
        _pass_draw(this._id, vertexCount, instanceCount, firstVertex, firstInstance);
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
        const colorAtt = descriptor.colorAttachments[0];
        const view = colorAtt.view;
        const clearValue = colorAtt.clearValue || { r: 0, g: 0, b: 0, a: 1 };
        const loadOp = colorAtt.loadOp || 'clear';
        const storeOp = colorAtt.storeOp || 'store';

        const passId = _encoder_beginRenderPass(
            this._id,
            view._id,
            clearValue.r, clearValue.g, clearValue.b, clearValue.a,
            loadOp, storeOp
        );
        return new GPURenderPassEncoder(passId);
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
    writeBuffer(buffer, bufferOffset, data, dataOffset, size) {
        // TODO: Implement buffer writes
        console.warn('queue.writeBuffer not yet implemented');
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

        const id = _device_createRenderPipeline(
            vertex.module._id,
            vertex.entryPoint || 'main',
            fragment.module._id,
            fragment.entryPoint || 'main',
            format
        );
        return new GPURenderPipeline(id);
    }
    createCommandEncoder(descriptor) {
        const id = _device_createCommandEncoder();
        return new GPUCommandEncoder(id);
    }
    createBuffer(descriptor) {
        // TODO: Implement buffer creation
        console.warn('device.createBuffer not yet implemented');
        return null;
    }
    createBindGroup(descriptor) {
        // TODO: Implement bind group creation
        console.warn('device.createBindGroup not yet implemented');
        return null;
    }
    createBindGroupLayout(descriptor) {
        // TODO: Implement bind group layout creation
        console.warn('device.createBindGroupLayout not yet implemented');
        return null;
    }
    createPipelineLayout(descriptor) {
        // TODO: Implement pipeline layout creation
        console.warn('device.createPipelineLayout not yet implemented');
        return null;
    }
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
    }
    configure(config) {
        const format = config.format || 'bgra8unorm';
        _gpuContext_configure(format);
        this._configured = true;
    }
    getCurrentTexture() {
        const textureId = _gpuContext_getCurrentTexture();
        return new GPUTexture(textureId, _gpu_getCanvasWidth(), _gpu_getCanvasHeight());
    }
    getPreferredFormat() {
        return _gpu_getSurfaceFormat();
    }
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
        jsContext.run(preamble);
    } catch (const std::exception& e) {
        log::error("Failed to inject WebGPU preamble: {}", e.what());
    }
}

} // namespace mgfx
