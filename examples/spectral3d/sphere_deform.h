#pragma once

#include "visualizer_base.h"
#include "spectral_history.h"
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <vector>
#include <cstring>
#include <cmath>
#include <map>

#ifdef MGFX_HAS_IMGUI
#include <imgui.h>
#endif

inline WGPUStringView toStringView3D(const char* str);

// Sphere Deform - Icosphere with vertices displaced by frequency bands
class SphereDeformVisualizer : public VisualizerBase {
public:
    static constexpr size_t kMaxBins = 512;

    ~SphereDeformVisualizer() override { releaseResources(); }

    const char* name() const override { return "Sphere Deform"; }

    void initialize(WGPUDevice device, WGPUQueue queue,
                   WGPUTextureFormat colorFormat, WGPUTextureFormat depthFormat,
                   int sampleCount) override {
        device_ = device;
        queue_ = queue;
        colorFormat_ = colorFormat;
        depthFormat_ = depthFormat;
        sampleCount_ = sampleCount;
        createSphere();
        createPipeline();
        createBuffers();
    }

    void render(WGPURenderPassEncoder encoder, const glm::mat4& viewProj,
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
        uniforms.baseRadius = baseRadius_;
        uniforms.deformScale = deformScale_;

        wgpuQueueWriteBuffer(queue_, uniformBuffer_, 0, &uniforms, sizeof(uniforms));

        wgpuRenderPassEncoderSetPipeline(encoder, pipeline_);
        wgpuRenderPassEncoderSetBindGroup(encoder, 0, bindGroup_, 0, nullptr);
        wgpuRenderPassEncoderSetVertexBuffer(encoder, 0, vertexBuffer_, 0,
            deformedVertices_.size() * sizeof(SphereVertex));
        wgpuRenderPassEncoderSetIndexBuffer(encoder, indexBuffer_, WGPUIndexFormat_Uint32, 0,
            indices_.size() * sizeof(uint32_t));
        wgpuRenderPassEncoderDrawIndexed(encoder, static_cast<uint32_t>(indices_.size()), 1, 0, 0, 0);
    }

    void onImGui() override {
#ifdef MGFX_HAS_IMGUI
        ImGui::SliderFloat("Base Radius", &baseRadius_, 0.5f, 2.0f);
        ImGui::SliderFloat("Deform Scale", &deformScale_, 0.1f, 2.0f);
        ImGui::SliderFloat("Rotation Speed", &rotationSpeed_, 0.0f, 2.0f);
        ImGui::SliderInt("Subdivisions", &subdivisions_, 1, 4);
        ImGui::SliderFloat("Smoothing", &smoothing_, 0.0f, 0.99f);
        ImGui::ColorEdit3("Low Color", lowColor_);
        ImGui::ColorEdit3("High Color", highColor_);
        if (ImGui::Button("Rebuild Sphere")) {
            createSphere();
            rebuildBuffers();
        }
#endif
    }

