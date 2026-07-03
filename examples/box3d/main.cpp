// box3d + WebGPU Example
//
// Demonstrates the optional box3d integration: a rigid-body physics world
// (Erin Catto's box3d, https://github.com/erincatto/box3d) is simulated on the
// CPU while WebGPU renders every body as an instanced, lit box into an
// offscreen MSAA texture. The result is composited into a Skia canvas so we can
// overlay 2D text/HUD on top of the 3D scene.
//
// Pipeline:
//   1. box3d steps the simulation (ground + a stack of falling boxes)
//   2. Each body's transform is converted to a glm model matrix
//   3. WebGPU draws all boxes in a single instanced draw call with Blinn-Lambert
//      shading into an Offscreen3DTexture (4x MSAA + depth)
//   4. Skia wraps the 3D texture as an SkImage and composites the HUD on top
//
// Requires the SKIA_USE_GRAPHITE backend (for Offscreen3DTexture + Skia) and
// MGFX_ENABLE_BOX3D=ON (for the box3d dependency).

#include "mgfx.h"
#include "mgfx_box3d.h"
#include "mgfx_graphite.h"
#include "mgfx_offscreen3d.h"
#include "mgfx_paragraph.h"
#include "example_app.h"

#ifdef MGFX_HAS_IMGUI
#include <imgui.h>
#endif

#ifdef MGFX_HAS_SFX
#include "mgfx_audio_decode.h"
#include "mgfx_sfx.h"
#endif

#include "include/core/SkCanvas.h"
#include "include/core/SkColor.h"
#include "include/core/SkImage.h"
#include "include/core/SkPaint.h"
#include "include/core/SkPoint.h"
#include "include/core/SkSamplingOptions.h"
#include "include/effects/SkGradient.h"

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <functional>
#include <vector>

// Helper for WGPUStringView (Dawn API)
static inline WGPUStringView toStringView(const char* s) {
    return {s, s ? strlen(s) : 0};
}

#ifdef MGFX_HAS_SFX
// ---------------------------------------------------------------------------
// Procedurally synthesise a short percussive "clack" so the demo needs no
// external audio asset. Combines a fast-decaying pitched body (the "thock")
// with a low-passed noise transient (the "click"). `baseFreq` sets the pitch
// and `seed` varies the noise so multiple variants sound distinct.
// ---------------------------------------------------------------------------
static mgfx::AudioData makeImpactSound(float baseFreq, uint32_t seed) {
    constexpr float kPi = 3.14159265358979323846f;
    mgfx::AudioData data;
    data.channels = 1;
    data.sampleRate = 44100;
    const float durSec = 0.16f;
    const int n = static_cast<int>(durSec * static_cast<float>(data.sampleRate));
    data.samples.resize(static_cast<size_t>(n));

    uint32_t rng = seed | 1u;
    auto noise = [&rng]() {
        rng = rng * 1664525u + 1013904223u;
        return static_cast<float>(static_cast<int32_t>(rng)) / 2147483648.0f;
    };

    float lpNoise = 0.0f;
    for (int i = 0; i < n; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(data.sampleRate);
        const float env = std::exp(-t * 32.0f);
        // Pitch drops quickly for a percussive "thock" character.
        const float pitch = baseFreq * (1.0f + 0.6f * std::exp(-t * 55.0f));
        const float body = std::sin(2.0f * kPi * pitch * t) * 0.6f;
        // One-pole low-passed noise, decaying faster than the body (the click).
        lpNoise = lpNoise * 0.6f + noise() * 0.4f;
        const float click = lpNoise * std::exp(-t * 90.0f) * 0.5f;
        data.samples[static_cast<size_t>(i)] = (body + click) * env;
    }
    data.duration = durSec;
    return data;
}
#endif  // MGFX_HAS_SFX

// ---------------------------------------------------------------------------
// Orbit camera (spherical coordinates, drag to rotate, scroll to zoom)
// ---------------------------------------------------------------------------
struct OrbitCamera {
    float azimuth = 0.6f;
    float elevation = 0.35f;
    float distance = 22.0f;
    glm::vec3 target{0.0f, 3.0f, 0.0f};

    bool isDragging = false;
    float lastMouseX = 0.0f;
    float lastMouseY = 0.0f;

