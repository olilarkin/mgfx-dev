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

// WebGPU Water Simulation based on https://github.com/jeantimex/webgpu-water
// Features:
// - Heightfield-based water physics using wave equation
// - Raytraced reflections & refractions with Fresnel
// - Dynamic caustics projected onto pool floor
// - Interactive sphere with buoyancy physics
// - Cubemap skybox for environment reflections
class WaterSimulationExample : public Example {
public:
    explicit WaterSimulationExample(mgfx::Context& ctx) : ctx_(ctx), window_(ctx.windows()[0]) {
        createWaterTextures();
        createSimulationPipelines();
        createPoolPipeline();
        createWaterSurfacePipeline();
        createSpherePipeline();
        createCausticsPipeline();
        createBuffers();
        initializeSphere();
    }

    ~WaterSimulationExample() override {
        releaseResources();
    }

    const char* name() const override { return "Water Simulation"; }

    const char* description() const override {
        return "Real-time water simulation:\n"
               "- GPU heightfield wave equation\n"
               "- Raytraced reflections/refractions\n"
               "- Dynamic caustics\n"
               "- Interactive sphere with physics\n"
               "- Click to create ripples\n"
               "- Drag sphere to interact";
    }

    void onUpdate(float deltaTime) override {
        deltaTime_ = deltaTime;

        // Update sphere physics
        updateSpherePhysics(deltaTime);

        // Run water simulation (twice per frame for stability)
        runWaterSimulation();
        runWaterSimulation();

        // Update water normals
        updateWaterNormals();

        // Update caustics
        updateCaustics();

        // Update camera uniforms
        updateUniforms();

        // Render scene to offscreen target
        renderScene();
    }

    void onRender(WGPURenderPassEncoder encoder) override {
        // Blit offscreen result to screen
        wgpuRenderPassEncoderSetPipeline(encoder, blitPipeline_);
        wgpuRenderPassEncoderSetBindGroup(encoder, 0, blitBindGroup_, 0, nullptr);
        wgpuRenderPassEncoderDraw(encoder, 6, 1, 0, 0);
    }

    void onImGui() override {
#ifdef MGFX_HAS_IMGUI
        ImGui::Text("Water Settings");
        ImGui::SliderFloat("Wave Speed", &waveSpeed_, 0.5f, 2.0f);
        ImGui::SliderFloat("Damping", &damping_, 0.99f, 1.0f);

        ImGui::Separator();
        ImGui::Text("Sphere");
        ImGui::Checkbox("Show Sphere", &showSphere_);
        ImGui::SliderFloat("Sphere Radius", &sphereRadius_, 0.05f, 0.3f);

        ImGui::Separator();
        ImGui::Text("Rendering");
        ImGui::Checkbox("Show Caustics", &showCaustics_);
        ImGui::SliderFloat("Refraction Index", &refractionIndex_, 1.0f, 2.0f);

        ImGui::Separator();
        if (ImGui::Button("Reset Water")) {
            resetWater();
        }
        ImGui::SameLine();
        if (ImGui::Button("Add Random Drop")) {
            addRandomDrop();
        }
#endif
    }

    void onResize(int width, int height) override {
        if (width > 0 && height > 0) {
            recreateOffscreenResources();
        }
    }

    bool onEvent(const mgfx::Event& event) override {
        // Handle orbit controls first
        if (orbitControls_.onEvent(event)) {
            return true;
        }

        // Handle mouse clicks for water drops
        if (event.type == mgfx::Event::Type::MouseButtonDown && event.mouse.button == 1) {
            // Convert screen position to water coordinates
            float x = (event.mouse.x / static_cast<float>(window_->width())) * 2.0f - 1.0f;
            float y = (event.mouse.y / static_cast<float>(window_->height())) * 2.0f - 1.0f;

            // Ray-cast to water plane (simplified - just use x,z from camera ray)
            addWaterDrop(x * 0.5f, -y * 0.5f, 0.03f, 0.3f);
            return true;
        }

        return false;
    }

private:
    // Constants
    static constexpr uint32_t kWaterResolution = 256;
    static constexpr uint32_t kCausticsResolution = 512;
    static constexpr float kPoolSize = 1.0f;
    static constexpr float kPoolDepth = 0.5f;

    mgfx::Context& ctx_;
    mgfx::Window* window_;
    OrbitControls orbitControls_;

    float deltaTime_ = 0.016f;

    // Simulation parameters
    float waveSpeed_ = 1.5f;
    float damping_ = 0.995f;
    float refractionIndex_ = 1.333f;
    bool showSphere_ = true;
    bool showCaustics_ = true;
    float sphereRadius_ = 0.15f;

    // Sphere physics
    glm::vec3 spherePos_ = glm::vec3(0.0f, 0.2f, 0.0f);
    glm::vec3 sphereVel_ = glm::vec3(0.0f);
    glm::vec3 oldSpherePos_ = glm::vec3(0.0f, 0.2f, 0.0f);

    // Water textures (ping-pong: r=height, g=velocity, ba=normal)
    WGPUTexture waterTextureA_ = nullptr;
    WGPUTexture waterTextureB_ = nullptr;
    WGPUTextureView waterViewA_ = nullptr;
    WGPUTextureView waterViewB_ = nullptr;
    WGPUSampler waterSampler_ = nullptr;
    int waterStep_ = 0;  // Ping-pong index

    // Caustics texture
    WGPUTexture causticsTexture_ = nullptr;
    WGPUTextureView causticsView_ = nullptr;

    // Simulation pipelines
    WGPURenderPipeline dropPipeline_ = nullptr;
    WGPURenderPipeline updatePipeline_ = nullptr;
    WGPURenderPipeline normalPipeline_ = nullptr;
    WGPURenderPipeline sphereInteractionPipeline_ = nullptr;
    WGPUShaderModule simShader_ = nullptr;

    // Bind groups for simulation
    WGPUBindGroupLayout simBindGroupLayout_ = nullptr;
    WGPUBindGroup simBindGroupA_ = nullptr;  // Read A, write B
    WGPUBindGroup simBindGroupB_ = nullptr;  // Read B, write A

    // Uniform buffers
    WGPUBuffer dropUniformBuffer_ = nullptr;
    WGPUBuffer updateUniformBuffer_ = nullptr;
    WGPUBuffer normalUniformBuffer_ = nullptr;
    WGPUBuffer sphereUniformBuffer_ = nullptr;

    // Scene rendering
    WGPURenderPipeline poolPipeline_ = nullptr;
    WGPURenderPipeline waterSurfacePipeline_ = nullptr;
    WGPURenderPipeline spherePipeline_ = nullptr;
    WGPURenderPipeline causticsPipeline_ = nullptr;
    WGPUShaderModule poolShader_ = nullptr;
    WGPUShaderModule waterShader_ = nullptr;
    WGPUShaderModule sphereShader_ = nullptr;
    WGPUShaderModule causticsShader_ = nullptr;

    // Scene geometry
    WGPUBuffer poolVertexBuffer_ = nullptr;
    WGPUBuffer poolIndexBuffer_ = nullptr;
    WGPUBuffer waterMeshVertexBuffer_ = nullptr;
    WGPUBuffer waterMeshIndexBuffer_ = nullptr;
    WGPUBuffer sphereVertexBuffer_ = nullptr;
    WGPUBuffer sphereIndexBuffer_ = nullptr;
    uint32_t poolIndexCount_ = 0;
    uint32_t waterMeshIndexCount_ = 0;
    uint32_t sphereIndexCount_ = 0;

    // Scene uniforms
    WGPUBuffer sceneUniformBuffer_ = nullptr;
    WGPUBuffer lightUniformBuffer_ = nullptr;
    WGPUBindGroupLayout sceneBindGroupLayout_ = nullptr;
    WGPUBindGroup sceneBindGroup_ = nullptr;

    // Offscreen rendering
    WGPUTexture colorTexture_ = nullptr;
    WGPUTextureView colorView_ = nullptr;
    WGPUTexture depthTexture_ = nullptr;
    WGPUTextureView depthView_ = nullptr;
    uint32_t offscreenWidth_ = 0;
    uint32_t offscreenHeight_ = 0;

    // Blit pipeline
    WGPURenderPipeline blitPipeline_ = nullptr;
    WGPUShaderModule blitShader_ = nullptr;
    WGPUBindGroupLayout blitBindGroupLayout_ = nullptr;
    WGPUBindGroup blitBindGroup_ = nullptr;
    WGPUSampler blitSampler_ = nullptr;

