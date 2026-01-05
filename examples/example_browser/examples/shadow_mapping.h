#pragma once

#include "../example.h"
#include "../orbit_controls.h"
#include <imgui.h>
#include <webgpu/webgpu.h>
#include <cstring>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

// Shadow Mapping Example
// Demonstrates:
// - Multi-pass rendering (shadow pass + scene pass)
// - Depth texture sampling with comparison sampler
// - Rendering from light's perspective
// - MSAA support

class ShadowMappingExample : public Example {
public:
    explicit ShadowMappingExample(mgfx::Context& ctx) : ctx_(ctx), window_(ctx.windows()[0]) {
        orbitControls_.setDistance(8.0f);
        orbitControls_.setPitch(0.6f);  // Look down at the scene
        orbitControls_.setTarget(glm::vec3(0.0f, -0.25f, 0.0f));  // Center between cube and ground
        createResources();
        createShadowPipeline();
        createScenePipeline();
        createBlitPipeline();
    }

    ~ShadowMappingExample() override {
        releaseBlitResources();
        releaseSceneResources();
        releaseShadowResources();
        releaseOffscreenResources();
        releaseShadowMapResources();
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

        // Check if MSAA setting or window size changed
        uint32_t w = static_cast<uint32_t>(window_->pixelWidth());
        uint32_t h = static_cast<uint32_t>(window_->pixelHeight());
        if (pendingSampleCount_ != sampleCount_ || w != textureWidth_ || h != textureHeight_) {
            sampleCount_ = pendingSampleCount_;
            recreateForMSAA();
        }
    }

    void onRender(WGPURenderPassEncoder encoder) override {
        // Update light position (orbiting)
        float lightAngle = time_ * 0.5f;
        glm::vec3 lightPos(std::cos(lightAngle) * 4.0f, 5.0f, std::sin(lightAngle) * 4.0f);

        // Light view matrix (looking at origin)
        glm::mat4 lightView = glm::lookAt(lightPos, glm::vec3(0.0f), glm::vec3(0.0f, 1.0f, 0.0f));

        // Light projection (orthographic for directional light)
        // Use ZO (Zero to One) depth range for WebGPU
        glm::mat4 lightProj = glm::orthoZO(-5.0f, 5.0f, -5.0f, 5.0f, 0.1f, 20.0f);

        // Light MVP
        glm::mat4 lightMVP = lightProj * lightView;

        // Camera view matrix from orbit controls
        glm::mat4 camView = orbitControls_.getViewMatrix();

        // Camera projection - use ZO depth range for WebGPU
        float aspect = static_cast<float>(textureWidth_) / static_cast<float>(textureHeight_);
        glm::mat4 camProj = glm::perspectiveZO(glm::radians(45.0f), aspect, 0.1f, 100.0f);

        // Camera MVP
        glm::mat4 camMVP = camProj * camView;

        // Update shadow uniform buffer (light MVP)
        wgpuQueueWriteBuffer(ctx_.queue(), shadowUniformBuffer_, 0, glm::value_ptr(lightMVP), 64);

        // Scene uniforms: camera MVP + light MVP + light position
        struct {
            float cameraMVP[16];
            float lightMVP[16];
            float lightPos[4];
        } sceneUniforms;
        std::memcpy(sceneUniforms.cameraMVP, glm::value_ptr(camMVP), 64);
        std::memcpy(sceneUniforms.lightMVP, glm::value_ptr(lightMVP), 64);
        sceneUniforms.lightPos[0] = lightPos.x;
        sceneUniforms.lightPos[1] = lightPos.y;
        sceneUniforms.lightPos[2] = lightPos.z;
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
#ifdef MGFX_HAS_IMGUI
        const char* msaaOptions[] = { "1x (Off)", "4x" };
        int msaaIndex = (pendingSampleCount_ == 4) ? 1 : 0;
        if (ImGui::Combo("MSAA", &msaaIndex, msaaOptions, 2)) {
            pendingSampleCount_ = (msaaIndex == 1) ? 4 : 1;
        }
#endif
    }

    bool onEvent(const mgfx::Event& event) override {
        return orbitControls_.onEvent(event);
    }

private:
    OrbitControls orbitControls_;
    mgfx::Context& ctx_;
    mgfx::Window* window_;

    static constexpr uint32_t kShadowMapSize = 1024;

    float time_ = 0.0f;
    uint32_t sampleCount_ = 4;
    uint32_t pendingSampleCount_ = 4;
    uint32_t textureWidth_ = 0;
    uint32_t textureHeight_ = 0;

    WGPUBuffer vertexBuffer_ = nullptr;
    WGPUBuffer shadowUniformBuffer_ = nullptr;
    WGPUBuffer sceneUniformBuffer_ = nullptr;

