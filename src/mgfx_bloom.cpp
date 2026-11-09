#include "mgfx_bloom.h"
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

// Threshold shader - extracts bright pixels
const char* kThresholdShader = R"(
struct Uniforms {
    threshold: f32,
}

@group(0) @binding(0) var<uniform> uniforms: Uniforms;
@group(0) @binding(1) var inputTexture: texture_2d<f32>;
@group(0) @binding(2) var inputSampler: sampler;

struct VertexOutput {
    @builtin(position) position: vec4f,
    @location(0) uv: vec2f,
}

@vertex
fn vs_main(@builtin(vertex_index) vertexIndex: u32) -> VertexOutput {
    var pos = array<vec2f, 6>(
        vec2f(-1.0, -1.0), vec2f(1.0, -1.0), vec2f(1.0, 1.0),
        vec2f(-1.0, -1.0), vec2f(1.0, 1.0), vec2f(-1.0, 1.0)
    );
    var uv = array<vec2f, 6>(
        vec2f(0.0, 1.0), vec2f(1.0, 1.0), vec2f(1.0, 0.0),
        vec2f(0.0, 1.0), vec2f(1.0, 0.0), vec2f(0.0, 0.0)
    );
    var out: VertexOutput;
    out.position = vec4f(pos[vertexIndex], 0.0, 1.0);
    out.uv = uv[vertexIndex];
    return out;
}

@fragment
fn fs_main(@location(0) uv: vec2f) -> @location(0) vec4f {
    let color = textureSample(inputTexture, inputSampler, uv);
    let luminance = dot(color.rgb, vec3f(0.2126, 0.7152, 0.0722));
    let brightness = max(luminance - uniforms.threshold, 0.0);
    let contribution = brightness / (brightness + 1.0);
    return vec4f(color.rgb * contribution, 1.0);
}
)";

// Blur shader - separable Gaussian blur
const char* kBlurShader = R"(
struct Uniforms {
    direction: vec2f,
}

@group(0) @binding(0) var<uniform> uniforms: Uniforms;
@group(0) @binding(1) var inputTexture: texture_2d<f32>;
@group(0) @binding(2) var inputSampler: sampler;

struct VertexOutput {
    @builtin(position) position: vec4f,
    @location(0) uv: vec2f,
}

@vertex
fn vs_main(@builtin(vertex_index) vertexIndex: u32) -> VertexOutput {
    var pos = array<vec2f, 6>(
        vec2f(-1.0, -1.0), vec2f(1.0, -1.0), vec2f(1.0, 1.0),
        vec2f(-1.0, -1.0), vec2f(1.0, 1.0), vec2f(-1.0, 1.0)
    );
    var uv = array<vec2f, 6>(
        vec2f(0.0, 1.0), vec2f(1.0, 1.0), vec2f(1.0, 0.0),
        vec2f(0.0, 1.0), vec2f(1.0, 0.0), vec2f(0.0, 0.0)
    );
    var out: VertexOutput;
    out.position = vec4f(pos[vertexIndex], 0.0, 1.0);
    out.uv = uv[vertexIndex];
    return out;
}

@fragment
fn fs_main(@location(0) uv: vec2f) -> @location(0) vec4f {
    let weights = array<f32, 5>(0.227027, 0.1945946, 0.1216216, 0.054054, 0.016216);
    var result = textureSample(inputTexture, inputSampler, uv) * weights[0];
    for (var i = 1; i < 5; i++) {
        let offset = uniforms.direction * f32(i);
        result += textureSample(inputTexture, inputSampler, uv + offset) * weights[i];
        result += textureSample(inputTexture, inputSampler, uv - offset) * weights[i];
    }
    return result;
}
)";

// Composite shader - combines scene with bloom
const char* kCompositeShader = R"(
struct Uniforms {
    intensity: f32,
    weights: vec4f,
    weight4: f32,
    enableToneMapping: u32,
    enableGamma: u32,
    _padding: f32,
}

@group(0) @binding(0) var<uniform> uniforms: Uniforms;
@group(0) @binding(1) var sceneTexture: texture_2d<f32>;
@group(0) @binding(2) var bloom0: texture_2d<f32>;
@group(0) @binding(3) var bloom1: texture_2d<f32>;
@group(0) @binding(4) var bloom2: texture_2d<f32>;
@group(0) @binding(5) var bloom3: texture_2d<f32>;
@group(0) @binding(6) var bloom4: texture_2d<f32>;
@group(0) @binding(7) var inputSampler: sampler;

struct VertexOutput {
    @builtin(position) position: vec4f,
    @location(0) uv: vec2f,
}

@vertex
fn vs_main(@builtin(vertex_index) vertexIndex: u32) -> VertexOutput {
    var pos = array<vec2f, 6>(
        vec2f(-1.0, -1.0), vec2f(1.0, -1.0), vec2f(1.0, 1.0),
        vec2f(-1.0, -1.0), vec2f(1.0, 1.0), vec2f(-1.0, 1.0)
    );
    var uv = array<vec2f, 6>(
        vec2f(0.0, 1.0), vec2f(1.0, 1.0), vec2f(1.0, 0.0),
        vec2f(0.0, 1.0), vec2f(1.0, 0.0), vec2f(0.0, 0.0)
    );
    var out: VertexOutput;
    out.position = vec4f(pos[vertexIndex], 0.0, 1.0);
    out.uv = uv[vertexIndex];
    return out;
}

