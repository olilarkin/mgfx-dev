#pragma once

#include "../example.h"
#include "../view_controls_2d.h"
#include <glm/glm.hpp>
#include <imgui.h>
#include <cmath>

// Textured quad example with procedural checkerboard texture
// Now with MSAA support
class TexturedQuadExample : public Example {
public:
    explicit TexturedQuadExample(mgfx::Context& ctx) : ctx_(ctx), window_(ctx.windows()[0]) {
        createTexture();
        createOffscreenResources();
        createPipeline();
        createBlitPipeline();
        createBuffers();
    }

    ~TexturedQuadExample() override {
        releaseBlitResources();
        releaseOffscreenResources();
        if (bindGroup_) wgpuBindGroupRelease(bindGroup_);
        if (bindGroupLayout_) wgpuBindGroupLayoutRelease(bindGroupLayout_);
        if (quadSampler_) wgpuSamplerRelease(quadSampler_);
        if (textureView_) wgpuTextureViewRelease(textureView_);
        if (texture_) wgpuTextureRelease(texture_);
        if (vertexBuffer_) wgpuBufferRelease(vertexBuffer_);
        if (indexBuffer_) wgpuBufferRelease(indexBuffer_);
        if (pipeline_) wgpuRenderPipelineRelease(pipeline_);
        if (shaderModule_) wgpuShaderModuleRelease(shaderModule_);
    }

    const char* name() const override { return "Textured Quad"; }

    const char* description() const override {
        return "Demonstrates texture mapping:\n"
               "- Procedural checkerboard texture\n"
               "- Texture sampling with UV coordinates\n"
               "- Index buffers for efficient rendering\n"
               "- Sampler with filtering options\n"
               "- MSAA support";
    }

