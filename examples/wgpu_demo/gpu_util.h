#pragma once

#include "example.h"
#include <initializer_list>
#include <string>

// Small helpers that cut down WebGPU boilerplate for multi-pass examples.
//
// Pipelines created here use *auto layouts*: the bind group layout is derived
// from the bindings each shader actually uses, so a shader must only declare
// bindings it references, and bind groups are created per pipeline.
namespace gpu {

// Fullscreen triangle. uv has its origin at the top-left, matching both
// framebuffer coordinates and texture coordinates of render targets.
inline const char* const kFullscreenVS = R"(
struct VSOut {
    @builtin(position) pos: vec4f,
    @location(0) uv: vec2f,
}
@vertex
fn vs(@builtin(vertex_index) i: u32) -> VSOut {
    let p = vec2f(f32((i << 1u) & 2u), f32(i & 2u));
    var o: VSOut;
    o.pos = vec4f(p * 2.0 - 1.0, 0.0, 1.0);
    o.uv = vec2f(p.x, 1.0 - p.y);
    return o;
}
)";

inline WGPUShaderModule shader(WGPUDevice device, const std::string& code, const char* label) {
    WGPUShaderSourceWGSL wgsl = {};
    wgsl.chain.sType = WGPUSType_ShaderSourceWGSL;
    wgsl.code.data = code.data();
    wgsl.code.length = code.size();
    WGPUShaderModuleDescriptor desc = {};
    desc.nextInChain = &wgsl.chain;
    desc.label = toStringView(label);
    return wgpuDeviceCreateShaderModule(device, &desc);
}

// A 2D texture plus its default view
struct Texture {
    WGPUTexture tex = nullptr;
    WGPUTextureView view = nullptr;
    uint32_t width = 0;
    uint32_t height = 0;

    void create(WGPUDevice device, uint32_t w, uint32_t h, WGPUTextureFormat format,
                WGPUTextureUsage usage = WGPUTextureUsage_RenderAttachment | WGPUTextureUsage_TextureBinding) {
        release();
        WGPUTextureDescriptor desc = {};
        desc.size = {w, h, 1};
        desc.format = format;
        desc.usage = usage;
        desc.dimension = WGPUTextureDimension_2D;
        desc.mipLevelCount = 1;
        desc.sampleCount = 1;
        tex = wgpuDeviceCreateTexture(device, &desc);
        view = wgpuTextureCreateView(tex, nullptr);
        width = w;
        height = h;
    }

    void release() {
        if (view) { wgpuTextureViewRelease(view); view = nullptr; }
        if (tex) { wgpuTextureRelease(tex); tex = nullptr; }
    }
};

inline WGPUBuffer buffer(WGPUDevice device, uint64_t size, WGPUBufferUsage usage) {
    WGPUBufferDescriptor desc = {};
    desc.size = size;
    desc.usage = usage;
    return wgpuDeviceCreateBuffer(device, &desc);
}

inline WGPUBuffer uniformBuffer(WGPUDevice device, uint64_t size) {
    return buffer(device, size, WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst);
}

inline WGPUSampler sampler(WGPUDevice device, WGPUFilterMode filter,
                           WGPUAddressMode address = WGPUAddressMode_ClampToEdge) {
    WGPUSamplerDescriptor desc = {};
    desc.addressModeU = address;
    desc.addressModeV = address;
    desc.addressModeW = address;
    desc.magFilter = filter;
    desc.minFilter = filter;
    desc.maxAnisotropy = 1;
    return wgpuDeviceCreateSampler(device, &desc);
}

// --- Bind groups -----------------------------------------------------------

inline WGPUBindGroupEntry bind(uint32_t binding, WGPUBuffer buf) {
    WGPUBindGroupEntry e = {};
    e.binding = binding;
    e.buffer = buf;
    e.size = WGPU_WHOLE_SIZE;
    return e;
}

