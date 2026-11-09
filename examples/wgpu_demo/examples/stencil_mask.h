#pragma once

#include "../example.h"
#include <imgui.h>
#include <webgpu/webgpu.h>
#include <cmath>
#include <cstring>

// Stencil Mask Example
// Demonstrates:
// - Stencil buffer usage
// - Writing to stencil in one pass
// - Using stencil test in subsequent pass
// - Creating masked regions
// - MSAA support

class StencilMaskExample : public Example {
public:
    explicit StencilMaskExample(mgfx::Context& ctx) : ctx_(ctx), window_(ctx.windows()[0]) {
        createResources();
        createPipelines();
    }

    ~StencilMaskExample() override {
        releaseBlitResources();
        releasePipelines();
        releaseOffscreenResources();
        if (uniformBuffer_) wgpuBufferRelease(uniformBuffer_);
        if (vertexBuffer_) wgpuBufferRelease(vertexBuffer_);
    }

    const char* name() const override { return "Stencil Mask"; }
    const char* description() const override {
        return "Uses stencil buffer to create a mask. Content outside the mask is not drawn.";
    }

    void onUpdate(float dt) override {
        time_ += dt;

        // Check if MSAA setting or window size changed
        uint32_t w = static_cast<uint32_t>(window_->pixelWidth());
        uint32_t h = static_cast<uint32_t>(window_->pixelHeight());
        if (pendingSampleCount_ != sampleCount_ || w != textureWidth_ || h != textureHeight_) {
            sampleCount_ = pendingSampleCount_;
            recreateForMSAA();
        }
    }

    void onRender(WGPURenderPassEncoder encoder) override {
        renderOffscreen();

        // Blit to screen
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
#endif
    }

private:
    mgfx::Context& ctx_;
    mgfx::Window* window_;

    float time_ = 0.0f;
    uint32_t sampleCount_ = 4;
    uint32_t pendingSampleCount_ = 4;
    uint32_t textureWidth_ = 0;
    uint32_t textureHeight_ = 0;

    WGPUBuffer vertexBuffer_ = nullptr;
    WGPUBuffer uniformBuffer_ = nullptr;

    // MSAA textures (only when sampleCount > 1)
    WGPUTexture msaaTexture_ = nullptr;
    WGPUTextureView msaaTextureView_ = nullptr;
    WGPUTexture msaaDepthStencilTexture_ = nullptr;
    WGPUTextureView msaaDepthStencilView_ = nullptr;

    // Resolve target / non-MSAA textures
    WGPUTexture colorTexture_ = nullptr;
    WGPUTextureView colorTextureView_ = nullptr;
    WGPUTexture depthStencilTexture_ = nullptr;
    WGPUTextureView depthStencilView_ = nullptr;

    WGPUSampler sampler_ = nullptr;

    WGPURenderPipeline maskPipeline_ = nullptr;  // Writes stencil
    WGPURenderPipeline scenePipeline_ = nullptr; // Uses stencil test
    WGPURenderPipeline blitPipeline_ = nullptr;
    WGPUBindGroupLayout blitBindGroupLayout_ = nullptr;
    WGPUBindGroup sceneBindGroup_ = nullptr;
    WGPUBindGroup blitBindGroup_ = nullptr;

    void releaseOffscreenResources() {
        if (msaaTextureView_) { wgpuTextureViewRelease(msaaTextureView_); msaaTextureView_ = nullptr; }
        if (msaaTexture_) { wgpuTextureRelease(msaaTexture_); msaaTexture_ = nullptr; }
        if (msaaDepthStencilView_) { wgpuTextureViewRelease(msaaDepthStencilView_); msaaDepthStencilView_ = nullptr; }
        if (msaaDepthStencilTexture_) { wgpuTextureRelease(msaaDepthStencilTexture_); msaaDepthStencilTexture_ = nullptr; }
        if (colorTextureView_) { wgpuTextureViewRelease(colorTextureView_); colorTextureView_ = nullptr; }
        if (colorTexture_) { wgpuTextureRelease(colorTexture_); colorTexture_ = nullptr; }
        if (depthStencilView_) { wgpuTextureViewRelease(depthStencilView_); depthStencilView_ = nullptr; }
        if (depthStencilTexture_) { wgpuTextureRelease(depthStencilTexture_); depthStencilTexture_ = nullptr; }
        if (sampler_) { wgpuSamplerRelease(sampler_); sampler_ = nullptr; }
    }