@fragment
fn fs_main(@location(0) uv: vec2f) -> @location(0) vec4f {
    let scene = textureSample(sceneTexture, inputSampler, uv);
    let b0 = textureSample(bloom0, inputSampler, uv);
    let b1 = textureSample(bloom1, inputSampler, uv);
    let b2 = textureSample(bloom2, inputSampler, uv);
    let b3 = textureSample(bloom3, inputSampler, uv);
    let b4 = textureSample(bloom4, inputSampler, uv);

    let bloom = (b0 * uniforms.weights.x + b1 * uniforms.weights.y +
                 b2 * uniforms.weights.z + b3 * uniforms.weights.w +
                 b4 * uniforms.weight4) * uniforms.intensity;

    var result = scene.rgb + bloom.rgb;

    // Reinhard tone mapping
    if (uniforms.enableToneMapping != 0u) {
        result = result / (result + vec3f(1.0));
    }

    // Gamma correction
    if (uniforms.enableGamma != 0u) {
        result = pow(result, vec3f(1.0 / 2.2));
    }

    return vec4f(result, 1.0);
}
)";

} // anonymous namespace

// Factory function
std::unique_ptr<BloomEffect> BloomEffect::Create(
    WGPUDevice device,
    WGPUQueue queue,
    int width,
    int height,
    int sampleCount)
{
    auto bloom = std::unique_ptr<BloomEffect>(
        new BloomEffect(device, queue, width, height, sampleCount));
    if (!bloom->initialize()) {
        return nullptr;
    }
    return bloom;
}

BloomEffect::BloomEffect(WGPUDevice device, WGPUQueue queue, int width, int height, int sampleCount)
    : device_(device)
    , queue_(queue)
    , width_(width)
    , height_(height)
    , sampleCount_(sampleCount)
{
}

BloomEffect::~BloomEffect() {
    releasePipelines();
    releasePostProcessResources();
    releaseSceneResources();

    if (sampler_) wgpuSamplerRelease(sampler_);
    if (compositeUniform_) wgpuBufferRelease(compositeUniform_);
    if (blurUniform_) wgpuBufferRelease(blurUniform_);
    if (thresholdUniform_) wgpuBufferRelease(thresholdUniform_);
}

bool BloomEffect::initialize() {
    // Create sampler
    WGPUSamplerDescriptor samplerDesc = {};
    samplerDesc.addressModeU = WGPUAddressMode_ClampToEdge;
    samplerDesc.addressModeV = WGPUAddressMode_ClampToEdge;
    samplerDesc.magFilter = WGPUFilterMode_Linear;
    samplerDesc.minFilter = WGPUFilterMode_Linear;
    samplerDesc.maxAnisotropy = 1;
    sampler_ = wgpuDeviceCreateSampler(device_, &samplerDesc);
    if (!sampler_) return false;

    // Create uniform buffers
    WGPUBufferDescriptor uniformDesc = {};
    uniformDesc.usage = WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst;

    uniformDesc.size = 16; // threshold + padding
    thresholdUniform_ = wgpuDeviceCreateBuffer(device_, &uniformDesc);
    if (!thresholdUniform_) return false;

    uniformDesc.size = 16; // direction vec2 + padding
    blurUniform_ = wgpuDeviceCreateBuffer(device_, &uniformDesc);
    if (!blurUniform_) return false;

    uniformDesc.size = 48; // composite uniforms (aligned to 16 bytes)
    compositeUniform_ = wgpuDeviceCreateBuffer(device_, &uniformDesc);
    if (!compositeUniform_) return false;

    if (!createSceneResources()) return false;
    if (!createPostProcessResources()) return false;
    if (!createPipelines()) return false;

    return true;
}

bool BloomEffect::createSceneResources() {
    WGPUTextureDescriptor texDesc = {};
    texDesc.size = {static_cast<uint32_t>(width_), static_cast<uint32_t>(height_), 1};
    texDesc.format = kHDRFormat;
    texDesc.dimension = WGPUTextureDimension_2D;
    texDesc.mipLevelCount = 1;

    WGPUTextureViewDescriptor viewDesc = {};
    viewDesc.format = kHDRFormat;
    viewDesc.dimension = WGPUTextureViewDimension_2D;
    viewDesc.mipLevelCount = 1;
    viewDesc.arrayLayerCount = 1;

    // Always create resolve texture (used for sampling in post-process)
    texDesc.sampleCount = 1;
    texDesc.usage = WGPUTextureUsage_RenderAttachment | WGPUTextureUsage_TextureBinding;
    sceneResolveTexture_ = wgpuDeviceCreateTexture(device_, &texDesc);
    if (!sceneResolveTexture_) return false;
    sceneResolveView_ = wgpuTextureCreateView(sceneResolveTexture_, &viewDesc);

    // Create MSAA texture only when needed
    if (sampleCount_ > 1) {
        texDesc.sampleCount = static_cast<uint32_t>(sampleCount_);
        texDesc.usage = WGPUTextureUsage_RenderAttachment;
        sceneMsaaTexture_ = wgpuDeviceCreateTexture(device_, &texDesc);
        if (!sceneMsaaTexture_) return false;
        sceneMsaaView_ = wgpuTextureCreateView(sceneMsaaTexture_, &viewDesc);
    }

    // Depth buffer (matches MSAA sample count)
    texDesc.format = WGPUTextureFormat_Depth24Plus;
    texDesc.sampleCount = static_cast<uint32_t>(sampleCount_);
    texDesc.usage = WGPUTextureUsage_RenderAttachment;
    sceneDepthTexture_ = wgpuDeviceCreateTexture(device_, &texDesc);
    if (!sceneDepthTexture_) return false;
    viewDesc.format = WGPUTextureFormat_Depth24Plus;
    sceneDepthView_ = wgpuTextureCreateView(sceneDepthTexture_, &viewDesc);

    return true;
}

