#pragma once

#include "../example.h"
#include "../orbit_controls.h"
#include <imgui.h>
#include <cmath>
#include <cstring>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

// Demonstrates uniform buffer offset alignment with two rotating cubes and MSAA
class TwoCubesExample : public Example {
public:
    explicit TwoCubesExample(mgfx::Context& ctx) : ctx_(ctx), window_(ctx.windows()[0]) {
        orbitControls_.setDistance(10.0f);
        createOffscreenResources();
        createCubePipeline();
        createBlitPipeline();
        createBuffers();
    }

    ~TwoCubesExample() override {
        releaseBlitResources();
        releaseOffscreenResources();
        if (bindGroup2_) wgpuBindGroupRelease(bindGroup2_);
        if (bindGroup1_) wgpuBindGroupRelease(bindGroup1_);
        if (bindGroupLayout_) wgpuBindGroupLayoutRelease(bindGroupLayout_);
        if (uniformBuffer_) wgpuBufferRelease(uniformBuffer_);
        if (vertexBuffer_) wgpuBufferRelease(vertexBuffer_);
        if (pipeline_) wgpuRenderPipelineRelease(pipeline_);
        if (shaderModule_) wgpuShaderModuleRelease(shaderModule_);
    }

    const char* name() const override { return "Two Cubes"; }

    const char* description() const override {
        return "Uniform buffer alignment demonstration:\n"
               "- Two cubes sharing one vertex buffer\n"
               "- Single uniform buffer with 256-byte alignment\n"
               "- Separate bind groups for each cube's transform\n"
               "- Independent rotation animations\n"
               "- MSAA (Multi-Sample Anti-Aliasing)";
    }

    void onUpdate(float deltaTime) override {
        // Check if MSAA setting or window size changed
        uint32_t w = static_cast<uint32_t>(window_->pixelWidth());
        uint32_t h = static_cast<uint32_t>(window_->pixelHeight());
        if (pendingSampleCount_ != sampleCount_ || w != textureWidth_ || h != textureHeight_) {
            sampleCount_ = pendingSampleCount_;
            recreateForMSAA();
        }

        time_ += deltaTime * rotationSpeed_;
        updateUniforms();
        renderOffscreen();
    }

    void onRender(WGPURenderPassEncoder encoder) override {
        // Blit offscreen texture to screen
        wgpuRenderPassEncoderSetPipeline(encoder, blitPipeline_);
        wgpuRenderPassEncoderSetBindGroup(encoder, 0, blitBindGroup_, 0, nullptr);
        wgpuRenderPassEncoderDraw(encoder, 6, 1, 0, 0);
    }

    void onImGui() override {
#ifdef MGFX_HAS_IMGUI
        const char* msaaOptions[] = { "1x (Off)", "4x" };
        int msaaIndex = (pendingSampleCount_ == 4) ? 1 : 0;
        if (ImGui::Combo("MSAA", &msaaIndex, msaaOptions, 2)) {
            pendingSampleCount_ = (msaaIndex == 1) ? 4 : 1;
        }

        ImGui::SliderFloat("Rotation Speed", &rotationSpeed_, 0.0f, 3.0f);
        ImGui::SliderFloat("Cube Separation", &separation_, 1.0f, 5.0f);

        ImGui::Separator();
        ImGui::Text("Uniform Buffer Details:");
        ImGui::BulletText("Matrix size: 64 bytes (4x4 floats)");
        ImGui::BulletText("Alignment: 256 bytes");
        ImGui::BulletText("Total buffer: 320 bytes");
        ImGui::BulletText("Cube 1 offset: 0");
        ImGui::BulletText("Cube 2 offset: 256");
#endif
    }

    bool onEvent(const mgfx::Event& event) override {
        return orbitControls_.onEvent(event);
    }

private:
    OrbitControls orbitControls_;
    mgfx::Context& ctx_;
    mgfx::Window* window_;
    WGPUShaderModule shaderModule_ = nullptr;
    WGPURenderPipeline pipeline_ = nullptr;
    WGPUBuffer vertexBuffer_ = nullptr;
    WGPUBuffer uniformBuffer_ = nullptr;
    WGPUBindGroupLayout bindGroupLayout_ = nullptr;
    WGPUBindGroup bindGroup1_ = nullptr;
    WGPUBindGroup bindGroup2_ = nullptr;

