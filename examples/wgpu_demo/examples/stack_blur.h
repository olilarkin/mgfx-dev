#pragma once

#include "../example.h"
#include <imgui.h>
#include <vector>
#include <cmath>

// Stack Blur Example
// Demonstrates:
// - Compute shaders for image processing
// - Stack Blur algorithm (approximates Gaussian blur)
// - Separable blur (horizontal + vertical passes)
// - Storage textures for GPU read/write
// - Procedural test image generation

class StackBlurExample : public Example {
public:
    explicit StackBlurExample(mgfx::Context& ctx) : ctx_(ctx), window_(ctx.windows()[0]) {
        generateTestImage();
        createTextures();
        createSampler();
        createComputePipelines();
        createRenderPipeline();
        runBlur();
    }

    ~StackBlurExample() override {
        if (renderBindGroup_) wgpuBindGroupRelease(renderBindGroup_);
        if (renderBindGroupLayout_) wgpuBindGroupLayoutRelease(renderBindGroupLayout_);
        if (renderPipeline_) wgpuRenderPipelineRelease(renderPipeline_);
        if (renderShader_) wgpuShaderModuleRelease(renderShader_);

        if (vBlurBindGroup_) wgpuBindGroupRelease(vBlurBindGroup_);
        if (hBlurBindGroup_) wgpuBindGroupRelease(hBlurBindGroup_);
        if (computeBindGroupLayout_) wgpuBindGroupLayoutRelease(computeBindGroupLayout_);
        if (vBlurPipeline_) wgpuComputePipelineRelease(vBlurPipeline_);
        if (hBlurPipeline_) wgpuComputePipelineRelease(hBlurPipeline_);
        if (computeShader_) wgpuShaderModuleRelease(computeShader_);

        if (paramsBuffer_) wgpuBufferRelease(paramsBuffer_);
        if (sampler_) wgpuSamplerRelease(sampler_);

        if (outputTextureView_) wgpuTextureViewRelease(outputTextureView_);
        if (outputTexture_) wgpuTextureRelease(outputTexture_);
        if (tempTextureView_) wgpuTextureViewRelease(tempTextureView_);
        if (tempTexture_) wgpuTextureRelease(tempTexture_);
        if (inputTextureView_) wgpuTextureViewRelease(inputTextureView_);
        if (inputTexture_) wgpuTextureRelease(inputTexture_);
    }

    const char* name() const override { return "Stack Blur"; }

    const char* description() const override {
        return "Stack Blur image processing:\n"
               "- Compute shader implementation\n"
               "- Separable H+V blur passes\n"
               "- Triangular kernel weights\n"
               "- O(r) complexity per pixel\n"
               "- Approximates Gaussian blur";
    }

    void onUpdate(float deltaTime) override {
        if (animateRadius_) {
            time_ += deltaTime;
            int newRadius = static_cast<int>(15.0f + 14.0f * std::sin(time_));
            if (newRadius != blurRadius_) {
                blurRadius_ = newRadius;
                needsUpdate_ = true;
            }
        }

        if (needsUpdate_) {
            runBlur();
            needsUpdate_ = false;
        }
    }

    void onRender(WGPURenderPassEncoder encoder) override {
        // Letterbox/pillarbox the square image so it isn't stretched to the window
        const auto pw = static_cast<uint32_t>(window_->pixelWidth());
        const auto ph = static_cast<uint32_t>(window_->pixelHeight());
        setSquareViewport(encoder, pw, ph);

        wgpuRenderPassEncoderSetPipeline(encoder, renderPipeline_);
        wgpuRenderPassEncoderSetBindGroup(encoder, 0, renderBindGroup_, 0, nullptr);
        wgpuRenderPassEncoderDraw(encoder, 6, 1, 0, 0);

        // Restore the full viewport for anything drawn after us in this pass
        wgpuRenderPassEncoderSetViewport(encoder, 0.0f, 0.0f, static_cast<float>(pw),
                                         static_cast<float>(ph), 0.0f, 1.0f);
    }

