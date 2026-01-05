#pragma once

#include "../example.h"
#include "../orbit_controls.h"
#include <imgui.h>
#include <cmath>
#include <cstring>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

// Demonstrates depth testing with overlapping 3D cubes and MSAA
class DepthTestExample : public Example {
public:
    explicit DepthTestExample(mgfx::Context& ctx) : ctx_(ctx), window_(ctx.windows()[0]) {
        orbitControls_.setDistance(8.0f);
        createOffscreenResources();
        createCubePipeline();
        createBlitPipeline();
        createBuffers();
    }

    ~DepthTestExample() override {
        releaseBlitResources();
        releaseOffscreenResources();
        if (bindGroup_) wgpuBindGroupRelease(bindGroup_);
        if (bindGroupLayout_) wgpuBindGroupLayoutRelease(bindGroupLayout_);
        if (uniformBuffer_) wgpuBufferRelease(uniformBuffer_);
        if (vertexBuffer_) wgpuBufferRelease(vertexBuffer_);
        if (pipeline_) wgpuRenderPipelineRelease(pipeline_);
        if (pipelineNoDepth_) wgpuRenderPipelineRelease(pipelineNoDepth_);
        if (shaderModule_) wgpuShaderModuleRelease(shaderModule_);
    }

    const char* name() const override { return "Depth Testing"; }

    const char* description() const override {
        return "Depth buffer demonstration:\n"
               "- Multiple overlapping cubes\n"
               "- Depth comparison (less)\n"
               "- Proper occlusion handling\n"
               "- Toggle depth testing on/off\n"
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

        ImGui::Checkbox("Depth Testing", &depthEnabled_);
        ImGui::SliderFloat("Rotation Speed", &rotationSpeed_, 0.0f, 3.0f);
        ImGui::SliderInt("Cube Count", &cubeCount_, 2, 6);
        ImGui::SliderFloat("Depth Spread", &depthSpread_, 0.5f, 3.0f);

        ImGui::Separator();
        if (depthEnabled_) {
            ImGui::TextColored(ImVec4(0.0f, 1.0f, 0.0f, 1.0f), "Depth: ENABLED");
            ImGui::Text("Cubes correctly occlude each other");
        } else {
            ImGui::TextColored(ImVec4(1.0f, 0.0f, 0.0f, 1.0f), "Depth: DISABLED");
            ImGui::Text("Later cubes always draw on top");
        }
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
    WGPURenderPipeline pipelineNoDepth_ = nullptr;
    WGPUBuffer vertexBuffer_ = nullptr;
    WGPUBuffer uniformBuffer_ = nullptr;
    WGPUBindGroupLayout bindGroupLayout_ = nullptr;
    WGPUBindGroup bindGroup_ = nullptr;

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
    float depthSpread_ = 2.0f;
    int cubeCount_ = 4;
    bool depthEnabled_ = true;

    uint32_t sampleCount_ = 4;
    uint32_t pendingSampleCount_ = 4;
    uint32_t textureWidth_ = 0;
    uint32_t textureHeight_ = 0;
    static constexpr int kMaxCubes = 6;
    static constexpr size_t kUniformAlignment = 256;  // WebGPU min uniform buffer offset alignment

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
        if (pipelineNoDepth_) { wgpuRenderPipelineRelease(pipelineNoDepth_); pipelineNoDepth_ = nullptr; }

        createOffscreenResources();
        createCubePipeline();
        createBlitPipeline();
    }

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

