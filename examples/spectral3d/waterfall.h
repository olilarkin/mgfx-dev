#pragma once

#include "visualizer_base.h"
#include "spectral_history.h"
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <vector>
#include <cstring>
#include <cmath>

#ifdef MGFX_HAS_IMGUI
#include <imgui.h>
#endif

// Forward declaration
inline WGPUStringView toStringView3D(const char* str);

// Waterfall Visualizer - Scrolling 3D surface showing spectrum over time
// Uses a texture for the height field, rendered as a grid mesh
class WaterfallVisualizer : public VisualizerBase {
public:
    static constexpr size_t kHistorySize = 128;
    static constexpr size_t kMaxBins = 256;

    WaterfallVisualizer() = default;

    ~WaterfallVisualizer() override {
        releaseResources();
    }

    const char* name() const override { return "Waterfall"; }

    void initialize(WGPUDevice device, WGPUQueue queue,
                   WGPUTextureFormat colorFormat,
                   WGPUTextureFormat depthFormat,
                   int sampleCount) override {
        device_ = device;
        queue_ = queue;
        colorFormat_ = colorFormat;
        depthFormat_ = depthFormat;
        sampleCount_ = sampleCount;

        createTexture();
        createPipeline();
        createBuffers();
    }

    void render(WGPURenderPassEncoder encoder,
               const glm::mat4& viewProj,
               const glm::vec3& cameraPos) override {
        if (!visible_ || !pipeline_) return;

        (void)cameraPos;

        // Update uniform buffer
        glm::mat4 model = glm::translate(glm::mat4(1.0f), position_);
        model = glm::scale(model, scale_);
        glm::mat4 mvp = viewProj * model;

        Uniforms uniforms{};
        std::memcpy(uniforms.mvp, glm::value_ptr(mvp), sizeof(uniforms.mvp));
        uniforms.time = time_;
        uniforms.heightScale = heightScale_;
        uniforms.gridWidth = static_cast<float>(kMaxBins);
        uniforms.gridDepth = static_cast<float>(kHistorySize);

        wgpuQueueWriteBuffer(queue_, uniformBuffer_, 0, &uniforms, sizeof(uniforms));

        // Draw grid mesh
        wgpuRenderPassEncoderSetPipeline(encoder, pipeline_);
        wgpuRenderPassEncoderSetBindGroup(encoder, 0, bindGroup_, 0, nullptr);
        wgpuRenderPassEncoderSetVertexBuffer(encoder, 0, vertexBuffer_, 0, vertexCount_ * sizeof(GridVertex));
        wgpuRenderPassEncoderSetIndexBuffer(encoder, indexBuffer_, WGPUIndexFormat_Uint32, 0, indexCount_ * sizeof(uint32_t));
        wgpuRenderPassEncoderDrawIndexed(encoder, static_cast<uint32_t>(indexCount_), 1, 0, 0, 0);
    }

    void onImGui() override {
#ifdef MGFX_HAS_IMGUI
        ImGui::SliderFloat("Height Scale", &heightScale_, 0.1f, 3.0f);
        ImGui::SliderFloat("Smoothing", &smoothing_, 0.0f, 0.99f);
#endif
    }

    // Special update method that takes full history
    template <size_t NumBins, size_t HistSize>
    void updateFromHistory(const SpectralHistory<NumBins, HistSize>& history, float deltaTime) {
        time_ += deltaTime;

        size_t copyHistory = std::min(HistSize, kHistorySize);

        // Logarithmic frequency mapping parameters
        float minFreq = 20.0f;
        float maxFreq = 20000.0f;
        float sampleRate = 44100.0f;
        float binFreqStep = sampleRate / (static_cast<float>(NumBins) * 2.0f);
        float logMin = std::log10(minFreq);
        float logMax = std::log10(maxFreq);

        for (size_t h = 0; h < copyHistory; h++) {
            const float* frame = history.getFrame(h);
            for (size_t b = 0; b < kMaxBins; b++) {
                // Map texture bin to logarithmic frequency
                float t_log = static_cast<float>(b) / static_cast<float>(kMaxBins - 1);
                float freq = std::pow(10.0f, logMin + t_log * (logMax - logMin));

                // Map frequency to linear FFT bin
                size_t srcIdx = static_cast<size_t>(freq / binFreqStep);
                srcIdx = std::min(srcIdx, NumBins - 1);

                float target = frame[srcIdx];
                size_t idx = h * kMaxBins + b;
                float current = textureData_[idx];
                textureData_[idx] = current + (target - current) * (1.0f - smoothing_);
            }
        }

        // Upload to GPU texture
        updateTexture();
    }

protected:
    void updateImpl(const float* currentFrame, size_t numBins,
                   size_t historySize, float deltaTime) override {
        (void)currentFrame;
        (void)numBins;
        (void)historySize;
        time_ += deltaTime;
    }

private:
    struct GridVertex {
        float position[3];  // Grid position (x, 0, z)
        float uv[2];        // Texture coordinates
    };

