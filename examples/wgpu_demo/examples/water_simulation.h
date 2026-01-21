#pragma once

#include "../example.h"
#include "../orbit_controls.h"
#include <imgui.h>
#include <cmath>
#include <cstring>
#include <random>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

// stb_image.h is already included via gltf_model.h in the wgpu_demo

// WebGPU Water Simulation - Full implementation
// Features:
// - Heightfield-based water physics using wave equation
// - Pool geometry with tiled walls and floor
// - Caustics rendering on pool floor
// - Ray-traced reflections and refractions
// - Interactive sphere with buoyancy physics
// - Interactive mouse clicks to create ripples
class WaterSimulationExample : public Example {
public:
    explicit WaterSimulationExample(mgfx::Context& ctx) : ctx_(ctx), window_(ctx.windows()[0]) {
        createDepthTexture();
        createWaterTextures();
        createTileTexture();
        createCausticsTexture();
        createSimulationPipelines();
        createPoolPipeline();
        createSpherePipeline();
        createWaterMeshPipeline();
        createBuffers();
        createPrebuiltBindGroups();

        // Add initial drops to start with some ripples
        addWaterDrop(0.0f, 0.0f, 0.08f, 0.2f);

        // Initialize sphere
        spherePos_ = glm::vec3(0.0f, 0.5f, 0.0f);
        sphereVel_ = glm::vec3(0.0f);
    }

    ~WaterSimulationExample() override {
        releaseResources();
    }

    const char* name() const override { return "Water Simulation"; }

    const char* description() const override {
        return "Real-time water simulation:\n"
               "- GPU heightfield wave equation\n"
               "- Ray-traced reflections/refractions\n"
               "- Caustics on pool floor\n"
               "- Interactive sphere with buoyancy\n"
               "- Click water to create ripples\n"
               "- Click sphere to push it\n"
               "- Drag to rotate camera";
    }

    void onUpdate(float deltaTime) override {
        // Clamp delta time to avoid huge jumps
        deltaTime = std::min(deltaTime, 0.05f);

        // Add random drops over time
        dropTimer_ += deltaTime;
        if (dropTimer_ > 1.5f) {
            addRandomDrop();
            dropTimer_ = 0.0f;
        }

        // Update sphere physics (save old position for water displacement)
        if (!paused_) {
            sphereOldPos_ = spherePos_;
            updateSpherePhysics(deltaTime);
        }

        // Run water simulation
        if (!paused_) {
            runWaterSimulation();
            sphereOldPos_ = spherePos_;  // Reset for next frame
        }

        // Update uniforms
        updateUniforms();
    }

    void onRender(WGPURenderPassEncoder encoder) override {
        // Note: The example browser sets up its own render pass without depth.
        // We need to render to our own depth-enabled pass first, then blit.
        // For simplicity in this example, we render directly but lose proper depth testing.
        // A full implementation would use a separate render target.

        // Draw pool (walls and floor)
        if (poolPipeline_ && sceneBindGroupForWater_) {
            wgpuRenderPassEncoderSetPipeline(encoder, poolPipeline_);
            wgpuRenderPassEncoderSetBindGroup(encoder, 0, sceneBindGroupForWater_, 0, nullptr);
            wgpuRenderPassEncoderSetVertexBuffer(encoder, 0, poolVertexBuffer_, 0, WGPU_WHOLE_SIZE);
            wgpuRenderPassEncoderSetIndexBuffer(encoder, poolIndexBuffer_, WGPUIndexFormat_Uint16, 0, WGPU_WHOLE_SIZE);
            wgpuRenderPassEncoderDrawIndexed(encoder, poolIndexCount_, 1, 0, 0, 0);
        }

        // Draw sphere
        if (spherePipeline_ && sphereBindGroup_) {
            wgpuRenderPassEncoderSetPipeline(encoder, spherePipeline_);
            wgpuRenderPassEncoderSetBindGroup(encoder, 0, sphereBindGroup_, 0, nullptr);
            wgpuRenderPassEncoderSetVertexBuffer(encoder, 0, sphereVertexBuffer_, 0, WGPU_WHOLE_SIZE);
            wgpuRenderPassEncoderSetIndexBuffer(encoder, sphereIndexBuffer_, WGPUIndexFormat_Uint16, 0, WGPU_WHOLE_SIZE);
            wgpuRenderPassEncoderDrawIndexed(encoder, sphereIndexCount_, 1, 0, 0, 0);
        }

        // Draw water surface
        if (waterMeshPipeline_ && sceneBindGroupForWater_) {
            wgpuRenderPassEncoderSetPipeline(encoder, waterMeshPipeline_);
            wgpuRenderPassEncoderSetBindGroup(encoder, 0, sceneBindGroupForWater_, 0, nullptr);
            wgpuRenderPassEncoderSetVertexBuffer(encoder, 0, waterMeshVertexBuffer_, 0, WGPU_WHOLE_SIZE);
            wgpuRenderPassEncoderSetIndexBuffer(encoder, waterMeshIndexBuffer_, WGPUIndexFormat_Uint16, 0, WGPU_WHOLE_SIZE);
            wgpuRenderPassEncoderDrawIndexed(encoder, waterMeshIndexCount_, 1, 0, 0, 0);
        }
    }

    void onImGui() override {
#ifdef MGFX_HAS_IMGUI
        ImGui::Text("Water Settings");
        ImGui::SliderFloat("Drop Strength", &dropStrength_, 0.1f, 1.0f);

        ImGui::Separator();
        ImGui::Text("Sphere Settings");
        ImGui::SliderFloat("Sphere Radius", &sphereRadius_, 0.1f, 0.4f);
        ImGui::SliderFloat("Gravity", &gravity_, 0.5f, 3.0f);

        ImGui::Separator();
        ImGui::Checkbox("Paused", &paused_);
        if (ImGui::Button("Add Random Drop")) {
            addRandomDrop();
        }
        if (ImGui::Button("Reset Water")) {
            resetWater();
        }
        if (ImGui::Button("Reset Sphere")) {
            spherePos_ = glm::vec3(0.0f, 0.5f, 0.0f);
            sphereVel_ = glm::vec3(0.0f);
        }
#endif
    }

    void onResize(int width, int height) override {
        if (width > 0 && height > 0) {
            createDepthTexture();
        }
    }

    bool onEvent(const mgfx::Event& event) override {
        // Handle orbit controls first
        if (orbitControls_.onEvent(event)) {
            return true;
        }

        // Handle mouse clicks for water drops
        if (event.type == mgfx::Event::Type::MouseButtonDown && event.button.button == 1) {
            // Ray cast from mouse position
            glm::vec2 ndc;
            ndc.x = (event.button.x / static_cast<float>(window_->width())) * 2.0f - 1.0f;
            ndc.y = 1.0f - (event.button.y / static_cast<float>(window_->height())) * 2.0f;

            // Compute ray from camera
            glm::mat4 view = orbitControls_.getViewMatrix();
            glm::vec3 eye = orbitControls_.getPosition();
            float aspect = static_cast<float>(window_->width()) / static_cast<float>(window_->height());
            glm::mat4 proj = glm::perspective(glm::radians(45.0f), aspect, 0.1f, 100.0f);
            glm::mat4 invViewProj = glm::inverse(proj * view);

            glm::vec4 nearPoint = invViewProj * glm::vec4(ndc.x, ndc.y, -1.0f, 1.0f);
            nearPoint /= nearPoint.w;
            glm::vec4 farPoint = invViewProj * glm::vec4(ndc.x, ndc.y, 1.0f, 1.0f);
            farPoint /= farPoint.w;

            glm::vec3 rayDir = glm::normalize(glm::vec3(farPoint) - glm::vec3(nearPoint));

            // Check sphere intersection first
            float sphereT = intersectSphere(eye, rayDir, spherePos_, sphereRadius_);
            if (sphereT > 0.0f) {
                // Push sphere
                glm::vec3 hitPoint = eye + rayDir * sphereT;
                glm::vec3 pushDir = glm::normalize(hitPoint - spherePos_);
                pushDir.y = 0.3f; // Add some upward component
                pushDir = glm::normalize(pushDir);
                sphereVel_ += pushDir * 2.0f;
                return true;
            }

            // Intersect with water plane (y = 0)
            if (std::abs(rayDir.y) > 0.001f) {
                float t = -eye.y / rayDir.y;
                if (t > 0.0f) {
                    glm::vec3 hitPoint = eye + rayDir * t;
                    // Check if within pool bounds
                    if (std::abs(hitPoint.x) < kPoolSize && std::abs(hitPoint.z) < kPoolSize) {
                        // Convert to water coordinates (-1 to 1)
                        float wx = hitPoint.x / kPoolSize;
                        float wy = hitPoint.z / kPoolSize;
                        addWaterDrop(wx, wy, 0.04f, dropStrength_);
                        return true;
                    }
                }
            }
        }

        return false;
    }

private:
    static constexpr uint32_t kWaterResolution = 256;
    static constexpr uint32_t kCausticsResolution = 512;
    static constexpr float kPoolSize = 1.0f;
    static constexpr float kPoolDepth = 0.8f;

    mgfx::Context& ctx_;
    mgfx::Window* window_;
    OrbitControls orbitControls_;

    // Simulation parameters
    float dropStrength_ = 0.4f;
    float dropTimer_ = 0.0f;
    bool paused_ = false;

    // Sphere physics
    glm::vec3 spherePos_{0.0f, 0.5f, 0.0f};
    glm::vec3 sphereOldPos_{0.0f, 0.5f, 0.0f};  // For water displacement
    glm::vec3 sphereVel_{0.0f};
    float sphereRadius_ = 0.2f;
    float gravity_ = 1.5f;

    // Depth texture
    WGPUTexture depthTexture_ = nullptr;
    WGPUTextureView depthView_ = nullptr;

    // Water textures (ping-pong)
    WGPUTexture waterTextureA_ = nullptr;
    WGPUTexture waterTextureB_ = nullptr;
    WGPUTextureView waterViewA_ = nullptr;
    WGPUTextureView waterViewB_ = nullptr;
    WGPUSampler waterSampler_ = nullptr;
    int waterStep_ = 0;

    // Tile texture for pool walls
    WGPUTexture tileTexture_ = nullptr;
    WGPUTextureView tileView_ = nullptr;
    WGPUSampler tileSampler_ = nullptr;

    // Caustics texture
    WGPUTexture causticsTexture_ = nullptr;
    WGPUTextureView causticsView_ = nullptr;

