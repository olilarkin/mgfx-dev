#pragma once

#include "../example.h"
#include "../orbit_controls.h"
#include <mgfx/mgfx_bloom.h>
#include <webgpu/webgpu.h>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <cmath>
#include <cstring>
#include <vector>
#include <array>
#include <random>

#ifdef MGFX_HAS_IMGUI
#include <imgui.h>
#endif

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

// Particle Bloom Example
// Recreates Three.js blobs.html visualization with:
// - Instanced particles on a Fibonacci sphere
// - Animated hotspots that create heat map effect
// - Multiple colormaps (Jet, Hot, Viridis, Cool-Warm)
// - Bloom post-processing via mgfx::BloomEffect
// - Orbit controls (mouse drag to rotate, scroll to zoom)

class ParticleBloomExample : public Example {
public:
    explicit ParticleBloomExample(mgfx::Context& ctx)
        : ctx_(ctx)
        , window_(ctx.windows()[0])
        , rng_(std::random_device{}())
    {
        // Setup orbit controls
        orbitControls_.setDistance(4.0f);
        orbitControls_.setPitch(0.3f);
        orbitControls_.setDistanceLimits(2.0f, 10.0f);

        initializeHotspots();
        createParticleBuffers();
        createParticlePipeline();

        // Create bloom effect
        int w = window_->pixelWidth();
        int h = window_->pixelHeight();
        bloom_ = mgfx::BloomEffect::Create(ctx_.device(), ctx_.queue(), w, h, sampleCount_);
        if (bloom_) {
            bloom_->setConfig(bloomConfig_);
        }
    }

    ~ParticleBloomExample() override {
        bloom_.reset();
        releaseParticlePipeline();
        releaseParticleBuffers();
    }

    const char* name() const override { return "Particle Bloom"; }

    const char* description() const override {
        return "Animated heatmap sphere with bloom:\n"
               "- 20,000+ instanced particles on Fibonacci sphere\n"
               "- 4 rotating hotspots create heat effect\n"
               "- Multiple colormaps (Jet, Hot, Viridis, Cool-Warm)\n"
               "- Multi-pass bloom post-processing\n"
               "- Inspired by Three.js blobs.html";
    }

    void onUpdate(float deltaTime) override {
        time_ += deltaTime * animationSpeed_;

        // Check for resize
        int w = window_->pixelWidth();
        int h = window_->pixelHeight();
        if (bloom_ && (w != bloom_->width() || h != bloom_->height())) {
            bloom_->resize(w, h);
        }

        // Check for MSAA change
        if (pendingSampleCount_ != sampleCount_) {
            sampleCount_ = pendingSampleCount_;
            if (bloom_) bloom_->setSampleCount(sampleCount_);
            recreateParticlePipeline();
        }

        // Check for particle count change
        if (pendingParticleCount_ != particleCount_) {
            particleCount_ = pendingParticleCount_;
            recreateParticleBuffers();
        }

        updateHotspots(deltaTime);
        updateUniforms();
    }

    void onRender(WGPURenderPassEncoder encoder) override {
        if (!bloom_) return;

        // Render particles with bloom
        bloom_->render(
            [this](WGPURenderPassEncoder pass, int width, int height) {
                renderParticles(pass, width, height);
            },
            encoder,
            window_->surfaceFormat()
        );
    }

