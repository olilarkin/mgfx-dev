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

inline WGPUStringView toStringView3D(const char* str);

// Aurora Borealis - Flowing curtains of colored light
class AuroraVisualizer : public VisualizerBase {
public:
    static constexpr size_t kMaxBins = 128;
    static constexpr size_t kCurtains = 5;
    static constexpr size_t kSegments = 64;

    ~AuroraVisualizer() override { releaseResources(); }

    const char* name() const override { return "Aurora Borealis"; }

    void initialize(WGPUDevice device, WGPUQueue queue,
                   WGPUTextureFormat colorFormat, WGPUTextureFormat depthFormat,
                   int sampleCount) override {
        device_ = device;
        queue_ = queue;
        colorFormat_ = colorFormat;
        depthFormat_ = depthFormat;
        sampleCount_ = sampleCount;
        createPipeline();
        createBuffers();
    }

    void render(WGPURenderPassEncoder encoder, const glm::mat4& viewProj,
               const glm::vec3& cameraPos) override {
        if (!visible_ || !pipeline_) return;
        (void)cameraPos;

        glm::mat4 model = glm::translate(glm::mat4(1.0f), position_);
        model = glm::scale(model, scale_);
        glm::mat4 mvp = viewProj * model;

        Uniforms uniforms{};
        std::memcpy(uniforms.mvp, glm::value_ptr(mvp), sizeof(uniforms.mvp));
        uniforms.time = time_;

        wgpuQueueWriteBuffer(queue_, uniformBuffer_, 0, &uniforms, sizeof(uniforms));

        wgpuRenderPassEncoderSetPipeline(encoder, pipeline_);
        wgpuRenderPassEncoderSetBindGroup(encoder, 0, bindGroup_, 0, nullptr);
        wgpuRenderPassEncoderSetVertexBuffer(encoder, 0, vertexBuffer_, 0,
            vertexCount_ * sizeof(AuroraVertex));
        wgpuRenderPassEncoderSetIndexBuffer(encoder, indexBuffer_, WGPUIndexFormat_Uint32, 0,
            indexCount_ * sizeof(uint32_t));
        wgpuRenderPassEncoderDrawIndexed(encoder, static_cast<uint32_t>(indexCount_), 1, 0, 0, 0);
    }

    void onImGui() override {
#ifdef MGFX_HAS_IMGUI
        ImGui::SliderFloat("Width", &width_, 2.0f, 10.0f);
        ImGui::SliderFloat("Height", &height_, 1.0f, 5.0f);
        ImGui::SliderFloat("Wave Speed", &waveSpeed_, 0.5f, 3.0f);
        ImGui::SliderFloat("Wave Scale", &waveScale_, 0.1f, 1.0f);
        ImGui::SliderFloat("Intensity", &intensity_, 0.5f, 3.0f);
        ImGui::SliderFloat("Smoothing", &smoothing_, 0.0f, 0.99f);
#endif
    }