void BloomEffect::releaseSceneResources() {
    if (sceneMsaaView_) { wgpuTextureViewRelease(sceneMsaaView_); sceneMsaaView_ = nullptr; }
    if (sceneMsaaTexture_) { wgpuTextureRelease(sceneMsaaTexture_); sceneMsaaTexture_ = nullptr; }
    if (sceneResolveView_) { wgpuTextureViewRelease(sceneResolveView_); sceneResolveView_ = nullptr; }
    if (sceneResolveTexture_) { wgpuTextureRelease(sceneResolveTexture_); sceneResolveTexture_ = nullptr; }
    if (sceneDepthView_) { wgpuTextureViewRelease(sceneDepthView_); sceneDepthView_ = nullptr; }
    if (sceneDepthTexture_) { wgpuTextureRelease(sceneDepthTexture_); sceneDepthTexture_ = nullptr; }
}

bool BloomEffect::createPostProcessResources() {
    WGPUTextureDescriptor texDesc = {};
    texDesc.size = {static_cast<uint32_t>(width_), static_cast<uint32_t>(height_), 1};
    texDesc.format = kHDRFormat;
    texDesc.usage = WGPUTextureUsage_RenderAttachment | WGPUTextureUsage_TextureBinding;
    texDesc.dimension = WGPUTextureDimension_2D;
    texDesc.mipLevelCount = 1;
    texDesc.sampleCount = 1;

    WGPUTextureViewDescriptor viewDesc = {};
    viewDesc.format = kHDRFormat;
    viewDesc.dimension = WGPUTextureViewDimension_2D;
    viewDesc.mipLevelCount = 1;
    viewDesc.arrayLayerCount = 1;

    // Threshold texture (full resolution)
    thresholdTexture_ = wgpuDeviceCreateTexture(device_, &texDesc);
    if (!thresholdTexture_) return false;
    thresholdView_ = wgpuTextureCreateView(thresholdTexture_, &viewDesc);

    // Blur pyramid textures (progressively smaller)
    for (int i = 0; i < kMaxBlurLevels; i++) {
        // Each level keeps the source aspect ratio (square levels would stretch the halo)
        texDesc.size = {levelWidth(i), levelHeight(i), 1};

        blurTexturesA_[static_cast<size_t>(i)] = wgpuDeviceCreateTexture(device_, &texDesc);
        if (!blurTexturesA_[static_cast<size_t>(i)]) return false;
        blurTexturesB_[static_cast<size_t>(i)] = wgpuDeviceCreateTexture(device_, &texDesc);
        if (!blurTexturesB_[static_cast<size_t>(i)]) return false;

        blurViewsA_[static_cast<size_t>(i)] = wgpuTextureCreateView(blurTexturesA_[static_cast<size_t>(i)], &viewDesc);
        blurViewsB_[static_cast<size_t>(i)] = wgpuTextureCreateView(blurTexturesB_[static_cast<size_t>(i)], &viewDesc);
    }

    return true;
}

void BloomEffect::releasePostProcessResources() {
    for (auto& view : blurViewsA_) if (view) { wgpuTextureViewRelease(view); view = nullptr; }
    for (auto& view : blurViewsB_) if (view) { wgpuTextureViewRelease(view); view = nullptr; }
    for (auto& tex : blurTexturesA_) if (tex) { wgpuTextureRelease(tex); tex = nullptr; }
    for (auto& tex : blurTexturesB_) if (tex) { wgpuTextureRelease(tex); tex = nullptr; }

    if (thresholdView_) { wgpuTextureViewRelease(thresholdView_); thresholdView_ = nullptr; }
    if (thresholdTexture_) { wgpuTextureRelease(thresholdTexture_); thresholdTexture_ = nullptr; }
}