    void onImGui() override {
#ifdef MGFX_HAS_IMGUI
        // Animation
        if (ImGui::CollapsingHeader("Animation", ImGuiTreeNodeFlags_DefaultOpen)) {
            ImGui::SliderFloat("Speed", &animationSpeed_, 0.0f, 3.0f);
        }

        // Particles
        if (ImGui::CollapsingHeader("Particles", ImGuiTreeNodeFlags_DefaultOpen)) {
            if (ImGui::SliderInt("Count", &pendingParticleCount_, 1000, kMaxParticles)) {
                // Will update on next frame
            }
            ImGui::SliderFloat("Size", &particleSize_, 0.005f, 0.05f);
            ImGui::SliderFloat("Alpha Falloff", &alphaFalloff_, 0.5f, 5.0f);

            const char* colormaps[] = {"Jet", "Hot", "Viridis", "Cool-Warm"};
            ImGui::Combo("Colormap", &colormapIndex_, colormaps, 4);
        }

        // Hotspots
        if (ImGui::CollapsingHeader("Hotspots")) {
            ImGui::SliderFloat("Focus", &hotspotFocus_, 4.0f, 64.0f);
            ImGui::SliderFloat("Base Intensity", &hotspotIntensity_, 0.5f, 3.0f);
        }

        // Bloom
        if (ImGui::CollapsingHeader("Bloom", ImGuiTreeNodeFlags_DefaultOpen)) {
            bool changed = false;
            changed |= ImGui::SliderFloat("Threshold", &bloomConfig_.threshold, 0.0f, 2.0f);
            changed |= ImGui::SliderFloat("Intensity", &bloomConfig_.intensity, 0.0f, 5.0f);
            changed |= ImGui::SliderInt("Blur Passes", &bloomConfig_.blurPasses, 1, 5);
            changed |= ImGui::Checkbox("Tone Mapping", &bloomConfig_.enableToneMapping);
            changed |= ImGui::Checkbox("Gamma Correction", &bloomConfig_.enableGammaCorrection);

            if (changed && bloom_) {
                bloom_->setConfig(bloomConfig_);
            }
        }

        // MSAA
        if (ImGui::CollapsingHeader("Quality")) {
            const char* msaaOptions[] = {"1x (Off)", "4x"};
            int msaaIndex = (pendingSampleCount_ == 4) ? 1 : 0;
            if (ImGui::Combo("MSAA", &msaaIndex, msaaOptions, 2)) {
                pendingSampleCount_ = (msaaIndex == 1) ? 4 : 1;
            }
        }

        // Camera
        if (ImGui::CollapsingHeader("Camera")) {
            ImGui::Checkbox("Auto Rotate", &autoRotate_);
            float dist = orbitControls_.distance();
            if (ImGui::SliderFloat("Distance", &dist, 2.0f, 10.0f)) {
                orbitControls_.setDistance(dist);
            }
            if (!autoRotate_) {
                float yaw = orbitControls_.yaw();
                float pitch = orbitControls_.pitch();
                if (ImGui::SliderFloat("Yaw", &yaw, -static_cast<float>(M_PI), static_cast<float>(M_PI))) {
                    orbitControls_.setYaw(yaw);
                }
                if (ImGui::SliderFloat("Pitch", &pitch, -1.4f, 1.4f)) {
                    orbitControls_.setPitch(pitch);
                }
            }
            ImGui::Text("Drag to rotate, scroll to zoom");
        }
#endif
    }

    bool onEvent(const mgfx::Event& event) override {
        // Let orbit controls handle mouse/keyboard input
        if (!autoRotate_ && orbitControls_.onEvent(event)) {
            return true;
        }
        return false;
    }

private:
    static constexpr int kMaxParticles = 50000;
    static constexpr int kDefaultParticles = 20000;
    static constexpr int kNumHotspots = 4;

    mgfx::Context& ctx_;
    mgfx::Window* window_;
    std::unique_ptr<mgfx::BloomEffect> bloom_;
    std::mt19937 rng_;
    OrbitControls orbitControls_;

    // Particle rendering
    WGPUShaderModule shaderModule_ = nullptr;
    WGPURenderPipeline pipeline_ = nullptr;
    WGPUBuffer vertexBuffer_ = nullptr;
    WGPUBuffer instanceBuffer_ = nullptr;
    WGPUBuffer uniformBuffer_ = nullptr;
    WGPUBindGroupLayout bindGroupLayout_ = nullptr;
    WGPUBindGroup bindGroup_ = nullptr;

    // Parameters
    float time_ = 0.0f;
    float animationSpeed_ = 1.0f;
    int particleCount_ = kDefaultParticles;
    int pendingParticleCount_ = kDefaultParticles;
    float particleSize_ = 0.015f;
    float alphaFalloff_ = 2.0f;
    int colormapIndex_ = 1; // Hot by default
    int sampleCount_ = 1;
    int pendingSampleCount_ = 1;

