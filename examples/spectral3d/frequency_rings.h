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

// Frequency Rings - Concentric rings that pulse with different frequency bands
class FrequencyRingsVisualizer : public VisualizerBase {
public:
    static constexpr size_t kMaxRings = 16;
    static constexpr size_t kSegments = 64;

    ~FrequencyRingsVisualizer() override { releaseResources(); }

    const char* name() const override { return "Frequency Rings"; }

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
            vertexCount_ * sizeof(RingVertex));
        wgpuRenderPassEncoderDraw(encoder, static_cast<uint32_t>(vertexCount_), 1, 0, 0);
    }

    void onImGui() override {
#ifdef MGFX_HAS_IMGUI
        ImGui::SliderFloat("Base Radius", &baseRadius_, 0.2f, 1.0f);
        ImGui::SliderFloat("Ring Spacing", &ringSpacing_, 0.1f, 0.5f);
        ImGui::SliderFloat("Pulse Scale", &pulseScale_, 0.1f, 1.0f);
        ImGui::SliderFloat("Height Scale", &heightScale_, 0.0f, 2.0f);
        ImGui::SliderInt("Num Rings", &numRings_, 4, 16);
        ImGui::SliderFloat("Rotation Speed", &rotationSpeed_, 0.0f, 2.0f);
        ImGui::SliderFloat("Smoothing", &smoothing_, 0.0f, 0.99f);
#endif
    }

    template <size_t NumBins, size_t HistSize>
    void updateFromHistory(const SpectralHistory<NumBins, HistSize>& history, float deltaTime) {
        time_ += deltaTime;
        rotation_ += deltaTime * rotationSpeed_;

        const float* frame = history.getFrame(0);
        size_t actualRings = std::min(static_cast<size_t>(numRings_), kMaxRings);

        vertexCount_ = 0;

        for (size_t ring = 0; ring < actualRings; ring++) {
            // Map ring to frequency band
            size_t binStart = (ring * NumBins) / actualRings;
            size_t binEnd = ((ring + 1) * NumBins) / actualRings;

            // Average magnitude for this band
            float mag = 0.0f;
            for (size_t b = binStart; b < binEnd; b++) {
                mag += frame[b];
            }
            mag /= static_cast<float>(binEnd - binStart);

            smoothedMag_[ring] = smoothedMag_[ring] + (mag - smoothedMag_[ring]) * (1.0f - smoothing_);

            float radius = baseRadius_ + ring * ringSpacing_ + smoothedMag_[ring] * pulseScale_;
            // Base height offset so rings are visible above floor even with low audio
            float height = 0.1f + static_cast<float>(ring) * 0.05f + smoothedMag_[ring] * heightScale_;

            // Rainbow color based on ring - ensure minimum brightness
            float hue = static_cast<float>(ring) / static_cast<float>(actualRings);
            float r, g, b;
            hsvToRgb(hue, 0.8f, 0.6f + smoothedMag_[ring] * 0.4f, r, g, b);

            float ringRotation = rotation_ + ring * 0.1f;

            // Create ring vertices
            for (size_t seg = 0; seg < kSegments; seg++) {
                float angle = 2.0f * static_cast<float>(M_PI) * static_cast<float>(seg) / static_cast<float>(kSegments) + ringRotation;
                float nextAngle = 2.0f * static_cast<float>(M_PI) * static_cast<float>(seg + 1) / static_cast<float>(kSegments) + ringRotation;

                float innerR = radius - 0.02f;
                float outerR = radius + 0.02f;

                // Two triangles per segment
                vertices_[vertexCount_++] = {{std::cos(angle) * innerR, height, std::sin(angle) * innerR}, {r, g, b}};
                vertices_[vertexCount_++] = {{std::cos(angle) * outerR, height, std::sin(angle) * outerR}, {r, g, b}};
                vertices_[vertexCount_++] = {{std::cos(nextAngle) * innerR, height, std::sin(nextAngle) * innerR}, {r, g, b}};

                vertices_[vertexCount_++] = {{std::cos(angle) * outerR, height, std::sin(angle) * outerR}, {r, g, b}};
                vertices_[vertexCount_++] = {{std::cos(nextAngle) * outerR, height, std::sin(nextAngle) * outerR}, {r, g, b}};
                vertices_[vertexCount_++] = {{std::cos(nextAngle) * innerR, height, std::sin(nextAngle) * innerR}, {r, g, b}};
            }
        }

        wgpuQueueWriteBuffer(queue_, vertexBuffer_, 0, vertices_.data(),
            vertexCount_ * sizeof(RingVertex));
    }

protected:
    void updateImpl(const float*, size_t, size_t, float dt) override { time_ += dt; }

private:
    struct RingVertex {
        float position[3];
        float color[3];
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
            case 5: r = v; g = p; b = q; break;
        }
    }

    void createPipeline() {
        const char* shaderSource = R"(
struct Uniforms { mvp: mat4x4f, time: f32, padding: vec3f }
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
        attrs[0].offset = 0;
        attrs[0].shaderLocation = 0;
        attrs[1].format = WGPUVertexFormat_Float32x3;
        attrs[1].offset = sizeof(float) * 3;
        attrs[1].shaderLocation = 1;

        WGPUVertexBufferLayout vertexLayout = {};
        vertexLayout.arrayStride = sizeof(RingVertex);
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
        vertices_.resize(kMaxRings * kSegments * 6);
        smoothedMag_.resize(kMaxRings, 0.0f);

        WGPUBufferDescriptor vbDesc = {};
        vbDesc.size = sizeof(RingVertex) * kMaxRings * kSegments * 6;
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

    std::vector<RingVertex> vertices_;
    std::vector<float> smoothedMag_;
    size_t vertexCount_ = 0;

    float time_ = 0.0f;
    float rotation_ = 0.0f;
    float baseRadius_ = 0.3f;
    float ringSpacing_ = 0.15f;
    float pulseScale_ = 0.3f;
    float heightScale_ = 0.5f;
    int numRings_ = 10;
    float rotationSpeed_ = 0.5f;
    float smoothing_ = 0.85f;
};