    // Offscreen resources
    WGPUTexture msaaTexture_ = nullptr;
    WGPUTextureView msaaTextureView_ = nullptr;
    WGPUTexture colorTexture_ = nullptr;
    WGPUTextureView colorTextureView_ = nullptr;
    WGPUTexture depthTexture_ = nullptr;
    WGPUTextureView depthTextureView_ = nullptr;
    WGPUSampler sampler_ = nullptr;

    // Blit resources
    WGPUShaderModule blitShader_ = nullptr;
    WGPURenderPipeline blitPipeline_ = nullptr;
    WGPUBindGroupLayout blitBindGroupLayout_ = nullptr;
    WGPUBindGroup blitBindGroup_ = nullptr;

    float time_ = 0.0f;
    float rotationSpeed_ = 1.0f;
    float separation_ = 2.5f;

    uint32_t sampleCount_ = 4;
    uint32_t pendingSampleCount_ = 4;
    uint32_t textureWidth_ = 0;
    uint32_t textureHeight_ = 0;
    static constexpr uint32_t kMatrixSize = 64;
    static constexpr uint32_t kUniformOffset = 256;

    struct CubeVertex {
        float position[3];
        float color[3];
    };

    void releaseOffscreenResources() {
        if (depthTextureView_) { wgpuTextureViewRelease(depthTextureView_); depthTextureView_ = nullptr; }
        if (depthTexture_) { wgpuTextureRelease(depthTexture_); depthTexture_ = nullptr; }
        if (colorTextureView_) { wgpuTextureViewRelease(colorTextureView_); colorTextureView_ = nullptr; }
        if (colorTexture_) { wgpuTextureRelease(colorTexture_); colorTexture_ = nullptr; }
        if (msaaTextureView_) { wgpuTextureViewRelease(msaaTextureView_); msaaTextureView_ = nullptr; }
        if (msaaTexture_) { wgpuTextureRelease(msaaTexture_); msaaTexture_ = nullptr; }
        if (sampler_) { wgpuSamplerRelease(sampler_); sampler_ = nullptr; }
    }

    void releaseBlitResources() {
        if (blitBindGroup_) { wgpuBindGroupRelease(blitBindGroup_); blitBindGroup_ = nullptr; }
        if (blitBindGroupLayout_) { wgpuBindGroupLayoutRelease(blitBindGroupLayout_); blitBindGroupLayout_ = nullptr; }
        if (blitPipeline_) { wgpuRenderPipelineRelease(blitPipeline_); blitPipeline_ = nullptr; }
        if (blitShader_) { wgpuShaderModuleRelease(blitShader_); blitShader_ = nullptr; }
    }

    void recreateForMSAA() {
        releaseBlitResources();
        releaseOffscreenResources();
        if (pipeline_) { wgpuRenderPipelineRelease(pipeline_); pipeline_ = nullptr; }

        createOffscreenResources();
        createCubePipeline();
        createBlitPipeline();
    }

    void updateUniforms() {
        float aspect = static_cast<float>(textureWidth_) / static_cast<float>(textureHeight_);
        if (aspect == 0.0f) aspect = 1.0f;
        glm::mat4 proj = glm::perspective(glm::radians(45.0f), aspect, 0.1f, 100.0f);
        glm::mat4 view = orbitControls_.getViewMatrix();

        // Cube 1
        {
            glm::mat4 model = glm::rotate(glm::mat4(1.0f), time_ * 0.7f, glm::vec3(1.0f, 0.0f, 0.0f));
            model = glm::rotate(model, time_, glm::vec3(0.0f, 1.0f, 0.0f));
            model = glm::translate(glm::mat4(1.0f), glm::vec3(-separation_, 0.0f, 0.0f)) * model;

            glm::mat4 mvp = proj * view * model;
            wgpuQueueWriteBuffer(ctx_.queue(), uniformBuffer_, 0, glm::value_ptr(mvp), kMatrixSize);
        }

        // Cube 2
        {
            glm::mat4 model = glm::rotate(glm::mat4(1.0f), time_ * 0.5f, glm::vec3(1.0f, 0.0f, 0.0f));
            model = glm::rotate(model, -time_ * 1.3f, glm::vec3(0.0f, 1.0f, 0.0f));
            model = glm::translate(glm::mat4(1.0f), glm::vec3(separation_, 0.0f, 0.0f)) * model;

            glm::mat4 mvp = proj * view * model;
            wgpuQueueWriteBuffer(ctx_.queue(), uniformBuffer_, kUniformOffset, glm::value_ptr(mvp), kMatrixSize);
        }
    }

