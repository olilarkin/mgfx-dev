#pragma once

#include "../example.h"
#include <imgui.h>
#include <cmath>
#include <cstring>

// Demonstrates cubemap textures for skybox rendering
class CubemapExample : public Example {
public:
    explicit CubemapExample(mgfx::Context& ctx) : ctx_(ctx), window_(ctx.windows()[0]) {
        createCubemapTexture();
        createPipeline();
        createBuffers();
    }

    ~CubemapExample() override {
        if (bindGroup_) wgpuBindGroupRelease(bindGroup_);
        if (bindGroupLayout_) wgpuBindGroupLayoutRelease(bindGroupLayout_);
        if (uniformBuffer_) wgpuBufferRelease(uniformBuffer_);
        if (vertexBuffer_) wgpuBufferRelease(vertexBuffer_);
        if (sampler_) wgpuSamplerRelease(sampler_);
        if (cubemapView_) wgpuTextureViewRelease(cubemapView_);
        if (cubemapTexture_) wgpuTextureRelease(cubemapTexture_);
        if (pipeline_) wgpuRenderPipelineRelease(pipeline_);
        if (shaderModule_) wgpuShaderModuleRelease(shaderModule_);
    }

    const char* name() const override { return "Cubemap"; }

    const char* description() const override {
        return "Cubemap texture demonstration:\n"
               "- 6-face cube texture\n"
               "- Skybox rendering technique\n"
               "- Procedural colored faces\n"
               "- Camera rotation inside cube";
    }

    void onUpdate(float deltaTime) override {
        if (autoRotate_) {
            rotationY_ += deltaTime * rotationSpeed_;
            rotationX_ += deltaTime * rotationSpeed_ * 0.3f;
        }
        updateUniforms();
    }

    void onRender(WGPURenderPassEncoder encoder) override {
        wgpuRenderPassEncoderSetPipeline(encoder, pipeline_);
        wgpuRenderPassEncoderSetVertexBuffer(encoder, 0, vertexBuffer_, 0, sizeof(float) * 3 * 36);
        wgpuRenderPassEncoderSetBindGroup(encoder, 0, bindGroup_, 0, nullptr);
        wgpuRenderPassEncoderDraw(encoder, 36, 1, 0, 0);
    }

    void onImGui() override {
        ImGui::Checkbox("Auto Rotate", &autoRotate_);
        if (!autoRotate_) {
            ImGui::SliderFloat("Rotation X", &rotationX_, -3.14159f, 3.14159f);
            ImGui::SliderFloat("Rotation Y", &rotationY_, -3.14159f, 3.14159f);
        } else {
            ImGui::SliderFloat("Rotation Speed", &rotationSpeed_, 0.0f, 2.0f);
        }

        ImGui::Separator();
        ImGui::Text("Face Colors:");
        ImGui::BulletText("+X: Red");
        ImGui::BulletText("-X: Cyan");
        ImGui::BulletText("+Y: Green");
        ImGui::BulletText("-Y: Magenta");
        ImGui::BulletText("+Z: Blue");
        ImGui::BulletText("-Z: Yellow");
    }

private:
    mgfx::Context& ctx_;
    mgfx::Window* window_;
    WGPUShaderModule shaderModule_ = nullptr;
    WGPURenderPipeline pipeline_ = nullptr;
    WGPUBuffer vertexBuffer_ = nullptr;
    WGPUBuffer uniformBuffer_ = nullptr;
    WGPUTexture cubemapTexture_ = nullptr;
    WGPUTextureView cubemapView_ = nullptr;
    WGPUSampler sampler_ = nullptr;
    WGPUBindGroupLayout bindGroupLayout_ = nullptr;
    WGPUBindGroup bindGroup_ = nullptr;

    float rotationX_ = 0.0f;
    float rotationY_ = 0.0f;
    float rotationSpeed_ = 0.5f;
    bool autoRotate_ = true;

    static constexpr int kFaceSize = 64;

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