    void renderOffscreen() {
        // Update ALL uniform data BEFORE starting the render pass
        for (int i = 0; i < cubeCount_; i++) {
            updateUniformsForCube(i);
        }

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
        renderPassDesc.depthStencilAttachment = depthEnabled_ ? &depthAttachment : nullptr;

        WGPUCommandEncoder encoder = wgpuDeviceCreateCommandEncoder(ctx_.device(), nullptr);
        WGPURenderPassEncoder pass = wgpuCommandEncoderBeginRenderPass(encoder, &renderPassDesc);

        wgpuRenderPassEncoderSetPipeline(pass, depthEnabled_ ? pipeline_ : pipelineNoDepth_);
        wgpuRenderPassEncoderSetVertexBuffer(pass, 0, vertexBuffer_, 0, sizeof(CubeVertex) * 36);

        // Draw multiple cubes using dynamic uniform buffer offsets
        for (int i = 0; i < cubeCount_; i++) {
            uint32_t offset = static_cast<uint32_t>(i * kUniformAlignment);
            wgpuRenderPassEncoderSetBindGroup(pass, 0, bindGroup_, 1, &offset);
            wgpuRenderPassEncoderDraw(pass, 36, 1, 0, 0);
        }

        wgpuRenderPassEncoderEnd(pass);
        wgpuRenderPassEncoderRelease(pass);

        WGPUCommandBuffer cmd = wgpuCommandEncoderFinish(encoder, nullptr);
        wgpuCommandEncoderRelease(encoder);

        wgpuQueueSubmit(ctx_.queue(), 1, &cmd);
        wgpuCommandBufferRelease(cmd);
    }

