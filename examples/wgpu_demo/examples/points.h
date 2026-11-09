#pragma once

#include "../example.h"
#include "../view_controls_2d.h"
#include <glm/glm.hpp>
#include <imgui.h>
#include <algorithm>
#include <cmath>
#include <vector>

// Points rendering example - demonstrates point primitives
// With MSAA support
class PointsExample : public Example {
public:
    explicit PointsExample(mgfx::Context& ctx) : ctx_(ctx), window_(ctx.windows()[0]) {
        createOffscreenResources();
        createPipeline();
        createBlitPipeline();
        createBuffers();
    }

    ~PointsExample() override {
        releaseBlitResources();
        releaseOffscreenResources();
        if (vertexBuffer_) wgpuBufferRelease(vertexBuffer_);
        if (pointBindGroup_) wgpuBindGroupRelease(pointBindGroup_);
        if (pointUniformBuffer_) wgpuBufferRelease(pointUniformBuffer_);
        if (pipeline_) wgpuRenderPipelineRelease(pipeline_);
        if (shaderModule_) wgpuShaderModuleRelease(shaderModule_);
    }

    const char* name() const override { return "Points"; }

    const char* description() const override {
        return "Point primitive rendering:\n"
               "- Points drawn as instanced quads (WebGPU point\n"
               "  primitives are always 1px)\n"
               "- Animated particle-like effect\n"
               "- Per-point colors\n"
               "- Simple physics simulation\n"
               "- MSAA support";
    }

