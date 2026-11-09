#pragma once

#include "../example.h"
#include "../orbit_controls.h"
#include <imgui.h>
#include <cmath>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

// Pristine Grid - Anti-aliased infinite grid shader
// Based on "The Best Darn Grid Shader (Yet)" by Ben Golus
// https://bgolus.medium.com/the-best-darn-grid-shader-yet-727f9278b9d8
// WebGPU implementation inspired by toji/pristine-grid-webgpu
class PristineGridExample : public Example {
public:
    explicit PristineGridExample(mgfx::Context& ctx) : ctx_(ctx), window_(ctx.windows()[0]) {
        orbitControls_.setDistance(8.0f);
        orbitControls_.setPitch(0.5f);
        orbitControls_.setDistanceLimits(1.0f, 100.0f);
        createOffscreenResources();
        createPipeline();
        createBuffers();
        createBlitPipeline();
    }

    ~PristineGridExample() override {
        releaseBlitResources();
        releaseOffscreenResources();
        if (bindGroup_) wgpuBindGroupRelease(bindGroup_);
        if (bindGroupLayout_) wgpuBindGroupLayoutRelease(bindGroupLayout_);
        if (uniformBuffer_) wgpuBufferRelease(uniformBuffer_);
        if (vertexBuffer_) wgpuBufferRelease(vertexBuffer_);
        if (indexBuffer_) wgpuBufferRelease(indexBuffer_);
        if (pipeline_) wgpuRenderPipelineRelease(pipeline_);
        if (shaderModule_) wgpuShaderModuleRelease(shaderModule_);
    }

    const char* name() const override { return "Pristine Grid"; }

    const char* description() const override {
        return "Anti-aliased infinite grid shader:\n"
               "- Pristine grid technique by Ben Golus\n"
               "- Screen-space derivative anti-aliasing\n"
               "- Configurable line width and colors\n"
               "- Fade to background at distance\n\n"
               "Controls:\n"
               "- Left drag: Rotate camera\n"
               "- Scroll: Zoom in/out\n"
               "- Right drag: Pan";
    }

    void onUpdate(float deltaTime) override {
        (void)deltaTime;

        // Check if window size changed
        uint32_t w = static_cast<uint32_t>(window_->pixelWidth());
        uint32_t h = static_cast<uint32_t>(window_->pixelHeight());
        if (w != textureWidth_ || h != textureHeight_) {
            recreateResources();
        }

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
        ImGui::SliderFloat("Grid Scale", &gridScale_, 0.1f, 10.0f);
        ImGui::SliderFloat("Line Width", &lineWidth_, 0.001f, 0.1f, "%.3f");
        ImGui::SliderFloat("Major Line Width", &majorLineWidth_, 0.005f, 0.2f, "%.3f");
        ImGui::SliderInt("Major Grid Every", &majorGridEvery_, 2, 20);
        ImGui::ColorEdit3("Line Color", lineColor_);
        ImGui::ColorEdit3("Major Line Color", majorLineColor_);
        ImGui::ColorEdit3("Background", backgroundColor_);
        ImGui::SliderFloat("Fade Distance", &fadeDistance_, 10.0f, 200.0f);

        ImGui::Separator();
        ImGui::Checkbox("Show Axis Lines", &showAxisLines_);
        if (showAxisLines_) {
            ImGui::SliderFloat("Axis Line Width", &axisLineWidth_, 0.01f, 0.2f, "%.3f");
            ImGui::ColorEdit3("X Axis (Red)", xAxisColor_);
            ImGui::ColorEdit3("Z Axis (Blue)", zAxisColor_);
        }

        ImGui::Separator();
        if (ImGui::Button("Reset View")) {
            orbitControls_.setTarget(glm::vec3(0.0f));
            orbitControls_.setDistance(8.0f);
            orbitControls_.setPitch(0.5f);
            orbitControls_.setYaw(0.0f);
        }
        ImGui::SameLine();
        if (ImGui::Button("Reset Grid")) {
            gridScale_ = 1.0f;
            lineWidth_ = 0.02f;
            majorLineWidth_ = 0.04f;
            majorGridEvery_ = 10;
            lineColor_[0] = 0.3f; lineColor_[1] = 0.3f; lineColor_[2] = 0.3f;
            majorLineColor_[0] = 0.5f; majorLineColor_[1] = 0.5f; majorLineColor_[2] = 0.5f;
            backgroundColor_[0] = 0.1f; backgroundColor_[1] = 0.1f; backgroundColor_[2] = 0.15f;
            fadeDistance_ = 50.0f;
            axisLineWidth_ = 0.04f;
            xAxisColor_[0] = 0.8f; xAxisColor_[1] = 0.2f; xAxisColor_[2] = 0.2f;
            zAxisColor_[0] = 0.2f; zAxisColor_[1] = 0.4f; zAxisColor_[2] = 0.8f;
            showAxisLines_ = true;
        }
#endif
    }