    void releasePipelines() {
        if (maskPipeline_) { wgpuRenderPipelineRelease(maskPipeline_); maskPipeline_ = nullptr; }
        if (scenePipeline_) { wgpuRenderPipelineRelease(scenePipeline_); scenePipeline_ = nullptr; }
        if (sceneBindGroup_) { wgpuBindGroupRelease(sceneBindGroup_); sceneBindGroup_ = nullptr; }
    }

    void releaseBlitResources() {
        if (blitBindGroup_) { wgpuBindGroupRelease(blitBindGroup_); blitBindGroup_ = nullptr; }
        if (blitBindGroupLayout_) { wgpuBindGroupLayoutRelease(blitBindGroupLayout_); blitBindGroupLayout_ = nullptr; }
        if (blitPipeline_) { wgpuRenderPipelineRelease(blitPipeline_); blitPipeline_ = nullptr; }
    }

    void recreateForMSAA() {
        releaseBlitResources();
        releasePipelines();
        releaseOffscreenResources();
        createResources();
        createPipelines();
    }

    void renderOffscreen() {
        WGPUDevice device = ctx_.device();

        // Update uniforms
        struct Uniforms {
            float time;
            float width;
            float height;
            float padding;
        } uniforms = {time_, static_cast<float>(textureWidth_), static_cast<float>(textureHeight_), 0};
        wgpuQueueWriteBuffer(ctx_.queue(), uniformBuffer_, 0, &uniforms, sizeof(uniforms));

        WGPUCommandEncoder commandEncoder = wgpuDeviceCreateCommandEncoder(device, nullptr);

        WGPURenderPassColorAttachment colorAttachment = {};
        colorAttachment.depthSlice = WGPU_DEPTH_SLICE_UNDEFINED;
        colorAttachment.loadOp = WGPULoadOp_Clear;
        colorAttachment.clearValue = {0.1f, 0.1f, 0.15f, 1.0f};

        WGPURenderPassDepthStencilAttachment depthStencilAttachment = {};
        depthStencilAttachment.depthLoadOp = WGPULoadOp_Clear;
        depthStencilAttachment.depthStoreOp = WGPUStoreOp_Store;
        depthStencilAttachment.depthClearValue = 1.0f;
        depthStencilAttachment.stencilLoadOp = WGPULoadOp_Clear;
        depthStencilAttachment.stencilStoreOp = WGPUStoreOp_Store;
        depthStencilAttachment.stencilClearValue = 0;

        if (sampleCount_ > 1) {
            colorAttachment.view = msaaTextureView_;
            colorAttachment.resolveTarget = colorTextureView_;
            colorAttachment.storeOp = WGPUStoreOp_Discard;
            depthStencilAttachment.view = msaaDepthStencilView_;
        } else {
            colorAttachment.view = colorTextureView_;
            colorAttachment.storeOp = WGPUStoreOp_Store;
            depthStencilAttachment.view = depthStencilView_;
        }

        WGPURenderPassDescriptor passDesc = {};
        passDesc.colorAttachmentCount = 1;
        passDesc.colorAttachments = &colorAttachment;
        passDesc.depthStencilAttachment = &depthStencilAttachment;

        WGPURenderPassEncoder pass = wgpuCommandEncoderBeginRenderPass(commandEncoder, &passDesc);
        setSquareViewport(pass, textureWidth_, textureHeight_);  // keep 1:1 aspect for NDC geometry

        // Pass 1: Draw mask shape (star) - writes 1 to stencil
        wgpuRenderPassEncoderSetPipeline(pass, maskPipeline_);
        wgpuRenderPassEncoderSetStencilReference(pass, 1);
        wgpuRenderPassEncoderSetVertexBuffer(pass, 0, vertexBuffer_, 0, kMaskVertexSize);
        wgpuRenderPassEncoderDraw(pass, kMaskVertexCount, 1, 0, 0);

        // Pass 2: Draw scene - only where stencil == 1
        wgpuRenderPassEncoderSetPipeline(pass, scenePipeline_);
        wgpuRenderPassEncoderSetBindGroup(pass, 0, sceneBindGroup_, 0, nullptr);
        wgpuRenderPassEncoderSetStencilReference(pass, 1);
        wgpuRenderPassEncoderSetVertexBuffer(pass, 0, vertexBuffer_, kMaskVertexSize, kSceneVertexSize);
        wgpuRenderPassEncoderDraw(pass, 6, 1, 0, 0);

        wgpuRenderPassEncoderEnd(pass);
        wgpuRenderPassEncoderRelease(pass);

        WGPUCommandBuffer commands = wgpuCommandEncoderFinish(commandEncoder, nullptr);
        wgpuQueueSubmit(ctx_.queue(), 1, &commands);
        wgpuCommandBufferRelease(commands);
        wgpuCommandEncoderRelease(commandEncoder);
    }

