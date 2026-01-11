#pragma once

#include "../example.h"
#include "../orbit_controls.h"
#include <imgui.h>
#include <cmath>
#include <cstring>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

// Demonstrates render-to-texture with recursive cube rendering
// With MSAA support
class FractalCubeExample : public Example {
public:
    explicit FractalCubeExample(mgfx::Context& ctx) : ctx_(ctx), window_(ctx.windows()[0]) {
        createRenderTexture();
        createOffscreenResources();
        createPipeline();
        createBlitPipeline();
        createBuffers();
    }

    ~FractalCubeExample() override {
        releaseBlitResources();
        releaseOffscreenResources();
        if (bindGroup_) wgpuBindGroupRelease(bindGroup_);
        if (bindGroupLayout_) wgpuBindGroupLayoutRelease(bindGroupLayout_);
        if (uniformBuffer_) wgpuBufferRelease(uniformBuffer_);
        if (vertexBuffer_) wgpuBufferRelease(vertexBuffer_);
        if (sampler_) wgpuSamplerRelease(sampler_);
        if (renderTextureView_[0]) wgpuTextureViewRelease(renderTextureView_[0]);
        if (renderTextureView_[1]) wgpuTextureViewRelease(renderTextureView_[1]);
        if (renderTexture_[0]) wgpuTextureRelease(renderTexture_[0]);
        if (renderTexture_[1]) wgpuTextureRelease(renderTexture_[1]);
        if (msaaRttTextureView_) wgpuTextureViewRelease(msaaRttTextureView_);
        if (msaaRttTexture_) wgpuTextureRelease(msaaRttTexture_);
        if (msaaDepthTextureView_) wgpuTextureViewRelease(msaaDepthTextureView_);
        if (msaaDepthTexture_) wgpuTextureRelease(msaaDepthTexture_);
        if (depthTextureView_) wgpuTextureViewRelease(depthTextureView_);
        if (depthTexture_) wgpuTextureRelease(depthTexture_);
        if (rttPipeline_) wgpuRenderPipelineRelease(rttPipeline_);
        if (screenPipeline_) wgpuRenderPipelineRelease(screenPipeline_);
        if (shaderModule_) wgpuShaderModuleRelease(shaderModule_);
    }

    const char* name() const override { return "Fractal Cube"; }

    const char* description() const override {
        return "Render-to-texture demonstration:\n"
               "- Renders cube to texture\n"
               "- Texture applied to next frame's cube\n"
               "- Creates recursive/fractal effect\n"
               "- Multi-pass rendering\n"
               "- MSAA support";
    }