    struct Uniforms {
        float mvp[16];
        float time;
        float heightScale;
        float gridWidth;
        float gridDepth;
    };

    void createTexture() {
        // R16Float texture for height data
        WGPUTextureDescriptor texDesc = {};
        texDesc.size = {kMaxBins, kHistorySize, 1};
        texDesc.mipLevelCount = 1;
        texDesc.sampleCount = 1;
        texDesc.dimension = WGPUTextureDimension_2D;
        texDesc.format = WGPUTextureFormat_R16Float;
        texDesc.usage = WGPUTextureUsage_TextureBinding | WGPUTextureUsage_CopyDst;

        heightTexture_ = wgpuDeviceCreateTexture(device_, &texDesc);

        WGPUTextureViewDescriptor viewDesc = {};
        viewDesc.format = WGPUTextureFormat_R16Float;
        viewDesc.dimension = WGPUTextureViewDimension_2D;
        viewDesc.mipLevelCount = 1;
        viewDesc.arrayLayerCount = 1;
        heightTextureView_ = wgpuTextureCreateView(heightTexture_, &viewDesc);

        WGPUSamplerDescriptor samplerDesc = {};
        samplerDesc.addressModeU = WGPUAddressMode_ClampToEdge;
        samplerDesc.addressModeV = WGPUAddressMode_ClampToEdge;
        samplerDesc.magFilter = WGPUFilterMode_Linear;
        samplerDesc.minFilter = WGPUFilterMode_Linear;
        samplerDesc.maxAnisotropy = 1;
        sampler_ = wgpuDeviceCreateSampler(device_, &samplerDesc);

        // Initialize texture data
        textureData_.resize(kMaxBins * kHistorySize, 0.0f);
        textureDataHalf_.resize(kMaxBins * kHistorySize);
    }

    void updateTexture() {
        // Convert float to half-float
        for (size_t i = 0; i < textureData_.size(); i++) {
            textureDataHalf_[i] = floatToHalf(textureData_[i]);
        }

        WGPUTexelCopyBufferLayout layout = {};
        layout.bytesPerRow = kMaxBins * sizeof(uint16_t);
        layout.rowsPerImage = kHistorySize;

        WGPUTexelCopyTextureInfo dest = {};
        dest.texture = heightTexture_;

        WGPUExtent3D extent = {kMaxBins, kHistorySize, 1};
        wgpuQueueWriteTexture(queue_, &dest,
                              textureDataHalf_.data(), textureDataHalf_.size() * sizeof(uint16_t),
                              &layout, &extent);
    }

    static uint16_t floatToHalf(float value) {
        uint32_t f;
        std::memcpy(&f, &value, sizeof(f));
        uint32_t sign = (f >> 16) & 0x8000;
        int32_t exponent = ((f >> 23) & 0xFF) - 127 + 15;
        uint32_t mantissa = f & 0x7FFFFF;

        if (exponent <= 0) {
            return static_cast<uint16_t>(sign);
        } else if (exponent >= 31) {
            return static_cast<uint16_t>(sign | 0x7C00);
        }

        return static_cast<uint16_t>(sign | (static_cast<uint32_t>(exponent) << 10) | (mantissa >> 13));
    }