    void renderOffscreen() {
        WGPURenderPassColorAttachment colorAttachment = {};
        colorAttachment.depthSlice = WGPU_DEPTH_SLICE_UNDEFINED;
        colorAttachment.loadOp = WGPULoadOp_Clear;
        colorAttachment.clearValue = {0.1f, 0.1f, 0.15f, 1.0f};

        if (sampleCount_ > 1) {
            colorAttachment.view = msaaTextureView_;
            colorAttachment.resolveTarget = colorTextureView_;
            colorAttachment.storeOp = WGPUStoreOp_Discard;
        } else {
            colorAttachment.view = colorTextureView_;
            colorAttachment.storeOp = WGPUStoreOp_Store;
        }

        WGPURenderPassDepthStencilAttachment depthAttachment = {};
        depthAttachment.view = depthTextureView_;
        depthAttachment.depthLoadOp = WGPULoadOp_Clear;
        depthAttachment.depthStoreOp = WGPUStoreOp_Discard;
        depthAttachment.depthClearValue = 1.0f;

        WGPURenderPassDescriptor renderPassDesc = {};
        renderPassDesc.colorAttachmentCount = 1;
        renderPassDesc.colorAttachments = &colorAttachment;
        renderPassDesc.depthStencilAttachment = &depthAttachment;

        WGPUCommandEncoder encoder = wgpuDeviceCreateCommandEncoder(ctx_.device(), nullptr);
        WGPURenderPassEncoder pass = wgpuCommandEncoderBeginRenderPass(encoder, &renderPassDesc);

        wgpuRenderPassEncoderSetPipeline(pass, pipeline_);
        wgpuRenderPassEncoderSetVertexBuffer(pass, 0, vertexBuffer_, 0, sizeof(CubeVertex) * 36);

        // Draw first cube
        wgpuRenderPassEncoderSetBindGroup(pass, 0, bindGroup1_, 0, nullptr);
        wgpuRenderPassEncoderDraw(pass, 36, 1, 0, 0);

        // Draw second cube
        wgpuRenderPassEncoderSetBindGroup(pass, 0, bindGroup2_, 0, nullptr);
        wgpuRenderPassEncoderDraw(pass, 36, 1, 0, 0);

        wgpuRenderPassEncoderEnd(pass);
        wgpuRenderPassEncoderRelease(pass);

        WGPUCommandBuffer cmd = wgpuCommandEncoderFinish(encoder, nullptr);
        wgpuCommandEncoderRelease(encoder);

        wgpuQueueSubmit(ctx_.queue(), 1, &cmd);
        wgpuCommandBufferRelease(cmd);
    }

