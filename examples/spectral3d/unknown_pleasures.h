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

// Unknown Pleasures Visualizer - Joy Division album cover style
// Stacked horizontal lines with vertical displacement from spectrum magnitude
// Lines in front occlude lines behind (drawn back to front)
class UnknownPleasuresVisualizer : public VisualizerBase {
public:
    static constexpr size_t kMaxBins = 512;
    static constexpr size_t kMaxLines = 80;

    UnknownPleasuresVisualizer() = default;

    ~UnknownPleasuresVisualizer() override {
        releaseResources();
    }

    const char* name() const override { return "Unknown Pleasures"; }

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

        // For Unknown Pleasures, we use an orthographic-like view facing head-on
        // The model transform positions and scales the visualization
        glm::mat4 model = glm::translate(glm::mat4(1.0f), position_);
        model = glm::scale(model, scale_);
        glm::mat4 mvp = viewProj * model;

        Uniforms uniforms{};
        std::memcpy(uniforms.mvp, glm::value_ptr(mvp), sizeof(uniforms.mvp));
        uniforms.lineColor[0] = lineColor_[0];
        uniforms.lineColor[1] = lineColor_[1];
        uniforms.lineColor[2] = lineColor_[2];
        uniforms.bgColor[0] = bgColor_[0];
        uniforms.bgColor[1] = bgColor_[1];
        uniforms.bgColor[2] = bgColor_[2];
        uniforms.lineThickness = lineThickness_;

        wgpuQueueWriteBuffer(queue_, uniformBuffer_, 0, &uniforms, sizeof(uniforms));