    void onUpdate(float deltaTime) override {
        time_ += deltaTime * rotationSpeed_;

        // Check if MSAA setting or window size changed
        uint32_t w = static_cast<uint32_t>(window_->pixelWidth());
        uint32_t h = static_cast<uint32_t>(window_->pixelHeight());
        if (pendingSampleCount_ != sampleCount_ || w != textureWidth_ || h != textureHeight_) {
            sampleCount_ = pendingSampleCount_;
            recreateForMSAA();
        }

        // Render cube to texture
        renderToTexture();

        // Render to offscreen for blit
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

        ImGui::Separator();
        ImGui::SliderFloat("Rotation Speed", &rotationSpeed_, 0.0f, 3.0f);
        ImGui::SliderFloat("Texture Scale", &textureScale_, 0.5f, 2.0f);

        ImGui::Separator();
        ImGui::Text("Render Texture: %dx%d", kRttTextureSize, kRttTextureSize);
        ImGui::Text("Each frame renders to texture,");
        ImGui::Text("then displays textured cube.");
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
    WGPURenderPipeline rttPipeline_ = nullptr;     // For render-to-texture (with depth)
    WGPURenderPipeline screenPipeline_ = nullptr;  // For offscreen rendering
    WGPUBuffer vertexBuffer_ = nullptr;
    WGPUBuffer uniformBuffer_ = nullptr;
    WGPUTexture renderTexture_[2] = {nullptr, nullptr};      // Ping-pong textures
    WGPUTextureView renderTextureView_[2] = {nullptr, nullptr};
    WGPUTexture depthTexture_ = nullptr;
    WGPUTextureView depthTextureView_ = nullptr;
    WGPUSampler sampler_ = nullptr;
    WGPUBindGroupLayout bindGroupLayout_ = nullptr;
    WGPUBindGroup bindGroup_ = nullptr;
    int currentTexture_ = 0;  // Index into ping-pong textures

    // MSAA textures for RTT pass
    WGPUTexture msaaRttTexture_ = nullptr;
    WGPUTextureView msaaRttTextureView_ = nullptr;
    WGPUTexture msaaDepthTexture_ = nullptr;
    WGPUTextureView msaaDepthTextureView_ = nullptr;

    // Offscreen resources for screen rendering
    WGPUTexture msaaScreenTexture_ = nullptr;
    WGPUTextureView msaaScreenTextureView_ = nullptr;
    WGPUTexture colorTexture_ = nullptr;
    WGPUTextureView colorTextureView_ = nullptr;

    // Blit resources
    WGPUSampler blitSampler_ = nullptr;
    WGPUShaderModule blitShader_ = nullptr;
    WGPURenderPipeline blitPipeline_ = nullptr;
    WGPUBindGroupLayout blitBindGroupLayout_ = nullptr;
    WGPUBindGroup blitBindGroup_ = nullptr;

    float time_ = 0.0f;
    float rotationSpeed_ = 1.0f;
    float textureScale_ = 1.0f;

    uint32_t sampleCount_ = 4;
    uint32_t pendingSampleCount_ = 4;
    static constexpr int kRttTextureSize = 512;  // Fixed size for RTT ping-pong textures
    uint32_t textureWidth_ = 0;   // Screen rendering size
    uint32_t textureHeight_ = 0;

    struct CubeVertex {
        float position[3];
        float uv[2];
    };

    struct Uniforms {
        float mvp[16];
        float texScale;
        float padding[3];
    };

    void updateUniforms(float aspect) {
        // Model: rotation around Y and X axes
        glm::mat4 model = glm::rotate(glm::mat4(1.0f), time_ * 0.7f, glm::vec3(1.0f, 0.0f, 0.0f));
        model = glm::rotate(model, time_, glm::vec3(0.0f, 1.0f, 0.0f));

        // View from orbit controls
        glm::mat4 view = orbitControls_.getViewMatrix();

        // Projection
        glm::mat4 proj = glm::perspective(glm::radians(45.0f), aspect, 0.1f, 100.0f);

        // MVP
        glm::mat4 mvp = proj * view * model;

        Uniforms uniforms;
        memcpy(uniforms.mvp, glm::value_ptr(mvp), 64);
        uniforms.texScale = textureScale_;
        uniforms.padding[0] = uniforms.padding[1] = uniforms.padding[2] = 0.0f;

        wgpuQueueWriteBuffer(ctx_.queue(), uniformBuffer_, 0, &uniforms, sizeof(Uniforms));
    }

    void renderToTexture() {
        // Ping-pong: read from currentTexture_, write to 1 - currentTexture_
        int readTex = currentTexture_;
        int writeTex = 1 - currentTexture_;

        // Update bind group to sample from the read texture
        updateBindGroup(readTex);

        // Update uniforms for square aspect ratio
        updateUniforms(1.0f);

        WGPURenderPassColorAttachment colorAttachment = {};
        colorAttachment.depthSlice = WGPU_DEPTH_SLICE_UNDEFINED;
        colorAttachment.loadOp = WGPULoadOp_Clear;
        colorAttachment.clearValue = {0.5f, 0.5f, 0.5f, 1.0f};

        if (sampleCount_ > 1) {
            colorAttachment.view = msaaRttTextureView_;
            colorAttachment.resolveTarget = renderTextureView_[writeTex];
            colorAttachment.storeOp = WGPUStoreOp_Discard;
        } else {
            colorAttachment.view = renderTextureView_[writeTex];
            colorAttachment.storeOp = WGPUStoreOp_Store;
        }

        WGPURenderPassDepthStencilAttachment depthAttachment = {};
        depthAttachment.view = (sampleCount_ > 1) ? msaaDepthTextureView_ : depthTextureView_;
        depthAttachment.depthLoadOp = WGPULoadOp_Clear;
        depthAttachment.depthStoreOp = WGPUStoreOp_Discard;
        depthAttachment.depthClearValue = 1.0f;

        WGPURenderPassDescriptor renderPassDesc = {};
        renderPassDesc.colorAttachmentCount = 1;
        renderPassDesc.colorAttachments = &colorAttachment;
        renderPassDesc.depthStencilAttachment = &depthAttachment;

        WGPUCommandEncoder encoder = wgpuDeviceCreateCommandEncoder(ctx_.device(), nullptr);
        WGPURenderPassEncoder pass = wgpuCommandEncoderBeginRenderPass(encoder, &renderPassDesc);

        wgpuRenderPassEncoderSetPipeline(pass, rttPipeline_);
        wgpuRenderPassEncoderSetVertexBuffer(pass, 0, vertexBuffer_, 0, sizeof(CubeVertex) * 36);
        wgpuRenderPassEncoderSetBindGroup(pass, 0, bindGroup_, 0, nullptr);
        wgpuRenderPassEncoderDraw(pass, 36, 1, 0, 0);

        wgpuRenderPassEncoderEnd(pass);
        wgpuRenderPassEncoderRelease(pass);

        WGPUCommandBuffer cmd = wgpuCommandEncoderFinish(encoder, nullptr);
        wgpuCommandEncoderRelease(encoder);

        wgpuQueueSubmit(ctx_.queue(), 1, &cmd);
        wgpuCommandBufferRelease(cmd);

        // Swap textures for next frame
        currentTexture_ = writeTex;
    }

    void updateBindGroup(int textureIndex) {
        if (bindGroup_) {
            wgpuBindGroupRelease(bindGroup_);
        }

        WGPUBindGroupEntry bgEntries[3] = {};
        bgEntries[0].binding = 0;
        bgEntries[0].buffer = uniformBuffer_;
        bgEntries[0].size = sizeof(Uniforms);

        bgEntries[1].binding = 1;
        bgEntries[1].textureView = renderTextureView_[textureIndex];

        bgEntries[2].binding = 2;
        bgEntries[2].sampler = sampler_;

        WGPUBindGroupDescriptor bgDesc = {};
        bgDesc.layout = bindGroupLayout_;
        bgDesc.entryCount = 3;
        bgDesc.entries = bgEntries;
        bindGroup_ = wgpuDeviceCreateBindGroup(ctx_.device(), &bgDesc);
    }

    void createRenderTexture() {
        WGPUDevice device = ctx_.device();

        // Create two color textures for ping-pong rendering (resolve targets)
        WGPUTextureDescriptor texDesc = {};
        texDesc.size = {kRttTextureSize, kRttTextureSize, 1};
        texDesc.mipLevelCount = 1;
        texDesc.sampleCount = 1;
        texDesc.dimension = WGPUTextureDimension_2D;
        texDesc.format = WGPUTextureFormat_BGRA8Unorm;
        texDesc.usage = WGPUTextureUsage_RenderAttachment | WGPUTextureUsage_TextureBinding;

        WGPUTextureViewDescriptor viewDesc = {};
        viewDesc.format = WGPUTextureFormat_BGRA8Unorm;
        viewDesc.dimension = WGPUTextureViewDimension_2D;
        viewDesc.mipLevelCount = 1;
        viewDesc.arrayLayerCount = 1;

        for (int i = 0; i < 2; i++) {
            renderTexture_[i] = wgpuDeviceCreateTexture(device, &texDesc);
            renderTextureView_[i] = wgpuTextureCreateView(renderTexture_[i], &viewDesc);
        }

        // MSAA texture for RTT (only if sampleCount > 1)
        if (sampleCount_ > 1) {
            WGPUTextureDescriptor msaaDesc = {};
            msaaDesc.size = {kRttTextureSize, kRttTextureSize, 1};
            msaaDesc.mipLevelCount = 1;
            msaaDesc.sampleCount = sampleCount_;
            msaaDesc.dimension = WGPUTextureDimension_2D;
            msaaDesc.format = WGPUTextureFormat_BGRA8Unorm;
            msaaDesc.usage = WGPUTextureUsage_RenderAttachment;
            msaaRttTexture_ = wgpuDeviceCreateTexture(device, &msaaDesc);

            WGPUTextureViewDescriptor msaaViewDesc = {};
            msaaViewDesc.format = WGPUTextureFormat_BGRA8Unorm;
            msaaViewDesc.dimension = WGPUTextureViewDimension_2D;
            msaaViewDesc.mipLevelCount = 1;
            msaaViewDesc.arrayLayerCount = 1;
            msaaRttTextureView_ = wgpuTextureCreateView(msaaRttTexture_, &msaaViewDesc);

            // MSAA depth texture
            WGPUTextureDescriptor msaaDepthDesc = {};
            msaaDepthDesc.size = {kRttTextureSize, kRttTextureSize, 1};
            msaaDepthDesc.mipLevelCount = 1;
            msaaDepthDesc.sampleCount = sampleCount_;
            msaaDepthDesc.dimension = WGPUTextureDimension_2D;
            msaaDepthDesc.format = WGPUTextureFormat_Depth24Plus;
            msaaDepthDesc.usage = WGPUTextureUsage_RenderAttachment;
            msaaDepthTexture_ = wgpuDeviceCreateTexture(device, &msaaDepthDesc);

            WGPUTextureViewDescriptor msaaDepthViewDesc = {};
            msaaDepthViewDesc.format = WGPUTextureFormat_Depth24Plus;
            msaaDepthViewDesc.dimension = WGPUTextureViewDimension_2D;
            msaaDepthViewDesc.mipLevelCount = 1;
            msaaDepthViewDesc.arrayLayerCount = 1;
            msaaDepthTextureView_ = wgpuTextureCreateView(msaaDepthTexture_, &msaaDepthViewDesc);
        }

        // Non-MSAA depth texture (for sampleCount == 1)
        WGPUTextureDescriptor depthDesc = {};
        depthDesc.size = {kRttTextureSize, kRttTextureSize, 1};
        depthDesc.mipLevelCount = 1;
        depthDesc.sampleCount = 1;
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
        samplerDesc.addressModeU = WGPUAddressMode_Repeat;
        samplerDesc.addressModeV = WGPUAddressMode_Repeat;
        samplerDesc.magFilter = WGPUFilterMode_Linear;
        samplerDesc.minFilter = WGPUFilterMode_Linear;
        samplerDesc.maxAnisotropy = 1;
        sampler_ = wgpuDeviceCreateSampler(device, &samplerDesc);
    }

    void createPipeline() {
        WGPUDevice device = ctx_.device();

        const char* shaderSource = R"(
struct Uniforms {
    mvp: mat4x4f,
    texScale: f32,
}

@group(0) @binding(0) var<uniform> uniforms: Uniforms;
@group(0) @binding(1) var cubeTexture: texture_2d<f32>;
@group(0) @binding(2) var cubeSampler: sampler;

struct VertexInput {
    @location(0) position: vec3f,
    @location(1) uv: vec2f,
}

struct VertexOutput {
    @builtin(position) position: vec4f,
    @location(0) uv: vec2f,
    @location(1) fragPosition: vec4f,
}

@vertex
fn vs_main(in: VertexInput) -> VertexOutput {
    var output: VertexOutput;
    output.position = uniforms.mvp * vec4f(in.position, 1.0);
    output.uv = in.uv * uniforms.texScale;
    // Pass clip-space position for color generation
    output.fragPosition = 0.5 * (vec4f(in.position, 1.0) + vec4f(1.0));
    return output;
}

@fragment
fn fs_main(@location(0) uv: vec2f, @location(1) fragPosition: vec4f) -> @location(0) vec4f {
    let texColor = textureSample(cubeTexture, cubeSampler, uv * 0.8 + vec2f(0.1));
    // If texture is near gray (0.5), use position-based color instead
    let f = select(1.0, 0.0, length(texColor.rgb - vec3f(0.5)) < 0.01);
    return f * texColor + (1.0 - f) * fragPosition;
}
)";

        WGPUShaderSourceWGSL wgslSource = {};
        wgslSource.chain.sType = WGPUSType_ShaderSourceWGSL;
        wgslSource.code = toStringView(shaderSource);

        WGPUShaderModuleDescriptor shaderDesc = {};
        shaderDesc.nextInChain = &wgslSource.chain;
        shaderDesc.label = toStringView("Fractal Cube Shader");
        shaderModule_ = wgpuDeviceCreateShaderModule(device, &shaderDesc);

        // Bind group layout
        WGPUBindGroupLayoutEntry entries[3] = {};
        entries[0].binding = 0;
        entries[0].visibility = WGPUShaderStage_Vertex | WGPUShaderStage_Fragment;
        entries[0].buffer.type = WGPUBufferBindingType_Uniform;
        entries[0].buffer.minBindingSize = sizeof(Uniforms);

        entries[1].binding = 1;
        entries[1].visibility = WGPUShaderStage_Fragment;
        entries[1].texture.sampleType = WGPUTextureSampleType_Float;
        entries[1].texture.viewDimension = WGPUTextureViewDimension_2D;

        entries[2].binding = 2;
        entries[2].visibility = WGPUShaderStage_Fragment;
        entries[2].sampler.type = WGPUSamplerBindingType_Filtering;

        WGPUBindGroupLayoutDescriptor bglDesc = {};
        bglDesc.entryCount = 3;
        bglDesc.entries = entries;
        bindGroupLayout_ = wgpuDeviceCreateBindGroupLayout(device, &bglDesc);

        // Pipeline layout
        WGPUPipelineLayoutDescriptor plDesc = {};
        plDesc.bindGroupLayoutCount = 1;
        plDesc.bindGroupLayouts = &bindGroupLayout_;
        WGPUPipelineLayout pipelineLayout = wgpuDeviceCreatePipelineLayout(device, &plDesc);

        // Vertex attributes
        WGPUVertexAttribute attrs[2] = {};
        attrs[0].format = WGPUVertexFormat_Float32x3;
        attrs[0].offset = offsetof(CubeVertex, position);
        attrs[0].shaderLocation = 0;
        attrs[1].format = WGPUVertexFormat_Float32x2;
        attrs[1].offset = offsetof(CubeVertex, uv);
        attrs[1].shaderLocation = 1;

        WGPUVertexBufferLayout vertexLayout = {};
        vertexLayout.arrayStride = sizeof(CubeVertex);
        vertexLayout.stepMode = WGPUVertexStepMode_Vertex;
        vertexLayout.attributeCount = 2;
        vertexLayout.attributes = attrs;

        // --- RTT Pipeline (with depth, for render-to-texture) ---
        WGPUColorTargetState rttColorTarget = {};
        rttColorTarget.format = WGPUTextureFormat_BGRA8Unorm;  // Match render texture
        rttColorTarget.writeMask = WGPUColorWriteMask_All;

        WGPUFragmentState rttFragmentState = {};
        rttFragmentState.module = shaderModule_;
        rttFragmentState.entryPoint = toStringView("fs_main");
        rttFragmentState.targetCount = 1;
        rttFragmentState.targets = &rttColorTarget;

        WGPUDepthStencilState depthStencil = {};
        depthStencil.format = WGPUTextureFormat_Depth24Plus;
        depthStencil.depthWriteEnabled = WGPUOptionalBool_True;
        depthStencil.depthCompare = WGPUCompareFunction_Less;

        WGPURenderPipelineDescriptor rttPipelineDesc = {};
        rttPipelineDesc.label = toStringView("Fractal Cube RTT Pipeline");
        rttPipelineDesc.layout = pipelineLayout;
        rttPipelineDesc.vertex.module = shaderModule_;
        rttPipelineDesc.vertex.entryPoint = toStringView("vs_main");
        rttPipelineDesc.vertex.bufferCount = 1;
        rttPipelineDesc.vertex.buffers = &vertexLayout;
        rttPipelineDesc.primitive.topology = WGPUPrimitiveTopology_TriangleList;
        rttPipelineDesc.primitive.frontFace = WGPUFrontFace_CCW;
        rttPipelineDesc.primitive.cullMode = WGPUCullMode_Back;
        rttPipelineDesc.multisample.count = sampleCount_;
        rttPipelineDesc.multisample.mask = ~0u;
        rttPipelineDesc.fragment = &rttFragmentState;
        rttPipelineDesc.depthStencil = &depthStencil;

        rttPipeline_ = wgpuDeviceCreateRenderPipeline(device, &rttPipelineDesc);

        // --- Screen Pipeline (for offscreen rendering) ---
        WGPUColorTargetState screenColorTarget = {};
        screenColorTarget.format = WGPUTextureFormat_BGRA8Unorm;  // Match offscreen texture
        screenColorTarget.writeMask = WGPUColorWriteMask_All;

        WGPUFragmentState screenFragmentState = {};
        screenFragmentState.module = shaderModule_;
        screenFragmentState.entryPoint = toStringView("fs_main");
        screenFragmentState.targetCount = 1;
        screenFragmentState.targets = &screenColorTarget;

        WGPURenderPipelineDescriptor screenPipelineDesc = {};
        screenPipelineDesc.label = toStringView("Fractal Cube Screen Pipeline");
        screenPipelineDesc.layout = pipelineLayout;
        screenPipelineDesc.vertex.module = shaderModule_;
        screenPipelineDesc.vertex.entryPoint = toStringView("vs_main");
        screenPipelineDesc.vertex.bufferCount = 1;
        screenPipelineDesc.vertex.buffers = &vertexLayout;
        screenPipelineDesc.primitive.topology = WGPUPrimitiveTopology_TriangleList;
        screenPipelineDesc.primitive.frontFace = WGPUFrontFace_CCW;
        screenPipelineDesc.primitive.cullMode = WGPUCullMode_Back;
        screenPipelineDesc.multisample.count = sampleCount_;
        screenPipelineDesc.multisample.mask = ~0u;
        screenPipelineDesc.fragment = &screenFragmentState;
        // No depth stencil for screen pipeline

        screenPipeline_ = wgpuDeviceCreateRenderPipeline(device, &screenPipelineDesc);
        wgpuPipelineLayoutRelease(pipelineLayout);
    }