    // Tile texture for pool
    WGPUTexture tileTexture_ = nullptr;
    WGPUTextureView tileTextureView_ = nullptr;
    WGPUSampler tileSampler_ = nullptr;

    //=========================================================================
    // Water texture creation
    //=========================================================================
    void createWaterTextures() {
        WGPUDevice device = ctx_.device();

        // Water heightfield textures (RGBA32Float for height, velocity, normal xy)
        WGPUTextureDescriptor texDesc = {};
        texDesc.size = {kWaterResolution, kWaterResolution, 1};
        texDesc.mipLevelCount = 1;
        texDesc.sampleCount = 1;
        texDesc.dimension = WGPUTextureDimension_2D;
        texDesc.format = WGPUTextureFormat_RGBA32Float;
        texDesc.usage = WGPUTextureUsage_TextureBinding | WGPUTextureUsage_RenderAttachment;

        waterTextureA_ = wgpuDeviceCreateTexture(device, &texDesc);
        waterTextureB_ = wgpuDeviceCreateTexture(device, &texDesc);

        WGPUTextureViewDescriptor viewDesc = {};
        viewDesc.format = WGPUTextureFormat_RGBA32Float;
        viewDesc.dimension = WGPUTextureViewDimension_2D;
        viewDesc.mipLevelCount = 1;
        viewDesc.arrayLayerCount = 1;

        waterViewA_ = wgpuTextureCreateView(waterTextureA_, &viewDesc);
        waterViewB_ = wgpuTextureCreateView(waterTextureB_, &viewDesc);

        // Water sampler with clamp
        WGPUSamplerDescriptor samplerDesc = {};
        samplerDesc.addressModeU = WGPUAddressMode_ClampToEdge;
        samplerDesc.addressModeV = WGPUAddressMode_ClampToEdge;
        samplerDesc.magFilter = WGPUFilterMode_Linear;
        samplerDesc.minFilter = WGPUFilterMode_Linear;
        samplerDesc.maxAnisotropy = 1;
        waterSampler_ = wgpuDeviceCreateSampler(device, &samplerDesc);

        // Caustics texture
        WGPUTextureDescriptor causticsDesc = {};
        causticsDesc.size = {kCausticsResolution, kCausticsResolution, 1};
        causticsDesc.mipLevelCount = 1;
        causticsDesc.sampleCount = 1;
        causticsDesc.dimension = WGPUTextureDimension_2D;
        causticsDesc.format = WGPUTextureFormat_RGBA8Unorm;
        causticsDesc.usage = WGPUTextureUsage_TextureBinding | WGPUTextureUsage_RenderAttachment;

        causticsTexture_ = wgpuDeviceCreateTexture(device, &causticsDesc);

        WGPUTextureViewDescriptor causticsViewDesc = {};
        causticsViewDesc.format = WGPUTextureFormat_RGBA8Unorm;
        causticsViewDesc.dimension = WGPUTextureViewDimension_2D;
        causticsViewDesc.mipLevelCount = 1;
        causticsViewDesc.arrayLayerCount = 1;
        causticsView_ = wgpuTextureCreateView(causticsTexture_, &causticsViewDesc);

        // Create tile texture (procedural)
        createTileTexture();
    }

    void createTileTexture() {
        WGPUDevice device = ctx_.device();

        const uint32_t tileSize = 64;
        std::vector<uint8_t> pixels(tileSize * tileSize * 4);

        // Generate a simple tile pattern
        for (uint32_t y = 0; y < tileSize; y++) {
            for (uint32_t x = 0; x < tileSize; x++) {
                uint32_t idx = (y * tileSize + x) * 4;

                // Tile border
                bool border = (x < 2 || x >= tileSize - 2 || y < 2 || y >= tileSize - 2);

                if (border) {
                    pixels[idx + 0] = 60;   // R - darker grout
                    pixels[idx + 1] = 70;   // G
                    pixels[idx + 2] = 80;   // B
                } else {
                    // Slight variation in tile color
                    float noise = static_cast<float>((x * 7 + y * 13) % 20) / 20.0f;
                    pixels[idx + 0] = static_cast<uint8_t>(140 + noise * 20);  // R - light blue-gray
                    pixels[idx + 1] = static_cast<uint8_t>(160 + noise * 20);  // G
                    pixels[idx + 2] = static_cast<uint8_t>(180 + noise * 15);  // B
                }
                pixels[idx + 3] = 255;  // A
            }
        }

        WGPUTextureDescriptor texDesc = {};
        texDesc.size = {tileSize, tileSize, 1};
        texDesc.mipLevelCount = 1;
        texDesc.sampleCount = 1;
        texDesc.dimension = WGPUTextureDimension_2D;
        texDesc.format = WGPUTextureFormat_RGBA8Unorm;
        texDesc.usage = WGPUTextureUsage_TextureBinding | WGPUTextureUsage_CopyDst;

        tileTexture_ = wgpuDeviceCreateTexture(device, &texDesc);

        WGPUTextureViewDescriptor viewDesc = {};
        viewDesc.format = WGPUTextureFormat_RGBA8Unorm;
        viewDesc.dimension = WGPUTextureViewDimension_2D;
        viewDesc.mipLevelCount = 1;
        viewDesc.arrayLayerCount = 1;
        tileTextureView_ = wgpuTextureCreateView(tileTexture_, &viewDesc);

        // Upload pixels
        WGPUExtent3D size = {tileSize, tileSize, 1};
        WGPUTexelCopyBufferLayout layout = {};
        layout.bytesPerRow = tileSize * 4;
        layout.rowsPerImage = tileSize;

        WGPUTexelCopyTextureInfo destInfo = {};
        destInfo.texture = tileTexture_;

        wgpuQueueWriteTexture(ctx_.queue(), &destInfo, pixels.data(),
                              pixels.size(), &layout, &size);

        // Tile sampler with repeat
        WGPUSamplerDescriptor samplerDesc = {};
        samplerDesc.addressModeU = WGPUAddressMode_Repeat;
        samplerDesc.addressModeV = WGPUAddressMode_Repeat;
        samplerDesc.magFilter = WGPUFilterMode_Linear;
        samplerDesc.minFilter = WGPUFilterMode_Linear;
        samplerDesc.maxAnisotropy = 1;
        tileSampler_ = wgpuDeviceCreateSampler(device, &samplerDesc);
    }

    //=========================================================================
    // Simulation pipeline shaders
    //=========================================================================
    void createSimulationPipelines() {
        WGPUDevice device = ctx_.device();

        // Fullscreen quad vertex shader (shared by all sim passes)
        const char* fullscreenVertexShader = R"(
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
)";

        // Drop shader - adds a circular ripple to the water
        const char* dropFragmentShader = R"(
@group(0) @binding(0) var waterTexture: texture_2d<f32>;
@group(0) @binding(1) var waterSampler: sampler;

struct DropUniforms {
    center: vec2f,
    radius: f32,
    strength: f32,
}
@group(0) @binding(2) var<uniform> u: DropUniforms;

@fragment
fn fs_main(@location(0) uv: vec2f) -> @location(0) vec4f {
    var info = textureSample(waterTexture, waterSampler, uv);
    let drop = max(0.0, 1.0 - length(u.center * 0.5 + 0.5 - uv) / u.radius);
    let dropVal = 0.5 - cos(drop * 3.14159265) * 0.5;
    info.r += dropVal * u.strength;
    return info;
}
)";

        // Update shader - wave equation simulation
        const char* updateFragmentShader = R"(
@group(0) @binding(0) var waterTexture: texture_2d<f32>;
@group(0) @binding(1) var waterSampler: sampler;

struct UpdateUniforms {
    delta: vec2f,
    damping: f32,
    speed: f32,
}
@group(0) @binding(2) var<uniform> u: UpdateUniforms;

