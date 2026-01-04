#pragma once

#include "../example.h"
#include <imgui.h>
#include <cmath>
#include <cstring>

// Demonstrates render-to-texture with recursive cube rendering
class FractalCubeExample : public Example {
public:
    explicit FractalCubeExample(mgfx::Context& ctx) : ctx_(ctx), window_(ctx.windows()[0]) {
        createRenderTexture();
        createPipeline();
        createBuffers();
    }

    ~FractalCubeExample() override {
        if (bindGroup_) wgpuBindGroupRelease(bindGroup_);
        if (bindGroupLayout_) wgpuBindGroupLayoutRelease(bindGroupLayout_);
        if (uniformBuffer_) wgpuBufferRelease(uniformBuffer_);
        if (vertexBuffer_) wgpuBufferRelease(vertexBuffer_);
        if (sampler_) wgpuSamplerRelease(sampler_);
        if (renderTextureView_[0]) wgpuTextureViewRelease(renderTextureView_[0]);
        if (renderTextureView_[1]) wgpuTextureViewRelease(renderTextureView_[1]);
        if (renderTexture_[0]) wgpuTextureRelease(renderTexture_[0]);
        if (renderTexture_[1]) wgpuTextureRelease(renderTexture_[1]);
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
               "- Multi-pass rendering";
    }

    void onUpdate(float deltaTime) override {
        time_ += deltaTime * rotationSpeed_;

        // Render cube to texture
        renderToTexture();
    }

    void onRender(WGPURenderPassEncoder encoder) override {
        // Draw textured cube to screen (using screen pipeline without depth)
        updateUniforms(1.0f);
        wgpuRenderPassEncoderSetPipeline(encoder, screenPipeline_);
        wgpuRenderPassEncoderSetVertexBuffer(encoder, 0, vertexBuffer_, 0, sizeof(CubeVertex) * 36);
        wgpuRenderPassEncoderSetBindGroup(encoder, 0, bindGroup_, 0, nullptr);
        wgpuRenderPassEncoderDraw(encoder, 36, 1, 0, 0);
    }

    void onImGui() override {
        ImGui::SliderFloat("Rotation Speed", &rotationSpeed_, 0.0f, 3.0f);
        ImGui::SliderFloat("Texture Scale", &textureScale_, 0.5f, 2.0f);

        ImGui::Separator();
        ImGui::Text("Render Texture: %dx%d", kTextureSize, kTextureSize);
        ImGui::Text("Each frame renders to texture,");
        ImGui::Text("then displays textured cube.");
    }

private:
    mgfx::Context& ctx_;
    mgfx::Window* window_;
    WGPUShaderModule shaderModule_ = nullptr;
    WGPURenderPipeline rttPipeline_ = nullptr;     // For render-to-texture (with depth)
    WGPURenderPipeline screenPipeline_ = nullptr;  // For screen rendering (no depth)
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

    float time_ = 0.0f;
    float rotationSpeed_ = 1.0f;
    float textureScale_ = 1.0f;

    static constexpr int kTextureSize = 512;

    struct CubeVertex {
        float position[3];
        float uv[2];
    };

    struct Uniforms {
        float mvp[16];
        float texScale;
        float padding[3];
    };

    void matIdentity(float* m) {
        memset(m, 0, 16 * sizeof(float));
        m[0] = m[5] = m[10] = m[15] = 1.0f;
    }

    void matRotateY(float* m, float a) {
        float c = cosf(a), s = sinf(a);
        matIdentity(m);
        m[0] = c; m[2] = -s; m[8] = s; m[10] = c;
    }

    void matRotateX(float* m, float a) {
        float c = cosf(a), s = sinf(a);
        matIdentity(m);
        m[5] = c; m[6] = s; m[9] = -s; m[10] = c;
    }

