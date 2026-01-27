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

// Wireframe Mesh Visualizer - Green wireframe surface showing spectrum history
// A 3D mesh rendered as lines showing frequency on X, time on Z, and magnitude on Y
class WireframeMeshVisualizer : public VisualizerBase {
public:
    static constexpr size_t kMaxBins = 512;
    static constexpr size_t kMaxHistory = 128;

    WireframeMeshVisualizer() = default;

    ~WireframeMeshVisualizer() override {
        releaseResources();
    }

    const char* name() const override { return "Wireframe Mesh"; }

    void initialize(WGPUDevice device, WGPUQueue queue,
                   WGPUTextureFormat colorFormat,
                   WGPUTextureFormat depthFormat,
                   int sampleCount) override {
        device_ = device;
        queue_ = queue;
        colorFormat_ = colorFormat;
        depthFormat_ = depthFormat;
        sampleCount_ = sampleCount;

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
        uniforms.wireColor[0] = wireColor_[0];
        uniforms.wireColor[1] = wireColor_[1];
        uniforms.wireColor[2] = wireColor_[2];
        uniforms.heightScale = heightScale_;

        wgpuQueueWriteBuffer(queue_, uniformBuffer_, 0, &uniforms, sizeof(uniforms));

        // Draw wireframe
        wgpuRenderPassEncoderSetPipeline(encoder, pipeline_);
        wgpuRenderPassEncoderSetBindGroup(encoder, 0, bindGroup_, 0, nullptr);
        wgpuRenderPassEncoderSetVertexBuffer(encoder, 0, vertexBuffer_, 0,
            sizeof(MeshVertex) * numBins_ * numHistory_);
        wgpuRenderPassEncoderSetIndexBuffer(encoder, indexBuffer_, WGPUIndexFormat_Uint32, 0,
            indexCount_ * sizeof(uint32_t));
        wgpuRenderPassEncoderDrawIndexed(encoder, static_cast<uint32_t>(indexCount_), 1, 0, 0, 0);
    }

    void onImGui() override {
#ifdef MGFX_HAS_IMGUI
        ImGui::SliderFloat("Height Scale", &heightScale_, 0.1f, 5.0f);
        ImGui::SliderFloat("Grid Width", &gridWidth_, 1.0f, 10.0f);
        ImGui::SliderFloat("Grid Depth", &gridDepth_, 1.0f, 10.0f);
        ImGui::SliderFloat("Smoothing", &smoothing_, 0.0f, 0.99f);
        ImGui::ColorEdit3("Wire Color", wireColor_);
#endif
    }

