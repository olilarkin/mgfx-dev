#pragma once

#include "../example.h"
#include "../view_controls_2d.h"
#include <glm/glm.hpp>
#include <imgui.h>
#include <algorithm>
#include <cmath>
#include <vector>

// Lines rendering example - demonstrates line primitives
// With MSAA support
class LinesExample : public Example {
public:
    explicit LinesExample(mgfx::Context& ctx) : ctx_(ctx), window_(ctx.windows()[0]) {
        createOffscreenResources();
        createPipeline();
        createBlitPipeline();
        createBuffers();
    }

    ~LinesExample() override {
        releaseBlitResources();
        releaseOffscreenResources();
        if (vertexBuffer_) wgpuBufferRelease(vertexBuffer_);
        if (pipeline_) wgpuRenderPipelineRelease(pipeline_);
        if (shaderModule_) wgpuShaderModuleRelease(shaderModule_);
    }

    const char* name() const override { return "Lines"; }

    const char* description() const override {
        return "Line primitive rendering:\n"
               "- Line list and line strip modes\n"
               "- Animated Lissajous curves\n"
               "- Per-vertex colors\n"
               "- Parametric curve visualization\n"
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

        time_ += deltaTime * speed_;
        updateLines();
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
        const char* patterns[] = {"Lissajous", "Spiral", "Star", "Wave Grid"};
        if (ImGui::Combo("Pattern", &pattern_, patterns, 4)) {
            updateLines();
        }
        ImGui::SliderFloat("Speed", &speed_, 0.0f, 3.0f);
        ImGui::SliderInt("Segments", &segments_, 10, 500);
        ImGui::SliderFloat("Param A", &paramA_, 1.0f, 10.0f);
        ImGui::SliderFloat("Param B", &paramB_, 1.0f, 10.0f);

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
    static constexpr int maxVertices_ = 2000;
    int vertexCount_ = 0;
    int stripLength_ = 0;  // vertices per strip (0 = single strip of vertexCount_)
    float time_ = 0.0f;
    float speed_ = 1.0f;
    int segments_ = 200;
    int pattern_ = 0;
    float paramA_ = 3.0f;
    float paramB_ = 4.0f;

    uint32_t sampleCount_ = 4;
    uint32_t pendingSampleCount_ = 4;
    uint32_t textureWidth_ = 0;
    uint32_t textureHeight_ = 0;

    struct LineVertex {
        float position[2];
        float color[3];
    };

    void updateLines() {
        std::vector<LineVertex> vertices;
        vertices.reserve(maxVertices_);
        stripLength_ = 0;

        switch (pattern_) {
            case 0: generateLissajous(vertices); break;
            case 1: generateSpiral(vertices); break;
            case 2: generateStar(vertices); break;
            case 3: generateWaveGrid(vertices); break;
        }

        vertexCount_ = static_cast<int>(vertices.size());
        if (vertexCount_ > maxVertices_) vertexCount_ = maxVertices_;

        wgpuQueueWriteBuffer(ctx_.queue(), vertexBuffer_, 0, vertices.data(),
                              sizeof(LineVertex) * static_cast<size_t>(vertexCount_));
    }

    void generateLissajous(std::vector<LineVertex>& vertices) {
        for (int i = 0; i <= segments_; i++) {
            float t = static_cast<float>(i) / static_cast<float>(segments_) * 6.28318531f;

            LineVertex v;
            v.position[0] = sinf(paramA_ * t + time_) * 0.8f;
            v.position[1] = sinf(paramB_ * t) * 0.8f;

            float hue = static_cast<float>(i) / static_cast<float>(segments_);
            hsvToRgb(hue, 1.0f, 1.0f, v.color);

            vertices.push_back(v);
        }
    }

    void generateSpiral(std::vector<LineVertex>& vertices) {
        for (int i = 0; i < segments_; i++) {
            float t = static_cast<float>(i) / static_cast<float>(segments_);
            float angle = t * 3.14159f * 2.0f * paramA_ + time_;
            float radius = t * 0.8f;

            LineVertex v;
            v.position[0] = cosf(angle) * radius;
            v.position[1] = sinf(angle) * radius;

            float hue = fmodf(t + time_ * 0.1f, 1.0f);
            hsvToRgb(hue, 1.0f, 1.0f, v.color);

            vertices.push_back(v);
        }
    }

    void generateStar(std::vector<LineVertex>& vertices) {
        int points = static_cast<int>(paramA_);
        if (points < 3) points = 3;

        for (int i = 0; i <= points; i++) {
            float angle = static_cast<float>(i) / static_cast<float>(points) *
                          3.14159f * 2.0f + time_;

            // Outer point
            LineVertex v1;
            v1.position[0] = cosf(angle) * 0.8f;
            v1.position[1] = sinf(angle) * 0.8f;
            v1.color[0] = 1.0f; v1.color[1] = 1.0f; v1.color[2] = 0.0f;
            vertices.push_back(v1);

            // Inner point
            float innerAngle = angle + 3.14159f / static_cast<float>(points);
            float innerRadius = 0.8f / paramB_;

            LineVertex v2;
            v2.position[0] = cosf(innerAngle) * innerRadius;
            v2.position[1] = sinf(innerAngle) * innerRadius;
            v2.color[0] = 1.0f; v2.color[1] = 0.5f; v2.color[2] = 0.0f;
            vertices.push_back(v2);
        }
    }

    void generateWaveGrid(std::vector<LineVertex>& vertices) {
        int gridSize = static_cast<int>(paramA_);
        if (gridSize < 2) gridSize = 2;
        const int perRow = std::max(2, segments_ / gridSize);
        stripLength_ = perRow;

        // Horizontal lines
        for (int row = 0; row < gridSize; row++) {
            float y = -0.8f + 1.6f * static_cast<float>(row) / static_cast<float>(gridSize - 1);

            for (int i = 0; i < perRow; i++) {
                float t = static_cast<float>(i) / static_cast<float>(perRow - 1);
                float x = -0.8f + 1.6f * t;

                LineVertex v;
                v.position[0] = x;
                v.position[1] = y + sinf(x * paramB_ + time_) * 0.1f;

                float hue = static_cast<float>(row) / static_cast<float>(gridSize);
                hsvToRgb(hue, 0.8f, 1.0f, v.color);

                vertices.push_back(v);
            }
        }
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

        const char* shaderSource = R"(
struct VertexInput {
    @location(0) position: vec2f,
    @location(1) color: vec3f,
}

struct VertexOutput {
    @builtin(position) position: vec4f,
    @location(0) color: vec3f,
}

@vertex
fn vs_main(in: VertexInput) -> VertexOutput {
    var output: VertexOutput;
    output.position = vec4f(in.position, 0.0, 1.0);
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
        shaderDesc.label = toStringView("Lines Shader");
        shaderModule_ = wgpuDeviceCreateShaderModule(device, &shaderDesc);

        // Vertex attributes
        WGPUVertexAttribute attrs[2] = {};
        attrs[0].format = WGPUVertexFormat_Float32x2;
        attrs[0].offset = offsetof(LineVertex, position);
        attrs[0].shaderLocation = 0;
        attrs[1].format = WGPUVertexFormat_Float32x3;
        attrs[1].offset = offsetof(LineVertex, color);
        attrs[1].shaderLocation = 1;

        WGPUVertexBufferLayout vertexLayout = {};
        vertexLayout.arrayStride = sizeof(LineVertex);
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
        pipelineDesc.label = toStringView("Lines Pipeline");
        pipelineDesc.vertex.module = shaderModule_;
        pipelineDesc.vertex.entryPoint = toStringView("vs_main");
        pipelineDesc.vertex.bufferCount = 1;
        pipelineDesc.vertex.buffers = &vertexLayout;
        pipelineDesc.primitive.topology = WGPUPrimitiveTopology_LineStrip;
        pipelineDesc.primitive.frontFace = WGPUFrontFace_CCW;
        pipelineDesc.primitive.cullMode = WGPUCullMode_None;
        pipelineDesc.multisample.count = sampleCount_;
        pipelineDesc.multisample.mask = ~0u;
        pipelineDesc.fragment = &fragmentState;

        pipeline_ = wgpuDeviceCreateRenderPipeline(device, &pipelineDesc);
    }

    void createBuffers() {
        WGPUDevice device = ctx_.device();

        WGPUBufferDescriptor vbDesc = {};
        vbDesc.size = sizeof(LineVertex) * maxVertices_;
        vbDesc.usage = WGPUBufferUsage_Vertex | WGPUBufferUsage_CopyDst;
        vertexBuffer_ = wgpuDeviceCreateBuffer(device, &vbDesc);

        updateLines();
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

        WGPUCommandEncoder encoder = wgpuDeviceCreateCommandEncoder(ctx_.device(), nullptr);
        WGPURenderPassEncoder pass = wgpuCommandEncoderBeginRenderPass(encoder, &renderPassDesc);
        setSquareViewport(pass, textureWidth_, textureHeight_);  // keep 1:1 aspect for NDC geometry

        wgpuRenderPassEncoderSetPipeline(pass, pipeline_);
        wgpuRenderPassEncoderSetVertexBuffer(pass, 0, vertexBuffer_, 0,
                                              sizeof(LineVertex) * static_cast<size_t>(vertexCount_));
        if (stripLength_ > 0) {
            // Separate strips (e.g. wave grid rows) so rows aren't joined by retrace lines
            for (int first = 0; first + stripLength_ <= vertexCount_; first += stripLength_) {
                wgpuRenderPassEncoderDraw(pass, static_cast<uint32_t>(stripLength_), 1,
                                          static_cast<uint32_t>(first), 0);
            }
        } else {
            wgpuRenderPassEncoderDraw(pass, static_cast<uint32_t>(vertexCount_), 1, 0, 0);
        }

        wgpuRenderPassEncoderEnd(pass);
        wgpuRenderPassEncoderRelease(pass);

        WGPUCommandBuffer cmd = wgpuCommandEncoderFinish(encoder, nullptr);
        wgpuCommandEncoderRelease(encoder);

        wgpuQueueSubmit(ctx_.queue(), 1, &cmd);
        wgpuCommandBufferRelease(cmd);
    }
};
