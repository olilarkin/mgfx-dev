#pragma once

#include "visualizer_base.h"
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <vector>
#include <cstring>
#include <cmath>

#ifdef MGFX_HAS_IMGUI
#include <imgui.h>
#endif

// Helper for WGPUStringView
inline WGPUStringView toStringView3D(const char* str) {
    WGPUStringView sv;
    sv.data = str;
    sv.length = strlen(str);
    return sv;
}

// 3D Bars Visualizer - Instanced cubes showing current spectrum
// Each bar represents a frequency bin, height proportional to magnitude
class Bars3DVisualizer : public VisualizerBase {
public:
    explicit Bars3DVisualizer(size_t maxBins = 512)
        : maxBins_(maxBins) {}

    ~Bars3DVisualizer() override {
        releaseResources();
    }

    const char* name() const override { return "3D Bars"; }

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

        (void)cameraPos;  // Not used for basic rendering

        // Update uniform buffer with model-view-projection matrix
        glm::mat4 model = glm::translate(glm::mat4(1.0f), position_);
        model = glm::scale(model, scale_);
        glm::mat4 mvp = viewProj * model;

        Uniforms uniforms{};
        std::memcpy(uniforms.mvp, glm::value_ptr(mvp), sizeof(uniforms.mvp));
        uniforms.time = time_;
        uniforms.numBins = static_cast<float>(numBins_);
        uniforms.barWidth = barWidth_;
        uniforms.heightScale = heightScale_;

        wgpuQueueWriteBuffer(queue_, uniformBuffer_, 0, &uniforms, sizeof(uniforms));

        // Draw instanced bars
        wgpuRenderPassEncoderSetPipeline(encoder, pipeline_);
        wgpuRenderPassEncoderSetBindGroup(encoder, 0, bindGroup_, 0, nullptr);
        wgpuRenderPassEncoderSetVertexBuffer(encoder, 0, cubeVertexBuffer_, 0, sizeof(CubeVertex) * 36);
        wgpuRenderPassEncoderSetVertexBuffer(encoder, 1, instanceBuffer_, 0, sizeof(InstanceData) * numBins_);
        wgpuRenderPassEncoderDraw(encoder, 36, static_cast<uint32_t>(numBins_), 0, 0);
    }

    void onImGui() override {
#ifdef MGFX_HAS_IMGUI
        ImGui::SliderFloat("Bar Width", &barWidth_, 0.01f, 0.2f);
        ImGui::SliderFloat("Height Scale", &heightScale_, 0.5f, 5.0f);
        ImGui::SliderFloat("Smoothing", &smoothing_, 0.0f, 0.99f);
        ImGui::ColorEdit3("Low Color", lowColor_);
        ImGui::ColorEdit3("High Color", highColor_);
#endif
    }

protected:
    void updateImpl(const float* currentFrame, size_t numBins,
                   size_t /*historySize*/, float deltaTime) override {
        time_ += deltaTime;

        // Display 64 bars with logarithmic frequency mapping
        displayBins_ = 64;
        numBins_ = displayBins_;

        // Frequency range (assuming 44100 Hz sample rate, numBins = fftSize/2)
        float minFreq = 20.0f;    // 20 Hz
        float maxFreq = 20000.0f; // 20 kHz
        float sampleRate = 44100.0f;
        float binFreqStep = sampleRate / (static_cast<float>(numBins) * 2.0f);

        // Log scale mapping
        float logMin = std::log10(minFreq);
        float logMax = std::log10(maxFreq);

        // Update instance data with smoothing
        for (size_t i = 0; i < displayBins_; i++) {
            // Map display bin to logarithmic frequency
            float t_log = static_cast<float>(i) / static_cast<float>(displayBins_ - 1);
            float freq = std::pow(10.0f, logMin + t_log * (logMax - logMin));

            // Map frequency to linear FFT bin
            size_t srcIdx = static_cast<size_t>(freq / binFreqStep);
            srcIdx = std::min(srcIdx, numBins - 1);

            float target = currentFrame[srcIdx];
            float current = smoothedMagnitudes_[i];
            smoothedMagnitudes_[i] = current + (target - current) * (1.0f - smoothing_);

            float mag = smoothedMagnitudes_[i];
            float x = (static_cast<float>(i) - static_cast<float>(displayBins_) * 0.5f) * barWidth_ * 1.5f;
            float height = std::max(mag * heightScale_, 0.02f);

            instances_[i].position[0] = x;
            instances_[i].position[1] = 0.0f;  // Base at floor level
            instances_[i].position[2] = 0.0f;
            instances_[i].height = height;

            // Interpolate color based on magnitude
            float c = std::clamp(mag, 0.0f, 1.0f);
            instances_[i].color[0] = lowColor_[0] + (highColor_[0] - lowColor_[0]) * c;
            instances_[i].color[1] = lowColor_[1] + (highColor_[1] - lowColor_[1]) * c;
            instances_[i].color[2] = lowColor_[2] + (highColor_[2] - lowColor_[2]) * c;
        }

        // Upload to GPU
        if (instanceBuffer_ && displayBins_ > 0) {
            wgpuQueueWriteBuffer(queue_, instanceBuffer_, 0,
                                instances_.data(), sizeof(InstanceData) * displayBins_);
        }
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
        float numBins;
        float barWidth;
        float heightScale;
    };

    void createPipeline() {
        const char* shaderSource = R"(
struct Uniforms {
    mvp: mat4x4f,
    time: f32,
    numBins: f32,
    barWidth: f32,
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
    @location(2) worldPos: vec3f,
}

@vertex
fn vs_main(in: VertexInput) -> VertexOutput {
    var out: VertexOutput;

    // Scale the cube by bar width and height
    var localPos = in.position;
    localPos.x *= uniforms.barWidth * 0.5;
    localPos.z *= uniforms.barWidth * 0.5;
    let h = max(in.instanceHeight, 0.01);
    localPos.y = (localPos.y + 1.0) * 0.5 * h;  // Map [-1,1] to [0,h] so base is at y=0

    // Translate to instance position
    let worldPos = localPos + in.instancePos;

    out.position = uniforms.mvp * vec4f(worldPos, 1.0);
    out.color = in.instanceColor;
    out.normal = in.normal;
    out.worldPos = worldPos;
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
        // Create unit cube vertices (36 vertices for 12 triangles)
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

        // Instance buffer (max bins)
        instances_.resize(maxBins_);
        smoothedMagnitudes_.resize(maxBins_, 0.0f);

        WGPUBufferDescriptor ibDesc = {};
        ibDesc.size = sizeof(InstanceData) * maxBins_;
        ibDesc.usage = WGPUBufferUsage_Vertex | WGPUBufferUsage_CopyDst;
        instanceBuffer_ = wgpuDeviceCreateBuffer(device_, &ibDesc);

        // Uniform buffer
        WGPUBufferDescriptor ubDesc = {};
        ubDesc.size = sizeof(Uniforms);
        ubDesc.usage = WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst;
        uniformBuffer_ = wgpuDeviceCreateBuffer(device_, &ubDesc);

        // Create bind group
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
    size_t maxBins_ = 512;
    size_t numBins_ = 0;
    size_t displayBins_ = 0;
    std::vector<InstanceData> instances_;
    std::vector<float> smoothedMagnitudes_;

    // Parameters
    float time_ = 0.0f;
    float barWidth_ = 0.15f;
    float heightScale_ = 3.0f;
    float smoothing_ = 0.7f;
    float lowColor_[3] = {0.1f, 0.5f, 0.9f};   // Blue
    float highColor_[3] = {1.0f, 0.3f, 0.1f};   // Orange-red
};