    void onImGui() override {
#ifdef MGFX_HAS_IMGUI
        if (ImGui::SliderInt("Blur Radius", &blurRadius_, 1, kMaxRadius)) {
            needsUpdate_ = true;
        }

        ImGui::Checkbox("Show Original", &showOriginal_);
        if (showOriginal_) {
            updateRenderBindGroup(inputTextureView_);
        } else {
            updateRenderBindGroup(outputTextureView_);
        }

        ImGui::Checkbox("Animate Radius", &animateRadius_);

        ImGui::Separator();
        ImGui::Text("Image: %d x %d", kImageSize, kImageSize);
        ImGui::Text("Kernel size: %d", blurRadius_ * 2 + 1);
#endif
    }

private:
    mgfx::Context& ctx_;
    mgfx::Window* window_;

    static constexpr uint32_t kImageSize = 512;
    static constexpr int kMaxRadius = 50;

    // Test image data
    std::vector<uint8_t> imageData_;

    // Textures
    WGPUTexture inputTexture_ = nullptr;
    WGPUTextureView inputTextureView_ = nullptr;
    WGPUTexture tempTexture_ = nullptr;
    WGPUTextureView tempTextureView_ = nullptr;
    WGPUTexture outputTexture_ = nullptr;
    WGPUTextureView outputTextureView_ = nullptr;

    WGPUSampler sampler_ = nullptr;
    WGPUBuffer paramsBuffer_ = nullptr;

    // Compute pipeline
    WGPUShaderModule computeShader_ = nullptr;
    WGPUComputePipeline hBlurPipeline_ = nullptr;
    WGPUComputePipeline vBlurPipeline_ = nullptr;
    WGPUBindGroupLayout computeBindGroupLayout_ = nullptr;
    WGPUBindGroup hBlurBindGroup_ = nullptr;
    WGPUBindGroup vBlurBindGroup_ = nullptr;

    // Render pipeline
    WGPUShaderModule renderShader_ = nullptr;
    WGPURenderPipeline renderPipeline_ = nullptr;
    WGPUBindGroupLayout renderBindGroupLayout_ = nullptr;
    WGPUBindGroup renderBindGroup_ = nullptr;

    // Parameters
    int blurRadius_ = 15;
    bool showOriginal_ = false;
    bool animateRadius_ = false;
    bool needsUpdate_ = false;
    float time_ = 0.0f;

    void generateTestImage() {
        imageData_.resize(kImageSize * kImageSize * 4);

        for (uint32_t y = 0; y < kImageSize; y++) {
            for (uint32_t x = 0; x < kImageSize; x++) {
                size_t idx = (y * kImageSize + x) * 4;

                // Checkerboard background
                bool checker = ((x / 32) + (y / 32)) % 2 == 0;
                uint8_t bg = checker ? 40 : 60;

                uint8_t r = bg, g = bg, b = bg;

                // Colored circles
                auto dist = [](float x1, float y1, float x2, float y2) {
                    float dx = x1 - x2;
                    float dy = y1 - y2;
                    return std::sqrt(dx * dx + dy * dy);
                };

                float fx = static_cast<float>(x);
                float fy = static_cast<float>(y);

                // Red circle
                if (dist(fx, fy, 128.0f, 128.0f) < 60.0f) {
                    r = 255; g = 60; b = 60;
                }
                // Green circle
                if (dist(fx, fy, 384.0f, 128.0f) < 60.0f) {
                    r = 60; g = 255; b = 60;
                }
                // Blue circle
                if (dist(fx, fy, 256.0f, 300.0f) < 60.0f) {
                    r = 60; g = 60; b = 255;
                }
                // Yellow circle
                if (dist(fx, fy, 128.0f, 384.0f) < 60.0f) {
                    r = 255; g = 255; b = 60;
                }
                // Cyan circle
                if (dist(fx, fy, 384.0f, 384.0f) < 60.0f) {
                    r = 60; g = 255; b = 255;
                }
                // White circle (center)
                if (dist(fx, fy, 256.0f, 256.0f) < 40.0f) {
                    r = 255; g = 255; b = 255;
                }

                // Sharp edges (vertical lines)
                if (x == 200 || x == 312) {
                    r = 255; g = 255; b = 255;
                }

                imageData_[idx + 0] = r;
                imageData_[idx + 1] = g;
                imageData_[idx + 2] = b;
                imageData_[idx + 3] = 255;
            }
        }
    }

