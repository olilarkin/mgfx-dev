#include "mgfx_postprocess.h"
#include <algorithm>
#include <cstring>
#include <cstdio>

namespace mgfx {

namespace {

// Helper to convert C string to WGPUStringView
inline WGPUStringView toStringView(const char* str) {
    WGPUStringView sv;
    sv.data = str;
    sv.length = strlen(str);
    return sv;
}

// Simple blit shader - samples input and writes to output
const char* kBlitShader = R"(
@group(0) @binding(0) var inputTexture: texture_2d<f32>;
@group(0) @binding(1) var inputSampler: sampler;

struct VertexOutput {
    @builtin(position) position: vec4f,
    @location(0) uv: vec2f,
}

// Full-screen triangle (covers [-1,1] clip space with a single triangle)
@vertex
fn vs_main(@builtin(vertex_index) vertexIndex: u32) -> VertexOutput {
    var pos = array<vec2f, 3>(
        vec2f(-1.0, -1.0),
        vec2f(3.0, -1.0),
        vec2f(-1.0, 3.0)
    );
    var uv = array<vec2f, 3>(
        vec2f(0.0, 1.0),
        vec2f(2.0, 1.0),
        vec2f(0.0, -1.0)
    );
    var out: VertexOutput;
    out.position = vec4f(pos[vertexIndex], 0.0, 1.0);
    out.uv = uv[vertexIndex];
    return out;
}

@fragment
fn fs_main(@location(0) uv: vec2f) -> @location(0) vec4f {
    return textureSample(inputTexture, inputSampler, uv);
}
)";

} // anonymous namespace

// ─────────────────────────────────────────────────────────────────────────────
// PostProcessEffect base implementation
// ─────────────────────────────────────────────────────────────────────────────

void PostProcessEffect::setFloat(const std::string& /*name*/, float /*value*/) {
    // Override in derived classes
}

void PostProcessEffect::setInt(const std::string& /*name*/, int /*value*/) {
    // Override in derived classes
}

void PostProcessEffect::setVec2(const std::string& /*name*/, float /*x*/, float /*y*/) {
    // Override in derived classes
}

void PostProcessEffect::setVec3(const std::string& /*name*/, float /*x*/, float /*y*/, float /*z*/) {
    // Override in derived classes
}

void PostProcessEffect::setVec4(const std::string& /*name*/, float /*x*/, float /*y*/, float /*z*/, float /*w*/) {
    // Override in derived classes
}

WGPURenderPipeline PostProcessEffect::createFullscreenPipeline(
    WGPUDevice device,
    WGPUShaderModule shaderModule,
    WGPUBindGroupLayout bindGroupLayout,
    WGPUTextureFormat outputFormat)
{
    WGPUPipelineLayoutDescriptor pipelineLayoutDesc = {};
    pipelineLayoutDesc.bindGroupLayoutCount = 1;
    pipelineLayoutDesc.bindGroupLayouts = &bindGroupLayout;
    WGPUPipelineLayout pipelineLayout = wgpuDeviceCreatePipelineLayout(device, &pipelineLayoutDesc);

    WGPUColorTargetState colorTarget = {};
    colorTarget.format = outputFormat;
    colorTarget.writeMask = WGPUColorWriteMask_All;

    WGPUFragmentState fragment = {};
    fragment.module = shaderModule;
    fragment.entryPoint = toStringView("fs_main");
    fragment.targetCount = 1;
    fragment.targets = &colorTarget;

    WGPURenderPipelineDescriptor pipelineDesc = {};
    pipelineDesc.layout = pipelineLayout;
    pipelineDesc.vertex.module = shaderModule;
    pipelineDesc.vertex.entryPoint = toStringView("vs_main");
    pipelineDesc.primitive.topology = WGPUPrimitiveTopology_TriangleList;
    pipelineDesc.fragment = &fragment;
    pipelineDesc.multisample.count = 1;
    pipelineDesc.multisample.mask = ~0u;

    WGPURenderPipeline pipeline = wgpuDeviceCreateRenderPipeline(device, &pipelineDesc);
    wgpuPipelineLayoutRelease(pipelineLayout);

    return pipeline;
}

WGPUSampler PostProcessEffect::createLinearSampler(WGPUDevice device) {
    WGPUSamplerDescriptor samplerDesc = {};
    samplerDesc.addressModeU = WGPUAddressMode_ClampToEdge;
    samplerDesc.addressModeV = WGPUAddressMode_ClampToEdge;
    samplerDesc.magFilter = WGPUFilterMode_Linear;
    samplerDesc.minFilter = WGPUFilterMode_Linear;
    samplerDesc.maxAnisotropy = 1;
    return wgpuDeviceCreateSampler(device, &samplerDesc);
}