    static constexpr float rotationSensitivity = 0.01f;
    static constexpr float zoomSensitivity = 1.0f;
    static constexpr float minDistance = 5.0f;
    static constexpr float maxDistance = 80.0f;
    static constexpr float minElevation = -1.4f;
    static constexpr float maxElevation = 1.4f;

    glm::vec3 getEyePosition() const {
        return target + glm::vec3(distance * cosf(elevation) * sinf(azimuth),
                                  distance * sinf(elevation),
                                  distance * cosf(elevation) * cosf(azimuth));
    }

    glm::mat4 getViewMatrix() const {
        return glm::lookAt(getEyePosition(), target, glm::vec3(0.0f, 1.0f, 0.0f));
    }

    void onMouseDown(float x, float y, uint8_t button) {
        if (button == 1) {
            isDragging = true;
            lastMouseX = x;
            lastMouseY = y;
        }
    }
    void onMouseUp(uint8_t button) {
        if (button == 1) isDragging = false;
    }
    void onMouseMotion(float x, float y) {
        if (isDragging) {
            azimuth -= (x - lastMouseX) * rotationSensitivity;
            elevation += (y - lastMouseY) * rotationSensitivity;
            elevation = std::clamp(elevation, minElevation, maxElevation);
            lastMouseX = x;
            lastMouseY = y;
        }
    }
    void onScroll(float deltaY) {
        distance = std::clamp(distance - deltaY * zoomSensitivity, minDistance, maxDistance);
    }
};

// ---------------------------------------------------------------------------
// box3d physics world: a static ground box plus a tower of dynamic boxes.
// ---------------------------------------------------------------------------
class PhysicsScene {
public:
    struct Body {
        b3BodyId id;
        glm::vec3 halfExtents;
        glm::vec4 color;
        bool isStatic;
    };

    PhysicsScene() { reset(); }
    ~PhysicsScene() { destroy(); }

    PhysicsScene(const PhysicsScene&) = delete;
    PhysicsScene& operator=(const PhysicsScene&) = delete;

    void reset() {
        destroy();

        b3WorldDef worldDef = b3DefaultWorldDef();
        worldDef.gravity = {0.0f, -10.0f, 0.0f};
        world_ = b3CreateWorld(&worldDef);

        // Static ground slab (top surface sits at y = 0).
        addBox(/*position*/ {0.0f, -1.0f, 0.0f}, /*halfExtents*/ {18.0f, 1.0f, 18.0f},
               /*color*/ {0.30f, 0.32f, 0.38f, 1.0f}, /*isStatic*/ true);

        // A tower of dynamic boxes, alternating a slight offset so it topples
        // over as the simulation runs.
        const float half = 0.5f;
        const int levels = 14;
        for (int i = 0; i < levels; ++i) {
            const float y = half + (2.0f * half) * static_cast<float>(i) + 0.02f;
            const float wobble = (i % 2 == 0) ? 0.06f : -0.06f;
            const float t = static_cast<float>(i) / static_cast<float>(levels);
            glm::vec4 color = palette(t);
            addBox({wobble * static_cast<float>(i), y, 0.0f},
                   {half, half, half}, color, false);
        }
    }

    // Speed (m/s) at which two shapes were approaching when they collided.
    // Populated each step() from box3d hit events; used to trigger impact sounds.
    struct Impact {
        float speed;
    };

    void step(float dt) {
        impacts_.clear();
        if (!b3World_IsValid(world_)) return;
        // Fixed timestep with 4 solver sub-steps as recommended by box3d.
        b3World_Step(world_, dt, 4);

        // Collect hit events (collisions above the world's hit-event speed
        // threshold, 1 m/s by default) so the app can sonify them.
        const b3ContactEvents events = b3World_GetContactEvents(world_);
        impacts_.reserve(static_cast<size_t>(events.hitCount));
        for (int i = 0; i < events.hitCount; ++i) {
            impacts_.push_back({events.hitEvents[i].approachSpeed});
        }
    }

    const std::vector<Impact>& impacts() const { return impacts_; }

    // Drop a new box in from above the tower.
    void dropBox() {
        if (!b3World_IsValid(world_)) return;
        const float half = 0.5f;
        addBox({0.0f, 20.0f, 0.0f}, {half, half, half}, palette(0.5f), false);
    }

