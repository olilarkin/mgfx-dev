#pragma once

#include "../example.h"
#include <webgpu/webgpu.h>
#include <cmath>
#include <cstring>

// Shadow Mapping Example
// Demonstrates:
// - Multi-pass rendering (shadow pass + scene pass)
// - Depth texture sampling with comparison sampler
// - Rendering from light's perspective

class ShadowMappingExample : public Example {
public:
    explicit ShadowMappingExample(mgfx::Context& ctx) : ctx_(ctx), window_(ctx.windows()[0]) {
        createResources();
        createShadowPipeline();
        createScenePipeline();
        createBlitPipeline();
    }

    ~ShadowMappingExample() override {
        if (blitBindGroup_) wgpuBindGroupRelease(blitBindGroup_);
        if (blitPipeline_) wgpuRenderPipelineRelease(blitPipeline_);
        if (sceneBindGroup_) wgpuBindGroupRelease(sceneBindGroup_);
        if (scenePipeline_) wgpuRenderPipelineRelease(scenePipeline_);
        if (shadowBindGroup_) wgpuBindGroupRelease(shadowBindGroup_);
        if (shadowPipeline_) wgpuRenderPipelineRelease(shadowPipeline_);
        if (sampler_) wgpuSamplerRelease(sampler_);
        if (shadowSampler_) wgpuSamplerRelease(shadowSampler_);
        if (depthTextureView_) wgpuTextureViewRelease(depthTextureView_);
        if (depthTexture_) wgpuTextureRelease(depthTexture_);
        if (shadowMapView_) wgpuTextureViewRelease(shadowMapView_);
        if (shadowMapTexture_) wgpuTextureRelease(shadowMapTexture_);
        if (colorTextureView_) wgpuTextureViewRelease(colorTextureView_);
        if (colorTexture_) wgpuTextureRelease(colorTexture_);
        if (sceneUniformBuffer_) wgpuBufferRelease(sceneUniformBuffer_);
        if (shadowUniformBuffer_) wgpuBufferRelease(shadowUniformBuffer_);
        if (vertexBuffer_) wgpuBufferRelease(vertexBuffer_);
    }

    const char* name() const override { return "Shadow Mapping"; }
    const char* description() const override {
        return "Multi-pass shadow mapping with depth comparison sampler. "
               "A cube casts a shadow on a ground plane.";
    }

    void onUpdate(float dt) override {
        time_ += dt;
    }

    void onRender(WGPURenderPassEncoder encoder) override {
        // Update light position (orbiting)
        float lightAngle = time_ * 0.5f;
        float lightX = std::cos(lightAngle) * 4.0f;
        float lightZ = std::sin(lightAngle) * 4.0f;
        float lightY = 5.0f;

        // Light view matrix (looking at origin)
        float lightView[16];
        lookAt(lightView, lightX, lightY, lightZ, 0, 0, 0, 0, 1, 0);

        // Light projection (orthographic for directional light)
        float lightProj[16];
        orthographic(lightProj, -5, 5, -5, 5, 0.1f, 20.0f);

        // Light MVP
        float lightMVP[16];
        multiplyMatrix(lightMVP, lightProj, lightView);

        // Camera view matrix
        float camView[16];
        lookAt(camView, 3.0f, 3.0f, 5.0f, 0, 0, 0, 0, 1, 0);

        // Camera projection
        float camProj[16];
        perspective(camProj, 45.0f * 3.14159f / 180.0f, 1.0f, 0.1f, 100.0f);

        // Camera MVP
        float camMVP[16];
        multiplyMatrix(camMVP, camProj, camView);

        // Update shadow uniform buffer (light MVP)
        wgpuQueueWriteBuffer(ctx_.queue(), shadowUniformBuffer_, 0, lightMVP, 64);

        // Scene uniforms: camera MVP + light MVP + light position
        struct {
            float cameraMVP[16];
            float lightMVP[16];
            float lightPos[4];
        } sceneUniforms;
        std::memcpy(sceneUniforms.cameraMVP, camMVP, 64);
        std::memcpy(sceneUniforms.lightMVP, lightMVP, 64);
        sceneUniforms.lightPos[0] = lightX;
        sceneUniforms.lightPos[1] = lightY;
        sceneUniforms.lightPos[2] = lightZ;
        sceneUniforms.lightPos[3] = 1.0f;
        wgpuQueueWriteBuffer(ctx_.queue(), sceneUniformBuffer_, 0, &sceneUniforms, sizeof(sceneUniforms));

        // Shadow pass - render to shadow map from light's perspective
        renderShadowPass();

        // Scene pass - render to offscreen texture
        renderScenePass();

        // Blit offscreen texture to screen
        wgpuRenderPassEncoderSetPipeline(encoder, blitPipeline_);
        wgpuRenderPassEncoderSetBindGroup(encoder, 0, blitBindGroup_, 0, nullptr);
        wgpuRenderPassEncoderDraw(encoder, 6, 1, 0, 0);
    }