    void createTextures() {
        WGPUDevice device = ctx_.device();

        WGPUTextureDescriptor texDesc = {};
        texDesc.size = {kImageSize, kImageSize, 1};
        texDesc.format = WGPUTextureFormat_RGBA8Unorm;
        texDesc.dimension = WGPUTextureDimension_2D;
        texDesc.mipLevelCount = 1;
        texDesc.sampleCount = 1;
        texDesc.usage = WGPUTextureUsage_TextureBinding | WGPUTextureUsage_CopyDst |
                        WGPUTextureUsage_StorageBinding;

        inputTexture_ = wgpuDeviceCreateTexture(device, &texDesc);
        tempTexture_ = wgpuDeviceCreateTexture(device, &texDesc);
        outputTexture_ = wgpuDeviceCreateTexture(device, &texDesc);

        WGPUTextureViewDescriptor viewDesc = {};
        viewDesc.format = WGPUTextureFormat_RGBA8Unorm;
        viewDesc.dimension = WGPUTextureViewDimension_2D;
        viewDesc.mipLevelCount = 1;
        viewDesc.arrayLayerCount = 1;

        inputTextureView_ = wgpuTextureCreateView(inputTexture_, &viewDesc);
        tempTextureView_ = wgpuTextureCreateView(tempTexture_, &viewDesc);
        outputTextureView_ = wgpuTextureCreateView(outputTexture_, &viewDesc);

        // Upload image data
        WGPUTexelCopyTextureInfo dst = {};
        dst.texture = inputTexture_;

        WGPUTexelCopyBufferLayout layout = {};
        layout.bytesPerRow = kImageSize * 4;
        layout.rowsPerImage = kImageSize;

        WGPUExtent3D extent = {kImageSize, kImageSize, 1};
        wgpuQueueWriteTexture(ctx_.queue(), &dst, imageData_.data(),
                              imageData_.size(), &layout, &extent);

        // Create params buffer
        WGPUBufferDescriptor bufDesc = {};
        bufDesc.size = 16;
        bufDesc.usage = WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst;
        paramsBuffer_ = wgpuDeviceCreateBuffer(device, &bufDesc);
    }

    void createSampler() {
        WGPUSamplerDescriptor samplerDesc = {};
        samplerDesc.addressModeU = WGPUAddressMode_ClampToEdge;
        samplerDesc.addressModeV = WGPUAddressMode_ClampToEdge;
        samplerDesc.magFilter = WGPUFilterMode_Linear;
        samplerDesc.minFilter = WGPUFilterMode_Linear;
        samplerDesc.maxAnisotropy = 1;
        sampler_ = wgpuDeviceCreateSampler(ctx_.device(), &samplerDesc);
    }