    template <size_t NumBins, size_t HistSize>
    void updateFromHistory(const SpectralHistory<NumBins, HistSize>& history, float deltaTime) {
        time_ += deltaTime;

        const float* frame = history.getFrame(0);

        // Smooth spectrum data
        for (size_t i = 0; i < NumBins && i < kMaxBins; i++) {
            smoothedData_[i] = smoothedData_[i] + (frame[i] - smoothedData_[i]) * (1.0f - smoothing_);
        }

        vertexCount_ = 0;
        indexCount_ = 0;

        for (size_t curtain = 0; curtain < kCurtains; curtain++) {
            float z = -static_cast<float>(curtain) * 0.5f;
            float curtainPhase = static_cast<float>(curtain) * 0.5f;

            size_t baseVertex = vertexCount_;

            for (size_t seg = 0; seg <= kSegments; seg++) {
                float t = static_cast<float>(seg) / static_cast<float>(kSegments);
                float x = (t - 0.5f) * width_;

                // Map segment to frequency bin
                size_t bin = (seg * NumBins) / (kSegments + 1);
                bin = std::min(bin, std::min(NumBins - 1, kMaxBins - 1));
                float mag = smoothedData_[bin];

                // Wave motion
                float wave = std::sin(time_ * waveSpeed_ + t * 6.0f + curtainPhase) * waveScale_ * (0.5f + mag);

                // Aurora colors - greens and purples, ensure minimum brightness
                float hue = 0.3f + t * 0.2f + std::sin(time_ * 0.3f + curtainPhase) * 0.1f;
                float sat = 0.7f + mag * 0.3f;
                float val = (0.5f + mag * 0.5f) * intensity_;

                float r, g, b;
                hsvToRgb(hue, sat, val, r, g, b);

                // Bottom vertex (at ground)
                vertices_[vertexCount_].position[0] = x + wave * 0.5f;
                vertices_[vertexCount_].position[1] = 0.0f;
                vertices_[vertexCount_].position[2] = z;
                vertices_[vertexCount_].color[0] = r * 0.2f;
                vertices_[vertexCount_].color[1] = g * 0.2f;
                vertices_[vertexCount_].color[2] = b * 0.2f;
                vertices_[vertexCount_].alpha = 0.0f;
                vertexCount_++;

                // Top vertex (in sky)
                float topHeight = height_ * (0.5f + mag * 0.5f);
                vertices_[vertexCount_].position[0] = x + wave;
                vertices_[vertexCount_].position[1] = topHeight;
                vertices_[vertexCount_].position[2] = z + wave * 0.3f;
                vertices_[vertexCount_].color[0] = r;
                vertices_[vertexCount_].color[1] = g;
                vertices_[vertexCount_].color[2] = b;
                vertices_[vertexCount_].alpha = 0.3f + 0.7f * mag;
                vertexCount_++;
            }

            // Create indices for this curtain
            for (size_t seg = 0; seg < kSegments; seg++) {
                uint32_t bl = static_cast<uint32_t>(baseVertex + seg * 2);
                uint32_t tl = bl + 1;
                uint32_t br = bl + 2;
                uint32_t tr = bl + 3;

                indices_[indexCount_++] = bl;
                indices_[indexCount_++] = br;
                indices_[indexCount_++] = tl;
                indices_[indexCount_++] = tl;
                indices_[indexCount_++] = br;
                indices_[indexCount_++] = tr;
            }
        }

        wgpuQueueWriteBuffer(queue_, vertexBuffer_, 0, vertices_.data(),
            vertexCount_ * sizeof(AuroraVertex));
        wgpuQueueWriteBuffer(queue_, indexBuffer_, 0, indices_.data(),
            indexCount_ * sizeof(uint32_t));
    }

protected:
    void updateImpl(const float*, size_t, size_t, float dt) override { time_ += dt; }

private:
    struct AuroraVertex {
        float position[3];
        float color[3];
        float alpha;
        float padding;
    };

    struct Uniforms {
        float mvp[16];
        float time;
        float padding[3];
        float extra[4];  // Extra padding for WGSL alignment
    };

    static void hsvToRgb(float h, float s, float v, float& r, float& g, float& b) {
        int i = static_cast<int>(h * 6.0f);
        float f = h * 6.0f - static_cast<float>(i);
        float p = v * (1.0f - s);
        float q = v * (1.0f - f * s);
        float t = v * (1.0f - (1.0f - f) * s);

        switch (i % 6) {
            case 0: r = v; g = t; b = p; break;
            case 1: r = q; g = v; b = p; break;
            case 2: r = p; g = v; b = t; break;
            case 3: r = p; g = q; b = v; break;
            case 4: r = t; g = p; b = v; break;
            default: r = v; g = p; b = q; break;  // i % 6 == 5
        }
    }