    void onImGui() override {
        // No controls for now
    }

private:
    mgfx::Context& ctx_;
    mgfx::Window* window_;

    static constexpr uint32_t kShadowMapSize = 1024;
    static constexpr uint32_t kRenderSize = 512;

    float time_ = 0.0f;

    WGPUBuffer vertexBuffer_ = nullptr;
    WGPUBuffer shadowUniformBuffer_ = nullptr;
    WGPUBuffer sceneUniformBuffer_ = nullptr;

    WGPUTexture colorTexture_ = nullptr;
    WGPUTextureView colorTextureView_ = nullptr;
    WGPUTexture shadowMapTexture_ = nullptr;
    WGPUTextureView shadowMapView_ = nullptr;
    WGPUTexture depthTexture_ = nullptr;
    WGPUTextureView depthTextureView_ = nullptr;

    WGPUSampler sampler_ = nullptr;
    WGPUSampler shadowSampler_ = nullptr;

    WGPURenderPipeline shadowPipeline_ = nullptr;
    WGPUBindGroup shadowBindGroup_ = nullptr;
    WGPURenderPipeline scenePipeline_ = nullptr;
    WGPUBindGroup sceneBindGroup_ = nullptr;
    WGPURenderPipeline blitPipeline_ = nullptr;
    WGPUBindGroup blitBindGroup_ = nullptr;

    void renderShadowPass() {
        WGPUDevice device = ctx_.device();
        WGPUCommandEncoder commandEncoder = wgpuDeviceCreateCommandEncoder(device, nullptr);

        WGPURenderPassDepthStencilAttachment depthAttachment = {};
        depthAttachment.view = shadowMapView_;
        depthAttachment.depthLoadOp = WGPULoadOp_Clear;
        depthAttachment.depthStoreOp = WGPUStoreOp_Store;
        depthAttachment.depthClearValue = 1.0f;

        WGPURenderPassDescriptor passDesc = {};
        passDesc.colorAttachmentCount = 0;
        passDesc.colorAttachments = nullptr;
        passDesc.depthStencilAttachment = &depthAttachment;

        WGPURenderPassEncoder pass = wgpuCommandEncoderBeginRenderPass(commandEncoder, &passDesc);
        wgpuRenderPassEncoderSetPipeline(pass, shadowPipeline_);
        wgpuRenderPassEncoderSetBindGroup(pass, 0, shadowBindGroup_, 0, nullptr);
        wgpuRenderPassEncoderSetVertexBuffer(pass, 0, vertexBuffer_, 0, kVertexDataSize);
        // Draw cube (36 vertices) and plane (6 vertices)
        wgpuRenderPassEncoderDraw(pass, 36 + 6, 1, 0, 0);
        wgpuRenderPassEncoderEnd(pass);
        wgpuRenderPassEncoderRelease(pass);

        WGPUCommandBuffer commands = wgpuCommandEncoderFinish(commandEncoder, nullptr);
        wgpuQueueSubmit(ctx_.queue(), 1, &commands);
        wgpuCommandBufferRelease(commands);
        wgpuCommandEncoderRelease(commandEncoder);
    }

    void renderScenePass() {
        WGPUDevice device = ctx_.device();
        WGPUCommandEncoder commandEncoder = wgpuDeviceCreateCommandEncoder(device, nullptr);

        WGPURenderPassColorAttachment colorAttachment = {};
        colorAttachment.view = colorTextureView_;
        colorAttachment.depthSlice = WGPU_DEPTH_SLICE_UNDEFINED;
        colorAttachment.loadOp = WGPULoadOp_Clear;
        colorAttachment.storeOp = WGPUStoreOp_Store;
        colorAttachment.clearValue = {0.1f, 0.1f, 0.15f, 1.0f};

        WGPURenderPassDepthStencilAttachment depthAttachment = {};
        depthAttachment.view = depthTextureView_;
        depthAttachment.depthLoadOp = WGPULoadOp_Clear;
        depthAttachment.depthStoreOp = WGPUStoreOp_Store;
        depthAttachment.depthClearValue = 1.0f;

        WGPURenderPassDescriptor passDesc = {};
        passDesc.colorAttachmentCount = 1;
        passDesc.colorAttachments = &colorAttachment;
        passDesc.depthStencilAttachment = &depthAttachment;

        WGPURenderPassEncoder pass = wgpuCommandEncoderBeginRenderPass(commandEncoder, &passDesc);
        wgpuRenderPassEncoderSetPipeline(pass, scenePipeline_);
        wgpuRenderPassEncoderSetBindGroup(pass, 0, sceneBindGroup_, 0, nullptr);
        wgpuRenderPassEncoderSetVertexBuffer(pass, 0, vertexBuffer_, 0, kVertexDataSize);
        wgpuRenderPassEncoderDraw(pass, 36 + 6, 1, 0, 0);
        wgpuRenderPassEncoderEnd(pass);
        wgpuRenderPassEncoderRelease(pass);

        WGPUCommandBuffer commands = wgpuCommandEncoderFinish(commandEncoder, nullptr);
        wgpuQueueSubmit(ctx_.queue(), 1, &commands);
        wgpuCommandBufferRelease(commands);
        wgpuCommandEncoderRelease(commandEncoder);
    }

