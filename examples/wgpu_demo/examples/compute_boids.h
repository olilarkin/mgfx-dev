#pragma once

#include "../example.h"
#include <imgui.h>
#include <cmath>
#include <cstring>
#include <random>

// Demonstrates compute shaders for particle simulation (flocking behavior)
class ComputeBoidsExample : public Example {
public:
    explicit ComputeBoidsExample(mgfx::Context& ctx) : ctx_(ctx), window_(ctx.windows()[0]) {
        createComputePipeline();
        createRenderPipeline();
        createBuffers();
    }

    ~ComputeBoidsExample() override {
        if (renderBindGroup_) wgpuBindGroupRelease(renderBindGroup_);
        if (computeBindGroups_[0]) wgpuBindGroupRelease(computeBindGroups_[0]);
        if (computeBindGroups_[1]) wgpuBindGroupRelease(computeBindGroups_[1]);
        if (computeBindGroupLayout_) wgpuBindGroupLayoutRelease(computeBindGroupLayout_);
        if (renderBindGroupLayout_) wgpuBindGroupLayoutRelease(renderBindGroupLayout_);
        if (simParamsBuffer_) wgpuBufferRelease(simParamsBuffer_);
        if (viewScaleBuffer_) wgpuBufferRelease(viewScaleBuffer_);
        if (particleBuffers_[0]) wgpuBufferRelease(particleBuffers_[0]);
        if (particleBuffers_[1]) wgpuBufferRelease(particleBuffers_[1]);
        if (spriteVertexBuffer_) wgpuBufferRelease(spriteVertexBuffer_);
        if (renderPipeline_) wgpuRenderPipelineRelease(renderPipeline_);
        if (computePipeline_) wgpuComputePipelineRelease(computePipeline_);
        if (renderShader_) wgpuShaderModuleRelease(renderShader_);
        if (computeShader_) wgpuShaderModuleRelease(computeShader_);
    }

    const char* name() const override { return "Compute Boids"; }

    const char* description() const override {
        return "GPU particle simulation:\n"
               "- Compute shader for flocking AI\n"
               "- Separation, alignment, cohesion rules\n"
               "- Instanced triangle rendering\n"
               "- Ping-pong buffer pattern";
    }

    void onUpdate(float deltaTime) override {
        (void)deltaTime;
        updateSimParams();
        runComputePass();
        step_ = 1 - step_;  // Ping-pong
    }

    void onRender(WGPURenderPassEncoder encoder) override {
        updateViewScale();
        wgpuRenderPassEncoderSetPipeline(encoder, renderPipeline_);
        wgpuRenderPassEncoderSetVertexBuffer(encoder, 0, particleBuffers_[step_], 0, kNumParticles * sizeof(Particle));
        wgpuRenderPassEncoderSetVertexBuffer(encoder, 1, spriteVertexBuffer_, 0, 3 * sizeof(float) * 2);
        wgpuRenderPassEncoderSetBindGroup(encoder, 0, renderBindGroup_, 0, nullptr);
        wgpuRenderPassEncoderDraw(encoder, 3, kNumParticles, 0, 0);
    }

    void onImGui() override {
        bool changed = false;
        changed |= ImGui::SliderFloat("Separation", &separationDistance_, 0.01f, 0.1f);
        changed |= ImGui::SliderFloat("Alignment", &alignmentDistance_, 0.01f, 0.2f);
        changed |= ImGui::SliderFloat("Cohesion", &cohesionDistance_, 0.01f, 0.2f);
        changed |= ImGui::SliderFloat("Separation Scale", &separationScale_, 0.0f, 0.1f);
        changed |= ImGui::SliderFloat("Alignment Scale", &alignmentScale_, 0.0f, 0.1f);
        changed |= ImGui::SliderFloat("Cohesion Scale", &cohesionScale_, 0.0f, 0.1f);

        if (changed) {
            updateSimParams();
        }

        ImGui::Separator();
        ImGui::Text("Particles: %d", kNumParticles);
        ImGui::Text("Workgroups: %d", (kNumParticles + 63) / 64);

        if (ImGui::Button("Reset Particles")) {
            initParticles();
        }
    }

private:
    mgfx::Context& ctx_;
    mgfx::Window* window_;

    WGPUShaderModule computeShader_ = nullptr;
    WGPUShaderModule renderShader_ = nullptr;
    WGPUComputePipeline computePipeline_ = nullptr;
    WGPURenderPipeline renderPipeline_ = nullptr;

