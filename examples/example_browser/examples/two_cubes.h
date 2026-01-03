#pragma once

#include "../example.h"
#include <imgui.h>
#include <cmath>
#include <cstring>

// Demonstrates uniform buffer offset alignment with two rotating cubes
class TwoCubesExample : public Example {
public:
    explicit TwoCubesExample(mgfx::Context& ctx) : ctx_(ctx), window_(ctx.windows()[0]) {
        createOffscreenResources();
        createCubePipeline();
        createBlitPipeline();
        createBuffers();
    }

    ~TwoCubesExample() override {
        if (blitBindGroup_) wgpuBindGroupRelease(blitBindGroup_);
        if (blitBindGroupLayout_) wgpuBindGroupLayoutRelease(blitBindGroupLayout_);
        if (blitPipeline_) wgpuRenderPipelineRelease(blitPipeline_);
        if (blitShader_) wgpuShaderModuleRelease(blitShader_);
        if (bindGroup2_) wgpuBindGroupRelease(bindGroup2_);
        if (bindGroup1_) wgpuBindGroupRelease(bindGroup1_);
        if (bindGroupLayout_) wgpuBindGroupLayoutRelease(bindGroupLayout_);
        if (uniformBuffer_) wgpuBufferRelease(uniformBuffer_);
        if (vertexBuffer_) wgpuBufferRelease(vertexBuffer_);
        if (sampler_) wgpuSamplerRelease(sampler_);
        if (colorTextureView_) wgpuTextureViewRelease(colorTextureView_);
        if (colorTexture_) wgpuTextureRelease(colorTexture_);
        if (depthTextureView_) wgpuTextureViewRelease(depthTextureView_);
        if (depthTexture_) wgpuTextureRelease(depthTexture_);
        if (pipeline_) wgpuRenderPipelineRelease(pipeline_);
        if (shaderModule_) wgpuShaderModuleRelease(shaderModule_);
    }

    const char* name() const override { return "Two Cubes"; }

    const char* description() const override {
        return "Uniform buffer alignment demonstration:\n"
               "- Two cubes sharing one vertex buffer\n"
               "- Single uniform buffer with 256-byte alignment\n"
               "- Separate bind groups for each cube's transform\n"
               "- Independent rotation animations";
    }

    void onUpdate(float deltaTime) override {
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
        ImGui::SliderFloat("Rotation Speed", &rotationSpeed_, 0.0f, 3.0f);
        ImGui::SliderFloat("Cube Separation", &separation_, 1.0f, 5.0f);

        ImGui::Separator();
        ImGui::Text("Uniform Buffer Details:");
        ImGui::BulletText("Matrix size: 64 bytes (4x4 floats)");
        ImGui::BulletText("Alignment: 256 bytes");
        ImGui::BulletText("Total buffer: 320 bytes");
        ImGui::BulletText("Cube 1 offset: 0");
        ImGui::BulletText("Cube 2 offset: 256");
    }

private:
    mgfx::Context& ctx_;
    mgfx::Window* window_;
    WGPUShaderModule shaderModule_ = nullptr;
    WGPURenderPipeline pipeline_ = nullptr;
    WGPUBuffer vertexBuffer_ = nullptr;
    WGPUBuffer uniformBuffer_ = nullptr;
    WGPUBindGroupLayout bindGroupLayout_ = nullptr;
    WGPUBindGroup bindGroup1_ = nullptr;
    WGPUBindGroup bindGroup2_ = nullptr;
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

    static constexpr int kTextureSize = 512;
    static constexpr uint32_t kMatrixSize = 64;
    static constexpr uint32_t kUniformOffset = 256;

    struct CubeVertex {
        float position[3];
        float color[3];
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

    void updateUniforms() {
        float proj[16];
        matPerspective(proj, 3.14159f / 4.0f, 1.0f, 0.1f, 100.0f);

        float view[16];
        matTranslate(view, 0.0f, 0.0f, -10.0f);

        // Cube 1
        {
            float rotY[16], rotX[16], model[16], trans[16];
            matRotateY(rotY, time_);
            matRotateX(rotX, time_ * 0.7f);
            matMultiply(model, rotX, rotY);
            matTranslate(trans, -separation_, 0.0f, 0.0f);
            matMultiply(model, trans, model);

            float mv[16], mvp[16];
            matMultiply(mv, view, model);
            matMultiply(mvp, proj, mv);

            wgpuQueueWriteBuffer(ctx_.queue(), uniformBuffer_, 0, mvp, kMatrixSize);
        }

        // Cube 2
        {
            float rotY[16], rotX[16], model[16], trans[16];
            matRotateY(rotY, -time_ * 1.3f);
            matRotateX(rotX, time_ * 0.5f);
            matMultiply(model, rotX, rotY);
            matTranslate(trans, separation_, 0.0f, 0.0f);
            matMultiply(model, trans, model);

            float mv[16], mvp[16];
            matMultiply(mv, view, model);
            matMultiply(mvp, proj, mv);

            wgpuQueueWriteBuffer(ctx_.queue(), uniformBuffer_, kUniformOffset, mvp, kMatrixSize);
        }
    }

    void renderOffscreen() {
        WGPURenderPassColorAttachment colorAttachment = {};
        colorAttachment.view = colorTextureView_;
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

        WGPUTextureDescriptor texDesc = {};
        texDesc.size = {kTextureSize, kTextureSize, 1};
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
        shaderModule_ = wgpuDeviceCreateShaderModule(device, &shaderDesc);

        WGPUBindGroupLayoutEntry bglEntry = {};
        bglEntry.binding = 0;
        bglEntry.visibility = WGPUShaderStage_Vertex;
        bglEntry.buffer.type = WGPUBufferBindingType_Uniform;
        bglEntry.buffer.minBindingSize = kMatrixSize;

        WGPUBindGroupLayoutDescriptor bglDesc = {};
        bglDesc.entryCount = 1;
        bglDesc.entries = &bglEntry;
        bindGroupLayout_ = wgpuDeviceCreateBindGroupLayout(device, &bglDesc);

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
        pipelineDesc.multisample.count = 1;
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