bool BloomEffect::createPipelines() {
    // Create threshold pipeline
    {
        WGPUShaderSourceWGSL wgslSource = {};
        wgslSource.chain.sType = WGPUSType_ShaderSourceWGSL;
        wgslSource.code = toStringView(kThresholdShader);

        WGPUShaderModuleDescriptor shaderDesc = {};
        shaderDesc.nextInChain = &wgslSource.chain;
        WGPUShaderModule shaderModule = wgpuDeviceCreateShaderModule(device_, &shaderDesc);
        if (!shaderModule) return false;

        // Bind group layout
        WGPUBindGroupLayoutEntry layoutEntries[3] = {};
        layoutEntries[0].binding = 0;
        layoutEntries[0].visibility = WGPUShaderStage_Fragment;
        layoutEntries[0].buffer.type = WGPUBufferBindingType_Uniform;

        layoutEntries[1].binding = 1;
        layoutEntries[1].visibility = WGPUShaderStage_Fragment;
        layoutEntries[1].texture.sampleType = WGPUTextureSampleType_Float;
        layoutEntries[1].texture.viewDimension = WGPUTextureViewDimension_2D;

        layoutEntries[2].binding = 2;
        layoutEntries[2].visibility = WGPUShaderStage_Fragment;
        layoutEntries[2].sampler.type = WGPUSamplerBindingType_Filtering;

        WGPUBindGroupLayoutDescriptor layoutDesc = {};
        layoutDesc.entryCount = 3;
        layoutDesc.entries = layoutEntries;
        thresholdLayout_ = wgpuDeviceCreateBindGroupLayout(device_, &layoutDesc);

        WGPUPipelineLayoutDescriptor pipelineLayoutDesc = {};
        pipelineLayoutDesc.bindGroupLayoutCount = 1;
        pipelineLayoutDesc.bindGroupLayouts = &thresholdLayout_;
        WGPUPipelineLayout pipelineLayout = wgpuDeviceCreatePipelineLayout(device_, &pipelineLayoutDesc);

        WGPUColorTargetState colorTarget = {};
        colorTarget.format = kHDRFormat;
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

        thresholdPipeline_ = wgpuDeviceCreateRenderPipeline(device_, &pipelineDesc);

        // Create bind group
        WGPUBindGroupEntry bindEntries[3] = {};
        bindEntries[0].binding = 0;
        bindEntries[0].buffer = thresholdUniform_;
        bindEntries[0].size = 16;

        bindEntries[1].binding = 1;
        bindEntries[1].textureView = sceneResolveView_;

        bindEntries[2].binding = 2;
        bindEntries[2].sampler = sampler_;

        WGPUBindGroupDescriptor bindGroupDesc = {};
        bindGroupDesc.layout = thresholdLayout_;
        bindGroupDesc.entryCount = 3;
        bindGroupDesc.entries = bindEntries;
        thresholdBindGroup_ = wgpuDeviceCreateBindGroup(device_, &bindGroupDesc);

        wgpuPipelineLayoutRelease(pipelineLayout);
        wgpuShaderModuleRelease(shaderModule);
    }

    // Create blur pipeline
    {
        WGPUShaderSourceWGSL wgslSource = {};
        wgslSource.chain.sType = WGPUSType_ShaderSourceWGSL;
        wgslSource.code = toStringView(kBlurShader);

        WGPUShaderModuleDescriptor shaderDesc = {};
        shaderDesc.nextInChain = &wgslSource.chain;
        WGPUShaderModule shaderModule = wgpuDeviceCreateShaderModule(device_, &shaderDesc);
        if (!shaderModule) return false;

        // Bind group layout
        WGPUBindGroupLayoutEntry layoutEntries[3] = {};
        layoutEntries[0].binding = 0;
        layoutEntries[0].visibility = WGPUShaderStage_Fragment;
        layoutEntries[0].buffer.type = WGPUBufferBindingType_Uniform;

        layoutEntries[1].binding = 1;
        layoutEntries[1].visibility = WGPUShaderStage_Fragment;
        layoutEntries[1].texture.sampleType = WGPUTextureSampleType_Float;
        layoutEntries[1].texture.viewDimension = WGPUTextureViewDimension_2D;

        layoutEntries[2].binding = 2;
        layoutEntries[2].visibility = WGPUShaderStage_Fragment;
        layoutEntries[2].sampler.type = WGPUSamplerBindingType_Filtering;

        WGPUBindGroupLayoutDescriptor layoutDesc = {};
        layoutDesc.entryCount = 3;
        layoutDesc.entries = layoutEntries;
        blurLayout_ = wgpuDeviceCreateBindGroupLayout(device_, &layoutDesc);

        WGPUPipelineLayoutDescriptor pipelineLayoutDesc = {};
        pipelineLayoutDesc.bindGroupLayoutCount = 1;
        pipelineLayoutDesc.bindGroupLayouts = &blurLayout_;
        WGPUPipelineLayout pipelineLayout = wgpuDeviceCreatePipelineLayout(device_, &pipelineLayoutDesc);

        WGPUColorTargetState colorTarget = {};
        colorTarget.format = kHDRFormat;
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

        blurPipeline_ = wgpuDeviceCreateRenderPipeline(device_, &pipelineDesc);

        // Create bind groups for each blur level
        for (int i = 0; i < kMaxBlurLevels; i++) {
            size_t idx = static_cast<size_t>(i);

            // Horizontal blur
            WGPUBindGroupEntry entriesH[3] = {};
            entriesH[0].binding = 0;
            entriesH[0].buffer = blurUniform_;
            entriesH[0].size = 16;
            entriesH[1].binding = 1;
            entriesH[1].textureView = (i == 0) ? thresholdView_ : blurViewsB_[idx - 1];
            entriesH[2].binding = 2;
            entriesH[2].sampler = sampler_;

            WGPUBindGroupDescriptor bgDescH = {};
            bgDescH.layout = blurLayout_;
            bgDescH.entryCount = 3;
            bgDescH.entries = entriesH;
            blurBindGroupsH_[idx] = wgpuDeviceCreateBindGroup(device_, &bgDescH);

            // Vertical blur
            WGPUBindGroupEntry entriesV[3] = {};
            entriesV[0].binding = 0;
            entriesV[0].buffer = blurUniform_;
            entriesV[0].size = 16;
            entriesV[1].binding = 1;
            entriesV[1].textureView = blurViewsA_[idx];
            entriesV[2].binding = 2;
            entriesV[2].sampler = sampler_;

            WGPUBindGroupDescriptor bgDescV = {};
            bgDescV.layout = blurLayout_;
            bgDescV.entryCount = 3;
            bgDescV.entries = entriesV;
            blurBindGroupsV_[idx] = wgpuDeviceCreateBindGroup(device_, &bgDescV);
        }

        wgpuPipelineLayoutRelease(pipelineLayout);
        wgpuShaderModuleRelease(shaderModule);
    }

    // Composite pipeline layout (created lazily on first render)
    {
        WGPUBindGroupLayoutEntry layoutEntries[8] = {};
        layoutEntries[0].binding = 0;
        layoutEntries[0].visibility = WGPUShaderStage_Fragment;
        layoutEntries[0].buffer.type = WGPUBufferBindingType_Uniform;

        for (int i = 1; i <= 6; i++) {
            layoutEntries[i].binding = static_cast<uint32_t>(i);
            layoutEntries[i].visibility = WGPUShaderStage_Fragment;
            layoutEntries[i].texture.sampleType = WGPUTextureSampleType_Float;
            layoutEntries[i].texture.viewDimension = WGPUTextureViewDimension_2D;
        }

        layoutEntries[7].binding = 7;
        layoutEntries[7].visibility = WGPUShaderStage_Fragment;
        layoutEntries[7].sampler.type = WGPUSamplerBindingType_Filtering;

        WGPUBindGroupLayoutDescriptor layoutDesc = {};
        layoutDesc.entryCount = 8;
        layoutDesc.entries = layoutEntries;
        compositeLayout_ = wgpuDeviceCreateBindGroupLayout(device_, &layoutDesc);
    }

    return true;
}