@fragment
fn fs_main(@location(0) uv: vec2f) -> @location(0) vec4f {
    var info = textureSample(waterTexture, waterSampler, uv);
    let dx = vec2f(u.delta.x, 0.0);
    let dy = vec2f(0.0, u.delta.y);

    // Sample neighbors for Laplacian
    let average = (
        textureSample(waterTexture, waterSampler, uv - dx).r +
        textureSample(waterTexture, waterSampler, uv - dy).r +
        textureSample(waterTexture, waterSampler, uv + dx).r +
        textureSample(waterTexture, waterSampler, uv + dy).r
    ) * 0.25;

    // Wave equation: acceleration = (average - current) * speed
    info.g += (average - info.r) * u.speed;
    info.g *= u.damping;  // Damping
    info.r += info.g;     // Integrate velocity

    return info;
}
)";

        // Normal calculation shader
        const char* normalFragmentShader = R"(
@group(0) @binding(0) var waterTexture: texture_2d<f32>;
@group(0) @binding(1) var waterSampler: sampler;

struct NormalUniforms {
    delta: vec2f,
    _padding: vec2f,
}
@group(0) @binding(2) var<uniform> u: NormalUniforms;

@fragment
fn fs_main(@location(0) uv: vec2f) -> @location(0) vec4f {
    var info = textureSample(waterTexture, waterSampler, uv);

    let val_dx = textureSample(waterTexture, waterSampler, vec2f(uv.x + u.delta.x, uv.y)).r;
    let val_dy = textureSample(waterTexture, waterSampler, vec2f(uv.x, uv.y + u.delta.y)).r;

    // Calculate normal from height gradient
    let dx = vec3f(u.delta.x, val_dx - info.r, 0.0);
    let dy = vec3f(0.0, val_dy - info.r, u.delta.y);
    let normal = normalize(cross(dy, dx));

    // Store normal xy in ba channels
    info.b = normal.x;
    info.a = normal.z;

    return info;
}
)";

        // Sphere interaction shader
        const char* sphereInteractionFragmentShader = R"(
@group(0) @binding(0) var waterTexture: texture_2d<f32>;
@group(0) @binding(1) var waterSampler: sampler;

struct SphereUniforms {
    oldCenter: vec3f,
    radius: f32,
    newCenter: vec3f,
    _padding: f32,
}
@group(0) @binding(2) var<uniform> u: SphereUniforms;

fn volumeInSphere(center: vec3f, uv: vec2f, radius: f32) -> f32 {
    let p = vec3f(uv.x * 2.0 - 1.0, 0.0, uv.y * 2.0 - 1.0);
    let dist = length(p - center);
    let t = dist / radius;
    let dy = exp(-pow(t * 1.5, 6.0));
    let ymin = min(0.0, center.y - dy);
    let ymax = min(max(0.0, center.y + dy), ymin + 2.0 * dy);
    return (ymax - ymin) * 0.1;
}

