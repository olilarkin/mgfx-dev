#pragma once

#include "../example.h"
#include "../view_controls_2d.h"
#include <glm/glm.hpp>
#include <imgui.h>
#include <cmath>
#include <cstring>

// Demonstrates alpha blending with multiple overlapping quads and MSAA
class BlendingExample : public Example {
public:
    explicit BlendingExample(mgfx::Context& ctx) : ctx_(ctx), window_(ctx.windows()[0]) {
        createOffscreenResources();
        createPipeline();
        createBuffers();
        createBlitPipeline();
    }

    ~BlendingExample() override {
        releaseBlitResources();
        releaseOffscreenResources();
        for (int i = 0; i < kMaxQuads; i++) {
            if (bindGroups_[i]) wgpuBindGroupRelease(bindGroups_[i]);
        }
        if (bindGroupLayout_) wgpuBindGroupLayoutRelease(bindGroupLayout_);
        if (uniformBuffer_) wgpuBufferRelease(uniformBuffer_);
        if (vertexBuffer_) wgpuBufferRelease(vertexBuffer_);
        if (pipeline_) wgpuRenderPipelineRelease(pipeline_);
        if (shaderModule_) wgpuShaderModuleRelease(shaderModule_);
    }

    const char* name() const override { return "Blending"; }

    const char* description() const override {
        return "Alpha blending demonstration:\n"
               "- Multiple overlapping colored quads\n"
               "- Adjustable alpha transparency\n"
               "- Source-over blend mode\n"
               "- Animated rotation\n"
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
        updateAllUniforms();
        renderOffscreen();
    }

    void onRender(WGPURenderPassEncoder encoder) override {
        // Update view uniforms
        struct { float offsetX, offsetY, scale, padding; } viewData;
        glm::vec2 offset = viewControls_.getOffset();
        viewData.offsetX = offset.x;
        viewData.offsetY = offset.y;
        viewData.scale = viewControls_.getScale();
        viewData.padding = 0.0f;
        wgpuQueueWriteBuffer(ctx_.queue(), viewUniformBuffer_, 0, &viewData, sizeof(viewData));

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

        ImGui::SliderFloat("Alpha", &alpha_, 0.0f, 1.0f);
        ImGui::SliderFloat("Rotation Speed", &rotationSpeed_, 0.0f, 3.0f);
        ImGui::SliderInt("Quad Count", &quadCount_, 2, kMaxQuads);
        ImGui::SliderFloat("Spread", &spread_, 0.1f, 0.5f);

        ImGui::Separator();
        ImGui::ColorEdit3("Background", clearColor_);

        ImGui::Separator();
        ImGui::Text("View: Drag=Pan, Scroll=Zoom");
        if (ImGui::Button("Reset View")) viewControls_.reset();
        ImGui::Text("Zoom: %.2fx", viewControls_.zoom());
#endif
    }

    bool onEvent(const mgfx::Event& event) override {
        return viewControls_.onEvent(event,
            static_cast<float>(window_->width()),
            static_cast<float>(window_->height()));
    }

private:
    mgfx::Context& ctx_;
    mgfx::Window* window_;
    WGPUShaderModule shaderModule_ = nullptr;
    WGPURenderPipeline pipeline_ = nullptr;
    WGPUBuffer vertexBuffer_ = nullptr;
    WGPUBuffer uniformBuffer_ = nullptr;
    WGPUBindGroupLayout bindGroupLayout_ = nullptr;

    static constexpr int kMaxQuads = 8;
    static constexpr uint32_t kUniformStride = 256;
    WGPUBindGroup bindGroups_[kMaxQuads] = {};

    // Offscreen resources
    WGPUTexture msaaTexture_ = nullptr;
    WGPUTextureView msaaTextureView_ = nullptr;
    WGPUTexture colorTexture_ = nullptr;
    WGPUTextureView colorTextureView_ = nullptr;
    WGPUSampler sampler_ = nullptr;

    // Blit resources
    WGPUShaderModule blitShader_ = nullptr;
    WGPURenderPipeline blitPipeline_ = nullptr;
    WGPUBindGroupLayout blitBindGroupLayout_ = nullptr;
    WGPUBindGroup blitBindGroup_ = nullptr;
    WGPUBuffer viewUniformBuffer_ = nullptr;

    // View controls
    ViewControls2D viewControls_;

    float clearColor_[3] = {0.1f, 0.1f, 0.15f};
    float time_ = 0.0f;
    float alpha_ = 0.5f;
    float rotationSpeed_ = 0.5f;
    float spread_ = 0.3f;
    int quadCount_ = 4;