    // Star mask: 10 triangles (5-pointed star)
    static constexpr uint32_t kMaskVertexCount = 30;  // 10 triangles * 3 verts
    static constexpr size_t kMaskVertexSize = kMaskVertexCount * 2 * sizeof(float);
    // Scene quad: 2 triangles
    static constexpr size_t kSceneVertexSize = 6 * 2 * sizeof(float);

    void createResources() {
        WGPUDevice device = ctx_.device();

        // Create star mask vertices (only on first call)
        if (!vertexBuffer_) {
            float maskVertices[kMaskVertexCount * 2];
            createStarVertices(maskVertices, 0.0f, 0.0f, 0.7f, 0.3f, 5);

            // Scene quad (full screen)
            float sceneVertices[] = {
                -1.0f, -1.0f,
                 1.0f, -1.0f,
                 1.0f,  1.0f,
                -1.0f, -1.0f,
                 1.0f,  1.0f,
                -1.0f,  1.0f,
            };

            // Create vertex buffer
            WGPUBufferDescriptor bufferDesc = {};
            bufferDesc.size = kMaskVertexSize + kSceneVertexSize;
            bufferDesc.usage = WGPUBufferUsage_Vertex | WGPUBufferUsage_CopyDst;
            vertexBuffer_ = wgpuDeviceCreateBuffer(device, &bufferDesc);
            wgpuQueueWriteBuffer(ctx_.queue(), vertexBuffer_, 0, maskVertices, kMaskVertexSize);
            wgpuQueueWriteBuffer(ctx_.queue(), vertexBuffer_, kMaskVertexSize, sceneVertices, sizeof(sceneVertices));

            // Uniform buffer
            WGPUBufferDescriptor uniformDesc = {};
            uniformDesc.size = 16;
            uniformDesc.usage = WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst;
            uniformBuffer_ = wgpuDeviceCreateBuffer(device, &uniformDesc);
        }

        // Update texture dimensions from window
        textureWidth_ = static_cast<uint32_t>(window_->pixelWidth());
        textureHeight_ = static_cast<uint32_t>(window_->pixelHeight());
        if (textureWidth_ == 0) textureWidth_ = 1;
        if (textureHeight_ == 0) textureHeight_ = 1;

        // MSAA texture (only if sampleCount > 1)
        if (sampleCount_ > 1) {
            WGPUTextureDescriptor msaaDesc = {};
            msaaDesc.size = {textureWidth_, textureHeight_, 1};
            msaaDesc.format = WGPUTextureFormat_BGRA8Unorm;
            msaaDesc.usage = WGPUTextureUsage_RenderAttachment;
            msaaDesc.dimension = WGPUTextureDimension_2D;
            msaaDesc.mipLevelCount = 1;
            msaaDesc.sampleCount = sampleCount_;
            msaaTexture_ = wgpuDeviceCreateTexture(device, &msaaDesc);

            WGPUTextureViewDescriptor msaaViewDesc = {};
            msaaViewDesc.format = WGPUTextureFormat_BGRA8Unorm;
            msaaViewDesc.dimension = WGPUTextureViewDimension_2D;
            msaaViewDesc.mipLevelCount = 1;
            msaaViewDesc.arrayLayerCount = 1;
            msaaTextureView_ = wgpuTextureCreateView(msaaTexture_, &msaaViewDesc);

            // MSAA depth-stencil texture
            WGPUTextureDescriptor msaaDepthDesc = {};
            msaaDepthDesc.size = {textureWidth_, textureHeight_, 1};
            msaaDepthDesc.format = WGPUTextureFormat_Depth24PlusStencil8;
            msaaDepthDesc.usage = WGPUTextureUsage_RenderAttachment;
            msaaDepthDesc.dimension = WGPUTextureDimension_2D;
            msaaDepthDesc.mipLevelCount = 1;
            msaaDepthDesc.sampleCount = sampleCount_;
            msaaDepthStencilTexture_ = wgpuDeviceCreateTexture(device, &msaaDepthDesc);

            WGPUTextureViewDescriptor msaaDepthViewDesc = {};
            msaaDepthViewDesc.format = WGPUTextureFormat_Depth24PlusStencil8;
            msaaDepthViewDesc.dimension = WGPUTextureViewDimension_2D;
            msaaDepthViewDesc.mipLevelCount = 1;
            msaaDepthViewDesc.arrayLayerCount = 1;
            msaaDepthStencilView_ = wgpuTextureCreateView(msaaDepthStencilTexture_, &msaaDepthViewDesc);
        }

        // Color texture (resolve target)
        WGPUTextureDescriptor colorTexDesc = {};
        colorTexDesc.size = {textureWidth_, textureHeight_, 1};
        colorTexDesc.format = WGPUTextureFormat_BGRA8Unorm;
        colorTexDesc.usage = WGPUTextureUsage_RenderAttachment | WGPUTextureUsage_TextureBinding;
        colorTexDesc.dimension = WGPUTextureDimension_2D;
        colorTexDesc.mipLevelCount = 1;
        colorTexDesc.sampleCount = 1;
        colorTexture_ = wgpuDeviceCreateTexture(device, &colorTexDesc);

        WGPUTextureViewDescriptor colorViewDesc = {};
        colorViewDesc.format = WGPUTextureFormat_BGRA8Unorm;
        colorViewDesc.dimension = WGPUTextureViewDimension_2D;
        colorViewDesc.mipLevelCount = 1;
        colorViewDesc.arrayLayerCount = 1;
        colorTextureView_ = wgpuTextureCreateView(colorTexture_, &colorViewDesc);

        // Depth-stencil texture (for non-MSAA mode)
        if (sampleCount_ == 1) {
            WGPUTextureDescriptor depthStencilDesc = {};
            depthStencilDesc.size = {textureWidth_, textureHeight_, 1};
            depthStencilDesc.format = WGPUTextureFormat_Depth24PlusStencil8;
            depthStencilDesc.usage = WGPUTextureUsage_RenderAttachment;
            depthStencilDesc.dimension = WGPUTextureDimension_2D;
            depthStencilDesc.mipLevelCount = 1;
            depthStencilDesc.sampleCount = 1;
            depthStencilTexture_ = wgpuDeviceCreateTexture(device, &depthStencilDesc);

            WGPUTextureViewDescriptor depthStencilViewDesc = {};
            depthStencilViewDesc.format = WGPUTextureFormat_Depth24PlusStencil8;
            depthStencilViewDesc.dimension = WGPUTextureViewDimension_2D;
            depthStencilViewDesc.mipLevelCount = 1;
            depthStencilViewDesc.arrayLayerCount = 1;
            depthStencilView_ = wgpuTextureCreateView(depthStencilTexture_, &depthStencilViewDesc);
        }

        // Sampler
        WGPUSamplerDescriptor samplerDesc = {};
        samplerDesc.addressModeU = WGPUAddressMode_ClampToEdge;
        samplerDesc.addressModeV = WGPUAddressMode_ClampToEdge;
        samplerDesc.magFilter = WGPUFilterMode_Linear;
        samplerDesc.minFilter = WGPUFilterMode_Linear;
        samplerDesc.maxAnisotropy = 1;
        sampler_ = wgpuDeviceCreateSampler(device, &samplerDesc);
    }