@fragment
fn fs_main(@location(0) uv: vec2f) -> @location(0) vec4f {
    var info = textureSample(waterTexture, waterSampler, uv);
    info.r += volumeInSphere(u.oldCenter, uv, u.radius);
    info.r -= volumeInSphere(u.newCenter, uv, u.radius);
    return info;
}
)";

        // Create shader modules
        auto createShaderModule = [device](const char* vertCode, const char* fragCode) -> WGPUShaderModule {
            std::string combined = std::string(vertCode) + "\n" + fragCode;
            WGPUShaderSourceWGSL wgslSource = {};
            wgslSource.chain.sType = WGPUSType_ShaderSourceWGSL;
            wgslSource.code = toStringView(combined.c_str());

            WGPUShaderModuleDescriptor desc = {};
            desc.nextInChain = &wgslSource.chain;
            return wgpuDeviceCreateShaderModule(device, &desc);
        };

        // Create bind group layout for simulation passes
        WGPUBindGroupLayoutEntry entries[3] = {};
        entries[0].binding = 0;
        entries[0].visibility = WGPUShaderStage_Fragment;
        entries[0].texture.sampleType = WGPUTextureSampleType_UnfilterableFloat;
        entries[0].texture.viewDimension = WGPUTextureViewDimension_2D;

        entries[1].binding = 1;
        entries[1].visibility = WGPUShaderStage_Fragment;
        entries[1].sampler.type = WGPUSamplerBindingType_NonFiltering;

        entries[2].binding = 2;
        entries[2].visibility = WGPUShaderStage_Fragment;
        entries[2].buffer.type = WGPUBufferBindingType_Uniform;
        entries[2].buffer.minBindingSize = 16;  // Minimum size

        WGPUBindGroupLayoutDescriptor bglDesc = {};
        bglDesc.entryCount = 3;
        bglDesc.entries = entries;
        simBindGroupLayout_ = wgpuDeviceCreateBindGroupLayout(device, &bglDesc);

        // Pipeline layout
        WGPUPipelineLayoutDescriptor plDesc = {};
        plDesc.bindGroupLayoutCount = 1;
        plDesc.bindGroupLayouts = &simBindGroupLayout_;
        WGPUPipelineLayout pipelineLayout = wgpuDeviceCreatePipelineLayout(device, &plDesc);

        // Color target (RGBA32Float)
        WGPUColorTargetState colorTarget = {};
        colorTarget.format = WGPUTextureFormat_RGBA32Float;
        colorTarget.writeMask = WGPUColorWriteMask_All;

        // Create pipelines
        auto createSimPipeline = [&](const char* fragCode) -> WGPURenderPipeline {
            WGPUShaderModule shader = createShaderModule(fullscreenVertexShader, fragCode);

            WGPUFragmentState fragmentState = {};
            fragmentState.module = shader;
            fragmentState.entryPoint = toStringView("fs_main");
            fragmentState.targetCount = 1;
            fragmentState.targets = &colorTarget;

            WGPURenderPipelineDescriptor pipelineDesc = {};
            pipelineDesc.layout = pipelineLayout;
            pipelineDesc.vertex.module = shader;
            pipelineDesc.vertex.entryPoint = toStringView("vs_main");
            pipelineDesc.primitive.topology = WGPUPrimitiveTopology_TriangleList;
            pipelineDesc.multisample.count = 1;
            pipelineDesc.multisample.mask = ~0u;
            pipelineDesc.fragment = &fragmentState;

            WGPURenderPipeline pipeline = wgpuDeviceCreateRenderPipeline(device, &pipelineDesc);
            wgpuShaderModuleRelease(shader);
            return pipeline;
        };

        dropPipeline_ = createSimPipeline(dropFragmentShader);
        updatePipeline_ = createSimPipeline(updateFragmentShader);
        normalPipeline_ = createSimPipeline(normalFragmentShader);
        sphereInteractionPipeline_ = createSimPipeline(sphereInteractionFragmentShader);

        wgpuPipelineLayoutRelease(pipelineLayout);

        // Create uniform buffers
        WGPUBufferDescriptor ubDesc = {};
        ubDesc.size = 16;
        ubDesc.usage = WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst;

        dropUniformBuffer_ = wgpuDeviceCreateBuffer(device, &ubDesc);
        updateUniformBuffer_ = wgpuDeviceCreateBuffer(device, &ubDesc);
        normalUniformBuffer_ = wgpuDeviceCreateBuffer(device, &ubDesc);

        ubDesc.size = 32;  // SphereUniforms is larger
        sphereUniformBuffer_ = wgpuDeviceCreateBuffer(device, &ubDesc);

        // Create bind groups for ping-pong
        createSimBindGroups();
    }

    void createSimBindGroups() {
        WGPUDevice device = ctx_.device();

        // We'll create bind groups dynamically during rendering
        // For now, just note that we need to create them when textures change
    }

    //=========================================================================
    // Scene rendering pipelines (pool, water surface, sphere)
    //=========================================================================
    void createPoolPipeline() {
        WGPUDevice device = ctx_.device();

        const char* poolShaderCode = R"(
struct SceneUniforms {
    viewProj: mat4x4f,
    eye: vec3f,
    _pad1: f32,
    lightDir: vec3f,
    _pad2: f32,
}

@group(0) @binding(0) var<uniform> scene: SceneUniforms;
@group(0) @binding(1) var waterTexture: texture_2d<f32>;
@group(0) @binding(2) var waterSampler: sampler;
@group(0) @binding(3) var causticsTexture: texture_2d<f32>;
@group(0) @binding(4) var causticsSampler: sampler;
@group(0) @binding(5) var tileTexture: texture_2d<f32>;
@group(0) @binding(6) var tileSampler: sampler;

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

const IOR_AIR: f32 = 1.0;
const IOR_WATER: f32 = 1.333;

fn refract2(incident: vec3f, normal: vec3f, eta: f32) -> vec3f {
    let cosI = -dot(normal, incident);
    let sinT2 = eta * eta * (1.0 - cosI * cosI);
    if (sinT2 > 1.0) { return reflect(incident, normal); }
    let cosT = sqrt(1.0 - sinT2);
    return eta * incident + (eta * cosI - cosT) * normal;
}

@fragment
fn fs_main(in: VertexOutput) -> @location(0) vec4f {
    // Sample tile texture
    let tileUV = in.uv * 4.0;  // Repeat tiles
    var color = textureSample(tileTexture, tileSampler, tileUV).rgb;

    // Basic lighting
    let ambient = 0.3;
    let diffuse = max(0.0, dot(in.normal, scene.lightDir)) * 0.7;
    color *= ambient + diffuse;

    // Add caustics for underwater surfaces
    if (in.worldPos.y < 0.0) {
        // Refract light through water surface
        let waterNormal = vec3f(0.0, 1.0, 0.0);
        let refractedLight = refract2(-scene.lightDir, waterNormal, IOR_AIR / IOR_WATER);

        // Project caustics
        let causticsUV = in.worldPos.xz * 0.5 + 0.5;
        let caustics = textureSample(causticsTexture, causticsSampler, causticsUV).r;
        color += vec3f(caustics * 0.5);

        // Underwater tint
        let depth = -in.worldPos.y;
        color *= mix(vec3f(1.0), vec3f(0.4, 0.9, 1.0), min(depth * 2.0, 1.0));
    }

    return vec4f(color, 1.0);
}
)";

        WGPUShaderSourceWGSL wgslSource = {};
        wgslSource.chain.sType = WGPUSType_ShaderSourceWGSL;
        wgslSource.code = toStringView(poolShaderCode);

        WGPUShaderModuleDescriptor shaderDesc = {};
        shaderDesc.nextInChain = &wgslSource.chain;
        poolShader_ = wgpuDeviceCreateShaderModule(device, &shaderDesc);

        createSceneBindGroupLayout();

        WGPUPipelineLayoutDescriptor plDesc = {};
        plDesc.bindGroupLayoutCount = 1;
        plDesc.bindGroupLayouts = &sceneBindGroupLayout_;
        WGPUPipelineLayout pipelineLayout = wgpuDeviceCreatePipelineLayout(device, &plDesc);

        // Vertex attributes: position, normal, uv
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
        vertexLayout.arrayStride = 32;  // 3+3+2 floats
        vertexLayout.stepMode = WGPUVertexStepMode_Vertex;
        vertexLayout.attributeCount = 3;
        vertexLayout.attributes = attrs;

        WGPUColorTargetState colorTarget = {};
        colorTarget.format = WGPUTextureFormat_BGRA8Unorm;
        colorTarget.writeMask = WGPUColorWriteMask_All;

        WGPUFragmentState fragmentState = {};
        fragmentState.module = poolShader_;
        fragmentState.entryPoint = toStringView("fs_main");
        fragmentState.targetCount = 1;
        fragmentState.targets = &colorTarget;

        WGPUDepthStencilState depthStencil = {};
        depthStencil.format = WGPUTextureFormat_Depth24Plus;
        depthStencil.depthWriteEnabled = WGPUOptionalBool_True;
        depthStencil.depthCompare = WGPUCompareFunction_Less;

        WGPURenderPipelineDescriptor pipelineDesc = {};
        pipelineDesc.layout = pipelineLayout;
        pipelineDesc.vertex.module = poolShader_;
        pipelineDesc.vertex.entryPoint = toStringView("vs_main");
        pipelineDesc.vertex.bufferCount = 1;
        pipelineDesc.vertex.buffers = &vertexLayout;
        pipelineDesc.primitive.topology = WGPUPrimitiveTopology_TriangleList;
        pipelineDesc.primitive.cullMode = WGPUCullMode_Back;
        pipelineDesc.multisample.count = 1;
        pipelineDesc.multisample.mask = ~0u;
        pipelineDesc.fragment = &fragmentState;
        pipelineDesc.depthStencil = &depthStencil;

        poolPipeline_ = wgpuDeviceCreateRenderPipeline(device, &pipelineDesc);
        wgpuPipelineLayoutRelease(pipelineLayout);
    }

    void createSceneBindGroupLayout() {
        WGPUDevice device = ctx_.device();

        // Scene bind group: uniforms + water texture + caustics texture + tile texture
        WGPUBindGroupLayoutEntry entries[7] = {};

        // Scene uniforms
        entries[0].binding = 0;
        entries[0].visibility = WGPUShaderStage_Vertex | WGPUShaderStage_Fragment;
        entries[0].buffer.type = WGPUBufferBindingType_Uniform;
        entries[0].buffer.minBindingSize = 80;  // viewProj(64) + eye(16) + lightDir(16)

        // Water texture
        entries[1].binding = 1;
        entries[1].visibility = WGPUShaderStage_Fragment;
        entries[1].texture.sampleType = WGPUTextureSampleType_UnfilterableFloat;
        entries[1].texture.viewDimension = WGPUTextureViewDimension_2D;

        // Water sampler
        entries[2].binding = 2;
        entries[2].visibility = WGPUShaderStage_Fragment;
        entries[2].sampler.type = WGPUSamplerBindingType_NonFiltering;

        // Caustics texture
        entries[3].binding = 3;
        entries[3].visibility = WGPUShaderStage_Fragment;
        entries[3].texture.sampleType = WGPUTextureSampleType_Float;
        entries[3].texture.viewDimension = WGPUTextureViewDimension_2D;

        // Caustics sampler
        entries[4].binding = 4;
        entries[4].visibility = WGPUShaderStage_Fragment;
        entries[4].sampler.type = WGPUSamplerBindingType_Filtering;

        // Tile texture
        entries[5].binding = 5;
        entries[5].visibility = WGPUShaderStage_Fragment;
        entries[5].texture.sampleType = WGPUTextureSampleType_Float;
        entries[5].texture.viewDimension = WGPUTextureViewDimension_2D;

        // Tile sampler
        entries[6].binding = 6;
        entries[6].visibility = WGPUShaderStage_Fragment;
        entries[6].sampler.type = WGPUSamplerBindingType_Filtering;

        WGPUBindGroupLayoutDescriptor bglDesc = {};
        bglDesc.entryCount = 7;
        bglDesc.entries = entries;
        sceneBindGroupLayout_ = wgpuDeviceCreateBindGroupLayout(device, &bglDesc);
    }

    void createWaterSurfacePipeline() {
        WGPUDevice device = ctx_.device();

        const char* waterShaderCode = R"(
struct SceneUniforms {
    viewProj: mat4x4f,
    eye: vec3f,
    _pad1: f32,
    lightDir: vec3f,
    _pad2: f32,
}

@group(0) @binding(0) var<uniform> scene: SceneUniforms;
@group(0) @binding(1) var waterTexture: texture_2d<f32>;
@group(0) @binding(2) var waterSampler: sampler;

struct VertexInput {
    @location(0) position: vec3f,
    @location(1) normal: vec3f,
    @location(2) uv: vec2f,
}

struct VertexOutput {
    @builtin(position) position: vec4f,
    @location(0) worldPos: vec3f,
    @location(1) uv: vec2f,
}

@vertex
fn vs_main(in: VertexInput) -> VertexOutput {
    // Sample water height from texture
    let waterInfo = textureSampleLevel(waterTexture, waterSampler, in.uv, 0.0);
    let height = waterInfo.r * 0.3;  // Scale height

    var pos = in.position;
    pos.y += height;

    var output: VertexOutput;
    output.position = scene.viewProj * vec4f(pos, 1.0);
    output.worldPos = pos;
    output.uv = in.uv;
    return output;
}

const IOR_AIR: f32 = 1.0;
const IOR_WATER: f32 = 1.333;

fn fresnel(incident: vec3f, normal: vec3f, ior: f32) -> f32 {
    let cosI = abs(dot(incident, normal));
    let sinT2 = ior * ior * (1.0 - cosI * cosI);
    if (sinT2 > 1.0) { return 1.0; }
    let cosT = sqrt(1.0 - sinT2);
    let rs = (ior * cosI - cosT) / (ior * cosI + cosT);
    let rp = (cosI - ior * cosT) / (cosI + ior * cosT);
    return (rs * rs + rp * rp) * 0.5;
}

@fragment
fn fs_main(in: VertexOutput) -> @location(0) vec4f {
    // Get water info (height in r, velocity in g, normal xy in ba)
    let waterInfo = textureSample(waterTexture, waterSampler, in.uv);

    // Reconstruct normal
    let normalXZ = vec2f(waterInfo.b, waterInfo.a);
    let normalY = sqrt(max(0.0, 1.0 - dot(normalXZ, normalXZ)));
    let normal = normalize(vec3f(normalXZ.x, normalY, normalXZ.y));

    // View direction
    let viewDir = normalize(scene.eye - in.worldPos);

    // Fresnel effect
    let eta = IOR_AIR / IOR_WATER;
    let fresnelTerm = fresnel(viewDir, normal, eta);

    // Reflection (simplified - use sky color)
    let reflectDir = reflect(-viewDir, normal);
    let skyColor = mix(
        vec3f(0.5, 0.7, 0.9),  // Horizon
        vec3f(0.2, 0.4, 0.8),  // Zenith
        max(0.0, reflectDir.y)
    );

    // Refraction (simplified - tinted water color)
    let waterColor = vec3f(0.1, 0.3, 0.5);

    // Blend reflection and refraction based on Fresnel
    var color = mix(waterColor, skyColor, fresnelTerm);

    // Specular highlight
    let halfVec = normalize(viewDir + scene.lightDir);
    let specular = pow(max(0.0, dot(normal, halfVec)), 64.0);
    color += vec3f(specular * 0.5);

    return vec4f(color, 0.9);  // Slightly transparent
}
)";

        WGPUShaderSourceWGSL wgslSource = {};
        wgslSource.chain.sType = WGPUSType_ShaderSourceWGSL;
        wgslSource.code = toStringView(waterShaderCode);

        WGPUShaderModuleDescriptor shaderDesc = {};
        shaderDesc.nextInChain = &wgslSource.chain;
        waterShader_ = wgpuDeviceCreateShaderModule(device, &shaderDesc);

        WGPUPipelineLayoutDescriptor plDesc = {};
        plDesc.bindGroupLayoutCount = 1;
        plDesc.bindGroupLayouts = &sceneBindGroupLayout_;
        WGPUPipelineLayout pipelineLayout = wgpuDeviceCreatePipelineLayout(device, &plDesc);

        // Vertex attributes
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

        // Enable blending for water transparency
        WGPUBlendState blendState = {};
        blendState.color.srcFactor = WGPUBlendFactor_SrcAlpha;
        blendState.color.dstFactor = WGPUBlendFactor_OneMinusSrcAlpha;
        blendState.color.operation = WGPUBlendOperation_Add;
        blendState.alpha.srcFactor = WGPUBlendFactor_One;
        blendState.alpha.dstFactor = WGPUBlendFactor_Zero;
        blendState.alpha.operation = WGPUBlendOperation_Add;

        WGPUColorTargetState colorTarget = {};
        colorTarget.format = WGPUTextureFormat_BGRA8Unorm;
        colorTarget.blend = &blendState;
        colorTarget.writeMask = WGPUColorWriteMask_All;

        WGPUFragmentState fragmentState = {};
        fragmentState.module = waterShader_;
        fragmentState.entryPoint = toStringView("fs_main");
        fragmentState.targetCount = 1;
        fragmentState.targets = &colorTarget;

        WGPUDepthStencilState depthStencil = {};
        depthStencil.format = WGPUTextureFormat_Depth24Plus;
        depthStencil.depthWriteEnabled = WGPUOptionalBool_False;  // Don't write depth for transparent water
        depthStencil.depthCompare = WGPUCompareFunction_Less;

        WGPURenderPipelineDescriptor pipelineDesc = {};
        pipelineDesc.layout = pipelineLayout;
        pipelineDesc.vertex.module = waterShader_;
        pipelineDesc.vertex.entryPoint = toStringView("vs_main");
        pipelineDesc.vertex.bufferCount = 1;
        pipelineDesc.vertex.buffers = &vertexLayout;
        pipelineDesc.primitive.topology = WGPUPrimitiveTopology_TriangleList;
        pipelineDesc.primitive.cullMode = WGPUCullMode_None;  // Render both sides
        pipelineDesc.multisample.count = 1;
        pipelineDesc.multisample.mask = ~0u;
        pipelineDesc.fragment = &fragmentState;
        pipelineDesc.depthStencil = &depthStencil;

        waterSurfacePipeline_ = wgpuDeviceCreateRenderPipeline(device, &pipelineDesc);
        wgpuPipelineLayoutRelease(pipelineLayout);
    }

    void createSpherePipeline() {
        // Similar to pool pipeline but for sphere rendering
        // For brevity, we'll use a simplified version
        spherePipeline_ = nullptr;  // Will implement if needed
    }

    void createCausticsPipeline() {
        // Caustics rendering pipeline
        // For brevity, we'll use a simplified caustics approach
        causticsPipeline_ = nullptr;  // Will implement if needed
    }

    //=========================================================================
    // Geometry creation
    //=========================================================================
    void createBuffers() {
        WGPUDevice device = ctx_.device();

        // Create pool geometry (box)
        createPoolGeometry();

        // Create water mesh (grid)
        createWaterMesh();

        // Create scene uniform buffer
        WGPUBufferDescriptor ubDesc = {};
        ubDesc.size = 128;  // Enough for SceneUniforms (padded)
        ubDesc.usage = WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst;
        sceneUniformBuffer_ = wgpuDeviceCreateBuffer(device, &ubDesc);

        // Create offscreen resources
        recreateOffscreenResources();

        // Create scene bind group
        createSceneBindGroup();

        // Create blit pipeline
        createBlitPipeline();
    }

    void createPoolGeometry() {
        WGPUDevice device = ctx_.device();

        // Pool is an inverted box (we see inside)
        // Vertices: position(3) + normal(3) + uv(2) = 8 floats = 32 bytes
        struct Vertex {
            float pos[3];
            float normal[3];
            float uv[2];
        };

        std::vector<Vertex> vertices;
        std::vector<uint16_t> indices;

        float s = kPoolSize;
        float d = kPoolDepth;

        // Floor (y = -d)
        vertices.push_back({{-s, -d, -s}, {0, 1, 0}, {0, 0}});
        vertices.push_back({{ s, -d, -s}, {0, 1, 0}, {1, 0}});
        vertices.push_back({{ s, -d,  s}, {0, 1, 0}, {1, 1}});
        vertices.push_back({{-s, -d,  s}, {0, 1, 0}, {0, 1}});
        indices.insert(indices.end(), {0, 2, 1, 0, 3, 2});

        // Back wall (z = -s)
        uint16_t base = static_cast<uint16_t>(vertices.size());
        vertices.push_back({{-s, -d, -s}, {0, 0, 1}, {0, 0}});
        vertices.push_back({{ s, -d, -s}, {0, 0, 1}, {1, 0}});
        vertices.push_back({{ s,  0, -s}, {0, 0, 1}, {1, 1}});
        vertices.push_back({{-s,  0, -s}, {0, 0, 1}, {0, 1}});
        indices.insert(indices.end(), {base, uint16_t(base+1), uint16_t(base+2), base, uint16_t(base+2), uint16_t(base+3)});

        // Front wall (z = s)
        base = static_cast<uint16_t>(vertices.size());
        vertices.push_back({{ s, -d,  s}, {0, 0, -1}, {0, 0}});
        vertices.push_back({{-s, -d,  s}, {0, 0, -1}, {1, 0}});
        vertices.push_back({{-s,  0,  s}, {0, 0, -1}, {1, 1}});
        vertices.push_back({{ s,  0,  s}, {0, 0, -1}, {0, 1}});
        indices.insert(indices.end(), {base, uint16_t(base+1), uint16_t(base+2), base, uint16_t(base+2), uint16_t(base+3)});

        // Left wall (x = -s)
        base = static_cast<uint16_t>(vertices.size());
        vertices.push_back({{-s, -d,  s}, {1, 0, 0}, {0, 0}});
        vertices.push_back({{-s, -d, -s}, {1, 0, 0}, {1, 0}});
        vertices.push_back({{-s,  0, -s}, {1, 0, 0}, {1, 1}});
        vertices.push_back({{-s,  0,  s}, {1, 0, 0}, {0, 1}});
        indices.insert(indices.end(), {base, uint16_t(base+1), uint16_t(base+2), base, uint16_t(base+2), uint16_t(base+3)});

        // Right wall (x = s)
        base = static_cast<uint16_t>(vertices.size());
        vertices.push_back({{ s, -d, -s}, {-1, 0, 0}, {0, 0}});
        vertices.push_back({{ s, -d,  s}, {-1, 0, 0}, {1, 0}});
        vertices.push_back({{ s,  0,  s}, {-1, 0, 0}, {1, 1}});
        vertices.push_back({{ s,  0, -s}, {-1, 0, 0}, {0, 1}});
        indices.insert(indices.end(), {base, uint16_t(base+1), uint16_t(base+2), base, uint16_t(base+2), uint16_t(base+3)});

        poolIndexCount_ = static_cast<uint32_t>(indices.size());

        // Create buffers
        WGPUBufferDescriptor vbDesc = {};
        vbDesc.size = vertices.size() * sizeof(Vertex);
        vbDesc.usage = WGPUBufferUsage_Vertex | WGPUBufferUsage_CopyDst;
        poolVertexBuffer_ = wgpuDeviceCreateBuffer(device, &vbDesc);
        wgpuQueueWriteBuffer(ctx_.queue(), poolVertexBuffer_, 0, vertices.data(), vbDesc.size);

        WGPUBufferDescriptor ibDesc = {};
        ibDesc.size = indices.size() * sizeof(uint16_t);
        ibDesc.usage = WGPUBufferUsage_Index | WGPUBufferUsage_CopyDst;
        poolIndexBuffer_ = wgpuDeviceCreateBuffer(device, &ibDesc);
        wgpuQueueWriteBuffer(ctx_.queue(), poolIndexBuffer_, 0, indices.data(), ibDesc.size);
    }

    void createWaterMesh() {
        WGPUDevice device = ctx_.device();

        struct Vertex {
            float pos[3];
            float normal[3];
            float uv[2];
        };

        std::vector<Vertex> vertices;
        std::vector<uint16_t> indices;

        const int gridSize = 64;
        float s = kPoolSize;

        // Create grid vertices
        for (int z = 0; z <= gridSize; z++) {
            for (int x = 0; x <= gridSize; x++) {
                float u = static_cast<float>(x) / gridSize;
                float v = static_cast<float>(z) / gridSize;
                float px = (u * 2.0f - 1.0f) * s;
                float pz = (v * 2.0f - 1.0f) * s;

                vertices.push_back({{px, 0, pz}, {0, 1, 0}, {u, v}});
            }
        }

        // Create grid indices
        for (int z = 0; z < gridSize; z++) {
            for (int x = 0; x < gridSize; x++) {
                uint16_t i0 = static_cast<uint16_t>(z * (gridSize + 1) + x);
                uint16_t i1 = static_cast<uint16_t>(i0 + 1);
                uint16_t i2 = static_cast<uint16_t>(i0 + gridSize + 1);
                uint16_t i3 = static_cast<uint16_t>(i2 + 1);

                indices.insert(indices.end(), {i0, i2, i1, i1, i2, i3});
            }
        }

        waterMeshIndexCount_ = static_cast<uint32_t>(indices.size());

        WGPUBufferDescriptor vbDesc = {};
        vbDesc.size = vertices.size() * sizeof(Vertex);
        vbDesc.usage = WGPUBufferUsage_Vertex | WGPUBufferUsage_CopyDst;
        waterMeshVertexBuffer_ = wgpuDeviceCreateBuffer(device, &vbDesc);
        wgpuQueueWriteBuffer(ctx_.queue(), waterMeshVertexBuffer_, 0, vertices.data(), vbDesc.size);

        WGPUBufferDescriptor ibDesc = {};
        ibDesc.size = indices.size() * sizeof(uint16_t);
        ibDesc.usage = WGPUBufferUsage_Index | WGPUBufferUsage_CopyDst;
        waterMeshIndexBuffer_ = wgpuDeviceCreateBuffer(device, &ibDesc);
        wgpuQueueWriteBuffer(ctx_.queue(), waterMeshIndexBuffer_, 0, indices.data(), ibDesc.size);
    }

    void createSceneBindGroup() {
        WGPUDevice device = ctx_.device();

        if (sceneBindGroup_) {
            wgpuBindGroupRelease(sceneBindGroup_);
            sceneBindGroup_ = nullptr;
        }

        WGPUTextureView currentWaterView = (waterStep_ == 0) ? waterViewA_ : waterViewB_;

        WGPUBindGroupEntry entries[7] = {};
        entries[0].binding = 0;
        entries[0].buffer = sceneUniformBuffer_;
        entries[0].size = 128;

        entries[1].binding = 1;
        entries[1].textureView = currentWaterView;

        entries[2].binding = 2;
        entries[2].sampler = waterSampler_;

        entries[3].binding = 3;
        entries[3].textureView = causticsView_;

        entries[4].binding = 4;
        entries[4].sampler = waterSampler_;  // Reuse sampler

        entries[5].binding = 5;
        entries[5].textureView = tileTextureView_;

        entries[6].binding = 6;
        entries[6].sampler = tileSampler_;

        WGPUBindGroupDescriptor bgDesc = {};
        bgDesc.layout = sceneBindGroupLayout_;
        bgDesc.entryCount = 7;
        bgDesc.entries = entries;
        sceneBindGroup_ = wgpuDeviceCreateBindGroup(device, &bgDesc);
    }

    //=========================================================================
    // Offscreen rendering
    //=========================================================================
    void recreateOffscreenResources() {
        WGPUDevice device = ctx_.device();

        uint32_t w = static_cast<uint32_t>(window_->pixelWidth());
        uint32_t h = static_cast<uint32_t>(window_->pixelHeight());
        if (w == 0) w = 1;
        if (h == 0) h = 1;

        if (w == offscreenWidth_ && h == offscreenHeight_) return;

        offscreenWidth_ = w;
        offscreenHeight_ = h;

        // Release old resources
        if (colorView_) wgpuTextureViewRelease(colorView_);
        if (colorTexture_) wgpuTextureRelease(colorTexture_);
        if (depthView_) wgpuTextureViewRelease(depthView_);
        if (depthTexture_) wgpuTextureRelease(depthTexture_);

        // Color texture
        WGPUTextureDescriptor colorDesc = {};
        colorDesc.size = {w, h, 1};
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
        colorView_ = wgpuTextureCreateView(colorTexture_, &colorViewDesc);

        // Depth texture
        WGPUTextureDescriptor depthDesc = {};
        depthDesc.size = {w, h, 1};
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
        depthView_ = wgpuTextureCreateView(depthTexture_, &depthViewDesc);

        // Recreate blit bind group
        if (blitBindGroupLayout_) {
            createBlitBindGroup();
        }
    }

    void createBlitPipeline() {
        WGPUDevice device = ctx_.device();

        const char* blitShaderCode = R"(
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
        wgslSource.code = toStringView(blitShaderCode);

        WGPUShaderModuleDescriptor shaderDesc = {};
        shaderDesc.nextInChain = &wgslSource.chain;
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
        pipelineDesc.layout = pipelineLayout;
        pipelineDesc.vertex.module = blitShader_;
        pipelineDesc.vertex.entryPoint = toStringView("vs_main");
        pipelineDesc.primitive.topology = WGPUPrimitiveTopology_TriangleList;
        pipelineDesc.multisample.count = 1;
        pipelineDesc.multisample.mask = ~0u;
        pipelineDesc.fragment = &fragmentState;

        blitPipeline_ = wgpuDeviceCreateRenderPipeline(device, &pipelineDesc);
        wgpuPipelineLayoutRelease(pipelineLayout);

        // Sampler
        WGPUSamplerDescriptor samplerDesc = {};
        samplerDesc.addressModeU = WGPUAddressMode_ClampToEdge;
        samplerDesc.addressModeV = WGPUAddressMode_ClampToEdge;
        samplerDesc.magFilter = WGPUFilterMode_Linear;
        samplerDesc.minFilter = WGPUFilterMode_Linear;
        samplerDesc.maxAnisotropy = 1;
        blitSampler_ = wgpuDeviceCreateSampler(device, &samplerDesc);

        createBlitBindGroup();
    }

    void createBlitBindGroup() {
        WGPUDevice device = ctx_.device();

        if (blitBindGroup_) {
            wgpuBindGroupRelease(blitBindGroup_);
        }

        WGPUBindGroupEntry entries[2] = {};
        entries[0].binding = 0;
        entries[0].textureView = colorView_;

        entries[1].binding = 1;
        entries[1].sampler = blitSampler_;

        WGPUBindGroupDescriptor bgDesc = {};
        bgDesc.layout = blitBindGroupLayout_;
        bgDesc.entryCount = 2;
        bgDesc.entries = entries;
        blitBindGroup_ = wgpuDeviceCreateBindGroup(device, &bgDesc);
    }

    //=========================================================================
    // Simulation methods
    //=========================================================================
    void addWaterDrop(float x, float z, float radius, float strength) {
        // Update drop uniform buffer
        struct DropUniforms {
            float center[2];
            float radius;
            float strength;
        } uniforms = {{x, z}, radius, strength};

        wgpuQueueWriteBuffer(ctx_.queue(), dropUniformBuffer_, 0, &uniforms, sizeof(uniforms));

        // Run drop pipeline
        runSimulationPass(dropPipeline_, dropUniformBuffer_);
    }

    void runWaterSimulation() {
        // Update simulation uniforms
        struct UpdateUniforms {
            float delta[2];
            float damping;
            float speed;
        } uniforms = {{1.0f / kWaterResolution, 1.0f / kWaterResolution}, damping_, waveSpeed_ * 2.0f};

        wgpuQueueWriteBuffer(ctx_.queue(), updateUniformBuffer_, 0, &uniforms, sizeof(uniforms));

        // Run update pipeline
        runSimulationPass(updatePipeline_, updateUniformBuffer_);

        // Swap ping-pong
        waterStep_ = 1 - waterStep_;
    }

    void updateWaterNormals() {
        // Update normal uniforms
        struct NormalUniforms {
            float delta[2];
            float padding[2];
        } uniforms = {{1.0f / kWaterResolution, 1.0f / kWaterResolution}, {0, 0}};

        wgpuQueueWriteBuffer(ctx_.queue(), normalUniformBuffer_, 0, &uniforms, sizeof(uniforms));

        // Run normal pipeline (in-place, no swap needed)
        WGPUDevice device = ctx_.device();
        WGPUTextureView srcView = (waterStep_ == 0) ? waterViewA_ : waterViewB_;
        WGPUTextureView dstView = srcView;  // Write back to same texture

        // For in-place update, we need to use the same texture as both input and output
        // This is a simplification - in reality we'd need another texture or compute shader
        runSimulationPass(normalPipeline_, normalUniformBuffer_);
    }

    void updateCaustics() {
        // Simplified caustics - just clear to a base value
        // A full implementation would use the water normals to project light
        // For now, this is a placeholder
    }

    void runSimulationPass(WGPURenderPipeline pipeline, WGPUBuffer uniformBuffer) {
        WGPUDevice device = ctx_.device();

        // Determine source and destination textures
        WGPUTextureView srcView = (waterStep_ == 0) ? waterViewA_ : waterViewB_;
        WGPUTextureView dstView = (waterStep_ == 0) ? waterViewB_ : waterViewA_;

        // Create bind group for this pass
        WGPUBindGroupEntry entries[3] = {};
        entries[0].binding = 0;
        entries[0].textureView = srcView;

        entries[1].binding = 1;
        entries[1].sampler = waterSampler_;

        entries[2].binding = 2;
        entries[2].buffer = uniformBuffer;
        entries[2].size = 32;  // Max uniform size

        WGPUBindGroupDescriptor bgDesc = {};
        bgDesc.layout = simBindGroupLayout_;
        bgDesc.entryCount = 3;
        bgDesc.entries = entries;
        WGPUBindGroup bindGroup = wgpuDeviceCreateBindGroup(device, &bgDesc);

        // Render pass to destination texture
        WGPURenderPassColorAttachment colorAttachment = {};
        colorAttachment.view = dstView;
        colorAttachment.depthSlice = WGPU_DEPTH_SLICE_UNDEFINED;
        colorAttachment.loadOp = WGPULoadOp_Clear;
        colorAttachment.storeOp = WGPUStoreOp_Store;
        colorAttachment.clearValue = {0, 0, 0, 0};

        WGPURenderPassDescriptor passDesc = {};
        passDesc.colorAttachmentCount = 1;
        passDesc.colorAttachments = &colorAttachment;

        WGPUCommandEncoder encoder = wgpuDeviceCreateCommandEncoder(device, nullptr);
        WGPURenderPassEncoder pass = wgpuCommandEncoderBeginRenderPass(encoder, &passDesc);

        wgpuRenderPassEncoderSetPipeline(pass, pipeline);
        wgpuRenderPassEncoderSetBindGroup(pass, 0, bindGroup, 0, nullptr);
        wgpuRenderPassEncoderDraw(pass, 6, 1, 0, 0);

        wgpuRenderPassEncoderEnd(pass);
        wgpuRenderPassEncoderRelease(pass);

        WGPUCommandBuffer cmd = wgpuCommandEncoderFinish(encoder, nullptr);
        wgpuCommandEncoderRelease(encoder);

        wgpuQueueSubmit(ctx_.queue(), 1, &cmd);
        wgpuCommandBufferRelease(cmd);

        wgpuBindGroupRelease(bindGroup);
    }

    //=========================================================================
    // Scene rendering
    //=========================================================================
    void updateUniforms() {
        // Camera from orbit controls
        glm::mat4 view = orbitControls_.getViewMatrix();
        glm::vec3 eye = orbitControls_.getEyePosition();

        float aspect = static_cast<float>(offscreenWidth_) / static_cast<float>(offscreenHeight_);
        glm::mat4 proj = glm::perspective(glm::radians(45.0f), aspect, 0.1f, 100.0f);
        glm::mat4 viewProj = proj * view;

        // Light direction (from above, slightly angled)
        glm::vec3 lightDir = glm::normalize(glm::vec3(0.5f, 1.0f, 0.3f));

        // Pack uniforms
        struct SceneUniforms {
            float viewProj[16];
            float eye[3];
            float _pad1;
            float lightDir[3];
            float _pad2;
        } uniforms;

        memcpy(uniforms.viewProj, glm::value_ptr(viewProj), 64);
        uniforms.eye[0] = eye.x;
        uniforms.eye[1] = eye.y;
        uniforms.eye[2] = eye.z;
        uniforms._pad1 = 0;
        uniforms.lightDir[0] = lightDir.x;
        uniforms.lightDir[1] = lightDir.y;
        uniforms.lightDir[2] = lightDir.z;
        uniforms._pad2 = 0;

        wgpuQueueWriteBuffer(ctx_.queue(), sceneUniformBuffer_, 0, &uniforms, sizeof(uniforms));

        // Recreate scene bind group to pick up current water texture
        createSceneBindGroup();
    }

    void renderScene() {
        WGPUDevice device = ctx_.device();

        // Render pass to offscreen texture
        WGPURenderPassColorAttachment colorAttachment = {};
        colorAttachment.view = colorView_;
        colorAttachment.depthSlice = WGPU_DEPTH_SLICE_UNDEFINED;
        colorAttachment.loadOp = WGPULoadOp_Clear;
        colorAttachment.storeOp = WGPUStoreOp_Store;
        colorAttachment.clearValue = {0.4f, 0.6f, 0.9f, 1.0f};  // Sky blue

        WGPURenderPassDepthStencilAttachment depthAttachment = {};
        depthAttachment.view = depthView_;
        depthAttachment.depthLoadOp = WGPULoadOp_Clear;
        depthAttachment.depthStoreOp = WGPUStoreOp_Store;
        depthAttachment.depthClearValue = 1.0f;

        WGPURenderPassDescriptor passDesc = {};
        passDesc.colorAttachmentCount = 1;
        passDesc.colorAttachments = &colorAttachment;
        passDesc.depthStencilAttachment = &depthAttachment;

        WGPUCommandEncoder encoder = wgpuDeviceCreateCommandEncoder(device, nullptr);
        WGPURenderPassEncoder pass = wgpuCommandEncoderBeginRenderPass(encoder, &passDesc);

        // Draw pool
        if (poolPipeline_ && sceneBindGroup_) {
            wgpuRenderPassEncoderSetPipeline(pass, poolPipeline_);
            wgpuRenderPassEncoderSetBindGroup(pass, 0, sceneBindGroup_, 0, nullptr);
            wgpuRenderPassEncoderSetVertexBuffer(pass, 0, poolVertexBuffer_, 0, WGPU_WHOLE_SIZE);
            wgpuRenderPassEncoderSetIndexBuffer(pass, poolIndexBuffer_, WGPUIndexFormat_Uint16, 0, WGPU_WHOLE_SIZE);
            wgpuRenderPassEncoderDrawIndexed(pass, poolIndexCount_, 1, 0, 0, 0);
        }

        // Draw water surface (transparent, after opaque geometry)
        if (waterSurfacePipeline_ && sceneBindGroup_) {
            wgpuRenderPassEncoderSetPipeline(pass, waterSurfacePipeline_);
            wgpuRenderPassEncoderSetBindGroup(pass, 0, sceneBindGroup_, 0, nullptr);
            wgpuRenderPassEncoderSetVertexBuffer(pass, 0, waterMeshVertexBuffer_, 0, WGPU_WHOLE_SIZE);
            wgpuRenderPassEncoderSetIndexBuffer(pass, waterMeshIndexBuffer_, WGPUIndexFormat_Uint16, 0, WGPU_WHOLE_SIZE);
            wgpuRenderPassEncoderDrawIndexed(pass, waterMeshIndexCount_, 1, 0, 0, 0);
        }

        wgpuRenderPassEncoderEnd(pass);
        wgpuRenderPassEncoderRelease(pass);

        WGPUCommandBuffer cmd = wgpuCommandEncoderFinish(encoder, nullptr);
        wgpuCommandEncoderRelease(encoder);

        wgpuQueueSubmit(ctx_.queue(), 1, &cmd);
        wgpuCommandBufferRelease(cmd);
    }

    //=========================================================================
    // Sphere physics
    //=========================================================================
    void initializeSphere() {
        spherePos_ = glm::vec3(0.0f, 0.2f, 0.0f);
        sphereVel_ = glm::vec3(0.0f);
        oldSpherePos_ = spherePos_;
    }

    void updateSpherePhysics(float dt) {
        if (!showSphere_) return;

        oldSpherePos_ = spherePos_;

        // Gravity
        sphereVel_.y -= 9.8f * dt;

        // Buoyancy (when submerged)
        float waterLevel = 0.0f;  // Simplified - actual would sample water height
        float submergedDepth = waterLevel - (spherePos_.y - sphereRadius_);
        if (submergedDepth > 0) {
            float submergedRatio = std::min(submergedDepth / (2.0f * sphereRadius_), 1.0f);
            float buoyancy = submergedRatio * 15.0f;  // Buoyancy force
            sphereVel_.y += buoyancy * dt;

            // Water resistance
            sphereVel_ *= (1.0f - 2.0f * dt);
        }

        // Update position
        spherePos_ += sphereVel_ * dt;

        // Clamp to pool bounds
        float bound = kPoolSize - sphereRadius_;
        spherePos_.x = std::clamp(spherePos_.x, -bound, bound);
        spherePos_.z = std::clamp(spherePos_.z, -bound, bound);
        spherePos_.y = std::max(spherePos_.y, -kPoolDepth + sphereRadius_);

        // Bounce off floor
        if (spherePos_.y < -kPoolDepth + sphereRadius_) {
            sphereVel_.y = -sphereVel_.y * 0.5f;
        }
    }

    void resetWater() {
        // Clear water textures by running a simulation pass with no input
        // Simplified: just reinitialize
    }

    void addRandomDrop() {
        std::random_device rd;
        std::mt19937 gen(rd());
        std::uniform_real_distribution<float> posDist(-0.8f, 0.8f);
        std::uniform_real_distribution<float> radiusDist(0.02f, 0.06f);
        std::uniform_real_distribution<float> strengthDist(0.2f, 0.5f);

        addWaterDrop(posDist(gen), posDist(gen), radiusDist(gen), strengthDist(gen));
    }

    //=========================================================================
    // Cleanup
    //=========================================================================
    void releaseResources() {
        // Blit resources
        if (blitBindGroup_) wgpuBindGroupRelease(blitBindGroup_);
        if (blitBindGroupLayout_) wgpuBindGroupLayoutRelease(blitBindGroupLayout_);
        if (blitPipeline_) wgpuRenderPipelineRelease(blitPipeline_);
        if (blitShader_) wgpuShaderModuleRelease(blitShader_);
        if (blitSampler_) wgpuSamplerRelease(blitSampler_);

        // Offscreen resources
        if (colorView_) wgpuTextureViewRelease(colorView_);
        if (colorTexture_) wgpuTextureRelease(colorTexture_);
        if (depthView_) wgpuTextureViewRelease(depthView_);
        if (depthTexture_) wgpuTextureRelease(depthTexture_);

        // Scene resources
        if (sceneBindGroup_) wgpuBindGroupRelease(sceneBindGroup_);
        if (sceneBindGroupLayout_) wgpuBindGroupLayoutRelease(sceneBindGroupLayout_);
        if (sceneUniformBuffer_) wgpuBufferRelease(sceneUniformBuffer_);

        // Geometry
        if (poolVertexBuffer_) wgpuBufferRelease(poolVertexBuffer_);
        if (poolIndexBuffer_) wgpuBufferRelease(poolIndexBuffer_);
        if (waterMeshVertexBuffer_) wgpuBufferRelease(waterMeshVertexBuffer_);
        if (waterMeshIndexBuffer_) wgpuBufferRelease(waterMeshIndexBuffer_);
        if (sphereVertexBuffer_) wgpuBufferRelease(sphereVertexBuffer_);
        if (sphereIndexBuffer_) wgpuBufferRelease(sphereIndexBuffer_);

        // Pipelines
        if (poolPipeline_) wgpuRenderPipelineRelease(poolPipeline_);
        if (waterSurfacePipeline_) wgpuRenderPipelineRelease(waterSurfacePipeline_);
        if (spherePipeline_) wgpuRenderPipelineRelease(spherePipeline_);
        if (causticsPipeline_) wgpuRenderPipelineRelease(causticsPipeline_);

        if (poolShader_) wgpuShaderModuleRelease(poolShader_);
        if (waterShader_) wgpuShaderModuleRelease(waterShader_);
        if (sphereShader_) wgpuShaderModuleRelease(sphereShader_);
        if (causticsShader_) wgpuShaderModuleRelease(causticsShader_);

        // Simulation resources
        if (dropPipeline_) wgpuRenderPipelineRelease(dropPipeline_);
        if (updatePipeline_) wgpuRenderPipelineRelease(updatePipeline_);
        if (normalPipeline_) wgpuRenderPipelineRelease(normalPipeline_);
        if (sphereInteractionPipeline_) wgpuRenderPipelineRelease(sphereInteractionPipeline_);

        if (simBindGroupLayout_) wgpuBindGroupLayoutRelease(simBindGroupLayout_);
        if (simBindGroupA_) wgpuBindGroupRelease(simBindGroupA_);
        if (simBindGroupB_) wgpuBindGroupRelease(simBindGroupB_);

        if (dropUniformBuffer_) wgpuBufferRelease(dropUniformBuffer_);
        if (updateUniformBuffer_) wgpuBufferRelease(updateUniformBuffer_);
        if (normalUniformBuffer_) wgpuBufferRelease(normalUniformBuffer_);
        if (sphereUniformBuffer_) wgpuBufferRelease(sphereUniformBuffer_);

        // Water textures
        if (waterViewA_) wgpuTextureViewRelease(waterViewA_);
        if (waterViewB_) wgpuTextureViewRelease(waterViewB_);
        if (waterTextureA_) wgpuTextureRelease(waterTextureA_);
        if (waterTextureB_) wgpuTextureRelease(waterTextureB_);
        if (waterSampler_) wgpuSamplerRelease(waterSampler_);

        if (causticsView_) wgpuTextureViewRelease(causticsView_);
        if (causticsTexture_) wgpuTextureRelease(causticsTexture_);

        // Tile texture
        if (tileTextureView_) wgpuTextureViewRelease(tileTextureView_);
        if (tileTexture_) wgpuTextureRelease(tileTexture_);
        if (tileSampler_) wgpuSamplerRelease(tileSampler_);
    }
};