    void createOffscreenResources() {
        WGPUDevice device = ctx_.device();

        textureWidth_ = static_cast<uint32_t>(window_->pixelWidth());
        textureHeight_ = static_cast<uint32_t>(window_->pixelHeight());
        if (textureWidth_ == 0) textureWidth_ = 1;
        if (textureHeight_ == 0) textureHeight_ = 1;

        // MSAA texture (only if sampleCount > 1)
        if (sampleCount_ > 1) {
            WGPUTextureDescriptor msaaDesc = {};
            msaaDesc.size = {textureWidth_, textureHeight_, 1};
            msaaDesc.mipLevelCount = 1;
            msaaDesc.sampleCount = sampleCount_;
            msaaDesc.dimension = WGPUTextureDimension_2D;
            msaaDesc.format = WGPUTextureFormat_BGRA8Unorm;
            msaaDesc.usage = WGPUTextureUsage_RenderAttachment;
            msaaTexture_ = wgpuDeviceCreateTexture(device, &msaaDesc);

            WGPUTextureViewDescriptor msaaViewDesc = {};
            msaaViewDesc.format = WGPUTextureFormat_BGRA8Unorm;
            msaaViewDesc.dimension = WGPUTextureViewDimension_2D;
            msaaViewDesc.mipLevelCount = 1;
            msaaViewDesc.arrayLayerCount = 1;
            msaaTextureView_ = wgpuTextureCreateView(msaaTexture_, &msaaViewDesc);
        }

        // Resolve/color texture
        WGPUTextureDescriptor texDesc = {};
        texDesc.size = {textureWidth_, textureHeight_, 1};
        texDesc.mipLevelCount = 1;
        texDesc.sampleCount = 1;
        texDesc.dimension = WGPUTextureDimension_2D;
        texDesc.format = WGPUTextureFormat_BGRA8Unorm;
        texDesc.usage = WGPUTextureUsage_RenderAttachment | WGPUTextureUsage_TextureBinding;
        colorTexture_ = wgpuDeviceCreateTexture(device, &texDesc);

        WGPUTextureViewDescriptor viewDesc = {};
        viewDesc.format = WGPUTextureFormat_BGRA8Unorm;
        viewDesc.dimension = WGPUTextureViewDimension_2D;
        viewDesc.mipLevelCount = 1;
        viewDesc.arrayLayerCount = 1;
        colorTextureView_ = wgpuTextureCreateView(colorTexture_, &viewDesc);

        // Depth texture (with MSAA if enabled)
        WGPUTextureDescriptor depthDesc = {};
        depthDesc.size = {textureWidth_, textureHeight_, 1};
        depthDesc.mipLevelCount = 1;
        depthDesc.sampleCount = sampleCount_;
        depthDesc.dimension = WGPUTextureDimension_2D;
        depthDesc.format = WGPUTextureFormat_Depth24Plus;
        depthDesc.usage = WGPUTextureUsage_RenderAttachment;
        depthTexture_ = wgpuDeviceCreateTexture(device, &depthDesc);

        WGPUTextureViewDescriptor depthViewDesc = {};
        depthViewDesc.format = WGPUTextureFormat_Depth24Plus;
        depthViewDesc.dimension = WGPUTextureViewDimension_2D;
        depthViewDesc.mipLevelCount = 1;
        depthViewDesc.arrayLayerCount = 1;
        depthTextureView_ = wgpuTextureCreateView(depthTexture_, &depthViewDesc);

        // Sampler
        WGPUSamplerDescriptor samplerDesc = {};
        samplerDesc.addressModeU = WGPUAddressMode_ClampToEdge;
        samplerDesc.addressModeV = WGPUAddressMode_ClampToEdge;
        samplerDesc.magFilter = WGPUFilterMode_Linear;
        samplerDesc.minFilter = WGPUFilterMode_Linear;
        samplerDesc.maxAnisotropy = 1;
        sampler_ = wgpuDeviceCreateSampler(device, &samplerDesc);
    }

    void createCubePipeline() {
        WGPUDevice device = ctx_.device();

        const char* shaderSource = R"(
struct Uniforms {
    mvp: mat4x4f,
}

@group(0) @binding(0) var<uniform> uniforms: Uniforms;

struct VertexInput {
    @location(0) position: vec3f,
    @location(1) color: vec3f,
}

struct VertexOutput {
    @builtin(position) position: vec4f,
    @location(0) color: vec3f,
}

@vertex
fn vs_main(in: VertexInput) -> VertexOutput {
    var output: VertexOutput;
    output.position = uniforms.mvp * vec4f(in.position, 1.0);
    output.color = in.color;
    return output;
}

@fragment
fn fs_main(@location(0) color: vec3f) -> @location(0) vec4f {
    return vec4f(color, 1.0);
}
)";

        WGPUShaderSourceWGSL wgslSource = {};
        wgslSource.chain.sType = WGPUSType_ShaderSourceWGSL;
        wgslSource.code = toStringView(shaderSource);

        WGPUShaderModuleDescriptor shaderDesc = {};
        shaderDesc.nextInChain = &wgslSource.chain;
        shaderDesc.label = toStringView("Two Cubes Shader");

        if (!shaderModule_) {
            shaderModule_ = wgpuDeviceCreateShaderModule(device, &shaderDesc);
        }