    const std::vector<Body>& bodies() const { return bodies_; }
    size_t dynamicCount() const {
        size_t n = 0;
        for (const auto& b : bodies_)
            if (!b.isStatic) ++n;
        return n;
    }

private:
    b3WorldId world_ = b3_nullWorldId;
    std::vector<Body> bodies_;
    std::vector<Impact> impacts_;

    static glm::vec4 palette(float t) {
        // Simple warm-to-cool gradient.
        glm::vec3 a{0.95f, 0.55f, 0.25f};
        glm::vec3 b{0.25f, 0.55f, 0.95f};
        glm::vec3 c = glm::mix(a, b, t);
        return glm::vec4(c, 1.0f);
    }

    void addBox(const glm::vec3& position, const glm::vec3& halfExtents,
                const glm::vec4& color, bool isStatic) {
        b3BodyDef bodyDef = b3DefaultBodyDef();
        bodyDef.type = isStatic ? b3_staticBody : b3_dynamicBody;
        bodyDef.position.x = position.x;
        bodyDef.position.y = position.y;
        bodyDef.position.z = position.z;

        b3BodyId body = b3CreateBody(world_, &bodyDef);

        b3BoxHull hull =
            b3MakeBoxHull(halfExtents.x, halfExtents.y, halfExtents.z);
        b3ShapeDef shapeDef = b3DefaultShapeDef();
        shapeDef.density = 1.0f;
        // Emit hit events for dynamic boxes so we can play impact sounds. box3d
        // reports a hit when either shape in a contact enables them, so this
        // also covers box-vs-static-ground collisions.
        shapeDef.enableHitEvents = !isStatic;
        b3CreateHullShape(body, &shapeDef, &hull.base);

        bodies_.push_back({body, halfExtents, color, isStatic});
    }

    void destroy() {
        if (b3World_IsValid(world_)) {
            b3DestroyWorld(world_);
            world_ = b3_nullWorldId;
        }
        bodies_.clear();
    }
};

// ---------------------------------------------------------------------------
// WebGPU instanced box renderer with simple Lambert shading.
// ---------------------------------------------------------------------------
class BoxRenderer {
public:
    struct Instance {
        glm::mat4 model;
        glm::vec4 color;
    };

    BoxRenderer(mgfx::Context& ctx, int sampleCount, size_t maxInstances)
        : ctx_(ctx), sampleCount_(sampleCount), maxInstances_(maxInstances) {
        createResources();
    }

    ~BoxRenderer() {
        if (bindGroup_) wgpuBindGroupRelease(bindGroup_);
        if (bindGroupLayout_) wgpuBindGroupLayoutRelease(bindGroupLayout_);
        if (uniformBuffer_) wgpuBufferRelease(uniformBuffer_);
        if (instanceBuffer_) wgpuBufferRelease(instanceBuffer_);
        if (vertexBuffer_) wgpuBufferRelease(vertexBuffer_);
        if (pipeline_) wgpuRenderPipelineRelease(pipeline_);
        if (shaderModule_) wgpuShaderModuleRelease(shaderModule_);
    }

    void render(WGPURenderPassEncoder encoder, int width, int height,
                const glm::mat4& view, const std::vector<Instance>& instances) {
        if (instances.empty()) return;

        const uint32_t count =
            static_cast<uint32_t>(std::min(instances.size(), maxInstances_));

        // Update per-frame uniforms (view-projection + light direction).
        float aspect = static_cast<float>(width) / static_cast<float>(height);
        glm::mat4 proj = glm::perspective(glm::radians(45.0f), aspect, 0.1f, 200.0f);
        Uniforms u{};
        u.viewProj = proj * view;
        u.lightDir = glm::vec4(glm::normalize(glm::vec3(0.4f, 0.9f, 0.3f)), 0.0f);
        wgpuQueueWriteBuffer(ctx_.queue(), uniformBuffer_, 0, &u, sizeof(u));

        // Upload instance data.
        wgpuQueueWriteBuffer(ctx_.queue(), instanceBuffer_, 0, instances.data(),
                             count * sizeof(Instance));

        wgpuRenderPassEncoderSetPipeline(encoder, pipeline_);
        wgpuRenderPassEncoderSetBindGroup(encoder, 0, bindGroup_, 0, nullptr);
        wgpuRenderPassEncoderSetVertexBuffer(encoder, 0, vertexBuffer_, 0,
                                             sizeof(Vertex) * 36);
        wgpuRenderPassEncoderSetVertexBuffer(encoder, 1, instanceBuffer_, 0,
                                             count * sizeof(Instance));
        wgpuRenderPassEncoderDraw(encoder, 36, count, 0, 0);
    }

private:
    struct Vertex {
        float position[3];
        float normal[3];
    };
    struct Uniforms {
        glm::mat4 viewProj;
        glm::vec4 lightDir;
    };