    void createStarVertices(float* out, float cx, float cy, float outerR, float innerR, int points) {
        // Create a 5-pointed star as triangles from center
        int idx = 0;
        float angleStep = 3.14159f / static_cast<float>(points);

        for (int i = 0; i < points * 2; i++) {
            float angle1 = static_cast<float>(i) * angleStep + 3.14159f / 2;
            float angle2 = static_cast<float>(i + 1) * angleStep + 3.14159f / 2;

            float r1 = (i % 2 == 0) ? outerR : innerR;
            float r2 = ((i + 1) % 2 == 0) ? outerR : innerR;

            // Triangle from center to edge
            out[idx++] = cx;
            out[idx++] = cy;
            out[idx++] = cx + std::cos(angle1) * r1;
            out[idx++] = cy + std::sin(angle1) * r1;
            out[idx++] = cx + std::cos(angle2) * r2;
            out[idx++] = cy + std::sin(angle2) * r2;
        }
    }

    void createPipelines() {
        WGPUDevice device = ctx_.device();

        // Mask shader - just writes to stencil (color write is disabled in pipeline)
        const char* maskShaderSource = R"(
@vertex
fn vs_main(@location(0) position: vec2f) -> @builtin(position) vec4f {
    return vec4f(position, 0.0, 1.0);
}

@fragment
fn fs_main() -> @location(0) vec4f {
    // Color write is disabled, just return dummy value for stencil write
    return vec4f(0.0, 0.0, 0.0, 0.0);
}
)";

