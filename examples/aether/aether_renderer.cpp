#include "aether_renderer.h"

#include "aether_timeline.h"

#include <SDL3/SDL_log.h>

#include <algorithm>
#include <cstring>
#include <initializer_list>
#include <vector>

namespace aether {

namespace {

WGPUStringView sv(const char* s) {
    WGPUStringView view = {};
    view.data = s;
    view.length = std::strlen(s);
    return view;
}

constexpr WGPUTextureFormat kHdrFormat = WGPUTextureFormat_RGBA16Float;
constexpr WGPUTextureFormat kOutputFormat = WGPUTextureFormat_RGBA8Unorm;

template <typename T, typename F>
void release(T& handle, F fn) {
    if (handle) fn(handle);
    handle = nullptr;
}

} // namespace

Renderer::Renderer(WGPUDevice device, WGPUQueue queue) : device_(device), queue_(queue) {}

Renderer::~Renderer() {
    releaseTargets();
    release(evolveGroup_, wgpuBindGroupRelease);
    release(matterGroup_, wgpuBindGroupRelease);
    release(skyGroup_, wgpuBindGroupRelease);
    release(evolve_, wgpuComputePipelineRelease);
    release(matter_, wgpuRenderPipelineRelease);
    release(sky_, wgpuRenderPipelineRelease);
    release(down_, wgpuRenderPipelineRelease);
    release(up_, wgpuRenderPipelineRelease);
    release(finish_, wgpuRenderPipelineRelease);
    release(grains_, wgpuBufferRelease);
    release(springs_, wgpuBufferRelease);
    release(params_, wgpuBufferRelease);
    release(sampler_, wgpuSamplerRelease);
    release(module_, wgpuShaderModuleRelease);
}

bool Renderer::init(const std::string& wgsl) {
    WGPUShaderSourceWGSL source = {};
    source.chain.sType = WGPUSType_ShaderSourceWGSL;
    source.code.data = wgsl.data();
    source.code.length = wgsl.size();
    WGPUShaderModuleDescriptor moduleDesc = {};
    moduleDesc.nextInChain = &source.chain;
    moduleDesc.label = sv("Aether");
    module_ = wgpuDeviceCreateShaderModule(device_, &moduleDesc);
    if (!module_) return false;

    WGPUComputePipelineDescriptor computeDesc = {};
    computeDesc.label = sv("Choreography");
    computeDesc.compute.module = module_;
    computeDesc.compute.entryPoint = sv("evolve");
    WGPUComputePipeline evolve = wgpuDeviceCreateComputePipeline(device_, &computeDesc);

    auto pipeline = [&](const char* vertex, const char* fragment, WGPUTextureFormat format, bool additive,
                        WGPUPrimitiveTopology topology = WGPUPrimitiveTopology_TriangleList) {
        WGPUBlendState blend = {};
        blend.color = {WGPUBlendOperation_Add, WGPUBlendFactor_One, WGPUBlendFactor_One};
        blend.alpha = {WGPUBlendOperation_Add, WGPUBlendFactor_Zero, WGPUBlendFactor_One};
        WGPUColorTargetState target = {};
        target.format = format;
        target.blend = additive ? &blend : nullptr;
        target.writeMask = WGPUColorWriteMask_All;
        WGPUFragmentState fs = {};
        fs.module = module_;
        fs.entryPoint = sv(fragment);
        fs.targetCount = 1;
        fs.targets = &target;
        WGPURenderPipelineDescriptor desc = {};
        desc.label = sv(fragment);
        desc.vertex.module = module_;
        desc.vertex.entryPoint = sv(vertex);
        desc.fragment = &fs;
        desc.primitive.topology = topology;
        desc.primitive.cullMode = WGPUCullMode_None;
        desc.multisample.count = 1;
        desc.multisample.mask = 0xFFFFFFFF;
        return wgpuDeviceCreateRenderPipeline(device_, &desc);
    };
    matter_ = pipeline("grainVertex", "grainFragment", kHdrFormat, true, WGPUPrimitiveTopology_TriangleStrip);
    sky_ = pipeline("fullscreen", "sky", kHdrFormat, false);
    down_ = pipeline("fullscreen", "down", kHdrFormat, false);
    up_ = pipeline("fullscreen", "up", kHdrFormat, true);
    finish_ = pipeline("fullscreen", "finish", kOutputFormat, false);
    if (!evolve || !matter_ || !sky_ || !down_ || !up_ || !finish_) {
        SDL_Log("Aether: failed to create pipelines");
        if (evolve) wgpuComputePipelineRelease(evolve);
        return false;
    }

    auto buffer = [&](uint64_t size, WGPUBufferUsage usage, const char* label) {
        WGPUBufferDescriptor desc = {};
        desc.size = size;
        desc.usage = usage;
        desc.label = sv(label);
        return wgpuDeviceCreateBuffer(device_, &desc);
    };
    grains_ = buffer(uint64_t(kCount) * 32, WGPUBufferUsage_Storage, "Grains");
    springs_ = buffer(uint64_t(kCount) * 32, WGPUBufferUsage_Storage, "Springs");
    params_ = buffer(sizeof(Params), WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst, "Params");
    if (!grains_ || !springs_ || !params_) {
        SDL_Log("Aether: not enough GPU memory for the particles");
        wgpuComputePipelineRelease(evolve);
        return false;
    }

    WGPUSamplerDescriptor samplerDesc = {};
    samplerDesc.addressModeU = WGPUAddressMode_ClampToEdge;
    samplerDesc.addressModeV = WGPUAddressMode_ClampToEdge;
    samplerDesc.addressModeW = WGPUAddressMode_ClampToEdge;
    samplerDesc.magFilter = WGPUFilterMode_Linear;
    samplerDesc.minFilter = WGPUFilterMode_Linear;
    samplerDesc.mipmapFilter = WGPUMipmapFilterMode_Nearest;
    samplerDesc.maxAnisotropy = 1;
    samplerDesc.lodMaxClamp = 32.f;
    sampler_ = wgpuDeviceCreateSampler(device_, &samplerDesc);

    auto bufferEntry = [](uint32_t binding, WGPUBuffer b, uint64_t size) {
        WGPUBindGroupEntry e = {};
        e.binding = binding;
        e.buffer = b;
        e.size = size;
        return e;
    };
    {
        WGPUBindGroupEntry entries[] = {bufferEntry(0, grains_, uint64_t(kCount) * 32),
                                        bufferEntry(1, springs_, uint64_t(kCount) * 32),
                                        bufferEntry(2, params_, sizeof(Params))};
        WGPUBindGroupLayout layout = wgpuComputePipelineGetBindGroupLayout(evolve, 0);
        WGPUBindGroupDescriptor desc = {};
        desc.layout = layout;
        desc.entryCount = 3;
        desc.entries = entries;
        evolveGroup_ = wgpuDeviceCreateBindGroup(device_, &desc);
        wgpuBindGroupLayoutRelease(layout);
    }
    {
        WGPUBindGroupEntry entries[] = {bufferEntry(2, params_, sizeof(Params)),
                                        bufferEntry(3, grains_, uint64_t(kCount) * 32)};
        WGPUBindGroupLayout layout = wgpuRenderPipelineGetBindGroupLayout(matter_, 0);
        WGPUBindGroupDescriptor desc = {};
        desc.layout = layout;
        desc.entryCount = 2;
        desc.entries = entries;
        matterGroup_ = wgpuDeviceCreateBindGroup(device_, &desc);
        wgpuBindGroupLayoutRelease(layout);
    }
    {
        WGPUBindGroupEntry entries[] = {bufferEntry(2, params_, sizeof(Params))};
        WGPUBindGroupLayout layout = wgpuRenderPipelineGetBindGroupLayout(sky_, 0);
        WGPUBindGroupDescriptor desc = {};
        desc.layout = layout;
        desc.entryCount = 1;
        desc.entries = entries;
        skyGroup_ = wgpuDeviceCreateBindGroup(device_, &desc);
        wgpuBindGroupLayoutRelease(layout);
    }
    evolve_ = evolve;
    return true;
}

void Renderer::releaseTargets() {
    for (auto& g : downGroups_) release(g, wgpuBindGroupRelease);
    for (auto& g : upGroups_) release(g, wgpuBindGroupRelease);
    release(finishGroup_, wgpuBindGroupRelease);
    auto drop = [](Target& t) {
        release(t.view, wgpuTextureViewRelease);
        if (t.texture) {
            wgpuTextureDestroy(t.texture);
            wgpuTextureRelease(t.texture);
        }
        t.texture = nullptr;
    };
    drop(hdr_);
    drop(nebula_);
    drop(output_);
    for (auto& t : glow_) drop(t);
}

void Renderer::resize(int width, int height) {
    releaseTargets();
    width_ = width;
    height_ = height;
    auto make = [&](int scale, WGPUTextureFormat format, WGPUTextureUsage extra, const char* label) {
        WGPUTextureDescriptor desc = {};
        desc.label = sv(label);
        desc.size = {uint32_t(std::max(1, width / scale)), uint32_t(std::max(1, height / scale)), 1};
        desc.format = format;
        desc.dimension = WGPUTextureDimension_2D;
        desc.mipLevelCount = 1;
        desc.sampleCount = 1;
        desc.usage = WGPUTextureUsage_RenderAttachment | WGPUTextureUsage_TextureBinding | extra;
        Target t;
        t.texture = wgpuDeviceCreateTexture(device_, &desc);
        t.view = wgpuTextureCreateView(t.texture, nullptr);
        return t;
    };
    hdr_ = make(1, kHdrFormat, WGPUTextureUsage_None, "Matter");
    nebula_ = make(4, kHdrFormat, WGPUTextureUsage_None, "Atmosphere");
    for (int i = 0; i < kGlowLevels; ++i) glow_[size_t(i)] = make(2 << i, kHdrFormat, WGPUTextureUsage_None, "Bloom");
    output_ = make(1, kOutputFormat, WGPUTextureUsage_CopySrc, "Aether Output");

    auto textureGroup = [&](WGPURenderPipeline pipeline, std::initializer_list<WGPUTextureView> views, bool params) {
        std::vector<WGPUBindGroupEntry> entries;
        uint32_t binding = 4;
        for (auto view : views) {
            WGPUBindGroupEntry e = {};
            e.binding = binding++;
            e.textureView = view;
            entries.push_back(e);
        }
        WGPUBindGroupEntry s = {};
        s.binding = 7;
        s.sampler = sampler_;
        entries.push_back(s);
        if (params) {
            WGPUBindGroupEntry p = {};
            p.binding = 2;
            p.buffer = params_;
            p.size = sizeof(Params);
            entries.push_back(p);
        }
        WGPUBindGroupLayout layout = wgpuRenderPipelineGetBindGroupLayout(pipeline, 0);
        WGPUBindGroupDescriptor desc = {};
        desc.layout = layout;
        desc.entryCount = entries.size();
        desc.entries = entries.data();
        WGPUBindGroup group = wgpuDeviceCreateBindGroup(device_, &desc);
        wgpuBindGroupLayoutRelease(layout);
        return group;
    };
    for (size_t i = 0; i < kGlowLevels; ++i) {
        downGroups_[i] = textureGroup(down_, {i == 0 ? hdr_.view : glow_[i - 1].view}, false);
        upGroups_[i] = textureGroup(up_, {glow_[i].view}, false);
    }
    finishGroup_ = textureGroup(finish_, {hdr_.view, glow_[0].view, nebula_.view}, true);
}

WGPUTexture Renderer::render(double time, const float view[4], const float hand[4], int width, int height) {
    if (!valid() || width <= 0 || height <= 0) return nullptr;
    if (width != width_ || height != height_) resize(width, height);

    Params params;
    const auto stage = Cycle::stage(time);
    params.stage[0] = stage.from;
    params.stage[1] = stage.to;
    params.stage[2] = stage.fraction;
    params.stage[3] = stage.time;
    params.screen[0] = float(width);
    params.screen[1] = float(height);
    params.screen[2] = float(width) / float(height);
    params.screen[3] = float(height) / 1080.f;
    std::memcpy(params.view, view, sizeof(params.view));
    std::memcpy(params.hand, hand, sizeof(params.hand));
    wgpuQueueWriteBuffer(queue_, params_, 0, &params, sizeof(params));

    WGPUCommandEncoder encoder = wgpuDeviceCreateCommandEncoder(device_, nullptr);

    WGPUComputePassEncoder cs = wgpuCommandEncoderBeginComputePass(encoder, nullptr);
    wgpuComputePassEncoderSetPipeline(cs, evolve_);
    wgpuComputePassEncoderSetBindGroup(cs, 0, evolveGroup_, 0, nullptr);
    wgpuComputePassEncoderDispatchWorkgroups(cs, kCount / 256, 1, 1);
    wgpuComputePassEncoderEnd(cs);
    wgpuComputePassEncoderRelease(cs);

    auto pass = [&](WGPURenderPipeline pipeline, WGPUTextureView target, WGPUBindGroup group, bool load,
                    uint32_t vertices, uint32_t instances) {
        WGPURenderPassColorAttachment color = {};
        color.view = target;
        color.depthSlice = WGPU_DEPTH_SLICE_UNDEFINED;
        color.loadOp = load ? WGPULoadOp_Load : WGPULoadOp_Clear;
        color.storeOp = WGPUStoreOp_Store;
        color.clearValue = {0, 0, 0, 0};
        WGPURenderPassDescriptor desc = {};
        desc.colorAttachmentCount = 1;
        desc.colorAttachments = &color;
        WGPURenderPassEncoder enc = wgpuCommandEncoderBeginRenderPass(encoder, &desc);
        wgpuRenderPassEncoderSetPipeline(enc, pipeline);
        wgpuRenderPassEncoderSetBindGroup(enc, 0, group, 0, nullptr);
        wgpuRenderPassEncoderDraw(enc, vertices, instances, 0, 0);
        wgpuRenderPassEncoderEnd(enc);
        wgpuRenderPassEncoderRelease(enc);
    };
    pass(matter_, hdr_.view, matterGroup_, false, 4, kCount);
    pass(sky_, nebula_.view, skyGroup_, false, 3, 1);
    for (size_t i = 0; i < kGlowLevels; ++i) pass(down_, glow_[i].view, downGroups_[i], false, 3, 1);
    for (size_t i = kGlowLevels - 1; i >= 1; --i) pass(up_, glow_[i - 1].view, upGroups_[i], true, 3, 1);
    pass(finish_, output_.view, finishGroup_, false, 3, 1);

    WGPUCommandBuffer commands = wgpuCommandEncoderFinish(encoder, nullptr);
    wgpuQueueSubmit(queue_, 1, &commands);
    wgpuCommandBufferRelease(commands);
    wgpuCommandEncoderRelease(encoder);
    return output_.texture;
}

} // namespace aether