    void onUpdate(float deltaTime) override {
        (void)deltaTime;

        // Check if MSAA setting or window size changed
        uint32_t w = static_cast<uint32_t>(window_->pixelWidth());
        uint32_t h = static_cast<uint32_t>(window_->pixelHeight());
        if (pendingSampleCount_ != sampleCount_ || w != textureWidth_ || h != textureHeight_) {
            sampleCount_ = pendingSampleCount_;
            recreateForMSAA();
        }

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

        ImGui::Separator();
        ImGui::Text("Texture Size: %dx%d", textureSize_, textureSize_);
        ImGui::Text("Checkerboard: %dx%d tiles", checkerSize_, checkerSize_);

        if (ImGui::SliderInt("Tile Size", &checkerSize_, 1, 16)) {
            regenerateTexture();
        }

        const char* filterModes[] = {"Nearest", "Linear"};
        if (ImGui::Combo("Filter Mode", &filterMode_, filterModes, 2)) {
            recreateQuadSampler();
        }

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
    WGPUBuffer indexBuffer_ = nullptr;
    WGPUTexture texture_ = nullptr;
    WGPUTextureView textureView_ = nullptr;
    WGPUSampler quadSampler_ = nullptr;
    WGPUBindGroupLayout bindGroupLayout_ = nullptr;
    WGPUBindGroup bindGroup_ = nullptr;

    // Offscreen resources
    WGPUTexture msaaTexture_ = nullptr;
    WGPUTextureView msaaTextureView_ = nullptr;
    WGPUTexture colorTexture_ = nullptr;
    WGPUTextureView colorTextureView_ = nullptr;
    WGPUSampler blitSampler_ = nullptr;

    // Blit resources
    WGPUShaderModule blitShader_ = nullptr;
    WGPURenderPipeline blitPipeline_ = nullptr;
    WGPUBindGroupLayout blitBindGroupLayout_ = nullptr;
    WGPUBindGroup blitBindGroup_ = nullptr;
    WGPUBuffer viewUniformBuffer_ = nullptr;

    // View controls
    ViewControls2D viewControls_;

    float clearColor_[3] = {0.1f, 0.1f, 0.15f};
    int textureSize_ = 256;
    int checkerSize_ = 8;
    int filterMode_ = 1; // 0 = nearest, 1 = linear
    uint32_t sampleCount_ = 4;
    uint32_t pendingSampleCount_ = 4;
    uint32_t textureWidth_ = 0;
    uint32_t textureHeight_ = 0;

    struct QuadVertex {
        float position[2];
        float uv[2];
    };

    void releaseOffscreenResources() {
        if (colorTextureView_) { wgpuTextureViewRelease(colorTextureView_); colorTextureView_ = nullptr; }
        if (colorTexture_) { wgpuTextureRelease(colorTexture_); colorTexture_ = nullptr; }
        if (msaaTextureView_) { wgpuTextureViewRelease(msaaTextureView_); msaaTextureView_ = nullptr; }
        if (msaaTexture_) { wgpuTextureRelease(msaaTexture_); msaaTexture_ = nullptr; }
        if (blitSampler_) { wgpuSamplerRelease(blitSampler_); blitSampler_ = nullptr; }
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

        // Sampler for blit
        WGPUSamplerDescriptor samplerDesc = {};
        samplerDesc.addressModeU = WGPUAddressMode_ClampToEdge;
        samplerDesc.addressModeV = WGPUAddressMode_ClampToEdge;
        samplerDesc.magFilter = WGPUFilterMode_Linear;
        samplerDesc.minFilter = WGPUFilterMode_Linear;
        samplerDesc.maxAnisotropy = 1;
        blitSampler_ = wgpuDeviceCreateSampler(device, &samplerDesc);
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
        wgpuRenderPassEncoderSetBindGroup(pass, 0, bindGroup_, 0, nullptr);
        wgpuRenderPassEncoderSetVertexBuffer(pass, 0, vertexBuffer_, 0, sizeof(QuadVertex) * 4);
        wgpuRenderPassEncoderSetIndexBuffer(pass, indexBuffer_, WGPUIndexFormat_Uint16, 0, 12);
        wgpuRenderPassEncoderDrawIndexed(pass, 6, 1, 0, 0, 0);

        wgpuRenderPassEncoderEnd(pass);
        wgpuRenderPassEncoderRelease(pass);

        WGPUCommandBuffer cmd = wgpuCommandEncoderFinish(encoder, nullptr);
        wgpuCommandEncoderRelease(encoder);

        wgpuQueueSubmit(ctx_.queue(), 1, &cmd);
        wgpuCommandBufferRelease(cmd);
    }

    void regenerateTexture() {
        // Generate checkerboard pattern
        std::vector<uint8_t> pixels(static_cast<size_t>(textureSize_ * textureSize_ * 4));
        // Map each texel to its tile proportionally so tiles are evenly sized
        // even when checkerSize_ doesn't divide textureSize_ (no sliver tiles)
        for (int y = 0; y < textureSize_; y++) {
            for (int x = 0; x < textureSize_; x++) {
                int tx = x * checkerSize_ / textureSize_;
                int ty = y * checkerSize_ / textureSize_;
                bool isWhite = ((tx + ty) % 2) == 0;
                size_t idx = static_cast<size_t>((y * textureSize_ + x) * 4);
                uint8_t color = isWhite ? 255 : 50;
                pixels[idx + 0] = color;
                pixels[idx + 1] = color;
                pixels[idx + 2] = color;
                pixels[idx + 3] = 255;
            }
        }

        WGPUExtent3D size = {
            static_cast<uint32_t>(textureSize_),
            static_cast<uint32_t>(textureSize_),
            1
        };
        WGPUTexelCopyBufferLayout layout = {};
        layout.bytesPerRow = static_cast<uint32_t>(textureSize_ * 4);
        layout.rowsPerImage = static_cast<uint32_t>(textureSize_);

        WGPUTexelCopyTextureInfo destInfo = {};
        destInfo.texture = texture_;

        wgpuQueueWriteTexture(ctx_.queue(), &destInfo, pixels.data(),
                               pixels.size(), &layout, &size);
    }

    void recreateQuadSampler() {
        if (quadSampler_) wgpuSamplerRelease(quadSampler_);
        if (bindGroup_) wgpuBindGroupRelease(bindGroup_);

        WGPUSamplerDescriptor samplerDesc = {};
        samplerDesc.magFilter = filterMode_ == 0 ? WGPUFilterMode_Nearest : WGPUFilterMode_Linear;
        samplerDesc.minFilter = filterMode_ == 0 ? WGPUFilterMode_Nearest : WGPUFilterMode_Linear;
        samplerDesc.mipmapFilter = WGPUMipmapFilterMode_Nearest;
        // Clamp so linear filtering at the quad border doesn't bleed in texels
        // from the opposite edge of the texture
        samplerDesc.addressModeU = WGPUAddressMode_ClampToEdge;
        samplerDesc.addressModeV = WGPUAddressMode_ClampToEdge;
        samplerDesc.addressModeW = WGPUAddressMode_ClampToEdge;
        samplerDesc.maxAnisotropy = 1;
        quadSampler_ = wgpuDeviceCreateSampler(ctx_.device(), &samplerDesc);

        // Recreate bind group with new sampler
        WGPUBindGroupEntry bgEntries[2] = {};
        bgEntries[0].binding = 0;
        bgEntries[0].textureView = textureView_;
        bgEntries[1].binding = 1;
        bgEntries[1].sampler = quadSampler_;

        WGPUBindGroupDescriptor bgDesc = {};
        bgDesc.layout = bindGroupLayout_;
        bgDesc.entryCount = 2;
        bgDesc.entries = bgEntries;
        bindGroup_ = wgpuDeviceCreateBindGroup(ctx_.device(), &bgDesc);
    }

    void createTexture() {
        WGPUDevice device = ctx_.device();

        // Create texture
        WGPUTextureDescriptor texDesc = {};
        texDesc.label = toStringView("Checkerboard Texture");
        texDesc.size = {
            static_cast<uint32_t>(textureSize_),
            static_cast<uint32_t>(textureSize_),
            1
        };
        texDesc.mipLevelCount = 1;
        texDesc.sampleCount = 1;
        texDesc.dimension = WGPUTextureDimension_2D;
        texDesc.format = WGPUTextureFormat_RGBA8Unorm;
        texDesc.usage = WGPUTextureUsage_TextureBinding | WGPUTextureUsage_CopyDst;
        texture_ = wgpuDeviceCreateTexture(device, &texDesc);

        // Create texture view
        WGPUTextureViewDescriptor viewDesc = {};
        viewDesc.format = WGPUTextureFormat_RGBA8Unorm;
        viewDesc.dimension = WGPUTextureViewDimension_2D;
        viewDesc.mipLevelCount = 1;
        viewDesc.arrayLayerCount = 1;
        textureView_ = wgpuTextureCreateView(texture_, &viewDesc);

        // Upload texture data
        regenerateTexture();
    }

    void createPipeline() {
        WGPUDevice device = ctx_.device();

        const char* shaderSource = R"(
@group(0) @binding(0) var myTexture: texture_2d<f32>;
@group(0) @binding(1) var mySampler: sampler;

struct VertexInput {
    @location(0) position: vec2f,
    @location(1) uv: vec2f,
}

struct VertexOutput {
    @builtin(position) position: vec4f,
    @location(0) uv: vec2f,
}

@vertex
fn vs_main(in: VertexInput) -> VertexOutput {
    var output: VertexOutput;
    output.position = vec4f(in.position, 0.0, 1.0);
    output.uv = in.uv;
    return output;
}

@fragment
fn fs_main(@location(0) uv: vec2f) -> @location(0) vec4f {
    return textureSample(myTexture, mySampler, uv);
}
)";

        WGPUShaderSourceWGSL wgslSource = {};
        wgslSource.chain.sType = WGPUSType_ShaderSourceWGSL;
        wgslSource.code = toStringView(shaderSource);

        WGPUShaderModuleDescriptor shaderDesc = {};
        shaderDesc.nextInChain = &wgslSource.chain;
        shaderDesc.label = toStringView("Textured Quad Shader");
        shaderModule_ = wgpuDeviceCreateShaderModule(device, &shaderDesc);

        // Bind group layout
        WGPUBindGroupLayoutEntry bglEntries[2] = {};
        bglEntries[0].binding = 0;
        bglEntries[0].visibility = WGPUShaderStage_Fragment;
        bglEntries[0].texture.sampleType = WGPUTextureSampleType_Float;
        bglEntries[0].texture.viewDimension = WGPUTextureViewDimension_2D;
        bglEntries[1].binding = 1;
        bglEntries[1].visibility = WGPUShaderStage_Fragment;
        bglEntries[1].sampler.type = WGPUSamplerBindingType_Filtering;

        WGPUBindGroupLayoutDescriptor bglDesc = {};
        bglDesc.entryCount = 2;
        bglDesc.entries = bglEntries;
        bindGroupLayout_ = wgpuDeviceCreateBindGroupLayout(device, &bglDesc);

        // Pipeline layout
        WGPUPipelineLayoutDescriptor plDesc = {};
        plDesc.bindGroupLayoutCount = 1;
        plDesc.bindGroupLayouts = &bindGroupLayout_;
        WGPUPipelineLayout pipelineLayout = wgpuDeviceCreatePipelineLayout(device, &plDesc);

        // Vertex attributes
        WGPUVertexAttribute attrs[2] = {};
        attrs[0].format = WGPUVertexFormat_Float32x2;
        attrs[0].offset = offsetof(QuadVertex, position);
        attrs[0].shaderLocation = 0;
        attrs[1].format = WGPUVertexFormat_Float32x2;
        attrs[1].offset = offsetof(QuadVertex, uv);
        attrs[1].shaderLocation = 1;

        WGPUVertexBufferLayout vertexLayout = {};
        vertexLayout.arrayStride = sizeof(QuadVertex);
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

        WGPURenderPipelineDescriptor pipelineDesc = {};
        pipelineDesc.label = toStringView("Textured Quad Pipeline");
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
        bgEntries[1].sampler = blitSampler_;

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
        static const QuadVertex vertices[] = {
            {{-0.8f, -0.8f}, {0.0f, 1.0f}},
            {{ 0.8f, -0.8f}, {1.0f, 1.0f}},
            {{ 0.8f,  0.8f}, {1.0f, 0.0f}},
            {{-0.8f,  0.8f}, {0.0f, 0.0f}},
        };

        static const uint16_t indices[] = {0, 1, 2, 0, 2, 3};

        // Vertex buffer
        WGPUBufferDescriptor vbDesc = {};
        vbDesc.size = sizeof(vertices);
        vbDesc.usage = WGPUBufferUsage_Vertex | WGPUBufferUsage_CopyDst;
        vertexBuffer_ = wgpuDeviceCreateBuffer(device, &vbDesc);
        wgpuQueueWriteBuffer(ctx_.queue(), vertexBuffer_, 0, vertices, sizeof(vertices));

        // Index buffer
        WGPUBufferDescriptor ibDesc = {};
        ibDesc.size = sizeof(indices);
        ibDesc.usage = WGPUBufferUsage_Index | WGPUBufferUsage_CopyDst;
        indexBuffer_ = wgpuDeviceCreateBuffer(device, &ibDesc);
        wgpuQueueWriteBuffer(ctx_.queue(), indexBuffer_, 0, indices, sizeof(indices));

        // Create sampler and bind group
        recreateQuadSampler();
    }
};