// ─────────────────────────────────────────────────────────────────────────────
// PostProcessPipeline implementation
// ─────────────────────────────────────────────────────────────────────────────

std::unique_ptr<PostProcessPipeline> PostProcessPipeline::Create(
    WGPUDevice device,
    WGPUQueue queue,
    int width,
    int height,
    WGPUTextureFormat format)
{
    return Create(device, queue, width, height, format, format);
}

std::unique_ptr<PostProcessPipeline> PostProcessPipeline::Create(
    WGPUDevice device, WGPUQueue queue, int width, int height,
    WGPUTextureFormat format, WGPUTextureFormat outputFormat)
{
    auto pipeline = std::unique_ptr<PostProcessPipeline>(
        new PostProcessPipeline(device, queue, width, height, format));
    if (!pipeline->initialize(outputFormat)) {
        return nullptr;
    }
    return pipeline;
}

PostProcessPipeline::PostProcessPipeline(WGPUDevice device, WGPUQueue queue,
                                         int width, int height, WGPUTextureFormat format)
    : device_(device)
    , queue_(queue)
    , width_(width)
    , height_(height)
    , format_(format)
{
}

PostProcessPipeline::~PostProcessPipeline() {
    releaseBlitPipeline();
    releaseTextures();
}

bool PostProcessPipeline::initialize(WGPUTextureFormat outputFormat) {
    if (!createTextures(false)) return false;
    if (!createBlitPipeline(outputFormat)) return false;
    return true;
}

bool PostProcessPipeline::createTextures(bool needIntermediates) {
    WGPUTextureDescriptor texDesc = {};
    texDesc.size = {static_cast<uint32_t>(width_), static_cast<uint32_t>(height_), 1};
    texDesc.format = format_;
    texDesc.usage = WGPUTextureUsage_RenderAttachment |
                    WGPUTextureUsage_TextureBinding |
                    WGPUTextureUsage_CopySrc |
                    WGPUTextureUsage_CopyDst;
    texDesc.dimension = WGPUTextureDimension_2D;
    texDesc.mipLevelCount = 1;
    texDesc.sampleCount = 1;

    WGPUTextureViewDescriptor viewDesc = {};
    viewDesc.format = format_;
    viewDesc.dimension = WGPUTextureViewDimension_2D;
    viewDesc.mipLevelCount = 1;
    viewDesc.arrayLayerCount = 1;

    // A canvas that only needs the final blit has no intermediate passes.
    if (!sceneTexture_) {
        sceneTexture_ = wgpuDeviceCreateTexture(device_, &texDesc);
        if (!sceneTexture_) return false;
        sceneTextureView_ = wgpuTextureCreateView(sceneTexture_, &viewDesc);
        if (!sceneTextureView_) return false;
    }
    if (!needIntermediates) return true;

    // Ping texture
    pingTexture_ = wgpuDeviceCreateTexture(device_, &texDesc);
    if (!pingTexture_) return false;
    pingView_ = wgpuTextureCreateView(pingTexture_, &viewDesc);

    // Pong texture
    pongTexture_ = wgpuDeviceCreateTexture(device_, &texDesc);
    if (!pongTexture_) {
        if (pingView_) wgpuTextureViewRelease(pingView_);
        wgpuTextureRelease(pingTexture_);
        pingTexture_ = nullptr;
        pingView_ = nullptr;
        return false;
    }
    pongView_ = wgpuTextureCreateView(pongTexture_, &viewDesc);

    return true;
}

void PostProcessPipeline::releaseTextures() {
    if (sceneTextureView_) { wgpuTextureViewRelease(sceneTextureView_); sceneTextureView_ = nullptr; }
    if (sceneTexture_) { wgpuTextureRelease(sceneTexture_); sceneTexture_ = nullptr; }
    if (pingView_) { wgpuTextureViewRelease(pingView_); pingView_ = nullptr; }
    if (pingTexture_) { wgpuTextureRelease(pingTexture_); pingTexture_ = nullptr; }
    if (pongView_) { wgpuTextureViewRelease(pongView_); pongView_ = nullptr; }
    if (pongTexture_) { wgpuTextureRelease(pongTexture_); pongTexture_ = nullptr; }
}

