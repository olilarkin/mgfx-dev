#pragma once

#include "../example.h"
#include <webgpu/webgpu.h>
#include <cstring>
#include <cmath>
#include <array>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

// Bloom Post-Processing Example
// Demonstrates:
// - Multi-pass rendering for post-processing
// - HDR rendering with bright pixel extraction
// - Gaussian blur with downsampling pyramid
// - Additive blending for bloom effect
// - MSAA with resolve for anti-aliased 3D content

class BloomExample : public Example {
public:
    explicit BloomExample(mgfx::Context& ctx) : ctx_(ctx), window_(ctx.windows()[0]) {
        renderWidth_ = static_cast<uint32_t>(window_->pixelWidth());
        renderHeight_ = static_cast<uint32_t>(window_->pixelHeight());
        createVertexBuffer();
        createUniformBuffers();
        createSampler();
        createSceneResources();
        createPostProcessResources();
        createScenePipeline();
        createThresholdPipeline();
        createBlurPipeline();
        createCompositePipeline();
    }

    ~BloomExample() override {
        releaseCompositePipeline();
        releaseBlurPipeline();
        releaseThresholdPipeline();
        releaseScenePipeline();
        releasePostProcessResources();
        releaseSceneResources();

        if (sampler_) wgpuSamplerRelease(sampler_);
        if (blurUniformBuffer_) wgpuBufferRelease(blurUniformBuffer_);
        if (thresholdUniformBuffer_) wgpuBufferRelease(thresholdUniformBuffer_);
        if (compositeUniformBuffer_) wgpuBufferRelease(compositeUniformBuffer_);
        if (sceneUniformBuffer_) wgpuBufferRelease(sceneUniformBuffer_);
        if (vertexBuffer_) wgpuBufferRelease(vertexBuffer_);
    }

    const char* name() const override { return "Bloom"; }
    const char* description() const override {
        return "Multi-pass bloom post-processing effect with MSAA. "
               "Bright areas glow and bleed into surrounding pixels.";
    }

    void onUpdate(float dt) override {
        time_ += dt;

        // Check if MSAA sample count changed
        if (pendingSampleCount_ != sampleCount_) {
            sampleCount_ = pendingSampleCount_;
            recreateSceneResources();
        }
    }

    void onRender(WGPURenderPassEncoder encoder) override {
        // Update composite uniform with current intensity
        struct { float intensity; float activeLevels; float pad[2]; } compositeUniforms = {
            bloomIntensity_, static_cast<float>(blurPasses_), {0.0f, 0.0f}};
        wgpuQueueWriteBuffer(ctx_.queue(), compositeUniformBuffer_, 0, &compositeUniforms, sizeof(compositeUniforms));

        // Pass 1: Render scene with bright emissive objects (with MSAA)
        renderScenePass();

        // Pass 2: Extract bright pixels (threshold)
        renderThresholdPass();

        // Pass 3: Blur the bright pixels (downsample pyramid with separable blur)
        renderBlurPasses();

        // Pass 4: Composite original scene + bloom
        wgpuRenderPassEncoderSetPipeline(encoder, compositePipeline_);
        wgpuRenderPassEncoderSetBindGroup(encoder, 0, compositeBindGroup_, 0, nullptr);
        wgpuRenderPassEncoderDraw(encoder, 6, 1, 0, 0);
    }

    void onImGui() override {
#ifdef MGFX_HAS_IMGUI
        // MSAA selection
        const char* msaaOptions[] = { "1x (Off)", "4x" };
        int msaaIndex = (pendingSampleCount_ == 4) ? 1 : 0;
        if (ImGui::Combo("MSAA", &msaaIndex, msaaOptions, 2)) {
            pendingSampleCount_ = (msaaIndex == 1) ? 4 : 1;
        }

        ImGui::Separator();
        ImGui::SliderFloat("Threshold", &threshold_, 0.0f, 2.0f);
        ImGui::SliderFloat("Bloom Intensity", &bloomIntensity_, 0.0f, 3.0f);
        ImGui::SliderInt("Blur Passes", &blurPasses_, 1, 4);  // composite samples 4 levels

        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("Number of downsample/blur levels (more = wider bloom)");
        }
#endif
    }

    void onResize(int, int) override {
        // Resize event carries logical size; render targets use pixel size (HiDPI)
        const int width = window_->pixelWidth();
        const int height = window_->pixelHeight();
        if (width > 0 && height > 0 &&
            (static_cast<uint32_t>(width) != renderWidth_ ||
             static_cast<uint32_t>(height) != renderHeight_)) {
            renderWidth_ = static_cast<uint32_t>(width);
            renderHeight_ = static_cast<uint32_t>(height);
            recreateAllResources();
        }
    }

