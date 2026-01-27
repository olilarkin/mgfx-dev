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

// Circular Spectrum Visualizer - Bars arranged in a circle, radiating outward
class CircularSpectrumVisualizer : public VisualizerBase {
public:
    static constexpr size_t kMaxBins = 128;

    CircularSpectrumVisualizer() = default;

    ~CircularSpectrumVisualizer() override {
        releaseResources();
    }

    const char* name() const override { return "Circular Spectrum"; }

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

        glm::mat4 model = glm::translate(glm::mat4(1.0f), position_);
        model = glm::rotate(model, rotation_, glm::vec3(0.0f, 1.0f, 0.0f));
        model = glm::scale(model, scale_);
        glm::mat4 mvp = viewProj * model;

        Uniforms uniforms{};
        std::memcpy(uniforms.mvp, glm::value_ptr(mvp), sizeof(uniforms.mvp));
        uniforms.time = time_;
        uniforms.innerRadius = innerRadius_;
        uniforms.barWidth = barWidth_;

        wgpuQueueWriteBuffer(queue_, uniformBuffer_, 0, &uniforms, sizeof(uniforms));

        wgpuRenderPassEncoderSetPipeline(encoder, pipeline_);
        wgpuRenderPassEncoderSetBindGroup(encoder, 0, bindGroup_, 0, nullptr);
        wgpuRenderPassEncoderSetVertexBuffer(encoder, 0, vertexBuffer_, 0,
            sizeof(BarVertex) * numBins_ * 6);
        wgpuRenderPassEncoderDraw(encoder, static_cast<uint32_t>(numBins_ * 6), 1, 0, 0);
    }

    void onImGui() override {
#ifdef MGFX_HAS_IMGUI
        ImGui::SliderFloat("Inner Radius", &innerRadius_, 0.2f, 1.5f);
        ImGui::SliderFloat("Bar Width", &barWidth_, 0.5f, 1.0f);
        ImGui::SliderFloat("Height Scale", &heightScale_, 0.5f, 3.0f);
        ImGui::SliderFloat("Rotation Speed", &rotationSpeed_, 0.0f, 2.0f);
        ImGui::SliderInt("Num Bars", &numBarsParam_, 32, 128);
        ImGui::SliderFloat("Smoothing", &smoothing_, 0.0f, 0.99f);
        ImGui::ColorEdit3("Low Color", lowColor_);
        ImGui::ColorEdit3("High Color", highColor_);
#endif
    }

    template <size_t NumBins, size_t HistSize>
    void updateFromHistory(const SpectralHistory<NumBins, HistSize>& history, float deltaTime) {
        time_ += deltaTime;
        if (rotationSpeed_ > 0.0f) {
            rotation_ += deltaTime * rotationSpeed_;
        }

        const float* frame = history.getFrame(0);
        numBins_ = std::min(static_cast<size_t>(numBarsParam_), std::min(NumBins, kMaxBins));

        float angleStep = 2.0f * static_cast<float>(M_PI) / static_cast<float>(numBins_);
        float halfWidth = angleStep * barWidth_ * 0.5f;

        for (size_t i = 0; i < numBins_; i++) {
            float angle = static_cast<float>(i) * angleStep;

            // Map to source bin
            size_t srcBin = (i * NumBins) / numBins_;
            float target = frame[srcBin];
            smoothedData_[i] = smoothedData_[i] + (target - smoothedData_[i]) * (1.0f - smoothing_);

            float mag = smoothedData_[i];
            float outerR = innerRadius_ + mag * heightScale_;

            // Color based on magnitude
            float c = std::clamp(mag, 0.0f, 1.0f);
            float r = lowColor_[0] + (highColor_[0] - lowColor_[0]) * c;
            float g = lowColor_[1] + (highColor_[1] - lowColor_[1]) * c;
            float b = lowColor_[2] + (highColor_[2] - lowColor_[2]) * c;

            // Create bar as two triangles
            float a0 = angle - halfWidth;
            float a1 = angle + halfWidth;

            float x0i = std::cos(a0) * innerRadius_;
            float z0i = std::sin(a0) * innerRadius_;
            float x1i = std::cos(a1) * innerRadius_;
            float z1i = std::sin(a1) * innerRadius_;
            float x0o = std::cos(a0) * outerR;
            float z0o = std::sin(a0) * outerR;
            float x1o = std::cos(a1) * outerR;
            float z1o = std::sin(a1) * outerR;

            size_t vi = i * 6;
            // Triangle 1
            vertices_[vi + 0] = {{x0i, 0, z0i}, {r, g, b}};
            vertices_[vi + 1] = {{x1i, 0, z1i}, {r, g, b}};
            vertices_[vi + 2] = {{x0o, 0, z0o}, {r, g, b}};
            // Triangle 2
            vertices_[vi + 3] = {{x1i, 0, z1i}, {r, g, b}};
            vertices_[vi + 4] = {{x1o, 0, z1o}, {r, g, b}};
            vertices_[vi + 5] = {{x0o, 0, z0o}, {r, g, b}};
        }

        wgpuQueueWriteBuffer(queue_, vertexBuffer_, 0,
            vertices_.data(), sizeof(BarVertex) * numBins_ * 6);
    }