inline WGPUBindGroupEntry bind(uint32_t binding, WGPUTextureView view) {
    WGPUBindGroupEntry e = {};
    e.binding = binding;
    e.textureView = view;
    return e;
}

inline WGPUBindGroupEntry bind(uint32_t binding, WGPUSampler samp) {
    WGPUBindGroupEntry e = {};
    e.binding = binding;
    e.sampler = samp;
    return e;
}

inline WGPUBindGroup bindGroup(WGPUDevice device, WGPUBindGroupLayout layout,
                               std::initializer_list<WGPUBindGroupEntry> entries) {
    WGPUBindGroupDescriptor desc = {};
    desc.layout = layout;
    desc.entryCount = entries.size();
    desc.entries = entries.begin();
    return wgpuDeviceCreateBindGroup(device, &desc);
}

// Bind group for group 0 of a pipeline's auto layout
inline WGPUBindGroup bindGroup(WGPUDevice device, WGPURenderPipeline pipeline,
                               std::initializer_list<WGPUBindGroupEntry> entries) {
    WGPUBindGroupLayout layout = wgpuRenderPipelineGetBindGroupLayout(pipeline, 0);
    WGPUBindGroup group = bindGroup(device, layout, entries);
    wgpuBindGroupLayoutRelease(layout);
    return group;
}

inline WGPUBindGroup bindGroup(WGPUDevice device, WGPUComputePipeline pipeline,
                               std::initializer_list<WGPUBindGroupEntry> entries) {
    WGPUBindGroupLayout layout = wgpuComputePipelineGetBindGroupLayout(pipeline, 0);
    WGPUBindGroup group = bindGroup(device, layout, entries);
    wgpuBindGroupLayoutRelease(layout);
    return group;
}

inline void release(WGPUBindGroup& g) { if (g) { wgpuBindGroupRelease(g); g = nullptr; } }
inline void release(WGPURenderPipeline& p) { if (p) { wgpuRenderPipelineRelease(p); p = nullptr; } }
inline void release(WGPUComputePipeline& p) { if (p) { wgpuComputePipelineRelease(p); p = nullptr; } }
inline void release(WGPUBuffer& b) { if (b) { wgpuBufferRelease(b); b = nullptr; } }
inline void release(WGPUSampler& s) { if (s) { wgpuSamplerRelease(s); s = nullptr; } }

// --- Pipelines -------------------------------------------------------------

inline const WGPUBlendState kAdditiveBlend = {
    {WGPUBlendOperation_Add, WGPUBlendFactor_One, WGPUBlendFactor_One},
    {WGPUBlendOperation_Add, WGPUBlendFactor_One, WGPUBlendFactor_One},
};

struct RenderPipelineOptions {
    WGPUTextureFormat format = WGPUTextureFormat_Undefined;       // color target
    const WGPUBlendState* blend = nullptr;
    WGPUTextureFormat depthFormat = WGPUTextureFormat_Undefined;  // optional depth target (Less, write)
    const char* vs = "vs";
    const char* fs = "fs";
};

// Render pipeline with no vertex buffers (geometry comes from vertex_index /
// instance_index) and an auto layout.
inline WGPURenderPipeline renderPipeline(WGPUDevice device, WGPUShaderModule module,
                                         const RenderPipelineOptions& opts) {
    WGPUColorTargetState target = {};
    target.format = opts.format;
    target.blend = opts.blend;
    target.writeMask = WGPUColorWriteMask_All;

    WGPUFragmentState fragment = {};
    fragment.module = module;
    fragment.entryPoint = toStringView(opts.fs);
    fragment.targetCount = 1;
    fragment.targets = &target;

    WGPUDepthStencilState depth = {};
    depth.format = opts.depthFormat;
    depth.depthWriteEnabled = WGPUOptionalBool_True;
    depth.depthCompare = WGPUCompareFunction_Less;

    WGPURenderPipelineDescriptor desc = {};
    desc.vertex.module = module;
    desc.vertex.entryPoint = toStringView(opts.vs);
    desc.primitive.topology = WGPUPrimitiveTopology_TriangleList;
    desc.primitive.cullMode = WGPUCullMode_None;
    desc.fragment = &fragment;
    desc.multisample.count = 1;
    desc.multisample.mask = ~0u;
    if (opts.depthFormat != WGPUTextureFormat_Undefined) desc.depthStencil = &depth;
    return wgpuDeviceCreateRenderPipeline(device, &desc);
}