    void createPipeline() {
        const char* shaderSource = R"(
struct Uniforms { mvp: mat4x4f, time: f32, padding: vec3f }
@group(0) @binding(0) var<uniform> uniforms: Uniforms;

struct VertexOutput {
    @builtin(position) position: vec4f,
    @location(0) color: vec3f,
    @location(1) alpha: f32,
}

@vertex
fn vs_main(@location(0) position: vec3f, @location(1) color: vec3f, @location(2) alpha: f32) -> VertexOutput {
    var out: VertexOutput;
    out.position = uniforms.mvp * vec4f(position, 1.0);
    out.color = color;
    out.alpha = alpha;
    return out;
}

@fragment
fn fs_main(in: VertexOutput) -> @location(0) vec4f {
    return vec4f(in.color, in.alpha);
}
)";

        WGPUShaderSourceWGSL wgslSource = {};
        wgslSource.chain.sType = WGPUSType_ShaderSourceWGSL;
        wgslSource.code = toStringView3D(shaderSource);
        WGPUShaderModuleDescriptor shaderDesc = {};
        shaderDesc.nextInChain = &wgslSource.chain;
        shaderModule_ = wgpuDeviceCreateShaderModule(device_, &shaderDesc);

        WGPUBindGroupLayoutEntry layoutEntry = {};
        layoutEntry.binding = 0;
        layoutEntry.visibility = WGPUShaderStage_Vertex;
        layoutEntry.buffer.type = WGPUBufferBindingType_Uniform;

        WGPUBindGroupLayoutDescriptor layoutDesc = {};
        layoutDesc.entryCount = 1;
        layoutDesc.entries = &layoutEntry;
        bindGroupLayout_ = wgpuDeviceCreateBindGroupLayout(device_, &layoutDesc);

        WGPUPipelineLayoutDescriptor plDesc = {};
        plDesc.bindGroupLayoutCount = 1;
        plDesc.bindGroupLayouts = &bindGroupLayout_;
        WGPUPipelineLayout pipelineLayout = wgpuDeviceCreatePipelineLayout(device_, &plDesc);

        WGPUVertexAttribute attrs[3] = {};
        attrs[0].format = WGPUVertexFormat_Float32x3;
        attrs[0].offset = offsetof(AuroraVertex, position);
        attrs[0].shaderLocation = 0;
        attrs[1].format = WGPUVertexFormat_Float32x3;
        attrs[1].offset = offsetof(AuroraVertex, color);
        attrs[1].shaderLocation = 1;
        attrs[2].format = WGPUVertexFormat_Float32;
        attrs[2].offset = offsetof(AuroraVertex, alpha);
        attrs[2].shaderLocation = 2;

        WGPUVertexBufferLayout vertexLayout = {};
        vertexLayout.arrayStride = sizeof(AuroraVertex);
        vertexLayout.stepMode = WGPUVertexStepMode_Vertex;
        vertexLayout.attributeCount = 3;
        vertexLayout.attributes = attrs;

        WGPUBlendState blend = {};
        blend.color.srcFactor = WGPUBlendFactor_SrcAlpha;
        blend.color.dstFactor = WGPUBlendFactor_One;
        blend.color.operation = WGPUBlendOperation_Add;
        blend.alpha.srcFactor = WGPUBlendFactor_One;
        blend.alpha.dstFactor = WGPUBlendFactor_One;
        blend.alpha.operation = WGPUBlendOperation_Add;

        WGPUColorTargetState colorTarget = {};
        colorTarget.format = colorFormat_;
        colorTarget.blend = &blend;
        colorTarget.writeMask = WGPUColorWriteMask_All;

        WGPUFragmentState fragment = {};
        fragment.module = shaderModule_;
        fragment.entryPoint = toStringView3D("fs_main");
        fragment.targetCount = 1;
        fragment.targets = &colorTarget;