    void updateUniforms() {
        float rotY[16], rotX[16], view[16];
        matRotateY(rotY, rotationY_);
        matRotateX(rotX, rotationX_);
        matMultiply(view, rotX, rotY);

        float proj[16];
        float aspect = static_cast<float>(window_->width()) / static_cast<float>(window_->height());
        matPerspective(proj, 3.14159f / 2.0f, aspect, 0.1f, 100.0f);

        float vp[16];
        matMultiply(vp, proj, view);

        wgpuQueueWriteBuffer(ctx_.queue(), uniformBuffer_, 0, vp, 64);
    }

    void createCubemapTexture() {
        WGPUDevice device = ctx_.device();

        // Create cube texture
        WGPUTextureDescriptor texDesc = {};
        texDesc.size = {kFaceSize, kFaceSize, 6};
        texDesc.mipLevelCount = 1;
        texDesc.sampleCount = 1;
        texDesc.dimension = WGPUTextureDimension_2D;
        texDesc.format = WGPUTextureFormat_RGBA8Unorm;
        texDesc.usage = WGPUTextureUsage_TextureBinding | WGPUTextureUsage_CopyDst;
        cubemapTexture_ = wgpuDeviceCreateTexture(device, &texDesc);

        // Generate face colors
        // +X (0): Red, -X (1): Cyan, +Y (2): Green, -Y (3): Magenta, +Z (4): Blue, -Z (5): Yellow
        uint8_t faceColors[6][4] = {
            {255, 50, 50, 255},    // +X Red
            {50, 255, 255, 255},  // -X Cyan
            {50, 255, 50, 255},   // +Y Green
            {255, 50, 255, 255},  // -Y Magenta
            {50, 50, 255, 255},   // +Z Blue
            {255, 255, 50, 255},  // -Z Yellow
        };

        // Upload each face with a gradient pattern
        std::vector<uint8_t> faceData(kFaceSize * kFaceSize * 4);
        for (int face = 0; face < 6; face++) {
            for (int y = 0; y < kFaceSize; y++) {
                for (int x = 0; x < kFaceSize; x++) {
                    int idx = (y * kFaceSize + x) * 4;
                    // Add some gradient variation
                    float fx = static_cast<float>(x) / kFaceSize;
                    float fy = static_cast<float>(y) / kFaceSize;
                    float brightness = 0.5f + 0.5f * (fx * 0.5f + fy * 0.5f);

                    faceData[idx + 0] = static_cast<uint8_t>(faceColors[face][0] * brightness);
                    faceData[idx + 1] = static_cast<uint8_t>(faceColors[face][1] * brightness);
                    faceData[idx + 2] = static_cast<uint8_t>(faceColors[face][2] * brightness);
                    faceData[idx + 3] = 255;
                }
            }

            WGPUTexelCopyTextureInfo dest = {};
            dest.texture = cubemapTexture_;
            dest.mipLevel = 0;
            dest.origin = {0, 0, static_cast<uint32_t>(face)};
            dest.aspect = WGPUTextureAspect_All;

            WGPUTexelCopyBufferLayout layout = {};
            layout.bytesPerRow = kFaceSize * 4;
            layout.rowsPerImage = kFaceSize;

            WGPUExtent3D extent = {kFaceSize, kFaceSize, 1};
            wgpuQueueWriteTexture(ctx_.queue(), &dest, faceData.data(), faceData.size(), &layout, &extent);
        }

        // Create cube texture view
        WGPUTextureViewDescriptor viewDesc = {};
        viewDesc.format = WGPUTextureFormat_RGBA8Unorm;
        viewDesc.dimension = WGPUTextureViewDimension_Cube;
        viewDesc.baseMipLevel = 0;
        viewDesc.mipLevelCount = 1;
        viewDesc.baseArrayLayer = 0;
        viewDesc.arrayLayerCount = 6;
        cubemapView_ = wgpuTextureCreateView(cubemapTexture_, &viewDesc);

        // Create sampler
        WGPUSamplerDescriptor samplerDesc = {};
        samplerDesc.addressModeU = WGPUAddressMode_ClampToEdge;
        samplerDesc.addressModeV = WGPUAddressMode_ClampToEdge;
        samplerDesc.addressModeW = WGPUAddressMode_ClampToEdge;
        samplerDesc.magFilter = WGPUFilterMode_Linear;
        samplerDesc.minFilter = WGPUFilterMode_Linear;
        samplerDesc.mipmapFilter = WGPUMipmapFilterMode_Linear;
        samplerDesc.maxAnisotropy = 1;
        sampler_ = wgpuDeviceCreateSampler(device, &samplerDesc);
    }