    void createBuffers() {
        WGPUDevice device = ctx_.device();

        // Cube vertices with UV coordinates
        static const CubeVertex vertices[] = {
            // Front face
            {{-1, -1,  1}, {0, 1}}, {{ 1, -1,  1}, {1, 1}}, {{ 1,  1,  1}, {1, 0}},
            {{-1, -1,  1}, {0, 1}}, {{ 1,  1,  1}, {1, 0}}, {{-1,  1,  1}, {0, 0}},
            // Back face
            {{ 1, -1, -1}, {0, 1}}, {{-1, -1, -1}, {1, 1}}, {{-1,  1, -1}, {1, 0}},
            {{ 1, -1, -1}, {0, 1}}, {{-1,  1, -1}, {1, 0}}, {{ 1,  1, -1}, {0, 0}},
            // Top face
            {{-1,  1,  1}, {0, 1}}, {{ 1,  1,  1}, {1, 1}}, {{ 1,  1, -1}, {1, 0}},
            {{-1,  1,  1}, {0, 1}}, {{ 1,  1, -1}, {1, 0}}, {{-1,  1, -1}, {0, 0}},
            // Bottom face
            {{-1, -1, -1}, {0, 1}}, {{ 1, -1, -1}, {1, 1}}, {{ 1, -1,  1}, {1, 0}},
            {{-1, -1, -1}, {0, 1}}, {{ 1, -1,  1}, {1, 0}}, {{-1, -1,  1}, {0, 0}},
            // Right face
            {{ 1, -1,  1}, {0, 1}}, {{ 1, -1, -1}, {1, 1}}, {{ 1,  1, -1}, {1, 0}},
            {{ 1, -1,  1}, {0, 1}}, {{ 1,  1, -1}, {1, 0}}, {{ 1,  1,  1}, {0, 0}},
            // Left face
            {{-1, -1, -1}, {0, 1}}, {{-1, -1,  1}, {1, 1}}, {{-1,  1,  1}, {1, 0}},
            {{-1, -1, -1}, {0, 1}}, {{-1,  1,  1}, {1, 0}}, {{-1,  1, -1}, {0, 0}},
        };

        WGPUBufferDescriptor vbDesc = {};
        vbDesc.size = sizeof(vertices);
        vbDesc.usage = WGPUBufferUsage_Vertex | WGPUBufferUsage_CopyDst;
        vertexBuffer_ = wgpuDeviceCreateBuffer(device, &vbDesc);
        wgpuQueueWriteBuffer(ctx_.queue(), vertexBuffer_, 0, vertices, sizeof(vertices));

        // Uniform buffer
        WGPUBufferDescriptor ubDesc = {};
        ubDesc.size = sizeof(Uniforms);
        ubDesc.usage = WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst;
        uniformBuffer_ = wgpuDeviceCreateBuffer(device, &ubDesc);

        // Initial bind group (will be updated each frame with ping-pong texture)
        WGPUBindGroupEntry bgEntries[3] = {};
        bgEntries[0].binding = 0;
        bgEntries[0].buffer = uniformBuffer_;
        bgEntries[0].size = sizeof(Uniforms);

        bgEntries[1].binding = 1;
        bgEntries[1].textureView = renderTextureView_[0];

        bgEntries[2].binding = 2;
        bgEntries[2].sampler = sampler_;

        WGPUBindGroupDescriptor bgDesc = {};
        bgDesc.layout = bindGroupLayout_;
        bgDesc.entryCount = 3;
        bgDesc.entries = bgEntries;
        bindGroup_ = wgpuDeviceCreateBindGroup(device, &bgDesc);
    }