void BloomEffect::releasePipelines() {
    if (compositeBindGroup_) { wgpuBindGroupRelease(compositeBindGroup_); compositeBindGroup_ = nullptr; }
    if (compositePipeline_) { wgpuRenderPipelineRelease(compositePipeline_); compositePipeline_ = nullptr; }
    if (compositeLayout_) { wgpuBindGroupLayoutRelease(compositeLayout_); compositeLayout_ = nullptr; }

    for (auto& bg : blurBindGroupsH_) if (bg) { wgpuBindGroupRelease(bg); bg = nullptr; }
    for (auto& bg : blurBindGroupsV_) if (bg) { wgpuBindGroupRelease(bg); bg = nullptr; }
    if (blurPipeline_) { wgpuRenderPipelineRelease(blurPipeline_); blurPipeline_ = nullptr; }
    if (blurLayout_) { wgpuBindGroupLayoutRelease(blurLayout_); blurLayout_ = nullptr; }

    if (thresholdBindGroup_) { wgpuBindGroupRelease(thresholdBindGroup_); thresholdBindGroup_ = nullptr; }
    if (thresholdPipeline_) { wgpuRenderPipelineRelease(thresholdPipeline_); thresholdPipeline_ = nullptr; }
    if (thresholdLayout_) { wgpuBindGroupLayoutRelease(thresholdLayout_); thresholdLayout_ = nullptr; }

    currentOutputFormat_ = WGPUTextureFormat_Undefined;
}

void BloomEffect::setConfig(const BloomConfig& config) {
    config_ = config;
}

void BloomEffect::setThreshold(float threshold) {
    config_.threshold = threshold;
}

void BloomEffect::setIntensity(float intensity) {
    config_.intensity = intensity;
}

void BloomEffect::setBlurPasses(int passes) {
    config_.blurPasses = (passes < 1) ? 1 : ((passes > kMaxBlurLevels) ? kMaxBlurLevels : passes);
}

bool BloomEffect::resize(int newWidth, int newHeight) {
    if (newWidth == width_ && newHeight == height_) return true;

    width_ = newWidth;
    height_ = newHeight;

    // Release and recreate resources
    releasePostProcessResources();
    releaseSceneResources();

    // Release bind groups that reference textures
    if (thresholdBindGroup_) { wgpuBindGroupRelease(thresholdBindGroup_); thresholdBindGroup_ = nullptr; }
    for (auto& bg : blurBindGroupsH_) if (bg) { wgpuBindGroupRelease(bg); bg = nullptr; }
    for (auto& bg : blurBindGroupsV_) if (bg) { wgpuBindGroupRelease(bg); bg = nullptr; }
    if (compositeBindGroup_) { wgpuBindGroupRelease(compositeBindGroup_); compositeBindGroup_ = nullptr; }

    if (!createSceneResources()) return false;
    if (!createPostProcessResources()) return false;

    // Recreate bind groups
    // Threshold bind group
    WGPUBindGroupEntry bindEntries[3] = {};
    bindEntries[0].binding = 0;
    bindEntries[0].buffer = thresholdUniform_;
    bindEntries[0].size = 16;
    bindEntries[1].binding = 1;
    bindEntries[1].textureView = sceneResolveView_;
    bindEntries[2].binding = 2;
    bindEntries[2].sampler = sampler_;

    WGPUBindGroupDescriptor bindGroupDesc = {};
    bindGroupDesc.layout = thresholdLayout_;
    bindGroupDesc.entryCount = 3;
    bindGroupDesc.entries = bindEntries;
    thresholdBindGroup_ = wgpuDeviceCreateBindGroup(device_, &bindGroupDesc);

    // Blur bind groups
    for (int i = 0; i < kMaxBlurLevels; i++) {
        size_t idx = static_cast<size_t>(i);

        WGPUBindGroupEntry entriesH[3] = {};
        entriesH[0].binding = 0;
        entriesH[0].buffer = blurUniform_;
        entriesH[0].size = 16;
        entriesH[1].binding = 1;
        entriesH[1].textureView = (i == 0) ? thresholdView_ : blurViewsB_[idx - 1];
        entriesH[2].binding = 2;
        entriesH[2].sampler = sampler_;

        WGPUBindGroupDescriptor bgDescH = {};
        bgDescH.layout = blurLayout_;
        bgDescH.entryCount = 3;
        bgDescH.entries = entriesH;
        blurBindGroupsH_[idx] = wgpuDeviceCreateBindGroup(device_, &bgDescH);

        WGPUBindGroupEntry entriesV[3] = {};
        entriesV[0].binding = 0;
        entriesV[0].buffer = blurUniform_;
        entriesV[0].size = 16;
        entriesV[1].binding = 1;
        entriesV[1].textureView = blurViewsA_[idx];
        entriesV[2].binding = 2;
        entriesV[2].sampler = sampler_;

        WGPUBindGroupDescriptor bgDescV = {};
        bgDescV.layout = blurLayout_;
        bgDescV.entryCount = 3;
        bgDescV.entries = entriesV;
        blurBindGroupsV_[idx] = wgpuDeviceCreateBindGroup(device_, &bgDescV);
    }

    return true;
}

