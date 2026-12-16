// Three kinetic sculptures built from Box3D rigid bodies.
// WebGPU draws instanced solids and their projected shadows. Skia draws the controls.
#include "mgfx_fonts.h"
#include "mgfx_graphite.h"

#include "example_app.h"
#include "include/core/SkFont.h"
#include "include/core/SkFontMgr.h"
#include "mgfx.h"
#include "mgfx_box3d.h"
#include "mgfx_offscreen3d.h"

#include <chrono>
#include <string>

#ifdef MGFX_HAS_SFX
#include "modal_synth.h"

#include <SDL3/SDL_audio.h>
#include <SDL3/SDL_error.h>
#include <SDL3/SDL_log.h>
#endif

#include "include/core/SkCanvas.h"
#include "include/core/SkColor.h"
#include "include/core/SkImage.h"
#include "include/core/SkPaint.h"
#include "include/core/SkPoint.h"
#include "include/core/SkSamplingOptions.h"
#include "include/effects/SkGradient.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <vector>

// Helper for WGPUStringView (Dawn API)
static inline WGPUStringView toStringView(const char* s) {
    return {s, s ? strlen(s) : 0};
}

#ifdef MGFX_HAS_SFX
class ModalOutput {
public:
    ModalOutput() {
        SDL_AudioSpec spec{SDL_AUDIO_F32, 2, sculpture::Strike::rate};
        stream_ = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, pull, this);
        if (!stream_ || !SDL_ResumeAudioStreamDevice(stream_)) {
            SDL_Log("Box3D audio unavailable: %s", SDL_GetError());
            if (stream_)
                SDL_DestroyAudioStream(stream_);
            stream_ = nullptr;
        }
    }

    ~ModalOutput() {
        if (stream_)
            SDL_DestroyAudioStream(stream_);
    }

    ModalOutput(const ModalOutput&) = delete;
    ModalOutput& operator=(const ModalOutput&) = delete;

    bool available() const { return stream_ != nullptr; }

    void reset() {
        if (stream_ && SDL_LockAudioStream(stream_)) {
            synth_ = {};
            SDL_UnlockAudioStream(stream_);
        }
    }

    void trigger(const sculpture::Strike& strike) {
        // SDL holds this same lock during pull. Only copy prepared coefficients
        // under it, never query the world or compute mode shapes here.
        if (stream_ && SDL_LockAudioStream(stream_)) {
            synth_.trigger(strike);
            SDL_UnlockAudioStream(stream_);
        }
    }

private:
    sculpture::ModalSynth synth_;
    SDL_AudioStream* stream_ = nullptr;

    static void SDLCALL pull(void* data, SDL_AudioStream* stream, int bytes, int) {
        auto& self = *static_cast<ModalOutput*>(data);
        constexpr int stride = 2 * sizeof(float);
        float stereo[512];
        for (int frames = (bytes + stride - 1) / stride; frames > 0;) {
            int n = std::min(frames, 256);
            self.synth_.render(stereo, n);
            if (!SDL_PutAudioStreamData(stream, stereo, n * stride))
                return;
            frames -= n;
        }
    }
};
#endif

// ---------------------------------------------------------------------------
// Orbit camera (spherical coordinates, drag to rotate, scroll to zoom)
// ---------------------------------------------------------------------------
struct OrbitCamera {
    float azimuth = 0.6f;
    float elevation = 0.48f;
    float distance = 24.0f;
    glm::vec3 target{0.0f, 3.0f, 0.0f};

    bool isDragging = false;
    float lastMouseX = 0.0f;
    float lastMouseY = 0.0f;

    static constexpr float rotationSensitivity = 0.01f;
    static constexpr float zoomSensitivity = 1.0f;
    static constexpr float minDistance = 5.0f;
    static constexpr float maxDistance = 80.0f;
    static constexpr float minElevation = 0.12f;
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
        if (button == 1)
            isDragging = false;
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
// Box3D world shared by the three sculptures.
// ---------------------------------------------------------------------------
class PhysicsScene {
public:
    struct Body {
        b3BodyId id;
        glm::vec3 halfExtents;
        glm::vec4 color;
        bool isStatic;
        float inverseMass;
    };

    explicit PhysicsScene(int index) { reset(index); }
    static constexpr size_t capacity = 512;
    static constexpr size_t sparkLimit = 384;
    ~PhysicsScene() { destroy(); }