    void onResize(int width, int height) override {
        width_ = width;
        height_ = height;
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
    WGPUBuffer indexBuffer_ = nullptr;
    WGPUBuffer uniformBuffer_ = nullptr;
    WGPUBindGroupLayout bindGroupLayout_ = nullptr;
    WGPUBindGroup bindGroup_ = nullptr;

    // Offscreen resources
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

    int width_ = 640;
    int height_ = 480;
    uint32_t textureWidth_ = 0;
    uint32_t textureHeight_ = 0;

    // Grid parameters
    float gridScale_ = 1.0f;
    float lineWidth_ = 0.02f;
    float majorLineWidth_ = 0.04f;
    int majorGridEvery_ = 10;
    float lineColor_[3] = {0.3f, 0.3f, 0.3f};
    float majorLineColor_[3] = {0.5f, 0.5f, 0.5f};
    float backgroundColor_[3] = {0.1f, 0.1f, 0.15f};
    float fadeDistance_ = 50.0f;
    float axisLineWidth_ = 0.04f;
    float xAxisColor_[3] = {0.8f, 0.2f, 0.2f};  // Red for X
    float zAxisColor_[3] = {0.2f, 0.4f, 0.8f};  // Blue for Z
    bool showAxisLines_ = true;

    struct GridVertex {
        float position[3];
        float uv[2];
    };

    // Uniforms for the grid shader
    struct Uniforms {
        float viewProj[16];
        float cameraPos[4];
        float lineColor[4];
        float majorLineColor[4];
        float backgroundColor[4];
        float xAxisColor[4];
        float zAxisColor[4];
        float gridScale;
        float lineWidth;
        float majorLineWidth;
        float majorGridEvery;
        float fadeDistance;
        float axisLineWidth;
        float showAxisLines;
        float padding[2];
    };

    void releaseOffscreenResources() {
        if (depthTextureView_) { wgpuTextureViewRelease(depthTextureView_); depthTextureView_ = nullptr; }
        if (depthTexture_) { wgpuTextureRelease(depthTexture_); depthTexture_ = nullptr; }
        if (colorTextureView_) { wgpuTextureViewRelease(colorTextureView_); colorTextureView_ = nullptr; }
        if (colorTexture_) { wgpuTextureRelease(colorTexture_); colorTexture_ = nullptr; }
        if (sampler_) { wgpuSamplerRelease(sampler_); sampler_ = nullptr; }
    }

    void releaseBlitResources() {
        if (blitBindGroup_) { wgpuBindGroupRelease(blitBindGroup_); blitBindGroup_ = nullptr; }
        if (blitBindGroupLayout_) { wgpuBindGroupLayoutRelease(blitBindGroupLayout_); blitBindGroupLayout_ = nullptr; }
        if (blitPipeline_) { wgpuRenderPipelineRelease(blitPipeline_); blitPipeline_ = nullptr; }
        if (blitShader_) { wgpuShaderModuleRelease(blitShader_); blitShader_ = nullptr; }
    }

    void recreateResources() {
        releaseBlitResources();
        releaseOffscreenResources();
        createOffscreenResources();
        createBlitPipeline();
    }

    void createOffscreenResources() {
        WGPUDevice device = ctx_.device();

        textureWidth_ = static_cast<uint32_t>(window_->pixelWidth());
        textureHeight_ = static_cast<uint32_t>(window_->pixelHeight());
        if (textureWidth_ == 0) textureWidth_ = 1;
        if (textureHeight_ == 0) textureHeight_ = 1;

        // Color texture
        WGPUTextureDescriptor colorDesc = {};
        colorDesc.size = {textureWidth_, textureHeight_, 1};
        colorDesc.mipLevelCount = 1;
        colorDesc.sampleCount = 1;
        colorDesc.dimension = WGPUTextureDimension_2D;
        colorDesc.format = WGPUTextureFormat_BGRA8Unorm;
        colorDesc.usage = WGPUTextureUsage_RenderAttachment | WGPUTextureUsage_TextureBinding;
        colorTexture_ = wgpuDeviceCreateTexture(device, &colorDesc);

        WGPUTextureViewDescriptor colorViewDesc = {};
        colorViewDesc.format = WGPUTextureFormat_BGRA8Unorm;
        colorViewDesc.dimension = WGPUTextureViewDimension_2D;
        colorViewDesc.mipLevelCount = 1;
        colorViewDesc.arrayLayerCount = 1;
        colorTextureView_ = wgpuTextureCreateView(colorTexture_, &colorViewDesc);

        // Depth texture
        WGPUTextureDescriptor depthDesc = {};
        depthDesc.size = {textureWidth_, textureHeight_, 1};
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
        samplerDesc.addressModeU = WGPUAddressMode_ClampToEdge;
        samplerDesc.addressModeV = WGPUAddressMode_ClampToEdge;
        samplerDesc.magFilter = WGPUFilterMode_Linear;
        samplerDesc.minFilter = WGPUFilterMode_Linear;
        samplerDesc.maxAnisotropy = 1;
        sampler_ = wgpuDeviceCreateSampler(device, &samplerDesc);
    }

    void renderOffscreen() {
        WGPURenderPassColorAttachment colorAttachment = {};
        colorAttachment.view = colorTextureView_;
        colorAttachment.depthSlice = WGPU_DEPTH_SLICE_UNDEFINED;
        colorAttachment.loadOp = WGPULoadOp_Clear;
        colorAttachment.storeOp = WGPUStoreOp_Store;
        colorAttachment.clearValue = {backgroundColor_[0], backgroundColor_[1], backgroundColor_[2], 1.0f};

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
        wgpuRenderPassEncoderSetBindGroup(pass, 0, bindGroup_, 0, nullptr);
        wgpuRenderPassEncoderSetVertexBuffer(pass, 0, vertexBuffer_, 0, sizeof(GridVertex) * 4);
        wgpuRenderPassEncoderSetIndexBuffer(pass, indexBuffer_, WGPUIndexFormat_Uint16, 0, sizeof(uint16_t) * 6);
        wgpuRenderPassEncoderDrawIndexed(pass, 6, 1, 0, 0, 0);

        wgpuRenderPassEncoderEnd(pass);
        wgpuRenderPassEncoderRelease(pass);

        WGPUCommandBuffer cmd = wgpuCommandEncoderFinish(encoder, nullptr);
        wgpuCommandEncoderRelease(encoder);

        wgpuQueueSubmit(ctx_.queue(), 1, &cmd);
        wgpuCommandBufferRelease(cmd);
    }

    void updateUniforms() {
        glm::mat4 view = orbitControls_.getViewMatrix();
        float aspect = static_cast<float>(textureWidth_) / static_cast<float>(textureHeight_);
        if (aspect == 0.0f) aspect = 1.0f;
        glm::mat4 proj = glm::perspective(glm::radians(45.0f), aspect, 0.01f, 1000.0f);
        glm::mat4 viewProj = proj * view;
        glm::vec3 camPos = orbitControls_.getPosition();

        Uniforms uniforms = {};
        memcpy(uniforms.viewProj, glm::value_ptr(viewProj), 64);
        uniforms.cameraPos[0] = camPos.x;
        uniforms.cameraPos[1] = camPos.y;
        uniforms.cameraPos[2] = camPos.z;
        uniforms.cameraPos[3] = 1.0f;
        uniforms.lineColor[0] = lineColor_[0];
        uniforms.lineColor[1] = lineColor_[1];
        uniforms.lineColor[2] = lineColor_[2];
        uniforms.lineColor[3] = 1.0f;
        uniforms.majorLineColor[0] = majorLineColor_[0];
        uniforms.majorLineColor[1] = majorLineColor_[1];
        uniforms.majorLineColor[2] = majorLineColor_[2];
        uniforms.majorLineColor[3] = 1.0f;
        uniforms.backgroundColor[0] = backgroundColor_[0];
        uniforms.backgroundColor[1] = backgroundColor_[1];
        uniforms.backgroundColor[2] = backgroundColor_[2];
        uniforms.backgroundColor[3] = 1.0f;
        uniforms.xAxisColor[0] = xAxisColor_[0];
        uniforms.xAxisColor[1] = xAxisColor_[1];
        uniforms.xAxisColor[2] = xAxisColor_[2];
        uniforms.xAxisColor[3] = 1.0f;
        uniforms.zAxisColor[0] = zAxisColor_[0];
        uniforms.zAxisColor[1] = zAxisColor_[1];
        uniforms.zAxisColor[2] = zAxisColor_[2];
        uniforms.zAxisColor[3] = 1.0f;
        uniforms.gridScale = gridScale_;
        uniforms.lineWidth = lineWidth_;
        uniforms.majorLineWidth = majorLineWidth_;
        uniforms.majorGridEvery = static_cast<float>(majorGridEvery_);
        uniforms.fadeDistance = fadeDistance_;
        uniforms.axisLineWidth = axisLineWidth_;
        uniforms.showAxisLines = showAxisLines_ ? 1.0f : 0.0f;

        wgpuQueueWriteBuffer(ctx_.queue(), uniformBuffer_, 0, &uniforms, sizeof(Uniforms));
    }

    void createPipeline() {
        WGPUDevice device = ctx_.device();

        // Pristine Grid shader - WGSL implementation
        // Based on "The Best Darn Grid Shader (Yet)" by Ben Golus
        const char* shaderSource = R"(
struct Uniforms {
    viewProj: mat4x4f,
    cameraPos: vec4f,
    lineColor: vec4f,
    majorLineColor: vec4f,
    backgroundColor: vec4f,
    xAxisColor: vec4f,
    zAxisColor: vec4f,
    gridScale: f32,
    lineWidth: f32,
    majorLineWidth: f32,
    majorGridEvery: f32,
    fadeDistance: f32,
    axisLineWidth: f32,
    showAxisLines: f32,
}

@group(0) @binding(0) var<uniform> uniforms: Uniforms;

struct VertexInput {
    @location(0) position: vec3f,
    @location(1) uv: vec2f,
}

struct VertexOutput {
    @builtin(position) position: vec4f,
    @location(0) worldPos: vec3f,
    @location(1) uv: vec2f,
}

@vertex
fn vs_main(in: VertexInput) -> VertexOutput {
    var output: VertexOutput;
    output.worldPos = in.position;
    output.position = uniforms.viewProj * vec4f(in.position, 1.0);
    output.uv = in.uv;
    return output;
}

// Pristine grid function - anti-aliased grid lines
// Based on Ben Golus's technique
fn pristineGrid(uv: vec2f, lineWidth: vec2f) -> f32 {
    let lineWidthClamped = clamp(lineWidth, vec2f(0.0), vec2f(1.0));

    // Calculate screen-space derivatives for anti-aliasing
    let uvDDX = dpdx(uv);
    let uvDDY = dpdy(uv);
    let uvDeriv = vec2f(length(vec2f(uvDDX.x, uvDDY.x)), length(vec2f(uvDDX.y, uvDDY.y)));

    // Handle line width > 0.5 by inverting
    let invertLineX = lineWidthClamped.x > 0.5;
    let invertLineY = lineWidthClamped.y > 0.5;

    let targetWidthX = select(lineWidthClamped.x, 1.0 - lineWidthClamped.x, invertLineX);
    let targetWidthY = select(lineWidthClamped.y, 1.0 - lineWidthClamped.y, invertLineY);
    let targetWidth = vec2f(targetWidthX, targetWidthY);

    let drawWidth = clamp(targetWidth, uvDeriv, vec2f(0.5));
    let lineAA = max(uvDeriv, vec2f(0.000001)) * 1.5;

    var gridUV = abs(fract(uv) * 2.0 - 1.0);
    gridUV.x = select(1.0 - gridUV.x, gridUV.x, invertLineX);
    gridUV.y = select(1.0 - gridUV.y, gridUV.y, invertLineY);

    var grid2 = smoothstep(drawWidth + lineAA, drawWidth - lineAA, gridUV);
    grid2 *= clamp(targetWidth / drawWidth, vec2f(0.0), vec2f(1.0));
    grid2 = mix(grid2, targetWidth, clamp(uvDeriv * 2.0 - 1.0, vec2f(0.0), vec2f(1.0)));

    grid2.x = select(grid2.x, 1.0 - grid2.x, invertLineX);
    grid2.y = select(grid2.y, 1.0 - grid2.y, invertLineY);

    return mix(grid2.x, 1.0, grid2.y);
}

// Compute anti-aliased axis line
fn axisLine(coord: f32, lineWidth: f32) -> f32 {
    let coordDeriv = fwidth(coord);
    let halfWidth = lineWidth * 0.5;
    let aa = coordDeriv * 1.5;
    return smoothstep(halfWidth + aa, halfWidth - aa, abs(coord));
}

@fragment
fn fs_main(in: VertexOutput) -> @location(0) vec4f {
    // Calculate UV coordinates based on world position
    let uv = in.worldPos.xz * uniforms.gridScale;

    // Minor grid
    let minorGrid = pristineGrid(uv, vec2f(uniforms.lineWidth));

    // Major grid (every N units)
    let majorUV = uv / uniforms.majorGridEvery;
    // majorLineWidth is expressed in minor-cell units; convert to major-cell fraction
    let majorGrid = pristineGrid(majorUV, vec2f(uniforms.majorLineWidth / uniforms.majorGridEvery));

    // Distance-based fade
    let dist = length(in.worldPos.xz - uniforms.cameraPos.xz);
    let fade = 1.0 - clamp(dist / uniforms.fadeDistance, 0.0, 1.0);
    let fadePow = fade * fade; // Quadratic falloff

    // Combine grids - major takes priority
    var color = uniforms.backgroundColor.rgb;
    color = mix(color, uniforms.lineColor.rgb, minorGrid * fadePow);
    color = mix(color, uniforms.majorLineColor.rgb, majorGrid * fadePow);

    // Colored axis lines (like Blender)
    if (uniforms.showAxisLines > 0.5) {
        // X axis (red) - where Z == 0
        let xAxisLine = axisLine(in.worldPos.z, uniforms.axisLineWidth);
        // Z axis (blue) - where X == 0
        let zAxisLine = axisLine(in.worldPos.x, uniforms.axisLineWidth);

        // Apply axis colors with fade
        color = mix(color, uniforms.xAxisColor.rgb, xAxisLine * fadePow);
        color = mix(color, uniforms.zAxisColor.rgb, zAxisLine * fadePow);
    }

    // Alpha fade at distance
    let alpha = mix(0.0, 1.0, fadePow);

    return vec4f(color, alpha);
}
)";

        WGPUShaderSourceWGSL wgslSource = {};
        wgslSource.chain.sType = WGPUSType_ShaderSourceWGSL;
        wgslSource.code = toStringView(shaderSource);

        WGPUShaderModuleDescriptor shaderDesc = {};
        shaderDesc.nextInChain = &wgslSource.chain;
        shaderDesc.label = toStringView("Pristine Grid Shader");
        shaderModule_ = wgpuDeviceCreateShaderModule(device, &shaderDesc);

        // Bind group layout
        WGPUBindGroupLayoutEntry bglEntry = {};
        bglEntry.binding = 0;
        bglEntry.visibility = WGPUShaderStage_Vertex | WGPUShaderStage_Fragment;
        bglEntry.buffer.type = WGPUBufferBindingType_Uniform;
        bglEntry.buffer.minBindingSize = sizeof(Uniforms);

        WGPUBindGroupLayoutDescriptor bglDesc = {};
        bglDesc.entryCount = 1;
        bglDesc.entries = &bglEntry;
        bindGroupLayout_ = wgpuDeviceCreateBindGroupLayout(device, &bglDesc);

        // Pipeline layout
        WGPUPipelineLayoutDescriptor plDesc = {};
        plDesc.bindGroupLayoutCount = 1;
        plDesc.bindGroupLayouts = &bindGroupLayout_;
        WGPUPipelineLayout pipelineLayout = wgpuDeviceCreatePipelineLayout(device, &plDesc);

        // Vertex attributes
        WGPUVertexAttribute attrs[2] = {};
        attrs[0].format = WGPUVertexFormat_Float32x3;
        attrs[0].offset = offsetof(GridVertex, position);
        attrs[0].shaderLocation = 0;
        attrs[1].format = WGPUVertexFormat_Float32x2;
        attrs[1].offset = offsetof(GridVertex, uv);
        attrs[1].shaderLocation = 1;

        WGPUVertexBufferLayout vertexLayout = {};
        vertexLayout.arrayStride = sizeof(GridVertex);
        vertexLayout.stepMode = WGPUVertexStepMode_Vertex;
        vertexLayout.attributeCount = 2;
        vertexLayout.attributes = attrs;

        // Enable alpha blending for fade effect
        WGPUBlendState blendState = {};
        blendState.color.srcFactor = WGPUBlendFactor_SrcAlpha;
        blendState.color.dstFactor = WGPUBlendFactor_OneMinusSrcAlpha;
        blendState.color.operation = WGPUBlendOperation_Add;
        blendState.alpha.srcFactor = WGPUBlendFactor_One;
        blendState.alpha.dstFactor = WGPUBlendFactor_OneMinusSrcAlpha;
        blendState.alpha.operation = WGPUBlendOperation_Add;

        WGPUColorTargetState colorTarget = {};
        colorTarget.format = WGPUTextureFormat_BGRA8Unorm;
        colorTarget.blend = &blendState;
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
        pipelineDesc.label = toStringView("Pristine Grid Pipeline");
        pipelineDesc.layout = pipelineLayout;
        pipelineDesc.vertex.module = shaderModule_;
        pipelineDesc.vertex.entryPoint = toStringView("vs_main");
        pipelineDesc.vertex.bufferCount = 1;
        pipelineDesc.vertex.buffers = &vertexLayout;
        pipelineDesc.primitive.topology = WGPUPrimitiveTopology_TriangleList;
        pipelineDesc.primitive.frontFace = WGPUFrontFace_CCW;
        pipelineDesc.primitive.cullMode = WGPUCullMode_None;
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

        // Bind group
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

        // Large ground plane for the grid
        const float size = 500.0f;
        static const GridVertex vertices[] = {
            {{-size, 0.0f, -size}, {0.0f, 0.0f}},
            {{ size, 0.0f, -size}, {1.0f, 0.0f}},
            {{ size, 0.0f,  size}, {1.0f, 1.0f}},
            {{-size, 0.0f,  size}, {0.0f, 1.0f}},
        };

        static const uint16_t indices[] = {
            0, 1, 2,
            0, 2, 3,
        };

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

        // Uniform buffer
        WGPUBufferDescriptor ubDesc = {};
        ubDesc.size = sizeof(Uniforms);
        ubDesc.usage = WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst;
        uniformBuffer_ = wgpuDeviceCreateBuffer(device, &ubDesc);

        // Bind group
        WGPUBindGroupEntry bgEntry = {};
        bgEntry.binding = 0;
        bgEntry.buffer = uniformBuffer_;
        bgEntry.size = sizeof(Uniforms);

        WGPUBindGroupDescriptor bgDesc = {};
        bgDesc.layout = bindGroupLayout_;
        bgDesc.entryCount = 1;
        bgDesc.entries = &bgEntry;
        bindGroup_ = wgpuDeviceCreateBindGroup(device, &bgDesc);

        // Initial uniform update
        updateUniforms();
    }
};