    void createPipeline() {
        const char* shaderSource = R"(
struct Uniforms {
    mvp: mat4x4f,
    time: f32,
    heightScale: f32,
    gridWidth: f32,
    gridDepth: f32,
}

@group(0) @binding(0) var<uniform> uniforms: Uniforms;
@group(0) @binding(1) var heightTex: texture_2d<f32>;
@group(0) @binding(2) var heightSampler: sampler;

struct VertexInput {
    @location(0) position: vec3f,
    @location(1) uv: vec2f,
}

struct VertexOutput {
    @builtin(position) position: vec4f,
    @location(0) color: vec3f,
    @location(1) uv: vec2f,
}

// Viridis-like colormap
fn viridis(t: f32) -> vec3f {
    let c0 = vec3f(0.267, 0.005, 0.329);
    let c1 = vec3f(0.283, 0.141, 0.458);
    let c2 = vec3f(0.254, 0.265, 0.530);
    let c3 = vec3f(0.164, 0.471, 0.558);
    let c4 = vec3f(0.135, 0.659, 0.518);
    let c5 = vec3f(0.478, 0.821, 0.318);
    let c6 = vec3f(0.993, 0.906, 0.144);

    let tc = clamp(t, 0.0, 1.0);
    if (tc < 0.167) { return mix(c0, c1, tc * 6.0); }
    if (tc < 0.333) { return mix(c1, c2, (tc - 0.167) * 6.0); }
    if (tc < 0.5) { return mix(c2, c3, (tc - 0.333) * 6.0); }
    if (tc < 0.667) { return mix(c3, c4, (tc - 0.5) * 6.0); }
    if (tc < 0.833) { return mix(c4, c5, (tc - 0.667) * 6.0); }
    return mix(c5, c6, (tc - 0.833) * 6.0);
}

@vertex
fn vs_main(in: VertexInput) -> VertexOutput {
    var out: VertexOutput;

    // Sample height from texture
    let height = textureSampleLevel(heightTex, heightSampler, in.uv, 0.0).r;

    // Apply height to Y position
    var pos = in.position;
    pos.y = height * uniforms.heightScale;

    out.position = uniforms.mvp * vec4f(pos, 1.0);
    out.color = viridis(height);
    out.uv = in.uv;
    return out;
}

@fragment
fn fs_main(in: VertexOutput) -> @location(0) vec4f {
    // Add slight gradient based on depth for visual interest
    let depth = 1.0 - in.uv.y * 0.3;
    return vec4f(in.color * depth, 1.0);
}
)";

        WGPUShaderSourceWGSL wgslSource = {};
        wgslSource.chain.sType = WGPUSType_ShaderSourceWGSL;
        wgslSource.code = toStringView3D(shaderSource);

        WGPUShaderModuleDescriptor shaderDesc = {};
        shaderDesc.nextInChain = &wgslSource.chain;
        shaderModule_ = wgpuDeviceCreateShaderModule(device_, &shaderDesc);

        // Bind group layout
        WGPUBindGroupLayoutEntry layoutEntries[3] = {};
        layoutEntries[0].binding = 0;
        layoutEntries[0].visibility = WGPUShaderStage_Vertex;
        layoutEntries[0].buffer.type = WGPUBufferBindingType_Uniform;

        layoutEntries[1].binding = 1;
        layoutEntries[1].visibility = WGPUShaderStage_Vertex;
        layoutEntries[1].texture.sampleType = WGPUTextureSampleType_Float;
        layoutEntries[1].texture.viewDimension = WGPUTextureViewDimension_2D;

        layoutEntries[2].binding = 2;
        layoutEntries[2].visibility = WGPUShaderStage_Vertex;
        layoutEntries[2].sampler.type = WGPUSamplerBindingType_Filtering;

        WGPUBindGroupLayoutDescriptor layoutDesc = {};
        layoutDesc.entryCount = 3;
        layoutDesc.entries = layoutEntries;
        bindGroupLayout_ = wgpuDeviceCreateBindGroupLayout(device_, &layoutDesc);

