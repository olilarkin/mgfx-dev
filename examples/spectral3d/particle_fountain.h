#pragma once

#include "visualizer_base.h"
#include "spectral_history.h"
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <vector>
#include <cstring>
#include <cmath>
#include <random>

#ifdef MGFX_HAS_IMGUI
#include <imgui.h>
#endif

inline WGPUStringView toStringView3D(const char* str);

// Particle Fountain - Particles ejected based on frequency energy
class ParticleFountainVisualizer : public VisualizerBase {
public:
    static constexpr size_t kMaxParticles = 4096;

    ParticleFountainVisualizer() : rng_(std::random_device{}()) {}

    ~ParticleFountainVisualizer() override { releaseResources(); }

    const char* name() const override { return "Particle Fountain"; }

    void initialize(WGPUDevice device, WGPUQueue queue,
                   WGPUTextureFormat colorFormat, WGPUTextureFormat depthFormat,
                   int sampleCount) override {
        device_ = device;
        queue_ = queue;
        colorFormat_ = colorFormat;
        depthFormat_ = depthFormat;
        sampleCount_ = sampleCount;

        particles_.resize(kMaxParticles);
        for (auto& p : particles_) {
            p.life = 0.0f;
        }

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
        uniforms.pointSize = pointSize_;

        wgpuQueueWriteBuffer(queue_, uniformBuffer_, 0, &uniforms, sizeof(uniforms));

        wgpuRenderPassEncoderSetPipeline(encoder, pipeline_);
        wgpuRenderPassEncoderSetBindGroup(encoder, 0, bindGroup_, 0, nullptr);
        wgpuRenderPassEncoderSetVertexBuffer(encoder, 0, vertexBuffer_, 0,
            activeParticles_ * 3 * sizeof(ParticleVertex));
        wgpuRenderPassEncoderDraw(encoder, static_cast<uint32_t>(activeParticles_ * 3), 1, 0, 0);
    }

    void onImGui() override {
#ifdef MGFX_HAS_IMGUI
        ImGui::SliderFloat("Point Size", &pointSize_, 1.0f, 20.0f);
        ImGui::SliderFloat("Gravity", &gravity_, 0.0f, 20.0f);
        ImGui::SliderFloat("Emit Rate", &emitRate_, 10.0f, 500.0f);
        ImGui::SliderFloat("Initial Speed", &initialSpeed_, 1.0f, 10.0f);
        ImGui::SliderFloat("Spread", &spread_, 0.1f, 2.0f);
        ImGui::SliderFloat("Lifetime", &lifetime_, 0.5f, 5.0f);
        ImGui::ColorEdit3("Color", color_);
        ImGui::Text("Active Particles: %zu", activeParticles_);
#endif
    }