        if (!bindGroupLayout_) {
            WGPUBindGroupLayoutEntry bglEntry = {};
            bglEntry.binding = 0;
            bglEntry.visibility = WGPUShaderStage_Vertex;
            bglEntry.buffer.type = WGPUBufferBindingType_Uniform;
            bglEntry.buffer.minBindingSize = kMatrixSize;

            WGPUBindGroupLayoutDescriptor bglDesc = {};
            bglDesc.entryCount = 1;
            bglDesc.entries = &bglEntry;
            bindGroupLayout_ = wgpuDeviceCreateBindGroupLayout(device, &bglDesc);
        }

        WGPUPipelineLayoutDescriptor plDesc = {};
        plDesc.bindGroupLayoutCount = 1;
        plDesc.bindGroupLayouts = &bindGroupLayout_;
        WGPUPipelineLayout pipelineLayout = wgpuDeviceCreatePipelineLayout(device, &plDesc);

        WGPUVertexAttribute attrs[2] = {};
        attrs[0].format = WGPUVertexFormat_Float32x3;
        attrs[0].offset = offsetof(CubeVertex, position);
        attrs[0].shaderLocation = 0;
        attrs[1].format = WGPUVertexFormat_Float32x3;
        attrs[1].offset = offsetof(CubeVertex, color);
        attrs[1].shaderLocation = 1;

        WGPUVertexBufferLayout vertexLayout = {};
        vertexLayout.arrayStride = sizeof(CubeVertex);
        vertexLayout.stepMode = WGPUVertexStepMode_Vertex;
        vertexLayout.attributeCount = 2;
        vertexLayout.attributes = attrs;

        WGPUColorTargetState colorTarget = {};
        colorTarget.format = WGPUTextureFormat_BGRA8Unorm;
        colorTarget.writeMask = WGPUColorWriteMask_All;

        WGPUFragmentState fragmentState = {};
        fragmentState.module = shaderModule_;
        fragmentState.entryPoint = toStringView("fs_main");
        fragmentState.targetCount = 1;
        fragmentState.targets = &colorTarget;

        WGPUDepthStencilState depthStencil = {};
        depthStencil.format = WGPUTextureFormat_Depth24Plus;
        depthStencil.depthWriteEnabled = WGPUOptionalBool_True;
        depthStencil.depthCompare = WGPUCompareFunction_Less;

        WGPURenderPipelineDescriptor pipelineDesc = {};
        pipelineDesc.label = toStringView("Two Cubes Pipeline");
        pipelineDesc.layout = pipelineLayout;
        pipelineDesc.vertex.module = shaderModule_;
        pipelineDesc.vertex.entryPoint = toStringView("vs_main");
        pipelineDesc.vertex.bufferCount = 1;
        pipelineDesc.vertex.buffers = &vertexLayout;
        pipelineDesc.primitive.topology = WGPUPrimitiveTopology_TriangleList;
        pipelineDesc.primitive.frontFace = WGPUFrontFace_CCW;
        pipelineDesc.primitive.cullMode = WGPUCullMode_Back;
        pipelineDesc.multisample.count = sampleCount_;
        pipelineDesc.multisample.mask = ~0u;
        pipelineDesc.fragment = &fragmentState;
        pipelineDesc.depthStencil = &depthStencil;

