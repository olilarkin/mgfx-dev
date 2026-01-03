#pragma once

#include "../example.h"
#include <imgui.h>
#include <cmath>

// Textured quad example with procedural checkerboard texture
class TexturedQuadExample : public Example {
public:
    explicit TexturedQuadExample(mgfx::Context& ctx) : ctx_(ctx), window_(ctx.windows()[0]) {
        createTexture();
        createPipeline();
        createBuffers();
    }

    ~TexturedQuadExample() override {
        if (bindGroup_) wgpuBindGroupRelease(bindGroup_);
        if (bindGroupLayout_) wgpuBindGroupLayoutRelease(bindGroupLayout_);
        if (sampler_) wgpuSamplerRelease(sampler_);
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
               "- Sampler with filtering options";
    }

    void onRender(WGPURenderPassEncoder encoder) override {
        wgpuRenderPassEncoderSetPipeline(encoder, pipeline_);
        wgpuRenderPassEncoderSetBindGroup(encoder, 0, bindGroup_, 0, nullptr);
        wgpuRenderPassEncoderSetVertexBuffer(encoder, 0, vertexBuffer_, 0,
                                              sizeof(QuadVertex) * 4);
        wgpuRenderPassEncoderSetIndexBuffer(encoder, indexBuffer_,
                                             WGPUIndexFormat_Uint16, 0, 12);
        wgpuRenderPassEncoderDrawIndexed(encoder, 6, 1, 0, 0, 0);
    }

    void onImGui() override {
        ImGui::Text("Texture Size: %dx%d", textureSize_, textureSize_);
        ImGui::Text("Checkerboard: %dx%d tiles", checkerSize_, checkerSize_);

        if (ImGui::SliderInt("Tile Size", &checkerSize_, 1, 16)) {
            regenerateTexture();
        }

        const char* filterModes[] = {"Nearest", "Linear"};
        if (ImGui::Combo("Filter Mode", &filterMode_, filterModes, 2)) {
            recreateSampler();
        }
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
    WGPUSampler sampler_ = nullptr;
    WGPUBindGroupLayout bindGroupLayout_ = nullptr;
    WGPUBindGroup bindGroup_ = nullptr;

    int textureSize_ = 256;
    int checkerSize_ = 8;
    int filterMode_ = 1; // 0 = nearest, 1 = linear

    struct QuadVertex {
        float position[2];
        float uv[2];
    };

    void regenerateTexture() {
        // Generate checkerboard pattern
        std::vector<uint8_t> pixels(static_cast<size_t>(textureSize_ * textureSize_ * 4));
        int tileSize = textureSize_ / checkerSize_;
        if (tileSize < 1) tileSize = 1;

        for (int y = 0; y < textureSize_; y++) {
            for (int x = 0; x < textureSize_; x++) {
                int tx = x / tileSize;
                int ty = y / tileSize;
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

    void recreateSampler() {
        if (sampler_) wgpuSamplerRelease(sampler_);
        if (bindGroup_) wgpuBindGroupRelease(bindGroup_);

        WGPUSamplerDescriptor samplerDesc = {};
        samplerDesc.magFilter = filterMode_ == 0 ? WGPUFilterMode_Nearest : WGPUFilterMode_Linear;
        samplerDesc.minFilter = filterMode_ == 0 ? WGPUFilterMode_Nearest : WGPUFilterMode_Linear;
        samplerDesc.mipmapFilter = WGPUMipmapFilterMode_Nearest;
        samplerDesc.addressModeU = WGPUAddressMode_Repeat;
        samplerDesc.addressModeV = WGPUAddressMode_Repeat;
        samplerDesc.addressModeW = WGPUAddressMode_Repeat;
        samplerDesc.maxAnisotropy = 1;
        sampler_ = wgpuDeviceCreateSampler(ctx_.device(), &samplerDesc);

        // Recreate bind group with new sampler
        WGPUBindGroupEntry bgEntries[2] = {};
        bgEntries[0].binding = 0;
        bgEntries[0].textureView = textureView_;
        bgEntries[1].binding = 1;
        bgEntries[1].sampler = sampler_;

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
        colorTarget.format = window_->surfaceFormat();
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
        pipelineDesc.multisample.count = 1;
        pipelineDesc.multisample.mask = ~0u;
        pipelineDesc.fragment = &fragmentState;

        pipeline_ = wgpuDeviceCreateRenderPipeline(device, &pipelineDesc);
        wgpuPipelineLayoutRelease(pipelineLayout);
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
        recreateSampler();
    }
};