    void matMultiply(float* result, const float* a, const float* b) {
        float tmp[16];
        for (int col = 0; col < 4; col++) {
            for (int row = 0; row < 4; row++) {
                tmp[col * 4 + row] = 0;
                for (int k = 0; k < 4; k++) {
                    tmp[col * 4 + row] += a[k * 4 + row] * b[col * 4 + k];
                }
            }
        }
        memcpy(result, tmp, 16 * sizeof(float));
    }

    void matPerspective(float* m, float fovY, float aspect, float nearZ, float farZ) {
        float f = 1.0f / tanf(fovY / 2.0f);
        memset(m, 0, 16 * sizeof(float));
        m[0] = f / aspect;
        m[5] = f;
        m[10] = farZ / (nearZ - farZ);
        m[11] = -1.0f;
        m[14] = (nearZ * farZ) / (nearZ - farZ);
    }

    void matTranslate(float* m, float x, float y, float z) {
        matIdentity(m);
        m[12] = x; m[13] = y; m[14] = z;
    }

    void updateUniforms(float aspect) {
        float rotY[16], rotX[16], model[16];
        matRotateY(rotY, time_);
        matRotateX(rotX, time_ * 0.7f);
        matMultiply(model, rotX, rotY);

        float view[16];
        matTranslate(view, 0.0f, 0.0f, -4.0f);

        float proj[16];
        matPerspective(proj, 3.14159f / 4.0f, aspect, 0.1f, 100.0f);

        float mv[16], mvp[16];
        matMultiply(mv, view, model);
        matMultiply(mvp, proj, mv);

        Uniforms uniforms;
        memcpy(uniforms.mvp, mvp, 64);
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
        colorAttachment.view = renderTextureView_[writeTex];
        colorAttachment.depthSlice = WGPU_DEPTH_SLICE_UNDEFINED;
        colorAttachment.loadOp = WGPULoadOp_Clear;
        colorAttachment.storeOp = WGPUStoreOp_Store;
        colorAttachment.clearValue = {0.1f, 0.1f, 0.15f, 1.0f};

        WGPURenderPassDepthStencilAttachment depthAttachment = {};
        depthAttachment.view = depthTextureView_;
        depthAttachment.depthLoadOp = WGPULoadOp_Clear;
        depthAttachment.depthStoreOp = WGPUStoreOp_Store;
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

        // Create two color textures for ping-pong rendering
        WGPUTextureDescriptor texDesc = {};
        texDesc.size = {kTextureSize, kTextureSize, 1};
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

        // Depth texture
        WGPUTextureDescriptor depthDesc = {};
        depthDesc.size = {kTextureSize, kTextureSize, 1};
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
    @location(1) color: vec3f,
}

@vertex
fn vs_main(in: VertexInput) -> VertexOutput {
    var output: VertexOutput;
    output.position = uniforms.mvp * vec4f(in.position, 1.0);
    output.uv = in.uv * uniforms.texScale;
    // Generate face color based on position
    output.color = abs(in.position) * 0.5 + 0.5;
    return output;
}

@fragment
fn fs_main(@location(0) uv: vec2f, @location(1) color: vec3f) -> @location(0) vec4f {
    let texColor = textureSample(cubeTexture, cubeSampler, uv);
    // Blend texture with face color
    let finalColor = texColor.rgb * 0.7 + color * 0.3;
    return vec4f(finalColor, 1.0);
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
        rttPipelineDesc.multisample.count = 1;
        rttPipelineDesc.multisample.mask = ~0u;
        rttPipelineDesc.fragment = &rttFragmentState;
        rttPipelineDesc.depthStencil = &depthStencil;

        rttPipeline_ = wgpuDeviceCreateRenderPipeline(device, &rttPipelineDesc);

        // --- Screen Pipeline (no depth, for rendering to screen) ---
        WGPUColorTargetState screenColorTarget = {};
        screenColorTarget.format = window_->surfaceFormat();  // Match window surface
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
        screenPipelineDesc.multisample.count = 1;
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
};