    WGPUBuffer spriteVertexBuffer_ = nullptr;
    WGPUBuffer particleBuffers_[2] = {nullptr, nullptr};
    WGPUBuffer simParamsBuffer_ = nullptr;
    WGPUBuffer viewScaleBuffer_ = nullptr;

    WGPUBindGroupLayout computeBindGroupLayout_ = nullptr;
    WGPUBindGroupLayout renderBindGroupLayout_ = nullptr;
    WGPUBindGroup computeBindGroups_[2] = {nullptr, nullptr};
    WGPUBindGroup renderBindGroup_ = nullptr;

    int step_ = 0;

    static constexpr int kNumParticles = 1500;

    // Simulation parameters
    float separationDistance_ = 0.025f;
    float alignmentDistance_ = 0.025f;
    float cohesionDistance_ = 0.025f;
    float separationScale_ = 0.02f;
    float alignmentScale_ = 0.005f;
    float cohesionScale_ = 0.005f;

    struct Particle {
        float pos[2];
        float vel[2];
    };

    struct SimParams {
        float deltaT;
        float separationDistance;
        float alignmentDistance;
        float cohesionDistance;
        float separationScale;
        float alignmentScale;
        float cohesionScale;
        float padding;
    };

    void updateSimParams() {
        SimParams params = {};
        params.deltaT = 0.04f;
        params.separationDistance = separationDistance_;
        params.alignmentDistance = alignmentDistance_;
        params.cohesionDistance = cohesionDistance_;
        params.separationScale = separationScale_;
        params.alignmentScale = alignmentScale_;
        params.cohesionScale = cohesionScale_;
        wgpuQueueWriteBuffer(ctx_.queue(), simParamsBuffer_, 0, &params, sizeof(SimParams));
    }

    void runComputePass() {
        WGPUCommandEncoder encoder = wgpuDeviceCreateCommandEncoder(ctx_.device(), nullptr);
        WGPUComputePassEncoder pass = wgpuCommandEncoderBeginComputePass(encoder, nullptr);

        wgpuComputePassEncoderSetPipeline(pass, computePipeline_);
        wgpuComputePassEncoderSetBindGroup(pass, 0, computeBindGroups_[step_], 0, nullptr);
        wgpuComputePassEncoderDispatchWorkgroups(pass, static_cast<uint32_t>((kNumParticles + 63) / 64), 1, 1);

        wgpuComputePassEncoderEnd(pass);
        wgpuComputePassEncoderRelease(pass);

        WGPUCommandBuffer cmd = wgpuCommandEncoderFinish(encoder, nullptr);
        wgpuCommandEncoderRelease(encoder);

        wgpuQueueSubmit(ctx_.queue(), 1, &cmd);
        wgpuCommandBufferRelease(cmd);
    }

    void initParticles() {
        std::vector<Particle> particles(kNumParticles);
        std::random_device rd;
        std::mt19937 gen(rd());
        std::uniform_real_distribution<float> posDist(-1.0f, 1.0f);
        std::uniform_real_distribution<float> velDist(-0.1f, 0.1f);

        for (int i = 0; i < kNumParticles; i++) {
            particles[i].pos[0] = posDist(gen);
            particles[i].pos[1] = posDist(gen);
            particles[i].vel[0] = velDist(gen);
            particles[i].vel[1] = velDist(gen);
        }

        wgpuQueueWriteBuffer(ctx_.queue(), particleBuffers_[0], 0, particles.data(), kNumParticles * sizeof(Particle));
        wgpuQueueWriteBuffer(ctx_.queue(), particleBuffers_[1], 0, particles.data(), kNumParticles * sizeof(Particle));
    }