    // Hotspot parameters
    float hotspotFocus_ = 32.0f;
    float hotspotIntensity_ = 2.0f;

    // Bloom config
    mgfx::BloomConfig bloomConfig_ = {
        .threshold = 0.0f,
        .intensity = 1.5f,
        .blurPasses = 4,
        .enableToneMapping = true,
        .enableGammaCorrection = true,
        .blurWeights = {0.5f, 0.3f, 0.2f, 0.1f, 0.05f}
    };

    // Camera
    bool autoRotate_ = true;

    // Hotspot data
    struct Hotspot {
        float axisX, axisY, axisZ; // Rotation axis
        float angle;               // Current angle
        float speed;               // Rotation speed
        float intensity;           // Current intensity
    };
    std::array<Hotspot, kNumHotspots> hotspots_;

    // Uniform data
    struct Uniforms {
        float viewProj[16];
        float cameraPosX, cameraPosY, cameraPosZ;
        float time;
        float particleSize;
        float alphaFalloff;
        uint32_t colormap;
        float hotspotFocus;
        // Hotspot directions and intensities
        float hotspot0[4]; // x, y, z, intensity
        float hotspot1[4];
        float hotspot2[4];
        float hotspot3[4];
    };

    void initializeHotspots() {
        std::uniform_real_distribution<float> dist(0.0f, 1.0f);
        for (auto& hs : hotspots_) {
            // Random axis on sphere
            float theta = dist(rng_) * 2.0f * static_cast<float>(M_PI);
            float phi = std::acos(1.0f - 2.0f * dist(rng_));
            hs.axisX = std::sin(phi) * std::cos(theta);
            hs.axisY = std::sin(phi) * std::sin(theta);
            hs.axisZ = std::cos(phi);

            hs.angle = dist(rng_) * 2.0f * static_cast<float>(M_PI);
            hs.speed = 0.3f + dist(rng_) * 0.4f;
            hs.intensity = hotspotIntensity_;
        }
    }

    void updateHotspots(float dt) {
        for (auto& hs : hotspots_) {
            hs.angle += hs.speed * dt * animationSpeed_;
            if (hs.angle > 2.0f * static_cast<float>(M_PI)) {
                hs.angle -= 2.0f * static_cast<float>(M_PI);
            }
            // Pulsing intensity
            hs.intensity = hotspotIntensity_ * (0.7f + 0.3f * std::sin(time_ * 0.5f + hs.angle));
        }
    }

    // Rotate a vector around an axis using Rodrigues' formula
    void rotateVector(float& x, float& y, float& z, float ax, float ay, float az, float angle) {
        float c = std::cos(angle);
        float s = std::sin(angle);
        float dot = ax * x + ay * y + az * z;
        float crossX = ay * z - az * y;
        float crossY = az * x - ax * z;
        float crossZ = ax * y - ay * x;

        float newX = x * c + crossX * s + ax * dot * (1 - c);
        float newY = y * c + crossY * s + ay * dot * (1 - c);
        float newZ = z * c + crossZ * s + az * dot * (1 - c);

        x = newX;
        y = newY;
        z = newZ;
    }

    void updateUniforms() {
        Uniforms uniforms = {};

        // Auto-rotate if enabled
        if (autoRotate_) {
            orbitControls_.setYaw(time_ * 0.2f);
        }

        // Get camera position and matrices from orbit controls
        glm::vec3 camPos = orbitControls_.getPosition();
        uniforms.cameraPosX = camPos.x;
        uniforms.cameraPosY = camPos.y;
        uniforms.cameraPosZ = camPos.z;

        // Get view-projection matrix
        float aspect = static_cast<float>(window_->pixelWidth()) / static_cast<float>(window_->pixelHeight());
        glm::mat4 viewProj = orbitControls_.getViewProjectionMatrix(aspect, 45.0f, 0.1f, 100.0f);
        std::memcpy(uniforms.viewProj, glm::value_ptr(viewProj), 64);

        uniforms.time = time_;
        uniforms.particleSize = particleSize_;
        uniforms.alphaFalloff = alphaFalloff_;
        uniforms.colormap = static_cast<uint32_t>(colormapIndex_);
        uniforms.hotspotFocus = hotspotFocus_;

        // Hotspot directions (rotated around their axes)
        auto setHotspot = [this](float* out, const Hotspot& hs) {
            // Start with (1, 0, 0) and rotate around axis
            float x = 1.0f, y = 0.0f, z = 0.0f;
            rotateVector(x, y, z, hs.axisX, hs.axisY, hs.axisZ, hs.angle);
            out[0] = x;
            out[1] = y;
            out[2] = z;
            out[3] = hs.intensity;
        };

        setHotspot(uniforms.hotspot0, hotspots_[0]);
        setHotspot(uniforms.hotspot1, hotspots_[1]);
        setHotspot(uniforms.hotspot2, hotspots_[2]);
        setHotspot(uniforms.hotspot3, hotspots_[3]);

        wgpuQueueWriteBuffer(ctx_.queue(), uniformBuffer_, 0, &uniforms, sizeof(uniforms));
    }