        // Draw each line strip (back to front for proper occlusion)
        // This means oldest history (furthest back) drawn first
        for (size_t lineIdx = 0; lineIdx < numLines_; lineIdx++) {
            // Draw from back (oldest history) to front (newest)
            size_t drawIdx = numLines_ - 1 - lineIdx;

            // Draw the filled region below the line first (to occlude lines behind)
            updateFillVertices(drawIdx);
            wgpuRenderPassEncoderSetPipeline(encoder, fillPipeline_);
            wgpuRenderPassEncoderSetBindGroup(encoder, 0, bindGroup_, 0, nullptr);
            wgpuRenderPassEncoderSetVertexBuffer(encoder, 0, fillVertexBuffer_, 0,
                numBins_ * 2 * sizeof(LineVertex));
            wgpuRenderPassEncoderSetIndexBuffer(encoder, fillIndexBuffer_, WGPUIndexFormat_Uint32, 0,
                (numBins_ - 1) * 6 * sizeof(uint32_t));
            wgpuRenderPassEncoderDrawIndexed(encoder, static_cast<uint32_t>((numBins_ - 1) * 6), 1, 0, 0, 0);

            // Draw the line on top
            uint32_t baseVertex = static_cast<uint32_t>(drawIdx * numBins_);
            wgpuRenderPassEncoderSetPipeline(encoder, pipeline_);
            wgpuRenderPassEncoderSetBindGroup(encoder, 0, bindGroup_, 0, nullptr);
            wgpuRenderPassEncoderSetVertexBuffer(encoder, 0, vertexBuffer_,
                baseVertex * sizeof(LineVertex), numBins_ * sizeof(LineVertex));
            wgpuRenderPassEncoderDraw(encoder, static_cast<uint32_t>(numBins_), 1, 0, 0);
        }
    }

    void onImGui() override {
#ifdef MGFX_HAS_IMGUI
        ImGui::SliderFloat("Height Scale", &heightScale_, 0.1f, 3.0f);
        ImGui::SliderFloat("Line Spacing", &lineSpacing_, 0.01f, 0.1f);
        ImGui::SliderFloat("Line Thickness", &lineThickness_, 1.0f, 5.0f);
        ImGui::SliderInt("Num Lines", &numLinesParam_, 20, 80);
        ImGui::SliderFloat("Smoothing", &smoothing_, 0.0f, 0.99f);
        ImGui::ColorEdit3("Line Color", lineColor_);
        ImGui::ColorEdit3("Background", bgColor_);
#endif
    }

    // Update from full history
    template <size_t NumBins, size_t HistSize>
    void updateFromHistory(const SpectralHistory<NumBins, HistSize>& history, float deltaTime) {
        time_ += deltaTime;

        numBins_ = std::min(NumBins, kMaxBins);
        numLines_ = std::min(static_cast<size_t>(numLinesParam_), std::min(HistSize, kMaxLines));

        // Update all line vertices
        // In "Unknown Pleasures" style, lines stack vertically (Y offset) not in Z depth
        // Each line's baseline is at a different Y position, with magnitude adding height
        for (size_t lineIdx = 0; lineIdx < numLines_; lineIdx++) {
            const float* frame = history.getFrame(lineIdx);

            // Baseline Y position for this line (stacked vertically)
            // Newest at bottom, oldest at top (like the album cover)
            float baseY = static_cast<float>(lineIdx) * lineSpacing_;
            // Small Z offset for depth ordering (front to back as lineIdx increases)
            float z = -static_cast<float>(lineIdx) * 0.001f;

            for (size_t bin = 0; bin < numBins_; bin++) {
                // Map bin to x position (-1 to 1)
                float x = (static_cast<float>(bin) / static_cast<float>(numBins_ - 1) - 0.5f) * 2.0f;

                // Get magnitude with smoothing
                size_t idx = lineIdx * kMaxBins + bin;
                float target = frame[bin];
                float current = smoothedData_[idx];
                smoothedData_[idx] = current + (target - current) * (1.0f - smoothing_);

                // Y = baseline + magnitude displacement
                float y = baseY + smoothedData_[idx] * heightScale_;

                size_t vertIdx = lineIdx * numBins_ + bin;
                vertices_[vertIdx].position[0] = x;
                vertices_[vertIdx].position[1] = y;
                vertices_[vertIdx].position[2] = z;
            }
        }

        // Upload to GPU
        if (vertexBuffer_ && numBins_ > 0 && numLines_ > 0) {
            wgpuQueueWriteBuffer(queue_, vertexBuffer_, 0,
                                vertices_.data(), sizeof(LineVertex) * numBins_ * numLines_);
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
    struct LineVertex {
        float position[3];
    };

    struct Uniforms {
        float mvp[16];
        float lineColor[3];
        float lineThickness;
        float bgColor[3];
        float padding;
    };

    void updateFillVertices(size_t lineIdx) {
        // Create fill vertices: for each point, one at baseline and one at line height
        // The fill extends from the baseline down to cover everything below the line
        float baseY = static_cast<float>(lineIdx) * lineSpacing_;
        float z = -static_cast<float>(lineIdx) * 0.001f;

        for (size_t bin = 0; bin < numBins_; bin++) {
            float x = (static_cast<float>(bin) / static_cast<float>(numBins_ - 1) - 0.5f) * 2.0f;
            size_t dataIdx = lineIdx * kMaxBins + bin;
            float lineY = baseY + smoothedData_[dataIdx] * heightScale_;

            // Bottom vertex (extends well below to cover all previous lines)
            fillVertices_[bin * 2].position[0] = x;
            fillVertices_[bin * 2].position[1] = -10.0f;  // Far below to ensure occlusion
            fillVertices_[bin * 2].position[2] = z;

            // Top vertex (at line height)
            fillVertices_[bin * 2 + 1].position[0] = x;
            fillVertices_[bin * 2 + 1].position[1] = lineY;
            fillVertices_[bin * 2 + 1].position[2] = z;
        }

        wgpuQueueWriteBuffer(queue_, fillVertexBuffer_, 0,
                            fillVertices_.data(), sizeof(LineVertex) * numBins_ * 2);
    }

    void createPipeline() {
        // Line shader
        const char* lineShaderSource = R"(
struct Uniforms {
    mvp: mat4x4f,
    lineColor: vec3f,
    lineThickness: f32,
    bgColor: vec3f,
    padding: f32,
}

@group(0) @binding(0) var<uniform> uniforms: Uniforms;

struct VertexOutput {
    @builtin(position) position: vec4f,
    @location(0) color: vec3f,
}

@vertex
fn vs_main(@location(0) position: vec3f) -> VertexOutput {
    var out: VertexOutput;
    out.position = uniforms.mvp * vec4f(position, 1.0);
    out.color = uniforms.lineColor;
    return out;
}

@fragment
fn fs_main(in: VertexOutput) -> @location(0) vec4f {
    return vec4f(in.color, 1.0);
}
)";

        // Fill shader (solid background color)
        const char* fillShaderSource = R"(
struct Uniforms {
    mvp: mat4x4f,
    lineColor: vec3f,
    lineThickness: f32,
    bgColor: vec3f,
    padding: f32,
}

@group(0) @binding(0) var<uniform> uniforms: Uniforms;

struct VertexOutput {
    @builtin(position) position: vec4f,
}

@vertex
fn vs_main(@location(0) position: vec3f) -> VertexOutput {
    var out: VertexOutput;
    out.position = uniforms.mvp * vec4f(position, 1.0);
    return out;
}

@fragment
fn fs_main(in: VertexOutput) -> @location(0) vec4f {
    return vec4f(uniforms.bgColor, 1.0);
}
)";

        // Create line shader module
        WGPUShaderSourceWGSL wgslSource = {};
        wgslSource.chain.sType = WGPUSType_ShaderSourceWGSL;
        wgslSource.code = toStringView3D(lineShaderSource);

        WGPUShaderModuleDescriptor shaderDesc = {};
        shaderDesc.nextInChain = &wgslSource.chain;
        lineShaderModule_ = wgpuDeviceCreateShaderModule(device_, &shaderDesc);

        // Create fill shader module
        wgslSource.code = toStringView3D(fillShaderSource);
        fillShaderModule_ = wgpuDeviceCreateShaderModule(device_, &shaderDesc);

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
        vertexLayout.arrayStride = sizeof(LineVertex);
        vertexLayout.stepMode = WGPUVertexStepMode_Vertex;
        vertexLayout.attributeCount = 1;
        vertexLayout.attributes = &attr;

        WGPUColorTargetState colorTarget = {};
        colorTarget.format = colorFormat_;
        colorTarget.writeMask = WGPUColorWriteMask_All;

        // Line pipeline (line strip)
        WGPUFragmentState fragment = {};
        fragment.module = lineShaderModule_;
        fragment.entryPoint = toStringView3D("fs_main");
        fragment.targetCount = 1;
        fragment.targets = &colorTarget;

        WGPUDepthStencilState depthState = {};
        depthState.format = depthFormat_;
        depthState.depthWriteEnabled = WGPUOptionalBool_True;
        depthState.depthCompare = WGPUCompareFunction_Less;

        WGPURenderPipelineDescriptor pipelineDesc = {};
        pipelineDesc.layout = pipelineLayout;
        pipelineDesc.vertex.module = lineShaderModule_;
        pipelineDesc.vertex.entryPoint = toStringView3D("vs_main");
        pipelineDesc.vertex.bufferCount = 1;
        pipelineDesc.vertex.buffers = &vertexLayout;
        pipelineDesc.primitive.topology = WGPUPrimitiveTopology_LineStrip;
        pipelineDesc.depthStencil = &depthState;
        pipelineDesc.multisample.count = static_cast<uint32_t>(sampleCount_);
        pipelineDesc.multisample.mask = ~0u;
        pipelineDesc.fragment = &fragment;

        pipeline_ = wgpuDeviceCreateRenderPipeline(device_, &pipelineDesc);

        // Fill pipeline (triangles)
        fragment.module = fillShaderModule_;
        pipelineDesc.primitive.topology = WGPUPrimitiveTopology_TriangleList;
        pipelineDesc.vertex.module = fillShaderModule_;

        fillPipeline_ = wgpuDeviceCreateRenderPipeline(device_, &pipelineDesc);

        wgpuPipelineLayoutRelease(pipelineLayout);
    }

    void createBuffers() {
        // Initialize data arrays
        vertices_.resize(kMaxBins * kMaxLines);
        smoothedData_.resize(kMaxBins * kMaxLines, 0.0f);
        fillVertices_.resize(kMaxBins * 2);

        // Vertex buffer for lines
        WGPUBufferDescriptor vbDesc = {};
        vbDesc.size = sizeof(LineVertex) * kMaxBins * kMaxLines;
        vbDesc.usage = WGPUBufferUsage_Vertex | WGPUBufferUsage_CopyDst;
        vertexBuffer_ = wgpuDeviceCreateBuffer(device_, &vbDesc);

        // Fill vertex buffer
        vbDesc.size = sizeof(LineVertex) * kMaxBins * 2;
        fillVertexBuffer_ = wgpuDeviceCreateBuffer(device_, &vbDesc);

        // Fill index buffer
        std::vector<uint32_t> indices;
        for (size_t i = 0; i < kMaxBins - 1; i++) {
            uint32_t bl = static_cast<uint32_t>(i * 2);
            uint32_t tl = bl + 1;
            uint32_t br = static_cast<uint32_t>((i + 1) * 2);
            uint32_t tr = br + 1;

            // Two triangles per quad
            indices.push_back(bl);
            indices.push_back(br);
            indices.push_back(tl);

            indices.push_back(tl);
            indices.push_back(br);
            indices.push_back(tr);
        }

        WGPUBufferDescriptor ibDesc = {};
        ibDesc.size = indices.size() * sizeof(uint32_t);
        ibDesc.usage = WGPUBufferUsage_Index | WGPUBufferUsage_CopyDst;
        fillIndexBuffer_ = wgpuDeviceCreateBuffer(device_, &ibDesc);
        wgpuQueueWriteBuffer(queue_, fillIndexBuffer_, 0, indices.data(), indices.size() * sizeof(uint32_t));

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
        if (fillIndexBuffer_) wgpuBufferRelease(fillIndexBuffer_);
        if (fillVertexBuffer_) wgpuBufferRelease(fillVertexBuffer_);
        if (vertexBuffer_) wgpuBufferRelease(vertexBuffer_);
        if (fillPipeline_) wgpuRenderPipelineRelease(fillPipeline_);
        if (pipeline_) wgpuRenderPipelineRelease(pipeline_);
        if (fillShaderModule_) wgpuShaderModuleRelease(fillShaderModule_);
        if (lineShaderModule_) wgpuShaderModuleRelease(lineShaderModule_);
    }

    // GPU resources
    WGPUDevice device_ = nullptr;
    WGPUQueue queue_ = nullptr;
    WGPUTextureFormat colorFormat_ = WGPUTextureFormat_BGRA8Unorm;
    WGPUTextureFormat depthFormat_ = WGPUTextureFormat_Depth24Plus;
    int sampleCount_ = 1;

    WGPUShaderModule lineShaderModule_ = nullptr;
    WGPUShaderModule fillShaderModule_ = nullptr;
    WGPURenderPipeline pipeline_ = nullptr;
    WGPURenderPipeline fillPipeline_ = nullptr;
    WGPUBindGroupLayout bindGroupLayout_ = nullptr;
    WGPUBindGroup bindGroup_ = nullptr;
    WGPUBuffer vertexBuffer_ = nullptr;
    WGPUBuffer fillVertexBuffer_ = nullptr;
    WGPUBuffer fillIndexBuffer_ = nullptr;
    WGPUBuffer uniformBuffer_ = nullptr;

    // Data
    std::vector<LineVertex> vertices_;
    std::vector<LineVertex> fillVertices_;
    std::vector<float> smoothedData_;
    size_t numBins_ = 0;
    size_t numLines_ = 0;

    // Parameters
    float time_ = 0.0f;
    float heightScale_ = 1.0f;
    float lineSpacing_ = 0.04f;
    float lineThickness_ = 2.0f;
    int numLinesParam_ = 60;
    float smoothing_ = 0.8f;
    float lineColor_[3] = {1.0f, 1.0f, 1.0f};  // White
    float bgColor_[3] = {0.0f, 0.0f, 0.0f};    // Black
};