        WGPUDepthStencilState depthState = {};
        depthState.format = depthFormat_;
        depthState.depthWriteEnabled = WGPUOptionalBool_False;
        depthState.depthCompare = WGPUCompareFunction_Less;

        WGPURenderPipelineDescriptor pipelineDesc = {};
        pipelineDesc.layout = pipelineLayout;
        pipelineDesc.vertex.module = shaderModule_;
        pipelineDesc.vertex.entryPoint = toStringView3D("vs_main");
        pipelineDesc.vertex.bufferCount = 1;
        pipelineDesc.vertex.buffers = &vertexLayout;
        pipelineDesc.primitive.topology = WGPUPrimitiveTopology_TriangleList;
        pipelineDesc.primitive.cullMode = WGPUCullMode_None;
        pipelineDesc.depthStencil = &depthState;
        pipelineDesc.multisample.count = static_cast<uint32_t>(sampleCount_);
        pipelineDesc.multisample.mask = ~0u;
        pipelineDesc.fragment = &fragment;

        pipeline_ = wgpuDeviceCreateRenderPipeline(device_, &pipelineDesc);
        wgpuPipelineLayoutRelease(pipelineLayout);
    }

    void createBuffers() {
        size_t maxVerts = kCurtains * (kSegments + 1) * 2;
        size_t maxIndices = kCurtains * kSegments * 6;

        vertices_.resize(maxVerts);
        indices_.resize(maxIndices);
        smoothedData_.resize(kMaxBins, 0.0f);

        WGPUBufferDescriptor vbDesc = {};
        vbDesc.size = sizeof(AuroraVertex) * maxVerts;
        vbDesc.usage = WGPUBufferUsage_Vertex | WGPUBufferUsage_CopyDst;
        vertexBuffer_ = wgpuDeviceCreateBuffer(device_, &vbDesc);

        WGPUBufferDescriptor ibDesc = {};
        ibDesc.size = sizeof(uint32_t) * maxIndices;
        ibDesc.usage = WGPUBufferUsage_Index | WGPUBufferUsage_CopyDst;
        indexBuffer_ = wgpuDeviceCreateBuffer(device_, &ibDesc);

        WGPUBufferDescriptor ubDesc = {};
        ubDesc.size = sizeof(Uniforms);
        ubDesc.usage = WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst;
        uniformBuffer_ = wgpuDeviceCreateBuffer(device_, &ubDesc);

        WGPUBindGroupEntry entry = {};
        entry.binding = 0;
        entry.buffer = uniformBuffer_;
        entry.size = sizeof(Uniforms);

        WGPUBindGroupDescriptor bgDesc = {};
        bgDesc.layout = bindGroupLayout_;
        bgDesc.entryCount = 1;
        bgDesc.entries = &entry;
        bindGroup_ = wgpuDeviceCreateBindGroup(device_, &bgDesc);
    }

    void releaseResources() {
        if (bindGroup_) wgpuBindGroupRelease(bindGroup_);
        if (bindGroupLayout_) wgpuBindGroupLayoutRelease(bindGroupLayout_);
        if (uniformBuffer_) wgpuBufferRelease(uniformBuffer_);
        if (indexBuffer_) wgpuBufferRelease(indexBuffer_);
        if (vertexBuffer_) wgpuBufferRelease(vertexBuffer_);
        if (pipeline_) wgpuRenderPipelineRelease(pipeline_);
        if (shaderModule_) wgpuShaderModuleRelease(shaderModule_);
    }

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

    std::vector<AuroraVertex> vertices_;
    std::vector<uint32_t> indices_;
    std::vector<float> smoothedData_;
    size_t vertexCount_ = 0;
    size_t indexCount_ = 0;

    float time_ = 0.0f;
    float width_ = 6.0f;
    float height_ = 3.0f;
    float waveSpeed_ = 1.5f;
    float waveScale_ = 0.3f;
    float intensity_ = 1.5f;
    float smoothing_ = 0.9f;
};