bool PostProcessPipeline::createBlitPipeline(WGPUTextureFormat outputFormat) {
    // Create shader module
    WGPUShaderSourceWGSL wgslSource = {};
    wgslSource.chain.sType = WGPUSType_ShaderSourceWGSL;
    wgslSource.code = toStringView(kBlitShader);

    WGPUShaderModuleDescriptor shaderDesc = {};
    shaderDesc.nextInChain = &wgslSource.chain;
    WGPUShaderModule shaderModule = wgpuDeviceCreateShaderModule(device_, &shaderDesc);
    if (!shaderModule) return false;

    // Create bind group layout
    WGPUBindGroupLayoutEntry layoutEntries[2] = {};
    layoutEntries[0].binding = 0;
    layoutEntries[0].visibility = WGPUShaderStage_Fragment;
    layoutEntries[0].texture.sampleType = WGPUTextureSampleType_Float;
    layoutEntries[0].texture.viewDimension = WGPUTextureViewDimension_2D;

    layoutEntries[1].binding = 1;
    layoutEntries[1].visibility = WGPUShaderStage_Fragment;
    layoutEntries[1].sampler.type = WGPUSamplerBindingType_Filtering;

    WGPUBindGroupLayoutDescriptor layoutDesc = {};
    layoutDesc.entryCount = 2;
    layoutDesc.entries = layoutEntries;
    blitLayout_ = wgpuDeviceCreateBindGroupLayout(device_, &layoutDesc);

    // Create pipeline
    blitPipeline_ = PostProcessEffect::createFullscreenPipeline(
        device_, shaderModule, blitLayout_, outputFormat);

    // Create sampler
    blitSampler_ = PostProcessEffect::createLinearSampler(device_);

    wgpuShaderModuleRelease(shaderModule);
    return blitPipeline_ != nullptr;
}

void PostProcessPipeline::releaseBlitPipeline() {
    if (blitBindGroup_) { wgpuBindGroupRelease(blitBindGroup_); blitBindGroup_ = nullptr; }
    if (blitSampler_) { wgpuSamplerRelease(blitSampler_); blitSampler_ = nullptr; }
    if (blitPipeline_) { wgpuRenderPipelineRelease(blitPipeline_); blitPipeline_ = nullptr; }
    if (blitLayout_) { wgpuBindGroupLayoutRelease(blitLayout_); blitLayout_ = nullptr; }
}

void PostProcessPipeline::addEffect(std::unique_ptr<PostProcessEffect> effect) {
    if (!effect) return;

    PostProcessContext ctx;
    ctx.device = device_;
    ctx.queue = queue_;
    ctx.width = effectWidth_ > 0 ? effectWidth_ : width_;
    ctx.height = effectHeight_ > 0 ? effectHeight_ : height_;
    ctx.format = format_;

    if (!pingTexture_ && !createTextures(true)) return;
    if (effect->initialize(ctx)) {
        effects_.push_back(std::move(effect));
    }
}

void PostProcessPipeline::removeEffect(const std::string& name) {
    effects_.erase(
        std::remove_if(effects_.begin(), effects_.end(),
            [&name](const std::unique_ptr<PostProcessEffect>& e) {
                return e->name() == name;
            }),
        effects_.end());
}

void PostProcessPipeline::clearEffects() {
    effects_.clear();
}

PostProcessEffect* PostProcessPipeline::getEffect(const std::string& name) {
    for (auto& effect : effects_) {
        if (effect->name() == name) {
            return effect.get();
        }
    }
    return nullptr;
}