        WGPUShaderSourceWGSL maskWgslSource = {};
        maskWgslSource.chain.sType = WGPUSType_ShaderSourceWGSL;
        maskWgslSource.code = toStringView(maskShaderSource);

        WGPUShaderModuleDescriptor maskShaderDesc = {};
        maskShaderDesc.nextInChain = &maskWgslSource.chain;
        WGPUShaderModule maskShaderModule = wgpuDeviceCreateShaderModule(device, &maskShaderDesc);

        // Scene shader - animated pattern
        const char* sceneShaderSource = R"(
struct Uniforms {
    time: f32,
    width: f32,
    height: f32,
    padding: f32,
}

@group(0) @binding(0) var<uniform> uniforms: Uniforms;

@vertex
fn vs_main(@location(0) position: vec2f) -> @builtin(position) vec4f {
    return vec4f(position, 0.0, 1.0);
}

@fragment
fn fs_main(@builtin(position) fragCoord: vec4f) -> @location(0) vec4f {
    let uv = fragCoord.xy / vec2f(uniforms.width, uniforms.height);
    let t = uniforms.time;

    // Create animated pattern
    let pattern1 = sin(uv.x * 10.0 + t * 2.0) * sin(uv.y * 10.0 + t * 1.5);
    let pattern2 = sin(uv.x * 15.0 - t * 1.0) * cos(uv.y * 15.0 + t * 2.5);

    let r = 0.5 + 0.5 * pattern1;
    let g = 0.5 + 0.5 * pattern2;
    let b = 0.5 + 0.5 * sin(t + uv.x * 5.0 + uv.y * 5.0);

    return vec4f(r, g, b, 1.0);
}
)";

        WGPUShaderSourceWGSL sceneWgslSource = {};
        sceneWgslSource.chain.sType = WGPUSType_ShaderSourceWGSL;
        sceneWgslSource.code = toStringView(sceneShaderSource);

        WGPUShaderModuleDescriptor sceneShaderDesc = {};
        sceneShaderDesc.nextInChain = &sceneWgslSource.chain;
        WGPUShaderModule sceneShaderModule = wgpuDeviceCreateShaderModule(device, &sceneShaderDesc);

        // Vertex layout
        WGPUVertexAttribute vertexAttr = {};
        vertexAttr.format = WGPUVertexFormat_Float32x2;
        vertexAttr.offset = 0;
        vertexAttr.shaderLocation = 0;

        WGPUVertexBufferLayout vertexLayout = {};
        vertexLayout.arrayStride = 8;
        vertexLayout.stepMode = WGPUVertexStepMode_Vertex;
        vertexLayout.attributeCount = 1;
        vertexLayout.attributes = &vertexAttr;

        // Mask pipeline - writes to stencil, doesn't write color
        {
            WGPUColorTargetState colorTarget = {};
            colorTarget.format = WGPUTextureFormat_BGRA8Unorm;
            colorTarget.writeMask = 0;  // No color write

            WGPUFragmentState fragment = {};
            fragment.module = maskShaderModule;
            fragment.entryPoint = toStringView("fs_main");
            fragment.targetCount = 1;
            fragment.targets = &colorTarget;

            // Stencil state - always pass, replace with reference value
            WGPUStencilFaceState stencilFace = {};
            stencilFace.compare = WGPUCompareFunction_Always;
            stencilFace.failOp = WGPUStencilOperation_Keep;
            stencilFace.depthFailOp = WGPUStencilOperation_Keep;
            stencilFace.passOp = WGPUStencilOperation_Replace;

            WGPUDepthStencilState depthStencil = {};
            depthStencil.format = WGPUTextureFormat_Depth24PlusStencil8;
            depthStencil.depthWriteEnabled = WGPUOptionalBool_False;
            depthStencil.depthCompare = WGPUCompareFunction_Always;
            depthStencil.stencilFront = stencilFace;
            depthStencil.stencilBack = stencilFace;
            depthStencil.stencilReadMask = 0xFF;
            depthStencil.stencilWriteMask = 0xFF;

            WGPURenderPipelineDescriptor pipelineDesc = {};
            pipelineDesc.vertex.module = maskShaderModule;
            pipelineDesc.vertex.entryPoint = toStringView("vs_main");
            pipelineDesc.vertex.bufferCount = 1;
            pipelineDesc.vertex.buffers = &vertexLayout;
            pipelineDesc.primitive.topology = WGPUPrimitiveTopology_TriangleList;
            pipelineDesc.fragment = &fragment;
            pipelineDesc.depthStencil = &depthStencil;
            pipelineDesc.multisample.count = sampleCount_;
            pipelineDesc.multisample.mask = ~0u;

            maskPipeline_ = wgpuDeviceCreateRenderPipeline(device, &pipelineDesc);
        }

        // Scene pipeline - tests stencil, draws where stencil == 1
        {
            // Bind group layout for uniforms
            WGPUBindGroupLayoutEntry layoutEntry = {};
            layoutEntry.binding = 0;
            layoutEntry.visibility = WGPUShaderStage_Fragment;
            layoutEntry.buffer.type = WGPUBufferBindingType_Uniform;

            WGPUBindGroupLayoutDescriptor layoutDesc = {};
            layoutDesc.entryCount = 1;
            layoutDesc.entries = &layoutEntry;
            WGPUBindGroupLayout bindGroupLayout = wgpuDeviceCreateBindGroupLayout(device, &layoutDesc);

            WGPUPipelineLayoutDescriptor pipelineLayoutDesc = {};
            pipelineLayoutDesc.bindGroupLayoutCount = 1;
            pipelineLayoutDesc.bindGroupLayouts = &bindGroupLayout;
            WGPUPipelineLayout pipelineLayout = wgpuDeviceCreatePipelineLayout(device, &pipelineLayoutDesc);

            WGPUColorTargetState colorTarget = {};
            colorTarget.format = WGPUTextureFormat_BGRA8Unorm;
            colorTarget.writeMask = WGPUColorWriteMask_All;

            WGPUFragmentState fragment = {};
            fragment.module = sceneShaderModule;
            fragment.entryPoint = toStringView("fs_main");
            fragment.targetCount = 1;
            fragment.targets = &colorTarget;

            // Stencil state - only draw where stencil equals reference (1)
            WGPUStencilFaceState stencilFace = {};
            stencilFace.compare = WGPUCompareFunction_Equal;
            stencilFace.failOp = WGPUStencilOperation_Keep;
            stencilFace.depthFailOp = WGPUStencilOperation_Keep;
            stencilFace.passOp = WGPUStencilOperation_Keep;

            WGPUDepthStencilState depthStencil = {};
            depthStencil.format = WGPUTextureFormat_Depth24PlusStencil8;
            depthStencil.depthWriteEnabled = WGPUOptionalBool_False;
            depthStencil.depthCompare = WGPUCompareFunction_Always;
            depthStencil.stencilFront = stencilFace;
            depthStencil.stencilBack = stencilFace;
            depthStencil.stencilReadMask = 0xFF;
            depthStencil.stencilWriteMask = 0x00;

            WGPURenderPipelineDescriptor pipelineDesc = {};
            pipelineDesc.layout = pipelineLayout;
            pipelineDesc.vertex.module = sceneShaderModule;
            pipelineDesc.vertex.entryPoint = toStringView("vs_main");
            pipelineDesc.vertex.bufferCount = 1;
            pipelineDesc.vertex.buffers = &vertexLayout;
            pipelineDesc.primitive.topology = WGPUPrimitiveTopology_TriangleList;
            pipelineDesc.fragment = &fragment;
            pipelineDesc.depthStencil = &depthStencil;
            pipelineDesc.multisample.count = sampleCount_;
            pipelineDesc.multisample.mask = ~0u;

            scenePipeline_ = wgpuDeviceCreateRenderPipeline(device, &pipelineDesc);

            // Create bind group
            WGPUBindGroupEntry bindEntry = {};
            bindEntry.binding = 0;
            bindEntry.buffer = uniformBuffer_;
            bindEntry.size = 16;

            WGPUBindGroupDescriptor bindGroupDesc = {};
            bindGroupDesc.layout = bindGroupLayout;
            bindGroupDesc.entryCount = 1;
            bindGroupDesc.entries = &bindEntry;
            sceneBindGroup_ = wgpuDeviceCreateBindGroup(device, &bindGroupDesc);

            wgpuBindGroupLayoutRelease(bindGroupLayout);
            wgpuPipelineLayoutRelease(pipelineLayout);
        }

        // Blit pipeline
        const char* blitShaderSource = R"(