    void releaseOffscreenResources() {
        if (colorTextureView_) { wgpuTextureViewRelease(colorTextureView_); colorTextureView_ = nullptr; }
        if (colorTexture_) { wgpuTextureRelease(colorTexture_); colorTexture_ = nullptr; }
        if (msaaScreenTextureView_) { wgpuTextureViewRelease(msaaScreenTextureView_); msaaScreenTextureView_ = nullptr; }
        if (msaaScreenTexture_) { wgpuTextureRelease(msaaScreenTexture_); msaaScreenTexture_ = nullptr; }
    }

    void releaseBlitResources() {
        if (blitBindGroup_) { wgpuBindGroupRelease(blitBindGroup_); blitBindGroup_ = nullptr; }
        if (blitBindGroupLayout_) { wgpuBindGroupLayoutRelease(blitBindGroupLayout_); blitBindGroupLayout_ = nullptr; }
        if (blitPipeline_) { wgpuRenderPipelineRelease(blitPipeline_); blitPipeline_ = nullptr; }
        if (blitShader_) { wgpuShaderModuleRelease(blitShader_); blitShader_ = nullptr; }
        if (blitSampler_) { wgpuSamplerRelease(blitSampler_); blitSampler_ = nullptr; }
    }

    void releaseRttMsaaResources() {
        if (msaaRttTextureView_) { wgpuTextureViewRelease(msaaRttTextureView_); msaaRttTextureView_ = nullptr; }
        if (msaaRttTexture_) { wgpuTextureRelease(msaaRttTexture_); msaaRttTexture_ = nullptr; }
        if (msaaDepthTextureView_) { wgpuTextureViewRelease(msaaDepthTextureView_); msaaDepthTextureView_ = nullptr; }
        if (msaaDepthTexture_) { wgpuTextureRelease(msaaDepthTexture_); msaaDepthTexture_ = nullptr; }
    }