    // Simulation pipelines
    WGPURenderPipeline dropPipeline_ = nullptr;
    WGPURenderPipeline updatePipeline_ = nullptr;
    WGPURenderPipeline normalPipeline_ = nullptr;
    WGPURenderPipeline sphereInteractionPipeline_ = nullptr;
    WGPUBindGroupLayout simBindGroupLayout_ = nullptr;
    WGPUBuffer simUniformBuffer_ = nullptr;

    // Pool rendering
    WGPURenderPipeline poolPipeline_ = nullptr;
    WGPUShaderModule poolShader_ = nullptr;
    WGPUBuffer poolVertexBuffer_ = nullptr;
    WGPUBuffer poolIndexBuffer_ = nullptr;
    uint32_t poolIndexCount_ = 0;

    // Sphere rendering
    WGPURenderPipeline spherePipeline_ = nullptr;
    WGPUShaderModule sphereShader_ = nullptr;
    WGPUBuffer sphereVertexBuffer_ = nullptr;
    WGPUBuffer sphereIndexBuffer_ = nullptr;
    WGPUBuffer sphereUniformBuffer_ = nullptr;
    WGPUBindGroupLayout sphereBindGroupLayout_ = nullptr;
    WGPUBindGroup sphereBindGroup_ = nullptr;
    uint32_t sphereIndexCount_ = 0;

    // Water mesh rendering
    WGPURenderPipeline waterMeshPipeline_ = nullptr;
    WGPUShaderModule waterMeshShader_ = nullptr;
    WGPUBuffer waterMeshVertexBuffer_ = nullptr;
    WGPUBuffer waterMeshIndexBuffer_ = nullptr;
    uint32_t waterMeshIndexCount_ = 0;

    // Scene uniforms
    WGPUBuffer sceneUniformBuffer_ = nullptr;
    WGPUBindGroupLayout sceneBindGroupLayout_ = nullptr;

    // Pre-built bind groups for ping-pong (avoid per-frame recreation)
    WGPUBindGroup simBindGroupA_ = nullptr;  // Read from A
    WGPUBindGroup simBindGroupB_ = nullptr;  // Read from B
    WGPUBindGroup sceneBindGroupA_ = nullptr;  // Scene with water A
    WGPUBindGroup sceneBindGroupB_ = nullptr;  // Scene with water B
    WGPUBindGroup sceneBindGroupForWater_ = nullptr;  // Currently active

    // Pending drop
    bool hasPendingDrop_ = false;
    float pendingDropX_ = 0, pendingDropY_ = 0, pendingDropRadius_ = 0, pendingDropStrength_ = 0;

    void createDepthTexture() {
        WGPUDevice device = ctx_.device();

        // Release existing
        if (depthView_) wgpuTextureViewRelease(depthView_);
        if (depthTexture_) wgpuTextureRelease(depthTexture_);

        WGPUTextureDescriptor texDesc = {};
        texDesc.size = {static_cast<uint32_t>(window_->pixelWidth()),
                        static_cast<uint32_t>(window_->pixelHeight()), 1};
        texDesc.mipLevelCount = 1;
        texDesc.sampleCount = 1;
        texDesc.dimension = WGPUTextureDimension_2D;
        texDesc.format = WGPUTextureFormat_Depth24Plus;
        texDesc.usage = WGPUTextureUsage_RenderAttachment;

        depthTexture_ = wgpuDeviceCreateTexture(device, &texDesc);

        WGPUTextureViewDescriptor viewDesc = {};
        viewDesc.format = WGPUTextureFormat_Depth24Plus;
        viewDesc.dimension = WGPUTextureViewDimension_2D;
        viewDesc.mipLevelCount = 1;
        viewDesc.arrayLayerCount = 1;

        depthView_ = wgpuTextureCreateView(depthTexture_, &viewDesc);
    }

    void createWaterTextures() {
        WGPUDevice device = ctx_.device();

        // Water heightfield textures (RGBA16Float: r=height, g=velocity, ba=normal.xz)
        // Note: RGBA16Float supports filtering, unlike RGBA32Float
        WGPUTextureDescriptor texDesc = {};
        texDesc.size = {kWaterResolution, kWaterResolution, 1};
        texDesc.mipLevelCount = 1;
        texDesc.sampleCount = 1;
        texDesc.dimension = WGPUTextureDimension_2D;
        texDesc.format = WGPUTextureFormat_RGBA16Float;
        texDesc.usage = WGPUTextureUsage_TextureBinding | WGPUTextureUsage_RenderAttachment;

        waterTextureA_ = wgpuDeviceCreateTexture(device, &texDesc);
        waterTextureB_ = wgpuDeviceCreateTexture(device, &texDesc);

        WGPUTextureViewDescriptor viewDesc = {};
        viewDesc.format = WGPUTextureFormat_RGBA16Float;
        viewDesc.dimension = WGPUTextureViewDimension_2D;
        viewDesc.mipLevelCount = 1;
        viewDesc.arrayLayerCount = 1;

        waterViewA_ = wgpuTextureCreateView(waterTextureA_, &viewDesc);
        waterViewB_ = wgpuTextureCreateView(waterTextureB_, &viewDesc);

        // Water sampler (linear filtering for smooth rendering)
        WGPUSamplerDescriptor samplerDesc = {};
        samplerDesc.addressModeU = WGPUAddressMode_ClampToEdge;
        samplerDesc.addressModeV = WGPUAddressMode_ClampToEdge;
        samplerDesc.magFilter = WGPUFilterMode_Linear;
        samplerDesc.minFilter = WGPUFilterMode_Linear;
        samplerDesc.maxAnisotropy = 1;
        waterSampler_ = wgpuDeviceCreateSampler(device, &samplerDesc);
    }

    void createTileTexture() {
        WGPUDevice device = ctx_.device();

        // Load tile texture from file
        int width, height, channels;
        const char* tilePath = "examples/wgpu_demo/resources/tiles.jpg";
        unsigned char* data = stbi_load(tilePath, &width, &height, &channels, 4);

        if (!data) {
            // Fallback to procedural texture if file not found
            printf("Warning: Could not load %s, using procedural tiles\n", tilePath);
            width = height = 128;
            data = static_cast<unsigned char*>(malloc(width * height * 4));
            for (int y = 0; y < height; y++) {
                for (int x = 0; x < width; x++) {
                    int idx = (y * width + x) * 4;
                    bool groutX = (x % 16) < 1;
                    bool groutY = (y % 16) < 1;
                    if (groutX || groutY) {
                        data[idx] = data[idx+1] = data[idx+2] = 60;
                    } else {
                        data[idx] = data[idx+1] = data[idx+2] = static_cast<unsigned char>(200 + (rand() % 20));
                    }
                    data[idx + 3] = 255;
                }
            }
        }

        WGPUTextureDescriptor texDesc = {};
        texDesc.size = {static_cast<uint32_t>(width), static_cast<uint32_t>(height), 1};
        texDesc.mipLevelCount = 1;
        texDesc.sampleCount = 1;
        texDesc.dimension = WGPUTextureDimension_2D;
        texDesc.format = WGPUTextureFormat_RGBA8Unorm;
        texDesc.usage = WGPUTextureUsage_TextureBinding | WGPUTextureUsage_CopyDst;

        tileTexture_ = wgpuDeviceCreateTexture(device, &texDesc);

        WGPUTexelCopyTextureInfo dest = {};
        dest.texture = tileTexture_;

        WGPUTexelCopyBufferLayout layout = {};
        layout.bytesPerRow = static_cast<uint32_t>(width * 4);
        layout.rowsPerImage = static_cast<uint32_t>(height);

        WGPUExtent3D extent = {static_cast<uint32_t>(width), static_cast<uint32_t>(height), 1};
        wgpuQueueWriteTexture(ctx_.queue(), &dest, data, width * height * 4, &layout, &extent);

        stbi_image_free(data);

        WGPUTextureViewDescriptor viewDesc = {};
        viewDesc.format = WGPUTextureFormat_RGBA8Unorm;
        viewDesc.dimension = WGPUTextureViewDimension_2D;
        viewDesc.mipLevelCount = 1;
        viewDesc.arrayLayerCount = 1;

        tileView_ = wgpuTextureCreateView(tileTexture_, &viewDesc);

        WGPUSamplerDescriptor samplerDesc = {};
        samplerDesc.addressModeU = WGPUAddressMode_Repeat;
        samplerDesc.addressModeV = WGPUAddressMode_Repeat;
        samplerDesc.magFilter = WGPUFilterMode_Linear;
        samplerDesc.minFilter = WGPUFilterMode_Linear;
        samplerDesc.maxAnisotropy = 1;
        tileSampler_ = wgpuDeviceCreateSampler(device, &samplerDesc);
    }

    void createCausticsTexture() {
        WGPUDevice device = ctx_.device();

        WGPUTextureDescriptor texDesc = {};
        texDesc.size = {kCausticsResolution, kCausticsResolution, 1};
        texDesc.mipLevelCount = 1;
        texDesc.sampleCount = 1;
        texDesc.dimension = WGPUTextureDimension_2D;
        texDesc.format = WGPUTextureFormat_R32Float;
        texDesc.usage = WGPUTextureUsage_TextureBinding | WGPUTextureUsage_RenderAttachment;

        causticsTexture_ = wgpuDeviceCreateTexture(device, &texDesc);

        WGPUTextureViewDescriptor viewDesc = {};
        viewDesc.format = WGPUTextureFormat_R32Float;
        viewDesc.dimension = WGPUTextureViewDimension_2D;
        viewDesc.mipLevelCount = 1;
        viewDesc.arrayLayerCount = 1;

        causticsView_ = wgpuTextureCreateView(causticsTexture_, &viewDesc);
    }