    template <size_t NumBins, size_t HistSize>
    void updateFromHistory(const SpectralHistory<NumBins, HistSize>& history, float deltaTime) {
        time_ += deltaTime;
        const float* frame = history.getFrame(0);

        // Calculate total energy for emission rate
        float energy = 0.0f;
        for (size_t i = 0; i < NumBins; i++) {
            energy += frame[i];
        }
        energy /= static_cast<float>(NumBins);

        // Emit new particles based on energy (minimum rate ensures visibility)
        emitAccum_ += emitRate_ * (0.2f + energy * 0.8f) * deltaTime;
        while (emitAccum_ >= 1.0f && activeParticles_ < kMaxParticles) {
            emitAccum_ -= 1.0f;

            // Find dead particle slot
            for (size_t i = 0; i < kMaxParticles; i++) {
                if (particles_[i].life <= 0.0f) {
                    // Pick a random frequency band
                    std::uniform_int_distribution<size_t> binDist(0, NumBins - 1);
                    size_t bin = binDist(rng_);
                    float mag = frame[bin];

                    // Emit from a circle based on frequency
                    float angle = 2.0f * static_cast<float>(M_PI) * static_cast<float>(bin) / static_cast<float>(NumBins);
                    std::uniform_real_distribution<float> spread(-spread_, spread_);

                    particles_[i].x = std::cos(angle) * 0.2f;
                    particles_[i].y = 0.0f;
                    particles_[i].z = std::sin(angle) * 0.2f;

                    float speed = initialSpeed_ * (0.5f + mag);
                    particles_[i].vx = std::cos(angle) * speed * 0.3f + spread(rng_);
                    particles_[i].vy = speed * (0.5f + mag * 0.5f);
                    particles_[i].vz = std::sin(angle) * speed * 0.3f + spread(rng_);

                    particles_[i].life = lifetime_ * (0.5f + mag * 0.5f);
                    particles_[i].maxLife = particles_[i].life;

                    // Color based on frequency
                    float t = static_cast<float>(bin) / static_cast<float>(NumBins);
                    particles_[i].r = color_[0] * (1.0f - t * 0.5f);
                    particles_[i].g = color_[1] * (0.5f + t * 0.5f);
                    particles_[i].b = color_[2];

                    break;
                }
            }
        }

        // Update particles
        activeParticles_ = 0;
        for (size_t i = 0; i < kMaxParticles; i++) {
            if (particles_[i].life > 0.0f) {
                particles_[i].vy -= gravity_ * deltaTime;
                particles_[i].x += particles_[i].vx * deltaTime;
                particles_[i].y += particles_[i].vy * deltaTime;
                particles_[i].z += particles_[i].vz * deltaTime;
                particles_[i].life -= deltaTime;

                if (particles_[i].life > 0.0f) {
                    float alpha = particles_[i].life / particles_[i].maxLife;
                    float r = particles_[i].r * alpha;
                    float g = particles_[i].g * alpha;
                    float b = particles_[i].b * alpha;
                    float size = particleSize_ * (0.5f + alpha * 0.5f);

                    // Generate small triangle for each particle
                    size_t vi = activeParticles_ * 3;
                    vertices_[vi + 0] = {{particles_[i].x, particles_[i].y + size, particles_[i].z}, {r, g, b}};
                    vertices_[vi + 1] = {{particles_[i].x - size * 0.866f, particles_[i].y - size * 0.5f, particles_[i].z}, {r, g, b}};
                    vertices_[vi + 2] = {{particles_[i].x + size * 0.866f, particles_[i].y - size * 0.5f, particles_[i].z}, {r, g, b}};
                    activeParticles_++;
                }
            }
        }

        if (activeParticles_ > 0) {
            wgpuQueueWriteBuffer(queue_, vertexBuffer_, 0, vertices_.data(),
                activeParticles_ * 3 * sizeof(ParticleVertex));
        }
    }

protected:
    void updateImpl(const float*, size_t, size_t, float dt) override { time_ += dt; }

private:
    struct Particle {
        float x, y, z;
        float vx, vy, vz;
        float life, maxLife;
        float r, g, b;
    };

    struct ParticleVertex {
        float position[3];
        float color[3];
    };

    struct Uniforms {
        float mvp[16];
        float pointSize;
        float padding[3];
        float extra[4];  // Extra padding for WGSL alignment
    };

    void createPipeline() {
        const char* shaderSource = R"(
struct Uniforms { mvp: mat4x4f, pointSize: f32, padding: vec3f }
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
        vertexLayout.arrayStride = sizeof(ParticleVertex);
        vertexLayout.stepMode = WGPUVertexStepMode_Vertex;
        vertexLayout.attributeCount = 2;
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
        pipelineDesc.depthStencil = &depthState;
        pipelineDesc.multisample.count = static_cast<uint32_t>(sampleCount_);
        pipelineDesc.multisample.mask = ~0u;
        pipelineDesc.fragment = &fragment;

        pipeline_ = wgpuDeviceCreateRenderPipeline(device_, &pipelineDesc);
        wgpuPipelineLayoutRelease(pipelineLayout);
    }

    void createBuffers() {
        vertices_.resize(kMaxParticles * 3);  // 3 vertices per particle (triangle)

        WGPUBufferDescriptor vbDesc = {};
        vbDesc.size = sizeof(ParticleVertex) * kMaxParticles * 3;  // 3 vertices per particle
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

    std::vector<Particle> particles_;
    std::vector<ParticleVertex> vertices_;
    size_t activeParticles_ = 0;
    std::mt19937 rng_;

    float time_ = 0.0f;
    float emitAccum_ = 0.0f;
    float pointSize_ = 5.0f;
    float particleSize_ = 0.05f;  // Size of particle triangles
    float gravity_ = 5.0f;
    float emitRate_ = 200.0f;
    float initialSpeed_ = 4.0f;
    float spread_ = 0.5f;
    float lifetime_ = 2.0f;
    float color_[3] = {1.0f, 0.6f, 0.2f};
};