    mgfx::Context& ctx_;
    int sampleCount_ = 1;
    size_t maxInstances_ = 0;

    WGPUShaderModule shaderModule_ = nullptr;
    WGPURenderPipeline pipeline_ = nullptr;
    WGPUBuffer vertexBuffer_ = nullptr;
    WGPUBuffer instanceBuffer_ = nullptr;
    WGPUBuffer uniformBuffer_ = nullptr;
    WGPUBindGroupLayout bindGroupLayout_ = nullptr;
    WGPUBindGroup bindGroup_ = nullptr;

    void createResources() {
        WGPUDevice device = ctx_.device();

        const char* shaderSource = R"(
struct Uniforms {
    viewProj: mat4x4f,
    lightDir: vec4f,
}
@group(0) @binding(0) var<uniform> u: Uniforms;

struct VertexInput {
    @location(0) position: vec3f,
    @location(1) normal: vec3f,
    // Per-instance model matrix (4 columns) + color.
    @location(2) m0: vec4f,
    @location(3) m1: vec4f,
    @location(4) m2: vec4f,
    @location(5) m3: vec4f,
    @location(6) color: vec4f,
}

struct VertexOutput {
    @builtin(position) position: vec4f,
    @location(0) normal: vec3f,
    @location(1) color: vec4f,
}

@vertex
fn vs_main(in: VertexInput) -> VertexOutput {
    let model = mat4x4f(in.m0, in.m1, in.m2, in.m3);
    var out: VertexOutput;
    let world = model * vec4f(in.position, 1.0);
    out.position = u.viewProj * world;
    // Box faces are axis-aligned before rotation, so normalizing the scaled
    // upper-left 3x3 recovers the pure rotation for correct lighting.
    let m3x3 = mat3x3f(in.m0.xyz, in.m1.xyz, in.m2.xyz);
    out.normal = normalize(m3x3 * in.normal);
    out.color = in.color;
    return out;
}

@fragment
fn fs_main(@location(0) normal: vec3f, @location(1) color: vec4f) -> @location(0) vec4f {
    let L = normalize(u.lightDir.xyz);
    let n = normalize(normal);
    let diffuse = max(dot(n, L), 0.0);
    let ambient = 0.28;
    let shade = ambient + diffuse * 0.72;
    return vec4f(color.rgb * shade, color.a);
}
)";

        WGPUShaderSourceWGSL wgslSource = {};
        wgslSource.chain.sType = WGPUSType_ShaderSourceWGSL;
        wgslSource.code = toStringView(shaderSource);

        WGPUShaderModuleDescriptor shaderDesc = {};
        shaderDesc.nextInChain = &wgslSource.chain;
        shaderDesc.label = toStringView("Box3D Instanced Shader");
        shaderModule_ = wgpuDeviceCreateShaderModule(device, &shaderDesc);

        // Bind group layout: single uniform buffer.
        WGPUBindGroupLayoutEntry bglEntry = {};
        bglEntry.binding = 0;
        bglEntry.visibility = WGPUShaderStage_Vertex | WGPUShaderStage_Fragment;
        bglEntry.buffer.type = WGPUBufferBindingType_Uniform;
        bglEntry.buffer.minBindingSize = sizeof(Uniforms);

        WGPUBindGroupLayoutDescriptor bglDesc = {};
        bglDesc.entryCount = 1;
        bglDesc.entries = &bglEntry;
        bindGroupLayout_ = wgpuDeviceCreateBindGroupLayout(device, &bglDesc);

        WGPUPipelineLayoutDescriptor plDesc = {};
        plDesc.bindGroupLayoutCount = 1;
        plDesc.bindGroupLayouts = &bindGroupLayout_;
        WGPUPipelineLayout pipelineLayout = wgpuDeviceCreatePipelineLayout(device, &plDesc);

