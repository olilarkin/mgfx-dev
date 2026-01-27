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

// Terrain Flythrough - Infinite terrain generated from spectrum, camera flies forward
class TerrainFlythroughVisualizer : public VisualizerBase {
public:
    static constexpr size_t kGridWidth = 64;
    static constexpr size_t kGridDepth = 64;

    ~TerrainFlythroughVisualizer() override { releaseResources(); }

    const char* name() const override { return "Terrain Flythrough"; }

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
            kGridWidth * kGridDepth * sizeof(TerrainVertex));
        wgpuRenderPassEncoderSetIndexBuffer(encoder, indexBuffer_, WGPUIndexFormat_Uint32, 0,
            indexCount_ * sizeof(uint32_t));
        wgpuRenderPassEncoderDrawIndexed(encoder, static_cast<uint32_t>(indexCount_), 1, 0, 0, 0);
    }

    void onImGui() override {
#ifdef MGFX_HAS_IMGUI
        ImGui::SliderFloat("Height Scale", &heightScale_, 0.5f, 5.0f);
        ImGui::SliderFloat("Grid Size", &gridSize_, 5.0f, 30.0f);
        ImGui::SliderFloat("Speed", &speed_, 0.5f, 5.0f);
        ImGui::SliderFloat("Smoothing", &smoothing_, 0.0f, 0.99f);
        ImGui::ColorEdit3("Low Color", lowColor_);
        ImGui::ColorEdit3("High Color", highColor_);
#endif
    }

    template <size_t NumBins, size_t HistSize>
    void updateFromHistory(const SpectralHistory<NumBins, HistSize>& history, float deltaTime) {
        time_ += deltaTime;
        scrollOffset_ += deltaTime * speed_;

        float cellSize = gridSize_ / static_cast<float>(kGridWidth);
        float halfWidth = gridSize_ * 0.5f;

        for (size_t z = 0; z < kGridDepth; z++) {
            // Map depth to history with scroll offset
            float historyPos = static_cast<float>(z) + std::fmod(scrollOffset_, 1.0f) * static_cast<float>(kGridDepth);
            size_t histIdx = static_cast<size_t>(historyPos) % HistSize;
            const float* frame = history.getFrame(histIdx);

            float zPos = -static_cast<float>(z) * cellSize + std::fmod(scrollOffset_, 1.0f) * cellSize * static_cast<float>(kGridDepth);

            for (size_t x = 0; x < kGridWidth; x++) {
                // Map x to frequency bin
                size_t bin = (x * NumBins) / kGridWidth;
                bin = std::min(bin, NumBins - 1);

                size_t idx = z * kGridWidth + x;
                float target = frame[bin];
                smoothedData_[idx] = smoothedData_[idx] + (target - smoothedData_[idx]) * (1.0f - smoothing_);

                // Add base height so terrain is always visible
                float height = 0.1f + smoothedData_[idx] * heightScale_;
                float xPos = static_cast<float>(x) * cellSize - halfWidth;

                vertices_[idx].position[0] = xPos;
                vertices_[idx].position[1] = height;
                vertices_[idx].position[2] = zPos;

                // Color based on height - ensure minimum brightness
                float c = std::clamp(smoothedData_[idx], 0.0f, 1.0f);
                float minBright = 0.3f;
                vertices_[idx].color[0] = minBright + (lowColor_[0] + (highColor_[0] - lowColor_[0]) * c) * (1.0f - minBright);
                vertices_[idx].color[1] = minBright + (lowColor_[1] + (highColor_[1] - lowColor_[1]) * c) * (1.0f - minBright);
                vertices_[idx].color[2] = minBright + (lowColor_[2] + (highColor_[2] - lowColor_[2]) * c) * (1.0f - minBright);
            }
        }

        // Compute normals
        for (size_t z = 0; z < kGridDepth; z++) {
            for (size_t x = 0; x < kGridWidth; x++) {
                glm::vec3 normal(0.0f, 1.0f, 0.0f);

                size_t idx = z * kGridWidth + x;

                if (x > 0 && x < kGridWidth - 1 && z > 0 && z < kGridDepth - 1) {
                    float hL = vertices_[z * kGridWidth + (x - 1)].position[1];
                    float hR = vertices_[z * kGridWidth + (x + 1)].position[1];
                    float hD = vertices_[(z - 1) * kGridWidth + x].position[1];
                    float hU = vertices_[(z + 1) * kGridWidth + x].position[1];

                    normal = glm::normalize(glm::vec3(hL - hR, 2.0f * cellSize, hD - hU));
                }

                vertices_[idx].normal[0] = normal.x;
                vertices_[idx].normal[1] = normal.y;
                vertices_[idx].normal[2] = normal.z;
            }
        }

        wgpuQueueWriteBuffer(queue_, vertexBuffer_, 0, vertices_.data(),
            kGridWidth * kGridDepth * sizeof(TerrainVertex));
    }