    // Vertex data: position (3) + normal (3) = 6 floats per vertex
    // Cube (36 verts) + Plane (6 verts) = 42 vertices
    static constexpr size_t kVertexDataSize = (36 + 6) * 6 * sizeof(float);

    void createResources() {
        WGPUDevice device = ctx_.device();

        // Cube vertices with normals (centered at origin, size 1)
        float cubeVertices[] = {
            // Front face
            -0.5f, -0.5f,  0.5f,  0, 0, 1,
             0.5f, -0.5f,  0.5f,  0, 0, 1,
             0.5f,  0.5f,  0.5f,  0, 0, 1,
            -0.5f, -0.5f,  0.5f,  0, 0, 1,
             0.5f,  0.5f,  0.5f,  0, 0, 1,
            -0.5f,  0.5f,  0.5f,  0, 0, 1,
            // Back face
             0.5f, -0.5f, -0.5f,  0, 0, -1,
            -0.5f, -0.5f, -0.5f,  0, 0, -1,
            -0.5f,  0.5f, -0.5f,  0, 0, -1,
             0.5f, -0.5f, -0.5f,  0, 0, -1,
            -0.5f,  0.5f, -0.5f,  0, 0, -1,
             0.5f,  0.5f, -0.5f,  0, 0, -1,
            // Top face
            -0.5f,  0.5f,  0.5f,  0, 1, 0,
             0.5f,  0.5f,  0.5f,  0, 1, 0,
             0.5f,  0.5f, -0.5f,  0, 1, 0,
            -0.5f,  0.5f,  0.5f,  0, 1, 0,
             0.5f,  0.5f, -0.5f,  0, 1, 0,
            -0.5f,  0.5f, -0.5f,  0, 1, 0,
            // Bottom face
            -0.5f, -0.5f, -0.5f,  0, -1, 0,
             0.5f, -0.5f, -0.5f,  0, -1, 0,
             0.5f, -0.5f,  0.5f,  0, -1, 0,
            -0.5f, -0.5f, -0.5f,  0, -1, 0,
             0.5f, -0.5f,  0.5f,  0, -1, 0,
            -0.5f, -0.5f,  0.5f,  0, -1, 0,
            // Right face
             0.5f, -0.5f,  0.5f,  1, 0, 0,
             0.5f, -0.5f, -0.5f,  1, 0, 0,
             0.5f,  0.5f, -0.5f,  1, 0, 0,
             0.5f, -0.5f,  0.5f,  1, 0, 0,
             0.5f,  0.5f, -0.5f,  1, 0, 0,
             0.5f,  0.5f,  0.5f,  1, 0, 0,
            // Left face
            -0.5f, -0.5f, -0.5f,  -1, 0, 0,
            -0.5f, -0.5f,  0.5f,  -1, 0, 0,
            -0.5f,  0.5f,  0.5f,  -1, 0, 0,
            -0.5f, -0.5f, -0.5f,  -1, 0, 0,
            -0.5f,  0.5f,  0.5f,  -1, 0, 0,
            -0.5f,  0.5f, -0.5f,  -1, 0, 0,
        };

        // Ground plane at y = -0.5 (floor under the cube)
        float planeVertices[] = {
            -3.0f, -0.5f, -3.0f,  0, 1, 0,
             3.0f, -0.5f, -3.0f,  0, 1, 0,
             3.0f, -0.5f,  3.0f,  0, 1, 0,
            -3.0f, -0.5f, -3.0f,  0, 1, 0,
             3.0f, -0.5f,  3.0f,  0, 1, 0,
            -3.0f, -0.5f,  3.0f,  0, 1, 0,
        };

        // Create vertex buffer
        WGPUBufferDescriptor bufferDesc = {};
        bufferDesc.size = kVertexDataSize;
        bufferDesc.usage = WGPUBufferUsage_Vertex | WGPUBufferUsage_CopyDst;
        vertexBuffer_ = wgpuDeviceCreateBuffer(device, &bufferDesc);
        wgpuQueueWriteBuffer(ctx_.queue(), vertexBuffer_, 0, cubeVertices, sizeof(cubeVertices));
        wgpuQueueWriteBuffer(ctx_.queue(), vertexBuffer_, sizeof(cubeVertices), planeVertices, sizeof(planeVertices));

        // Shadow uniform buffer (just light MVP)
        WGPUBufferDescriptor shadowUniformDesc = {};
        shadowUniformDesc.size = 64;
        shadowUniformDesc.usage = WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst;
        shadowUniformBuffer_ = wgpuDeviceCreateBuffer(device, &shadowUniformDesc);

        // Scene uniform buffer (camera MVP + light MVP + light pos)
        WGPUBufferDescriptor sceneUniformDesc = {};
        sceneUniformDesc.size = 256; // Aligned
        sceneUniformDesc.usage = WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst;
        sceneUniformBuffer_ = wgpuDeviceCreateBuffer(device, &sceneUniformDesc);

        // Shadow map texture
        WGPUTextureDescriptor shadowMapDesc = {};
        shadowMapDesc.size = {kShadowMapSize, kShadowMapSize, 1};
        shadowMapDesc.format = WGPUTextureFormat_Depth32Float;
        shadowMapDesc.usage = WGPUTextureUsage_RenderAttachment | WGPUTextureUsage_TextureBinding;
        shadowMapDesc.dimension = WGPUTextureDimension_2D;
        shadowMapDesc.mipLevelCount = 1;
        shadowMapDesc.sampleCount = 1;
        shadowMapTexture_ = wgpuDeviceCreateTexture(device, &shadowMapDesc);

        WGPUTextureViewDescriptor shadowViewDesc = {};
        shadowViewDesc.format = WGPUTextureFormat_Depth32Float;
        shadowViewDesc.dimension = WGPUTextureViewDimension_2D;
        shadowViewDesc.mipLevelCount = 1;
        shadowViewDesc.arrayLayerCount = 1;
        shadowMapView_ = wgpuTextureCreateView(shadowMapTexture_, &shadowViewDesc);

        // Color texture for scene rendering
        WGPUTextureDescriptor colorTexDesc = {};
        colorTexDesc.size = {kRenderSize, kRenderSize, 1};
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

        // Depth texture for scene rendering
        WGPUTextureDescriptor depthTexDesc = {};
        depthTexDesc.size = {kRenderSize, kRenderSize, 1};
        depthTexDesc.format = WGPUTextureFormat_Depth24Plus;
        depthTexDesc.usage = WGPUTextureUsage_RenderAttachment;
        depthTexDesc.dimension = WGPUTextureDimension_2D;
        depthTexDesc.mipLevelCount = 1;
        depthTexDesc.sampleCount = 1;
        depthTexture_ = wgpuDeviceCreateTexture(device, &depthTexDesc);

        WGPUTextureViewDescriptor depthViewDesc = {};
        depthViewDesc.format = WGPUTextureFormat_Depth24Plus;
        depthViewDesc.dimension = WGPUTextureViewDimension_2D;
        depthViewDesc.mipLevelCount = 1;
        depthViewDesc.arrayLayerCount = 1;
        depthTextureView_ = wgpuTextureCreateView(depthTexture_, &depthViewDesc);

        // Regular sampler for blit
        WGPUSamplerDescriptor samplerDesc = {};
        samplerDesc.addressModeU = WGPUAddressMode_ClampToEdge;
        samplerDesc.addressModeV = WGPUAddressMode_ClampToEdge;
        samplerDesc.magFilter = WGPUFilterMode_Linear;
        samplerDesc.minFilter = WGPUFilterMode_Linear;
        samplerDesc.maxAnisotropy = 1;
        sampler_ = wgpuDeviceCreateSampler(device, &samplerDesc);

        // Comparison sampler for shadow mapping
        WGPUSamplerDescriptor shadowSamplerDesc = {};
        shadowSamplerDesc.addressModeU = WGPUAddressMode_ClampToEdge;
        shadowSamplerDesc.addressModeV = WGPUAddressMode_ClampToEdge;
        shadowSamplerDesc.magFilter = WGPUFilterMode_Linear;
        shadowSamplerDesc.minFilter = WGPUFilterMode_Linear;
        shadowSamplerDesc.compare = WGPUCompareFunction_Less;
        shadowSamplerDesc.maxAnisotropy = 1;
        shadowSampler_ = wgpuDeviceCreateSampler(device, &shadowSamplerDesc);
    }