        // Vertex buffer 0: cube geometry (position + normal).
        WGPUVertexAttribute vAttrs[2] = {};
        vAttrs[0].format = WGPUVertexFormat_Float32x3;
        vAttrs[0].offset = offsetof(Vertex, position);
        vAttrs[0].shaderLocation = 0;
        vAttrs[1].format = WGPUVertexFormat_Float32x3;
        vAttrs[1].offset = offsetof(Vertex, normal);
        vAttrs[1].shaderLocation = 1;

        WGPUVertexBufferLayout vLayout = {};
        vLayout.arrayStride = sizeof(Vertex);
        vLayout.stepMode = WGPUVertexStepMode_Vertex;
        vLayout.attributeCount = 2;
        vLayout.attributes = vAttrs;

        // Vertex buffer 1: per-instance model matrix (4 vec4) + color.
        WGPUVertexAttribute iAttrs[5] = {};
        for (int i = 0; i < 4; ++i) {
            iAttrs[i].format = WGPUVertexFormat_Float32x4;
            iAttrs[i].offset = sizeof(float) * 4 * i;
            iAttrs[i].shaderLocation = 2 + i;
        }
        iAttrs[4].format = WGPUVertexFormat_Float32x4;
        // color follows the 4x4 model matrix; avoid offsetof() on a struct that
        // contains glm types (not standard-layout -> -Winvalid-offsetof).
        iAttrs[4].offset = sizeof(glm::mat4);
        iAttrs[4].shaderLocation = 6;

        WGPUVertexBufferLayout iLayout = {};
        iLayout.arrayStride = sizeof(Instance);
        iLayout.stepMode = WGPUVertexStepMode_Instance;
        iLayout.attributeCount = 5;
        iLayout.attributes = iAttrs;

        WGPUVertexBufferLayout buffers[2] = {vLayout, iLayout};

        WGPUColorTargetState colorTarget = {};
        colorTarget.format = WGPUTextureFormat_BGRA8Unorm;
        colorTarget.writeMask = WGPUColorWriteMask_All;

        WGPUFragmentState fragmentState = {};
        fragmentState.module = shaderModule_;
        fragmentState.entryPoint = toStringView("fs_main");
        fragmentState.targetCount = 1;
        fragmentState.targets = &colorTarget;

        WGPUDepthStencilState depthState = {};
        depthState.format = WGPUTextureFormat_Depth24Plus;
        depthState.depthWriteEnabled = WGPUOptionalBool_True;
        depthState.depthCompare = WGPUCompareFunction_Less;

        WGPURenderPipelineDescriptor pipelineDesc = {};
        pipelineDesc.label = toStringView("Box3D Instanced Pipeline");
        pipelineDesc.layout = pipelineLayout;
        pipelineDesc.vertex.module = shaderModule_;
        pipelineDesc.vertex.entryPoint = toStringView("vs_main");
        pipelineDesc.vertex.bufferCount = 2;
        pipelineDesc.vertex.buffers = buffers;
        pipelineDesc.primitive.topology = WGPUPrimitiveTopology_TriangleList;
        pipelineDesc.primitive.frontFace = WGPUFrontFace_CCW;
        pipelineDesc.primitive.cullMode = WGPUCullMode_Back;
        pipelineDesc.depthStencil = &depthState;
        pipelineDesc.multisample.count = static_cast<uint32_t>(sampleCount_);
        pipelineDesc.multisample.mask = ~0u;
        pipelineDesc.fragment = &fragmentState;

        pipeline_ = wgpuDeviceCreateRenderPipeline(device, &pipelineDesc);
        wgpuPipelineLayoutRelease(pipelineLayout);

        createCubeGeometry();

        // Instance buffer (updated every frame).
        WGPUBufferDescriptor ibDesc = {};
        ibDesc.size = maxInstances_ * sizeof(Instance);
        ibDesc.usage = WGPUBufferUsage_Vertex | WGPUBufferUsage_CopyDst;
        instanceBuffer_ = wgpuDeviceCreateBuffer(device, &ibDesc);

        // Uniform buffer.
        WGPUBufferDescriptor ubDesc = {};
        ubDesc.size = sizeof(Uniforms);
        ubDesc.usage = WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst;
        uniformBuffer_ = wgpuDeviceCreateBuffer(device, &ubDesc);