    uint32_t sampleCount_ = 4;
    uint32_t pendingSampleCount_ = 4;
    uint32_t textureWidth_ = 0;
    uint32_t textureHeight_ = 0;

    struct Vertex {
        float position[2];
    };

    struct Uniforms {
        float color[4];
        float offset[2];
        float scale;
        float rotation;
    };

    void releaseOffscreenResources() {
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
        if (viewUniformBuffer_) { wgpuBufferRelease(viewUniformBuffer_); viewUniformBuffer_ = nullptr; }
    }

    void recreateForMSAA() {
        releaseBlitResources();
        releaseOffscreenResources();
        if (pipeline_) { wgpuRenderPipelineRelease(pipeline_); pipeline_ = nullptr; }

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

        // Sampler
        WGPUSamplerDescriptor samplerDesc = {};
        samplerDesc.addressModeU = WGPUAddressMode_ClampToEdge;
        samplerDesc.addressModeV = WGPUAddressMode_ClampToEdge;
        samplerDesc.magFilter = WGPUFilterMode_Linear;
        samplerDesc.minFilter = WGPUFilterMode_Linear;
        samplerDesc.maxAnisotropy = 1;
        sampler_ = wgpuDeviceCreateSampler(device, &samplerDesc);
    }

    void renderOffscreen() {
        WGPURenderPassColorAttachment colorAttachment = {};
        colorAttachment.depthSlice = WGPU_DEPTH_SLICE_UNDEFINED;
        colorAttachment.loadOp = WGPULoadOp_Clear;
        colorAttachment.clearValue = {clearColor_[0], clearColor_[1], clearColor_[2], 1.0f};

        if (sampleCount_ > 1) {
            colorAttachment.view = msaaTextureView_;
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
        setSquareViewport(pass, textureWidth_, textureHeight_);  // keep 1:1 aspect for NDC geometry

        wgpuRenderPassEncoderSetPipeline(pass, pipeline_);
        wgpuRenderPassEncoderSetVertexBuffer(pass, 0, vertexBuffer_, 0, sizeof(Vertex) * 6);

        for (int i = 0; i < quadCount_; i++) {
            wgpuRenderPassEncoderSetBindGroup(pass, 0, bindGroups_[i], 0, nullptr);
            wgpuRenderPassEncoderDraw(pass, 6, 1, 0, 0);
        }

        wgpuRenderPassEncoderEnd(pass);
        wgpuRenderPassEncoderRelease(pass);

        WGPUCommandBuffer cmd = wgpuCommandEncoderFinish(encoder, nullptr);
        wgpuCommandEncoderRelease(encoder);

        wgpuQueueSubmit(ctx_.queue(), 1, &cmd);
        wgpuCommandBufferRelease(cmd);
    }

    void updateAllUniforms() {
        for (int i = 0; i < quadCount_; i++) {
            float angle = time_ + static_cast<float>(i) * (3.14159f * 2.0f / static_cast<float>(quadCount_));

            // Colors cycle through hue
            float hue = static_cast<float>(i) / static_cast<float>(quadCount_);
            float rgb[3] = {0.0f, 0.0f, 0.0f};
            hsvToRgb(hue, 0.8f, 1.0f, rgb);

            Uniforms uniforms;
            uniforms.color[0] = rgb[0];
            uniforms.color[1] = rgb[1];
            uniforms.color[2] = rgb[2];
            uniforms.color[3] = alpha_;
            uniforms.offset[0] = cosf(angle) * spread_;
            uniforms.offset[1] = sinf(angle) * spread_;
            uniforms.scale = 0.4f;
            uniforms.rotation = angle * 0.5f;

            wgpuQueueWriteBuffer(ctx_.queue(), uniformBuffer_,
                                 static_cast<uint64_t>(i) * kUniformStride,
                                 &uniforms, sizeof(Uniforms));
        }
    }

    void hsvToRgb(float h, float s, float v, float* rgb) {
        int idx = static_cast<int>(h * 6.0f);
        float f = h * 6.0f - static_cast<float>(idx);
        float p = v * (1.0f - s);
        float q = v * (1.0f - f * s);
        float t = v * (1.0f - (1.0f - f) * s);

        switch (idx % 6) {
            case 0: rgb[0] = v; rgb[1] = t; rgb[2] = p; break;
            case 1: rgb[0] = q; rgb[1] = v; rgb[2] = p; break;
            case 2: rgb[0] = p; rgb[1] = v; rgb[2] = t; break;
            case 3: rgb[0] = p; rgb[1] = q; rgb[2] = v; break;
            case 4: rgb[0] = t; rgb[1] = p; rgb[2] = v; break;
            case 5: rgb[0] = v; rgb[1] = p; rgb[2] = q; break;
        }
    }

    void createPipeline() {
        WGPUDevice device = ctx_.device();

        const char* shaderSource = R"(
struct Uniforms {
    color: vec4f,
    offset: vec2f,
    scale: f32,
    rotation: f32,
}

@group(0) @binding(0) var<uniform> uniforms: Uniforms;

struct VertexOutput {
    @builtin(position) position: vec4f,
}

@vertex
fn vs_main(@location(0) position: vec2f) -> VertexOutput {
    // Apply rotation
    let c = cos(uniforms.rotation);
    let s = sin(uniforms.rotation);
    let rotated = vec2f(
        position.x * c - position.y * s,
        position.x * s + position.y * c
    );

    // Apply scale and offset
    let transformed = rotated * uniforms.scale + uniforms.offset;

    var output: VertexOutput;
    output.position = vec4f(transformed, 0.0, 1.0);
    return output;
}

@fragment
fn fs_main() -> @location(0) vec4f {
    return uniforms.color;
}
)";

        WGPUShaderSourceWGSL wgslSource = {};
        wgslSource.chain.sType = WGPUSType_ShaderSourceWGSL;
        wgslSource.code = toStringView(shaderSource);

        WGPUShaderModuleDescriptor shaderDesc = {};
        shaderDesc.nextInChain = &wgslSource.chain;
        shaderDesc.label = toStringView("Blending Shader");

        if (!shaderModule_) {
            shaderModule_ = wgpuDeviceCreateShaderModule(device, &shaderDesc);
        }

        // Bind group layout
        if (!bindGroupLayout_) {
            WGPUBindGroupLayoutEntry bglEntry = {};
            bglEntry.binding = 0;
            bglEntry.visibility = WGPUShaderStage_Vertex | WGPUShaderStage_Fragment;
            bglEntry.buffer.type = WGPUBufferBindingType_Uniform;
            bglEntry.buffer.minBindingSize = sizeof(Uniforms);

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

        // Vertex attribute
        WGPUVertexAttribute attr = {};
        attr.format = WGPUVertexFormat_Float32x2;
        attr.offset = 0;
        attr.shaderLocation = 0;

        WGPUVertexBufferLayout vertexLayout = {};
        vertexLayout.arrayStride = sizeof(Vertex);
        vertexLayout.stepMode = WGPUVertexStepMode_Vertex;
        vertexLayout.attributeCount = 1;
        vertexLayout.attributes = &attr;

        // Blend state for alpha blending (source-over)
        WGPUBlendComponent colorBlend = {};
        colorBlend.operation = WGPUBlendOperation_Add;
        colorBlend.srcFactor = WGPUBlendFactor_SrcAlpha;
        colorBlend.dstFactor = WGPUBlendFactor_OneMinusSrcAlpha;

        WGPUBlendComponent alphaBlend = {};
        alphaBlend.operation = WGPUBlendOperation_Add;
        alphaBlend.srcFactor = WGPUBlendFactor_One;
        alphaBlend.dstFactor = WGPUBlendFactor_OneMinusSrcAlpha;

        WGPUBlendState blendState = {};
        blendState.color = colorBlend;
        blendState.alpha = alphaBlend;

        WGPUColorTargetState colorTarget = {};
        colorTarget.format = WGPUTextureFormat_BGRA8Unorm;
        colorTarget.blend = &blendState;
        colorTarget.writeMask = WGPUColorWriteMask_All;

        WGPUFragmentState fragmentState = {};
        fragmentState.module = shaderModule_;
        fragmentState.entryPoint = toStringView("fs_main");
        fragmentState.targetCount = 1;
        fragmentState.targets = &colorTarget;

        WGPURenderPipelineDescriptor pipelineDesc = {};
        pipelineDesc.label = toStringView("Blending Pipeline");
        pipelineDesc.layout = pipelineLayout;
        pipelineDesc.vertex.module = shaderModule_;
        pipelineDesc.vertex.entryPoint = toStringView("vs_main");
        pipelineDesc.vertex.bufferCount = 1;
        pipelineDesc.vertex.buffers = &vertexLayout;
        pipelineDesc.primitive.topology = WGPUPrimitiveTopology_TriangleList;
        pipelineDesc.primitive.frontFace = WGPUFrontFace_CCW;
        pipelineDesc.primitive.cullMode = WGPUCullMode_None;
        pipelineDesc.multisample.count = sampleCount_;
        pipelineDesc.multisample.mask = ~0u;
        pipelineDesc.fragment = &fragmentState;

        pipeline_ = wgpuDeviceCreateRenderPipeline(device, &pipelineDesc);
        wgpuPipelineLayoutRelease(pipelineLayout);
    }

    void createBlitPipeline() {
        WGPUDevice device = ctx_.device();

        // Create view uniform buffer
        WGPUBufferDescriptor bufDesc = {};
        bufDesc.size = 16;
        bufDesc.usage = WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst;
        viewUniformBuffer_ = wgpuDeviceCreateBuffer(device, &bufDesc);

        const char* blitShaderSource = R"(
@group(0) @binding(0) var blitTexture: texture_2d<f32>;
@group(0) @binding(1) var blitSampler: sampler;

struct ViewUniforms { offset: vec2f, scale: f32, }
@group(0) @binding(2) var<uniform> view: ViewUniforms;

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
    let centeredUV = uvs[vertexIndex] - 0.5;
    output.uv = centeredUV / view.scale - view.offset * 0.5 + 0.5;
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

        WGPUBindGroupLayoutEntry entries[3] = {};
        entries[0].binding = 0;
        entries[0].visibility = WGPUShaderStage_Fragment;
        entries[0].texture.sampleType = WGPUTextureSampleType_Float;
        entries[0].texture.viewDimension = WGPUTextureViewDimension_2D;

        entries[1].binding = 1;
        entries[1].visibility = WGPUShaderStage_Fragment;
        entries[1].sampler.type = WGPUSamplerBindingType_Filtering;

        entries[2].binding = 2;
        entries[2].visibility = WGPUShaderStage_Vertex;
        entries[2].buffer.type = WGPUBufferBindingType_Uniform;

        WGPUBindGroupLayoutDescriptor bglDesc = {};
        bglDesc.entryCount = 3;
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

        WGPUBindGroupEntry bgEntries[3] = {};
        bgEntries[0].binding = 0;
        bgEntries[0].textureView = colorTextureView_;

        bgEntries[1].binding = 1;
        bgEntries[1].sampler = sampler_;

        bgEntries[2].binding = 2;
        bgEntries[2].buffer = viewUniformBuffer_;
        bgEntries[2].size = 16;

        WGPUBindGroupDescriptor bgDesc = {};
        bgDesc.layout = blitBindGroupLayout_;
        bgDesc.entryCount = 3;
        bgDesc.entries = bgEntries;
        blitBindGroup_ = wgpuDeviceCreateBindGroup(device, &bgDesc);
    }

    void createBuffers() {
        WGPUDevice device = ctx_.device();

        // Quad vertices
        static const Vertex vertices[] = {
            {{-1.0f, -1.0f}},
            {{ 1.0f, -1.0f}},
            {{ 1.0f,  1.0f}},
            {{-1.0f, -1.0f}},
            {{ 1.0f,  1.0f}},
            {{-1.0f,  1.0f}},
        };

        WGPUBufferDescriptor vbDesc = {};
        vbDesc.size = sizeof(vertices);
        vbDesc.usage = WGPUBufferUsage_Vertex | WGPUBufferUsage_CopyDst;
        vertexBuffer_ = wgpuDeviceCreateBuffer(device, &vbDesc);
        wgpuQueueWriteBuffer(ctx_.queue(), vertexBuffer_, 0, vertices, sizeof(vertices));

        // Uniform buffer - sized for all quads at 256-byte alignment
        WGPUBufferDescriptor ubDesc = {};
        ubDesc.size = kMaxQuads * kUniformStride;
        ubDesc.usage = WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst;
        uniformBuffer_ = wgpuDeviceCreateBuffer(device, &ubDesc);

        // Create bind groups for each quad slot
        for (int i = 0; i < kMaxQuads; i++) {
            WGPUBindGroupEntry bgEntry = {};
            bgEntry.binding = 0;
            bgEntry.buffer = uniformBuffer_;
            bgEntry.offset = static_cast<uint64_t>(i) * kUniformStride;
            bgEntry.size = sizeof(Uniforms);

            WGPUBindGroupDescriptor bgDesc = {};
            bgDesc.layout = bindGroupLayout_;
            bgDesc.entryCount = 1;
            bgDesc.entries = &bgEntry;
            bindGroups_[i] = wgpuDeviceCreateBindGroup(device, &bgDesc);
        }

        updateAllUniforms();
    }
};