        WGPUPipelineLayoutDescriptor plDesc = {};
        plDesc.bindGroupLayoutCount = 1;
        plDesc.bindGroupLayouts = &bindGroupLayout_;
        WGPUPipelineLayout pipelineLayout = wgpuDeviceCreatePipelineLayout(device_, &plDesc);

        // Vertex attributes
        WGPUVertexAttribute attrs[2] = {};
        attrs[0].format = WGPUVertexFormat_Float32x3;
        attrs[0].offset = offsetof(GridVertex, position);
        attrs[0].shaderLocation = 0;
        attrs[1].format = WGPUVertexFormat_Float32x2;
        attrs[1].offset = offsetof(GridVertex, uv);
        attrs[1].shaderLocation = 1;

        WGPUVertexBufferLayout vertexLayout = {};
        vertexLayout.arrayStride = sizeof(GridVertex);
        vertexLayout.stepMode = WGPUVertexStepMode_Vertex;
        vertexLayout.attributeCount = 2;
        vertexLayout.attributes = attrs;

        WGPUColorTargetState colorTarget = {};
        colorTarget.format = colorFormat_;
        colorTarget.writeMask = WGPUColorWriteMask_All;

        WGPUFragmentState fragment = {};
        fragment.module = shaderModule_;
        fragment.entryPoint = toStringView3D("fs_main");
        fragment.targetCount = 1;
        fragment.targets = &colorTarget;

        WGPUDepthStencilState depthState = {};
        depthState.format = depthFormat_;
        depthState.depthWriteEnabled = WGPUOptionalBool_True;
        depthState.depthCompare = WGPUCompareFunction_Less;

        WGPURenderPipelineDescriptor pipelineDesc = {};
        pipelineDesc.layout = pipelineLayout;
        pipelineDesc.vertex.module = shaderModule_;
        pipelineDesc.vertex.entryPoint = toStringView3D("vs_main");
        pipelineDesc.vertex.bufferCount = 1;
        pipelineDesc.vertex.buffers = &vertexLayout;
        pipelineDesc.primitive.topology = WGPUPrimitiveTopology_TriangleList;
        pipelineDesc.primitive.cullMode = WGPUCullMode_None;  // Double-sided for visibility
        pipelineDesc.depthStencil = &depthState;
        pipelineDesc.multisample.count = static_cast<uint32_t>(sampleCount_);
        pipelineDesc.multisample.mask = ~0u;
        pipelineDesc.fragment = &fragment;