void BloomEffect::setSampleCount(int sampleCount) {
    if (sampleCount == sampleCount_) return;
    sampleCount_ = sampleCount;

    // Release and recreate scene resources (MSAA-dependent)
    releaseSceneResources();
    createSceneResources();

    // Recreate threshold bind group (references sceneResolveView_)
    if (thresholdBindGroup_) { wgpuBindGroupRelease(thresholdBindGroup_); thresholdBindGroup_ = nullptr; }

    WGPUBindGroupEntry bindEntries[3] = {};
    bindEntries[0].binding = 0;
    bindEntries[0].buffer = thresholdUniform_;
    bindEntries[0].size = 16;
    bindEntries[1].binding = 1;
    bindEntries[1].textureView = sceneResolveView_;
    bindEntries[2].binding = 2;
    bindEntries[2].sampler = sampler_;

    WGPUBindGroupDescriptor bindGroupDesc = {};
    bindGroupDesc.layout = thresholdLayout_;
    bindGroupDesc.entryCount = 3;
    bindGroupDesc.entries = bindEntries;
    thresholdBindGroup_ = wgpuDeviceCreateBindGroup(device_, &bindGroupDesc);

    // Also recreate composite bind group
    if (compositeBindGroup_) { wgpuBindGroupRelease(compositeBindGroup_); compositeBindGroup_ = nullptr; }
}

WGPUTextureView BloomEffect::getBloomTextureView(int level) const {
    if (level < 0 || level >= kMaxBlurLevels) return nullptr;
    return blurViewsB_[static_cast<size_t>(level)];
}

void BloomEffect::render(
    const BloomSceneRenderCallback& sceneCallback,
    WGPURenderPassEncoder outputEncoder,
    WGPUTextureFormat outputFormat)
{
    // Pass 1: Render scene to HDR texture
    renderScene(sceneCallback);

    // Pass 2 & 3: Threshold and blur
    renderBloom();

    // Pass 4: Composite to output
    renderComposite(outputEncoder, outputFormat);
}

void BloomEffect::renderScene(const BloomSceneRenderCallback& sceneCallback,
                               float clearR, float clearG, float clearB, float clearA)
{
    WGPUCommandEncoder commandEncoder = wgpuDeviceCreateCommandEncoder(device_, nullptr);

    WGPURenderPassColorAttachment colorAttachment = {};
    colorAttachment.depthSlice = WGPU_DEPTH_SLICE_UNDEFINED;
    colorAttachment.loadOp = WGPULoadOp_Clear;
    colorAttachment.clearValue = {clearR, clearG, clearB, clearA};

    if (sampleCount_ > 1) {
        // MSAA: render to MSAA texture, resolve to resolve texture
        colorAttachment.view = sceneMsaaView_;
        colorAttachment.resolveTarget = sceneResolveView_;
        colorAttachment.storeOp = WGPUStoreOp_Discard;
    } else {
        // No MSAA: render directly to resolve texture
        colorAttachment.view = sceneResolveView_;
        colorAttachment.storeOp = WGPUStoreOp_Store;
    }

    WGPURenderPassDepthStencilAttachment depthAttachment = {};
    depthAttachment.view = sceneDepthView_;
    depthAttachment.depthLoadOp = WGPULoadOp_Clear;
    depthAttachment.depthStoreOp = WGPUStoreOp_Store;
    depthAttachment.depthClearValue = 1.0f;

    WGPURenderPassDescriptor passDesc = {};
    passDesc.colorAttachmentCount = 1;
    passDesc.colorAttachments = &colorAttachment;
    passDesc.depthStencilAttachment = &depthAttachment;

    WGPURenderPassEncoder pass = wgpuCommandEncoderBeginRenderPass(commandEncoder, &passDesc);

    // Call user's scene rendering callback
    sceneCallback(pass, width_, height_);

    wgpuRenderPassEncoderEnd(pass);
    wgpuRenderPassEncoderRelease(pass);

    WGPUCommandBuffer commands = wgpuCommandEncoderFinish(commandEncoder, nullptr);
    wgpuQueueSubmit(queue_, 1, &commands);
    wgpuCommandBufferRelease(commands);
    wgpuCommandEncoderRelease(commandEncoder);
}

void BloomEffect::renderBloom() {
    renderThresholdPass();
    renderBlurPasses();
}