protected:
    void updateImpl(const float*, size_t, size_t, float dt) override { time_ += dt; }

private:
    struct BarVertex {
        float position[3];
        float color[3];
    };

    struct Uniforms {
        float mvp[16];
        float time;
        float innerRadius;
        float barWidth;
        float padding;
    };

    void createPipeline() {
        const char* shaderSource = R"(
struct Uniforms {
    mvp: mat4x4f,
    time: f32,
    innerRadius: f32,
    barWidth: f32,
    padding: f32,
}

@group(0) @binding(0) var<uniform> uniforms: Uniforms;

struct VertexOutput {
    @builtin(position) position: vec4f,
    @location(0) color: vec3f,
}

@vertex
fn vs_main(@location(0) position: vec3f, @location(1) color: vec3f) -> VertexOutput {
    var out: VertexOutput;
    out.position = uniforms.mvp * vec4f(position, 1.0);
    out.color = color;
    return out;
}

@fragment
fn fs_main(in: VertexOutput) -> @location(0) vec4f {
    return vec4f(in.color, 1.0);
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

        WGPUVertexAttribute attrs[2] = {};
        attrs[0].format = WGPUVertexFormat_Float32x3;
        attrs[0].offset = offsetof(BarVertex, position);
        attrs[0].shaderLocation = 0;
        attrs[1].format = WGPUVertexFormat_Float32x3;
        attrs[1].offset = offsetof(BarVertex, color);
        attrs[1].shaderLocation = 1;

        WGPUVertexBufferLayout vertexLayout = {};
        vertexLayout.arrayStride = sizeof(BarVertex);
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
        pipelineDesc.depthStencil = &depthState;
        pipelineDesc.multisample.count = static_cast<uint32_t>(sampleCount_);
        pipelineDesc.multisample.mask = ~0u;
        pipelineDesc.fragment = &fragment;

        pipeline_ = wgpuDeviceCreateRenderPipeline(device_, &pipelineDesc);
        wgpuPipelineLayoutRelease(pipelineLayout);
    }

    void createBuffers() {
        vertices_.resize(kMaxBins * 6);
        smoothedData_.resize(kMaxBins, 0.0f);

        WGPUBufferDescriptor vbDesc = {};
        vbDesc.size = sizeof(BarVertex) * kMaxBins * 6;
        vbDesc.usage = WGPUBufferUsage_Vertex | WGPUBufferUsage_CopyDst;
        vertexBuffer_ = wgpuDeviceCreateBuffer(device_, &vbDesc);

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
    WGPUBuffer uniformBuffer_ = nullptr;

    std::vector<BarVertex> vertices_;
    std::vector<float> smoothedData_;
    size_t numBins_ = 64;

    float time_ = 0.0f;
    float rotation_ = 0.0f;
    float innerRadius_ = 0.5f;
    float barWidth_ = 0.8f;
    float heightScale_ = 1.5f;
    float rotationSpeed_ = 0.2f;
    int numBarsParam_ = 64;
    float smoothing_ = 0.8f;
    float lowColor_[3] = {0.0f, 0.3f, 1.0f};
    float highColor_[3] = {1.0f, 0.1f, 0.5f};
};