    void createShadowPipeline() {
        WGPUDevice device = ctx_.device();

        const char* shaderSource = R"(
struct Uniforms {
    mvp: mat4x4f,
}

@group(0) @binding(0) var<uniform> uniforms: Uniforms;

struct VertexInput {
    @location(0) position: vec3f,
    @location(1) normal: vec3f,
}

@vertex
fn vs_main(in: VertexInput) -> @builtin(position) vec4f {
    return uniforms.mvp * vec4f(in.position, 1.0);
}

@fragment
fn fs_main() {
    // No color output, just writing depth
}
)";

        WGPUShaderSourceWGSL wgslSource = {};
        wgslSource.chain.sType = WGPUSType_ShaderSourceWGSL;
        wgslSource.code = toStringView(shaderSource);

        WGPUShaderModuleDescriptor shaderDesc = {};
        shaderDesc.nextInChain = &wgslSource.chain;
        WGPUShaderModule shaderModule = wgpuDeviceCreateShaderModule(device, &shaderDesc);

        // Vertex attributes
        WGPUVertexAttribute attributes[2] = {};
        attributes[0].format = WGPUVertexFormat_Float32x3;
        attributes[0].offset = 0;
        attributes[0].shaderLocation = 0;
        attributes[1].format = WGPUVertexFormat_Float32x3;
        attributes[1].offset = 12;
        attributes[1].shaderLocation = 1;