    void updateUniformsForCube(int index) {
        float angle = time_ + static_cast<float>(index) * 1.0f;
        float zOffset = static_cast<float>(index - cubeCount_ / 2) * depthSpread_;
        float xOffset = std::sin(static_cast<float>(index) * 1.5f) * 1.5f;

        glm::mat4 model = glm::rotate(glm::mat4(1.0f), angle * 0.7f, glm::vec3(1.0f, 0.0f, 0.0f));
        model = glm::rotate(model, angle, glm::vec3(0.0f, 1.0f, 0.0f));
        model = glm::translate(glm::mat4(1.0f), glm::vec3(xOffset, 0.0f, zOffset)) * model;

        glm::mat4 view = orbitControls_.getViewMatrix();

        float aspect = static_cast<float>(textureWidth_) / static_cast<float>(textureHeight_);
        if (aspect == 0.0f) aspect = 1.0f;
        glm::mat4 proj = glm::perspective(glm::radians(45.0f), aspect, 0.1f, 100.0f);

        glm::mat4 mvp = proj * view * model;

        // Write to the correct offset in the uniform buffer
        size_t offset = index * kUniformAlignment;
        wgpuQueueWriteBuffer(ctx_.queue(), uniformBuffer_, offset, glm::value_ptr(mvp), 64);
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

        // Color texture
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
        shaderDesc.label = toStringView("Depth Test Shader");

        if (!shaderModule_) {
            shaderModule_ = wgpuDeviceCreateShaderModule(device, &shaderDesc);
        }

        // Bind group layout with dynamic uniform buffer
        if (!bindGroupLayout_) {
            WGPUBindGroupLayoutEntry bglEntry = {};
            bglEntry.binding = 0;
            bglEntry.visibility = WGPUShaderStage_Vertex;
            bglEntry.buffer.type = WGPUBufferBindingType_Uniform;
            bglEntry.buffer.hasDynamicOffset = true;
            bglEntry.buffer.minBindingSize = 64;

            WGPUBindGroupLayoutDescriptor bglDesc = {};
            bglDesc.entryCount = 1;
            bglDesc.entries = &bglEntry;
            bindGroupLayout_ = wgpuDeviceCreateBindGroupLayout(device, &bglDesc);
        }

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

        // Depth stencil state
        WGPUDepthStencilState depthStencil = {};
        depthStencil.format = WGPUTextureFormat_Depth24Plus;
        depthStencil.depthWriteEnabled = WGPUOptionalBool_True;
        depthStencil.depthCompare = WGPUCompareFunction_Less;

        // Pipeline with depth
        WGPURenderPipelineDescriptor pipelineDesc = {};
        pipelineDesc.label = toStringView("Depth Test Pipeline");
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

        // Pipeline without depth
        pipelineDesc.depthStencil = nullptr;
        pipelineDesc.label = toStringView("No Depth Pipeline");
        pipelineNoDepth_ = wgpuDeviceCreateRenderPipeline(device, &pipelineDesc);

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

        // Bind group layout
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

        // Blit bind group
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

        // Cube vertices
        static const CubeVertex vertices[] = {
            // Front face - red
            {{-1, -1,  1}, {1.0f, 0.3f, 0.3f}},
            {{ 1, -1,  1}, {1.0f, 0.3f, 0.3f}},
            {{ 1,  1,  1}, {1.0f, 0.3f, 0.3f}},
            {{-1, -1,  1}, {1.0f, 0.3f, 0.3f}},
            {{ 1,  1,  1}, {1.0f, 0.3f, 0.3f}},
            {{-1,  1,  1}, {1.0f, 0.3f, 0.3f}},

            // Back face - green
            {{ 1, -1, -1}, {0.3f, 1.0f, 0.3f}},
            {{-1, -1, -1}, {0.3f, 1.0f, 0.3f}},
            {{-1,  1, -1}, {0.3f, 1.0f, 0.3f}},
            {{ 1, -1, -1}, {0.3f, 1.0f, 0.3f}},
            {{-1,  1, -1}, {0.3f, 1.0f, 0.3f}},
            {{ 1,  1, -1}, {0.3f, 1.0f, 0.3f}},

            // Top face - blue
            {{-1,  1,  1}, {0.3f, 0.3f, 1.0f}},
            {{ 1,  1,  1}, {0.3f, 0.3f, 1.0f}},
            {{ 1,  1, -1}, {0.3f, 0.3f, 1.0f}},
            {{-1,  1,  1}, {0.3f, 0.3f, 1.0f}},
            {{ 1,  1, -1}, {0.3f, 0.3f, 1.0f}},
            {{-1,  1, -1}, {0.3f, 0.3f, 1.0f}},

            // Bottom face - yellow
            {{-1, -1, -1}, {1.0f, 1.0f, 0.3f}},
            {{ 1, -1, -1}, {1.0f, 1.0f, 0.3f}},
            {{ 1, -1,  1}, {1.0f, 1.0f, 0.3f}},
            {{-1, -1, -1}, {1.0f, 1.0f, 0.3f}},
            {{ 1, -1,  1}, {1.0f, 1.0f, 0.3f}},
            {{-1, -1,  1}, {1.0f, 1.0f, 0.3f}},

            // Right face - magenta
            {{ 1, -1,  1}, {1.0f, 0.3f, 1.0f}},
            {{ 1, -1, -1}, {1.0f, 0.3f, 1.0f}},
            {{ 1,  1, -1}, {1.0f, 0.3f, 1.0f}},
            {{ 1, -1,  1}, {1.0f, 0.3f, 1.0f}},
            {{ 1,  1, -1}, {1.0f, 0.3f, 1.0f}},
            {{ 1,  1,  1}, {1.0f, 0.3f, 1.0f}},

            // Left face - cyan
            {{-1, -1, -1}, {0.3f, 1.0f, 1.0f}},
            {{-1, -1,  1}, {0.3f, 1.0f, 1.0f}},
            {{-1,  1,  1}, {0.3f, 1.0f, 1.0f}},
            {{-1, -1, -1}, {0.3f, 1.0f, 1.0f}},
            {{-1,  1,  1}, {0.3f, 1.0f, 1.0f}},
            {{-1,  1, -1}, {0.3f, 1.0f, 1.0f}},
        };

        WGPUBufferDescriptor vbDesc = {};
        vbDesc.size = sizeof(vertices);
        vbDesc.usage = WGPUBufferUsage_Vertex | WGPUBufferUsage_CopyDst;
        vertexBuffer_ = wgpuDeviceCreateBuffer(device, &vbDesc);
        wgpuQueueWriteBuffer(ctx_.queue(), vertexBuffer_, 0, vertices, sizeof(vertices));

        // Uniform buffer - large enough for all cubes with proper alignment
        WGPUBufferDescriptor ubDesc = {};
        ubDesc.size = kMaxCubes * kUniformAlignment;
        ubDesc.usage = WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst;
        uniformBuffer_ = wgpuDeviceCreateBuffer(device, &ubDesc);

        // Bind group - size is per-cube uniform size (64 bytes for mat4x4)
        WGPUBindGroupEntry bgEntry = {};
        bgEntry.binding = 0;
        bgEntry.buffer = uniformBuffer_;
        bgEntry.size = 64;  // Size of one uniform struct

        WGPUBindGroupDescriptor bgDesc = {};
        bgDesc.layout = bindGroupLayout_;
        bgDesc.entryCount = 1;
        bgDesc.entries = &bgEntry;
        bindGroup_ = wgpuDeviceCreateBindGroup(device, &bgDesc);
    }
};