    void createSimulationPipelines() {
        WGPUDevice device = ctx_.device();

        // Simulation shader matching original webgpu-water implementation
        const char* simShaderCode = R"(
struct SimUniforms {
    delta: vec2f,
    dropCenter: vec2f,
    dropRadius: f32,
    dropStrength: f32,
    sphereOldPos: vec3f,
    sphereRadius: f32,
    sphereNewPos: vec3f,
    _pad: f32,
}

@group(0) @binding(0) var waterTexture: texture_2d<f32>;
@group(0) @binding(1) var waterSampler: sampler;
@group(0) @binding(2) var<uniform> u: SimUniforms;

struct VertexOutput {
    @builtin(position) position: vec4f,
    @location(0) uv: vec2f,
}

@vertex
fn vs_main(@builtin(vertex_index) vertexIndex: u32) -> VertexOutput {
    var pos = array<vec2f, 6>(
        vec2f(-1.0, -1.0), vec2f(1.0, -1.0), vec2f(-1.0, 1.0),
        vec2f(-1.0, 1.0), vec2f(1.0, -1.0), vec2f(1.0, 1.0)
    );
    var output: VertexOutput;
    output.position = vec4f(pos[vertexIndex], 0.0, 1.0);
    output.uv = vec2f((pos[vertexIndex].x + 1.0) * 0.5, (1.0 - pos[vertexIndex].y) * 0.5);
    return output;
}

// Calculates volume of sphere intersecting water at a UV position (from original)
fn volumeInSphere(center: vec3f, uv: vec2f, radius: f32) -> f32 {
    let p = vec3f(uv.x * 2.0 - 1.0, 0.0, uv.y * 2.0 - 1.0);
    let dist = length(p - center);
    let t = dist / radius;
    // Gaussian-like falloff for smooth interaction
    let dy = exp(-pow(t * 1.5, 6.0));
    let ymin = min(0.0, center.y - dy);
    let ymax = min(max(0.0, center.y + dy), ymin + 2.0 * dy);
    return (ymax - ymin) * 0.1;
}

@fragment
fn fs_drop(@location(0) uv: vec2f) -> @location(0) vec4f {
    var info = textureSample(waterTexture, waterSampler, uv);

    // Mouse drop with cosine falloff
    let drop = max(0.0, 1.0 - length(u.dropCenter * 0.5 + 0.5 - uv) / u.dropRadius);
    let dropVal = 0.5 - cos(drop * 3.14159265) * 0.5;
    info.r += dropVal * u.dropStrength;

    return info;
}

// Sphere interaction: water rises where sphere was, falls where it is now
@fragment
fn fs_sphere(@location(0) uv: vec2f) -> @location(0) vec4f {
    var info = textureSample(waterTexture, waterSampler, uv);
    info.r += volumeInSphere(u.sphereOldPos, uv, u.sphereRadius);
    info.r -= volumeInSphere(u.sphereNewPos, uv, u.sphereRadius);
    return info;
}

@fragment
fn fs_update(@location(0) uv: vec2f) -> @location(0) vec4f {
    var info = textureSample(waterTexture, waterSampler, uv);
    let dx = vec2f(u.delta.x, 0.0);
    let dy = vec2f(0.0, u.delta.y);

    // Sample neighboring heights
    let average = (
        textureSample(waterTexture, waterSampler, uv - dx).r +
        textureSample(waterTexture, waterSampler, uv - dy).r +
        textureSample(waterTexture, waterSampler, uv + dx).r +
        textureSample(waterTexture, waterSampler, uv + dy).r
    ) * 0.25;

    // Wave equation with fixed parameters (matching original)
    info.g += (average - info.r) * 2.0;  // Wave speed
    info.g *= 0.995;                      // Damping
    info.r += info.g;

    return info;
}

@fragment
fn fs_normal(@location(0) uv: vec2f) -> @location(0) vec4f {
    var info = textureSample(waterTexture, waterSampler, uv);

    // Sample neighboring heights to compute gradient
    let val_dx = textureSample(waterTexture, waterSampler, vec2f(uv.x + u.delta.x, uv.y)).r;
    let val_dy = textureSample(waterTexture, waterSampler, vec2f(uv.x, uv.y + u.delta.y)).r;

    // Create tangent vectors from height differences
    let dx = vec3f(u.delta.x, val_dx - info.r, 0.0);
    let dy = vec3f(0.0, val_dy - info.r, u.delta.y);

    // Normal is cross product of tangent vectors
    let normal = normalize(cross(dy, dx));
    info.b = normal.x;
    info.a = normal.z;

    return info;
}
)";

        WGPUShaderSourceWGSL wgslSource = {};
        wgslSource.chain.sType = WGPUSType_ShaderSourceWGSL;
        wgslSource.code = toStringView(simShaderCode);

        WGPUShaderModuleDescriptor shaderDesc = {};
        shaderDesc.nextInChain = &wgslSource.chain;
        WGPUShaderModule simShader = wgpuDeviceCreateShaderModule(device, &shaderDesc);

        // Bind group layout
        WGPUBindGroupLayoutEntry entries[3] = {};
        entries[0].binding = 0;
        entries[0].visibility = WGPUShaderStage_Fragment;
        entries[0].texture.sampleType = WGPUTextureSampleType_Float;
        entries[0].texture.viewDimension = WGPUTextureViewDimension_2D;

        entries[1].binding = 1;
        entries[1].visibility = WGPUShaderStage_Fragment;
        entries[1].sampler.type = WGPUSamplerBindingType_Filtering;

        entries[2].binding = 2;
        entries[2].visibility = WGPUShaderStage_Fragment;
        entries[2].buffer.type = WGPUBufferBindingType_Uniform;
        entries[2].buffer.minBindingSize = 64;

        WGPUBindGroupLayoutDescriptor bglDesc = {};
        bglDesc.entryCount = 3;
        bglDesc.entries = entries;
        simBindGroupLayout_ = wgpuDeviceCreateBindGroupLayout(device, &bglDesc);

        // Pipeline layout
        WGPUPipelineLayoutDescriptor plDesc = {};
        plDesc.bindGroupLayoutCount = 1;
        plDesc.bindGroupLayouts = &simBindGroupLayout_;
        WGPUPipelineLayout pipelineLayout = wgpuDeviceCreatePipelineLayout(device, &plDesc);

        // Color target (RGBA16Float to match water texture format)
        WGPUColorTargetState colorTarget = {};
        colorTarget.format = WGPUTextureFormat_RGBA16Float;
        colorTarget.writeMask = WGPUColorWriteMask_All;

        // Drop pipeline
        {
            WGPUFragmentState fragmentState = {};
            fragmentState.module = simShader;
            fragmentState.entryPoint = toStringView("fs_drop");
            fragmentState.targetCount = 1;
            fragmentState.targets = &colorTarget;

            WGPURenderPipelineDescriptor pipelineDesc = {};
            pipelineDesc.layout = pipelineLayout;
            pipelineDesc.vertex.module = simShader;
            pipelineDesc.vertex.entryPoint = toStringView("vs_main");
            pipelineDesc.primitive.topology = WGPUPrimitiveTopology_TriangleList;
            pipelineDesc.multisample.count = 1;
            pipelineDesc.multisample.mask = ~0u;
            pipelineDesc.fragment = &fragmentState;

            dropPipeline_ = wgpuDeviceCreateRenderPipeline(device, &pipelineDesc);
        }

        // Update pipeline
        {
            WGPUFragmentState fragmentState = {};
            fragmentState.module = simShader;
            fragmentState.entryPoint = toStringView("fs_update");
            fragmentState.targetCount = 1;
            fragmentState.targets = &colorTarget;

            WGPURenderPipelineDescriptor pipelineDesc = {};
            pipelineDesc.layout = pipelineLayout;
            pipelineDesc.vertex.module = simShader;
            pipelineDesc.vertex.entryPoint = toStringView("vs_main");
            pipelineDesc.primitive.topology = WGPUPrimitiveTopology_TriangleList;
            pipelineDesc.multisample.count = 1;
            pipelineDesc.multisample.mask = ~0u;
            pipelineDesc.fragment = &fragmentState;

            updatePipeline_ = wgpuDeviceCreateRenderPipeline(device, &pipelineDesc);
        }

        // Normal pipeline
        {
            WGPUFragmentState fragmentState = {};
            fragmentState.module = simShader;
            fragmentState.entryPoint = toStringView("fs_normal");
            fragmentState.targetCount = 1;
            fragmentState.targets = &colorTarget;

            WGPURenderPipelineDescriptor pipelineDesc = {};
            pipelineDesc.layout = pipelineLayout;
            pipelineDesc.vertex.module = simShader;
            pipelineDesc.vertex.entryPoint = toStringView("vs_main");
            pipelineDesc.primitive.topology = WGPUPrimitiveTopology_TriangleList;
            pipelineDesc.multisample.count = 1;
            pipelineDesc.multisample.mask = ~0u;
            pipelineDesc.fragment = &fragmentState;

            normalPipeline_ = wgpuDeviceCreateRenderPipeline(device, &pipelineDesc);
        }

        // Sphere interaction pipeline
        {
            WGPUFragmentState fragmentState = {};
            fragmentState.module = simShader;
            fragmentState.entryPoint = toStringView("fs_sphere");
            fragmentState.targetCount = 1;
            fragmentState.targets = &colorTarget;

            WGPURenderPipelineDescriptor pipelineDesc = {};
            pipelineDesc.layout = pipelineLayout;
            pipelineDesc.vertex.module = simShader;
            pipelineDesc.vertex.entryPoint = toStringView("vs_main");
            pipelineDesc.primitive.topology = WGPUPrimitiveTopology_TriangleList;
            pipelineDesc.multisample.count = 1;
            pipelineDesc.multisample.mask = ~0u;
            pipelineDesc.fragment = &fragmentState;

            sphereInteractionPipeline_ = wgpuDeviceCreateRenderPipeline(device, &pipelineDesc);
        }

        wgpuShaderModuleRelease(simShader);
        wgpuPipelineLayoutRelease(pipelineLayout);