    void onUpdate(float deltaTime) override {
        // Check if MSAA setting or window size changed
        uint32_t w = static_cast<uint32_t>(window_->pixelWidth());
        uint32_t h = static_cast<uint32_t>(window_->pixelHeight());
        if (pendingSampleCount_ != sampleCount_ || w != textureWidth_ || h != textureHeight_) {
            sampleCount_ = pendingSampleCount_;
            recreateForMSAA();
        }

        time_ += deltaTime;
        updatePoints();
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
        if (ImGui::SliderInt("Point Count", &pointCount_, 10, maxPoints_)) {
            updatePoints();
        }
        ImGui::SliderFloat("Point Size", &pointSize_, 1.0f, 20.0f, "%.1f px");
        ImGui::SliderFloat("Animation Speed", &animSpeed_, 0.0f, 3.0f);
        ImGui::SliderFloat("Spiral Tightness", &spiralTightness_, 0.5f, 5.0f);
        ImGui::Checkbox("Rainbow Mode", &rainbowMode_);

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
    WGPUBuffer pointUniformBuffer_ = nullptr;
    WGPUBindGroup pointBindGroup_ = nullptr;

    // Offscreen resources
    WGPUTexture msaaTexture_ = nullptr;
    WGPUTextureView msaaTextureView_ = nullptr;
    WGPUTexture colorTexture_ = nullptr;
    WGPUTextureView colorTextureView_ = nullptr;

    // Blit resources
    WGPUSampler blitSampler_ = nullptr;
    WGPUShaderModule blitShader_ = nullptr;
    WGPURenderPipeline blitPipeline_ = nullptr;
    WGPUBindGroupLayout blitBindGroupLayout_ = nullptr;
    WGPUBindGroup blitBindGroup_ = nullptr;
    WGPUBuffer viewUniformBuffer_ = nullptr;

    // View controls
    ViewControls2D viewControls_;

    float clearColor_[3] = {0.05f, 0.05f, 0.1f};
    static constexpr int maxPoints_ = 500;
    int pointCount_ = 200;
    float time_ = 0.0f;
    float animSpeed_ = 1.0f;
    float spiralTightness_ = 2.0f;
    bool rainbowMode_ = true;
    float pointSize_ = 6.0f;  // diameter in logical (point) pixels

    uint32_t sampleCount_ = 4;
    uint32_t pendingSampleCount_ = 4;
    uint32_t textureWidth_ = 0;
    uint32_t textureHeight_ = 0;

    struct PointVertex {
        float position[2];
        float color[3];
    };

    void updatePoints() {
        std::vector<PointVertex> points(static_cast<size_t>(pointCount_));

        for (int i = 0; i < pointCount_; i++) {
            float t = static_cast<float>(i) / static_cast<float>(pointCount_);

            // Spiral pattern with animation
            float angle = t * 3.14159f * 2.0f * spiralTightness_ + time_ * animSpeed_;
            float radius = t * 0.8f;

            points[static_cast<size_t>(i)].position[0] = cosf(angle) * radius;
            points[static_cast<size_t>(i)].position[1] = sinf(angle) * radius;

            // Color
            if (rainbowMode_) {
                float hue = fmodf(t + time_ * 0.2f, 1.0f);
                hsvToRgb(hue, 1.0f, 1.0f, points[static_cast<size_t>(i)].color);
            } else {
                // Fade from white to blue
                points[static_cast<size_t>(i)].color[0] = 1.0f - t * 0.8f;
                points[static_cast<size_t>(i)].color[1] = 1.0f - t * 0.6f;
                points[static_cast<size_t>(i)].color[2] = 1.0f;
            }
        }

        wgpuQueueWriteBuffer(ctx_.queue(), vertexBuffer_, 0, points.data(),
                              sizeof(PointVertex) * static_cast<size_t>(pointCount_));
    }

    void hsvToRgb(float h, float s, float v, float* rgb) {
        int i = static_cast<int>(h * 6.0f);
        float f = h * 6.0f - static_cast<float>(i);
        float p = v * (1.0f - s);
        float q = v * (1.0f - f * s);
        float t = v * (1.0f - (1.0f - f) * s);

        switch (i % 6) {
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

        // WebGPU point-list primitives are always exactly 1px, so each point is
        // drawn as an instanced quad with a circular, anti-aliased cutout.
        const char* shaderSource = R"(
struct PointUniforms {
    halfSizeNdc: f32,   // point radius in NDC units
    featherUv: f32,     // 1 pixel expressed in local quad units ([-1,1])
    _pad0: f32,
    _pad1: f32,
}
@group(0) @binding(0) var<uniform> pointUniforms: PointUniforms;

struct InstanceInput {
    @location(0) position: vec2f,
    @location(1) color: vec3f,
}

struct VertexOutput {
    @builtin(position) position: vec4f,
    @location(0) color: vec3f,
    @location(1) local: vec2f,
}

@vertex
fn vs_main(@builtin(vertex_index) vertexIndex: u32, in: InstanceInput) -> VertexOutput {
    var corners = array<vec2f, 6>(
        vec2f(-1.0, -1.0), vec2f(1.0, -1.0), vec2f(1.0, 1.0),
        vec2f(-1.0, -1.0), vec2f(1.0, 1.0), vec2f(-1.0, 1.0)
    );
    let corner = corners[vertexIndex];
    var output: VertexOutput;
    output.position = vec4f(in.position + corner * pointUniforms.halfSizeNdc, 0.0, 1.0);
    output.color = in.color;
    output.local = corner;
    return output;
}

@fragment
fn fs_main(in: VertexOutput) -> @location(0) vec4f {
    let d = length(in.local);
    let alpha = 1.0 - smoothstep(1.0 - pointUniforms.featherUv, 1.0, d);
    if (alpha <= 0.0) {
        discard;
    }
    return vec4f(in.color, alpha);
}
)";

        WGPUShaderSourceWGSL wgslSource = {};
        wgslSource.chain.sType = WGPUSType_ShaderSourceWGSL;
        wgslSource.code = toStringView(shaderSource);

        WGPUShaderModuleDescriptor shaderDesc = {};
        shaderDesc.nextInChain = &wgslSource.chain;
        shaderDesc.label = toStringView("Points Shader");
        shaderModule_ = wgpuDeviceCreateShaderModule(device, &shaderDesc);

        // Vertex attributes
        WGPUVertexAttribute attrs[2] = {};
        attrs[0].format = WGPUVertexFormat_Float32x2;
        attrs[0].offset = offsetof(PointVertex, position);
        attrs[0].shaderLocation = 0;
        attrs[1].format = WGPUVertexFormat_Float32x3;
        attrs[1].offset = offsetof(PointVertex, color);
        attrs[1].shaderLocation = 1;

        WGPUVertexBufferLayout vertexLayout = {};
        vertexLayout.arrayStride = sizeof(PointVertex);
        vertexLayout.stepMode = WGPUVertexStepMode_Instance;
        vertexLayout.attributeCount = 2;
        vertexLayout.attributes = attrs;

        WGPUBlendState blend = {};
        blend.color.operation = WGPUBlendOperation_Add;
        blend.color.srcFactor = WGPUBlendFactor_SrcAlpha;
        blend.color.dstFactor = WGPUBlendFactor_OneMinusSrcAlpha;
        blend.alpha.operation = WGPUBlendOperation_Add;
        blend.alpha.srcFactor = WGPUBlendFactor_One;
        blend.alpha.dstFactor = WGPUBlendFactor_OneMinusSrcAlpha;

        WGPUColorTargetState colorTarget = {};
        colorTarget.format = WGPUTextureFormat_BGRA8Unorm;
        colorTarget.blend = &blend;
        colorTarget.writeMask = WGPUColorWriteMask_All;

        WGPUFragmentState fragmentState = {};
        fragmentState.module = shaderModule_;
        fragmentState.entryPoint = toStringView("fs_main");
        fragmentState.targetCount = 1;
        fragmentState.targets = &colorTarget;

        WGPURenderPipelineDescriptor pipelineDesc = {};
        pipelineDesc.label = toStringView("Points Pipeline");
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

        // Point size uniform + bind group (auto layout, so rebuild with the pipeline)
        if (!pointUniformBuffer_) {
            WGPUBufferDescriptor ubDesc = {};
            ubDesc.size = 16;
            ubDesc.usage = WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst;
            pointUniformBuffer_ = wgpuDeviceCreateBuffer(device, &ubDesc);
        }
        if (pointBindGroup_) { wgpuBindGroupRelease(pointBindGroup_); pointBindGroup_ = nullptr; }
        WGPUBindGroupLayout layout = wgpuRenderPipelineGetBindGroupLayout(pipeline_, 0);
        WGPUBindGroupEntry entry = {};
        entry.binding = 0;
        entry.buffer = pointUniformBuffer_;
        entry.size = 16;
        WGPUBindGroupDescriptor bgDesc = {};
        bgDesc.layout = layout;
        bgDesc.entryCount = 1;
        bgDesc.entries = &entry;
        pointBindGroup_ = wgpuDeviceCreateBindGroup(device, &bgDesc);
        wgpuBindGroupLayoutRelease(layout);
    }

    void updatePointUniforms() {
        // Square viewport side in pixels (see setSquareViewport)
        const float side = static_cast<float>(std::min(textureWidth_, textureHeight_));
        const float logicalW = static_cast<float>(window_->width());
        const float pixelScale = logicalW > 0.0f ? static_cast<float>(textureWidth_) / logicalW : 1.0f;
        const float diameterPx = std::max(1.0f, pointSize_ * pixelScale);
        float data[4] = {
            diameterPx / side,                 // radius in NDC = (d/2) / (side/2)
            std::min(1.0f, 2.0f / diameterPx), // 1px feather in local [-1,1] units
            0.0f, 0.0f
        };
        wgpuQueueWriteBuffer(ctx_.queue(), pointUniformBuffer_, 0, data, sizeof(data));
    }

    void createBuffers() {
        WGPUDevice device = ctx_.device();

        WGPUBufferDescriptor vbDesc = {};
        vbDesc.size = sizeof(PointVertex) * maxPoints_;
        vbDesc.usage = WGPUBufferUsage_Vertex | WGPUBufferUsage_CopyDst;
        vertexBuffer_ = wgpuDeviceCreateBuffer(device, &vbDesc);

        updatePoints();
    }

    void releaseOffscreenResources() {
        if (colorTextureView_) { wgpuTextureViewRelease(colorTextureView_); colorTextureView_ = nullptr; }
        if (colorTexture_) { wgpuTextureRelease(colorTexture_); colorTexture_ = nullptr; }
        if (msaaTextureView_) { wgpuTextureViewRelease(msaaTextureView_); msaaTextureView_ = nullptr; }
        if (msaaTexture_) { wgpuTextureRelease(msaaTexture_); msaaTexture_ = nullptr; }
    }

    void releaseBlitResources() {
        if (blitBindGroup_) { wgpuBindGroupRelease(blitBindGroup_); blitBindGroup_ = nullptr; }
        if (blitBindGroupLayout_) { wgpuBindGroupLayoutRelease(blitBindGroupLayout_); blitBindGroupLayout_ = nullptr; }
        if (blitPipeline_) { wgpuRenderPipelineRelease(blitPipeline_); blitPipeline_ = nullptr; }
        if (blitShader_) { wgpuShaderModuleRelease(blitShader_); blitShader_ = nullptr; }
        if (blitSampler_) { wgpuSamplerRelease(blitSampler_); blitSampler_ = nullptr; }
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

        // Use window pixel dimensions for full resolution rendering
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

        // Create view uniform buffer
        WGPUBufferDescriptor bufDesc = {};
        bufDesc.size = 16;
        bufDesc.usage = WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst;
        viewUniformBuffer_ = wgpuDeviceCreateBuffer(device, &bufDesc);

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

        updatePointUniforms();

        WGPUCommandEncoder encoder = wgpuDeviceCreateCommandEncoder(ctx_.device(), nullptr);
        WGPURenderPassEncoder pass = wgpuCommandEncoderBeginRenderPass(encoder, &renderPassDesc);
        setSquareViewport(pass, textureWidth_, textureHeight_);  // keep 1:1 aspect for NDC geometry

        wgpuRenderPassEncoderSetPipeline(pass, pipeline_);
        wgpuRenderPassEncoderSetBindGroup(pass, 0, pointBindGroup_, 0, nullptr);
        wgpuRenderPassEncoderSetVertexBuffer(pass, 0, vertexBuffer_, 0,
                                              sizeof(PointVertex) * static_cast<size_t>(pointCount_));
        wgpuRenderPassEncoderDraw(pass, 6, static_cast<uint32_t>(pointCount_), 0, 0);

        wgpuRenderPassEncoderEnd(pass);
        wgpuRenderPassEncoderRelease(pass);

        WGPUCommandBuffer cmd = wgpuCommandEncoderFinish(encoder, nullptr);
        wgpuCommandEncoderRelease(encoder);

        wgpuQueueSubmit(ctx_.queue(), 1, &cmd);
        wgpuCommandBufferRelease(cmd);
    }
};