    PhysicsScene(const PhysicsScene&) = delete;
    PhysicsScene& operator=(const PhysicsScene&) = delete;

    void reset(int index) {
        destroy();
        sparks.clear();
        scene = index;
        tick = 0;
        pulseTick = -1000;
        firstPulse = -1;
        b3WorldDef worldDef = b3DefaultWorldDef();
        worldDef.gravity = {0, -10, 0};
        world_ = b3CreateWorld(&worldDef);
        addBox({0, -1, 0}, {120, 1, 120}, {0, 0, 0, 0}, true);

        constexpr float tau = 6.2831853f;
        if (scene == 0) {
            // Stagger the seams like brickwork and step in every fourth course.
            for (int j = 0; j < 16; ++j) {
                float radius = 3.65f - 0.22f * (j / 4);
                for (int i = 0; i < 18; ++i) {
                    if (j == 15 && i % 2)
                        continue;
                    float a = tau * (i + 0.5f * (j % 2)) / 18;
                    addBox({radius * sinf(a), 0.26f + 0.52f * j, radius * cosf(a)},
                           {0.17f * (radius - 0.53f), 0.26f, 0.53f}, palette(j / 15.f, i), false,
                           a);
                }
            }
            for (int i = 0; i < 54; ++i) {
                float a = tau * i / 54;
                addBox({6.5f * sinf(a), 0.85f, 6.5f * cosf(a)}, {0.13f, 0.85f, 0.43f},
                       palette(i % 3 ? 0.24f : 0.64f, i), false, a);
            }
        } else if (scene == 1) {
            // Each twisted column is balanced on overlapping pairs of planks.
            for (int i = 0; i < 7; ++i) {
                float a = tau * i / 6;
                float r = i == 6 ? 0.f : 4.65f;
                int height = i == 6 ? 24 : 12 + i;
                for (int j = 0; j < height; ++j) {
                    float yaw = a + j * 1.76f;
                    for (float side : {-0.77f, 0.77f})
                        addBox({r * sinf(a) + side * sinf(yaw), 0.22f + j * 0.44f,
                                r * cosf(a) + side * cosf(yaw)},
                               {1.26f, 0.22f, 0.42f}, palette(float(j) / height, i), false, yaw);
                }
            }
        } else {
            // Constant arc spacing keeps the domino cascade moving as it winds inward.
            for (float a = 0; a < 4 * tau;) {
                float r = 8.6f - 0.275f * a;
                addBox({r * sinf(a), 0.83f, r * cosf(a)}, {0.105f, 0.83f, 0.54f},
                       palette(a / (4 * tau), int(a * 6)), false, a - atanf(0.275f / r));
                a += 0.60f / r;
            }
        }
    }

    int scene = 0;
    int tick = 0;
    int pulseTick = -1000;
    int firstPulse = -1;

    void pulse() {
        if (firstPulse < 0)
            firstPulse = tick;
        pulseTick = tick;
        for (const auto& b : bodies_) {
            if (b.isStatic)
                continue;
            auto p = mgfx::box3d::toGlm(b3Body_GetPosition(b.id));
            glm::vec3 d = p - glm::vec3(0.8f, 0, -0.5f);
            float strength = 17.f / (1.f + 0.09f * glm::dot(d, d));
            d.y = 3.6f;
            if (scene == 1) {
                // Shear the towers tangentially, with more lift near the base.
                strength = 6.f + 2.5f * cosf(p.y * 1.4f);
                d = {-d.z, 1.8f, d.x};
            }
            auto impulse = glm::normalize(d) * (strength * b3Body_GetMass(b.id));
            b3Body_ApplyLinearImpulseToCenter(b.id, {impulse.x, impulse.y, impulse.z}, true);
        }
    }

    // Short, purely visual streaks at actual contact points.
    struct Spark {
        glm::vec3 position, velocity;
        float life;
    };
    std::vector<Spark> sparks;