    void createPipeline() {
        WGPUDevice device = ctx_.device();

        const char* shaderSource = R"(
struct Uniforms {
    viewProj: mat4x4f,
}

@group(0) @binding(0) var<uniform> uniforms: Uniforms;
@group(0) @binding(1) var cubemapTexture: texture_cube<f32>;
@group(0) @binding(2) var cubemapSampler: sampler;

struct VertexOutput {
    @builtin(position) position: vec4f,
    @location(0) texCoord: vec3f,
}

@vertex
fn vs_main(@location(0) position: vec3f) -> VertexOutput {
    var output: VertexOutput;
    // Scale up the cube so we're inside it
    let scaledPos = position * 10.0;
    output.position = uniforms.viewProj * vec4f(scaledPos, 1.0);
    // Use position as texture coordinate (for skybox, looking outward)
    output.texCoord = position;
    return output;
}

@fragment
fn fs_main(@location(0) texCoord: vec3f) -> @location(0) vec4f {
    return textureSample(cubemapTexture, cubemapSampler, texCoord);
}
)";

        WGPUShaderSourceWGSL wgslSource = {};
        wgslSource.chain.sType = WGPUSType_ShaderSourceWGSL;
        wgslSource.code = toStringView(shaderSource);

        WGPUShaderModuleDescriptor shaderDesc = {};
        shaderDesc.nextInChain = &wgslSource.chain;
        shaderDesc.label = toStringView("Cubemap Shader");
        shaderModule_ = wgpuDeviceCreateShaderModule(device, &shaderDesc);

        // Bind group layout
        WGPUBindGroupLayoutEntry entries[3] = {};
        entries[0].binding = 0;
        entries[0].visibility = WGPUShaderStage_Vertex;
        entries[0].buffer.type = WGPUBufferBindingType_Uniform;
        entries[0].buffer.minBindingSize = 64;

        entries[1].binding = 1;
        entries[1].visibility = WGPUShaderStage_Fragment;
        entries[1].texture.sampleType = WGPUTextureSampleType_Float;
        entries[1].texture.viewDimension = WGPUTextureViewDimension_Cube;

        entries[2].binding = 2;
        entries[2].visibility = WGPUShaderStage_Fragment;
        entries[2].sampler.type = WGPUSamplerBindingType_Filtering;

        WGPUBindGroupLayoutDescriptor bglDesc = {};
        bglDesc.entryCount = 3;
        bglDesc.entries = entries;
        bindGroupLayout_ = wgpuDeviceCreateBindGroupLayout(device, &bglDesc);

        // Pipeline layout
        WGPUPipelineLayoutDescriptor plDesc = {};
        plDesc.bindGroupLayoutCount = 1;
        plDesc.bindGroupLayouts = &bindGroupLayout_;
        WGPUPipelineLayout pipelineLayout = wgpuDeviceCreatePipelineLayout(device, &plDesc);

        // Vertex attribute
        WGPUVertexAttribute attr = {};
        attr.format = WGPUVertexFormat_Float32x3;
        attr.offset = 0;
        attr.shaderLocation = 0;

        WGPUVertexBufferLayout vertexLayout = {};
        vertexLayout.arrayStride = sizeof(float) * 3;
        vertexLayout.stepMode = WGPUVertexStepMode_Vertex;
        vertexLayout.attributeCount = 1;
        vertexLayout.attributes = &attr;