        WGPUBindGroupEntry bgEntry = {};
        bgEntry.binding = 0;
        bgEntry.buffer = uniformBuffer_;
        bgEntry.size = sizeof(Uniforms);

        WGPUBindGroupDescriptor bgDesc = {};
        bgDesc.layout = bindGroupLayout_;
        bgDesc.entryCount = 1;
        bgDesc.entries = &bgEntry;
        bindGroup_ = wgpuDeviceCreateBindGroup(device, &bgDesc);
    }

    void createCubeGeometry() {
        // Unit cube in [-1, 1], CCW winding for outward-facing triangles, with
        // a per-face normal. Scaled to half-extents by the instance matrix.
        const float n = 1.0f;
        static const Vertex vertices[] = {
            // Front (+z)
            {{-1, -1, 1}, {0, 0, n}}, {{1, -1, 1}, {0, 0, n}}, {{1, 1, 1}, {0, 0, n}},
            {{-1, -1, 1}, {0, 0, n}}, {{1, 1, 1}, {0, 0, n}}, {{-1, 1, 1}, {0, 0, n}},
            // Back (-z)
            {{1, -1, -1}, {0, 0, -n}}, {{-1, -1, -1}, {0, 0, -n}}, {{-1, 1, -1}, {0, 0, -n}},
            {{1, -1, -1}, {0, 0, -n}}, {{-1, 1, -1}, {0, 0, -n}}, {{1, 1, -1}, {0, 0, -n}},
            // Top (+y)
            {{-1, 1, 1}, {0, n, 0}}, {{1, 1, 1}, {0, n, 0}}, {{1, 1, -1}, {0, n, 0}},
            {{-1, 1, 1}, {0, n, 0}}, {{1, 1, -1}, {0, n, 0}}, {{-1, 1, -1}, {0, n, 0}},
            // Bottom (-y)
            {{-1, -1, -1}, {0, -n, 0}}, {{1, -1, -1}, {0, -n, 0}}, {{1, -1, 1}, {0, -n, 0}},
            {{-1, -1, -1}, {0, -n, 0}}, {{1, -1, 1}, {0, -n, 0}}, {{-1, -1, 1}, {0, -n, 0}},
            // Right (+x)
            {{1, -1, 1}, {n, 0, 0}}, {{1, -1, -1}, {n, 0, 0}}, {{1, 1, -1}, {n, 0, 0}},
            {{1, -1, 1}, {n, 0, 0}}, {{1, 1, -1}, {n, 0, 0}}, {{1, 1, 1}, {n, 0, 0}},
            // Left (-x)
            {{-1, -1, -1}, {-n, 0, 0}}, {{-1, -1, 1}, {-n, 0, 0}}, {{-1, 1, 1}, {-n, 0, 0}},
            {{-1, -1, -1}, {-n, 0, 0}}, {{-1, 1, 1}, {-n, 0, 0}}, {{-1, 1, -1}, {-n, 0, 0}},
        };

        WGPUBufferDescriptor vbDesc = {};
        vbDesc.size = sizeof(vertices);
        vbDesc.usage = WGPUBufferUsage_Vertex | WGPUBufferUsage_CopyDst;
        vertexBuffer_ = wgpuDeviceCreateBuffer(ctx_.device(), &vbDesc);
        wgpuQueueWriteBuffer(ctx_.queue(), vertexBuffer_, 0, vertices, sizeof(vertices));
    }
};

// ---------------------------------------------------------------------------
// Demo application: steps physics, renders to an offscreen 3D texture, and
// composites into a Skia canvas with a small HUD.
// ---------------------------------------------------------------------------
class Box3DDemo {
public:
    static constexpr size_t kMaxInstances = 512;

    explicit Box3DDemo(mgfx::Context& ctx)
        : window_(ctx.windows()[0])
        , renderer_(ctx, /*sampleCount*/ 4, kMaxInstances) {

        offscreen_ = mgfx::Offscreen3DTexture::Create(
            ctx.device(), ctx.queue(), 256, 256, WGPUTextureFormat_BGRA8Unorm,
            /*withDepth*/ true, /*sampleCount*/ 4);

        window_->setSkiaRenderCallback([this](SkCanvas* canvas) { onSkiaRender(canvas); });
        window_->setEventCallback([this](const mgfx::Event& event) { onEvent(event); });

        initAudio();
    }

