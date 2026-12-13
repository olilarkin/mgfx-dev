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
#include <algorithm>

#ifdef MGFX_HAS_IMGUI
#include <imgui.h>
#endif

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

// Aizawa Attractor Example
// Renders a chaotic 3D attractor as a glowing particle trail with bloom.
// Uses RK4 integration with a circular buffer of trail points.

class AizawaAttractorExample : public Example {
public:
    explicit AizawaAttractorExample(mgfx::Context& ctx)
        : ctx_(ctx)
        , window_(ctx.windows()[0])
    {
        orbitControls_.setDistance(3.0f);
        orbitControls_.setPitch(0.4f);
        orbitControls_.setDistanceLimits(1.0f, 15.0f);

        // Allocate trail buffer
        trail_.resize(static_cast<size_t>(trailCapacity_) * 4); // x, y, z, heat

        // Warmup: run 500 steps to reach the attractor manifold
        for (int i = 0; i < 500; i++) {
            rk4Step(dt_ * speed_);
        }

        // Fill initial trail
        for (int i = 0; i < trailCapacity_; i++) {
            rk4Step(dt_ * speed_);
            float vx = 0.0f, vy = 0.0f, vz = 0.0f;
            aizawaDerivatives(x_, y_, z_, vx, vy, vz);
            float vel = std::sqrt(vx * vx + vy * vy + vz * vz);
            writeTrailPoint(vel);
        }

        createBuffers();
        createPipeline();

        int w = window_->pixelWidth();
        int h = window_->pixelHeight();
        bloom_ = mgfx::BloomEffect::Create(ctx_.device(), ctx_.queue(), w, h, sampleCount_);
        if (bloom_) {
            bloom_->setConfig(bloomConfig_);
        }
    }

    ~AizawaAttractorExample() override {
        bloom_.reset();
        releasePipeline();
        releaseBuffers();
    }

    const char* name() const override { return "Aizawa Attractor"; }

    const char* description() const override {
        return "Chaotic 3D attractor with bloom:\n"
               "- RK4-integrated Aizawa system\n"
               "- Velocity-colored particle trail\n"
               "- Multiple colormaps\n"
               "- Bloom post-processing";
    }

    void onUpdate(float deltaTime) override {
        time_ += deltaTime;

        // Check for resize
        int w = window_->pixelWidth();
        int h = window_->pixelHeight();
        if (bloom_ && (w != bloom_->width() || h != bloom_->height())) {
            bloom_->resize(w, h);
        }

        if (pendingSampleCount_ != sampleCount_) {
            sampleCount_ = pendingSampleCount_;
            if (bloom_) bloom_->setSampleCount(sampleCount_);
            recreatePipeline();
        }

        // Handle trail capacity change
        if (pendingTrailCapacity_ != trailCapacity_) {
            trailCapacity_ = pendingTrailCapacity_;
            trail_.resize(static_cast<size_t>(trailCapacity_) * 4);
            writeHead_ = 0;
            trailCount_ = 0;
            recreateBuffers();
        }

        // Simulate
        for (int i = 0; i < stepsPerFrame_; i++) {
            rk4Step(dt_ * speed_);

            // Divergence check
            if (x_ * x_ + y_ * y_ + z_ * z_ > 1000.0f) {
                resetState();
            }

            float vx = 0.0f, vy = 0.0f, vz = 0.0f;
            aizawaDerivatives(x_, y_, z_, vx, vy, vz);
            float vel = std::sqrt(vx * vx + vy * vy + vz * vz);
            writeTrailPoint(vel);
        }

        // Upload instance data
        int count = std::min(trailCount_, trailCapacity_);
        if (count > 0) {
            wgpuQueueWriteBuffer(ctx_.queue(), instanceBuffer_, 0,
                                 trail_.data(), static_cast<size_t>(count) * 4 * sizeof(float));
        }

        updateUniforms();
    }