private:
    mgfx::Context& ctx_;
    mgfx::Window* window_;

    static constexpr int kMaxBlurLevels = 5;

    // Dynamic render dimensions (match window size)
    uint32_t renderWidth_ = 0;
    uint32_t renderHeight_ = 0;

    float time_ = 0.0f;
    float threshold_ = 0.8f;
    float bloomIntensity_ = 1.5f;
    int blurPasses_ = 4;

    // MSAA settings
    uint32_t sampleCount_ = 1;
    uint32_t pendingSampleCount_ = 1;

    // Shared resources (don't change with MSAA)
    WGPUBuffer vertexBuffer_ = nullptr;
    WGPUBuffer sceneUniformBuffer_ = nullptr;
    WGPUBuffer thresholdUniformBuffer_ = nullptr;
    WGPUBuffer blurUniformBuffer_ = nullptr;
    WGPUBuffer compositeUniformBuffer_ = nullptr;
    WGPUSampler sampler_ = nullptr;

    // Scene resources (change with MSAA)
    WGPUTexture sceneMsaaTexture_ = nullptr;      // MSAA render target (only when sampleCount > 1)
    WGPUTextureView sceneMsaaView_ = nullptr;
    WGPUTexture sceneResolveTexture_ = nullptr;   // Resolve target / direct render (sampleCount == 1)
    WGPUTextureView sceneResolveView_ = nullptr;
    WGPUTexture sceneDepthTexture_ = nullptr;
    WGPUTextureView sceneDepthView_ = nullptr;

    // Scene pipeline (changes with MSAA)
    WGPURenderPipeline scenePipeline_ = nullptr;
    WGPUBindGroup sceneBindGroup_ = nullptr;
    WGPUBindGroupLayout sceneBindGroupLayout_ = nullptr;

    // Post-process resources (don't change with MSAA)
    WGPUTexture thresholdTexture_ = nullptr;
    WGPUTextureView thresholdTextureView_ = nullptr;
    std::array<WGPUTexture, kMaxBlurLevels> blurTexturesA_ = {};
    std::array<WGPUTextureView, kMaxBlurLevels> blurTextureViewsA_ = {};
    std::array<WGPUTexture, kMaxBlurLevels> blurTexturesB_ = {};
    std::array<WGPUTextureView, kMaxBlurLevels> blurTextureViewsB_ = {};

    // Post-process pipelines
    WGPURenderPipeline thresholdPipeline_ = nullptr;
    WGPUBindGroup thresholdBindGroup_ = nullptr;
    WGPUBindGroupLayout thresholdBindGroupLayout_ = nullptr;

    WGPURenderPipeline blurPipeline_ = nullptr;
    std::array<WGPUBindGroup, kMaxBlurLevels> blurBindGroupsH_ = {};
    std::array<WGPUBindGroup, kMaxBlurLevels> blurBindGroupsV_ = {};
    WGPUBindGroupLayout blurBindGroupLayout_ = nullptr;

    WGPURenderPipeline compositePipeline_ = nullptr;
    WGPUBindGroup compositeBindGroup_ = nullptr;
    WGPUBindGroupLayout compositeBindGroupLayout_ = nullptr;

    // ========== Resource Creation ==========

    void createVertexBuffer() {
        WGPUDevice device = ctx_.device();

        struct Vertex {
            float pos[3];
            float normal[3];
            float emission[3];
        };

        std::vector<Vertex> vertices;
        vertices.reserve(36 * 3);

        auto addCube = [&](float ox, float oy, float oz, float er, float eg, float eb) {
            Vertex cubeVerts[] = {
                // Front
                {{-0.5f + ox, -0.5f + oy,  0.5f + oz}, {0, 0, 1}, {er, eg, eb}},
                {{ 0.5f + ox, -0.5f + oy,  0.5f + oz}, {0, 0, 1}, {er, eg, eb}},
                {{ 0.5f + ox,  0.5f + oy,  0.5f + oz}, {0, 0, 1}, {er, eg, eb}},
                {{-0.5f + ox, -0.5f + oy,  0.5f + oz}, {0, 0, 1}, {er, eg, eb}},
                {{ 0.5f + ox,  0.5f + oy,  0.5f + oz}, {0, 0, 1}, {er, eg, eb}},
                {{-0.5f + ox,  0.5f + oy,  0.5f + oz}, {0, 0, 1}, {er, eg, eb}},
                // Back
                {{ 0.5f + ox, -0.5f + oy, -0.5f + oz}, {0, 0, -1}, {er, eg, eb}},
                {{-0.5f + ox, -0.5f + oy, -0.5f + oz}, {0, 0, -1}, {er, eg, eb}},
                {{-0.5f + ox,  0.5f + oy, -0.5f + oz}, {0, 0, -1}, {er, eg, eb}},
                {{ 0.5f + ox, -0.5f + oy, -0.5f + oz}, {0, 0, -1}, {er, eg, eb}},
                {{-0.5f + ox,  0.5f + oy, -0.5f + oz}, {0, 0, -1}, {er, eg, eb}},
                {{ 0.5f + ox,  0.5f + oy, -0.5f + oz}, {0, 0, -1}, {er, eg, eb}},
                // Top
                {{-0.5f + ox,  0.5f + oy,  0.5f + oz}, {0, 1, 0}, {er, eg, eb}},
                {{ 0.5f + ox,  0.5f + oy,  0.5f + oz}, {0, 1, 0}, {er, eg, eb}},
                {{ 0.5f + ox,  0.5f + oy, -0.5f + oz}, {0, 1, 0}, {er, eg, eb}},
                {{-0.5f + ox,  0.5f + oy,  0.5f + oz}, {0, 1, 0}, {er, eg, eb}},
                {{ 0.5f + ox,  0.5f + oy, -0.5f + oz}, {0, 1, 0}, {er, eg, eb}},
                {{-0.5f + ox,  0.5f + oy, -0.5f + oz}, {0, 1, 0}, {er, eg, eb}},
                // Bottom
                {{-0.5f + ox, -0.5f + oy, -0.5f + oz}, {0, -1, 0}, {er, eg, eb}},
                {{ 0.5f + ox, -0.5f + oy, -0.5f + oz}, {0, -1, 0}, {er, eg, eb}},
                {{ 0.5f + ox, -0.5f + oy,  0.5f + oz}, {0, -1, 0}, {er, eg, eb}},
                {{-0.5f + ox, -0.5f + oy, -0.5f + oz}, {0, -1, 0}, {er, eg, eb}},
                {{ 0.5f + ox, -0.5f + oy,  0.5f + oz}, {0, -1, 0}, {er, eg, eb}},
                {{-0.5f + ox, -0.5f + oy,  0.5f + oz}, {0, -1, 0}, {er, eg, eb}},
                // Right
                {{ 0.5f + ox, -0.5f + oy,  0.5f + oz}, {1, 0, 0}, {er, eg, eb}},
                {{ 0.5f + ox, -0.5f + oy, -0.5f + oz}, {1, 0, 0}, {er, eg, eb}},
                {{ 0.5f + ox,  0.5f + oy, -0.5f + oz}, {1, 0, 0}, {er, eg, eb}},
                {{ 0.5f + ox, -0.5f + oy,  0.5f + oz}, {1, 0, 0}, {er, eg, eb}},
                {{ 0.5f + ox,  0.5f + oy, -0.5f + oz}, {1, 0, 0}, {er, eg, eb}},
                {{ 0.5f + ox,  0.5f + oy,  0.5f + oz}, {1, 0, 0}, {er, eg, eb}},
                // Left
                {{-0.5f + ox, -0.5f + oy, -0.5f + oz}, {-1, 0, 0}, {er, eg, eb}},
                {{-0.5f + ox, -0.5f + oy,  0.5f + oz}, {-1, 0, 0}, {er, eg, eb}},
                {{-0.5f + ox,  0.5f + oy,  0.5f + oz}, {-1, 0, 0}, {er, eg, eb}},
                {{-0.5f + ox, -0.5f + oy, -0.5f + oz}, {-1, 0, 0}, {er, eg, eb}},
                {{-0.5f + ox,  0.5f + oy,  0.5f + oz}, {-1, 0, 0}, {er, eg, eb}},
                {{-0.5f + ox,  0.5f + oy, -0.5f + oz}, {-1, 0, 0}, {er, eg, eb}},
            };
            for (const auto& v : cubeVerts) {
                vertices.push_back(v);
            }
        };

        // Three glowing cubes
        addCube(-2.0f, 0.0f, 0.0f, 2.0f, 0.5f, 0.5f);  // Red-ish glow
        addCube( 0.0f, 0.0f, 0.0f, 2.0f, 2.0f, 2.0f);  // White hot glow
        addCube( 2.0f, 0.0f, 0.0f, 0.5f, 0.5f, 2.0f);  // Blue-ish glow

        WGPUBufferDescriptor bufferDesc = {};
        bufferDesc.size = vertices.size() * sizeof(Vertex);
        bufferDesc.usage = WGPUBufferUsage_Vertex | WGPUBufferUsage_CopyDst;
        vertexBuffer_ = wgpuDeviceCreateBuffer(device, &bufferDesc);
        wgpuQueueWriteBuffer(ctx_.queue(), vertexBuffer_, 0, vertices.data(), bufferDesc.size);
    }

    void createUniformBuffers() {
        WGPUDevice device = ctx_.device();

        WGPUBufferDescriptor uniformDesc = {};
        uniformDesc.size = 256;
        uniformDesc.usage = WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst;
        sceneUniformBuffer_ = wgpuDeviceCreateBuffer(device, &uniformDesc);

        uniformDesc.size = 16;
        thresholdUniformBuffer_ = wgpuDeviceCreateBuffer(device, &uniformDesc);
        blurUniformBuffer_ = wgpuDeviceCreateBuffer(device, &uniformDesc);
        compositeUniformBuffer_ = wgpuDeviceCreateBuffer(device, &uniformDesc);
    }

    void createSampler() {
        WGPUDevice device = ctx_.device();

        WGPUSamplerDescriptor samplerDesc = {};
        samplerDesc.addressModeU = WGPUAddressMode_ClampToEdge;
        samplerDesc.addressModeV = WGPUAddressMode_ClampToEdge;
        samplerDesc.magFilter = WGPUFilterMode_Linear;
        samplerDesc.minFilter = WGPUFilterMode_Linear;
        samplerDesc.maxAnisotropy = 1;
        sampler_ = wgpuDeviceCreateSampler(device, &samplerDesc);
    }

    void createSceneResources() {
        WGPUDevice device = ctx_.device();

        WGPUTextureDescriptor texDesc = {};
        texDesc.size = {renderWidth_, renderHeight_, 1};
        texDesc.format = WGPUTextureFormat_RGBA16Float;
        texDesc.dimension = WGPUTextureDimension_2D;
        texDesc.mipLevelCount = 1;

        WGPUTextureViewDescriptor viewDesc = {};
        viewDesc.format = WGPUTextureFormat_RGBA16Float;
        viewDesc.dimension = WGPUTextureViewDimension_2D;
        viewDesc.mipLevelCount = 1;
        viewDesc.arrayLayerCount = 1;

        // Always create resolve texture (used for sampling in post-process)
        texDesc.sampleCount = 1;
        texDesc.usage = WGPUTextureUsage_RenderAttachment | WGPUTextureUsage_TextureBinding;
        sceneResolveTexture_ = wgpuDeviceCreateTexture(device, &texDesc);
        sceneResolveView_ = wgpuTextureCreateView(sceneResolveTexture_, &viewDesc);

        // Create MSAA texture only when needed
        if (sampleCount_ > 1) {
            texDesc.sampleCount = sampleCount_;
            texDesc.usage = WGPUTextureUsage_RenderAttachment;
            sceneMsaaTexture_ = wgpuDeviceCreateTexture(device, &texDesc);
            sceneMsaaView_ = wgpuTextureCreateView(sceneMsaaTexture_, &viewDesc);
        }

        // Depth buffer (matches MSAA sample count)
        texDesc.format = WGPUTextureFormat_Depth24Plus;
        texDesc.sampleCount = sampleCount_;
        texDesc.usage = WGPUTextureUsage_RenderAttachment;
        sceneDepthTexture_ = wgpuDeviceCreateTexture(device, &texDesc);
        viewDesc.format = WGPUTextureFormat_Depth24Plus;
        sceneDepthView_ = wgpuTextureCreateView(sceneDepthTexture_, &viewDesc);
    }

    void releaseSceneResources() {
        if (sceneMsaaView_) { wgpuTextureViewRelease(sceneMsaaView_); sceneMsaaView_ = nullptr; }
        if (sceneMsaaTexture_) { wgpuTextureRelease(sceneMsaaTexture_); sceneMsaaTexture_ = nullptr; }
        if (sceneResolveView_) { wgpuTextureViewRelease(sceneResolveView_); sceneResolveView_ = nullptr; }
        if (sceneResolveTexture_) { wgpuTextureRelease(sceneResolveTexture_); sceneResolveTexture_ = nullptr; }
        if (sceneDepthView_) { wgpuTextureViewRelease(sceneDepthView_); sceneDepthView_ = nullptr; }
        if (sceneDepthTexture_) { wgpuTextureRelease(sceneDepthTexture_); sceneDepthTexture_ = nullptr; }
    }

    void createPostProcessResources() {
        WGPUDevice device = ctx_.device();

        WGPUTextureDescriptor texDesc = {};
        texDesc.size = {renderWidth_, renderHeight_, 1};
        texDesc.format = WGPUTextureFormat_RGBA16Float;
        texDesc.usage = WGPUTextureUsage_RenderAttachment | WGPUTextureUsage_TextureBinding;
        texDesc.dimension = WGPUTextureDimension_2D;
        texDesc.mipLevelCount = 1;
        texDesc.sampleCount = 1;

        WGPUTextureViewDescriptor viewDesc = {};
        viewDesc.format = WGPUTextureFormat_RGBA16Float;
        viewDesc.dimension = WGPUTextureViewDimension_2D;
        viewDesc.mipLevelCount = 1;
        viewDesc.arrayLayerCount = 1;

        // Threshold texture
        thresholdTexture_ = wgpuDeviceCreateTexture(device, &texDesc);
        thresholdTextureView_ = wgpuTextureCreateView(thresholdTexture_, &viewDesc);

        // Blur pyramid textures
        for (int i = 0; i < kMaxBlurLevels; i++) {
            uint32_t w = renderWidth_ >> (i + 1);
            uint32_t h = renderHeight_ >> (i + 1);
            if (w < 1) w = 1;
            if (h < 1) h = 1;
            texDesc.size = {w, h, 1};

            blurTexturesA_[static_cast<size_t>(i)] = wgpuDeviceCreateTexture(device, &texDesc);
            blurTexturesB_[static_cast<size_t>(i)] = wgpuDeviceCreateTexture(device, &texDesc);

            blurTextureViewsA_[static_cast<size_t>(i)] = wgpuTextureCreateView(blurTexturesA_[static_cast<size_t>(i)], &viewDesc);
            blurTextureViewsB_[static_cast<size_t>(i)] = wgpuTextureCreateView(blurTexturesB_[static_cast<size_t>(i)], &viewDesc);
        }
    }

    void releasePostProcessResources() {
        for (auto& view : blurTextureViewsA_) if (view) { wgpuTextureViewRelease(view); view = nullptr; }
        for (auto& view : blurTextureViewsB_) if (view) { wgpuTextureViewRelease(view); view = nullptr; }
        for (auto& tex : blurTexturesA_) if (tex) { wgpuTextureRelease(tex); tex = nullptr; }
        for (auto& tex : blurTexturesB_) if (tex) { wgpuTextureRelease(tex); tex = nullptr; }

        if (thresholdTextureView_) { wgpuTextureViewRelease(thresholdTextureView_); thresholdTextureView_ = nullptr; }
        if (thresholdTexture_) { wgpuTextureRelease(thresholdTexture_); thresholdTexture_ = nullptr; }
    }

    void recreateSceneResources() {
        // Release old resources
        releaseScenePipeline();
        releaseThresholdBindGroup();
        releaseCompositeBindGroup();
        releaseSceneResources();

        // Create new resources with updated sample count
        createSceneResources();
        createScenePipeline();
        createThresholdBindGroup();
        createCompositeBindGroup();
    }

    void recreateAllResources() {
        // Release all resolution-dependent resources
        releaseBlurPipeline();
        releaseThresholdPipeline();
        releaseScenePipeline();
        releasePostProcessResources();
        releaseSceneResources();

        // Recreate with new dimensions
        createSceneResources();
        createPostProcessResources();
        createScenePipeline();
        createThresholdPipeline();
        createBlurPipeline();
        createCompositeBindGroup();
    }

    // ========== Pipeline Creation ==========

    void createScenePipeline() {
        WGPUDevice device = ctx_.device();

        const char* shaderSource = R"(
struct Uniforms {
    mvp: mat4x4f,
    time: f32,
}

@group(0) @binding(0) var<uniform> uniforms: Uniforms;

struct VertexInput {
    @location(0) position: vec3f,
    @location(1) normal: vec3f,
    @location(2) emission: vec3f,
}

struct VertexOutput {
    @builtin(position) position: vec4f,
    @location(0) normal: vec3f,
    @location(1) emission: vec3f,
}

@vertex
fn vs_main(in: VertexInput) -> VertexOutput {
    var out: VertexOutput;
    var pos = in.position;
    pos.y += sin(uniforms.time * 2.0 + pos.x) * 0.3;
    out.position = uniforms.mvp * vec4f(pos, 1.0);
    out.normal = in.normal;
    out.emission = in.emission;
    return out;
}

@fragment
fn fs_main(in: VertexOutput) -> @location(0) vec4f {
    let lightDir = normalize(vec3f(1.0, 1.0, 1.0));
    let ndotl = max(dot(in.normal, lightDir), 0.0);
    let baseColor = in.emission * 0.2;
    let pulse = 0.7 + 0.3 * sin(uniforms.time * 3.0);
    let emissive = in.emission * pulse;
    let finalColor = baseColor * ndotl + emissive;
    return vec4f(finalColor, 1.0);
}
)";

        WGPUShaderSourceWGSL wgslSource = {};
        wgslSource.chain.sType = WGPUSType_ShaderSourceWGSL;
        wgslSource.code = toStringView(shaderSource);

        WGPUShaderModuleDescriptor shaderDesc = {};
        shaderDesc.nextInChain = &wgslSource.chain;
        WGPUShaderModule shaderModule = wgpuDeviceCreateShaderModule(device, &shaderDesc);

        // Vertex layout
        WGPUVertexAttribute attrs[3] = {};
        attrs[0].format = WGPUVertexFormat_Float32x3;
        attrs[0].offset = 0;
        attrs[0].shaderLocation = 0;
        attrs[1].format = WGPUVertexFormat_Float32x3;
        attrs[1].offset = 12;
        attrs[1].shaderLocation = 1;
        attrs[2].format = WGPUVertexFormat_Float32x3;
        attrs[2].offset = 24;
        attrs[2].shaderLocation = 2;

        WGPUVertexBufferLayout vertexLayout = {};
        vertexLayout.arrayStride = 36;
        vertexLayout.attributeCount = 3;
        vertexLayout.attributes = attrs;

        // Bind group layout
        WGPUBindGroupLayoutEntry layoutEntry = {};
        layoutEntry.binding = 0;
        layoutEntry.visibility = WGPUShaderStage_Vertex | WGPUShaderStage_Fragment;
        layoutEntry.buffer.type = WGPUBufferBindingType_Uniform;

        WGPUBindGroupLayoutDescriptor layoutDesc = {};
        layoutDesc.entryCount = 1;
        layoutDesc.entries = &layoutEntry;
        sceneBindGroupLayout_ = wgpuDeviceCreateBindGroupLayout(device, &layoutDesc);

        WGPUPipelineLayoutDescriptor pipelineLayoutDesc = {};
        pipelineLayoutDesc.bindGroupLayoutCount = 1;
        pipelineLayoutDesc.bindGroupLayouts = &sceneBindGroupLayout_;
        WGPUPipelineLayout pipelineLayout = wgpuDeviceCreatePipelineLayout(device, &pipelineLayoutDesc);

        // Color target (HDR)
        WGPUColorTargetState colorTarget = {};
        colorTarget.format = WGPUTextureFormat_RGBA16Float;
        colorTarget.writeMask = WGPUColorWriteMask_All;

        WGPUFragmentState fragment = {};
        fragment.module = shaderModule;
        fragment.entryPoint = toStringView("fs_main");
        fragment.targetCount = 1;
        fragment.targets = &colorTarget;

        // Depth state
        WGPUDepthStencilState depthState = {};
        depthState.format = WGPUTextureFormat_Depth24Plus;
        depthState.depthWriteEnabled = WGPUOptionalBool_True;
        depthState.depthCompare = WGPUCompareFunction_Less;

        WGPURenderPipelineDescriptor pipelineDesc = {};
        pipelineDesc.layout = pipelineLayout;
        pipelineDesc.vertex.module = shaderModule;
        pipelineDesc.vertex.entryPoint = toStringView("vs_main");
        pipelineDesc.vertex.bufferCount = 1;
        pipelineDesc.vertex.buffers = &vertexLayout;
        pipelineDesc.primitive.topology = WGPUPrimitiveTopology_TriangleList;
        pipelineDesc.primitive.cullMode = WGPUCullMode_Back;
        pipelineDesc.depthStencil = &depthState;
        pipelineDesc.fragment = &fragment;
        pipelineDesc.multisample.count = sampleCount_;
        pipelineDesc.multisample.mask = ~0u;

        scenePipeline_ = wgpuDeviceCreateRenderPipeline(device, &pipelineDesc);

        // Bind group
        WGPUBindGroupEntry bindEntry = {};
        bindEntry.binding = 0;
        bindEntry.buffer = sceneUniformBuffer_;
        bindEntry.size = 256;

        WGPUBindGroupDescriptor bindGroupDesc = {};
        bindGroupDesc.layout = sceneBindGroupLayout_;
        bindGroupDesc.entryCount = 1;
        bindGroupDesc.entries = &bindEntry;
        sceneBindGroup_ = wgpuDeviceCreateBindGroup(device, &bindGroupDesc);

        wgpuPipelineLayoutRelease(pipelineLayout);
        wgpuShaderModuleRelease(shaderModule);
    }

    void releaseScenePipeline() {
        if (sceneBindGroup_) { wgpuBindGroupRelease(sceneBindGroup_); sceneBindGroup_ = nullptr; }
        if (scenePipeline_) { wgpuRenderPipelineRelease(scenePipeline_); scenePipeline_ = nullptr; }
        if (sceneBindGroupLayout_) { wgpuBindGroupLayoutRelease(sceneBindGroupLayout_); sceneBindGroupLayout_ = nullptr; }
    }

    void createThresholdPipeline() {
        WGPUDevice device = ctx_.device();

        const char* shaderSource = R"(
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

        WGPUShaderSourceWGSL wgslSource = {};
        wgslSource.chain.sType = WGPUSType_ShaderSourceWGSL;
        wgslSource.code = toStringView(shaderSource);

        WGPUShaderModuleDescriptor shaderDesc = {};
        shaderDesc.nextInChain = &wgslSource.chain;
        WGPUShaderModule shaderModule = wgpuDeviceCreateShaderModule(device, &shaderDesc);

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
        thresholdBindGroupLayout_ = wgpuDeviceCreateBindGroupLayout(device, &layoutDesc);

        WGPUPipelineLayoutDescriptor pipelineLayoutDesc = {};
        pipelineLayoutDesc.bindGroupLayoutCount = 1;
        pipelineLayoutDesc.bindGroupLayouts = &thresholdBindGroupLayout_;
        WGPUPipelineLayout pipelineLayout = wgpuDeviceCreatePipelineLayout(device, &pipelineLayoutDesc);

        WGPUColorTargetState colorTarget = {};
        colorTarget.format = WGPUTextureFormat_RGBA16Float;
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

        thresholdPipeline_ = wgpuDeviceCreateRenderPipeline(device, &pipelineDesc);

        // Create bind group
        createThresholdBindGroup();

        wgpuPipelineLayoutRelease(pipelineLayout);
        wgpuShaderModuleRelease(shaderModule);
    }

    void createThresholdBindGroup() {
        WGPUBindGroupEntry bindEntries[3] = {};
        bindEntries[0].binding = 0;
        bindEntries[0].buffer = thresholdUniformBuffer_;
        bindEntries[0].size = 16;

        bindEntries[1].binding = 1;
        bindEntries[1].textureView = sceneResolveView_;

        bindEntries[2].binding = 2;
        bindEntries[2].sampler = sampler_;

        WGPUBindGroupDescriptor bindGroupDesc = {};
        bindGroupDesc.layout = thresholdBindGroupLayout_;
        bindGroupDesc.entryCount = 3;
        bindGroupDesc.entries = bindEntries;
        thresholdBindGroup_ = wgpuDeviceCreateBindGroup(ctx_.device(), &bindGroupDesc);
    }

    void releaseThresholdBindGroup() {
        if (thresholdBindGroup_) { wgpuBindGroupRelease(thresholdBindGroup_); thresholdBindGroup_ = nullptr; }
    }

    void releaseThresholdPipeline() {
        releaseThresholdBindGroup();
        if (thresholdPipeline_) { wgpuRenderPipelineRelease(thresholdPipeline_); thresholdPipeline_ = nullptr; }
        if (thresholdBindGroupLayout_) { wgpuBindGroupLayoutRelease(thresholdBindGroupLayout_); thresholdBindGroupLayout_ = nullptr; }
    }

    void createBlurPipeline() {
        WGPUDevice device = ctx_.device();

        const char* shaderSource = R"(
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

        WGPUShaderSourceWGSL wgslSource = {};
        wgslSource.chain.sType = WGPUSType_ShaderSourceWGSL;
        wgslSource.code = toStringView(shaderSource);

        WGPUShaderModuleDescriptor shaderDesc = {};
        shaderDesc.nextInChain = &wgslSource.chain;
        WGPUShaderModule shaderModule = wgpuDeviceCreateShaderModule(device, &shaderDesc);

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
        blurBindGroupLayout_ = wgpuDeviceCreateBindGroupLayout(device, &layoutDesc);

        WGPUPipelineLayoutDescriptor pipelineLayoutDesc = {};
        pipelineLayoutDesc.bindGroupLayoutCount = 1;
        pipelineLayoutDesc.bindGroupLayouts = &blurBindGroupLayout_;
        WGPUPipelineLayout pipelineLayout = wgpuDeviceCreatePipelineLayout(device, &pipelineLayoutDesc);

        WGPUColorTargetState colorTarget = {};
        colorTarget.format = WGPUTextureFormat_RGBA16Float;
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

        blurPipeline_ = wgpuDeviceCreateRenderPipeline(device, &pipelineDesc);

        // Create bind groups for each blur level
        for (int i = 0; i < kMaxBlurLevels; i++) {
            size_t idx = static_cast<size_t>(i);

            // Horizontal blur
            WGPUBindGroupEntry entriesH[3] = {};
            entriesH[0].binding = 0;
            entriesH[0].buffer = blurUniformBuffer_;
            entriesH[0].size = 16;
            entriesH[1].binding = 1;
            entriesH[1].textureView = (i == 0) ? thresholdTextureView_ : blurTextureViewsB_[idx - 1];
            entriesH[2].binding = 2;
            entriesH[2].sampler = sampler_;

            WGPUBindGroupDescriptor bgDescH = {};
            bgDescH.layout = blurBindGroupLayout_;
            bgDescH.entryCount = 3;
            bgDescH.entries = entriesH;
            blurBindGroupsH_[idx] = wgpuDeviceCreateBindGroup(device, &bgDescH);

            // Vertical blur
            WGPUBindGroupEntry entriesV[3] = {};
            entriesV[0].binding = 0;
            entriesV[0].buffer = blurUniformBuffer_;
            entriesV[0].size = 16;
            entriesV[1].binding = 1;
            entriesV[1].textureView = blurTextureViewsA_[idx];
            entriesV[2].binding = 2;
            entriesV[2].sampler = sampler_;

            WGPUBindGroupDescriptor bgDescV = {};
            bgDescV.layout = blurBindGroupLayout_;
            bgDescV.entryCount = 3;
            bgDescV.entries = entriesV;
            blurBindGroupsV_[idx] = wgpuDeviceCreateBindGroup(device, &bgDescV);
        }

        wgpuPipelineLayoutRelease(pipelineLayout);
        wgpuShaderModuleRelease(shaderModule);
    }

    void releaseBlurPipeline() {
        for (auto& bg : blurBindGroupsH_) if (bg) { wgpuBindGroupRelease(bg); bg = nullptr; }
        for (auto& bg : blurBindGroupsV_) if (bg) { wgpuBindGroupRelease(bg); bg = nullptr; }
        if (blurPipeline_) { wgpuRenderPipelineRelease(blurPipeline_); blurPipeline_ = nullptr; }
        if (blurBindGroupLayout_) { wgpuBindGroupLayoutRelease(blurBindGroupLayout_); blurBindGroupLayout_ = nullptr; }
    }

    void createCompositePipeline() {
        WGPUDevice device = ctx_.device();

        const char* shaderSource = R"(
struct Uniforms {
    intensity: f32,
    activeLevels: f32,
}

@group(0) @binding(0) var<uniform> uniforms: Uniforms;
@group(0) @binding(1) var sceneTexture: texture_2d<f32>;
@group(0) @binding(2) var bloom0: texture_2d<f32>;
@group(0) @binding(3) var bloom1: texture_2d<f32>;
@group(0) @binding(4) var bloom2: texture_2d<f32>;
@group(0) @binding(5) var bloom3: texture_2d<f32>;
@group(0) @binding(6) var inputSampler: sampler;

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
    // Levels >= activeLevels weren't blurred this frame (stale) - exclude them
    let n = uniforms.activeLevels;
    let bloom = (b0 * 0.5 + b1 * 0.3 * step(1.5, n) + b2 * 0.2 * step(2.5, n) + b3 * 0.1 * step(3.5, n))
                * uniforms.intensity;
    var result = scene.rgb + bloom.rgb;
    result = result / (result + vec3f(1.0));
    result = pow(result, vec3f(1.0 / 2.2));
    return vec4f(result, 1.0);
}
)";

        WGPUShaderSourceWGSL wgslSource = {};
        wgslSource.chain.sType = WGPUSType_ShaderSourceWGSL;
        wgslSource.code = toStringView(shaderSource);

        WGPUShaderModuleDescriptor shaderDesc = {};
        shaderDesc.nextInChain = &wgslSource.chain;
        WGPUShaderModule shaderModule = wgpuDeviceCreateShaderModule(device, &shaderDesc);

        // Bind group layout
        WGPUBindGroupLayoutEntry layoutEntries[7] = {};
        layoutEntries[0].binding = 0;
        layoutEntries[0].visibility = WGPUShaderStage_Fragment;
        layoutEntries[0].buffer.type = WGPUBufferBindingType_Uniform;

        for (int i = 1; i <= 5; i++) {
            layoutEntries[i].binding = static_cast<uint32_t>(i);
            layoutEntries[i].visibility = WGPUShaderStage_Fragment;
            layoutEntries[i].texture.sampleType = WGPUTextureSampleType_Float;
            layoutEntries[i].texture.viewDimension = WGPUTextureViewDimension_2D;
        }

        layoutEntries[6].binding = 6;
        layoutEntries[6].visibility = WGPUShaderStage_Fragment;
        layoutEntries[6].sampler.type = WGPUSamplerBindingType_Filtering;

        WGPUBindGroupLayoutDescriptor layoutDesc = {};
        layoutDesc.entryCount = 7;
        layoutDesc.entries = layoutEntries;
        compositeBindGroupLayout_ = wgpuDeviceCreateBindGroupLayout(device, &layoutDesc);

        WGPUPipelineLayoutDescriptor pipelineLayoutDesc = {};
        pipelineLayoutDesc.bindGroupLayoutCount = 1;
        pipelineLayoutDesc.bindGroupLayouts = &compositeBindGroupLayout_;
        WGPUPipelineLayout pipelineLayout = wgpuDeviceCreatePipelineLayout(device, &pipelineLayoutDesc);

        WGPUColorTargetState colorTarget = {};
        colorTarget.format = window_->surfaceFormat();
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

        compositePipeline_ = wgpuDeviceCreateRenderPipeline(device, &pipelineDesc);

        // Create bind group
        createCompositeBindGroup();

        wgpuPipelineLayoutRelease(pipelineLayout);
        wgpuShaderModuleRelease(shaderModule);
    }

    void createCompositeBindGroup() {
        WGPUBindGroupEntry bindEntries[7] = {};
        bindEntries[0].binding = 0;
        bindEntries[0].buffer = compositeUniformBuffer_;
        bindEntries[0].size = 16;

        bindEntries[1].binding = 1;
        bindEntries[1].textureView = sceneResolveView_;

        bindEntries[2].binding = 2;
        bindEntries[2].textureView = blurTextureViewsB_[0];

        bindEntries[3].binding = 3;
        bindEntries[3].textureView = blurTextureViewsB_[1];

        bindEntries[4].binding = 4;
        bindEntries[4].textureView = blurTextureViewsB_[2];

        bindEntries[5].binding = 5;
        bindEntries[5].textureView = blurTextureViewsB_[3];

        bindEntries[6].binding = 6;
        bindEntries[6].sampler = sampler_;

        WGPUBindGroupDescriptor bindGroupDesc = {};
        bindGroupDesc.layout = compositeBindGroupLayout_;
        bindGroupDesc.entryCount = 7;
        bindGroupDesc.entries = bindEntries;
        compositeBindGroup_ = wgpuDeviceCreateBindGroup(ctx_.device(), &bindGroupDesc);
    }

    void releaseCompositeBindGroup() {
        if (compositeBindGroup_) { wgpuBindGroupRelease(compositeBindGroup_); compositeBindGroup_ = nullptr; }
    }

    void releaseCompositePipeline() {
        releaseCompositeBindGroup();
        if (compositePipeline_) { wgpuRenderPipelineRelease(compositePipeline_); compositePipeline_ = nullptr; }
        if (compositeBindGroupLayout_) { wgpuBindGroupLayoutRelease(compositeBindGroupLayout_); compositeBindGroupLayout_ = nullptr; }
    }

    // ========== Render Passes ==========

    void renderScenePass() {
        // Update uniforms
        struct SceneUniforms {
            float mvp[16];
            float time;
            float padding[3];
        } uniforms;

        glm::mat4 view = glm::lookAt(
            glm::vec3(0.0f, 2.0f, 5.0f),
            glm::vec3(0.0f, 0.0f, 0.0f),
            glm::vec3(0.0f, 1.0f, 0.0f)
        );
        float aspect = static_cast<float>(renderWidth_) / static_cast<float>(renderHeight_);
        glm::mat4 proj = glm::perspective(glm::radians(45.0f), aspect, 0.1f, 100.0f);
        glm::mat4 mvp = proj * view;

        std::memcpy(uniforms.mvp, glm::value_ptr(mvp), 64);
        uniforms.time = time_;

        wgpuQueueWriteBuffer(ctx_.queue(), sceneUniformBuffer_, 0, &uniforms, sizeof(uniforms));

        // Setup render pass
        WGPUDevice device = ctx_.device();
        WGPUCommandEncoder commandEncoder = wgpuDeviceCreateCommandEncoder(device, nullptr);

        WGPURenderPassColorAttachment colorAttachment = {};
        colorAttachment.depthSlice = WGPU_DEPTH_SLICE_UNDEFINED;
        colorAttachment.loadOp = WGPULoadOp_Clear;
        colorAttachment.clearValue = {0.02f, 0.02f, 0.05f, 1.0f};

        if (sampleCount_ > 1) {
            // MSAA: render to MSAA texture, resolve to resolve texture
            colorAttachment.view = sceneMsaaView_;
            colorAttachment.resolveTarget = sceneResolveView_;
            colorAttachment.storeOp = WGPUStoreOp_Discard;  // MSAA texture discarded after resolve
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
        wgpuRenderPassEncoderSetPipeline(pass, scenePipeline_);
        wgpuRenderPassEncoderSetBindGroup(pass, 0, sceneBindGroup_, 0, nullptr);
        wgpuRenderPassEncoderSetVertexBuffer(pass, 0, vertexBuffer_, 0, sizeof(float) * 9 * 36 * 3);
        wgpuRenderPassEncoderDraw(pass, 36 * 3, 1, 0, 0);
        wgpuRenderPassEncoderEnd(pass);
        wgpuRenderPassEncoderRelease(pass);

        WGPUCommandBuffer commands = wgpuCommandEncoderFinish(commandEncoder, nullptr);
        wgpuQueueSubmit(ctx_.queue(), 1, &commands);
        wgpuCommandBufferRelease(commands);
        wgpuCommandEncoderRelease(commandEncoder);
    }

    void renderThresholdPass() {
        struct ThresholdUniforms {
            float threshold;
            float padding[3];
        } uniforms;
        uniforms.threshold = threshold_;
        wgpuQueueWriteBuffer(ctx_.queue(), thresholdUniformBuffer_, 0, &uniforms, sizeof(uniforms));

        WGPUDevice device = ctx_.device();
        WGPUCommandEncoder commandEncoder = wgpuDeviceCreateCommandEncoder(device, nullptr);

        WGPURenderPassColorAttachment colorAttachment = {};
        colorAttachment.view = thresholdTextureView_;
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
        wgpuQueueSubmit(ctx_.queue(), 1, &commands);
        wgpuCommandBufferRelease(commands);
        wgpuCommandEncoderRelease(commandEncoder);
    }

    void renderBlurPasses() {
        WGPUDevice device = ctx_.device();

        for (int level = 0; level < blurPasses_; level++) {
            uint32_t w = renderWidth_ >> (level + 1);
            uint32_t h = renderHeight_ >> (level + 1);
            if (w < 1) w = 1;
            if (h < 1) h = 1;
            float pixelSizeX = 1.0f / static_cast<float>(w);
            float pixelSizeY = 1.0f / static_cast<float>(h);

            // Horizontal blur
            {
                struct BlurUniforms { float direction[2]; float padding[2]; } uniforms;
                uniforms.direction[0] = pixelSizeX;
                uniforms.direction[1] = 0.0f;
                wgpuQueueWriteBuffer(ctx_.queue(), blurUniformBuffer_, 0, &uniforms, sizeof(uniforms));

                WGPUCommandEncoder commandEncoder = wgpuDeviceCreateCommandEncoder(device, nullptr);

                WGPURenderPassColorAttachment colorAttachment = {};
                colorAttachment.view = blurTextureViewsA_[static_cast<size_t>(level)];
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
                wgpuQueueSubmit(ctx_.queue(), 1, &commands);
                wgpuCommandBufferRelease(commands);
                wgpuCommandEncoderRelease(commandEncoder);
            }

            // Vertical blur
            {
                struct BlurUniforms { float direction[2]; float padding[2]; } uniforms;
                uniforms.direction[0] = 0.0f;
                uniforms.direction[1] = pixelSizeY;
                wgpuQueueWriteBuffer(ctx_.queue(), blurUniformBuffer_, 0, &uniforms, sizeof(uniforms));

                WGPUCommandEncoder commandEncoder = wgpuDeviceCreateCommandEncoder(device, nullptr);

                WGPURenderPassColorAttachment colorAttachment = {};
                colorAttachment.view = blurTextureViewsB_[static_cast<size_t>(level)];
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
                wgpuQueueSubmit(ctx_.queue(), 1, &commands);
                wgpuCommandBufferRelease(commands);
                wgpuCommandEncoderRelease(commandEncoder);
            }
        }
    }
};