struct VertexOutput {
    @builtin(position) position: vec4f,
    @location(0) uv: vec2f,
}

@vertex
fn vs_main(@builtin(vertex_index) vertexIndex: u32) -> VertexOutput {
    var pos = array<vec2f, 6>(
        vec2f(-1.0, -1.0), vec2f(1.0, -1.0), vec2f(1.0, 1.0),
        vec2f(-1.0, -1.0), vec2f(1.0, 1.0), vec2f(-1.0, 1.0)
    );
    var uv = array<vec2f, 6>(
        vec2f(0.0, 1.0), vec2f(1.0, 1.0), vec2f(1.0, 0.0),
        vec2f(0.0, 1.0), vec2f(1.0, 0.0), vec2f(0.0, 0.0)
    );
    var out: VertexOutput;
    out.position = vec4f(pos[vertexIndex], 0.0, 1.0);
    out.uv = uv[vertexIndex];
    return out;
}

@group(0) @binding(0) var blitTexture: texture_2d<f32>;
@group(0) @binding(1) var blitSampler: sampler;

@fragment
fn fs_main(@location(0) uv: vec2f) -> @location(0) vec4f {
    return textureSample(blitTexture, blitSampler, uv);
}
)";

        WGPUShaderSourceWGSL blitWgslSource = {};
        blitWgslSource.chain.sType = WGPUSType_ShaderSourceWGSL;
        blitWgslSource.code = toStringView(blitShaderSource);

        WGPUShaderModuleDescriptor blitShaderDesc = {};
        blitShaderDesc.nextInChain = &blitWgslSource.chain;
        WGPUShaderModule blitShaderModule = wgpuDeviceCreateShaderModule(device, &blitShaderDesc);

        // Blit bind group layout
        WGPUBindGroupLayoutEntry blitLayoutEntries[2] = {};
        blitLayoutEntries[0].binding = 0;
        blitLayoutEntries[0].visibility = WGPUShaderStage_Fragment;
        blitLayoutEntries[0].texture.sampleType = WGPUTextureSampleType_Float;
        blitLayoutEntries[0].texture.viewDimension = WGPUTextureViewDimension_2D;

        blitLayoutEntries[1].binding = 1;
        blitLayoutEntries[1].visibility = WGPUShaderStage_Fragment;
        blitLayoutEntries[1].sampler.type = WGPUSamplerBindingType_Filtering;

        WGPUBindGroupLayoutDescriptor blitLayoutDesc = {};
        blitLayoutDesc.entryCount = 2;
        blitLayoutDesc.entries = blitLayoutEntries;
        blitBindGroupLayout_ = wgpuDeviceCreateBindGroupLayout(device, &blitLayoutDesc);

        WGPUPipelineLayoutDescriptor blitPipelineLayoutDesc = {};
        blitPipelineLayoutDesc.bindGroupLayoutCount = 1;
        blitPipelineLayoutDesc.bindGroupLayouts = &blitBindGroupLayout_;
        WGPUPipelineLayout blitPipelineLayout = wgpuDeviceCreatePipelineLayout(device, &blitPipelineLayoutDesc);

        WGPUColorTargetState blitColorTarget = {};
        blitColorTarget.format = window_->surfaceFormat();
        blitColorTarget.writeMask = WGPUColorWriteMask_All;

        WGPUFragmentState blitFragment = {};
        blitFragment.module = blitShaderModule;
        blitFragment.entryPoint = toStringView("fs_main");
        blitFragment.targetCount = 1;
        blitFragment.targets = &blitColorTarget;

        WGPURenderPipelineDescriptor blitPipelineDesc = {};
        blitPipelineDesc.layout = blitPipelineLayout;
        blitPipelineDesc.vertex.module = blitShaderModule;
        blitPipelineDesc.vertex.entryPoint = toStringView("vs_main");
        blitPipelineDesc.primitive.topology = WGPUPrimitiveTopology_TriangleList;
        blitPipelineDesc.fragment = &blitFragment;
        blitPipelineDesc.multisample.count = 1;
        blitPipelineDesc.multisample.mask = ~0u;

        blitPipeline_ = wgpuDeviceCreateRenderPipeline(device, &blitPipelineDesc);

        // Blit bind group
        WGPUBindGroupEntry blitBindEntries[2] = {};
        blitBindEntries[0].binding = 0;
        blitBindEntries[0].textureView = colorTextureView_;

        blitBindEntries[1].binding = 1;
        blitBindEntries[1].sampler = sampler_;

        WGPUBindGroupDescriptor blitBindGroupDesc = {};
        blitBindGroupDesc.layout = blitBindGroupLayout_;
        blitBindGroupDesc.entryCount = 2;
        blitBindGroupDesc.entries = blitBindEntries;
        blitBindGroup_ = wgpuDeviceCreateBindGroup(device, &blitBindGroupDesc);

        wgpuPipelineLayoutRelease(blitPipelineLayout);
        wgpuShaderModuleRelease(blitShaderModule);
        wgpuShaderModuleRelease(sceneShaderModule);
        wgpuShaderModuleRelease(maskShaderModule);
    }
};