        WGPUVertexBufferLayout vertexLayout = {};
        vertexLayout.arrayStride = 24;
        vertexLayout.stepMode = WGPUVertexStepMode_Vertex;
        vertexLayout.attributeCount = 2;
        vertexLayout.attributes = attributes;

        // Bind group layout
        WGPUBindGroupLayoutEntry layoutEntry = {};
        layoutEntry.binding = 0;
        layoutEntry.visibility = WGPUShaderStage_Vertex;
        layoutEntry.buffer.type = WGPUBufferBindingType_Uniform;

        WGPUBindGroupLayoutDescriptor layoutDesc = {};
        layoutDesc.entryCount = 1;
        layoutDesc.entries = &layoutEntry;
        WGPUBindGroupLayout bindGroupLayout = wgpuDeviceCreateBindGroupLayout(device, &layoutDesc);

        WGPUPipelineLayoutDescriptor pipelineLayoutDesc = {};
        pipelineLayoutDesc.bindGroupLayoutCount = 1;
        pipelineLayoutDesc.bindGroupLayouts = &bindGroupLayout;
        WGPUPipelineLayout pipelineLayout = wgpuDeviceCreatePipelineLayout(device, &pipelineLayoutDesc);

        // Depth stencil state
        WGPUDepthStencilState depthStencil = {};
        depthStencil.format = WGPUTextureFormat_Depth32Float;
        depthStencil.depthWriteEnabled = WGPUOptionalBool_True;
        depthStencil.depthCompare = WGPUCompareFunction_Less;

        // Pipeline
        WGPURenderPipelineDescriptor pipelineDesc = {};
        pipelineDesc.layout = pipelineLayout;
        pipelineDesc.vertex.module = shaderModule;
        pipelineDesc.vertex.entryPoint = toStringView("vs_main");
        pipelineDesc.vertex.bufferCount = 1;
        pipelineDesc.vertex.buffers = &vertexLayout;
        pipelineDesc.primitive.topology = WGPUPrimitiveTopology_TriangleList;
        pipelineDesc.primitive.cullMode = WGPUCullMode_Back;
        pipelineDesc.depthStencil = &depthStencil;
        pipelineDesc.multisample.count = 1;
        pipelineDesc.multisample.mask = ~0u;

        shadowPipeline_ = wgpuDeviceCreateRenderPipeline(device, &pipelineDesc);

        // Bind group
        WGPUBindGroupEntry bindEntry = {};
        bindEntry.binding = 0;
        bindEntry.buffer = shadowUniformBuffer_;
        bindEntry.size = 64;

        WGPUBindGroupDescriptor bindGroupDesc = {};
        bindGroupDesc.layout = bindGroupLayout;
        bindGroupDesc.entryCount = 1;
        bindGroupDesc.entries = &bindEntry;
        shadowBindGroup_ = wgpuDeviceCreateBindGroup(device, &bindGroupDesc);