    void createComputePipeline() {
        WGPUDevice device = ctx_.device();

        const char* computeCode = R"(
struct Particle {
    pos: vec2f,
    vel: vec2f,
}

struct SimParams {
    deltaT: f32,
    separationDistance: f32,
    alignmentDistance: f32,
    cohesionDistance: f32,
    separationScale: f32,
    alignmentScale: f32,
    cohesionScale: f32,
}

@group(0) @binding(0) var<uniform> params: SimParams;
@group(0) @binding(1) var<storage, read> particlesA: array<Particle>;
@group(0) @binding(2) var<storage, read_write> particlesB: array<Particle>;

@compute @workgroup_size(64)
fn main(@builtin(global_invocation_id) id: vec3u) {
    let index = id.x;
    let numParticles = arrayLength(&particlesA);
    if (index >= numParticles) { return; }

    var vPos = particlesA[index].pos;
    var vVel = particlesA[index].vel;

    var cMass = vec2f(0.0);
    var cVel = vec2f(0.0);
    var colVel = vec2f(0.0);
    var cMassCount = 0u;
    var cVelCount = 0u;

    for (var i = 0u; i < numParticles; i++) {
        if (i == index) { continue; }

        let pos = particlesA[i].pos;
        let vel = particlesA[i].vel;
        let dist = distance(pos, vPos);

        if (dist < params.separationDistance) {
            colVel -= pos - vPos;
        }
        if (dist < params.alignmentDistance) {
            cVel += vel;
            cVelCount++;
        }
        if (dist < params.cohesionDistance) {
            cMass += pos;
            cMassCount++;
        }
    }

    if (cMassCount > 0u) {
        cMass = (cMass / f32(cMassCount)) - vPos;
    }
    if (cVelCount > 0u) {
        cVel /= f32(cVelCount);
    }

    vVel += colVel * params.separationScale +
            cMass * params.cohesionScale +
            cVel * params.alignmentScale;

    // Clamp velocity
    let speed = length(vVel);
    if (speed > 0.1) {
        vVel = normalize(vVel) * 0.1;
    }

    // Update position
    vPos += vVel * params.deltaT;

    // Wrap around
    if (vPos.x < -1.0) { vPos.x = 1.0; }
    if (vPos.x > 1.0) { vPos.x = -1.0; }
    if (vPos.y < -1.0) { vPos.y = 1.0; }
    if (vPos.y > 1.0) { vPos.y = -1.0; }

    particlesB[index].pos = vPos;
    particlesB[index].vel = vVel;
}
)";

        WGPUShaderSourceWGSL wgslSource = {};
        wgslSource.chain.sType = WGPUSType_ShaderSourceWGSL;
        wgslSource.code = toStringView(computeCode);

        WGPUShaderModuleDescriptor shaderDesc = {};
        shaderDesc.nextInChain = &wgslSource.chain;
        shaderDesc.label = toStringView("Boids Compute Shader");
        computeShader_ = wgpuDeviceCreateShaderModule(device, &shaderDesc);

        // Bind group layout for compute
        WGPUBindGroupLayoutEntry entries[3] = {};
        entries[0].binding = 0;
        entries[0].visibility = WGPUShaderStage_Compute;
        entries[0].buffer.type = WGPUBufferBindingType_Uniform;
        entries[0].buffer.minBindingSize = sizeof(SimParams);

        entries[1].binding = 1;
        entries[1].visibility = WGPUShaderStage_Compute;
        entries[1].buffer.type = WGPUBufferBindingType_ReadOnlyStorage;
        entries[1].buffer.minBindingSize = kNumParticles * sizeof(Particle);

        entries[2].binding = 2;
        entries[2].visibility = WGPUShaderStage_Compute;
        entries[2].buffer.type = WGPUBufferBindingType_Storage;
        entries[2].buffer.minBindingSize = kNumParticles * sizeof(Particle);

        WGPUBindGroupLayoutDescriptor bglDesc = {};
        bglDesc.entryCount = 3;
        bglDesc.entries = entries;
        computeBindGroupLayout_ = wgpuDeviceCreateBindGroupLayout(device, &bglDesc);

        // Pipeline layout
        WGPUPipelineLayoutDescriptor plDesc = {};
        plDesc.bindGroupLayoutCount = 1;
        plDesc.bindGroupLayouts = &computeBindGroupLayout_;
        WGPUPipelineLayout pipelineLayout = wgpuDeviceCreatePipelineLayout(device, &plDesc);

        WGPUComputePipelineDescriptor pipelineDesc = {};
        pipelineDesc.layout = pipelineLayout;
        pipelineDesc.compute.module = computeShader_;
        pipelineDesc.compute.entryPoint = toStringView("main");
        computePipeline_ = wgpuDeviceCreateComputePipeline(device, &pipelineDesc);