// Convenience: compile `code`, build a pipeline from it, release the module
inline WGPURenderPipeline renderPipeline(WGPUDevice device, const std::string& code, const char* label,
                                         const RenderPipelineOptions& opts) {
    WGPUShaderModule module = shader(device, code, label);
    WGPURenderPipeline pipeline = renderPipeline(device, module, opts);
    wgpuShaderModuleRelease(module);
    return pipeline;
}

inline WGPUComputePipeline computePipeline(WGPUDevice device, const std::string& code, const char* label,
                                           const char* entry = "main") {
    WGPUShaderModule module = shader(device, code, label);
    WGPUComputePipelineDescriptor desc = {};
    desc.label = toStringView(label);
    desc.compute.module = module;
    desc.compute.entryPoint = toStringView(entry);
    WGPUComputePipeline pipeline = wgpuDeviceCreateComputePipeline(device, &desc);
    wgpuShaderModuleRelease(module);
    return pipeline;
}

// --- Passes ----------------------------------------------------------------

inline WGPURenderPassEncoder beginPass(WGPUCommandEncoder encoder, WGPUTextureView color, bool clear,
                                       WGPUColor clearValue = {0.0, 0.0, 0.0, 0.0},
                                       WGPUTextureView depth = nullptr) {
    WGPURenderPassColorAttachment attachment = {};
    attachment.view = color;
    attachment.depthSlice = WGPU_DEPTH_SLICE_UNDEFINED;
    attachment.loadOp = clear ? WGPULoadOp_Clear : WGPULoadOp_Load;
    attachment.storeOp = WGPUStoreOp_Store;
    attachment.clearValue = clearValue;

    WGPURenderPassDepthStencilAttachment depthAttachment = {};
    depthAttachment.view = depth;
    depthAttachment.depthLoadOp = WGPULoadOp_Clear;
    depthAttachment.depthStoreOp = WGPUStoreOp_Discard;
    depthAttachment.depthClearValue = 1.0f;

    WGPURenderPassDescriptor desc = {};
    desc.colorAttachmentCount = 1;
    desc.colorAttachments = &attachment;
    if (depth) desc.depthStencilAttachment = &depthAttachment;
    return wgpuCommandEncoderBeginRenderPass(encoder, &desc);
}

inline void endPass(WGPURenderPassEncoder pass) {
    wgpuRenderPassEncoderEnd(pass);
    wgpuRenderPassEncoderRelease(pass);
}

// One fullscreen-triangle pass into `target`. Every pixel is overwritten, so
// the previous contents are cleared rather than loaded (cheaper on tilers).
inline void fullscreenPass(WGPUCommandEncoder encoder, WGPUTextureView target,
                           WGPURenderPipeline pipeline, WGPUBindGroup group) {
    WGPURenderPassEncoder pass = beginPass(encoder, target, true);
    wgpuRenderPassEncoderSetPipeline(pass, pipeline);
    wgpuRenderPassEncoderSetBindGroup(pass, 0, group, 0, nullptr);
    wgpuRenderPassEncoderDraw(pass, 3, 1, 0, 0);
    endPass(pass);
}

inline void submit(WGPUQueue queue, WGPUCommandEncoder encoder) {
    WGPUCommandBuffer commands = wgpuCommandEncoderFinish(encoder, nullptr);
    wgpuCommandEncoderRelease(encoder);
    wgpuQueueSubmit(queue, 1, &commands);
    wgpuCommandBufferRelease(commands);
}

}  // namespace gpu