protected:
    void updateImpl(const float*, size_t, size_t, float dt) override { time_ += dt; }

private:
    struct TerrainVertex {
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
    let lightDir = normalize(vec3f(0.3, 1.0, 0.5));
    let ambient = 0.3;
    let diffuse = max(dot(in.normal, lightDir), 0.0) * 0.7;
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
        attrs[0].offset = offsetof(TerrainVertex, position);
        attrs[0].shaderLocation = 0;
        attrs[1].format = WGPUVertexFormat_Float32x3;
        attrs[1].offset = offsetof(TerrainVertex, normal);
        attrs[1].shaderLocation = 1;
        attrs[2].format = WGPUVertexFormat_Float32x3;
        attrs[2].offset = offsetof(TerrainVertex, color);
        attrs[2].shaderLocation = 2;

        WGPUVertexBufferLayout vertexLayout = {};
        vertexLayout.arrayStride = sizeof(TerrainVertex);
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
        pipelineDesc.primitive.cullMode = WGPUCullMode_Back;
        pipelineDesc.depthStencil = &depthState;
        pipelineDesc.multisample.count = static_cast<uint32_t>(sampleCount_);
        pipelineDesc.multisample.mask = ~0u;
        pipelineDesc.fragment = &fragment;

        pipeline_ = wgpuDeviceCreateRenderPipeline(device_, &pipelineDesc);
        wgpuPipelineLayoutRelease(pipelineLayout);
    }

    void createBuffers() {
        vertices_.resize(kGridWidth * kGridDepth);
        smoothedData_.resize(kGridWidth * kGridDepth, 0.0f);

        // Create indices
        for (size_t z = 0; z < kGridDepth - 1; z++) {
            for (size_t x = 0; x < kGridWidth - 1; x++) {
                uint32_t tl = static_cast<uint32_t>(z * kGridWidth + x);
                uint32_t tr = tl + 1;
                uint32_t bl = static_cast<uint32_t>((z + 1) * kGridWidth + x);
                uint32_t br = bl + 1;

                indices_.push_back(tl); indices_.push_back(bl); indices_.push_back(tr);
                indices_.push_back(tr); indices_.push_back(bl); indices_.push_back(br);
            }
        }
        indexCount_ = indices_.size();

        WGPUBufferDescriptor vbDesc = {};
        vbDesc.size = sizeof(TerrainVertex) * kGridWidth * kGridDepth;
        vbDesc.usage = WGPUBufferUsage_Vertex | WGPUBufferUsage_CopyDst;
        vertexBuffer_ = wgpuDeviceCreateBuffer(device_, &vbDesc);

        WGPUBufferDescriptor ibDesc = {};
        ibDesc.size = sizeof(uint32_t) * indexCount_;
        ibDesc.usage = WGPUBufferUsage_Index | WGPUBufferUsage_CopyDst;
        indexBuffer_ = wgpuDeviceCreateBuffer(device_, &ibDesc);
        wgpuQueueWriteBuffer(queue_, indexBuffer_, 0, indices_.data(), indexCount_ * sizeof(uint32_t));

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

    std::vector<TerrainVertex> vertices_;
    std::vector<uint32_t> indices_;
    std::vector<float> smoothedData_;
    size_t indexCount_ = 0;

    float time_ = 0.0f;
    float scrollOffset_ = 0.0f;
    float heightScale_ = 2.0f;
    float gridSize_ = 15.0f;
    float speed_ = 1.5f;
    float smoothing_ = 0.85f;
    float lowColor_[3] = {0.0f, 0.3f, 0.1f};
    float highColor_[3] = {0.8f, 1.0f, 0.3f};
};