        // Uniform buffer for simulation
        WGPUBufferDescriptor ubDesc = {};
        ubDesc.size = 64;
        ubDesc.usage = WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst;
        simUniformBuffer_ = wgpuDeviceCreateBuffer(device, &ubDesc);
    }

    void createPoolPipeline() {
        WGPUDevice device = ctx_.device();

        const char* poolShaderCode = R"(
struct SceneUniforms {
    viewProj: mat4x4f,
    eye: vec3f,
    time: f32,
    lightDir: vec3f,
    poolSize: f32,
    poolDepth: f32,
    spherePos: vec3f,
    sphereRadius: f32,
}

@group(0) @binding(0) var<uniform> scene: SceneUniforms;
@group(0) @binding(1) var waterTexture: texture_2d<f32>;
@group(0) @binding(2) var waterSampler: sampler;
@group(0) @binding(3) var tileTexture: texture_2d<f32>;
@group(0) @binding(4) var tileSampler: sampler;

struct VertexInput {
    @location(0) position: vec3f,
    @location(1) normal: vec3f,
    @location(2) uv: vec2f,
}

struct VertexOutput {
    @builtin(position) position: vec4f,
    @location(0) worldPos: vec3f,
    @location(1) normal: vec3f,
    @location(2) uv: vec2f,
}

@vertex
fn vs_main(in: VertexInput) -> VertexOutput {
    var output: VertexOutput;
    output.position = scene.viewProj * vec4f(in.position, 1.0);
    output.worldPos = in.position;
    output.normal = in.normal;
    output.uv = in.uv;
    return output;
}

// Compute caustics intensity based on refracted light convergence
fn getCaustics(worldPos: vec3f) -> f32 {
    // Only compute caustics on the floor
    if (worldPos.y > -scene.poolDepth + 0.01) {
        return 0.0;
    }

    // Sample water height at multiple points and trace light through
    let lightDir = normalize(vec3f(0.3, -1.0, 0.2));
    var causticSum = 0.0;
    let samples = 4;

    for (var i = 0; i < samples; i++) {
        for (var j = 0; j < samples; j++) {
            let offset = vec2f(f32(i) - 1.5, f32(j) - 1.5) * 0.03;
            let waterUV = vec2f(
                (worldPos.x + offset.x) / scene.poolSize * 0.5 + 0.5,
                (worldPos.z + offset.y) / scene.poolSize * 0.5 + 0.5
            );

            if (waterUV.x >= 0.0 && waterUV.x <= 1.0 && waterUV.y >= 0.0 && waterUV.y <= 1.0) {
                let waterInfo = textureSampleLevel(waterTexture, waterSampler, waterUV, 0.0);
                let height = waterInfo.r * 0.15;

                // Normal from BA channels
                let normalXZ = waterInfo.ba;
                let ny = sqrt(max(0.0, 1.0 - dot(normalXZ, normalXZ)));
                let waterNormal = normalize(vec3f(normalXZ.x, ny, normalXZ.y));

                // Refract light through water surface (IOR ~1.33)
                let refracted = refract(lightDir, waterNormal, 1.0 / 1.33);

                // Trace to floor
                let waterSurface = vec3f(worldPos.x + offset.x, height, worldPos.z + offset.y);
                let t = (-scene.poolDepth - waterSurface.y) / refracted.y;
                let hitPos = waterSurface + refracted * t;

                // Check if this light ray hits near our point
                let dist = length(hitPos.xz - worldPos.xz);
                if (dist < 0.08) {
                    causticSum += 1.0 - dist / 0.08;
                }
            }
        }
    }

    return causticSum * 0.15;
}

@fragment
fn fs_main(in: VertexOutput) -> @location(0) vec4f {
    // Sample tile texture
    let tileUV = in.uv * 4.0;
    var tileColor = textureSample(tileTexture, tileSampler, tileUV).rgb;

    // Basic lighting
    let lightDir = normalize(scene.lightDir);
    let ndotl = max(0.0, dot(in.normal, lightDir));
    let ambient = 0.3;
    var lighting = ambient + ndotl * 0.7;

    // Underwater tint (more blue as depth increases)
    let depth = -in.worldPos.y;
    let waterTint = vec3f(0.6, 0.8, 1.0);
    let tintAmount = clamp(depth / scene.poolDepth, 0.0, 0.6);
    tileColor = mix(tileColor, tileColor * waterTint, tintAmount);

    // Add caustics on floor
    let caustics = getCaustics(in.worldPos);
    tileColor += vec3f(caustics * 0.8);

    // Apply lighting
    var color = tileColor * lighting;

    // Fog based on distance from water surface
    let fogAmount = clamp(depth * 0.5, 0.0, 0.4);
    color = mix(color, vec3f(0.2, 0.4, 0.6), fogAmount);

    return vec4f(color, 1.0);
}
)";

        WGPUShaderSourceWGSL wgslSource = {};
        wgslSource.chain.sType = WGPUSType_ShaderSourceWGSL;
        wgslSource.code = toStringView(poolShaderCode);

        WGPUShaderModuleDescriptor shaderDesc = {};
        shaderDesc.nextInChain = &wgslSource.chain;
        poolShader_ = wgpuDeviceCreateShaderModule(device, &shaderDesc);

        // Scene bind group layout (shared with water mesh)
        WGPUBindGroupLayoutEntry entries[5] = {};
        entries[0].binding = 0;
        entries[0].visibility = WGPUShaderStage_Vertex | WGPUShaderStage_Fragment;
        entries[0].buffer.type = WGPUBufferBindingType_Uniform;
        entries[0].buffer.minBindingSize = 128;

        entries[1].binding = 1;
        entries[1].visibility = WGPUShaderStage_Vertex | WGPUShaderStage_Fragment;
        entries[1].texture.sampleType = WGPUTextureSampleType_Float;
        entries[1].texture.viewDimension = WGPUTextureViewDimension_2D;

        entries[2].binding = 2;
        entries[2].visibility = WGPUShaderStage_Vertex | WGPUShaderStage_Fragment;
        entries[2].sampler.type = WGPUSamplerBindingType_Filtering;

        entries[3].binding = 3;
        entries[3].visibility = WGPUShaderStage_Fragment;
        entries[3].texture.sampleType = WGPUTextureSampleType_Float;
        entries[3].texture.viewDimension = WGPUTextureViewDimension_2D;

        entries[4].binding = 4;
        entries[4].visibility = WGPUShaderStage_Fragment;
        entries[4].sampler.type = WGPUSamplerBindingType_Filtering;

        WGPUBindGroupLayoutDescriptor bglDesc = {};
        bglDesc.entryCount = 5;
        bglDesc.entries = entries;
        sceneBindGroupLayout_ = wgpuDeviceCreateBindGroupLayout(device, &bglDesc);

        // Pipeline layout
        WGPUPipelineLayoutDescriptor plDesc = {};
        plDesc.bindGroupLayoutCount = 1;
        plDesc.bindGroupLayouts = &sceneBindGroupLayout_;
        WGPUPipelineLayout pipelineLayout = wgpuDeviceCreatePipelineLayout(device, &plDesc);

        // Vertex layout: position, normal, uv
        WGPUVertexAttribute attrs[3] = {};
        attrs[0].format = WGPUVertexFormat_Float32x3;
        attrs[0].offset = 0;
        attrs[0].shaderLocation = 0;
        attrs[1].format = WGPUVertexFormat_Float32x3;
        attrs[1].offset = 12;
        attrs[1].shaderLocation = 1;
        attrs[2].format = WGPUVertexFormat_Float32x2;
        attrs[2].offset = 24;
        attrs[2].shaderLocation = 2;

        WGPUVertexBufferLayout vertexLayout = {};
        vertexLayout.arrayStride = 32;
        vertexLayout.stepMode = WGPUVertexStepMode_Vertex;
        vertexLayout.attributeCount = 3;
        vertexLayout.attributes = attrs;

        WGPUColorTargetState colorTarget = {};
        colorTarget.format = window_->surfaceFormat();
        colorTarget.writeMask = WGPUColorWriteMask_All;

        WGPUFragmentState fragmentState = {};
        fragmentState.module = poolShader_;
        fragmentState.entryPoint = toStringView("fs_main");
        fragmentState.targetCount = 1;
        fragmentState.targets = &colorTarget;

        WGPURenderPipelineDescriptor pipelineDesc = {};
        pipelineDesc.layout = pipelineLayout;
        pipelineDesc.vertex.module = poolShader_;
        pipelineDesc.vertex.entryPoint = toStringView("vs_main");
        pipelineDesc.vertex.bufferCount = 1;
        pipelineDesc.vertex.buffers = &vertexLayout;
        pipelineDesc.primitive.topology = WGPUPrimitiveTopology_TriangleList;
        pipelineDesc.primitive.cullMode = WGPUCullMode_Back;
        pipelineDesc.primitive.frontFace = WGPUFrontFace_CCW;
        pipelineDesc.multisample.count = 1;
        pipelineDesc.multisample.mask = ~0u;
        pipelineDesc.fragment = &fragmentState;

        poolPipeline_ = wgpuDeviceCreateRenderPipeline(device, &pipelineDesc);
        wgpuPipelineLayoutRelease(pipelineLayout);
    }

    void createSpherePipeline() {
        WGPUDevice device = ctx_.device();

        const char* sphereShaderCode = R"(
struct SphereUniforms {
    viewProj: mat4x4f,
    model: mat4x4f,
    eye: vec3f,
    time: f32,
    lightDir: vec3f,
    sphereRadius: f32,
    spherePos: vec3f,
    _pad: f32,
}

@group(0) @binding(0) var<uniform> u: SphereUniforms;

struct VertexInput {
    @location(0) position: vec3f,
    @location(1) normal: vec3f,
}

struct VertexOutput {
    @builtin(position) position: vec4f,
    @location(0) worldPos: vec3f,
    @location(1) normal: vec3f,
}

@vertex
fn vs_main(in: VertexInput) -> VertexOutput {
    let worldPos = (u.model * vec4f(in.position, 1.0)).xyz;
    let worldNormal = normalize((u.model * vec4f(in.normal, 0.0)).xyz);

    var output: VertexOutput;
    output.position = u.viewProj * vec4f(worldPos, 1.0);
    output.worldPos = worldPos;
    output.normal = worldNormal;
    return output;
}

@fragment
fn fs_main(in: VertexOutput) -> @location(0) vec4f {
    // Discard underwater fragments - water's ray tracing handles refracted view
    if (in.worldPos.y < 0.0) {
        discard;
    }

    let viewDir = normalize(u.eye - in.worldPos);
    let normal = normalize(in.normal);

    // Fresnel for environment reflection
    let fresnel = pow(1.0 - max(0.0, dot(viewDir, normal)), 3.0) * 0.7 + 0.3;

    // Environment reflection (simple sky gradient)
    let reflectDir = reflect(-viewDir, normal);
    let skyColor = mix(
        vec3f(0.4, 0.6, 0.9),
        vec3f(0.1, 0.2, 0.5),
        max(0.0, reflectDir.y)
    );

    // Base sphere color (metallic red/orange)
    let baseColor = vec3f(0.9, 0.4, 0.2);

    // Lighting
    let lightDir = normalize(u.lightDir);
    let ndotl = max(0.0, dot(normal, lightDir));
    let halfVec = normalize(viewDir + lightDir);
    let specular = pow(max(0.0, dot(normal, halfVec)), 64.0);

    // Combine
    var color = baseColor * (0.2 + ndotl * 0.6);
    color = mix(color, skyColor, fresnel * 0.4);
    color += vec3f(1.0) * specular * 0.6;

    return vec4f(color, 1.0);
}
)";

        WGPUShaderSourceWGSL wgslSource = {};
        wgslSource.chain.sType = WGPUSType_ShaderSourceWGSL;
        wgslSource.code = toStringView(sphereShaderCode);

        WGPUShaderModuleDescriptor shaderDesc = {};
        shaderDesc.nextInChain = &wgslSource.chain;
        sphereShader_ = wgpuDeviceCreateShaderModule(device, &shaderDesc);

        // Bind group layout
        WGPUBindGroupLayoutEntry entry = {};
        entry.binding = 0;
        entry.visibility = WGPUShaderStage_Vertex | WGPUShaderStage_Fragment;
        entry.buffer.type = WGPUBufferBindingType_Uniform;
        entry.buffer.minBindingSize = 176;

        WGPUBindGroupLayoutDescriptor bglDesc = {};
        bglDesc.entryCount = 1;
        bglDesc.entries = &entry;
        sphereBindGroupLayout_ = wgpuDeviceCreateBindGroupLayout(device, &bglDesc);

        // Pipeline layout
        WGPUPipelineLayoutDescriptor plDesc = {};
        plDesc.bindGroupLayoutCount = 1;
        plDesc.bindGroupLayouts = &sphereBindGroupLayout_;
        WGPUPipelineLayout pipelineLayout = wgpuDeviceCreatePipelineLayout(device, &plDesc);

        // Vertex layout
        WGPUVertexAttribute attrs[2] = {};
        attrs[0].format = WGPUVertexFormat_Float32x3;
        attrs[0].offset = 0;
        attrs[0].shaderLocation = 0;
        attrs[1].format = WGPUVertexFormat_Float32x3;
        attrs[1].offset = 12;
        attrs[1].shaderLocation = 1;

        WGPUVertexBufferLayout vertexLayout = {};
        vertexLayout.arrayStride = 24;
        vertexLayout.stepMode = WGPUVertexStepMode_Vertex;
        vertexLayout.attributeCount = 2;
        vertexLayout.attributes = attrs;

        WGPUColorTargetState colorTarget = {};
        colorTarget.format = window_->surfaceFormat();
        colorTarget.writeMask = WGPUColorWriteMask_All;

        WGPUFragmentState fragmentState = {};
        fragmentState.module = sphereShader_;
        fragmentState.entryPoint = toStringView("fs_main");
        fragmentState.targetCount = 1;
        fragmentState.targets = &colorTarget;

        WGPURenderPipelineDescriptor pipelineDesc = {};
        pipelineDesc.layout = pipelineLayout;
        pipelineDesc.vertex.module = sphereShader_;
        pipelineDesc.vertex.entryPoint = toStringView("vs_main");
        pipelineDesc.vertex.bufferCount = 1;
        pipelineDesc.vertex.buffers = &vertexLayout;
        pipelineDesc.primitive.topology = WGPUPrimitiveTopology_TriangleList;
        pipelineDesc.primitive.cullMode = WGPUCullMode_Back;
        pipelineDesc.primitive.frontFace = WGPUFrontFace_CCW;
        pipelineDesc.multisample.count = 1;
        pipelineDesc.multisample.mask = ~0u;
        pipelineDesc.fragment = &fragmentState;

        spherePipeline_ = wgpuDeviceCreateRenderPipeline(device, &pipelineDesc);
        wgpuPipelineLayoutRelease(pipelineLayout);

        // Uniform buffer
        WGPUBufferDescriptor ubDesc = {};
        ubDesc.size = 176;
        ubDesc.usage = WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst;
        sphereUniformBuffer_ = wgpuDeviceCreateBuffer(device, &ubDesc);

        // Bind group
        WGPUBindGroupEntry bgEntry = {};
        bgEntry.binding = 0;
        bgEntry.buffer = sphereUniformBuffer_;
        bgEntry.size = 176;

        WGPUBindGroupDescriptor bgDesc = {};
        bgDesc.layout = sphereBindGroupLayout_;
        bgDesc.entryCount = 1;
        bgDesc.entries = &bgEntry;
        sphereBindGroup_ = wgpuDeviceCreateBindGroup(device, &bgDesc);
    }

    void createWaterMeshPipeline() {
        WGPUDevice device = ctx_.device();

        const char* waterMeshShaderCode = R"(
struct SceneUniforms {
    viewProj: mat4x4f,
    eye: vec3f,
    time: f32,
    lightDir: vec3f,
    poolSize: f32,
    poolDepth: f32,
    spherePos: vec3f,
    sphereRadius: f32,
}

@group(0) @binding(0) var<uniform> scene: SceneUniforms;
@group(0) @binding(1) var waterTexture: texture_2d<f32>;
@group(0) @binding(2) var waterSampler: sampler;
@group(0) @binding(3) var tileTexture: texture_2d<f32>;
@group(0) @binding(4) var tileSampler: sampler;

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
    let waterInfo = textureSampleLevel(waterTexture, waterSampler, in.uv, 0.0);
    let height = waterInfo.r * 0.15;

    var pos = in.position;
    pos.y += height;

    var output: VertexOutput;
    output.position = scene.viewProj * vec4f(pos, 1.0);
    output.worldPos = pos;
    output.uv = in.uv;
    return output;
}