void BloomEffect::renderThresholdPass() {
    // Update threshold uniform
    struct ThresholdUniforms {
        float threshold;
        float padding[3];
    } uniforms;
    uniforms.threshold = config_.threshold;
    wgpuQueueWriteBuffer(queue_, thresholdUniform_, 0, &uniforms, sizeof(uniforms));

    WGPUCommandEncoder commandEncoder = wgpuDeviceCreateCommandEncoder(device_, nullptr);

    WGPURenderPassColorAttachment colorAttachment = {};
    colorAttachment.view = thresholdView_;
    colorAttachment.depthSlice = WGPU_DEPTH_SLICE_UNDEFINED;
    colorAttachment.loadOp = WGPULoadOp_Clear;
    colorAttachment.storeOp = WGPUStoreOp_Store;
    colorAttachment.clearValue = {0.0f, 0.0f, 0.0f, 1.0f};

    WGPURenderPassDescriptor passDesc = {};
    passDesc.colorAttachmentCount = 1;
    passDesc.colorAttachments = &colorAttachment;

    WGPURenderPassEncoder pass = wgpuCommandEncoderBeginRenderPass(commandEncoder, &passDesc);
    wgpuRenderPassEncoderSetPipeline(pass, thresholdPipeline_);
    wgpuRenderPassEncoderSetBindGroup(pass, 0, thresholdBindGroup_, 0, nullptr);
    wgpuRenderPassEncoderDraw(pass, 6, 1, 0, 0);
    wgpuRenderPassEncoderEnd(pass);
    wgpuRenderPassEncoderRelease(pass);

    WGPUCommandBuffer commands = wgpuCommandEncoderFinish(commandEncoder, nullptr);
    wgpuQueueSubmit(queue_, 1, &commands);
    wgpuCommandBufferRelease(commands);
    wgpuCommandEncoderRelease(commandEncoder);
}

void BloomEffect::renderBlurPasses() {
    for (int level = 0; level < config_.blurPasses; level++) {
        const float texelW = 1.0f / static_cast<float>(levelWidth(level));
        const float texelH = 1.0f / static_cast<float>(levelHeight(level));

        // Horizontal blur
        {
            struct BlurUniforms { float direction[2]; float padding[2]; } uniforms;
            uniforms.direction[0] = texelW;
            uniforms.direction[1] = 0.0f;
            wgpuQueueWriteBuffer(queue_, blurUniform_, 0, &uniforms, sizeof(uniforms));

            WGPUCommandEncoder commandEncoder = wgpuDeviceCreateCommandEncoder(device_, nullptr);

            WGPURenderPassColorAttachment colorAttachment = {};
            colorAttachment.view = blurViewsA_[static_cast<size_t>(level)];
            colorAttachment.depthSlice = WGPU_DEPTH_SLICE_UNDEFINED;
            colorAttachment.loadOp = WGPULoadOp_Clear;
            colorAttachment.storeOp = WGPUStoreOp_Store;
            colorAttachment.clearValue = {0.0f, 0.0f, 0.0f, 1.0f};

            WGPURenderPassDescriptor passDesc = {};
            passDesc.colorAttachmentCount = 1;
            passDesc.colorAttachments = &colorAttachment;

            WGPURenderPassEncoder pass = wgpuCommandEncoderBeginRenderPass(commandEncoder, &passDesc);
            wgpuRenderPassEncoderSetPipeline(pass, blurPipeline_);
            wgpuRenderPassEncoderSetBindGroup(pass, 0, blurBindGroupsH_[static_cast<size_t>(level)], 0, nullptr);
            wgpuRenderPassEncoderDraw(pass, 6, 1, 0, 0);
            wgpuRenderPassEncoderEnd(pass);
            wgpuRenderPassEncoderRelease(pass);

            WGPUCommandBuffer commands = wgpuCommandEncoderFinish(commandEncoder, nullptr);
            wgpuQueueSubmit(queue_, 1, &commands);
            wgpuCommandBufferRelease(commands);
            wgpuCommandEncoderRelease(commandEncoder);
        }

        // Vertical blur
        {
            struct BlurUniforms { float direction[2]; float padding[2]; } uniforms;
            uniforms.direction[0] = 0.0f;
            uniforms.direction[1] = texelH;
            wgpuQueueWriteBuffer(queue_, blurUniform_, 0, &uniforms, sizeof(uniforms));

            WGPUCommandEncoder commandEncoder = wgpuDeviceCreateCommandEncoder(device_, nullptr);

            WGPURenderPassColorAttachment colorAttachment = {};
            colorAttachment.view = blurViewsB_[static_cast<size_t>(level)];
            colorAttachment.depthSlice = WGPU_DEPTH_SLICE_UNDEFINED;
            colorAttachment.loadOp = WGPULoadOp_Clear;
            colorAttachment.storeOp = WGPUStoreOp_Store;
            colorAttachment.clearValue = {0.0f, 0.0f, 0.0f, 1.0f};

            WGPURenderPassDescriptor passDesc = {};
            passDesc.colorAttachmentCount = 1;
            passDesc.colorAttachments = &colorAttachment;

            WGPURenderPassEncoder pass = wgpuCommandEncoderBeginRenderPass(commandEncoder, &passDesc);
            wgpuRenderPassEncoderSetPipeline(pass, blurPipeline_);
            wgpuRenderPassEncoderSetBindGroup(pass, 0, blurBindGroupsV_[static_cast<size_t>(level)], 0, nullptr);
            wgpuRenderPassEncoderDraw(pass, 6, 1, 0, 0);
            wgpuRenderPassEncoderEnd(pass);
            wgpuRenderPassEncoderRelease(pass);

            WGPUCommandBuffer commands = wgpuCommandEncoderFinish(commandEncoder, nullptr);
            wgpuQueueSubmit(queue_, 1, &commands);
            wgpuCommandBufferRelease(commands);
            wgpuCommandEncoderRelease(commandEncoder);
        }
    }
}