    template <size_t NumBins, size_t HistSize>
    void updateFromHistory(const SpectralHistory<NumBins, HistSize>& history, float deltaTime) {
        time_ += deltaTime;
        rotation_ += deltaTime * rotationSpeed_;

        const float* frame = history.getFrame(0);

        // Smooth the spectrum data
        for (size_t i = 0; i < NumBins && i < kMaxBins; i++) {
            smoothedData_[i] = smoothedData_[i] + (frame[i] - smoothedData_[i]) * (1.0f - smoothing_);
        }

        // Deform sphere vertices based on their direction mapped to frequency
        for (size_t i = 0; i < baseVertices_.size(); i++) {
            const auto& base = baseVertices_[i];

            // Map vertex direction to frequency bin (using spherical coords)
            float theta = std::atan2(base.normal[2], base.normal[0]);
            float phi = std::asin(std::clamp(base.normal[1], -1.0f, 1.0f));

            // Use both theta and phi to index into spectrum
            float t = (theta + static_cast<float>(M_PI)) / (2.0f * static_cast<float>(M_PI));
            float p = (phi + static_cast<float>(M_PI) * 0.5f) / static_cast<float>(M_PI);

            size_t bin = static_cast<size_t>((t * 0.7f + p * 0.3f) * static_cast<float>(NumBins - 1));
            bin = std::min(bin, NumBins - 1);

            float mag = smoothedData_[bin];
            float radius = baseRadius_ + mag * deformScale_;

            // Position = normal * radius
            deformedVertices_[i].position[0] = base.normal[0] * radius;
            deformedVertices_[i].position[1] = base.normal[1] * radius;
            deformedVertices_[i].position[2] = base.normal[2] * radius;

            // Normal stays the same (approximate for smooth shading)
            deformedVertices_[i].normal[0] = base.normal[0];
            deformedVertices_[i].normal[1] = base.normal[1];
            deformedVertices_[i].normal[2] = base.normal[2];

            // Color based on magnitude
            float c = std::clamp(mag, 0.0f, 1.0f);
            deformedVertices_[i].color[0] = lowColor_[0] + (highColor_[0] - lowColor_[0]) * c;
            deformedVertices_[i].color[1] = lowColor_[1] + (highColor_[1] - lowColor_[1]) * c;
            deformedVertices_[i].color[2] = lowColor_[2] + (highColor_[2] - lowColor_[2]) * c;
        }

        wgpuQueueWriteBuffer(queue_, vertexBuffer_, 0,
            deformedVertices_.data(), deformedVertices_.size() * sizeof(SphereVertex));
    }

protected:
    void updateImpl(const float*, size_t, size_t, float dt) override { time_ += dt; }

private:
    struct SphereVertex {
        float position[3];
        float normal[3];
        float color[3];
    };

    struct Uniforms {
        float mvp[16];
        float time;
        float baseRadius;
        float deformScale;
        float padding;
    };

    void createSphere() {
        baseVertices_.clear();
        indices_.clear();

        // Create icosahedron base
        float t = (1.0f + std::sqrt(5.0f)) / 2.0f;

        std::vector<glm::vec3> verts = {
            glm::normalize(glm::vec3(-1, t, 0)), glm::normalize(glm::vec3(1, t, 0)),
            glm::normalize(glm::vec3(-1, -t, 0)), glm::normalize(glm::vec3(1, -t, 0)),
            glm::normalize(glm::vec3(0, -1, t)), glm::normalize(glm::vec3(0, 1, t)),
            glm::normalize(glm::vec3(0, -1, -t)), glm::normalize(glm::vec3(0, 1, -t)),
            glm::normalize(glm::vec3(t, 0, -1)), glm::normalize(glm::vec3(t, 0, 1)),
            glm::normalize(glm::vec3(-t, 0, -1)), glm::normalize(glm::vec3(-t, 0, 1))
        };

        std::vector<std::array<int, 3>> faces = {
            {0, 11, 5}, {0, 5, 1}, {0, 1, 7}, {0, 7, 10}, {0, 10, 11},
            {1, 5, 9}, {5, 11, 4}, {11, 10, 2}, {10, 7, 6}, {7, 1, 8},
            {3, 9, 4}, {3, 4, 2}, {3, 2, 6}, {3, 6, 8}, {3, 8, 9},
            {4, 9, 5}, {2, 4, 11}, {6, 2, 10}, {8, 6, 7}, {9, 8, 1}
        };

        // Subdivide
        for (int s = 0; s < subdivisions_; s++) {
            std::vector<std::array<int, 3>> newFaces;
            std::map<std::pair<int,int>, int> midpointCache;

            auto getMidpoint = [&](int i1, int i2) -> int {
                auto key = std::make_pair(std::min(i1, i2), std::max(i1, i2));
                auto it = midpointCache.find(key);
                if (it != midpointCache.end()) return it->second;

                glm::vec3 mid = glm::normalize((verts[i1] + verts[i2]) * 0.5f);
                int idx = static_cast<int>(verts.size());
                verts.push_back(mid);
                midpointCache[key] = idx;
                return idx;
            };

            for (const auto& f : faces) {
                int a = getMidpoint(f[0], f[1]);
                int b = getMidpoint(f[1], f[2]);
                int c = getMidpoint(f[2], f[0]);

                newFaces.push_back({f[0], a, c});
                newFaces.push_back({f[1], b, a});
                newFaces.push_back({f[2], c, b});
                newFaces.push_back({a, b, c});
            }
            faces = std::move(newFaces);
        }

        // Convert to vertex buffer format
        for (const auto& v : verts) {
            SphereVertex sv{};
            sv.position[0] = v.x * baseRadius_;
            sv.position[1] = v.y * baseRadius_;
            sv.position[2] = v.z * baseRadius_;
            sv.normal[0] = v.x;
            sv.normal[1] = v.y;
            sv.normal[2] = v.z;
            sv.color[0] = lowColor_[0];
            sv.color[1] = lowColor_[1];
            sv.color[2] = lowColor_[2];
            baseVertices_.push_back(sv);
        }

        for (const auto& f : faces) {
            indices_.push_back(static_cast<uint32_t>(f[0]));
            indices_.push_back(static_cast<uint32_t>(f[1]));
            indices_.push_back(static_cast<uint32_t>(f[2]));
        }

        deformedVertices_ = baseVertices_;
    }