    void createParticleBuffers() {
        WGPUDevice device = ctx_.device();

        // Billboard vertices (quad)
        float vertices[] = {
            -0.5f, -0.5f,
             0.5f, -0.5f,
             0.5f,  0.5f,
            -0.5f, -0.5f,
             0.5f,  0.5f,
            -0.5f,  0.5f,
        };

        WGPUBufferDescriptor vertexDesc = {};
        vertexDesc.size = sizeof(vertices);
        vertexDesc.usage = WGPUBufferUsage_Vertex | WGPUBufferUsage_CopyDst;
        vertexBuffer_ = wgpuDeviceCreateBuffer(device, &vertexDesc);
        wgpuQueueWriteBuffer(ctx_.queue(), vertexBuffer_, 0, vertices, sizeof(vertices));

        // Instance data - Fibonacci sphere distribution
        std::vector<float> instanceData(particleCount_ * 6); // pos(3) + normal(3)
        const float phi = static_cast<float>(M_PI) * (3.0f - std::sqrt(5.0f)); // Golden angle

        for (int i = 0; i < particleCount_; i++) {
            float y = 1.0f - (static_cast<float>(i) / static_cast<float>(particleCount_ - 1)) * 2.0f;
            float radius = std::sqrt(1.0f - y * y);
            float theta = phi * static_cast<float>(i);

            float x = std::cos(theta) * radius;
            float z = std::sin(theta) * radius;

            // Position (on unit sphere, scaled in shader)
            instanceData[i * 6 + 0] = x;
            instanceData[i * 6 + 1] = y;
            instanceData[i * 6 + 2] = z;
            // Normal (same as position for unit sphere)
            instanceData[i * 6 + 3] = x;
            instanceData[i * 6 + 4] = y;
            instanceData[i * 6 + 5] = z;
        }

        WGPUBufferDescriptor instanceDesc = {};
        instanceDesc.size = instanceData.size() * sizeof(float);
        instanceDesc.usage = WGPUBufferUsage_Vertex | WGPUBufferUsage_CopyDst;
        instanceBuffer_ = wgpuDeviceCreateBuffer(device, &instanceDesc);
        wgpuQueueWriteBuffer(ctx_.queue(), instanceBuffer_, 0, instanceData.data(), instanceDesc.size);

        // Uniform buffer
        WGPUBufferDescriptor uniformDesc = {};
        uniformDesc.size = sizeof(Uniforms);
        uniformDesc.usage = WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst;
        uniformBuffer_ = wgpuDeviceCreateBuffer(device, &uniformDesc);
    }

    void releaseParticleBuffers() {
        if (bindGroup_) { wgpuBindGroupRelease(bindGroup_); bindGroup_ = nullptr; }
        if (uniformBuffer_) { wgpuBufferRelease(uniformBuffer_); uniformBuffer_ = nullptr; }
        if (instanceBuffer_) { wgpuBufferRelease(instanceBuffer_); instanceBuffer_ = nullptr; }
        if (vertexBuffer_) { wgpuBufferRelease(vertexBuffer_); vertexBuffer_ = nullptr; }
    }