    void recreateForMSAA() {
        releaseBlitResources();
        releaseOffscreenResources();
        releaseRttMsaaResources();
        if (rttPipeline_) { wgpuRenderPipelineRelease(rttPipeline_); rttPipeline_ = nullptr; }
        if (screenPipeline_) { wgpuRenderPipelineRelease(screenPipeline_); screenPipeline_ = nullptr; }

        // Recreate MSAA textures for RTT
        if (sampleCount_ > 1) {
            WGPUDevice device = ctx_.device();

            WGPUTextureDescriptor msaaDesc = {};
            msaaDesc.size = {kRttTextureSize, kRttTextureSize, 1};
            msaaDesc.mipLevelCount = 1;
            msaaDesc.sampleCount = sampleCount_;
            msaaDesc.dimension = WGPUTextureDimension_2D;
            msaaDesc.format = WGPUTextureFormat_BGRA8Unorm;
            msaaDesc.usage = WGPUTextureUsage_RenderAttachment;
            msaaRttTexture_ = wgpuDeviceCreateTexture(device, &msaaDesc);

            WGPUTextureViewDescriptor msaaViewDesc = {};
            msaaViewDesc.format = WGPUTextureFormat_BGRA8Unorm;
            msaaViewDesc.dimension = WGPUTextureViewDimension_2D;
            msaaViewDesc.mipLevelCount = 1;
            msaaViewDesc.arrayLayerCount = 1;
            msaaRttTextureView_ = wgpuTextureCreateView(msaaRttTexture_, &msaaViewDesc);

            WGPUTextureDescriptor msaaDepthDesc = {};
            msaaDepthDesc.size = {kRttTextureSize, kRttTextureSize, 1};
            msaaDepthDesc.mipLevelCount = 1;
            msaaDepthDesc.sampleCount = sampleCount_;
            msaaDepthDesc.dimension = WGPUTextureDimension_2D;
            msaaDepthDesc.format = WGPUTextureFormat_Depth24Plus;
            msaaDepthDesc.usage = WGPUTextureUsage_RenderAttachment;
            msaaDepthTexture_ = wgpuDeviceCreateTexture(device, &msaaDepthDesc);

            WGPUTextureViewDescriptor msaaDepthViewDesc = {};
            msaaDepthViewDesc.format = WGPUTextureFormat_Depth24Plus;
            msaaDepthViewDesc.dimension = WGPUTextureViewDimension_2D;
            msaaDepthViewDesc.mipLevelCount = 1;
            msaaDepthViewDesc.arrayLayerCount = 1;
            msaaDepthTextureView_ = wgpuTextureCreateView(msaaDepthTexture_, &msaaDepthViewDesc);
        }

        createOffscreenResources();
        createPipeline();
        createBlitPipeline();
    }