    b3ContactEvents step(float dt) {
        for (auto& s : sparks) {
            s.life -= dt;
            s.velocity.y -= 10.f * dt;
            s.position += s.velocity * dt;
        }
        std::erase_if(sparks, [](const Spark& s) { return s.life <= 0 || s.position.y < 0; });
        if (!b3World_IsValid(world_))
            return {};
        ++tick;
        if (scene == 2 && tick == 60)
            b3Body_SetAngularVelocity(bodies_[1].id, {0, 0, -4});
        if (scene != 2 && tick == 180 && pulseTick < 0)
            pulse();
        // Fixed timestep with 4 solver sub-steps as recommended by box3d.
        b3World_Step(world_, dt, 4);

        // Collect hit events (collisions above the world's hit-event speed
        // threshold, 1 m/s by default) so the app can sonify them.
        const b3ContactEvents events = b3World_GetContactEvents(world_);
        for (int i = 0; i < events.hitCount; ++i) {
            const auto& hit = events.hitEvents[i];
            if (hit.approachSpeed < 3.5f)
                continue;
            for (int j = 0; j < 5 && sparks.size() < sparkLimit; ++j) {
                float a = 2.4f * (tick + i + j);
                sparks.push_back({mgfx::box3d::toGlm(hit.point),
                                  {2.6f * cosf(a), 1.5f + 0.6f * j, 2.6f * sinf(a)},
                                  0.32f});
            }
        }
        return events;
    }

#ifdef MGFX_HAS_SFX
    // Hit records belong to Box3D and are consumed before the next step.
    void sonify(const b3ContactEvents& events, float azimuth, ModalOutput& audio) const {
        // Keep the strongest two independent contacts in each 1/60 s window.
        // Energy is proportional to reduced mass times approach speed squared.
        struct Candidate {
            const b3ContactHitEvent* hit = nullptr;
            float amplitude = 0;
        };
        Candidate best[2];
        for (int i = 0; i < events.hitCount; ++i) {
            const auto& hit = events.hitEvents[i];
            const auto& a = bodies_[hit.userMaterialIdA];
            const auto& b = bodies_[hit.userMaterialIdB];
            float inverseMass = a.inverseMass + b.inverseMass;
            if (inverseMass <= 0)
                continue;
            float amplitude = (hit.approachSpeed - 1.f) / std::sqrt(inverseMass);
            if (amplitude < 0.21f)
                continue;
            if (amplitude > best[0].amplitude) {
                best[1] = best[0];
                best[0] = {&hit, amplitude};
            } else if (amplitude > best[1].amplitude) {
                best[1] = {&hit, amplitude};
            }
        }

        for (const auto& candidate : best) {
            if (!candidate.hit)
                break;
            const auto& hit = *candidate.hit;
            sculpture::Strike strike;
            auto addBody = [&](size_t index, size_t other) {
                const auto& b = bodies_[index];
                if (b.isStatic) {
                    strike.floor(float(hit.point.x), float(hit.point.z));
                    return;
                }
                auto local = mgfx::box3d::toGlm(b3Body_GetLocalPoint(b.id, hit.point));
                auto normal = mgfx::box3d::toGlm(b3Body_GetLocalVector(b.id, hit.normal));
                strike.wood(b.halfExtents, local, normal, uint32_t(index), bodies_[other].isStatic);
            };
            addBody(hit.userMaterialIdA, hit.userMaterialIdB);
            addBody(hit.userMaterialIdB, hit.userMaterialIdA);
            float lateral = float(hit.point.x) * cosf(azimuth) - float(hit.point.z) * sinf(azimuth);
            // Spread simultaneous contacts within one physics tick to avoid
            // phase-locked bursts when many bricks land together.
            uint32_t hash = uint32_t(tick) * 747796405u +
                            uint32_t(hit.userMaterialIdA) * 2891336453u +
                            uint32_t(hit.userMaterialIdB) * 277803737u;
            strike.excite(candidate.amplitude, hit.approachSpeed,
                          std::clamp(lateral / 10.f, -0.9f, 0.9f),
                          int(hash % (sculpture::Strike::rate / 60)));
            audio.trigger(strike);
        }
    }
#endif

    // Drop a new box in from above the tower.
    void dropBox() {
        if (!b3World_IsValid(world_))
            return;
        if (bodies_.size() >= capacity)
            return;
        float a = float(bodies_.size()) * 2.4f;
        float r = scene == 0 ? 3.2f : 0.7f;
        addBox({r * sinf(a), 13.f, r * cosf(a)}, {0.65f, 0.65f, 0.65f}, palette(1, 0), false, a);
    }

    const std::vector<Body>& bodies() const { return bodies_; }

private:
    b3WorldId world_ = b3_nullWorldId;
    std::vector<Body> bodies_;