    void recreateParticleBuffers() {
        // Release old resources
        releaseParticleBuffers();

        // Create new buffers
        createParticleBuffers();

        // Recreate bind group with new uniform buffer
        WGPUBindGroupEntry bindEntry = {};
        bindEntry.binding = 0;
        bindEntry.buffer = uniformBuffer_;
        bindEntry.size = sizeof(Uniforms);

        WGPUBindGroupDescriptor bindGroupDesc = {};
        bindGroupDesc.layout = bindGroupLayout_;
        bindGroupDesc.entryCount = 1;
        bindGroupDesc.entries = &bindEntry;
        bindGroup_ = wgpuDeviceCreateBindGroup(ctx_.device(), &bindGroupDesc);
    }

    void createParticlePipeline() {
        WGPUDevice device = ctx_.device();

        const char* shaderSource = R"(
struct Uniforms {
    viewProj: mat4x4f,
    cameraPos: vec3f,
    time: f32,
    particleSize: f32,
    alphaFalloff: f32,
    colormap: u32,
    hotspotFocus: f32,
    hotspot0: vec4f,
    hotspot1: vec4f,
    hotspot2: vec4f,
    hotspot3: vec4f,
}

@group(0) @binding(0) var<uniform> uniforms: Uniforms;

struct VertexInput {
    @location(0) offset: vec2f,
    @location(1) position: vec3f,
    @location(2) normal: vec3f,
}

struct VertexOutput {
    @builtin(position) position: vec4f,
    @location(0) uv: vec2f,
    @location(1) heat: f32,
}

fn jet(t: f32) -> vec3f {
    let r = clamp(1.5 - abs(4.0 * t - 3.0), 0.0, 1.0);
    let g = clamp(1.5 - abs(4.0 * t - 2.0), 0.0, 1.0);
    let b = clamp(1.5 - abs(4.0 * t - 1.0), 0.0, 1.0);
    return vec3f(r, g, b);
}

fn hot(t: f32) -> vec3f {
    return vec3f(
        clamp(t * 3.0, 0.0, 1.0),
        clamp(t * 3.0 - 1.0, 0.0, 1.0),
        clamp(t * 3.0 - 2.0, 0.0, 1.0)
    );
}

fn viridis(t: f32) -> vec3f {
    let c0 = vec3f(0.267, 0.004, 0.329);
    let c1 = vec3f(0.127, 0.566, 0.550);
    let c2 = vec3f(0.993, 0.906, 0.144);
    if (t < 0.5) {
        return mix(c0, c1, t * 2.0);
    } else {
        return mix(c1, c2, (t - 0.5) * 2.0);
    }
}

fn coolWarm(t: f32) -> vec3f {
    let cool = vec3f(0.231, 0.298, 0.753);
    let warm = vec3f(0.706, 0.016, 0.149);
    let mid = vec3f(0.865, 0.865, 0.865);
    if (t < 0.5) {
        return mix(cool, mid, t * 2.0);
    } else {
        return mix(mid, warm, (t - 0.5) * 2.0);
    }
}

fn applyColormap(t: f32, mapType: u32) -> vec3f {
    switch (mapType) {
        case 0u: { return jet(t); }
        case 1u: { return hot(t); }
        case 2u: { return viridis(t); }
        case 3u: { return coolWarm(t); }
        default: { return hot(t); }
    }
}

@vertex
fn vs_main(in: VertexInput) -> VertexOutput {
    var out: VertexOutput;

    // Calculate heat from hotspots
    var heat = 0.0;
    let n = normalize(in.normal);

    let d0 = max(0.0, dot(n, normalize(uniforms.hotspot0.xyz)));
    heat += pow(d0, uniforms.hotspotFocus) * uniforms.hotspot0.w;

    let d1 = max(0.0, dot(n, normalize(uniforms.hotspot1.xyz)));
    heat += pow(d1, uniforms.hotspotFocus) * uniforms.hotspot1.w;

    let d2 = max(0.0, dot(n, normalize(uniforms.hotspot2.xyz)));
    heat += pow(d2, uniforms.hotspotFocus) * uniforms.hotspot2.w;

    let d3 = max(0.0, dot(n, normalize(uniforms.hotspot3.xyz)));
    heat += pow(d3, uniforms.hotspotFocus) * uniforms.hotspot3.w;

    heat = clamp(heat, 0.0, 1.0);

    // Billboard orientation (face camera)
    let worldPos = in.position;
    let toCamera = normalize(uniforms.cameraPos - worldPos);
    var right = normalize(cross(vec3f(0.0, 1.0, 0.0), toCamera));
    var up = normalize(cross(toCamera, right));

    // Handle degenerate case when looking straight down/up
    if (length(right) < 0.001) {
        right = vec3f(1.0, 0.0, 0.0);
        up = vec3f(0.0, 0.0, 1.0);
    }

    // Offset by billboard vertex
    let billboardPos = worldPos + (right * in.offset.x + up * in.offset.y) * uniforms.particleSize;

    out.position = uniforms.viewProj * vec4f(billboardPos, 1.0);
    out.uv = in.offset + 0.5;
    out.heat = heat;

    return out;
}

@fragment
fn fs_main(in: VertexOutput) -> @location(0) vec4f {
    // Gaussian falloff from center
    let dist = length(in.uv - 0.5) * 2.0;
    let alpha = exp(-uniforms.alphaFalloff * dist * dist);

    // Discard pixels outside circle
    if (dist > 1.0) {
        discard;
    }

    // Apply colormap based on heat
    let color = applyColormap(in.heat, uniforms.colormap);

    // Emissive output for bloom (brighter for hot areas)
    let emissive = color * (0.5 + in.heat * 2.5);

    return vec4f(emissive, alpha * in.heat);
}
)";