// Ray-box intersection for pool walls
fn intersectBox(origin: vec3f, dir: vec3f, boxMin: vec3f, boxMax: vec3f) -> vec2f {
    let invDir = 1.0 / dir;
    let t1 = (boxMin - origin) * invDir;
    let t2 = (boxMax - origin) * invDir;
    let tmin = min(t1, t2);
    let tmax = max(t1, t2);
    let tNear = max(max(tmin.x, tmin.y), tmin.z);
    let tFar = min(min(tmax.x, tmax.y), tmax.z);
    return vec2f(tNear, tFar);
}

// Get wall color at hit point
fn getWallColor(hitPos: vec3f) -> vec3f {
    // Determine which face we hit and get UV
    var uv: vec2f;
    let eps = 0.001;

    if (abs(hitPos.y + scene.poolDepth) < eps) {
        // Floor
        uv = (hitPos.xz / scene.poolSize) * 0.5 + 0.5;
    } else if (abs(abs(hitPos.x) - scene.poolSize) < eps) {
        // Side walls (X)
        uv = vec2f((hitPos.z / scene.poolSize) * 0.5 + 0.5,
                   (-hitPos.y / scene.poolDepth));
    } else {
        // Front/back walls (Z)
        uv = vec2f((hitPos.x / scene.poolSize) * 0.5 + 0.5,
                   (-hitPos.y / scene.poolDepth));
    }

    // Sample tile texture
    let tileUV = uv * 4.0;
    var color = textureSampleLevel(tileTexture, tileSampler, tileUV, 0.0).rgb;

    // Underwater tint
    let depth = -hitPos.y;
    let waterTint = vec3f(0.5, 0.7, 0.9);
    let tintAmount = clamp(depth / scene.poolDepth * 0.7, 0.0, 0.5);
    color = mix(color, color * waterTint, tintAmount);

    return color;
}

// Get sky color for reflection
fn getSkyColor(dir: vec3f) -> vec3f {
    let t = max(0.0, dir.y);
    return mix(vec3f(0.7, 0.85, 1.0), vec3f(0.3, 0.5, 0.9), t);
}

// Ray-sphere intersection
fn intersectSphere(origin: vec3f, dir: vec3f, center: vec3f, radius: f32) -> f32 {
    let oc = origin - center;
    let a = dot(dir, dir);
    let b = 2.0 * dot(oc, dir);
    let c = dot(oc, oc) - radius * radius;
    let discriminant = b * b - 4.0 * a * c;
    if (discriminant < 0.0) {
        return -1.0;
    }
    return (-b - sqrt(discriminant)) / (2.0 * a);
}

// Trace a ray and get color
fn traceRay(origin: vec3f, dir: vec3f, isRefraction: bool) -> vec3f {
    let boxMin = vec3f(-scene.poolSize, -scene.poolDepth, -scene.poolSize);
    let boxMax = vec3f(scene.poolSize, 0.5, scene.poolSize);

    // Check sphere intersection first
    let sphereT = intersectSphere(origin, dir, scene.spherePos, scene.sphereRadius);
    if (sphereT > 0.001) {
        // Hit sphere - return sphere color with lighting
        let hitPos = origin + dir * sphereT;
        let sphereNormal = normalize(hitPos - scene.spherePos);
        let viewDir = -dir;
        let fresnel = pow(1.0 - max(0.0, dot(viewDir, sphereNormal)), 3.0) * 0.5 + 0.3;
        let baseColor = vec3f(0.9, 0.4, 0.2);
        let ndotl = max(0.0, dot(sphereNormal, scene.lightDir));
        var sphereColor = baseColor * (0.3 + ndotl * 0.5);
        sphereColor = mix(sphereColor, getSkyColor(reflect(-viewDir, sphereNormal)), fresnel * 0.3);
        return sphereColor;
    }

    // Intersect with pool box
    let t = intersectBox(origin, dir, boxMin, boxMax);

    if (t.y > t.x && t.x > 0.001) {
        // Hit pool wall
        let hitPos = origin + dir * t.x;
        return getWallColor(hitPos);
    }

    // Hit sky
    if (dir.y > 0.0 && !isRefraction) {
        return getSkyColor(dir);
    }

    // Default water color for missed rays
    return vec3f(0.1, 0.3, 0.5);
}