    static glm::vec4 palette(float t, int i) {
        const glm::vec3 colors[] = {{0.045f, 0.40f, 0.51f},
                                    {0.10f, 0.76f, 0.76f},
                                    {0.91f, 0.94f, 0.83f},
                                    {1.f, 0.35f, 0.19f},
                                    {1.f, 0.68f, 0.21f}};
        int band = std::min(int(t * 5), 4);
        return {colors[band] * (0.90f + 0.05f * ((i * 7) % 4)), 1.f};
    }

    void addBox(const glm::vec3& position, const glm::vec3& halfExtents, const glm::vec4& color,
                bool isStatic, float yaw = 0) {
        b3BodyDef bodyDef = b3DefaultBodyDef();
        bodyDef.type = isStatic ? b3_staticBody : b3_dynamicBody;
        bodyDef.position = {position.x, position.y, position.z};
        bodyDef.rotation = b3MakeQuatFromAxisAngle({0, 1, 0}, yaw);
        b3BodyId body = b3CreateBody(world_, &bodyDef);
        b3BoxHull hull = b3MakeBoxHull(halfExtents.x, halfExtents.y, halfExtents.z);
        b3ShapeDef shapeDef = b3DefaultShapeDef();
        // Stable index into bodies_ for the lifetime of this world.
        shapeDef.baseMaterial.userMaterialId = bodies_.size();
        shapeDef.enableHitEvents = !isStatic;
        b3CreateHullShape(body, &shapeDef, &hull.base);
        bodies_.push_back(
            {body, halfExtents, color, isStatic, isStatic ? 0.f : 1.f / b3Body_GetMass(body)});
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
// Instanced WebGPU renderer for boxes, planar shadows and contact sparks.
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
        if (bindGroup_)
            wgpuBindGroupRelease(bindGroup_);
        if (bindGroupLayout_)
            wgpuBindGroupLayoutRelease(bindGroupLayout_);
        if (uniformBuffer_)
            wgpuBufferRelease(uniformBuffer_);
        if (instanceBuffer_)
            wgpuBufferRelease(instanceBuffer_);
        if (vertexBuffer_)
            wgpuBufferRelease(vertexBuffer_);
        if (pipeline_)
            wgpuRenderPipelineRelease(pipeline_);
        if (shaderModule_)
            wgpuShaderModuleRelease(shaderModule_);
    }