    PhysicsScene& scene() { return scene_; }
    bool paused() const { return paused_; }
    void setPaused(bool p) { paused_ = p; }

private:
    mgfx::Window* window_;
    PhysicsScene scene_;
    BoxRenderer renderer_;
    std::unique_ptr<mgfx::Offscreen3DTexture> offscreen_;
    OrbitCamera camera_;
    bool paused_ = false;
    std::vector<BoxRenderer::Instance> instances_;

#ifdef MGFX_HAS_SFX
    mgfx::SfxEngine sfx_;
    std::vector<std::unique_ptr<mgfx::SoundEffect>> impactSounds_;
    size_t nextSound_ = 0;

    void initAudio() {
        if (!sfx_.isValid()) return;
        sfx_.setMasterVolume(0.6f);
        // A handful of pitch variants keeps repeated collisions from sounding
        // machine-gun identical.
        const float freqs[] = {180.0f, 150.0f, 220.0f, 130.0f};
        uint32_t seed = 0x9e3779b9u;
        for (float f : freqs) {
            auto sound = sfx_.loadFromAudioData(makeImpactSound(f, seed));
            seed += 0x6d2b79f5u;
            if (sound && sound->isValid()) impactSounds_.push_back(std::move(sound));
        }
    }

    void playImpactSounds() {
        if (impactSounds_.empty()) return;

        // A toppling stack can report many hits in one step; play only the few
        // loudest so we don't machine-gun the mixer.
        constexpr float kMinSpeed = 1.5f;   // ignore gentle settling contacts
        constexpr float kFullSpeed = 7.0f;  // speed mapped to full volume
        constexpr int kMaxPerFrame = 3;

        std::vector<float> speeds;
        for (const auto& impact : scene_.impacts()) {
            if (impact.speed >= kMinSpeed) speeds.push_back(impact.speed);
        }
        std::sort(speeds.begin(), speeds.end(), std::greater<float>());

        const int count = std::min(static_cast<int>(speeds.size()), kMaxPerFrame);
        for (int i = 0; i < count; ++i) {
            const float norm = (speeds[static_cast<size_t>(i)] - kMinSpeed) /
                               (kFullSpeed - kMinSpeed);
            const float volume = std::clamp(0.2f + norm, 0.2f, 1.0f);
            sfx_.play(impactSounds_[nextSound_].get(), volume);
            nextSound_ = (nextSound_ + 1) % impactSounds_.size();
        }
    }
#else
    void initAudio() {}
    void playImpactSounds() {}
#endif  // MGFX_HAS_SFX

    void onEvent(const mgfx::Event& event) {
        switch (event.type) {
            case mgfx::Event::Type::MouseButtonDown:
                camera_.onMouseDown(event.button.x, event.button.y, event.button.button);
                break;
            case mgfx::Event::Type::MouseButtonUp:
                camera_.onMouseUp(event.button.button);
                break;
            case mgfx::Event::Type::MouseMotion:
                camera_.onMouseMotion(event.motion.x, event.motion.y);
                break;
            case mgfx::Event::Type::MouseWheel:
                camera_.onScroll(event.wheel.y);
                break;
            case mgfx::Event::Type::KeyDown:
                onKeyDown(event.key.scancode);
                break;
            default:
                break;
        }
    }

    void onKeyDown(uint32_t scancode) {
        // SDL scancodes: Space=44, R=21, D=7
        switch (scancode) {
            case 44: paused_ = !paused_; break;       // Space: pause/resume
            case 21: scene_.reset(); break;           // R: reset scene
            case 7: scene_.dropBox(); break;          // D: drop a new box
            default: break;
        }
    }