        WGPUShaderSourceWGSL wgslSource = {};
        wgslSource.chain.sType = WGPUSType_ShaderSourceWGSL;
        wgslSource.code = toStringView(shaderSource);

        WGPUShaderModuleDescriptor shaderDesc = {};
        shaderDesc.nextInChain = &wgslSource.chain;
        shaderModule_ = wgpuDeviceCreateShaderModule(device, &shaderDesc);

        // Vertex layout - billboard offset
        WGPUVertexAttribute vertexAttr = {};
        vertexAttr.format = WGPUVertexFormat_Float32x2;
        vertexAttr.offset = 0;
        vertexAttr.shaderLocation = 0;

        WGPUVertexBufferLayout vertexLayout = {};
        vertexLayout.arrayStride = 8;
        vertexLayout.stepMode = WGPUVertexStepMode_Vertex;
        vertexLayout.attributeCount = 1;
        vertexLayout.attributes = &vertexAttr;

        // Instance layout - position + normal
        WGPUVertexAttribute instanceAttrs[2] = {};
        instanceAttrs[0].format = WGPUVertexFormat_Float32x3;
        instanceAttrs[0].offset = 0;
        instanceAttrs[0].shaderLocation = 1;
        instanceAttrs[1].format = WGPUVertexFormat_Float32x3;
        instanceAttrs[1].offset = 12;
        instanceAttrs[1].shaderLocation = 2;

        WGPUVertexBufferLayout instanceLayout = {};
        instanceLayout.arrayStride = 24;
        instanceLayout.stepMode = WGPUVertexStepMode_Instance;
        instanceLayout.attributeCount = 2;
        instanceLayout.attributes = instanceAttrs;

        WGPUVertexBufferLayout layouts[2] = {vertexLayout, instanceLayout};

        // Bind group layout
        WGPUBindGroupLayoutEntry layoutEntry = {};
        layoutEntry.binding = 0;
        layoutEntry.visibility = WGPUShaderStage_Vertex | WGPUShaderStage_Fragment;
        layoutEntry.buffer.type = WGPUBufferBindingType_Uniform;

        WGPUBindGroupLayoutDescriptor layoutDesc = {};
        layoutDesc.entryCount = 1;
        layoutDesc.entries = &layoutEntry;
        bindGroupLayout_ = wgpuDeviceCreateBindGroupLayout(device, &layoutDesc);

        WGPUPipelineLayoutDescriptor pipelineLayoutDesc = {};
        pipelineLayoutDesc.bindGroupLayoutCount = 1;
        pipelineLayoutDesc.bindGroupLayouts = &bindGroupLayout_;
        WGPUPipelineLayout pipelineLayout = wgpuDeviceCreatePipelineLayout(device, &pipelineLayoutDesc);