        pipeline_ = wgpuDeviceCreateRenderPipeline(device, &pipelineDesc);
        wgpuPipelineLayoutRelease(pipelineLayout);
    }

    void createBlitPipeline() {
        WGPUDevice device = ctx_.device();

        const char* blitShaderSource = R"(
@group(0) @binding(0) var blitTexture: texture_2d<f32>;
@group(0) @binding(1) var blitSampler: sampler;

struct VertexOutput {
    @builtin(position) position: vec4f,
    @location(0) uv: vec2f,
}

@vertex
fn vs_main(@builtin(vertex_index) vertexIndex: u32) -> VertexOutput {
    var positions = array<vec2f, 6>(
        vec2f(-1.0, -1.0), vec2f(1.0, -1.0), vec2f(1.0, 1.0),
        vec2f(-1.0, -1.0), vec2f(1.0, 1.0), vec2f(-1.0, 1.0)
    );
    var uvs = array<vec2f, 6>(
        vec2f(0.0, 1.0), vec2f(1.0, 1.0), vec2f(1.0, 0.0),
        vec2f(0.0, 1.0), vec2f(1.0, 0.0), vec2f(0.0, 0.0)
    );

    var output: VertexOutput;
    output.position = vec4f(positions[vertexIndex], 0.0, 1.0);
    output.uv = uvs[vertexIndex];
    return output;
}

@fragment
fn fs_main(@location(0) uv: vec2f) -> @location(0) vec4f {
    return textureSample(blitTexture, blitSampler, uv);
}
)";

        WGPUShaderSourceWGSL wgslSource = {};
        wgslSource.chain.sType = WGPUSType_ShaderSourceWGSL;
        wgslSource.code = toStringView(blitShaderSource);

        WGPUShaderModuleDescriptor shaderDesc = {};
        shaderDesc.nextInChain = &wgslSource.chain;
        shaderDesc.label = toStringView("Blit Shader");
        blitShader_ = wgpuDeviceCreateShaderModule(device, &shaderDesc);

        WGPUBindGroupLayoutEntry entries[2] = {};
        entries[0].binding = 0;
        entries[0].visibility = WGPUShaderStage_Fragment;
        entries[0].texture.sampleType = WGPUTextureSampleType_Float;
        entries[0].texture.viewDimension = WGPUTextureViewDimension_2D;

        entries[1].binding = 1;
        entries[1].visibility = WGPUShaderStage_Fragment;
        entries[1].sampler.type = WGPUSamplerBindingType_Filtering;

        WGPUBindGroupLayoutDescriptor bglDesc = {};
        bglDesc.entryCount = 2;
        bglDesc.entries = entries;
        blitBindGroupLayout_ = wgpuDeviceCreateBindGroupLayout(device, &bglDesc);

        WGPUPipelineLayoutDescriptor plDesc = {};
        plDesc.bindGroupLayoutCount = 1;
        plDesc.bindGroupLayouts = &blitBindGroupLayout_;
        WGPUPipelineLayout pipelineLayout = wgpuDeviceCreatePipelineLayout(device, &plDesc);

        WGPUColorTargetState colorTarget = {};
        colorTarget.format = window_->surfaceFormat();
        colorTarget.writeMask = WGPUColorWriteMask_All;

        WGPUFragmentState fragmentState = {};
        fragmentState.module = blitShader_;
        fragmentState.entryPoint = toStringView("fs_main");
        fragmentState.targetCount = 1;
        fragmentState.targets = &colorTarget;

        WGPURenderPipelineDescriptor pipelineDesc = {};
        pipelineDesc.label = toStringView("Blit Pipeline");
        pipelineDesc.layout = pipelineLayout;
        pipelineDesc.vertex.module = blitShader_;
        pipelineDesc.vertex.entryPoint = toStringView("vs_main");
        pipelineDesc.primitive.topology = WGPUPrimitiveTopology_TriangleList;
        pipelineDesc.multisample.count = 1;
        pipelineDesc.multisample.mask = ~0u;
        pipelineDesc.fragment = &fragmentState;

        blitPipeline_ = wgpuDeviceCreateRenderPipeline(device, &pipelineDesc);
        wgpuPipelineLayoutRelease(pipelineLayout);

        WGPUBindGroupEntry bgEntries[2] = {};
        bgEntries[0].binding = 0;
        bgEntries[0].textureView = colorTextureView_;

        bgEntries[1].binding = 1;
        bgEntries[1].sampler = sampler_;

        WGPUBindGroupDescriptor bgDesc = {};
        bgDesc.layout = blitBindGroupLayout_;
        bgDesc.entryCount = 2;
        bgDesc.entries = bgEntries;
        blitBindGroup_ = wgpuDeviceCreateBindGroup(device, &bgDesc);
    }

    void createBuffers() {
        WGPUDevice device = ctx_.device();

        static const CubeVertex vertices[] = {
            // Front face - red
            {{-1, -1,  1}, {0.9f, 0.2f, 0.2f}},
            {{ 1, -1,  1}, {0.9f, 0.2f, 0.2f}},
            {{ 1,  1,  1}, {0.9f, 0.2f, 0.2f}},
            {{-1, -1,  1}, {0.9f, 0.2f, 0.2f}},
            {{ 1,  1,  1}, {0.9f, 0.2f, 0.2f}},
            {{-1,  1,  1}, {0.9f, 0.2f, 0.2f}},

            // Back face - green
            {{ 1, -1, -1}, {0.2f, 0.9f, 0.2f}},
            {{-1, -1, -1}, {0.2f, 0.9f, 0.2f}},
            {{-1,  1, -1}, {0.2f, 0.9f, 0.2f}},
            {{ 1, -1, -1}, {0.2f, 0.9f, 0.2f}},
            {{-1,  1, -1}, {0.2f, 0.9f, 0.2f}},
            {{ 1,  1, -1}, {0.2f, 0.9f, 0.2f}},

            // Top face - blue
            {{-1,  1,  1}, {0.2f, 0.2f, 0.9f}},
            {{ 1,  1,  1}, {0.2f, 0.2f, 0.9f}},
            {{ 1,  1, -1}, {0.2f, 0.2f, 0.9f}},
            {{-1,  1,  1}, {0.2f, 0.2f, 0.9f}},
            {{ 1,  1, -1}, {0.2f, 0.2f, 0.9f}},
            {{-1,  1, -1}, {0.2f, 0.2f, 0.9f}},

            // Bottom face - yellow
            {{-1, -1, -1}, {0.9f, 0.9f, 0.2f}},
            {{ 1, -1, -1}, {0.9f, 0.9f, 0.2f}},
            {{ 1, -1,  1}, {0.9f, 0.9f, 0.2f}},
            {{-1, -1, -1}, {0.9f, 0.9f, 0.2f}},
            {{ 1, -1,  1}, {0.9f, 0.9f, 0.2f}},
            {{-1, -1,  1}, {0.9f, 0.9f, 0.2f}},

            // Right face - magenta
            {{ 1, -1,  1}, {0.9f, 0.2f, 0.9f}},
            {{ 1, -1, -1}, {0.9f, 0.2f, 0.9f}},
            {{ 1,  1, -1}, {0.9f, 0.2f, 0.9f}},
            {{ 1, -1,  1}, {0.9f, 0.2f, 0.9f}},
            {{ 1,  1, -1}, {0.9f, 0.2f, 0.9f}},
            {{ 1,  1,  1}, {0.9f, 0.2f, 0.9f}},

            // Left face - cyan
            {{-1, -1, -1}, {0.2f, 0.9f, 0.9f}},
            {{-1, -1,  1}, {0.2f, 0.9f, 0.9f}},
            {{-1,  1,  1}, {0.2f, 0.9f, 0.9f}},
            {{-1, -1, -1}, {0.2f, 0.9f, 0.9f}},
            {{-1,  1,  1}, {0.2f, 0.9f, 0.9f}},
            {{-1,  1, -1}, {0.2f, 0.9f, 0.9f}},
        };

        WGPUBufferDescriptor vbDesc = {};
        vbDesc.size = sizeof(vertices);
        vbDesc.usage = WGPUBufferUsage_Vertex | WGPUBufferUsage_CopyDst;
        vertexBuffer_ = wgpuDeviceCreateBuffer(device, &vbDesc);
        wgpuQueueWriteBuffer(ctx_.queue(), vertexBuffer_, 0, vertices, sizeof(vertices));

        WGPUBufferDescriptor ubDesc = {};
        ubDesc.size = kUniformOffset + kMatrixSize;
        ubDesc.usage = WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst;
        uniformBuffer_ = wgpuDeviceCreateBuffer(device, &ubDesc);

        WGPUBindGroupEntry bgEntry1 = {};
        bgEntry1.binding = 0;
        bgEntry1.buffer = uniformBuffer_;
        bgEntry1.offset = 0;
        bgEntry1.size = kMatrixSize;

        WGPUBindGroupDescriptor bgDesc1 = {};
        bgDesc1.layout = bindGroupLayout_;
        bgDesc1.entryCount = 1;
        bgDesc1.entries = &bgEntry1;
        bindGroup1_ = wgpuDeviceCreateBindGroup(device, &bgDesc1);

        WGPUBindGroupEntry bgEntry2 = {};
        bgEntry2.binding = 0;
        bgEntry2.buffer = uniformBuffer_;
        bgEntry2.offset = kUniformOffset;
        bgEntry2.size = kMatrixSize;

        WGPUBindGroupDescriptor bgDesc2 = {};
        bgDesc2.layout = bindGroupLayout_;
        bgDesc2.entryCount = 1;
        bgDesc2.entries = &bgEntry2;
        bindGroup2_ = wgpuDeviceCreateBindGroup(device, &bgDesc2);

        updateUniforms();
    }
};