void BloomEffect::ensureCompositePipeline(WGPUTextureFormat outputFormat) {
    if (compositePipeline_ && currentOutputFormat_ == outputFormat) {
        return;
    }

    // Release old pipeline
    if (compositePipeline_) {
        wgpuRenderPipelineRelease(compositePipeline_);
        compositePipeline_ = nullptr;
    }

    WGPUShaderSourceWGSL wgslSource = {};
    wgslSource.chain.sType = WGPUSType_ShaderSourceWGSL;
    wgslSource.code = toStringView(kCompositeShader);

    WGPUShaderModuleDescriptor shaderDesc = {};
    shaderDesc.nextInChain = &wgslSource.chain;
    WGPUShaderModule shaderModule = wgpuDeviceCreateShaderModule(device_, &shaderDesc);

    WGPUPipelineLayoutDescriptor pipelineLayoutDesc = {};
    pipelineLayoutDesc.bindGroupLayoutCount = 1;
    pipelineLayoutDesc.bindGroupLayouts = &compositeLayout_;
    WGPUPipelineLayout pipelineLayout = wgpuDeviceCreatePipelineLayout(device_, &pipelineLayoutDesc);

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

    compositePipeline_ = wgpuDeviceCreateRenderPipeline(device_, &pipelineDesc);
    currentOutputFormat_ = outputFormat;

    wgpuPipelineLayoutRelease(pipelineLayout);
    wgpuShaderModuleRelease(shaderModule);
}

void BloomEffect::updateCompositeBindGroup(WGPUTextureFormat outputFormat) {
    // Ensure pipeline exists with correct format
    ensureCompositePipeline(outputFormat);

    // Release old bind group
    if (compositeBindGroup_) {
        wgpuBindGroupRelease(compositeBindGroup_);
        compositeBindGroup_ = nullptr;
    }

    WGPUBindGroupEntry bindEntries[8] = {};
    bindEntries[0].binding = 0;
    bindEntries[0].buffer = compositeUniform_;
    bindEntries[0].size = 48;

    bindEntries[1].binding = 1;
    bindEntries[1].textureView = sceneResolveView_;

    // Bloom textures (use last valid texture for unused levels)
    for (int i = 0; i < 5; i++) {
        bindEntries[2 + i].binding = static_cast<uint32_t>(2 + i);
        int effectiveLevel = (i < config_.blurPasses) ? i : config_.blurPasses - 1;
        bindEntries[2 + i].textureView = blurViewsB_[static_cast<size_t>(effectiveLevel)];
    }

    bindEntries[7].binding = 7;
    bindEntries[7].sampler = sampler_;

    WGPUBindGroupDescriptor bindGroupDesc = {};
    bindGroupDesc.layout = compositeLayout_;
    bindGroupDesc.entryCount = 8;
    bindGroupDesc.entries = bindEntries;
    compositeBindGroup_ = wgpuDeviceCreateBindGroup(device_, &bindGroupDesc);
}

void BloomEffect::renderComposite(WGPURenderPassEncoder encoder, WGPUTextureFormat outputFormat) {
    // Update uniforms
    // WGSL layout: intensity(0), padding(4-15), weights[vec4f](16), weight4(32), flags(36,40), pad(44)
    struct CompositeUniforms {
        float intensity;         // offset 0
        float _pad0[3];          // offset 4 - padding to align vec4f
        float weights[4];        // offset 16 (vec4f requires 16-byte alignment)
        float weight4;           // offset 32
        uint32_t enableToneMapping; // offset 36
        uint32_t enableGamma;    // offset 40
        float _pad1;             // offset 44
    } uniforms;                  // total: 48 bytes

    uniforms.intensity = config_.intensity;
    uniforms._pad0[0] = uniforms._pad0[1] = uniforms._pad0[2] = 0.0f;
    // Inactive levels are bound to the last active level; zero their weights so
    // reducing blurPasses narrows the bloom instead of re-weighting it
    for (int i = 0; i < 4; i++) {
        uniforms.weights[i] = (i < config_.blurPasses) ? config_.blurWeights[i] : 0.0f;
    }
    uniforms.weight4 = (4 < config_.blurPasses) ? config_.blurWeights[4] : 0.0f;
    uniforms.enableToneMapping = config_.enableToneMapping ? 1 : 0;
    uniforms.enableGamma = config_.enableGammaCorrection ? 1 : 0;
    uniforms._pad1 = 0.0f;

    wgpuQueueWriteBuffer(queue_, compositeUniform_, 0, &uniforms, sizeof(uniforms));

    // Update bind group if needed
    updateCompositeBindGroup(outputFormat);

    // Render composite
    wgpuRenderPassEncoderSetPipeline(encoder, compositePipeline_);
    wgpuRenderPassEncoderSetBindGroup(encoder, 0, compositeBindGroup_, 0, nullptr);
    wgpuRenderPassEncoderDraw(encoder, 6, 1, 0, 0);
}

} // namespace mgfx