    void onRender(WGPURenderPassEncoder encoder) override {
        if (!bloom_) return;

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
        // Attractor parameters
        if (ImGui::CollapsingHeader("Attractor", ImGuiTreeNodeFlags_DefaultOpen)) {
            ImGui::SliderFloat("a", &pa_, 0.0f, 2.0f);
            ImGui::SliderFloat("b", &pb_, 0.0f, 2.0f);
            ImGui::SliderFloat("c", &pc_, 0.0f, 2.0f);
            ImGui::SliderFloat("d", &pd_, 0.0f, 5.0f);
            ImGui::SliderFloat("e", &pe_, 0.0f, 1.0f);
            ImGui::SliderFloat("f", &pf_, 0.0f, 1.0f);
            if (ImGui::Button("Reset Params")) {
                pa_ = 0.95f; pb_ = 0.7f; pc_ = 0.6f;
                pd_ = 3.5f; pe_ = 0.25f; pf_ = 0.1f;
                resetState();
            }
        }

        // Simulation
        if (ImGui::CollapsingHeader("Simulation", ImGuiTreeNodeFlags_DefaultOpen)) {
            ImGui::SliderInt("Trail Length", &pendingTrailCapacity_, 5000, kMaxTrail);
            ImGui::SliderInt("Steps/Frame", &stepsPerFrame_, 1, 200);
            ImGui::SliderFloat("dt", &dt_, 0.0001f, 0.01f, "%.4f");
            ImGui::SliderFloat("Speed", &speed_, 0.1f, 5.0f);
        }

        // Rendering
        if (ImGui::CollapsingHeader("Rendering", ImGuiTreeNodeFlags_DefaultOpen)) {
            ImGui::SliderFloat("Particle Size", &particleSize_, 0.002f, 0.2f);
            ImGui::SliderFloat("Alpha Falloff", &alphaFalloff_, 0.5f, 5.0f);
            const char* colormaps[] = {"Jet", "Hot", "Viridis", "Cool-Warm"};
            ImGui::Combo("Colormap", &colormapIndex_, colormaps, 4);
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

        // Camera
        if (ImGui::CollapsingHeader("Camera")) {
            ImGui::Checkbox("Auto Rotate", &autoRotate_);
            float dist = orbitControls_.distance();
            if (ImGui::SliderFloat("Distance", &dist, 1.0f, 15.0f)) {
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
        if (!autoRotate_ && orbitControls_.onEvent(event)) {
            return true;
        }
        return false;
    }

private:
    static constexpr int kDefaultTrail = 50000;
    static constexpr int kMaxTrail = 100000;

    mgfx::Context& ctx_;
    mgfx::Window* window_;
    std::unique_ptr<mgfx::BloomEffect> bloom_;
    OrbitControls orbitControls_;

    // WebGPU resources
    WGPUShaderModule shaderModule_ = nullptr;
    WGPURenderPipeline pipeline_ = nullptr;
    WGPUBuffer vertexBuffer_ = nullptr;
    WGPUBuffer instanceBuffer_ = nullptr;
    WGPUBuffer uniformBuffer_ = nullptr;
    WGPUBindGroupLayout bindGroupLayout_ = nullptr;
    WGPUBindGroup bindGroup_ = nullptr;

    // Attractor state
    float x_ = 0.1f, y_ = 0.0f, z_ = 0.0f;

    // Attractor parameters
    float pa_ = 0.95f, pb_ = 0.7f, pc_ = 0.6f;
    float pd_ = 3.5f, pe_ = 0.25f, pf_ = 0.1f;

    // Simulation
    float dt_ = 0.002f;
    float speed_ = 1.0f;
    int stepsPerFrame_ = 50;
    int trailCapacity_ = kDefaultTrail;
    int pendingTrailCapacity_ = kDefaultTrail;
    int writeHead_ = 0;
    int trailCount_ = 0;
    float minVel_ = 1e10f, maxVel_ = 0.0f;

    // Trail data: x, y, z, heat per point
    std::vector<float> trail_;

    // Rendering
    float time_ = 0.0f;
    float particleSize_ = 0.008f;
    float alphaFalloff_ = 2.0f;
    int colormapIndex_ = 1; // Hot
    int sampleCount_ = 1;
    int pendingSampleCount_ = 1;
    bool autoRotate_ = true;

    // Bloom
    mgfx::BloomConfig bloomConfig_ = {
        .threshold = 0.0f,
        .intensity = 1.8f,
        .blurPasses = 4,
        .enableToneMapping = true,
        .enableGammaCorrection = true,
        .blurWeights = {0.5f, 0.3f, 0.2f, 0.1f, 0.05f}
    };

    // Uniforms
    struct Uniforms {
        float viewProj[16];
        float cameraPosX, cameraPosY, cameraPosZ;
        float time;
        float particleSize;
        float alphaFalloff;
        uint32_t colormap;
        uint32_t writeHead;
        uint32_t trailCapacity;
        uint32_t trailCount;
        float minVel;
        float maxVel;
    };

    void aizawaDerivatives(float x, float y, float z, float& dx, float& dy, float& dz) {
        dx = (z - pb_) * x - pd_ * y;
        dy = pd_ * x + (z - pb_) * y;
        dz = pc_ + pa_ * z - (z * z * z) / 3.0f
             - (x * x + y * y) * (1.0f + pe_ * z)
             + pf_ * z * x * x * x;
    }

    void rk4Step(float h) {
        float k1x, k1y, k1z, k2x, k2y, k2z, k3x, k3y, k3z, k4x, k4y, k4z;

        aizawaDerivatives(x_, y_, z_, k1x, k1y, k1z);
        aizawaDerivatives(x_ + h * 0.5f * k1x, y_ + h * 0.5f * k1y, z_ + h * 0.5f * k1z, k2x, k2y, k2z);
        aizawaDerivatives(x_ + h * 0.5f * k2x, y_ + h * 0.5f * k2y, z_ + h * 0.5f * k2z, k3x, k3y, k3z);
        aizawaDerivatives(x_ + h * k3x, y_ + h * k3y, z_ + h * k3z, k4x, k4y, k4z);

        x_ += h * (k1x + 2.0f * k2x + 2.0f * k3x + k4x) / 6.0f;
        y_ += h * (k1y + 2.0f * k2y + 2.0f * k3y + k4y) / 6.0f;
        z_ += h * (k1z + 2.0f * k2z + 2.0f * k3z + k4z) / 6.0f;
    }

    void resetState() {
        x_ = 0.1f; y_ = 0.0f; z_ = 0.0f;
        writeHead_ = 0;
        trailCount_ = 0;
        minVel_ = 1e10f;
        maxVel_ = 0.0f;
        for (int i = 0; i < 500; i++) {
            rk4Step(dt_ * speed_);
        }
    }

    void writeTrailPoint(float vel) {
        size_t idx = static_cast<size_t>(writeHead_) * 4;
        trail_[idx + 0] = x_;
        trail_[idx + 1] = y_;
        trail_[idx + 2] = z_;
        trail_[idx + 3] = vel; // Store raw velocity, normalize later

        if (vel < minVel_) minVel_ = vel;
        if (vel > maxVel_) maxVel_ = vel;

        writeHead_ = (writeHead_ + 1) % trailCapacity_;
        if (trailCount_ < trailCapacity_) trailCount_++;
    }

    void updateUniforms() {
        Uniforms uniforms = {};

        if (autoRotate_) {
            orbitControls_.setYaw(time_ * 0.2f);
        }

        glm::vec3 camPos = orbitControls_.getPosition();
        uniforms.cameraPosX = camPos.x;
        uniforms.cameraPosY = camPos.y;
        uniforms.cameraPosZ = camPos.z;

        float aspect = static_cast<float>(window_->pixelWidth()) / static_cast<float>(window_->pixelHeight());
        glm::mat4 viewProj = orbitControls_.getViewProjectionMatrix(aspect, 45.0f, 0.1f, 100.0f);
        std::memcpy(uniforms.viewProj, glm::value_ptr(viewProj), 64);

        uniforms.time = time_;
        uniforms.particleSize = particleSize_;
        uniforms.alphaFalloff = alphaFalloff_;
        uniforms.colormap = static_cast<uint32_t>(colormapIndex_);
        uniforms.writeHead = static_cast<uint32_t>(writeHead_);
        uniforms.trailCapacity = static_cast<uint32_t>(trailCapacity_);
        uniforms.trailCount = static_cast<uint32_t>(std::min(trailCount_, trailCapacity_));
        uniforms.minVel = minVel_;
        uniforms.maxVel = maxVel_;

        wgpuQueueWriteBuffer(ctx_.queue(), uniformBuffer_, 0, &uniforms, sizeof(uniforms));
    }

    void createBuffers() {
        WGPUDevice device = ctx_.device();

        // Billboard quad vertices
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

        // Instance buffer for trail points (position + heat)
        WGPUBufferDescriptor instanceDesc = {};
        instanceDesc.size = static_cast<uint64_t>(kMaxTrail) * 4 * sizeof(float);
        instanceDesc.usage = WGPUBufferUsage_Vertex | WGPUBufferUsage_CopyDst;
        instanceBuffer_ = wgpuDeviceCreateBuffer(device, &instanceDesc);

        // Uniform buffer
        WGPUBufferDescriptor uniformDesc = {};
        uniformDesc.size = sizeof(Uniforms);
        uniformDesc.usage = WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst;
        uniformBuffer_ = wgpuDeviceCreateBuffer(device, &uniformDesc);
    }

    void releaseBuffers() {
        if (bindGroup_) { wgpuBindGroupRelease(bindGroup_); bindGroup_ = nullptr; }
        if (uniformBuffer_) { wgpuBufferRelease(uniformBuffer_); uniformBuffer_ = nullptr; }
        if (instanceBuffer_) { wgpuBufferRelease(instanceBuffer_); instanceBuffer_ = nullptr; }
        if (vertexBuffer_) { wgpuBufferRelease(vertexBuffer_); vertexBuffer_ = nullptr; }
    }

    void recreateBuffers() {
        releaseBuffers();
        createBuffers();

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

    void createPipeline() {
        WGPUDevice device = ctx_.device();

        const char* shaderSource = R"(
struct Uniforms {
    viewProj: mat4x4f,
    cameraPos: vec3f,
    time: f32,
    particleSize: f32,
    alphaFalloff: f32,
    colormap: u32,
    writeHead: u32,
    trailCapacity: u32,
    trailCount: u32,
    minVel: f32,
    maxVel: f32,
}

@group(0) @binding(0) var<uniform> uniforms: Uniforms;

struct VertexInput {
    @location(0) offset: vec2f,
    @location(1) position: vec3f,
    @location(2) heat: f32,
    @builtin(instance_index) instanceIdx: u32,
}

struct VertexOutput {
    @builtin(position) position: vec4f,
    @location(0) uv: vec2f,
    @location(1) heat: f32,
    @location(2) age: f32,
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

    // Compute age: how old is this point relative to the write head
    let idx = i32(in.instanceIdx);
    let head = i32(uniforms.writeHead);
    let cap = i32(uniforms.trailCapacity);
    let count = i32(uniforms.trailCount);
    // newest (head-1) = 1 tick, oldest (head) = cap ticks
    let ageTicks = (head - idx - 1 + cap) % cap + 1;
    let age = f32(ageTicks) / f32(count);
    out.age = age;

    // Billboard orientation
    let worldPos = in.position;
    let toCamera = normalize(uniforms.cameraPos - worldPos);
    var right = normalize(cross(vec3f(0.0, 1.0, 0.0), toCamera));
    var up = normalize(cross(toCamera, right));

    if (length(right) < 0.001) {
        right = vec3f(1.0, 0.0, 0.0);
        up = vec3f(0.0, 0.0, 1.0);
    }

    let billboardPos = worldPos + (right * in.offset.x + up * in.offset.y) * uniforms.particleSize;

    out.position = uniforms.viewProj * vec4f(billboardPos, 1.0);
    out.uv = in.offset + 0.5;

    // Normalize heat from raw velocity using min/max
    let velRange = uniforms.maxVel - uniforms.minVel;
    if (velRange > 0.0) {
        out.heat = clamp((in.heat - uniforms.minVel) / velRange, 0.0, 1.0);
    } else {
        out.heat = 0.5;
    }

    return out;
}

@fragment
fn fs_main(in: VertexOutput) -> @location(0) vec4f {
    // Gaussian falloff from center
    let dist = length(in.uv - 0.5) * 2.0;
    let gaussian = exp(-uniforms.alphaFalloff * dist * dist);

    if (dist > 1.0) {
        discard;
    }

    // Age-based fade: newest = bright, oldest = dim
    // a^1.5 without pow(): pow(0, y) can produce NaN under fast-math, and a single
    // NaN pixel spreads through the bloom pyramid as a black block
    let a = clamp(1.0 - in.age, 0.0, 1.0);
    let ageFade = a * sqrt(a);

    let color = applyColormap(in.heat, uniforms.colormap);
    let emissive = color * (0.5 + in.heat * 2.0) * ageFade;
    let alpha = gaussian * ageFade;

    return vec4f(emissive, alpha);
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

        // Instance layout - position (vec3f) + heat (f32) = 16 bytes
        WGPUVertexAttribute instanceAttrs[2] = {};
        instanceAttrs[0].format = WGPUVertexFormat_Float32x3;
        instanceAttrs[0].offset = 0;
        instanceAttrs[0].shaderLocation = 1;
        instanceAttrs[1].format = WGPUVertexFormat_Float32;
        instanceAttrs[1].offset = 12;
        instanceAttrs[1].shaderLocation = 2;

        WGPUVertexBufferLayout instanceLayout = {};
        instanceLayout.arrayStride = 16;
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

        // Additive blending
        WGPUBlendState blendState = {};
        blendState.color.srcFactor = WGPUBlendFactor_SrcAlpha;
        blendState.color.dstFactor = WGPUBlendFactor_One;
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

        // Depth state - no depth write for additive particles
        WGPUDepthStencilState depthState = {};
        depthState.format = WGPUTextureFormat_Depth24Plus;
        depthState.depthWriteEnabled = WGPUOptionalBool_False;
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

    void releasePipeline() {
        if (bindGroup_) { wgpuBindGroupRelease(bindGroup_); bindGroup_ = nullptr; }
        if (bindGroupLayout_) { wgpuBindGroupLayoutRelease(bindGroupLayout_); bindGroupLayout_ = nullptr; }
        if (pipeline_) { wgpuRenderPipelineRelease(pipeline_); pipeline_ = nullptr; }
        if (shaderModule_) { wgpuShaderModuleRelease(shaderModule_); shaderModule_ = nullptr; }
    }

    void recreatePipeline() {
        releasePipeline();
        createPipeline();
    }

    void renderParticles(WGPURenderPassEncoder pass, int width, int height) {
        (void)width;
        (void)height;

        int count = std::min(trailCount_, trailCapacity_);
        if (count <= 0) return;

        wgpuRenderPassEncoderSetPipeline(pass, pipeline_);
        wgpuRenderPassEncoderSetBindGroup(pass, 0, bindGroup_, 0, nullptr);
        wgpuRenderPassEncoderSetVertexBuffer(pass, 0, vertexBuffer_, 0, 6 * 2 * sizeof(float));
        wgpuRenderPassEncoderSetVertexBuffer(pass, 1, instanceBuffer_, 0,
                                             static_cast<uint64_t>(count) * 4 * sizeof(float));
        wgpuRenderPassEncoderDraw(pass, 6, static_cast<uint32_t>(count), 0, 0);
    }
};
