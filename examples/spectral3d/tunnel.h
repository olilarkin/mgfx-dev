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

// Tunnel Visualizer - Fly through a tube whose cross-section is shaped by spectrum
class TunnelVisualizer : public VisualizerBase {
public:
    static constexpr size_t kMaxBins = 64;
    static constexpr size_t kMaxRings = 64;

    ~TunnelVisualizer() override { releaseResources(); }

    const char* name() const override { return "Tunnel"; }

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
            numSegments_ * numRings_ * sizeof(TunnelVertex));
        wgpuRenderPassEncoderSetIndexBuffer(encoder, indexBuffer_, WGPUIndexFormat_Uint32, 0,
            indexCount_ * sizeof(uint32_t));
        wgpuRenderPassEncoderDrawIndexed(encoder, static_cast<uint32_t>(indexCount_), 1, 0, 0, 0);
    }

    void onImGui() override {
#ifdef MGFX_HAS_IMGUI
        ImGui::SliderFloat("Base Radius", &baseRadius_, 0.5f, 3.0f);
        ImGui::SliderFloat("Deform Scale", &deformScale_, 0.1f, 2.0f);
        ImGui::SliderFloat("Tunnel Length", &tunnelLength_, 5.0f, 30.0f);
        ImGui::SliderFloat("Speed", &speed_, 0.5f, 5.0f);
        ImGui::SliderInt("Segments", &numSegmentsParam_, 16, 64);
        ImGui::SliderInt("Rings", &numRingsParam_, 16, 64);
        ImGui::SliderFloat("Smoothing", &smoothing_, 0.0f, 0.99f);
        ImGui::ColorEdit3("Color", color_);
#endif
    }

    template <size_t NumBins, size_t HistSize>
    void updateFromHistory(const SpectralHistory<NumBins, HistSize>& history, float deltaTime) {
        time_ += deltaTime;
        scrollOffset_ += deltaTime * speed_;

        numSegments_ = static_cast<size_t>(numSegmentsParam_);
        numRings_ = std::min(static_cast<size_t>(numRingsParam_), std::min(HistSize, kMaxRings));

        float ringSpacing = tunnelLength_ / static_cast<float>(numRings_);

        for (size_t ring = 0; ring < numRings_; ring++) {
            // Use history for each ring
            const float* frame = history.getFrame(ring);

            float z = -static_cast<float>(ring) * ringSpacing + std::fmod(scrollOffset_ * ringSpacing, ringSpacing);
            float ageFactor = 1.0f - static_cast<float>(ring) / static_cast<float>(numRings_) * 0.5f;

            for (size_t seg = 0; seg < numSegments_; seg++) {
                float angle = 2.0f * static_cast<float>(M_PI) * static_cast<float>(seg) / static_cast<float>(numSegments_);

                // Map segment to frequency bin
                size_t bin = (seg * NumBins) / numSegments_;
                bin = std::min(bin, NumBins - 1);

                size_t idx = ring * kMaxBins + seg;
                smoothedData_[idx] = smoothedData_[idx] + (frame[bin] - smoothedData_[idx]) * (1.0f - smoothing_);

                float mag = smoothedData_[idx];
                float radius = baseRadius_ + mag * deformScale_;

                float x = std::cos(angle) * radius;
                float y = std::sin(angle) * radius;

                size_t vi = ring * numSegments_ + seg;
                vertices_[vi].position[0] = x;
                vertices_[vi].position[1] = y;
                vertices_[vi].position[2] = z;

                // Normal pointing inward
                vertices_[vi].normal[0] = -std::cos(angle);
                vertices_[vi].normal[1] = -std::sin(angle);
                vertices_[vi].normal[2] = 0.0f;

                // Color - ensure minimum brightness for visibility
                float c = std::clamp(mag, 0.0f, 1.0f);
                vertices_[vi].color[0] = color_[0] * (0.5f + c * 0.5f) * ageFactor;
                vertices_[vi].color[1] = color_[1] * (0.5f + c * 0.5f) * ageFactor;
                vertices_[vi].color[2] = color_[2] * (0.5f + c * 0.5f) * ageFactor;
            }
        }

        // Rebuild indices
        indices_.clear();
        for (size_t ring = 0; ring < numRings_ - 1; ring++) {
            for (size_t seg = 0; seg < numSegments_; seg++) {
                uint32_t tl = static_cast<uint32_t>(ring * numSegments_ + seg);
                uint32_t tr = static_cast<uint32_t>(ring * numSegments_ + (seg + 1) % numSegments_);
                uint32_t bl = static_cast<uint32_t>((ring + 1) * numSegments_ + seg);
                uint32_t br = static_cast<uint32_t>((ring + 1) * numSegments_ + (seg + 1) % numSegments_);

                indices_.push_back(tl); indices_.push_back(bl); indices_.push_back(tr);
                indices_.push_back(tr); indices_.push_back(bl); indices_.push_back(br);
            }
        }
        indexCount_ = indices_.size();

        wgpuQueueWriteBuffer(queue_, vertexBuffer_, 0, vertices_.data(),
            numSegments_ * numRings_ * sizeof(TunnelVertex));
        wgpuQueueWriteBuffer(queue_, indexBuffer_, 0, indices_.data(),
            indexCount_ * sizeof(uint32_t));
    }