    void createComputePipelines() {
        WGPUDevice device = ctx_.device();

        // Stack Blur compute shader
        // Uses triangular kernel weights: center has weight (radius+1), edges have weight 1
        // This approximates Gaussian blur efficiently
        const char* computeSource = R"(
struct Params {
    width: u32,
    height: u32,
    radius: i32,
    direction: u32, // 0 = horizontal, 1 = vertical
}

@group(0) @binding(0) var<uniform> params: Params;
@group(0) @binding(1) var inputTex: texture_storage_2d<rgba8unorm, read>;
@group(0) @binding(2) var outputTex: texture_storage_2d<rgba8unorm, write>;

// Stack blur with triangular weights
// Weight for offset i from center: (radius + 1 - abs(i))
// This creates a triangular kernel that approximates Gaussian

@compute @workgroup_size(16, 16)
fn horizontalBlur(@builtin(global_invocation_id) id: vec3u) {
    let x = i32(id.x);
    let y = i32(id.y);

    if (u32(x) >= params.width || u32(y) >= params.height) {
        return;
    }

    let radius = params.radius;
    var sum = vec4f(0.0);
    var weightSum: f32 = 0.0;

    // Sum with triangular weights
    for (var i = -radius; i <= radius; i++) {
        let sampleX = clamp(x + i, 0, i32(params.width) - 1);
        let weight = f32(radius + 1 - abs(i));
        let pixel = textureLoad(inputTex, vec2i(sampleX, y));
        sum += pixel * weight;
        weightSum += weight;
    }

    let result = sum / weightSum;
    textureStore(outputTex, vec2i(x, y), result);
}

@compute @workgroup_size(16, 16)
fn verticalBlur(@builtin(global_invocation_id) id: vec3u) {
    let x = i32(id.x);
    let y = i32(id.y);

    if (u32(x) >= params.width || u32(y) >= params.height) {
        return;
    }

    let radius = params.radius;
    var sum = vec4f(0.0);
    var weightSum: f32 = 0.0;

    // Sum with triangular weights
    for (var i = -radius; i <= radius; i++) {
        let sampleY = clamp(y + i, 0, i32(params.height) - 1);
        let weight = f32(radius + 1 - abs(i));
        let pixel = textureLoad(inputTex, vec2i(x, sampleY));
        sum += pixel * weight;
        weightSum += weight;
    }

    let result = sum / weightSum;
    textureStore(outputTex, vec2i(x, y), result);
}
)";

        WGPUShaderSourceWGSL wgslSource = {};
        wgslSource.chain.sType = WGPUSType_ShaderSourceWGSL;
        wgslSource.code = toStringView(computeSource);

        WGPUShaderModuleDescriptor shaderDesc = {};
        shaderDesc.nextInChain = &wgslSource.chain;
        computeShader_ = wgpuDeviceCreateShaderModule(device, &shaderDesc);

        // Bind group layout for compute
        WGPUBindGroupLayoutEntry entries[3] = {};

        // Params uniform
        entries[0].binding = 0;
        entries[0].visibility = WGPUShaderStage_Compute;
        entries[0].buffer.type = WGPUBufferBindingType_Uniform;

        // Input texture (storage read)
        entries[1].binding = 1;
        entries[1].visibility = WGPUShaderStage_Compute;
        entries[1].storageTexture.access = WGPUStorageTextureAccess_ReadOnly;
        entries[1].storageTexture.format = WGPUTextureFormat_RGBA8Unorm;
        entries[1].storageTexture.viewDimension = WGPUTextureViewDimension_2D;

        // Output texture (storage write)
        entries[2].binding = 2;
        entries[2].visibility = WGPUShaderStage_Compute;
        entries[2].storageTexture.access = WGPUStorageTextureAccess_WriteOnly;
        entries[2].storageTexture.format = WGPUTextureFormat_RGBA8Unorm;
        entries[2].storageTexture.viewDimension = WGPUTextureViewDimension_2D;

        WGPUBindGroupLayoutDescriptor bglDesc = {};
        bglDesc.entryCount = 3;
        bglDesc.entries = entries;
        computeBindGroupLayout_ = wgpuDeviceCreateBindGroupLayout(device, &bglDesc);

        WGPUPipelineLayoutDescriptor plDesc = {};
        plDesc.bindGroupLayoutCount = 1;
        plDesc.bindGroupLayouts = &computeBindGroupLayout_;
        WGPUPipelineLayout pipelineLayout = wgpuDeviceCreatePipelineLayout(device, &plDesc);

        // Horizontal blur pipeline
        WGPUComputePipelineDescriptor hPipelineDesc = {};
        hPipelineDesc.layout = pipelineLayout;
        hPipelineDesc.compute.module = computeShader_;
        hPipelineDesc.compute.entryPoint = toStringView("horizontalBlur");
        hBlurPipeline_ = wgpuDeviceCreateComputePipeline(device, &hPipelineDesc);