void PostProcessPipeline::process(WGPURenderPassEncoder outputPass, float time) {
    if (!enabled_ || effects_.empty()) {
        // No effects - just blit scene to output
        // Update bind group to use scene texture
        if (blitBindGroup_) {
            wgpuBindGroupRelease(blitBindGroup_);
        }

        WGPUBindGroupEntry entries[2] = {};
        entries[0].binding = 0;
        entries[0].textureView = sceneTextureView_;
        entries[1].binding = 1;
        entries[1].sampler = blitSampler_;

        WGPUBindGroupDescriptor bgDesc = {};
        bgDesc.layout = blitLayout_;
        bgDesc.entryCount = 2;
        bgDesc.entries = entries;
        blitBindGroup_ = wgpuDeviceCreateBindGroup(device_, &bgDesc);

        wgpuRenderPassEncoderSetPipeline(outputPass, blitPipeline_);
        wgpuRenderPassEncoderSetBindGroup(outputPass, 0, blitBindGroup_, 0, nullptr);
        wgpuRenderPassEncoderDraw(outputPass, 3, 1, 0, 0);
        return;
    }

    // Count enabled effects
    int enabledCount = 0;
    for (const auto& effect : effects_) {
        if (effect->isEnabled()) enabledCount++;
    }

    if (enabledCount == 0) {
        // All effects disabled - just blit scene to output
        if (blitBindGroup_) {
            wgpuBindGroupRelease(blitBindGroup_);
        }

        WGPUBindGroupEntry entries[2] = {};
        entries[0].binding = 0;
        entries[0].textureView = sceneTextureView_;
        entries[1].binding = 1;
        entries[1].sampler = blitSampler_;

        WGPUBindGroupDescriptor bgDesc = {};
        bgDesc.layout = blitLayout_;
        bgDesc.entryCount = 2;
        bgDesc.entries = entries;
        blitBindGroup_ = wgpuDeviceCreateBindGroup(device_, &bgDesc);

        wgpuRenderPassEncoderSetPipeline(outputPass, blitPipeline_);
        wgpuRenderPassEncoderSetBindGroup(outputPass, 0, blitBindGroup_, 0, nullptr);
        wgpuRenderPassEncoderDraw(outputPass, 3, 1, 0, 0);
        return;
    }

    // Process effect chain using ping-pong buffers
    PostProcessContext ctx;
    ctx.device = device_;
    ctx.queue = queue_;
    ctx.width = effectWidth_ > 0 ? effectWidth_ : width_;
    ctx.height = effectHeight_ > 0 ? effectHeight_ : height_;
    ctx.time = time;
    ctx.format = format_;

    WGPUTextureView currentInput = sceneTextureView_;
    WGPUTextureView outputs[2] = {pingView_, pongView_};
    int outputIndex = 0;
    int processedCount = 0;

    for (auto& effect : effects_) {
        if (!effect->isEnabled()) continue;

        bool isLast = (processedCount == enabledCount - 1);
        WGPUTextureView output = isLast ? nullptr : outputs[outputIndex];

        if (isLast) {
            // Last effect renders directly to swapchain via the provided render pass
            // We need to end this pass, process the effect to a temp, then blit
            // Actually, we'll process to pong and then blit to swapchain

            output = outputs[outputIndex];
        }

        // Create command encoder for this effect
        WGPUCommandEncoderDescriptor encoderDesc = {};
        WGPUCommandEncoder encoder = wgpuDeviceCreateCommandEncoder(device_, &encoderDesc);

        effect->process(currentInput, output, encoder, ctx);

        WGPUCommandBufferDescriptor cmdBufDesc = {};
        WGPUCommandBuffer cmdBuffer = wgpuCommandEncoderFinish(encoder, &cmdBufDesc);
        wgpuQueueSubmit(queue_, 1, &cmdBuffer);
        wgpuCommandBufferRelease(cmdBuffer);
        wgpuCommandEncoderRelease(encoder);

        currentInput = output;
        outputIndex = 1 - outputIndex;
        processedCount++;
    }

    // Blit final result to swapchain
    if (blitBindGroup_) {
        wgpuBindGroupRelease(blitBindGroup_);
    }

    WGPUBindGroupEntry entries[2] = {};
    entries[0].binding = 0;
    entries[0].textureView = currentInput;
    entries[1].binding = 1;
    entries[1].sampler = blitSampler_;

    WGPUBindGroupDescriptor bgDesc = {};
    bgDesc.layout = blitLayout_;
    bgDesc.entryCount = 2;
    bgDesc.entries = entries;
    blitBindGroup_ = wgpuDeviceCreateBindGroup(device_, &bgDesc);

    wgpuRenderPassEncoderSetPipeline(outputPass, blitPipeline_);
    wgpuRenderPassEncoderSetBindGroup(outputPass, 0, blitBindGroup_, 0, nullptr);
    wgpuRenderPassEncoderDraw(outputPass, 3, 1, 0, 0);
}

bool PostProcessPipeline::resize(int width, int height) {
    if (width == width_ && height == height_) return true;

    width_ = width;
    height_ = height;

    releaseTextures();
    if (!createTextures(!effects_.empty())) return false;

    // Re-initialize all effects
    PostProcessContext ctx;
    ctx.device = device_;
    ctx.queue = queue_;
    ctx.width = effectWidth_ > 0 ? effectWidth_ : width_;
    ctx.height = effectHeight_ > 0 ? effectHeight_ : height_;
    ctx.format = format_;

    for (auto& effect : effects_) {
        effect->initialize(ctx);
    }

    return true;
}

void PostProcessPipeline::setEffectResolution(int width, int height) {
    effectWidth_ = width;
    effectHeight_ = height;
}

} // namespace mgfx