    void onSkiaRender(SkCanvas* canvas) {
        if (!paused_) {
            scene_.step(1.0f / 60.0f);
            playImpactSounds();
        }

        int canvasWidth = canvas->imageInfo().width();
        int canvasHeight = canvas->imageInfo().height();

        // Gradient background.
        SkPaint bgPaint;
        SkPoint pts[] = {{0, 0}, {0, static_cast<float>(canvasHeight)}};
        const SkColor4f colors[2] = {SkColor4f::FromColor(0xFF1B2233),
                                     SkColor4f::FromColor(0xFF05070C)};
        bgPaint.setShader(
            SkShaders::LinearGradient(pts, SkGradient({colors, SkTileMode::kClamp}, {})));
        canvas->drawPaint(bgPaint);

        // Resize offscreen texture to match the canvas.
        if (offscreen_->width() != canvasWidth || offscreen_->height() != canvasHeight) {
            offscreen_->resize(canvasWidth, canvasHeight);
        }

        // Build instance list from the current body transforms.
        instances_.clear();
        for (const auto& body : scene_.bodies()) {
            instances_.push_back({mgfx::box3d::bodyModelMatrix(body.id, body.halfExtents),
                                  body.color});
        }

        // Render all boxes to the offscreen MSAA texture.
        glm::mat4 view = camera_.getViewMatrix();
        offscreen_->render(
            [this, view](WGPURenderPassEncoder encoder, int w, int h) {
                renderer_.render(encoder, w, h, view, instances_);
            },
            0.0f, 0.0f, 0.0f, 0.0f);

        // Composite the 3D texture into the Skia canvas.
        auto* recorder = window_->graphiteRecorder();
        if (!recorder) return;
        sk_sp<SkImage> sceneImage = offscreen_->makeImage(recorder);
        if (sceneImage) {
            canvas->drawImage(sceneImage, 0.0f, 0.0f,
                              SkSamplingOptions(SkFilterMode::kLinear));
        }

        // HUD overlay. The Skia canvas is sized in pixels, so scale text for HiDPI displays.
        const float scale = window_->effectiveScale();
        {
            mgfx::TextStyleSpan style;
            style.fontSize = 18 * scale;
            style.color = 0xFFFFFFFF;
            mgfx::ParagraphBuilder builder;
            builder.pushStyle(style);
            builder.addText("box3d + WebGPU");
            auto para = builder.build();
            para->layout(10000.0f);
            para->paint(canvas, 20 * scale, 12 * scale);
        }
        {
            mgfx::TextStyleSpan style;
            style.fontSize = 14 * scale;
            style.color = 0xFFB4B4C8;
            mgfx::ParagraphBuilder builder;
            builder.pushStyle(style);
            builder.addText(paused_ ? "Space: resume | R: reset | D: drop | Drag/Scroll: camera"
                                    : "Space: pause | R: reset | D: drop | Drag/Scroll: camera");
            auto para = builder.build();
            para->layout(10000.0f);
            para->paint(canvas, 20.0f * scale, static_cast<float>(canvasHeight) - 34.0f * scale);
        }
    }
};

int main(int argc, char* argv[]) {
    mgfx::ArgParser args("box3d_demo", "box3d rigid-body physics rendered with WebGPU");
    if (!args.parse(argc, argv)) return args.help() ? 0 : 1;

    mgfx::Config config;
    config.title = "box3d + WebGPU Demo";
    config.width = 900;
    config.height = 700;
    config.resizable = true;
#ifdef MGFX_HAS_IMGUI
    config.enableImGui = true;
#endif
    args.applyToConfig(config);

    auto ctx = mgfx::Context::Create(config);
    if (!ctx) return 1;

    Box3DDemo demo(*ctx);

#ifdef MGFX_HAS_IMGUI
    ctx->windows()[0]->setImGuiCallback([&demo]() {
        ImGui::Begin("box3d Demo");
        ImGui::Text("FPS: %.1f", ImGui::GetIO().Framerate);
        ImGui::Text("Dynamic bodies: %zu", demo.scene().dynamicCount());
        ImGui::Separator();
        bool paused = demo.paused();
        if (ImGui::Checkbox("Paused", &paused)) demo.setPaused(paused);
        if (ImGui::Button("Reset")) demo.scene().reset();
        ImGui::SameLine();
        if (ImGui::Button("Drop box")) demo.scene().dropBox();
        ImGui::Separator();
        ImGui::TextWrapped(
            "box3d simulates rigid bodies on the CPU; each body's transform is "
            "uploaded as a per-instance model matrix and drawn in a single "
            "instanced WebGPU draw call into an offscreen MSAA texture, then "
            "composited by Skia.");
        ImGui::End();
    });
#endif

    ctx->run(args.toRunOptions());
    return 0;
}