        // Vertical blur pipeline
        WGPUComputePipelineDescriptor vPipelineDesc = {};
        vPipelineDesc.layout = pipelineLayout;
        vPipelineDesc.compute.module = computeShader_;
        vPipelineDesc.compute.entryPoint = toStringView("verticalBlur");
        vBlurPipeline_ = wgpuDeviceCreateComputePipeline(device, &vPipelineDesc);

        wgpuPipelineLayoutRelease(pipelineLayout);

        // Create bind groups
        // Horizontal: input -> temp
        WGPUBindGroupEntry hEntries[3] = {};
        hEntries[0].binding = 0;
        hEntries[0].buffer = paramsBuffer_;
        hEntries[0].size = 16;
        hEntries[1].binding = 1;
        hEntries[1].textureView = inputTextureView_;
        hEntries[2].binding = 2;
        hEntries[2].textureView = tempTextureView_;

        WGPUBindGroupDescriptor hBgDesc = {};
        hBgDesc.layout = computeBindGroupLayout_;
        hBgDesc.entryCount = 3;
        hBgDesc.entries = hEntries;
        hBlurBindGroup_ = wgpuDeviceCreateBindGroup(device, &hBgDesc);

        // Vertical: temp -> output
        WGPUBindGroupEntry vEntries[3] = {};
        vEntries[0].binding = 0;
        vEntries[0].buffer = paramsBuffer_;
        vEntries[0].size = 16;
        vEntries[1].binding = 1;
        vEntries[1].textureView = tempTextureView_;
        vEntries[2].binding = 2;
        vEntries[2].textureView = outputTextureView_;