    void createOffscreenResources() {
        WGPUDevice device = ctx_.device();

        textureWidth_ = static_cast<uint32_t>(window_->pixelWidth());
        textureHeight_ = static_cast<uint32_t>(window_->pixelHeight());
        if (textureWidth_ == 0) textureWidth_ = 1;
        if (textureHeight_ == 0) textureHeight_ = 1;

        // MSAA texture for screen rendering (only if sampleCount > 1)
        if (sampleCount_ > 1) {
            WGPUTextureDescriptor msaaDesc = {};
            msaaDesc.size = {textureWidth_, textureHeight_, 1};
            msaaDesc.mipLevelCount = 1;
            msaaDesc.sampleCount = sampleCount_;
            msaaDesc.dimension = WGPUTextureDimension_2D;
            msaaDesc.format = WGPUTextureFormat_BGRA8Unorm;
            msaaDesc.usage = WGPUTextureUsage_RenderAttachment;
            msaaScreenTexture_ = wgpuDeviceCreateTexture(device, &msaaDesc);

            WGPUTextureViewDescriptor msaaViewDesc = {};
            msaaViewDesc.format = WGPUTextureFormat_BGRA8Unorm;
            msaaViewDesc.dimension = WGPUTextureViewDimension_2D;
            msaaViewDesc.mipLevelCount = 1;
            msaaViewDesc.arrayLayerCount = 1;
            msaaScreenTextureView_ = wgpuTextureCreateView(msaaScreenTexture_, &msaaViewDesc);
        }

        // Color texture (resolve target)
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
    }