        wgpuPipelineLayoutRelease(pipelineLayout);
    }

    void createRenderPipeline() {
        WGPUDevice device = ctx_.device();

        const char* renderCode = R"(
struct VertexOutput {
    @builtin(position) position: vec4f,
    @location(0) color: vec4f,
}

// Scale that fits the [-1,1]^2 simulation domain inside the window
// while keeping a 1:1 aspect (x shrinks in landscape, y in portrait)
@group(0) @binding(0) var<uniform> viewScale: vec2f;

@vertex
fn vs_main(
    @location(0) particlePos: vec2f,
    @location(1) particleVel: vec2f,
    @location(2) spritePos: vec2f
) -> VertexOutput {
    // Rotate sprite to face velocity direction
    let angle = atan2(particleVel.y, particleVel.x);
    let c = cos(angle);
    let s = sin(angle);
    let rotatedPos = vec2f(
        spritePos.x * c - spritePos.y * s,
        spritePos.x * s + spritePos.y * c
    );

    var output: VertexOutput;
    output.position = vec4f((particlePos + rotatedPos * 0.03) * viewScale, 0.0, 1.0);

    // Color based on velocity
    let speed = length(particleVel) * 10.0;
    output.color = vec4f(
        0.3 + speed * 0.5,
        0.6 - speed * 0.2,
        0.9,
        1.0
    );
    return output;
}

@fragment
fn fs_main(@location(0) color: vec4f) -> @location(0) vec4f {
    return color;
}
)";

        WGPUShaderSourceWGSL wgslSource = {};
        wgslSource.chain.sType = WGPUSType_ShaderSourceWGSL;
        wgslSource.code = toStringView(renderCode);

        WGPUShaderModuleDescriptor shaderDesc = {};
        shaderDesc.nextInChain = &wgslSource.chain;
        shaderDesc.label = toStringView("Boids Render Shader");
        renderShader_ = wgpuDeviceCreateShaderModule(device, &shaderDesc);

        // Bind group layout for render (just the aspect-fit view scale)
        WGPUBindGroupLayoutEntry entry = {};
        entry.binding = 0;
        entry.visibility = WGPUShaderStage_Vertex;
        entry.buffer.type = WGPUBufferBindingType_Uniform;
        entry.buffer.minBindingSize = 2 * sizeof(float);

        WGPUBindGroupLayoutDescriptor bglDesc = {};
        bglDesc.entryCount = 1;
        bglDesc.entries = &entry;
        renderBindGroupLayout_ = wgpuDeviceCreateBindGroupLayout(device, &bglDesc);

        WGPUPipelineLayoutDescriptor plDesc = {};
        plDesc.bindGroupLayoutCount = 1;
        plDesc.bindGroupLayouts = &renderBindGroupLayout_;
        WGPUPipelineLayout pipelineLayout = wgpuDeviceCreatePipelineLayout(device, &plDesc);

        // Vertex buffers: particles (instanced) and sprite
        WGPUVertexAttribute particleAttrs[2] = {};
        particleAttrs[0].format = WGPUVertexFormat_Float32x2;
        particleAttrs[0].offset = 0;
        particleAttrs[0].shaderLocation = 0;  // pos
        particleAttrs[1].format = WGPUVertexFormat_Float32x2;
        particleAttrs[1].offset = sizeof(float) * 2;
        particleAttrs[1].shaderLocation = 1;  // vel

        WGPUVertexAttribute spriteAttr = {};
        spriteAttr.format = WGPUVertexFormat_Float32x2;
        spriteAttr.offset = 0;
        spriteAttr.shaderLocation = 2;

        WGPUVertexBufferLayout vertexLayouts[2] = {};
        vertexLayouts[0].arrayStride = sizeof(Particle);
        vertexLayouts[0].stepMode = WGPUVertexStepMode_Instance;
        vertexLayouts[0].attributeCount = 2;
        vertexLayouts[0].attributes = particleAttrs;

        vertexLayouts[1].arrayStride = sizeof(float) * 2;
        vertexLayouts[1].stepMode = WGPUVertexStepMode_Vertex;
        vertexLayouts[1].attributeCount = 1;
        vertexLayouts[1].attributes = &spriteAttr;

        WGPUColorTargetState colorTarget = {};
        colorTarget.format = window_->surfaceFormat();
        colorTarget.writeMask = WGPUColorWriteMask_All;

        WGPUFragmentState fragmentState = {};
        fragmentState.module = renderShader_;
        fragmentState.entryPoint = toStringView("fs_main");
        fragmentState.targetCount = 1;
        fragmentState.targets = &colorTarget;

        WGPURenderPipelineDescriptor pipelineDesc = {};
        pipelineDesc.label = toStringView("Boids Render Pipeline");
        pipelineDesc.layout = pipelineLayout;
        pipelineDesc.vertex.module = renderShader_;
        pipelineDesc.vertex.entryPoint = toStringView("vs_main");
        pipelineDesc.vertex.bufferCount = 2;
        pipelineDesc.vertex.buffers = vertexLayouts;
        pipelineDesc.primitive.topology = WGPUPrimitiveTopology_TriangleList;
        pipelineDesc.primitive.cullMode = WGPUCullMode_None;
        pipelineDesc.multisample.count = 1;
        pipelineDesc.multisample.mask = ~0u;
        pipelineDesc.fragment = &fragmentState;

        renderPipeline_ = wgpuDeviceCreateRenderPipeline(device, &pipelineDesc);
        wgpuPipelineLayoutRelease(pipelineLayout);
    }

    void createBuffers() {
        WGPUDevice device = ctx_.device();

        // Sprite triangle (pointing right)
        static const float spriteVertices[] = {
            -0.5f, -0.5f,
            1.0f, 0.0f,
            -0.5f, 0.5f,
        };

        WGPUBufferDescriptor spriteDesc = {};
        spriteDesc.size = sizeof(spriteVertices);
        spriteDesc.usage = WGPUBufferUsage_Vertex | WGPUBufferUsage_CopyDst;
        spriteVertexBuffer_ = wgpuDeviceCreateBuffer(device, &spriteDesc);
        wgpuQueueWriteBuffer(ctx_.queue(), spriteVertexBuffer_, 0, spriteVertices, sizeof(spriteVertices));

        // Particle buffers (ping-pong)
        WGPUBufferDescriptor particleDesc = {};
        particleDesc.size = kNumParticles * sizeof(Particle);
        particleDesc.usage = WGPUBufferUsage_Vertex | WGPUBufferUsage_Storage | WGPUBufferUsage_CopyDst;
        particleBuffers_[0] = wgpuDeviceCreateBuffer(device, &particleDesc);
        particleBuffers_[1] = wgpuDeviceCreateBuffer(device, &particleDesc);

        initParticles();

        // Simulation parameters buffer
        WGPUBufferDescriptor simParamsDesc = {};
        simParamsDesc.size = sizeof(SimParams);
        simParamsDesc.usage = WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst;
        simParamsBuffer_ = wgpuDeviceCreateBuffer(device, &simParamsDesc);
        updateSimParams();

        // View scale buffer for render (updated every frame to track resizes)
        WGPUBufferDescriptor viewScaleDesc = {};
        viewScaleDesc.size = 2 * sizeof(float);
        viewScaleDesc.usage = WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst;
        viewScaleBuffer_ = wgpuDeviceCreateBuffer(device, &viewScaleDesc);
        updateViewScale();

        // Compute bind groups (ping-pong)
        WGPUBindGroupEntry computeEntries[3] = {};
        computeEntries[0].binding = 0;
        computeEntries[0].buffer = simParamsBuffer_;
        computeEntries[0].size = sizeof(SimParams);

        computeEntries[1].binding = 1;
        computeEntries[1].buffer = particleBuffers_[0];
        computeEntries[1].size = kNumParticles * sizeof(Particle);

        computeEntries[2].binding = 2;
        computeEntries[2].buffer = particleBuffers_[1];
        computeEntries[2].size = kNumParticles * sizeof(Particle);

        WGPUBindGroupDescriptor bgDesc = {};
        bgDesc.layout = computeBindGroupLayout_;
        bgDesc.entryCount = 3;
        bgDesc.entries = computeEntries;
        computeBindGroups_[0] = wgpuDeviceCreateBindGroup(device, &bgDesc);

        // Swap buffers for second bind group
        computeEntries[1].buffer = particleBuffers_[1];
        computeEntries[2].buffer = particleBuffers_[0];
        computeBindGroups_[1] = wgpuDeviceCreateBindGroup(device, &bgDesc);

        // Render bind group
        WGPUBindGroupEntry renderEntry = {};
        renderEntry.binding = 0;
        renderEntry.buffer = viewScaleBuffer_;
        renderEntry.size = 2 * sizeof(float);

        WGPUBindGroupDescriptor renderBgDesc = {};
        renderBgDesc.layout = renderBindGroupLayout_;
        renderBgDesc.entryCount = 1;
        renderBgDesc.entries = &renderEntry;
        renderBindGroup_ = wgpuDeviceCreateBindGroup(device, &renderBgDesc);
    }

    void updateViewScale() {
        const float w = static_cast<float>(window_->pixelWidth());
        const float h = static_cast<float>(window_->pixelHeight());
        float scale[2] = {1.0f, 1.0f};
        if (w > 0.0f && h > 0.0f) {
            const float aspect = w / h;
            if (aspect > 1.0f) scale[0] = 1.0f / aspect;
            else scale[1] = aspect;
        }
        wgpuQueueWriteBuffer(ctx_.queue(), viewScaleBuffer_, 0, scale, sizeof(scale));
    }
};