        pipeline_ = wgpuDeviceCreateRenderPipeline(device_, &pipelineDesc);
        wgpuPipelineLayoutRelease(pipelineLayout);
    }

    void createBuffers() {
        // Create grid mesh vertices
        std::vector<GridVertex> vertices;
        std::vector<uint32_t> indices;

        size_t gridW = 64;  // Reduced resolution grid
        size_t gridD = 64;

        for (size_t z = 0; z <= gridD; z++) {
            for (size_t x = 0; x <= gridW; x++) {
                GridVertex v;
                // Map to -2 to 2 range
                v.position[0] = (static_cast<float>(x) / static_cast<float>(gridW) - 0.5f) * 4.0f;
                v.position[1] = 0.0f;
                v.position[2] = (static_cast<float>(z) / static_cast<float>(gridD) - 0.5f) * 4.0f;
                v.uv[0] = static_cast<float>(x) / static_cast<float>(gridW);
                v.uv[1] = static_cast<float>(z) / static_cast<float>(gridD);
                vertices.push_back(v);
            }
        }

        // Create indices for triangles
        for (size_t z = 0; z < gridD; z++) {
            for (size_t x = 0; x < gridW; x++) {
                uint32_t topLeft = static_cast<uint32_t>(z * (gridW + 1) + x);
                uint32_t topRight = topLeft + 1;
                uint32_t bottomLeft = static_cast<uint32_t>((z + 1) * (gridW + 1) + x);
                uint32_t bottomRight = bottomLeft + 1;

                // First triangle
                indices.push_back(topLeft);
                indices.push_back(bottomLeft);
                indices.push_back(topRight);

                // Second triangle
                indices.push_back(topRight);
                indices.push_back(bottomLeft);
                indices.push_back(bottomRight);
            }
        }

        vertexCount_ = vertices.size();
        indexCount_ = indices.size();

        WGPUBufferDescriptor vbDesc = {};
        vbDesc.size = vertices.size() * sizeof(GridVertex);
        vbDesc.usage = WGPUBufferUsage_Vertex | WGPUBufferUsage_CopyDst;
        vertexBuffer_ = wgpuDeviceCreateBuffer(device_, &vbDesc);
        wgpuQueueWriteBuffer(queue_, vertexBuffer_, 0, vertices.data(), vertices.size() * sizeof(GridVertex));

        WGPUBufferDescriptor ibDesc = {};
        ibDesc.size = indices.size() * sizeof(uint32_t);
        ibDesc.usage = WGPUBufferUsage_Index | WGPUBufferUsage_CopyDst;
        indexBuffer_ = wgpuDeviceCreateBuffer(device_, &ibDesc);
        wgpuQueueWriteBuffer(queue_, indexBuffer_, 0, indices.data(), indices.size() * sizeof(uint32_t));

        // Uniform buffer
        WGPUBufferDescriptor ubDesc = {};
        ubDesc.size = sizeof(Uniforms);
        ubDesc.usage = WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst;
        uniformBuffer_ = wgpuDeviceCreateBuffer(device_, &ubDesc);

        // Create bind group
        WGPUBindGroupEntry entries[3] = {};
        entries[0].binding = 0;
        entries[0].buffer = uniformBuffer_;
        entries[0].size = sizeof(Uniforms);

        entries[1].binding = 1;
        entries[1].textureView = heightTextureView_;

        entries[2].binding = 2;
        entries[2].sampler = sampler_;

        WGPUBindGroupDescriptor bgDesc = {};
        bgDesc.layout = bindGroupLayout_;
        bgDesc.entryCount = 3;
        bgDesc.entries = entries;
        bindGroup_ = wgpuDeviceCreateBindGroup(device_, &bgDesc);
    }

    void releaseResources() {
        if (bindGroup_) wgpuBindGroupRelease(bindGroup_);
        if (bindGroupLayout_) wgpuBindGroupLayoutRelease(bindGroupLayout_);
        if (uniformBuffer_) wgpuBufferRelease(uniformBuffer_);
        if (indexBuffer_) wgpuBufferRelease(indexBuffer_);
        if (vertexBuffer_) wgpuBufferRelease(vertexBuffer_);
        if (sampler_) wgpuSamplerRelease(sampler_);
        if (heightTextureView_) wgpuTextureViewRelease(heightTextureView_);
        if (heightTexture_) wgpuTextureRelease(heightTexture_);
        if (pipeline_) wgpuRenderPipelineRelease(pipeline_);
        if (shaderModule_) wgpuShaderModuleRelease(shaderModule_);
    }

    // GPU resources
    WGPUDevice device_ = nullptr;
    WGPUQueue queue_ = nullptr;
    WGPUTextureFormat colorFormat_ = WGPUTextureFormat_BGRA8Unorm;
    WGPUTextureFormat depthFormat_ = WGPUTextureFormat_Depth24Plus;
    int sampleCount_ = 1;

    WGPUShaderModule shaderModule_ = nullptr;
    WGPURenderPipeline pipeline_ = nullptr;
    WGPUBindGroupLayout bindGroupLayout_ = nullptr;
    WGPUBindGroup bindGroup_ = nullptr;
    WGPUBuffer vertexBuffer_ = nullptr;
    WGPUBuffer indexBuffer_ = nullptr;
    WGPUBuffer uniformBuffer_ = nullptr;

    WGPUTexture heightTexture_ = nullptr;
    WGPUTextureView heightTextureView_ = nullptr;
    WGPUSampler sampler_ = nullptr;

    size_t vertexCount_ = 0;
    size_t indexCount_ = 0;

    // Height data
    std::vector<float> textureData_;
    std::vector<uint16_t> textureDataHalf_;

    // Parameters
    float time_ = 0.0f;
    float heightScale_ = 1.5f;
    float smoothing_ = 0.85f;
};