        // Color target with alpha blending
        WGPUBlendState blendState = {};
        blendState.color.srcFactor = WGPUBlendFactor_SrcAlpha;
        blendState.color.dstFactor = WGPUBlendFactor_One; // Additive blending
        blendState.color.operation = WGPUBlendOperation_Add;
        blendState.alpha.srcFactor = WGPUBlendFactor_One;
        blendState.alpha.dstFactor = WGPUBlendFactor_One;
        blendState.alpha.operation = WGPUBlendOperation_Add;

        WGPUColorTargetState colorTarget = {};
        colorTarget.format = mgfx::BloomEffect::kHDRFormat;
        colorTarget.blend = &blendState;
        colorTarget.writeMask = WGPUColorWriteMask_All;

        WGPUFragmentState fragment = {};
        fragment.module = shaderModule_;
        fragment.entryPoint = toStringView("fs_main");
        fragment.targetCount = 1;
        fragment.targets = &colorTarget;

        // Depth state
        WGPUDepthStencilState depthState = {};
        depthState.format = WGPUTextureFormat_Depth24Plus;
        depthState.depthWriteEnabled = WGPUOptionalBool_False; // No depth write for additive particles
        depthState.depthCompare = WGPUCompareFunction_Less;

        WGPURenderPipelineDescriptor pipelineDesc = {};
        pipelineDesc.layout = pipelineLayout;
        pipelineDesc.vertex.module = shaderModule_;
        pipelineDesc.vertex.entryPoint = toStringView("vs_main");
        pipelineDesc.vertex.bufferCount = 2;
        pipelineDesc.vertex.buffers = layouts;
        pipelineDesc.primitive.topology = WGPUPrimitiveTopology_TriangleList;
        pipelineDesc.depthStencil = &depthState;
        pipelineDesc.fragment = &fragment;
        pipelineDesc.multisample.count = static_cast<uint32_t>(sampleCount_);
        pipelineDesc.multisample.mask = ~0u;

        pipeline_ = wgpuDeviceCreateRenderPipeline(device, &pipelineDesc);

        // Bind group
        WGPUBindGroupEntry bindEntry = {};
        bindEntry.binding = 0;
        bindEntry.buffer = uniformBuffer_;
        bindEntry.size = sizeof(Uniforms);

        WGPUBindGroupDescriptor bindGroupDesc = {};
        bindGroupDesc.layout = bindGroupLayout_;
        bindGroupDesc.entryCount = 1;
        bindGroupDesc.entries = &bindEntry;
        bindGroup_ = wgpuDeviceCreateBindGroup(device, &bindGroupDesc);

        wgpuPipelineLayoutRelease(pipelineLayout);
    }

    void releaseParticlePipeline() {
        if (bindGroup_) { wgpuBindGroupRelease(bindGroup_); bindGroup_ = nullptr; }
        if (bindGroupLayout_) { wgpuBindGroupLayoutRelease(bindGroupLayout_); bindGroupLayout_ = nullptr; }
        if (pipeline_) { wgpuRenderPipelineRelease(pipeline_); pipeline_ = nullptr; }
        if (shaderModule_) { wgpuShaderModuleRelease(shaderModule_); shaderModule_ = nullptr; }
    }

    void recreateParticlePipeline() {
        releaseParticlePipeline();
        createParticlePipeline();
    }

    void renderParticles(WGPURenderPassEncoder pass, int width, int height) {
        (void)width;
        (void)height;

        wgpuRenderPassEncoderSetPipeline(pass, pipeline_);
        wgpuRenderPassEncoderSetBindGroup(pass, 0, bindGroup_, 0, nullptr);
        wgpuRenderPassEncoderSetVertexBuffer(pass, 0, vertexBuffer_, 0, 6 * 2 * sizeof(float));
        wgpuRenderPassEncoderSetVertexBuffer(pass, 1, instanceBuffer_, 0, particleCount_ * 6 * sizeof(float));
        wgpuRenderPassEncoderDraw(pass, 6, static_cast<uint32_t>(particleCount_), 0, 0);
    }
};