    // MSAA textures (only when sampleCount > 1)
    WGPUTexture msaaTexture_ = nullptr;
    WGPUTextureView msaaTextureView_ = nullptr;
    WGPUTexture msaaDepthTexture_ = nullptr;
    WGPUTextureView msaaDepthTextureView_ = nullptr;

    // Resolve target / non-MSAA textures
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
    WGPUBindGroupLayout sceneBindGroupLayout_ = nullptr;
    WGPURenderPipeline scenePipeline_ = nullptr;
    WGPUBindGroup sceneBindGroup_ = nullptr;
    WGPUBindGroupLayout blitBindGroupLayout_ = nullptr;
    WGPURenderPipeline blitPipeline_ = nullptr;
    WGPUBindGroup blitBindGroup_ = nullptr;

    void releaseOffscreenResources() {
        // Note: Shadow map resources (shadowMapTexture_, shadowMapView_, shadowSampler_)
        // are NOT released here as they don't depend on MSAA or window size
        if (msaaTextureView_) { wgpuTextureViewRelease(msaaTextureView_); msaaTextureView_ = nullptr; }
        if (msaaTexture_) { wgpuTextureRelease(msaaTexture_); msaaTexture_ = nullptr; }
        if (msaaDepthTextureView_) { wgpuTextureViewRelease(msaaDepthTextureView_); msaaDepthTextureView_ = nullptr; }
        if (msaaDepthTexture_) { wgpuTextureRelease(msaaDepthTexture_); msaaDepthTexture_ = nullptr; }
        if (colorTextureView_) { wgpuTextureViewRelease(colorTextureView_); colorTextureView_ = nullptr; }
        if (colorTexture_) { wgpuTextureRelease(colorTexture_); colorTexture_ = nullptr; }
        if (depthTextureView_) { wgpuTextureViewRelease(depthTextureView_); depthTextureView_ = nullptr; }
        if (depthTexture_) { wgpuTextureRelease(depthTexture_); depthTexture_ = nullptr; }
        if (sampler_) { wgpuSamplerRelease(sampler_); sampler_ = nullptr; }
    }

    void releaseShadowMapResources() {
        if (shadowMapView_) { wgpuTextureViewRelease(shadowMapView_); shadowMapView_ = nullptr; }
        if (shadowMapTexture_) { wgpuTextureRelease(shadowMapTexture_); shadowMapTexture_ = nullptr; }
        if (shadowSampler_) { wgpuSamplerRelease(shadowSampler_); shadowSampler_ = nullptr; }
    }

    void releaseShadowResources() {
        if (shadowBindGroup_) { wgpuBindGroupRelease(shadowBindGroup_); shadowBindGroup_ = nullptr; }
        if (shadowPipeline_) { wgpuRenderPipelineRelease(shadowPipeline_); shadowPipeline_ = nullptr; }
    }

    void releaseSceneResources() {
        if (sceneBindGroup_) { wgpuBindGroupRelease(sceneBindGroup_); sceneBindGroup_ = nullptr; }
        if (scenePipeline_) { wgpuRenderPipelineRelease(scenePipeline_); scenePipeline_ = nullptr; }
        if (sceneBindGroupLayout_) { wgpuBindGroupLayoutRelease(sceneBindGroupLayout_); sceneBindGroupLayout_ = nullptr; }
    }

    void releaseBlitResources() {
        if (blitBindGroup_) { wgpuBindGroupRelease(blitBindGroup_); blitBindGroup_ = nullptr; }
        if (blitPipeline_) { wgpuRenderPipelineRelease(blitPipeline_); blitPipeline_ = nullptr; }
        if (blitBindGroupLayout_) { wgpuBindGroupLayoutRelease(blitBindGroupLayout_); blitBindGroupLayout_ = nullptr; }
    }

    void recreateForMSAA() {
        releaseBlitResources();
        releaseSceneResources();
        releaseOffscreenResources();
        createResources();
        createScenePipeline();
        createBlitPipeline();
    }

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
        // Only draw cube (36 vertices) to shadow map - plane is shadow receiver, not caster
        wgpuRenderPassEncoderDraw(pass, 36, 1, 0, 0);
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
        colorAttachment.depthSlice = WGPU_DEPTH_SLICE_UNDEFINED;
        colorAttachment.loadOp = WGPULoadOp_Clear;
        colorAttachment.clearValue = {0.1f, 0.1f, 0.15f, 1.0f};

        WGPURenderPassDepthStencilAttachment depthAttachment = {};
        depthAttachment.depthLoadOp = WGPULoadOp_Clear;
        depthAttachment.depthStoreOp = WGPUStoreOp_Store;
        depthAttachment.depthClearValue = 1.0f;