        wgpuBindGroupLayoutRelease(bindGroupLayout);
        wgpuPipelineLayoutRelease(pipelineLayout);
        wgpuShaderModuleRelease(shaderModule);
    }

    void createScenePipeline() {
        WGPUDevice device = ctx_.device();

        const char* shaderSource = R"(
struct Uniforms {
    cameraMVP: mat4x4f,
    lightMVP: mat4x4f,
    lightPos: vec4f,
}

@group(0) @binding(0) var<uniform> uniforms: Uniforms;
@group(0) @binding(1) var shadowMap: texture_depth_2d;
@group(0) @binding(2) var shadowSampler: sampler_comparison;

struct VertexInput {
    @location(0) position: vec3f,
    @location(1) normal: vec3f,
}

struct VertexOutput {
    @builtin(position) position: vec4f,
    @location(0) worldPos: vec3f,
    @location(1) normal: vec3f,
    @location(2) shadowCoord: vec4f,
}

@vertex
fn vs_main(in: VertexInput) -> VertexOutput {
    var out: VertexOutput;
    out.position = uniforms.cameraMVP * vec4f(in.position, 1.0);
    out.worldPos = in.position;
    out.normal = in.normal;
    // Transform position to light space
    out.shadowCoord = uniforms.lightMVP * vec4f(in.position, 1.0);
    return out;
}

@fragment
fn fs_main(in: VertexOutput) -> @location(0) vec4f {
    // Transform shadow coord from clip space to texture space
    let shadowNDC = in.shadowCoord.xyz / in.shadowCoord.w;
    let shadowUV = shadowNDC.xy * 0.5 + 0.5;
    let shadowDepth = shadowNDC.z;

    // PCF shadow sampling (3x3 kernel)
    let texelSize = 1.0 / 1024.0;
    var shadow = 0.0;
    for (var x = -1; x <= 1; x++) {
        for (var y = -1; y <= 1; y++) {
            let offset = vec2f(f32(x), f32(y)) * texelSize;
            shadow += textureSampleCompare(shadowMap, shadowSampler, shadowUV + offset, shadowDepth - 0.005);
        }
    }
    shadow /= 9.0;

    // Simple diffuse lighting
    let lightDir = normalize(uniforms.lightPos.xyz - in.worldPos);
    let ndotl = max(dot(in.normal, lightDir), 0.0);

    // Base colors: cube is red, plane is gray
    var baseColor: vec3f;
    if (abs(in.worldPos.y + 0.5) < 0.01) {
        baseColor = vec3f(0.5, 0.5, 0.5); // Plane
    } else {
        baseColor = vec3f(0.8, 0.2, 0.2); // Cube
    }

    let ambient = 0.2;
    let diffuse = ndotl * shadow;
    let finalColor = baseColor * (ambient + diffuse * 0.8);

    return vec4f(finalColor, 1.0);
}
)";

        WGPUShaderSourceWGSL wgslSource = {};
        wgslSource.chain.sType = WGPUSType_ShaderSourceWGSL;
        wgslSource.code = toStringView(shaderSource);

        WGPUShaderModuleDescriptor shaderDesc = {};
        shaderDesc.nextInChain = &wgslSource.chain;
        WGPUShaderModule shaderModule = wgpuDeviceCreateShaderModule(device, &shaderDesc);

        // Vertex attributes
        WGPUVertexAttribute attributes[2] = {};
        attributes[0].format = WGPUVertexFormat_Float32x3;
        attributes[0].offset = 0;
        attributes[0].shaderLocation = 0;
        attributes[1].format = WGPUVertexFormat_Float32x3;
        attributes[1].offset = 12;
        attributes[1].shaderLocation = 1;

        WGPUVertexBufferLayout vertexLayout = {};
        vertexLayout.arrayStride = 24;
        vertexLayout.stepMode = WGPUVertexStepMode_Vertex;
        vertexLayout.attributeCount = 2;
        vertexLayout.attributes = attributes;

        // Bind group layout
        WGPUBindGroupLayoutEntry layoutEntries[3] = {};
        layoutEntries[0].binding = 0;
        layoutEntries[0].visibility = WGPUShaderStage_Vertex | WGPUShaderStage_Fragment;
        layoutEntries[0].buffer.type = WGPUBufferBindingType_Uniform;

        layoutEntries[1].binding = 1;
        layoutEntries[1].visibility = WGPUShaderStage_Fragment;
        layoutEntries[1].texture.sampleType = WGPUTextureSampleType_Depth;
        layoutEntries[1].texture.viewDimension = WGPUTextureViewDimension_2D;

        layoutEntries[2].binding = 2;
        layoutEntries[2].visibility = WGPUShaderStage_Fragment;
        layoutEntries[2].sampler.type = WGPUSamplerBindingType_Comparison;

        WGPUBindGroupLayoutDescriptor layoutDesc = {};
        layoutDesc.entryCount = 3;
        layoutDesc.entries = layoutEntries;
        WGPUBindGroupLayout bindGroupLayout = wgpuDeviceCreateBindGroupLayout(device, &layoutDesc);

        WGPUPipelineLayoutDescriptor pipelineLayoutDesc = {};
        pipelineLayoutDesc.bindGroupLayoutCount = 1;
        pipelineLayoutDesc.bindGroupLayouts = &bindGroupLayout;
        WGPUPipelineLayout pipelineLayout = wgpuDeviceCreatePipelineLayout(device, &pipelineLayoutDesc);

        // Color target
        WGPUColorTargetState colorTarget = {};
        colorTarget.format = WGPUTextureFormat_BGRA8Unorm;
        colorTarget.writeMask = WGPUColorWriteMask_All;

        WGPUFragmentState fragment = {};
        fragment.module = shaderModule;
        fragment.entryPoint = toStringView("fs_main");
        fragment.targetCount = 1;
        fragment.targets = &colorTarget;

        // Depth stencil state
        WGPUDepthStencilState depthStencil = {};
        depthStencil.format = WGPUTextureFormat_Depth24Plus;
        depthStencil.depthWriteEnabled = WGPUOptionalBool_True;
        depthStencil.depthCompare = WGPUCompareFunction_Less;

        // Pipeline
        WGPURenderPipelineDescriptor pipelineDesc = {};
        pipelineDesc.layout = pipelineLayout;
        pipelineDesc.vertex.module = shaderModule;
        pipelineDesc.vertex.entryPoint = toStringView("vs_main");
        pipelineDesc.vertex.bufferCount = 1;
        pipelineDesc.vertex.buffers = &vertexLayout;
        pipelineDesc.primitive.topology = WGPUPrimitiveTopology_TriangleList;
        pipelineDesc.primitive.cullMode = WGPUCullMode_Back;
        pipelineDesc.fragment = &fragment;
        pipelineDesc.depthStencil = &depthStencil;
        pipelineDesc.multisample.count = 1;
        pipelineDesc.multisample.mask = ~0u;

        scenePipeline_ = wgpuDeviceCreateRenderPipeline(device, &pipelineDesc);

        // Bind group
        WGPUBindGroupEntry bindEntries[3] = {};
        bindEntries[0].binding = 0;
        bindEntries[0].buffer = sceneUniformBuffer_;
        bindEntries[0].size = 256;

        bindEntries[1].binding = 1;
        bindEntries[1].textureView = shadowMapView_;

        bindEntries[2].binding = 2;
        bindEntries[2].sampler = shadowSampler_;

        WGPUBindGroupDescriptor bindGroupDesc = {};
        bindGroupDesc.layout = bindGroupLayout;
        bindGroupDesc.entryCount = 3;
        bindGroupDesc.entries = bindEntries;
        sceneBindGroup_ = wgpuDeviceCreateBindGroup(device, &bindGroupDesc);

        wgpuBindGroupLayoutRelease(bindGroupLayout);
        wgpuPipelineLayoutRelease(pipelineLayout);
        wgpuShaderModuleRelease(shaderModule);
    }

    void createBlitPipeline() {
        WGPUDevice device = ctx_.device();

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

        WGPUShaderSourceWGSL wgslSource = {};
        wgslSource.chain.sType = WGPUSType_ShaderSourceWGSL;
        wgslSource.code = toStringView(blitShaderSource);

        WGPUShaderModuleDescriptor shaderDesc = {};
        shaderDesc.nextInChain = &wgslSource.chain;
        WGPUShaderModule shaderModule = wgpuDeviceCreateShaderModule(device, &shaderDesc);

        // Bind group layout
        WGPUBindGroupLayoutEntry layoutEntries[2] = {};
        layoutEntries[0].binding = 0;
        layoutEntries[0].visibility = WGPUShaderStage_Fragment;
        layoutEntries[0].texture.sampleType = WGPUTextureSampleType_Float;
        layoutEntries[0].texture.viewDimension = WGPUTextureViewDimension_2D;

        layoutEntries[1].binding = 1;
        layoutEntries[1].visibility = WGPUShaderStage_Fragment;
        layoutEntries[1].sampler.type = WGPUSamplerBindingType_Filtering;

        WGPUBindGroupLayoutDescriptor layoutDesc = {};
        layoutDesc.entryCount = 2;
        layoutDesc.entries = layoutEntries;
        WGPUBindGroupLayout bindGroupLayout = wgpuDeviceCreateBindGroupLayout(device, &layoutDesc);

        WGPUPipelineLayoutDescriptor pipelineLayoutDesc = {};
        pipelineLayoutDesc.bindGroupLayoutCount = 1;
        pipelineLayoutDesc.bindGroupLayouts = &bindGroupLayout;
        WGPUPipelineLayout pipelineLayout = wgpuDeviceCreatePipelineLayout(device, &pipelineLayoutDesc);

        WGPUColorTargetState colorTarget = {};
        colorTarget.format = window_->surfaceFormat();
        colorTarget.writeMask = WGPUColorWriteMask_All;

        WGPUFragmentState fragment = {};
        fragment.module = shaderModule;
        fragment.entryPoint = toStringView("fs_main");
        fragment.targetCount = 1;
        fragment.targets = &colorTarget;

        WGPURenderPipelineDescriptor pipelineDesc = {};
        pipelineDesc.layout = pipelineLayout;
        pipelineDesc.vertex.module = shaderModule;
        pipelineDesc.vertex.entryPoint = toStringView("vs_main");
        pipelineDesc.primitive.topology = WGPUPrimitiveTopology_TriangleList;
        pipelineDesc.fragment = &fragment;
        pipelineDesc.multisample.count = 1;
        pipelineDesc.multisample.mask = ~0u;

        blitPipeline_ = wgpuDeviceCreateRenderPipeline(device, &pipelineDesc);

        // Bind group
        WGPUBindGroupEntry bindEntries[2] = {};
        bindEntries[0].binding = 0;
        bindEntries[0].textureView = colorTextureView_;

        bindEntries[1].binding = 1;
        bindEntries[1].sampler = sampler_;

        WGPUBindGroupDescriptor bindGroupDesc = {};
        bindGroupDesc.layout = bindGroupLayout;
        bindGroupDesc.entryCount = 2;
        bindGroupDesc.entries = bindEntries;
        blitBindGroup_ = wgpuDeviceCreateBindGroup(device, &bindGroupDesc);

        wgpuBindGroupLayoutRelease(bindGroupLayout);
        wgpuPipelineLayoutRelease(pipelineLayout);
        wgpuShaderModuleRelease(shaderModule);
    }

    // Matrix math helpers
    static void lookAt(float* out, float eyeX, float eyeY, float eyeZ,
                       float centerX, float centerY, float centerZ,
                       float upX, float upY, float upZ) {
        float fx = centerX - eyeX, fy = centerY - eyeY, fz = centerZ - eyeZ;
        float len = std::sqrt(fx*fx + fy*fy + fz*fz);
        fx /= len; fy /= len; fz /= len;

        float sx = fy * upZ - fz * upY;
        float sy = fz * upX - fx * upZ;
        float sz = fx * upY - fy * upX;
        len = std::sqrt(sx*sx + sy*sy + sz*sz);
        sx /= len; sy /= len; sz /= len;

        float ux = sy * fz - sz * fy;
        float uy = sz * fx - sx * fz;
        float uz = sx * fy - sy * fx;

        out[0] = sx;  out[1] = ux;  out[2] = -fx;  out[3] = 0;
        out[4] = sy;  out[5] = uy;  out[6] = -fy;  out[7] = 0;
        out[8] = sz;  out[9] = uz;  out[10] = -fz; out[11] = 0;
        out[12] = -(sx*eyeX + sy*eyeY + sz*eyeZ);
        out[13] = -(ux*eyeX + uy*eyeY + uz*eyeZ);
        out[14] = fx*eyeX + fy*eyeY + fz*eyeZ;
        out[15] = 1;
    }

    static void perspective(float* out, float fovy, float aspect, float near, float far) {
        float f = 1.0f / std::tan(fovy / 2.0f);
        std::memset(out, 0, 64);
        out[0] = f / aspect;
        out[5] = f;
        out[10] = (far + near) / (near - far);
        out[11] = -1;
        out[14] = (2 * far * near) / (near - far);
    }

    static void orthographic(float* out, float left, float right, float bottom, float top, float near, float far) {
        std::memset(out, 0, 64);
        out[0] = 2.0f / (right - left);
        out[5] = 2.0f / (top - bottom);
        out[10] = -2.0f / (far - near);
        out[12] = -(right + left) / (right - left);
        out[13] = -(top + bottom) / (top - bottom);
        out[14] = -(far + near) / (far - near);
        out[15] = 1.0f;
    }

    static void multiplyMatrix(float* out, const float* a, const float* b) {
        float tmp[16];
        for (int i = 0; i < 4; i++) {
            for (int j = 0; j < 4; j++) {
                tmp[j*4 + i] = 0;
                for (int k = 0; k < 4; k++) {
                    tmp[j*4 + i] += a[k*4 + i] * b[j*4 + k];
                }
            }
        }
        std::memcpy(out, tmp, 64);
    }
};