    void render(WGPURenderPassEncoder encoder, int width, int height, const glm::mat4& view,
                float wave, const std::vector<Instance>& instances) {
        if (instances.empty())
            return;

        const uint32_t count = static_cast<uint32_t>(std::min(instances.size(), maxInstances_));

        // Update per-frame uniforms (view-projection + light direction).
        float aspect = static_cast<float>(width) / static_cast<float>(height);
        glm::mat4 proj = glm::perspective(glm::radians(45.0f), aspect, 0.1f, 200.0f);
        Uniforms u{};
        u.viewProj = proj * view;
        u.eye = glm::inverse(view)[3];
        u.lightDir = glm::vec4(glm::normalize(glm::vec3(-0.45f, 1.f, 0.58f)), wave);
        wgpuQueueWriteBuffer(ctx_.queue(), uniformBuffer_, 0, &u, sizeof(u));

        // Upload instance data.
        wgpuQueueWriteBuffer(ctx_.queue(), instanceBuffer_, 0, instances.data(),
                             count * sizeof(Instance));

        wgpuRenderPassEncoderSetPipeline(encoder, pipeline_);
        wgpuRenderPassEncoderSetBindGroup(encoder, 0, bindGroup_, 0, nullptr);
        wgpuRenderPassEncoderSetVertexBuffer(encoder, 0, vertexBuffer_, 0, sizeof(Vertex) * 36);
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
        glm::vec4 lightDir, eye;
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
    eye: vec4f,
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
    @location(2) world: vec3f,
    @location(3) local: vec3f,
    @location(4) extent: vec3f,
}

@vertex
fn vs_main(in: VertexInput) -> VertexOutput {
    let model = mat4x4f(in.m0, in.m1, in.m2, in.m3);
    var out: VertexOutput;
    let world = model * vec4f(in.position, 1.0);
    out.world = world.xyz;
    // Negative alpha selects a planar shadow instance, zero selects the floor.
    if (in.color.a < 0.0) {
        out.world -= u.lightDir.xyz * (world.y / u.lightDir.y);
        out.world.y = 0.003;
    }
    out.position = u.viewProj * vec4f(out.world, 1);
    let extent = vec3f(length(in.m0.xyz), length(in.m1.xyz), length(in.m2.xyz));
    out.local = in.position * extent;
    out.extent = extent + abs(in.normal)*100.0;
    // Box faces are axis-aligned before rotation, so normalizing the scaled
    // upper-left 3x3 recovers the pure rotation for correct lighting.
    let m3x3 = mat3x3f(in.m0.xyz, in.m1.xyz, in.m2.xyz);
    out.normal = normalize(m3x3 * in.normal);
    out.color = in.color;
    return out;
}

@fragment
fn fs_main(in: VertexOutput) -> @location(0) vec4f {
    let p = in.world;
    let distances = in.extent - abs(in.local);
    let edge = min(distances.x,min(distances.y,distances.z));
    let edgeWidth = fwidth(edge);
    {
        let r = length(p.xz);
        let aa = max(fwidth(r), 0.001);
        let dial = abs(r - 9.5);
        let angle = atan2(p.z,p.x) * 19.09859;
        let ticks = abs(fract(angle + 0.5) - 0.5);
        let tickWidth = max(fwidth(angle),0.01);
        let marks = (1.0 - smoothstep(0.055,0.055+tickWidth,ticks))
                    * (1.0 - smoothstep(0.11,0.11+aa,abs(r-9.78)));
        let line = 1.0 - smoothstep(0.012,0.012+aa,dial);
        let faint = 1.0 - smoothstep(0.002,0.002+aa,abs(fract(r+0.5)-0.5));
        var floorColor = mix(vec3f(0.16,0.215,0.275),vec3f(0.028,0.046,0.081),
                             smoothstep(0.0,19.0,r));
        floorColor += vec3f(0.18,0.27,0.30)*(line+marks+0.14*faint*(1.0-smoothstep(11.0,18.0,r)));
        let wave = abs(length(p.xz-vec2f(0.8,-0.5)) - u.lightDir.w);
        floorColor += vec3f(1,0.52,0.14)*exp(-wave*4.0)*(1.0-smoothstep(5.0,15.0,r));
        if (in.color.a <= 0.0) { return vec4f(floorColor * select(1.0,0.38,in.color.a < 0.0),1); }
    }
    if (in.color.a > 1.0) { return vec4f(in.color.rgb,1); }
    let n = normalize(in.normal);
    let v = normalize(u.eye.xyz-p);
    let l = u.lightDir.xyz;
    let key = max(dot(n,l),0.0);
    let rim = pow(1.0-clamp(dot(n,v),0.0,1.0),3.0);
    let shine = pow(max(dot(normalize(v+l),n),0.0),32.0);
    let bevel = 1.0-smoothstep(0.0,0.037+edgeWidth*0.45,edge);
    var c = in.color.rgb * (vec3f(0.47,0.54,0.64)+key*vec3f(0.72,0.62,0.51)+n.y*0.10);
    c += vec3f(0.86,0.93,1.0)*(0.16*rim+0.28*shine+bevel*(0.26+0.32*key));
    c *= 0.65+0.35*smoothstep(0.0,0.32,p.y);
    return vec4f(c,1);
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
            {{-1, -1, 1}, {0, 0, n}},
            {{1, -1, 1}, {0, 0, n}},
            {{1, 1, 1}, {0, 0, n}},
            {{-1, -1, 1}, {0, 0, n}},
            {{1, 1, 1}, {0, 0, n}},
            {{-1, 1, 1}, {0, 0, n}},
            // Back (-z)
            {{1, -1, -1}, {0, 0, -n}},
            {{-1, -1, -1}, {0, 0, -n}},
            {{-1, 1, -1}, {0, 0, -n}},
            {{1, -1, -1}, {0, 0, -n}},
            {{-1, 1, -1}, {0, 0, -n}},
            {{1, 1, -1}, {0, 0, -n}},
            // Top (+y)
            {{-1, 1, 1}, {0, n, 0}},
            {{1, 1, 1}, {0, n, 0}},
            {{1, 1, -1}, {0, n, 0}},
            {{-1, 1, 1}, {0, n, 0}},
            {{1, 1, -1}, {0, n, 0}},
            {{-1, 1, -1}, {0, n, 0}},
            // Bottom (-y)
            {{-1, -1, -1}, {0, -n, 0}},
            {{1, -1, -1}, {0, -n, 0}},
            {{1, -1, 1}, {0, -n, 0}},
            {{-1, -1, -1}, {0, -n, 0}},
            {{1, -1, 1}, {0, -n, 0}},
            {{-1, -1, 1}, {0, -n, 0}},
            // Right (+x)
            {{1, -1, 1}, {n, 0, 0}},
            {{1, -1, -1}, {n, 0, 0}},
            {{1, 1, -1}, {n, 0, 0}},
            {{1, -1, 1}, {n, 0, 0}},
            {{1, 1, -1}, {n, 0, 0}},
            {{1, 1, 1}, {n, 0, 0}},
            // Left (-x)
            {{-1, -1, -1}, {-n, 0, 0}},
            {{-1, -1, 1}, {-n, 0, 0}},
            {{-1, 1, 1}, {-n, 0, 0}},
            {{-1, -1, -1}, {-n, 0, 0}},
            {{-1, 1, 1}, {-n, 0, 0}},
            {{-1, 1, -1}, {-n, 0, 0}},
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
    Box3DDemo(mgfx::Context& ctx, int index, bool fixed, bool mute)
        : window_(ctx.windows()[0]),
          scene_(index),
          renderer_(ctx, 4, 2 * PhysicsScene::capacity + PhysicsScene::sparkLimit),
          fixed_(fixed),
          muted_(mute) {
        frameScene();
        offscreen_ = mgfx::Offscreen3DTexture::Create(ctx.device(), ctx.queue(), 256, 256,
                                                      WGPUTextureFormat_BGRA8Unorm,
                                                      /*withDepth*/ true, /*sampleCount*/ 4);

        window_->setSkiaRenderCallback([this](SkCanvas* canvas) { onSkiaRender(canvas); });
        window_->setEventCallback([this](const mgfx::Event& event) { onEvent(event); });
    }

private:
    void frameScene() {
        camera_ = {};
        if (scene_.scene == 2) {
            camera_.elevation = 1.12f;
            camera_.target.y = 0.6f;
            camera_.distance = 27.5f;
        } else if (scene_.scene == 1) {
            camera_.target.y = 4;
            camera_.distance = 27;
        }
    }

    mgfx::Window* window_;
    PhysicsScene scene_;
    BoxRenderer renderer_;
    std::unique_ptr<mgfx::Offscreen3DTexture> offscreen_;
    OrbitCamera camera_;
    bool fixed_;
    [[maybe_unused]] bool muted_;
    bool paused_ = false, slow_ = false, orbit_ = true, cycle_ = true, hud_ = true;
    using Clock = std::chrono::steady_clock;
    Clock::time_point last_ = Clock::now();
    double steps_ = 0;
    SkFont regular_{mgfx::getFontManager()->legacyMakeTypeface(nullptr, SkFontStyle::Normal()), 14};
    SkFont bold_{mgfx::getFontManager()->legacyMakeTypeface(nullptr, SkFontStyle::Bold()), 14};
    std::vector<BoxRenderer::Instance> instances_;

#ifdef MGFX_HAS_SFX
    ModalOutput audio_;
#endif

    float hudScale(float width, float height) const {
        return std::min({window_->effectiveScale(), width / 800.f, height / 480.f});
    }

    bool clickControl(float x, float y) {
        if (!hud_ || !window_->width() || !window_->height())
            return false;
        const float w = float(window_->pixelWidth()), h = float(window_->pixelHeight());
        const float scale = hudScale(w, h);
        if (scale <= 0 || y * h / window_->height() < h - 54 * scale)
            return false;
        float local = (x * w / window_->width() - w / 2) / scale + 396;
        if (local < 0 || local >= 792)
            return false;
        const uint32_t shortcuts[] = {30u + (scene_.scene + 1u) % 3u, 5, 22, 44, 21, 7, 18, 6, 11};
        onKeyDown(shortcuts[int(local / 88)]);
        return true;
    }

    void onEvent(const mgfx::Event& event) {
        switch (event.type) {
            case mgfx::Event::Type::MouseButtonDown:
                if (event.button.button == 1 && clickControl(event.button.x, event.button.y))
                    break;
                if (event.button.button == 3)
                    scene_.pulse();
                if (event.button.button == 1)
                    orbit_ = false;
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
                if (!event.key.repeat)
                    onKeyDown(event.key.scancode);
                break;
            default:
                break;
        }
    }

    void onKeyDown(uint32_t scancode) {
        switch (scancode) {
            case 30:
            case 31:
            case 32:  // 1–3
                scene_.reset(int(scancode) - 30);
                frameScene();
                cycle_ = false;
                break;
            case 44:
                paused_ = !paused_;
                break;
            case 21:
                scene_.reset(scene_.scene);
                break;  // R
            case 7:
                scene_.dropBox();
                break;  // D
            case 5:
                scene_.pulse();
                break;  // B
            case 22:
                slow_ = !slow_;
                break;  // S
            case 18:
                orbit_ = !orbit_;
                break;  // O
            case 6:
                cycle_ = !cycle_;
                break;  // C
#ifdef MGFX_HAS_SFX
            case 16:  // M
                muted_ = !muted_;
                if (muted_)
                    audio_.reset();
                break;
#endif
            case 11:
                hud_ = !hud_;
                break;  // H
            default:
                break;
        }
    }

    void onSkiaRender(SkCanvas* canvas) {
        const auto now = Clock::now();
        double elapsed = std::chrono::duration<double>(now - last_).count();
        last_ = now;
        if (!paused_) {
            steps_ += (fixed_ ? 1.0 : std::min(elapsed, 0.1) * 60) * (slow_ ? 0.25 : 1);
            while (steps_ >= 1) {
                steps_ -= 1;
                if (cycle_ && scene_.tick >= (scene_.scene == 2 ? 2160 : 600)) {
                    scene_.reset((scene_.scene + 1) % 3);
                    frameScene();
                }
                [[maybe_unused]] const auto hits = scene_.step(1.0f / 60.0f);
#ifdef MGFX_HAS_SFX
                if (!muted_ && audio_.available())
                    scene_.sonify(hits, camera_.azimuth, audio_);
#endif
                if (orbit_)
                    camera_.azimuth += 0.0016f;
            }
        }

        int canvasWidth = canvas->imageInfo().width();
        int canvasHeight = canvas->imageInfo().height();
        if (canvasWidth <= 0 || canvasHeight <= 0)
            return;

        canvas->clear(0xFF070C15);

        // Resize offscreen texture to match the canvas.
        if (offscreen_->width() != canvasWidth || offscreen_->height() != canvasHeight) {
            offscreen_->resize(canvasWidth, canvasHeight);
        }

        // Build instance list from the current body transforms.
        instances_.clear();
        for (const auto& body : scene_.bodies()) {
            instances_.push_back(
                {mgfx::box3d::bodyModelMatrix(body.id, body.halfExtents), body.color});
        }

        const size_t count = instances_.size();
        instances_.reserve(2 * count + PhysicsScene::sparkLimit);
        for (size_t i = 1; i < count; ++i)
            instances_.push_back({instances_[i].model, {0, 0, 0, -1}});
        for (const auto& spark : scene_.sparks) {
            auto rotation = glm::quat(glm::vec3(0, 1, 0), glm::normalize(spark.velocity));
            auto m = glm::translate(glm::mat4(1), spark.position) * glm::mat4_cast(rotation);
            instances_.push_back({glm::scale(m, glm::vec3(0.08f, 0.38f, 0.08f) * spark.life),
                                  {1, 0.36f + spark.life * 1.8f, 0.24f, 2}});
        }

        // Pull back and look down as the sculpture spreads across the floor.
        // Offset a copy so dragging and zooming always retain the user's pose.
        OrbitCamera shot = camera_;
        if (scene_.firstPulse >= 0) {
            float t = glm::smoothstep(0.f, 145.f, float(scene_.tick - scene_.firstPulse));
            shot.distance += 6.f * t;
            shot.target.y *= 1.f - 0.7f * t;
            shot.elevation = std::min(OrbitCamera::maxElevation, shot.elevation + 0.29f * t);
        }
        shot.distance *= std::max(1.f, 1.18f * canvasHeight / canvasWidth);
        glm::mat4 view = shot.getViewMatrix();
        offscreen_->render(
            [this, view](WGPURenderPassEncoder encoder, int w, int h) {
                renderer_.render(encoder, w, h, view, (scene_.tick - scene_.pulseTick) * 0.32f,
                                 instances_);
            },
            0.0f, 0.0f, 0.0f, 0.0f);

        // Composite the 3D texture into the Skia canvas.
        auto* recorder = window_->graphiteRecorder();
        if (!recorder)
            return;
        sk_sp<SkImage> sceneImage = offscreen_->makeImage(recorder);
        if (sceneImage) {
            canvas->drawImage(sceneImage, 0.0f, 0.0f, SkSamplingOptions(SkFilterMode::kLinear));
        }

        if (!hud_)
            return;
        const float scale = hudScale(float(canvasWidth), float(canvasHeight));
        if (scale <= 0)
            return;
        float w = canvasWidth / scale, h = canvasHeight / scale;
        canvas->save();
        canvas->scale(scale, scale);
        SkPaint paint;
        paint.setAntiAlias(true);
        auto label = [&](const std::string& str, float x, float y, float size, SkColor color,
                         bool bold = false) {
            SkFont& font = bold ? bold_ : regular_;
            font.setSize(size);
            paint.setColor(color);
            canvas->drawString(str.c_str(), x, y, font, paint);
        };
        constexpr SkColor amber = 0xffffb552, white = 0xfff4f6fd, muted = 0xffa5bccd;
        const char* names[] = {"Crown", "Twist", "Spiral"};
        label("BOX3D    /    0" + std::to_string(scene_.scene + 1), 30, 37, 13, amber, true);
        label(names[scene_.scene], 28, 79, 38, white, true);
        label(std::to_string(scene_.bodies().size() - 1) + " rigid bodies", 30, 105, 15, muted);
        paint.setColor(paused_ ? amber : 0xff45e3c2);
        canvas->drawCircle(w - 142, 32, 4, paint);
        label(paused_ ? "PAUSED" : slow_ ? "0.25×" : "LIVE", w - 130, 37, 13, white, true);
#ifdef MGFX_HAS_SFX
        if (audio_.available())
            label(muted_ ? "M  Unmute" : "M  Mute", w - 240, 37, 13, muted, true);
#endif
        label(cycle_ ? "AUTO" : "HOLD", w - 70, 37, 13, muted, true);

        const char* keys[] = {"1–3", "B", "S", "Space", "R", "D", "O", "C", "H"};
        const char* actions[] = {"Scene", "Pulse", "Slow",  paused_ ? "Play" : "Pause",
                                 "Reset", "Drop",  "Orbit", "Cycle",
                                 "Hide"};
        SkPoint fade[] = {{0, h - 94}, {0, h}};
        const SkColor4f colors[] = {SkColor4f::FromColor(0x00070C15),
                                    SkColor4f::FromColor(0xFF070C15)};
        SkPaint shade;
        shade.setShader(
            SkShaders::LinearGradient(fade, SkGradient({colors, SkTileMode::kClamp}, {})));
        canvas->drawRect(SkRect::MakeXYWH(0, h - 94, w, 94), shade);
        for (int i = 0; i < 9; ++i) {
            float x = w / 2 - 396 + i * 88 + (i == 3 ? 1 : i == 0 ? 7 : 16);
            label(keys[i], x, h - 23, 13, amber, true);
            x += i == 0 ? 28 : i == 3 ? 42 : 16;
            label(actions[i], x, h - 23, 13, white);
        }
        canvas->restore();
    }
};

int main(int argc, char* argv[]) {
    mgfx::ArgParser args("box3d_demo", "Box3D kinetic sculptures");
    int scene = 1;
    bool mute = false;
    args.addFlag("mute", 'm', "Start with impact sounds muted", &mute);
    args.addInt("scene", 'i', "1 Crown, 2 Twist, 3 Spiral", &scene);
    if (!args.parse(argc, argv))
        return args.help() ? 0 : 1;
    if (scene < 1 || scene > 3)
        return 1;
    mgfx::Config config;
    config.title = "Box3D  /  Kinetic sculptures";
    config.width = 1200;
    config.height = 800;
    config.resizable = true;
    config.enableImGui = false;
    args.applyToConfig(config);
    auto ctx = mgfx::Context::Create(config);
    if (!ctx)
        return 1;
    Box3DDemo demo(*ctx, scene - 1, args.headless() || args.frames() > 0, mute);
    ctx->run(args.toRunOptions());
    return 0;
}