@fragment
fn fs_main(in: VertexOutput) -> @location(0) vec4f {
    // Get water info
    let waterInfo = textureSampleLevel(waterTexture, waterSampler, in.uv, 0.0);

    // Reconstruct normal from BA channels
    let normalXZ = waterInfo.ba;
    let ny = sqrt(max(0.001, 1.0 - dot(normalXZ, normalXZ)));
    let normal = normalize(vec3f(normalXZ.x, ny, normalXZ.y));

    // View direction
    let viewDir = normalize(scene.eye - in.worldPos);

    // Fresnel effect (water IOR ~1.33)
    let cosTheta = max(0.0, dot(viewDir, normal));
    let r0 = 0.02;  // Fresnel reflectance at normal incidence for water
    let fresnel = r0 + (1.0 - r0) * pow(1.0 - cosTheta, 5.0);

    // Reflection
    let reflectDir = reflect(-viewDir, normal);
    let reflectColor = traceRay(in.worldPos + normal * 0.01, reflectDir, false);

    // Refraction
    let refractDir = refract(-viewDir, normal, 1.0 / 1.33);
    var refractColor = traceRay(in.worldPos - normal * 0.01, refractDir, true);

    // Add caustic-like brightness to refraction
    let causticFactor = 1.0 + abs(waterInfo.r) * 0.5;
    refractColor *= causticFactor;

    // Blend reflection and refraction
    var color = mix(refractColor, reflectColor, clamp(fresnel, 0.1, 0.9));

    // Specular highlight
    let halfVec = normalize(viewDir + scene.lightDir);
    let specular = pow(max(0.0, dot(normal, halfVec)), 256.0);
    color += vec3f(1.0) * specular * 0.8;

    // Slight blue tint to the water
    color = mix(color, color * vec3f(0.9, 0.95, 1.0), 0.1);

    return vec4f(color, 0.97);
}
)";

        WGPUShaderSourceWGSL wgslSource = {};
        wgslSource.chain.sType = WGPUSType_ShaderSourceWGSL;
        wgslSource.code = toStringView(waterMeshShaderCode);

        WGPUShaderModuleDescriptor shaderDesc = {};
        shaderDesc.nextInChain = &wgslSource.chain;
        waterMeshShader_ = wgpuDeviceCreateShaderModule(device, &shaderDesc);

        // Use shared scene bind group layout (created in createPoolPipeline)

        // Pipeline layout
        WGPUPipelineLayoutDescriptor plDesc = {};
        plDesc.bindGroupLayoutCount = 1;
        plDesc.bindGroupLayouts = &sceneBindGroupLayout_;
        WGPUPipelineLayout pipelineLayout = wgpuDeviceCreatePipelineLayout(device, &plDesc);

        // Vertex layout
        WGPUVertexAttribute attrs[2] = {};
        attrs[0].format = WGPUVertexFormat_Float32x3;
        attrs[0].offset = 0;
        attrs[0].shaderLocation = 0;
        attrs[1].format = WGPUVertexFormat_Float32x2;
        attrs[1].offset = 12;
        attrs[1].shaderLocation = 1;

        WGPUVertexBufferLayout vertexLayout = {};
        vertexLayout.arrayStride = 20;
        vertexLayout.stepMode = WGPUVertexStepMode_Vertex;
        vertexLayout.attributeCount = 2;
        vertexLayout.attributes = attrs;

        // Blending for transparency
        WGPUBlendState blendState = {};
        blendState.color.srcFactor = WGPUBlendFactor_SrcAlpha;
        blendState.color.dstFactor = WGPUBlendFactor_OneMinusSrcAlpha;
        blendState.color.operation = WGPUBlendOperation_Add;
        blendState.alpha.srcFactor = WGPUBlendFactor_One;
        blendState.alpha.dstFactor = WGPUBlendFactor_Zero;
        blendState.alpha.operation = WGPUBlendOperation_Add;

        WGPUColorTargetState colorTarget = {};
        colorTarget.format = window_->surfaceFormat();
        colorTarget.blend = &blendState;
        colorTarget.writeMask = WGPUColorWriteMask_All;

        WGPUFragmentState fragmentState = {};
        fragmentState.module = waterMeshShader_;
        fragmentState.entryPoint = toStringView("fs_main");
        fragmentState.targetCount = 1;
        fragmentState.targets = &colorTarget;

        WGPURenderPipelineDescriptor pipelineDesc = {};
        pipelineDesc.layout = pipelineLayout;
        pipelineDesc.vertex.module = waterMeshShader_;
        pipelineDesc.vertex.entryPoint = toStringView("vs_main");
        pipelineDesc.vertex.bufferCount = 1;
        pipelineDesc.vertex.buffers = &vertexLayout;
        pipelineDesc.primitive.topology = WGPUPrimitiveTopology_TriangleList;
        pipelineDesc.primitive.cullMode = WGPUCullMode_None;
        pipelineDesc.multisample.count = 1;
        pipelineDesc.multisample.mask = ~0u;
        pipelineDesc.fragment = &fragmentState;

        waterMeshPipeline_ = wgpuDeviceCreateRenderPipeline(device, &pipelineDesc);
        wgpuPipelineLayoutRelease(pipelineLayout);
    }

    void createBuffers() {
        WGPUDevice device = ctx_.device();

        // === Pool geometry ===
        struct PoolVertex {
            float pos[3];
            float normal[3];
            float uv[2];
        };

        std::vector<PoolVertex> poolVertices;
        std::vector<uint16_t> poolIndices;

        float s = kPoolSize;
        float d = kPoolDepth;

        // Floor (y = -d)
        uint16_t baseIdx = 0;
        poolVertices.push_back({{-s, -d, -s}, {0, 1, 0}, {0, 0}});
        poolVertices.push_back({{ s, -d, -s}, {0, 1, 0}, {1, 0}});
        poolVertices.push_back({{ s, -d,  s}, {0, 1, 0}, {1, 1}});
        poolVertices.push_back({{-s, -d,  s}, {0, 1, 0}, {0, 1}});
        poolIndices.insert(poolIndices.end(), {baseIdx, uint16_t(baseIdx+2), uint16_t(baseIdx+1),
                                                baseIdx, uint16_t(baseIdx+3), uint16_t(baseIdx+2)});
        baseIdx += 4;

        // Back wall (z = -s)
        poolVertices.push_back({{-s, -d, -s}, {0, 0, 1}, {0, 1}});
        poolVertices.push_back({{ s, -d, -s}, {0, 0, 1}, {1, 1}});
        poolVertices.push_back({{ s,  0, -s}, {0, 0, 1}, {1, 0}});
        poolVertices.push_back({{-s,  0, -s}, {0, 0, 1}, {0, 0}});
        poolIndices.insert(poolIndices.end(), {baseIdx, uint16_t(baseIdx+2), uint16_t(baseIdx+1),
                                                baseIdx, uint16_t(baseIdx+3), uint16_t(baseIdx+2)});
        baseIdx += 4;

        // Front wall (z = s)
        poolVertices.push_back({{ s, -d,  s}, {0, 0, -1}, {0, 1}});
        poolVertices.push_back({{-s, -d,  s}, {0, 0, -1}, {1, 1}});
        poolVertices.push_back({{-s,  0,  s}, {0, 0, -1}, {1, 0}});
        poolVertices.push_back({{ s,  0,  s}, {0, 0, -1}, {0, 0}});
        poolIndices.insert(poolIndices.end(), {baseIdx, uint16_t(baseIdx+2), uint16_t(baseIdx+1),
                                                baseIdx, uint16_t(baseIdx+3), uint16_t(baseIdx+2)});
        baseIdx += 4;

        // Left wall (x = -s)
        poolVertices.push_back({{-s, -d,  s}, {1, 0, 0}, {0, 1}});
        poolVertices.push_back({{-s, -d, -s}, {1, 0, 0}, {1, 1}});
        poolVertices.push_back({{-s,  0, -s}, {1, 0, 0}, {1, 0}});
        poolVertices.push_back({{-s,  0,  s}, {1, 0, 0}, {0, 0}});
        poolIndices.insert(poolIndices.end(), {baseIdx, uint16_t(baseIdx+2), uint16_t(baseIdx+1),
                                                baseIdx, uint16_t(baseIdx+3), uint16_t(baseIdx+2)});
        baseIdx += 4;

        // Right wall (x = s)
        poolVertices.push_back({{ s, -d, -s}, {-1, 0, 0}, {0, 1}});
        poolVertices.push_back({{ s, -d,  s}, {-1, 0, 0}, {1, 1}});
        poolVertices.push_back({{ s,  0,  s}, {-1, 0, 0}, {1, 0}});
        poolVertices.push_back({{ s,  0, -s}, {-1, 0, 0}, {0, 0}});
        poolIndices.insert(poolIndices.end(), {baseIdx, uint16_t(baseIdx+2), uint16_t(baseIdx+1),
                                                baseIdx, uint16_t(baseIdx+3), uint16_t(baseIdx+2)});

        poolIndexCount_ = static_cast<uint32_t>(poolIndices.size());

        WGPUBufferDescriptor vbDesc = {};
        vbDesc.size = poolVertices.size() * sizeof(PoolVertex);
        vbDesc.usage = WGPUBufferUsage_Vertex | WGPUBufferUsage_CopyDst;
        poolVertexBuffer_ = wgpuDeviceCreateBuffer(device, &vbDesc);
        wgpuQueueWriteBuffer(ctx_.queue(), poolVertexBuffer_, 0, poolVertices.data(), vbDesc.size);

        WGPUBufferDescriptor ibDesc = {};
        ibDesc.size = poolIndices.size() * sizeof(uint16_t);
        ibDesc.usage = WGPUBufferUsage_Index | WGPUBufferUsage_CopyDst;
        poolIndexBuffer_ = wgpuDeviceCreateBuffer(device, &ibDesc);
        wgpuQueueWriteBuffer(ctx_.queue(), poolIndexBuffer_, 0, poolIndices.data(), ibDesc.size);

        // === Sphere geometry (UV sphere) ===
        struct SphereVertex {
            float pos[3];
            float normal[3];
        };

        std::vector<SphereVertex> sphereVertices;
        std::vector<uint16_t> sphereIndices;

        const int stacks = 16;
        const int slices = 24;

        for (int i = 0; i <= stacks; i++) {
            float phi = static_cast<float>(M_PI) * i / stacks;
            float y = std::cos(phi);
            float r = std::sin(phi);

            for (int j = 0; j <= slices; j++) {
                float theta = 2.0f * static_cast<float>(M_PI) * j / slices;
                float x = r * std::cos(theta);
                float z = r * std::sin(theta);

                sphereVertices.push_back({{x, y, z}, {x, y, z}});
            }
        }

        for (int i = 0; i < stacks; i++) {
            for (int j = 0; j < slices; j++) {
                uint16_t i0 = static_cast<uint16_t>(i * (slices + 1) + j);
                uint16_t i1 = static_cast<uint16_t>(i0 + 1);
                uint16_t i2 = static_cast<uint16_t>(i0 + slices + 1);
                uint16_t i3 = static_cast<uint16_t>(i2 + 1);

                sphereIndices.insert(sphereIndices.end(), {i0, i2, i1, i1, i2, i3});
            }
        }

        sphereIndexCount_ = static_cast<uint32_t>(sphereIndices.size());

        vbDesc.size = sphereVertices.size() * sizeof(SphereVertex);
        sphereVertexBuffer_ = wgpuDeviceCreateBuffer(device, &vbDesc);
        wgpuQueueWriteBuffer(ctx_.queue(), sphereVertexBuffer_, 0, sphereVertices.data(), vbDesc.size);

        ibDesc.size = sphereIndices.size() * sizeof(uint16_t);
        sphereIndexBuffer_ = wgpuDeviceCreateBuffer(device, &ibDesc);
        wgpuQueueWriteBuffer(ctx_.queue(), sphereIndexBuffer_, 0, sphereIndices.data(), ibDesc.size);

        // === Water mesh (grid) ===
        struct WaterVertex {
            float pos[3];
            float uv[2];
        };

        std::vector<WaterVertex> waterVertices;
        std::vector<uint16_t> waterIndices;

        const int gridSize = 128;

        for (int z = 0; z <= gridSize; z++) {
            for (int x = 0; x <= gridSize; x++) {
                float u = static_cast<float>(x) / gridSize;
                float v = static_cast<float>(z) / gridSize;
                float px = (u * 2.0f - 1.0f) * s;
                float pz = (v * 2.0f - 1.0f) * s;
                waterVertices.push_back({{px, 0, pz}, {u, v}});
            }
        }

        for (int z = 0; z < gridSize; z++) {
            for (int x = 0; x < gridSize; x++) {
                uint16_t i0 = static_cast<uint16_t>(z * (gridSize + 1) + x);
                uint16_t i1 = static_cast<uint16_t>(i0 + 1);
                uint16_t i2 = static_cast<uint16_t>(i0 + gridSize + 1);
                uint16_t i3 = static_cast<uint16_t>(i2 + 1);
                waterIndices.insert(waterIndices.end(), {i0, i2, i1, i1, i2, i3});
            }
        }

        waterMeshIndexCount_ = static_cast<uint32_t>(waterIndices.size());

        vbDesc.size = waterVertices.size() * sizeof(WaterVertex);
        waterMeshVertexBuffer_ = wgpuDeviceCreateBuffer(device, &vbDesc);
        wgpuQueueWriteBuffer(ctx_.queue(), waterMeshVertexBuffer_, 0, waterVertices.data(), vbDesc.size);

        ibDesc.size = waterIndices.size() * sizeof(uint16_t);
        waterMeshIndexBuffer_ = wgpuDeviceCreateBuffer(device, &ibDesc);
        wgpuQueueWriteBuffer(ctx_.queue(), waterMeshIndexBuffer_, 0, waterIndices.data(), ibDesc.size);

        // Scene uniform buffer
        WGPUBufferDescriptor ubDesc = {};
        ubDesc.size = 128;
        ubDesc.usage = WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst;
        sceneUniformBuffer_ = wgpuDeviceCreateBuffer(device, &ubDesc);
    }

    void createPrebuiltBindGroups() {
        WGPUDevice device = ctx_.device();

        // Simulation bind groups (for ping-pong)
        {
            WGPUBindGroupEntry entries[3] = {};
            entries[0].binding = 0;
            entries[1].binding = 1;
            entries[1].sampler = waterSampler_;
            entries[2].binding = 2;
            entries[2].buffer = simUniformBuffer_;
            entries[2].size = 64;

            WGPUBindGroupDescriptor bgDesc = {};
            bgDesc.layout = simBindGroupLayout_;
            bgDesc.entryCount = 3;
            bgDesc.entries = entries;

            // Bind group A reads from texture A
            entries[0].textureView = waterViewA_;
            simBindGroupA_ = wgpuDeviceCreateBindGroup(device, &bgDesc);

            // Bind group B reads from texture B
            entries[0].textureView = waterViewB_;
            simBindGroupB_ = wgpuDeviceCreateBindGroup(device, &bgDesc);
        }

        // Scene bind groups
        {
            WGPUBindGroupEntry entries[5] = {};
            entries[0].binding = 0;
            entries[0].buffer = sceneUniformBuffer_;
            entries[0].size = 128;
            entries[1].binding = 1;
            entries[2].binding = 2;
            entries[2].sampler = waterSampler_;
            entries[3].binding = 3;
            entries[3].textureView = tileView_;
            entries[4].binding = 4;
            entries[4].sampler = tileSampler_;

            WGPUBindGroupDescriptor bgDesc = {};
            bgDesc.layout = sceneBindGroupLayout_;
            bgDesc.entryCount = 5;
            bgDesc.entries = entries;

            // Scene bind group A uses water texture A
            entries[1].textureView = waterViewA_;
            sceneBindGroupA_ = wgpuDeviceCreateBindGroup(device, &bgDesc);

            // Scene bind group B uses water texture B
            entries[1].textureView = waterViewB_;
            sceneBindGroupB_ = wgpuDeviceCreateBindGroup(device, &bgDesc);
        }

        // Start with A
        sceneBindGroupForWater_ = sceneBindGroupA_;
    }

    void addWaterDrop(float x, float y, float radius, float strength) {
        pendingDropX_ = x;
        pendingDropY_ = y;
        pendingDropRadius_ = radius;
        pendingDropStrength_ = strength;
        hasPendingDrop_ = true;
    }

    void runWaterSimulation() {
        WGPUDevice device = ctx_.device();

        // Uniforms matching new shader struct
        struct SimUniforms {
            float delta[2];
            float dropCenter[2];
            float dropRadius;
            float dropStrength;
            float _pad1[2];
            float sphereOldPos[3];
            float sphereRadius;
            float sphereNewPos[3];
            float _pad2;
        } uniforms;

        uniforms.delta[0] = 1.0f / kWaterResolution;
        uniforms.delta[1] = 1.0f / kWaterResolution;
        uniforms._pad1[0] = uniforms._pad1[1] = 0;
        uniforms._pad2 = 0;

        // Drop parameters
        if (hasPendingDrop_) {
            uniforms.dropCenter[0] = pendingDropX_;
            uniforms.dropCenter[1] = pendingDropY_;
            uniforms.dropRadius = pendingDropRadius_;
            uniforms.dropStrength = pendingDropStrength_;
        } else {
            uniforms.dropCenter[0] = uniforms.dropCenter[1] = 0;
            uniforms.dropRadius = 0;
            uniforms.dropStrength = 0;
        }

        // Sphere parameters for displacement
        uniforms.sphereOldPos[0] = sphereOldPos_.x;
        uniforms.sphereOldPos[1] = sphereOldPos_.y;
        uniforms.sphereOldPos[2] = sphereOldPos_.z;
        uniforms.sphereRadius = sphereRadius_;
        uniforms.sphereNewPos[0] = spherePos_.x;
        uniforms.sphereNewPos[1] = spherePos_.y;
        uniforms.sphereNewPos[2] = spherePos_.z;

        wgpuQueueWriteBuffer(ctx_.queue(), simUniformBuffer_, 0, &uniforms, sizeof(uniforms));

        // Create command encoder
        WGPUCommandEncoder encoder = wgpuDeviceCreateCommandEncoder(device, nullptr);

        WGPURenderPassColorAttachment colorAttachment = {};
        colorAttachment.depthSlice = WGPU_DEPTH_SLICE_UNDEFINED;
        colorAttachment.loadOp = WGPULoadOp_Load;
        colorAttachment.storeOp = WGPUStoreOp_Store;

        WGPURenderPassDescriptor passDesc = {};
        passDesc.colorAttachmentCount = 1;
        passDesc.colorAttachments = &colorAttachment;

        // Helper to run a simulation pass
        auto runPass = [&](WGPURenderPipeline pipeline) {
            WGPUTextureView dstView = (waterStep_ == 0) ? waterViewB_ : waterViewA_;
            WGPUBindGroup bindGroup = (waterStep_ == 0) ? simBindGroupA_ : simBindGroupB_;

            colorAttachment.view = dstView;
            WGPURenderPassEncoder pass = wgpuCommandEncoderBeginRenderPass(encoder, &passDesc);
            wgpuRenderPassEncoderSetPipeline(pass, pipeline);
            wgpuRenderPassEncoderSetBindGroup(pass, 0, bindGroup, 0, nullptr);
            wgpuRenderPassEncoderDraw(pass, 6, 1, 0, 0);
            wgpuRenderPassEncoderEnd(pass);
            wgpuRenderPassEncoderRelease(pass);
            waterStep_ = 1 - waterStep_;
        };

        // Pass 1: Add drops if any
        if (hasPendingDrop_) {
            runPass(dropPipeline_);
            hasPendingDrop_ = false;
        }

        // Pass 2: Sphere interaction (water displacement)
        bool sphereMoved = glm::length(spherePos_ - sphereOldPos_) > 0.001f;
        if (sphereMoved && sphereInteractionPipeline_) {
            runPass(sphereInteractionPipeline_);
        }

        // Pass 3: Wave propagation
        runPass(updatePipeline_);

        // Pass 4: Compute normals
        runPass(normalPipeline_);

        // Submit
        WGPUCommandBuffer cmd = wgpuCommandEncoderFinish(encoder, nullptr);
        wgpuCommandEncoderRelease(encoder);
        wgpuQueueSubmit(ctx_.queue(), 1, &cmd);
        wgpuCommandBufferRelease(cmd);

        // Update scene bind group pointer
        sceneBindGroupForWater_ = (waterStep_ == 0) ? sceneBindGroupA_ : sceneBindGroupB_;
    }

    void updateSpherePhysics(float dt) {
        // Gravity
        sphereVel_.y -= gravity_ * dt;

        // Buoyancy when submerged
        float waterLevel = 0.0f;  // Could sample actual water height
        float sphereBottom = spherePos_.y - sphereRadius_;

        if (sphereBottom < waterLevel) {
            // Calculate submerged volume fraction
            float submergedHeight = std::min(waterLevel - sphereBottom, 2.0f * sphereRadius_);
            float submergedFraction = submergedHeight / (2.0f * sphereRadius_);

            // Buoyancy force (density ratio ~0.8 means sphere floats)
            float buoyancy = submergedFraction * gravity_ * 2.0f;
            sphereVel_.y += buoyancy * dt;

            // Water drag
            float dragCoeff = 2.0f;
            sphereVel_ *= (1.0f - dragCoeff * submergedFraction * dt);
        }

        // Air drag
        sphereVel_ *= (1.0f - 0.5f * dt);

        // Update position
        spherePos_ += sphereVel_ * dt;

        // Pool wall collisions
        float margin = sphereRadius_ + 0.01f;
        if (spherePos_.x < -kPoolSize + margin) {
            spherePos_.x = -kPoolSize + margin;
            sphereVel_.x = std::abs(sphereVel_.x) * 0.6f;
        }
        if (spherePos_.x > kPoolSize - margin) {
            spherePos_.x = kPoolSize - margin;
            sphereVel_.x = -std::abs(sphereVel_.x) * 0.6f;
        }
        if (spherePos_.z < -kPoolSize + margin) {
            spherePos_.z = -kPoolSize + margin;
            sphereVel_.z = std::abs(sphereVel_.z) * 0.6f;
        }
        if (spherePos_.z > kPoolSize - margin) {
            spherePos_.z = kPoolSize - margin;
            sphereVel_.z = -std::abs(sphereVel_.z) * 0.6f;
        }

        // Floor collision
        if (spherePos_.y < -kPoolDepth + margin) {
            spherePos_.y = -kPoolDepth + margin;
            sphereVel_.y = std::abs(sphereVel_.y) * 0.5f;
        }

        // Ceiling (above water)
        if (spherePos_.y > 1.0f - margin) {
            spherePos_.y = 1.0f - margin;
            sphereVel_.y = -std::abs(sphereVel_.y) * 0.5f;
        }
    }

    void updateUniforms() {
        static float time = 0.0f;
        time += 0.016f;

        glm::mat4 view = orbitControls_.getViewMatrix();
        glm::vec3 eye = orbitControls_.getPosition();

        float aspect = static_cast<float>(window_->width()) / static_cast<float>(window_->height());
        glm::mat4 proj = glm::perspective(glm::radians(45.0f), aspect, 0.1f, 100.0f);
        glm::mat4 viewProj = proj * view;

        glm::vec3 lightDir = glm::normalize(glm::vec3(0.5f, 1.0f, 0.3f));

        // Scene uniforms - must match WGSL struct layout with proper alignment
        // WGSL vec3f has 16-byte alignment, so we need explicit padding
        struct SceneUniforms {
            float viewProj[16];     // offset 0, size 64
            float eye[3];           // offset 64, size 12, align 16
            float time;             // offset 76, size 4
            float lightDir[3];      // offset 80, size 12, align 16
            float poolSize;         // offset 92, size 4
            float poolDepth;        // offset 96, size 4
            float _pad[3];          // padding to align spherePos to 16 bytes
            float spherePos[3];     // offset 112, size 12, align 16
            float sphereRadius;     // offset 124, size 4
        } sceneUniforms;            // total 128 bytes

        memcpy(sceneUniforms.viewProj, glm::value_ptr(viewProj), 64);
        sceneUniforms.eye[0] = eye.x;
        sceneUniforms.eye[1] = eye.y;
        sceneUniforms.eye[2] = eye.z;
        sceneUniforms.time = time;
        sceneUniforms.lightDir[0] = lightDir.x;
        sceneUniforms.lightDir[1] = lightDir.y;
        sceneUniforms.lightDir[2] = lightDir.z;
        sceneUniforms.poolSize = kPoolSize;
        sceneUniforms.poolDepth = kPoolDepth;
        sceneUniforms._pad[0] = 0;
        sceneUniforms._pad[1] = 0;
        sceneUniforms._pad[2] = 0;
        sceneUniforms.spherePos[0] = spherePos_.x;
        sceneUniforms.spherePos[1] = spherePos_.y;
        sceneUniforms.spherePos[2] = spherePos_.z;
        sceneUniforms.sphereRadius = sphereRadius_;

        wgpuQueueWriteBuffer(ctx_.queue(), sceneUniformBuffer_, 0, &sceneUniforms, sizeof(sceneUniforms));

        // Sphere uniforms
        glm::mat4 model = glm::translate(glm::mat4(1.0f), spherePos_) *
                          glm::scale(glm::mat4(1.0f), glm::vec3(sphereRadius_));

        struct SphereUniforms {
            float viewProj[16];
            float model[16];
            float eye[3];
            float time;
            float lightDir[3];
            float sphereRadius;
            float spherePos[3];
            float _pad;
        } sphereUniforms;

        memcpy(sphereUniforms.viewProj, glm::value_ptr(viewProj), 64);
        memcpy(sphereUniforms.model, glm::value_ptr(model), 64);
        sphereUniforms.eye[0] = eye.x;
        sphereUniforms.eye[1] = eye.y;
        sphereUniforms.eye[2] = eye.z;
        sphereUniforms.time = time;
        sphereUniforms.lightDir[0] = lightDir.x;
        sphereUniforms.lightDir[1] = lightDir.y;
        sphereUniforms.lightDir[2] = lightDir.z;
        sphereUniforms.sphereRadius = sphereRadius_;
        sphereUniforms.spherePos[0] = spherePos_.x;
        sphereUniforms.spherePos[1] = spherePos_.y;
        sphereUniforms.spherePos[2] = spherePos_.z;
        sphereUniforms._pad = 0;

        wgpuQueueWriteBuffer(ctx_.queue(), sphereUniformBuffer_, 0, &sphereUniforms, sizeof(sphereUniforms));
    }

    float intersectSphere(const glm::vec3& origin, const glm::vec3& dir, const glm::vec3& center, float radius) {
        glm::vec3 oc = origin - center;
        float a = glm::dot(dir, dir);
        float b = 2.0f * glm::dot(oc, dir);
        float c = glm::dot(oc, oc) - radius * radius;
        float discriminant = b * b - 4.0f * a * c;
        if (discriminant < 0.0f) {
            return -1.0f;
        }
        return (-b - std::sqrt(discriminant)) / (2.0f * a);
    }

    void addRandomDrop() {
        std::random_device rd;
        std::mt19937 gen(rd());
        std::uniform_real_distribution<float> posDist(-0.8f, 0.8f);
        std::uniform_real_distribution<float> radiusDist(0.03f, 0.08f);
        addWaterDrop(posDist(gen), posDist(gen), radiusDist(gen), dropStrength_);
    }

    void resetWater() {
        // Clear water by filling with zeros (RGBA16Float = 8 bytes per pixel)
        std::vector<uint16_t> zeros(kWaterResolution * kWaterResolution * 4, 0);

        WGPUExtent3D size = {kWaterResolution, kWaterResolution, 1};
        WGPUTexelCopyBufferLayout layout = {};
        layout.bytesPerRow = kWaterResolution * 8;  // 4 channels * 2 bytes
        layout.rowsPerImage = kWaterResolution;

        WGPUTexelCopyTextureInfo destInfoA = {};
        destInfoA.texture = waterTextureA_;
        wgpuQueueWriteTexture(ctx_.queue(), &destInfoA, zeros.data(), zeros.size() * sizeof(uint16_t), &layout, &size);

        WGPUTexelCopyTextureInfo destInfoB = {};
        destInfoB.texture = waterTextureB_;
        wgpuQueueWriteTexture(ctx_.queue(), &destInfoB, zeros.data(), zeros.size() * sizeof(uint16_t), &layout, &size);
    }

    void releaseResources() {
        // Bind groups
        if (sphereBindGroup_) wgpuBindGroupRelease(sphereBindGroup_);
        if (sceneBindGroupA_) wgpuBindGroupRelease(sceneBindGroupA_);
        if (sceneBindGroupB_) wgpuBindGroupRelease(sceneBindGroupB_);
        if (simBindGroupA_) wgpuBindGroupRelease(simBindGroupA_);
        if (simBindGroupB_) wgpuBindGroupRelease(simBindGroupB_);

        // Bind group layouts
        if (sphereBindGroupLayout_) wgpuBindGroupLayoutRelease(sphereBindGroupLayout_);
        if (sceneBindGroupLayout_) wgpuBindGroupLayoutRelease(sceneBindGroupLayout_);
        if (simBindGroupLayout_) wgpuBindGroupLayoutRelease(simBindGroupLayout_);

        // Buffers
        if (sphereUniformBuffer_) wgpuBufferRelease(sphereUniformBuffer_);
        if (sceneUniformBuffer_) wgpuBufferRelease(sceneUniformBuffer_);
        if (simUniformBuffer_) wgpuBufferRelease(simUniformBuffer_);

        if (sphereVertexBuffer_) wgpuBufferRelease(sphereVertexBuffer_);
        if (sphereIndexBuffer_) wgpuBufferRelease(sphereIndexBuffer_);
        if (poolVertexBuffer_) wgpuBufferRelease(poolVertexBuffer_);
        if (poolIndexBuffer_) wgpuBufferRelease(poolIndexBuffer_);
        if (waterMeshVertexBuffer_) wgpuBufferRelease(waterMeshVertexBuffer_);
        if (waterMeshIndexBuffer_) wgpuBufferRelease(waterMeshIndexBuffer_);

        // Pipelines
        if (spherePipeline_) wgpuRenderPipelineRelease(spherePipeline_);
        if (poolPipeline_) wgpuRenderPipelineRelease(poolPipeline_);
        if (waterMeshPipeline_) wgpuRenderPipelineRelease(waterMeshPipeline_);
        if (dropPipeline_) wgpuRenderPipelineRelease(dropPipeline_);
        if (updatePipeline_) wgpuRenderPipelineRelease(updatePipeline_);
        if (normalPipeline_) wgpuRenderPipelineRelease(normalPipeline_);
        if (sphereInteractionPipeline_) wgpuRenderPipelineRelease(sphereInteractionPipeline_);

        // Shaders
        if (sphereShader_) wgpuShaderModuleRelease(sphereShader_);
        if (poolShader_) wgpuShaderModuleRelease(poolShader_);
        if (waterMeshShader_) wgpuShaderModuleRelease(waterMeshShader_);

        // Textures
        if (causticsView_) wgpuTextureViewRelease(causticsView_);
        if (causticsTexture_) wgpuTextureRelease(causticsTexture_);
        if (tileView_) wgpuTextureViewRelease(tileView_);
        if (tileTexture_) wgpuTextureRelease(tileTexture_);
        if (tileSampler_) wgpuSamplerRelease(tileSampler_);
        if (waterViewA_) wgpuTextureViewRelease(waterViewA_);
        if (waterViewB_) wgpuTextureViewRelease(waterViewB_);
        if (waterTextureA_) wgpuTextureRelease(waterTextureA_);
        if (waterTextureB_) wgpuTextureRelease(waterTextureB_);
        if (waterSampler_) wgpuSamplerRelease(waterSampler_);
        if (depthView_) wgpuTextureViewRelease(depthView_);
        if (depthTexture_) wgpuTextureRelease(depthTexture_);
    }
};