protected:
    void updateImpl(const float*, size_t, size_t, float dt) override { time_ += dt; }

private:
    struct TunnelVertex {
        float position[3];
        float normal[3];
        float color[3];
    };

    struct Uniforms {
        float mvp[16];
        float time;
        float padding[3];
        float extra[4];  // Extra padding for WGSL alignment
    };

    void createPipeline() {
        const char* shaderSource = R"(
struct Uniforms { mvp: mat4x4f, time: f32, padding: vec3f }
@group(0) @binding(0) var<uniform> uniforms: Uniforms;

struct VertexOutput {
    @builtin(position) position: vec4f,
    @location(0) color: vec3f,
    @location(1) normal: vec3f,
}

@vertex
fn vs_main(@location(0) position: vec3f, @location(1) normal: vec3f, @location(2) color: vec3f) -> VertexOutput {
    var out: VertexOutput;
    out.position = uniforms.mvp * vec4f(position, 1.0);
    out.color = color;
    out.normal = normal;
    return out;
}

@fragment
fn fs_main(in: VertexOutput) -> @location(0) vec4f {
    let lightDir = normalize(vec3f(0.0, 0.0, 1.0));
    let ambient = 0.4;
    let diffuse = max(dot(in.normal, lightDir), 0.0) * 0.6;
    return vec4f(in.color * (ambient + diffuse), 1.0);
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
        layoutEntry.visibility = WGPUShaderStage_Vertex | WGPUShaderStage_Fragment;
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
        attrs[0].offset = offsetof(TunnelVertex, position);
        attrs[0].shaderLocation = 0;
        attrs[1].format = WGPUVertexFormat_Float32x3;
        attrs[1].offset = offsetof(TunnelVertex, normal);
        attrs[1].shaderLocation = 1;
        attrs[2].format = WGPUVertexFormat_Float32x3;
        attrs[2].offset = offsetof(TunnelVertex, color);
        attrs[2].shaderLocation = 2;

        WGPUVertexBufferLayout vertexLayout = {};
        vertexLayout.arrayStride = sizeof(TunnelVertex);
        vertexLayout.stepMode = WGPUVertexStepMode_Vertex;
        vertexLayout.attributeCount = 3;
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
        pipelineDesc.primitive.cullMode = WGPUCullMode_None;
        pipelineDesc.depthStencil = &depthState;
        pipelineDesc.multisample.count = static_cast<uint32_t>(sampleCount_);
        pipelineDesc.multisample.mask = ~0u;
        pipelineDesc.fragment = &fragment;

        pipeline_ = wgpuDeviceCreateRenderPipeline(device_, &pipelineDesc);
        wgpuPipelineLayoutRelease(pipelineLayout);
    }

    void createBuffers() {
        vertices_.resize(kMaxBins * kMaxRings);
        smoothedData_.resize(kMaxBins * kMaxRings, 0.0f);
        indices_.reserve(kMaxBins * kMaxRings * 6);

        WGPUBufferDescriptor vbDesc = {};
        vbDesc.size = sizeof(TunnelVertex) * kMaxBins * kMaxRings;
        vbDesc.usage = WGPUBufferUsage_Vertex | WGPUBufferUsage_CopyDst;
        vertexBuffer_ = wgpuDeviceCreateBuffer(device_, &vbDesc);

        WGPUBufferDescriptor ibDesc = {};
        ibDesc.size = sizeof(uint32_t) * kMaxBins * kMaxRings * 6;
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

    std::vector<TunnelVertex> vertices_;
    std::vector<uint32_t> indices_;
    std::vector<float> smoothedData_;
    size_t numSegments_ = 32;
    size_t numRings_ = 32;
    size_t indexCount_ = 0;

    float time_ = 0.0f;
    float scrollOffset_ = 0.0f;
    float baseRadius_ = 1.5f;
    float deformScale_ = 0.8f;
    float tunnelLength_ = 15.0f;
    float speed_ = 2.0f;
    int numSegmentsParam_ = 32;
    int numRingsParam_ = 32;
    float smoothing_ = 0.8f;
    float color_[3] = {0.0f, 0.8f, 1.0f};
};
