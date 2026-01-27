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

// 3D Bars with History - A grid of 3D bars showing spectrum over time
// X-axis: frequency bins, Z-axis: history (time), Y-axis: magnitude
class Bars3DHistoryVisualizer : public VisualizerBase {
public:
    static constexpr size_t kMaxBins = 128;     // Max frequency resolution
    static constexpr size_t kMaxHistory = 64;   // Max history depth

    Bars3DHistoryVisualizer() = default;

    ~Bars3DHistoryVisualizer() override {
        releaseResources();
    }

    const char* name() const override { return "3D Bars (History)"; }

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
        uniforms.time = time_;
        uniforms.barWidth = barWidth_;
        uniforms.barDepth = barDepth_;
        uniforms.heightScale = heightScale_;

        wgpuQueueWriteBuffer(queue_, uniformBuffer_, 0, &uniforms, sizeof(uniforms));

        // Draw instanced bars
        size_t instanceCount = numBins_ * numHistory_;
        wgpuRenderPassEncoderSetPipeline(encoder, pipeline_);
        wgpuRenderPassEncoderSetBindGroup(encoder, 0, bindGroup_, 0, nullptr);
        wgpuRenderPassEncoderSetVertexBuffer(encoder, 0, cubeVertexBuffer_, 0, sizeof(CubeVertex) * 36);
        wgpuRenderPassEncoderSetVertexBuffer(encoder, 1, instanceBuffer_, 0, sizeof(InstanceData) * instanceCount);
        wgpuRenderPassEncoderDraw(encoder, 36, static_cast<uint32_t>(instanceCount), 0, 0);
    }

    void onImGui() override {
#ifdef MGFX_HAS_IMGUI
        ImGui::SliderFloat("Bar Width", &barWidth_, 0.02f, 0.2f);
        ImGui::SliderFloat("Bar Depth", &barDepth_, 0.02f, 0.2f);
        ImGui::SliderFloat("Height Scale", &heightScale_, 0.5f, 5.0f);
        ImGui::SliderInt("Frequency Bins", &numBinsParam_, 16, 128);
        ImGui::SliderInt("History Depth", &numHistoryParam_, 8, 64);
        ImGui::SliderFloat("Grid Width", &gridWidth_, 2.0f, 10.0f);
        ImGui::SliderFloat("Grid Depth", &gridDepth_, 2.0f, 10.0f);
        ImGui::SliderFloat("Smoothing", &smoothing_, 0.0f, 0.99f);
        ImGui::ColorEdit3("Low Color", lowColor_);
        ImGui::ColorEdit3("High Color", highColor_);
#endif
    }

    // Update from full history
    template <size_t NumBins, size_t HistSize>
    void updateFromHistory(const SpectralHistory<NumBins, HistSize>& history, float deltaTime) {
        time_ += deltaTime;

        numBins_ = std::min(static_cast<size_t>(numBinsParam_), std::min(NumBins, kMaxBins));
        numHistory_ = std::min(static_cast<size_t>(numHistoryParam_), std::min(HistSize, kMaxHistory));

        // Bar spacing
        float xSpacing = gridWidth_ / static_cast<float>(numBins_);
        float zSpacing = gridDepth_ / static_cast<float>(numHistory_);

        // Update instance data from history
        for (size_t h = 0; h < numHistory_; h++) {
            const float* frame = history.getFrame(h);

            // Age factor: older history is dimmer
            float ageFactor = 1.0f - (static_cast<float>(h) / static_cast<float>(numHistory_)) * 0.5f;

            for (size_t bin = 0; bin < numBins_; bin++) {
                // Map from display bin to source bin (linear mapping - no dropping)
                size_t srcBin = (bin * NumBins) / numBins_;
                srcBin = std::min(srcBin, NumBins - 1);

                // Apply smoothing
                size_t smoothIdx = h * kMaxBins + bin;
                float target = frame[srcBin];
                float current = smoothedData_[smoothIdx];
                smoothedData_[smoothIdx] = current + (target - current) * (1.0f - smoothing_);

                float mag = smoothedData_[smoothIdx];
                float height = std::max(mag * heightScale_, 0.01f);

                // Position in grid
                float x = (static_cast<float>(bin) - static_cast<float>(numBins_) * 0.5f + 0.5f) * xSpacing;
                float z = -static_cast<float>(h) * zSpacing;

                size_t idx = h * numBins_ + bin;
                instances_[idx].position[0] = x;
                instances_[idx].position[1] = 0.0f;
                instances_[idx].position[2] = z;
                instances_[idx].height = height;

                // Color: interpolate based on magnitude, with age dimming
                float c = std::clamp(mag, 0.0f, 1.0f);
                instances_[idx].color[0] = (lowColor_[0] + (highColor_[0] - lowColor_[0]) * c) * ageFactor;
                instances_[idx].color[1] = (lowColor_[1] + (highColor_[1] - lowColor_[1]) * c) * ageFactor;
                instances_[idx].color[2] = (lowColor_[2] + (highColor_[2] - lowColor_[2]) * c) * ageFactor;
            }
        }

        // Upload to GPU
        if (instanceBuffer_ && numBins_ > 0 && numHistory_ > 0) {
            wgpuQueueWriteBuffer(queue_, instanceBuffer_, 0,
                                instances_.data(), sizeof(InstanceData) * numBins_ * numHistory_);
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
    struct CubeVertex {
        float position[3];
        float normal[3];
    };

    struct InstanceData {
        float position[3];
        float height;
        float color[3];
        float padding;
    };

    struct Uniforms {
        float mvp[16];
        float time;
        float barWidth;
        float barDepth;
        float heightScale;
    };

    void createPipeline() {
        const char* shaderSource = R"(
struct Uniforms {
    mvp: mat4x4f,
    time: f32,
    barWidth: f32,
    barDepth: f32,
    heightScale: f32,
}

@group(0) @binding(0) var<uniform> uniforms: Uniforms;

struct VertexInput {
    @location(0) position: vec3f,
    @location(1) normal: vec3f,
    @location(2) instancePos: vec3f,
    @location(3) instanceHeight: f32,
    @location(4) instanceColor: vec3f,
}

struct VertexOutput {
    @builtin(position) position: vec4f,
    @location(0) color: vec3f,
    @location(1) normal: vec3f,
}

@vertex
fn vs_main(in: VertexInput) -> VertexOutput {
    var out: VertexOutput;

    // Scale the cube
    var localPos = in.position;
    localPos.x *= uniforms.barWidth * 0.5;
    localPos.z *= uniforms.barDepth * 0.5;
    let h = max(in.instanceHeight, 0.01);
    localPos.y = (localPos.y + 1.0) * 0.5 * h;  // Map [-1,1] to [0,h]

    // Translate to instance position
    let worldPos = localPos + in.instancePos;

    out.position = uniforms.mvp * vec4f(worldPos, 1.0);
    out.color = in.instanceColor;
    out.normal = in.normal;
    return out;
}

@fragment
fn fs_main(in: VertexOutput) -> @location(0) vec4f {
    // Simple directional lighting
    let lightDir = normalize(vec3f(0.5, 1.0, 0.3));
    let ambient = 0.3;
    let diffuse = max(dot(in.normal, lightDir), 0.0) * 0.7;
    let lighting = ambient + diffuse;

    return vec4f(in.color * lighting, 1.0);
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

        // Vertex attributes for cube
        WGPUVertexAttribute cubeAttrs[2] = {};
        cubeAttrs[0].format = WGPUVertexFormat_Float32x3;
        cubeAttrs[0].offset = offsetof(CubeVertex, position);
        cubeAttrs[0].shaderLocation = 0;
        cubeAttrs[1].format = WGPUVertexFormat_Float32x3;
        cubeAttrs[1].offset = offsetof(CubeVertex, normal);
        cubeAttrs[1].shaderLocation = 1;

        // Instance attributes
        WGPUVertexAttribute instanceAttrs[3] = {};
        instanceAttrs[0].format = WGPUVertexFormat_Float32x3;
        instanceAttrs[0].offset = offsetof(InstanceData, position);
        instanceAttrs[0].shaderLocation = 2;
        instanceAttrs[1].format = WGPUVertexFormat_Float32;
        instanceAttrs[1].offset = offsetof(InstanceData, height);
        instanceAttrs[1].shaderLocation = 3;
        instanceAttrs[2].format = WGPUVertexFormat_Float32x3;
        instanceAttrs[2].offset = offsetof(InstanceData, color);
        instanceAttrs[2].shaderLocation = 4;

        WGPUVertexBufferLayout bufferLayouts[2] = {};
        bufferLayouts[0].arrayStride = sizeof(CubeVertex);
        bufferLayouts[0].stepMode = WGPUVertexStepMode_Vertex;
        bufferLayouts[0].attributeCount = 2;
        bufferLayouts[0].attributes = cubeAttrs;

        bufferLayouts[1].arrayStride = sizeof(InstanceData);
        bufferLayouts[1].stepMode = WGPUVertexStepMode_Instance;
        bufferLayouts[1].attributeCount = 3;
        bufferLayouts[1].attributes = instanceAttrs;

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
        pipelineDesc.vertex.bufferCount = 2;
        pipelineDesc.vertex.buffers = bufferLayouts;
        pipelineDesc.primitive.topology = WGPUPrimitiveTopology_TriangleList;
        pipelineDesc.primitive.cullMode = WGPUCullMode_Back;
        pipelineDesc.primitive.frontFace = WGPUFrontFace_CCW;
        pipelineDesc.depthStencil = &depthState;
        pipelineDesc.multisample.count = static_cast<uint32_t>(sampleCount_);
        pipelineDesc.multisample.mask = ~0u;
        pipelineDesc.fragment = &fragment;

        pipeline_ = wgpuDeviceCreateRenderPipeline(device_, &pipelineDesc);
        wgpuPipelineLayoutRelease(pipelineLayout);
    }

    void createBuffers() {
        // Create unit cube vertices
        static const CubeVertex cubeVertices[] = {
            // Front face
            {{-1, -1,  1}, {0, 0, 1}}, {{ 1, -1,  1}, {0, 0, 1}}, {{ 1,  1,  1}, {0, 0, 1}},
            {{-1, -1,  1}, {0, 0, 1}}, {{ 1,  1,  1}, {0, 0, 1}}, {{-1,  1,  1}, {0, 0, 1}},
            // Back face
            {{ 1, -1, -1}, {0, 0, -1}}, {{-1, -1, -1}, {0, 0, -1}}, {{-1,  1, -1}, {0, 0, -1}},
            {{ 1, -1, -1}, {0, 0, -1}}, {{-1,  1, -1}, {0, 0, -1}}, {{ 1,  1, -1}, {0, 0, -1}},
            // Top face
            {{-1,  1,  1}, {0, 1, 0}}, {{ 1,  1,  1}, {0, 1, 0}}, {{ 1,  1, -1}, {0, 1, 0}},
            {{-1,  1,  1}, {0, 1, 0}}, {{ 1,  1, -1}, {0, 1, 0}}, {{-1,  1, -1}, {0, 1, 0}},
            // Bottom face
            {{-1, -1, -1}, {0, -1, 0}}, {{ 1, -1, -1}, {0, -1, 0}}, {{ 1, -1,  1}, {0, -1, 0}},
            {{-1, -1, -1}, {0, -1, 0}}, {{ 1, -1,  1}, {0, -1, 0}}, {{-1, -1,  1}, {0, -1, 0}},
            // Right face
            {{ 1, -1,  1}, {1, 0, 0}}, {{ 1, -1, -1}, {1, 0, 0}}, {{ 1,  1, -1}, {1, 0, 0}},
            {{ 1, -1,  1}, {1, 0, 0}}, {{ 1,  1, -1}, {1, 0, 0}}, {{ 1,  1,  1}, {1, 0, 0}},
            // Left face
            {{-1, -1, -1}, {-1, 0, 0}}, {{-1, -1,  1}, {-1, 0, 0}}, {{-1,  1,  1}, {-1, 0, 0}},
            {{-1, -1, -1}, {-1, 0, 0}}, {{-1,  1,  1}, {-1, 0, 0}}, {{-1,  1, -1}, {-1, 0, 0}},
        };

        WGPUBufferDescriptor vbDesc = {};
        vbDesc.size = sizeof(cubeVertices);
        vbDesc.usage = WGPUBufferUsage_Vertex | WGPUBufferUsage_CopyDst;
        cubeVertexBuffer_ = wgpuDeviceCreateBuffer(device_, &vbDesc);
        wgpuQueueWriteBuffer(queue_, cubeVertexBuffer_, 0, cubeVertices, sizeof(cubeVertices));

        // Instance buffer
        instances_.resize(kMaxBins * kMaxHistory);
        smoothedData_.resize(kMaxBins * kMaxHistory, 0.0f);

        WGPUBufferDescriptor ibDesc = {};
        ibDesc.size = sizeof(InstanceData) * kMaxBins * kMaxHistory;
        ibDesc.usage = WGPUBufferUsage_Vertex | WGPUBufferUsage_CopyDst;
        instanceBuffer_ = wgpuDeviceCreateBuffer(device_, &ibDesc);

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
        if (instanceBuffer_) wgpuBufferRelease(instanceBuffer_);
        if (cubeVertexBuffer_) wgpuBufferRelease(cubeVertexBuffer_);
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
    WGPUBuffer cubeVertexBuffer_ = nullptr;
    WGPUBuffer instanceBuffer_ = nullptr;
    WGPUBuffer uniformBuffer_ = nullptr;

    // Instance data
    std::vector<InstanceData> instances_;
    std::vector<float> smoothedData_;
    size_t numBins_ = 64;
    size_t numHistory_ = 32;

    // Parameters
    float time_ = 0.0f;
    float barWidth_ = 0.08f;
    float barDepth_ = 0.08f;
    float heightScale_ = 2.0f;
    int numBinsParam_ = 64;
    int numHistoryParam_ = 32;
    float gridWidth_ = 5.0f;
    float gridDepth_ = 5.0f;
    float smoothing_ = 0.7f;
    float lowColor_[3] = {0.1f, 0.3f, 0.9f};   // Blue
    float highColor_[3] = {1.0f, 0.2f, 0.1f};  // Red
};