    void createBlitPipeline() {
        WGPUDevice device = ctx_.device();

        // Sampler for blit
        WGPUSamplerDescriptor samplerDesc = {};
        samplerDesc.addressModeU = WGPUAddressMode_ClampToEdge;
        samplerDesc.addressModeV = WGPUAddressMode_ClampToEdge;
        samplerDesc.magFilter = WGPUFilterMode_Linear;
        samplerDesc.minFilter = WGPUFilterMode_Linear;
        samplerDesc.maxAnisotropy = 1;
        blitSampler_ = wgpuDeviceCreateSampler(device, &samplerDesc);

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
        bgEntries[1].sampler = blitSampler_;

        WGPUBindGroupDescriptor bgDesc = {};
        bgDesc.layout = blitBindGroupLayout_;
        bgDesc.entryCount = 2;
        bgDesc.entries = bgEntries;
        blitBindGroup_ = wgpuDeviceCreateBindGroup(device, &bgDesc);
    }

    void renderOffscreen() {
        // Update bind group to sample from current texture
        updateBindGroup(currentTexture_);

        // Update uniforms for window aspect ratio
        float aspect = static_cast<float>(window_->width()) / static_cast<float>(window_->height());
        updateUniforms(aspect);

        WGPURenderPassColorAttachment colorAttachment = {};
        colorAttachment.depthSlice = WGPU_DEPTH_SLICE_UNDEFINED;
        colorAttachment.loadOp = WGPULoadOp_Clear;
        colorAttachment.clearValue = {0.5f, 0.5f, 0.5f, 1.0f};

        if (sampleCount_ > 1) {
            colorAttachment.view = msaaScreenTextureView_;
            colorAttachment.resolveTarget = colorTextureView_;
            colorAttachment.storeOp = WGPUStoreOp_Discard;
        } else {
            colorAttachment.view = colorTextureView_;
            colorAttachment.storeOp = WGPUStoreOp_Store;
        }

        WGPURenderPassDescriptor renderPassDesc = {};
        renderPassDesc.colorAttachmentCount = 1;
        renderPassDesc.colorAttachments = &colorAttachment;

        WGPUCommandEncoder encoder = wgpuDeviceCreateCommandEncoder(ctx_.device(), nullptr);
        WGPURenderPassEncoder pass = wgpuCommandEncoderBeginRenderPass(encoder, &renderPassDesc);

        wgpuRenderPassEncoderSetPipeline(pass, screenPipeline_);
        wgpuRenderPassEncoderSetVertexBuffer(pass, 0, vertexBuffer_, 0, sizeof(CubeVertex) * 36);
        wgpuRenderPassEncoderSetBindGroup(pass, 0, bindGroup_, 0, nullptr);
        wgpuRenderPassEncoderDraw(pass, 36, 1, 0, 0);

        wgpuRenderPassEncoderEnd(pass);
        wgpuRenderPassEncoderRelease(pass);

        WGPUCommandBuffer cmd = wgpuCommandEncoderFinish(encoder, nullptr);
        wgpuCommandEncoderRelease(encoder);

        wgpuQueueSubmit(ctx_.queue(), 1, &cmd);
        wgpuCommandBufferRelease(cmd);
    }
};