        WGPUBindGroupDescriptor vBgDesc = {};
        vBgDesc.layout = computeBindGroupLayout_;
        vBgDesc.entryCount = 3;
        vBgDesc.entries = vEntries;
        vBlurBindGroup_ = wgpuDeviceCreateBindGroup(device, &vBgDesc);
    }

    void createRenderPipeline() {
        WGPUDevice device = ctx_.device();

        const char* renderSource = R"(
@group(0) @binding(0) var texSampler: sampler;
@group(0) @binding(1) var tex: texture_2d<f32>;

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

@fragment
fn fs_main(@location(0) uv: vec2f) -> @location(0) vec4f {
    return textureSample(tex, texSampler, uv);
}
)";

        WGPUShaderSourceWGSL wgslSource = {};
        wgslSource.chain.sType = WGPUSType_ShaderSourceWGSL;
        wgslSource.code = toStringView(renderSource);

        WGPUShaderModuleDescriptor shaderDesc = {};
        shaderDesc.nextInChain = &wgslSource.chain;
        renderShader_ = wgpuDeviceCreateShaderModule(device, &shaderDesc);

        // Bind group layout
        WGPUBindGroupLayoutEntry entries[2] = {};
        entries[0].binding = 0;
        entries[0].visibility = WGPUShaderStage_Fragment;
        entries[0].sampler.type = WGPUSamplerBindingType_Filtering;

        entries[1].binding = 1;
        entries[1].visibility = WGPUShaderStage_Fragment;
        entries[1].texture.sampleType = WGPUTextureSampleType_Float;
        entries[1].texture.viewDimension = WGPUTextureViewDimension_2D;

        WGPUBindGroupLayoutDescriptor bglDesc = {};
        bglDesc.entryCount = 2;
        bglDesc.entries = entries;
        renderBindGroupLayout_ = wgpuDeviceCreateBindGroupLayout(device, &bglDesc);

        WGPUPipelineLayoutDescriptor plDesc = {};
        plDesc.bindGroupLayoutCount = 1;
        plDesc.bindGroupLayouts = &renderBindGroupLayout_;
        WGPUPipelineLayout pipelineLayout = wgpuDeviceCreatePipelineLayout(device, &plDesc);

        WGPUColorTargetState colorTarget = {};
        colorTarget.format = window_->surfaceFormat();
        colorTarget.writeMask = WGPUColorWriteMask_All;

        WGPUFragmentState fragmentState = {};
        fragmentState.module = renderShader_;
        fragmentState.entryPoint = toStringView("fs_main");
        fragmentState.targetCount = 1;
        fragmentState.targets = &colorTarget;

        WGPURenderPipelineDescriptor pipelineDesc = {};
        pipelineDesc.layout = pipelineLayout;
        pipelineDesc.vertex.module = renderShader_;
        pipelineDesc.vertex.entryPoint = toStringView("vs_main");
        pipelineDesc.primitive.topology = WGPUPrimitiveTopology_TriangleList;
        pipelineDesc.multisample.count = 1;
        pipelineDesc.multisample.mask = ~0u;
        pipelineDesc.fragment = &fragmentState;

        renderPipeline_ = wgpuDeviceCreateRenderPipeline(device, &pipelineDesc);
        wgpuPipelineLayoutRelease(pipelineLayout);

        // Create initial bind group
        updateRenderBindGroup(outputTextureView_);
    }

    void updateRenderBindGroup(WGPUTextureView textureView) {
        if (renderBindGroup_) {
            wgpuBindGroupRelease(renderBindGroup_);
        }

        WGPUBindGroupEntry entries[2] = {};
        entries[0].binding = 0;
        entries[0].sampler = sampler_;
        entries[1].binding = 1;
        entries[1].textureView = textureView;

        WGPUBindGroupDescriptor bgDesc = {};
        bgDesc.layout = renderBindGroupLayout_;
        bgDesc.entryCount = 2;
        bgDesc.entries = entries;
        renderBindGroup_ = wgpuDeviceCreateBindGroup(ctx_.device(), &bgDesc);
    }

    void runBlur() {
        // Update params
        struct Params {
            uint32_t width;
            uint32_t height;
            int32_t radius;
            uint32_t direction;
        } params;
        params.width = kImageSize;
        params.height = kImageSize;
        params.radius = blurRadius_;
        params.direction = 0;

        wgpuQueueWriteBuffer(ctx_.queue(), paramsBuffer_, 0, &params, sizeof(params));

        WGPUDevice device = ctx_.device();
        WGPUCommandEncoder encoder = wgpuDeviceCreateCommandEncoder(device, nullptr);

        uint32_t workgroupsX = (kImageSize + 15) / 16;
        uint32_t workgroupsY = (kImageSize + 15) / 16;

        // Horizontal blur pass
        {
            WGPUComputePassEncoder computePass = wgpuCommandEncoderBeginComputePass(encoder, nullptr);
            wgpuComputePassEncoderSetPipeline(computePass, hBlurPipeline_);
            wgpuComputePassEncoderSetBindGroup(computePass, 0, hBlurBindGroup_, 0, nullptr);
            wgpuComputePassEncoderDispatchWorkgroups(computePass, workgroupsX, workgroupsY, 1);
            wgpuComputePassEncoderEnd(computePass);
            wgpuComputePassEncoderRelease(computePass);
        }

        // Vertical blur pass
        {
            WGPUComputePassEncoder computePass = wgpuCommandEncoderBeginComputePass(encoder, nullptr);
            wgpuComputePassEncoderSetPipeline(computePass, vBlurPipeline_);
            wgpuComputePassEncoderSetBindGroup(computePass, 0, vBlurBindGroup_, 0, nullptr);
            wgpuComputePassEncoderDispatchWorkgroups(computePass, workgroupsX, workgroupsY, 1);
            wgpuComputePassEncoderEnd(computePass);
            wgpuComputePassEncoderRelease(computePass);
        }

        WGPUCommandBuffer commandBuffer = wgpuCommandEncoderFinish(encoder, nullptr);
        wgpuCommandEncoderRelease(encoder);
        wgpuQueueSubmit(ctx_.queue(), 1, &commandBuffer);
        wgpuCommandBufferRelease(commandBuffer);
    }
};