        if (sampleCount_ > 1) {
            colorAttachment.view = msaaTextureView_;
            colorAttachment.resolveTarget = colorTextureView_;
            colorAttachment.storeOp = WGPUStoreOp_Discard;
            depthAttachment.view = msaaDepthTextureView_;
        } else {
            colorAttachment.view = colorTextureView_;
            colorAttachment.storeOp = WGPUStoreOp_Store;
            depthAttachment.view = depthTextureView_;
        }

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

        // Only create buffers on first call
        if (!vertexBuffer_) {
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
        // Winding order reversed so front face is visible from above
        float planeVertices[] = {
            -3.0f, -0.5f, -3.0f,  0, 1, 0,
             3.0f, -0.5f,  3.0f,  0, 1, 0,
             3.0f, -0.5f, -3.0f,  0, 1, 0,
            -3.0f, -0.5f, -3.0f,  0, 1, 0,
            -3.0f, -0.5f,  3.0f,  0, 1, 0,
             3.0f, -0.5f,  3.0f,  0, 1, 0,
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

        // Update texture dimensions from window
        textureWidth_ = static_cast<uint32_t>(window_->pixelWidth());
        textureHeight_ = static_cast<uint32_t>(window_->pixelHeight());
        if (textureWidth_ == 0) textureWidth_ = 1;
        if (textureHeight_ == 0) textureHeight_ = 1;

        // MSAA textures (only if sampleCount > 1)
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

            // MSAA depth texture
            WGPUTextureDescriptor msaaDepthDesc = {};
            msaaDepthDesc.size = {textureWidth_, textureHeight_, 1};
            msaaDepthDesc.format = WGPUTextureFormat_Depth24Plus;
            msaaDepthDesc.usage = WGPUTextureUsage_RenderAttachment;
            msaaDepthDesc.dimension = WGPUTextureDimension_2D;
            msaaDepthDesc.mipLevelCount = 1;
            msaaDepthDesc.sampleCount = sampleCount_;
            msaaDepthTexture_ = wgpuDeviceCreateTexture(device, &msaaDepthDesc);

            WGPUTextureViewDescriptor msaaDepthViewDesc = {};
            msaaDepthViewDesc.format = WGPUTextureFormat_Depth24Plus;
            msaaDepthViewDesc.dimension = WGPUTextureViewDimension_2D;
            msaaDepthViewDesc.mipLevelCount = 1;
            msaaDepthViewDesc.arrayLayerCount = 1;
            msaaDepthTextureView_ = wgpuTextureCreateView(msaaDepthTexture_, &msaaDepthViewDesc);
        }

        // Color texture for scene rendering (resolve target)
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

        // Depth texture for scene rendering (for non-MSAA mode)
        if (sampleCount_ == 1) {
            WGPUTextureDescriptor depthTexDesc = {};
            depthTexDesc.size = {textureWidth_, textureHeight_, 1};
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
        }

        // Regular sampler for blit
        WGPUSamplerDescriptor samplerDesc = {};
        samplerDesc.addressModeU = WGPUAddressMode_ClampToEdge;
        samplerDesc.addressModeV = WGPUAddressMode_ClampToEdge;
        samplerDesc.magFilter = WGPUFilterMode_Linear;
        samplerDesc.minFilter = WGPUFilterMode_Linear;
        samplerDesc.maxAnisotropy = 1;
        sampler_ = wgpuDeviceCreateSampler(device, &samplerDesc);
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
    @location(2) shadowPos: vec3f,
}

@vertex
fn vs_main(in: VertexInput) -> VertexOutput {
    var out: VertexOutput;
    out.position = uniforms.cameraMVP * vec4f(in.position, 1.0);
    out.worldPos = in.position;
    out.normal = in.normal;

    // Transform position to light space
    let posFromLight = uniforms.lightMVP * vec4f(in.position, 1.0);
    // Convert XY from clip space (-1,1) to texture space (0,1), flip Y for WebGPU
    // Z is already in (0,1) range with ZO projection
    out.shadowPos = vec3f(
        posFromLight.xy * vec2f(0.5, -0.5) + vec2f(0.5),
        posFromLight.z
    );
    return out;
}

@fragment
fn fs_main(in: VertexOutput) -> @location(0) vec4f {
    // PCF shadow sampling (3x3 kernel)
    let texelSize = 1.0 / 1024.0;
    var visibility = 0.0;
    for (var y = -1; y <= 1; y++) {
        for (var x = -1; x <= 1; x++) {
            let offset = vec2f(f32(x), f32(y)) * texelSize;
            visibility += textureSampleCompare(
                shadowMap, shadowSampler,
                in.shadowPos.xy + offset,
                in.shadowPos.z - 0.007  // Bias to reduce shadow acne
            );
        }
    }
    visibility /= 9.0;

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
    let diffuse = ndotl * visibility;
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
        pipelineDesc.multisample.count = sampleCount_;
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
};