        WGPUColorTargetState colorTarget = {};
        colorTarget.format = window_->surfaceFormat();
        colorTarget.writeMask = WGPUColorWriteMask_All;

        WGPUFragmentState fragmentState = {};
        fragmentState.module = shaderModule_;
        fragmentState.entryPoint = toStringView("fs_main");
        fragmentState.targetCount = 1;
        fragmentState.targets = &colorTarget;

        WGPURenderPipelineDescriptor pipelineDesc = {};
        pipelineDesc.label = toStringView("Cubemap Pipeline");
        pipelineDesc.layout = pipelineLayout;
        pipelineDesc.vertex.module = shaderModule_;
        pipelineDesc.vertex.entryPoint = toStringView("vs_main");
        pipelineDesc.vertex.bufferCount = 1;
        pipelineDesc.vertex.buffers = &vertexLayout;
        pipelineDesc.primitive.topology = WGPUPrimitiveTopology_TriangleList;
        pipelineDesc.primitive.frontFace = WGPUFrontFace_CCW;
        // Render back faces since we're inside the cube
        pipelineDesc.primitive.cullMode = WGPUCullMode_Front;
        pipelineDesc.multisample.count = 1;
        pipelineDesc.multisample.mask = ~0u;
        pipelineDesc.fragment = &fragmentState;

        pipeline_ = wgpuDeviceCreateRenderPipeline(device, &pipelineDesc);
        wgpuPipelineLayoutRelease(pipelineLayout);
    }

    void createBuffers() {
        WGPUDevice device = ctx_.device();

        // Cube vertices (we're inside looking out)
        static const float vertices[] = {
            // +X face
             1, -1, -1,   1,  1, -1,   1,  1,  1,
             1, -1, -1,   1,  1,  1,   1, -1,  1,
            // -X face
            -1, -1,  1,  -1,  1,  1,  -1,  1, -1,
            -1, -1,  1,  -1,  1, -1,  -1, -1, -1,
            // +Y face
            -1,  1,  1,   1,  1,  1,   1,  1, -1,
            -1,  1,  1,   1,  1, -1,  -1,  1, -1,
            // -Y face
            -1, -1, -1,   1, -1, -1,   1, -1,  1,
            -1, -1, -1,   1, -1,  1,  -1, -1,  1,
            // +Z face
            -1, -1,  1,   1, -1,  1,   1,  1,  1,
            -1, -1,  1,   1,  1,  1,  -1,  1,  1,
            // -Z face
             1, -1, -1,  -1, -1, -1,  -1,  1, -1,
             1, -1, -1,  -1,  1, -1,   1,  1, -1,
        };

        WGPUBufferDescriptor vbDesc = {};
        vbDesc.size = sizeof(vertices);
        vbDesc.usage = WGPUBufferUsage_Vertex | WGPUBufferUsage_CopyDst;
        vertexBuffer_ = wgpuDeviceCreateBuffer(device, &vbDesc);
        wgpuQueueWriteBuffer(ctx_.queue(), vertexBuffer_, 0, vertices, sizeof(vertices));

        // Uniform buffer
        WGPUBufferDescriptor ubDesc = {};
        ubDesc.size = 64;
        ubDesc.usage = WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst;
        uniformBuffer_ = wgpuDeviceCreateBuffer(device, &ubDesc);

        // Bind group
        WGPUBindGroupEntry bgEntries[3] = {};
        bgEntries[0].binding = 0;
        bgEntries[0].buffer = uniformBuffer_;
        bgEntries[0].size = 64;

        bgEntries[1].binding = 1;
        bgEntries[1].textureView = cubemapView_;

        bgEntries[2].binding = 2;
        bgEntries[2].sampler = sampler_;

        WGPUBindGroupDescriptor bgDesc = {};
        bgDesc.layout = bindGroupLayout_;
        bgDesc.entryCount = 3;
        bgDesc.entries = bgEntries;
        bindGroup_ = wgpuDeviceCreateBindGroup(device, &bgDesc);

        updateUniforms();
    }
};