    // Update from full history
    template <size_t NumBins, size_t HistSize>
    void updateFromHistory(const SpectralHistory<NumBins, HistSize>& history, float deltaTime) {
        time_ += deltaTime;

        numBins_ = std::min(NumBins, kMaxBins);
        numHistory_ = std::min(HistSize, kMaxHistory);

        // Update mesh vertices from history
        for (size_t h = 0; h < numHistory_; h++) {
            const float* frame = history.getFrame(h);
            float z = (static_cast<float>(h) / static_cast<float>(numHistory_ - 1) - 0.5f) * gridDepth_;

            for (size_t bin = 0; bin < numBins_; bin++) {
                float x = (static_cast<float>(bin) / static_cast<float>(numBins_ - 1) - 0.5f) * gridWidth_;

                // Apply smoothing
                size_t idx = h * kMaxBins + bin;
                float target = frame[bin];
                float current = smoothedData_[idx];
                smoothedData_[idx] = current + (target - current) * (1.0f - smoothing_);

                float y = smoothedData_[idx] * heightScale_;

                size_t vertIdx = h * numBins_ + bin;
                vertices_[vertIdx].position[0] = x;
                vertices_[vertIdx].position[1] = y;
                vertices_[vertIdx].position[2] = z;
            }
        }

        // Rebuild indices for current grid size
        rebuildIndices();

        // Upload to GPU
        if (vertexBuffer_ && numBins_ > 0 && numHistory_ > 0) {
            wgpuQueueWriteBuffer(queue_, vertexBuffer_, 0,
                                vertices_.data(), sizeof(MeshVertex) * numBins_ * numHistory_);
            wgpuQueueWriteBuffer(queue_, indexBuffer_, 0,
                                indices_.data(), indexCount_ * sizeof(uint32_t));
        }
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
    struct MeshVertex {
        float position[3];
    };

    struct Uniforms {
        float mvp[16];
        float wireColor[3];
        float heightScale;
    };

    void rebuildIndices() {
        indices_.clear();

        // Horizontal lines (along frequency axis)
        for (size_t h = 0; h < numHistory_; h++) {
            for (size_t bin = 0; bin < numBins_ - 1; bin++) {
                uint32_t idx = static_cast<uint32_t>(h * numBins_ + bin);
                indices_.push_back(idx);
                indices_.push_back(idx + 1);
            }
        }

        // Vertical lines (along time axis)
        for (size_t bin = 0; bin < numBins_; bin++) {
            for (size_t h = 0; h < numHistory_ - 1; h++) {
                uint32_t idx = static_cast<uint32_t>(h * numBins_ + bin);
                uint32_t nextIdx = static_cast<uint32_t>((h + 1) * numBins_ + bin);
                indices_.push_back(idx);
                indices_.push_back(nextIdx);
            }
        }

        indexCount_ = indices_.size();
    }

    void createPipeline() {
        const char* shaderSource = R"(
struct Uniforms {
    mvp: mat4x4f,
    wireColor: vec3f,
    heightScale: f32,
}

@group(0) @binding(0) var<uniform> uniforms: Uniforms;

struct VertexOutput {
    @builtin(position) position: vec4f,
    @location(0) height: f32,
}

@vertex
fn vs_main(@location(0) position: vec3f) -> VertexOutput {
    var out: VertexOutput;
    out.position = uniforms.mvp * vec4f(position, 1.0);
    out.height = position.y / uniforms.heightScale;
    return out;
}

@fragment
fn fs_main(in: VertexOutput) -> @location(0) vec4f {
    // Slight intensity variation based on height
    let intensity = 0.5 + in.height * 0.5;
    return vec4f(uniforms.wireColor * intensity, 1.0);
}
)";

        WGPUShaderSourceWGSL wgslSource = {};
        wgslSource.chain.sType = WGPUSType_ShaderSourceWGSL;
        wgslSource.code = toStringView3D(shaderSource);

        WGPUShaderModuleDescriptor shaderDesc = {};
        shaderDesc.nextInChain = &wgslSource.chain;
        shaderModule_ = wgpuDeviceCreateShaderModule(device_, &shaderDesc);

        // Bind group layout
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

        // Vertex attributes
        WGPUVertexAttribute attr = {};
        attr.format = WGPUVertexFormat_Float32x3;
        attr.offset = 0;
        attr.shaderLocation = 0;

        WGPUVertexBufferLayout vertexLayout = {};
        vertexLayout.arrayStride = sizeof(MeshVertex);
        vertexLayout.stepMode = WGPUVertexStepMode_Vertex;
        vertexLayout.attributeCount = 1;
        vertexLayout.attributes = &attr;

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
        pipelineDesc.primitive.topology = WGPUPrimitiveTopology_LineList;
        pipelineDesc.depthStencil = &depthState;
        pipelineDesc.multisample.count = static_cast<uint32_t>(sampleCount_);
        pipelineDesc.multisample.mask = ~0u;
        pipelineDesc.fragment = &fragment;

        pipeline_ = wgpuDeviceCreateRenderPipeline(device_, &pipelineDesc);
        wgpuPipelineLayoutRelease(pipelineLayout);
    }

    void createBuffers() {
        // Initialize data arrays
        vertices_.resize(kMaxBins * kMaxHistory);
        smoothedData_.resize(kMaxBins * kMaxHistory, 0.0f);
        indices_.reserve(kMaxBins * kMaxHistory * 4);

        // Vertex buffer
        WGPUBufferDescriptor vbDesc = {};
        vbDesc.size = sizeof(MeshVertex) * kMaxBins * kMaxHistory;
        vbDesc.usage = WGPUBufferUsage_Vertex | WGPUBufferUsage_CopyDst;
        vertexBuffer_ = wgpuDeviceCreateBuffer(device_, &vbDesc);

        // Index buffer (max possible size)
        WGPUBufferDescriptor ibDesc = {};
        ibDesc.size = sizeof(uint32_t) * kMaxBins * kMaxHistory * 4;
        ibDesc.usage = WGPUBufferUsage_Index | WGPUBufferUsage_CopyDst;
        indexBuffer_ = wgpuDeviceCreateBuffer(device_, &ibDesc);

        // Uniform buffer
        WGPUBufferDescriptor ubDesc = {};
        ubDesc.size = sizeof(Uniforms);
        ubDesc.usage = WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst;
        uniformBuffer_ = wgpuDeviceCreateBuffer(device_, &ubDesc);

        // Bind group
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

    // Data
    std::vector<MeshVertex> vertices_;
    std::vector<uint32_t> indices_;
    std::vector<float> smoothedData_;
    size_t numBins_ = 0;
    size_t numHistory_ = 0;
    size_t indexCount_ = 0;

    // Parameters
    float time_ = 0.0f;
    float heightScale_ = 2.0f;
    float gridWidth_ = 4.0f;
    float gridDepth_ = 4.0f;
    float smoothing_ = 0.85f;
    float wireColor_[3] = {0.0f, 1.0f, 0.3f};  // Green
};