    void rebuildBuffers() {
        if (vertexBuffer_) wgpuBufferRelease(vertexBuffer_);
        if (indexBuffer_) wgpuBufferRelease(indexBuffer_);

        WGPUBufferDescriptor vbDesc = {};
        vbDesc.size = deformedVertices_.size() * sizeof(SphereVertex);
        vbDesc.usage = WGPUBufferUsage_Vertex | WGPUBufferUsage_CopyDst;
        vertexBuffer_ = wgpuDeviceCreateBuffer(device_, &vbDesc);

        WGPUBufferDescriptor ibDesc = {};
        ibDesc.size = indices_.size() * sizeof(uint32_t);
        ibDesc.usage = WGPUBufferUsage_Index | WGPUBufferUsage_CopyDst;
        indexBuffer_ = wgpuDeviceCreateBuffer(device_, &ibDesc);
        wgpuQueueWriteBuffer(queue_, indexBuffer_, 0, indices_.data(), indices_.size() * sizeof(uint32_t));
    }

    void createPipeline() {
        const char* shaderSource = R"(
struct Uniforms { mvp: mat4x4f, time: f32, baseRadius: f32, deformScale: f32, padding: f32 }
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
    let lightDir = normalize(vec3f(0.5, 1.0, 0.3));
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
        attrs[0].offset = offsetof(SphereVertex, position);
        attrs[0].shaderLocation = 0;
        attrs[1].format = WGPUVertexFormat_Float32x3;
        attrs[1].offset = offsetof(SphereVertex, normal);
        attrs[1].shaderLocation = 1;
        attrs[2].format = WGPUVertexFormat_Float32x3;
        attrs[2].offset = offsetof(SphereVertex, color);
        attrs[2].shaderLocation = 2;

        WGPUVertexBufferLayout vertexLayout = {};
        vertexLayout.arrayStride = sizeof(SphereVertex);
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
        smoothedData_.resize(kMaxBins, 0.0f);

        WGPUBufferDescriptor vbDesc = {};
        vbDesc.size = std::max(deformedVertices_.size() * sizeof(SphereVertex), size_t(256));
        vbDesc.usage = WGPUBufferUsage_Vertex | WGPUBufferUsage_CopyDst;
        vertexBuffer_ = wgpuDeviceCreateBuffer(device_, &vbDesc);

        WGPUBufferDescriptor ibDesc = {};
        ibDesc.size = std::max(indices_.size() * sizeof(uint32_t), size_t(256));
        ibDesc.usage = WGPUBufferUsage_Index | WGPUBufferUsage_CopyDst;
        indexBuffer_ = wgpuDeviceCreateBuffer(device_, &ibDesc);
        if (!indices_.empty()) {
            wgpuQueueWriteBuffer(queue_, indexBuffer_, 0, indices_.data(), indices_.size() * sizeof(uint32_t));
        }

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

    std::vector<SphereVertex> baseVertices_;
    std::vector<SphereVertex> deformedVertices_;
    std::vector<uint32_t> indices_;
    std::vector<float> smoothedData_;

    float time_ = 0.0f;
    float rotation_ = 0.0f;
    float baseRadius_ = 1.0f;
    float deformScale_ = 0.8f;
    float rotationSpeed_ = 0.3f;
    int subdivisions_ = 3;
    float smoothing_ = 0.85f;
    float lowColor_[3] = {0.1f, 0.2f, 0.8f};
    float highColor_[3] = {1.0f, 0.4f, 0.1f};
};
