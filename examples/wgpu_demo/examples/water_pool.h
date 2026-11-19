#pragma once

#include "../example.h"
#include "../gpu_util.h"
#include <imgui.h>
#include <algorithm>
#include <cmath>
#include <random>
#include <string>
#include <vector>

#include <glm/glm.hpp>

// Water Pool - interactive ripples in a ray-traced swimming pool
//
// Three cheap GPU stages per frame:
//   1. Height-field wave simulation in a 256x256 half-float texture
//      (r = height, g = velocity, ba = surface slope), ping-ponged.
//   2. Caustics: a grid mesh of the water surface is refracted onto the pool
//      floor in the vertex shader; the fragment shader turns the change in
//      triangle area into light intensity (light concentrates where the
//      refracted mesh is squeezed), accumulated additively.
//   3. A single full-screen pass ray traces the pool analytically: Fresnel
//      reflection of the sky, refraction into the tiled basin, caustic
//      lighting and depth-dependent absorption.
class WaterPoolExample : public Example {
public:
    explicit WaterPoolExample(mgfx::Context& ctx) : ctx_(ctx), window_(ctx.windows()[0]), rng_(7) {
        WGPUDevice device = ctx_.device();
        linearSampler_ = gpu::sampler(device, WGPUFilterMode_Linear);
        sceneBuffer_ = gpu::uniformBuffer(device, sizeof(Scene));
        simBuffers_[0] = gpu::uniformBuffer(device, sizeof(SimParams));
        simBuffers_[1] = gpu::uniformBuffer(device, sizeof(SimParams));
        for (auto& w : water_) w.create(device, kSimRes, kSimRes, WGPUTextureFormat_RGBA16Float);
        caustics_.create(device, kCausticRes, kCausticRes, WGPUTextureFormat_R16Float);
        createPipelines();

        using gpu::bind;
        for (int i = 0; i < 2; i++) {
            for (int v = 0; v < 2; v++) {
                simGroups_[v][i] = gpu::bindGroup(device, simPipeline_,
                    {bind(0, simBuffers_[v]), bind(1, water_[i].view)});
            }
            causticGroups_[i] = gpu::bindGroup(device, causticPipeline_,
                {bind(0, sceneBuffer_), bind(1, water_[i].view), bind(2, linearSampler_)});
            sceneGroups_[i] = gpu::bindGroup(device, scenePipeline_,
                {bind(0, sceneBuffer_), bind(1, water_[i].view), bind(2, linearSampler_),
                 bind(3, caustics_.view)});
        }

        // Start with a few ripples already travelling
        for (int i = 0; i < 6; i++) addRandomDrop();
    }

    ~WaterPoolExample() override {
        for (int i = 0; i < 2; i++) {
            gpu::release(simGroups_[0][i]);
            gpu::release(simGroups_[1][i]);
            gpu::release(causticGroups_[i]);
            gpu::release(sceneGroups_[i]);
            gpu::release(simBuffers_[i]);
            water_[i].release();
        }
        caustics_.release();
        gpu::release(simPipeline_);
        gpu::release(causticPipeline_);
        gpu::release(scenePipeline_);
        gpu::release(sceneBuffer_);
        gpu::release(linearSampler_);
    }

    const char* name() const override { return "Water Pool"; }

    const char* description() const override {
        return "Ray-traced pool with interactive ripples:\n"
               "- Height-field wave simulation\n"
               "- Refracted-mesh caustics\n"
               "- Fresnel reflection + refraction\n"
               "Drag on the water to make waves,\n"
               "drag elsewhere to orbit, scroll to zoom.";
    }

    void onUpdate(float deltaTime) override {
        const float dt = std::min(deltaTime, 0.1f);
        time_ += dt;
        if (!paused_) {
            stepAccum_ += dt * kStepsPerSecond;
            if (rain_) {
                rainAccum_ += dt * rainRate_;
                while (rainAccum_ >= 1.0f) {
                    rainAccum_ -= 1.0f;
                    addRandomDrop();
                }
            }
        }
    }

    void onRender(WGPURenderPassEncoder encoder) override {
        const float pw = static_cast<float>(window_->pixelWidth());
        const float ph = static_cast<float>(window_->pixelHeight());
        if (pw <= 0.0f || ph <= 0.0f) return;

        writeSceneUniforms(pw / ph, ph);

        WGPUCommandEncoder commands = wgpuDeviceCreateCommandEncoder(ctx_.device(), nullptr);

        // Wave simulation at a fixed rate; drops are injected in the first step only
        int steps = std::min(static_cast<int>(stepAccum_), 4);
        stepAccum_ -= static_cast<float>(static_cast<int>(stepAccum_));
        if (steps == 0 && !pendingDrops_.empty() && !paused_) steps = 1;
        if (steps > 0) {
            writeSimUniforms();
            for (int i = 0; i < steps; i++) {
                gpu::fullscreenPass(commands, water_[1 - waterIndex_].view, simPipeline_,
                                    simGroups_[i == 0 ? 0 : 1][waterIndex_]);
                waterIndex_ = 1 - waterIndex_;
            }
        }

        // Caustics for the current surface
        WGPURenderPassEncoder pass = gpu::beginPass(commands, caustics_.view, true);
        wgpuRenderPassEncoderSetPipeline(pass, causticPipeline_);
        wgpuRenderPassEncoderSetBindGroup(pass, 0, causticGroups_[waterIndex_], 0, nullptr);
        wgpuRenderPassEncoderDraw(pass, kCausticGrid * kCausticGrid * 6, 1, 0, 0);
        gpu::endPass(pass);

        gpu::submit(ctx_.queue(), commands);

        wgpuRenderPassEncoderSetPipeline(encoder, scenePipeline_);
        wgpuRenderPassEncoderSetBindGroup(encoder, 0, sceneGroups_[waterIndex_], 0, nullptr);
        wgpuRenderPassEncoderDraw(encoder, 3, 1, 0, 0);
    }

    void onImGui() override {
        ImGui::Checkbox("Paused", &paused_);
        ImGui::Checkbox("Rain", &rain_);
        ImGui::SliderFloat("Drops / sec", &rainRate_, 0.2f, 20.0f);
        ImGui::SliderFloat("Damping", &damping_, 0.98f, 0.9995f, "%.4f");
        ImGui::SliderFloat("Caustics", &causticStrength_, 0.0f, 3.0f);
        ImGui::SliderFloat("Pool depth", &depth_, 0.3f, 2.0f);
        ImGui::SliderFloat("Sun azimuth", &sunAzimuth_, 0.0f, 6.283f);
        ImGui::SliderFloat("Sun elevation", &sunElevation_, 0.25f, 1.5f);
        ImGui::Separator();
        ImGui::Text("Waves: %u x %u", kSimRes, kSimRes);
        ImGui::Text("Caustics: %u x %u", kCausticRes, kCausticRes);
    }

    bool onEvent(const mgfx::Event& event) override {
        switch (event.type) {
            case mgfx::Event::Type::MouseButtonDown:
                if (event.button.button == 1 && !ImGui::GetIO().WantCaptureMouse) {
                    glm::vec2 uv;
                    if (pickWater(event.button.x, event.button.y, uv)) {
                        rippling_ = true;
                        addDrop(uv.x, uv.y, 0.045f, 0.009f);
                    } else {
                        orbiting_ = true;
                    }
                    return true;
                }
                break;
            case mgfx::Event::Type::MouseButtonUp:
                if (event.button.button == 1 && (rippling_ || orbiting_)) {
                    rippling_ = false;
                    orbiting_ = false;
                    return true;
                }
                break;
            case mgfx::Event::Type::MouseMotion:
                if (rippling_) {
                    glm::vec2 uv;
                    if (pickWater(event.motion.x, event.motion.y, uv)) addDrop(uv.x, uv.y, 0.035f, 0.0045f);
                    return true;
                }
                if (orbiting_) {
                    yaw_ -= event.motion.xrel * 0.006f;
                    pitch_ = std::clamp(pitch_ + event.motion.yrel * 0.006f, 0.12f, 1.45f);
                    return true;
                }
                break;
            case mgfx::Event::Type::MouseWheel:
                if (!ImGui::GetIO().WantCaptureMouse) {
                    distance_ = std::clamp(distance_ * (1.0f - event.wheel.y * 0.1f), 1.8f, 12.0f);
                    return true;
                }
                break;
            default:
                break;
        }
        return false;
    }

private:
    static constexpr uint32_t kSimRes = 256;
    static constexpr uint32_t kCausticRes = 512;
    static constexpr uint32_t kCausticGrid = 256;      // quads per side of the refracted mesh
    static constexpr size_t kMaxDrops = 8;
    static constexpr float kStepsPerSecond = 120.0f;
    static constexpr float kRimHeight = 0.12f;         // pool edge above the water line
    static constexpr float kCausticScale = 0.55f;      // floor units -> caustic texture clip space
    static constexpr float kTanHalfFov = 0.4142f;      // 45 degree vertical field of view

    // Mirrors `Sim` in the shader (144 bytes)
    struct SimParams {
        float head[4];               // damping, drop count, slope scale, unused
        float drops[kMaxDrops][4];   // uv, radius, strength
    };

    // Mirrors `Scene` in the shaders (128 bytes)
    struct Scene {
        float camPos[4];
        float camRight[4];
        float camUp[4];
        float camForward[4];
        float sun[4];          // direction towards the sun
        float sunInWater[4];   // direction sunlight travels below a flat surface
        float params[4];       // aspect, tan(fov/2), pool depth, rim height
        float params2[4];      // caustic scale, time, caustic strength, pixel angle
    };

    struct Drop {
        float u, v, radius, strength;
    };

    mgfx::Context& ctx_;
    mgfx::Window* window_;

    WGPUSampler linearSampler_ = nullptr;
    WGPUBuffer sceneBuffer_ = nullptr;
    WGPUBuffer simBuffers_[2] = {nullptr, nullptr};   // [0] with drops, [1] without
    gpu::Texture water_[2];
    gpu::Texture caustics_;
    int waterIndex_ = 0;

    WGPURenderPipeline simPipeline_ = nullptr;
    WGPURenderPipeline causticPipeline_ = nullptr;
    WGPURenderPipeline scenePipeline_ = nullptr;
    WGPUBindGroup simGroups_[2][2] = {{nullptr, nullptr}, {nullptr, nullptr}};
    WGPUBindGroup causticGroups_[2] = {nullptr, nullptr};
    WGPUBindGroup sceneGroups_[2] = {nullptr, nullptr};

    // Camera (orbits the pool)
    float yaw_ = 0.6f;
    float pitch_ = 0.5f;
    float distance_ = 3.1f;
    glm::vec3 camPos_{0.0f};
    glm::vec3 camRight_{1.0f, 0.0f, 0.0f};
    glm::vec3 camUp_{0.0f, 1.0f, 0.0f};
    glm::vec3 camForward_{0.0f, 0.0f, -1.0f};
    bool orbiting_ = false;
    bool rippling_ = false;

    // Simulation state
    std::vector<Drop> pendingDrops_;
    std::mt19937 rng_;
    float time_ = 0.0f;
    float stepAccum_ = 0.0f;
    float rainAccum_ = 0.0f;
    bool paused_ = false;
    bool rain_ = true;

    // Tunables
    float rainRate_ = 1.5f;
    float damping_ = 0.996f;
    float causticStrength_ = 1.0f;
    float depth_ = 1.0f;
    float sunAzimuth_ = 0.66f;
    float sunElevation_ = 0.95f;

    void addDrop(float u, float v, float radius, float strength) {
        if (pendingDrops_.size() < kMaxDrops) pendingDrops_.push_back({u, v, radius, strength});
    }

    void addRandomDrop() {
        std::uniform_real_distribution<float> pos(0.06f, 0.94f);
        std::uniform_real_distribution<float> unit(0.0f, 1.0f);
        const float size = unit(rng_);
        const float sign = unit(rng_) < 0.5f ? -1.0f : 1.0f;
        addDrop(pos(rng_), pos(rng_), 0.03f + 0.04f * size, sign * (0.003f + 0.005f * size));
    }

    void updateCamera() {
        const glm::vec3 target(0.0f, -0.25f, 0.0f);
        camPos_ = target + distance_ * glm::vec3(std::cos(pitch_) * std::sin(yaw_), std::sin(pitch_),
                                                 std::cos(pitch_) * std::cos(yaw_));
        camForward_ = glm::normalize(target - camPos_);
        camRight_ = glm::normalize(glm::cross(camForward_, glm::vec3(0.0f, 1.0f, 0.0f)));
        camUp_ = glm::cross(camRight_, camForward_);
    }

    // Intersects the mouse ray with the resting water surface
    bool pickWater(float mouseX, float mouseY, glm::vec2& uv) {
        const float w = static_cast<float>(std::max(window_->width(), 1));
        const float h = static_cast<float>(std::max(window_->height(), 1));
        updateCamera();
        const float nx = (mouseX / w * 2.0f - 1.0f) * (w / h) * kTanHalfFov;
        const float ny = (1.0f - mouseY / h * 2.0f) * kTanHalfFov;
        const glm::vec3 rd = glm::normalize(camForward_ + camRight_ * nx + camUp_ * ny);
        if (rd.y > -1e-4f) return false;
        const glm::vec3 p = camPos_ + rd * (-camPos_.y / rd.y);
        if (std::abs(p.x) >= 1.0f || std::abs(p.z) >= 1.0f) return false;
        uv = glm::vec2(p.x * 0.5f + 0.5f, p.z * 0.5f + 0.5f);
        return true;
    }

    void writeSimUniforms() {
        SimParams params = {};
        params.head[0] = damping_;
        params.head[2] = static_cast<float>(kSimRes) * 0.25f;   // central difference -> world slope
        wgpuQueueWriteBuffer(ctx_.queue(), simBuffers_[1], 0, &params, sizeof(params));

        params.head[1] = static_cast<float>(pendingDrops_.size());
        for (size_t i = 0; i < pendingDrops_.size(); i++) {
            const Drop& d = pendingDrops_[i];
            params.drops[i][0] = d.u;
            params.drops[i][1] = d.v;
            params.drops[i][2] = d.radius;
            params.drops[i][3] = d.strength;
        }
        wgpuQueueWriteBuffer(ctx_.queue(), simBuffers_[0], 0, &params, sizeof(params));
        pendingDrops_.clear();
    }

    void writeSceneUniforms(float aspect, float pixelHeight) {
        updateCamera();
        const glm::vec3 sun(std::cos(sunElevation_) * std::sin(sunAzimuth_), std::sin(sunElevation_),
                            std::cos(sunElevation_) * std::cos(sunAzimuth_));
        const glm::vec3 sunInWater = glm::refract(-sun, glm::vec3(0.0f, 1.0f, 0.0f), 0.75f);

        Scene scene = {};
        auto set = [](float* dst, const glm::vec3& v) {
            dst[0] = v.x;
            dst[1] = v.y;
            dst[2] = v.z;
        };
        set(scene.camPos, camPos_);
        set(scene.camRight, camRight_);
        set(scene.camUp, camUp_);
        set(scene.camForward, camForward_);
        set(scene.sun, sun);
        set(scene.sunInWater, sunInWater);
        scene.params[0] = aspect;
        scene.params[1] = kTanHalfFov;
        scene.params[2] = depth_;
        scene.params[3] = kRimHeight;
        scene.params2[0] = kCausticScale;
        scene.params2[1] = time_;
        scene.params2[2] = causticStrength_;
        scene.params2[3] = 2.0f * kTanHalfFov / pixelHeight;
        wgpuQueueWriteBuffer(ctx_.queue(), sceneBuffer_, 0, &scene, sizeof(scene));
    }

    void createPipelines() {
        WGPUDevice device = ctx_.device();

        // ---- Wave simulation ----
        const std::string simCode = std::string(gpu::kFullscreenVS) + R"(
struct Sim {
    head: vec4f,                // damping, drop count, slope scale
    drops: array<vec4f, 8>,     // uv, radius, strength
}
@group(0) @binding(0) var<uniform> S: Sim;
@group(0) @binding(1) var waterTex: texture_2d<f32>;

fn height(p: vec2i) -> f32 {
    let hi = vec2i(textureDimensions(waterTex)) - 1;
    return textureLoad(waterTex, clamp(p, vec2i(0), hi), 0).r;   // clamping reflects waves off the walls
}

@fragment
fn fs(in: VSOut) -> @location(0) vec4f {
    let p = vec2i(in.pos.xy);
    let c = textureLoad(waterTex, p, 0);
    let l = height(p - vec2i(1, 0));
    let r = height(p + vec2i(1, 0));
    let t = height(p - vec2i(0, 1));
    let b = height(p + vec2i(0, 1));

    var h = c.r;
    var v = c.g;

    // Drops: smooth cosine bumps
    let count = i32(S.head.y);
    for (var i = 0; i < count; i++) {
        let d = S.drops[i];
        let f = max(0.0, 1.0 - length(in.uv - d.xy) / d.z);
        h += (0.5 - 0.5 * cos(f * 3.14159265)) * d.w;
    }

    // Wave equation: accelerate towards the neighbourhood average
    v += ((l + r + t + b) * 0.25 - h) * 2.0;
    v *= S.head.x;
    h = (h + v) * 0.9995;   // slowly bleed off any net volume the drops added

    return vec4f(h, v, (r - l) * S.head.z, (b - t) * S.head.z);
}
)";

        const std::string sceneDecl = R"(
struct Scene {
    camPos: vec4f,
    camRight: vec4f,
    camUp: vec4f,
    camForward: vec4f,
    sun: vec4f,
    sunInWater: vec4f,
    params: vec4f,     // aspect, tan(fov/2), pool depth, rim height
    params2: vec4f,    // caustic scale, time, caustic strength, pixel angle
}
@group(0) @binding(0) var<uniform> U: Scene;
@group(0) @binding(1) var waterTex: texture_2d<f32>;
@group(0) @binding(2) var linearSampler: sampler;
)";

        // ---- Caustics ----
        const std::string causticCode = sceneDecl + R"(
const GRID: u32 = )" + std::to_string(kCausticGrid) + R"(u;

struct CausticOut {
    @builtin(position) pos: vec4f,
    @location(0) flatPos: vec2f,   // where the light would land under still water
    @location(1) bentPos: vec2f,   // where it lands under the actual surface
}

@vertex
fn vs(@builtin(vertex_index) vi: u32) -> CausticOut {
    var corners = array<vec2f, 6>(
        vec2f(0.0, 0.0), vec2f(1.0, 0.0), vec2f(1.0, 1.0),
        vec2f(0.0, 0.0), vec2f(1.0, 1.0), vec2f(0.0, 1.0));
    let quad = vi / 6u;
    let uv = (vec2f(f32(quad % GRID), f32(quad / GRID)) + corners[vi % 6u]) / f32(GRID);
    let water = textureSampleLevel(waterTex, linearSampler, uv, 0.0);
    let normal = normalize(vec3f(-water.b, 1.0, -water.a));
    let xz = uv * 2.0 - 1.0;
    let depth = U.params.z;

    let flatDir = U.sunInWater.xyz;
    let bentDir = refract(-U.sun.xyz, normal, 0.75);

    var o: CausticOut;
    o.flatPos = xz + flatDir.xz * (depth / -flatDir.y);
    o.bentPos = xz + bentDir.xz * ((depth + water.r) / -bentDir.y);
    o.pos = vec4f(o.bentPos.x * U.params2.x, -o.bentPos.y * U.params2.x, 0.0, 1.0);
    return o;
}

@fragment
fn fs(in: CausticOut) -> @location(0) vec4f {
    // Ratio of the areas a patch of light covers before/after refraction
    let fx = dpdx(in.flatPos);
    let fy = dpdy(in.flatPos);
    let bx = dpdx(in.bentPos);
    let by = dpdy(in.bentPos);
    let flatArea = abs(fx.x * fy.y - fx.y * fy.x);
    let bentArea = abs(bx.x * by.y - bx.y * by.x);
    return vec4f(min(flatArea / max(bentArea, 1e-9), 5.0), 0.0, 0.0, 1.0);
}
)";

        // ---- Scene ----
        const std::string sceneCode = std::string(gpu::kFullscreenVS) + sceneDecl + R"(
@group(0) @binding(3) var causticTex: texture_2d<f32>;

const SUN_COLOR = vec3f(1.0, 0.95, 0.84);
const SKY_AMBIENT = vec3f(0.36, 0.45, 0.58);

struct Hit {
    t: f32,
    n: vec3f,
}

// Distance to where a ray starting inside an axis-aligned box leaves it,
// and the inward-facing normal of that wall.
fn boxExit(ro: vec3f, rd: vec3f, lo: vec3f, hi: vec3f) -> Hit {
    let d = select(rd, vec3f(1e-6), abs(rd) < vec3f(1e-6));
    let tt = (select(lo, hi, d > vec3f(0.0)) - ro) / d;
    var hit: Hit;
    if (tt.x < tt.y && tt.x < tt.z) {
        hit.t = tt.x;
        hit.n = vec3f(-sign(d.x), 0.0, 0.0);
    } else if (tt.y < tt.z) {
        hit.t = tt.y;
        hit.n = vec3f(0.0, -sign(d.y), 0.0);
    } else {
        hit.t = tt.z;
        hit.n = vec3f(0.0, 0.0, -sign(d.z));
    }
    return hit;
}

fn sky(rd: vec3f) -> vec3f {
    let up = max(rd.y, 0.0);
    var c = mix(vec3f(0.66, 0.80, 0.95), vec3f(0.10, 0.31, 0.72), pow(up, 0.5));
    let s = max(dot(rd, U.sun.xyz), 0.0);
    c += SUN_COLOR * (pow(s, 48.0) * 0.3 + pow(s, 2500.0) * 60.0);
    return c;
}

fn hash(p: vec2f) -> f32 {
    return fract(sin(dot(p, vec2f(127.1, 311.7))) * 43758.5453);
}

// Square tiles with grout lines. `footprint` is the pixel size in tile units;
// it widens the line edge and fades the pattern out before it can alias.
fn tiles(q: vec2f, footprint: f32, tileA: vec3f, tileB: vec3f, grout: vec3f) -> vec3f {
    let f = abs(fract(q) - 0.5);
    let edge = max(f.x, f.y);
    let w = clamp(footprint, 0.002, 0.5);
    var groutMix = smoothstep(0.48 - w, 0.48 + w, edge);
    let base = mix(tileA, tileB, hash(floor(q)));
    let fade = clamp(footprint * 2.5, 0.0, 1.0);
    groutMix = mix(groutMix, 0.08, fade);
    return mix(mix(base, (tileA + tileB) * 0.5, fade), grout, groutMix);
}

fn poolAlbedo(p: vec3f, n: vec3f, footprint: f32) -> vec3f {
    var q = p.xz;
    if (abs(n.x) > 0.5) { q = p.zy; } else if (abs(n.z) > 0.5) { q = p.xy; }
    return tiles(q * 5.0 + 0.5, footprint * 5.0,
                 vec3f(0.74, 0.89, 0.95), vec3f(0.83, 0.94, 0.97), vec3f(0.42, 0.55, 0.62));
}

// Sunlight reaching an underwater point, focused by the ripples above it
fn caustic(p: vec3f) -> f32 {
    let dir = U.sunInWater.xyz;
    let onFloor = p.xz + dir.xz * ((p.y + U.params.z) / -dir.y);
    let uv = onFloor * U.params2.x * 0.5 + 0.5;
    // Four bilinear taps on a rotated grid soften the facets of the refracted mesh
    let t = 1.0 / vec2f(textureDimensions(causticTex));
    return 0.25 * (textureSampleLevel(causticTex, linearSampler, uv + vec2f(0.4, 1.2) * t, 0.0).r +
                   textureSampleLevel(causticTex, linearSampler, uv + vec2f(-1.2, 0.4) * t, 0.0).r +
                   textureSampleLevel(causticTex, linearSampler, uv + vec2f(-0.4, -1.2) * t, 0.0).r +
                   textureSampleLevel(causticTex, linearSampler, uv + vec2f(1.2, -0.4) * t, 0.0).r);
}

// Colour seen along a ray travelling below the surface
fn underwater(ro: vec3f, rd: vec3f, footprint: f32) -> vec3f {
    let hit = boxExit(ro, rd, vec3f(-1.0, -U.params.z, -1.0), vec3f(1.0, 100.0, 1.0));
    let p = ro + rd * hit.t;
    let albedo = poolAlbedo(p, hit.n, footprint * (1.0 + hit.t) / max(abs(dot(rd, hit.n)), 0.15));

    let c = caustic(p);
    let focus = mix(1.0, c, U.params2.z) * smoothstep(0.0, 0.25, c);
    let direct = max(dot(hit.n, -U.sunInWater.xyz), 0.0) * focus;
    var color = albedo * (SKY_AMBIENT * 0.45 + SUN_COLOR * direct * 1.25);

    // Water absorbs red first: tint by the distance light travelled down and back
    let path = hit.t - p.y * 0.8;
    let absorb = exp(-vec3f(0.46, 0.09, 0.05) * path);
    return color * absorb + vec3f(0.01, 0.10, 0.13) * (1.0 - exp(-0.3 * path));
}

// Lit pool wall above the water line
fn wallAbove(p: vec3f, n: vec3f, footprint: f32) -> vec3f {
    let albedo = poolAlbedo(p, n, footprint);
    return albedo * (SKY_AMBIENT * 0.6 + SUN_COLOR * max(dot(n, U.sun.xyz), 0.0) * 1.3);
}

// Colour seen by a ray leaving the water surface upwards (reflections)
fn aboveWater(ro: vec3f, rd: vec3f, footprint: f32) -> vec3f {
    let hit = boxExit(ro, rd, vec3f(-1.0, -1.0, -1.0), vec3f(1.0, U.params.w, 1.0));
    if (hit.n.y < -0.5) { return sky(rd); }
    return wallAbove(ro + rd * hit.t, hit.n, footprint);
}

fn deck(p: vec3f, dist: f32, footprint: f32) -> vec3f {
    let edge = max(abs(p.x), abs(p.z)) - 1.0;
    var albedo: vec3f;
    if (edge < 0.16) {
        // Coping stones around the pool
        let along = select(p.x, p.z, abs(p.x) > abs(p.z));
        albedo = tiles(vec2f(along * 2.5, 0.25), footprint * 2.5,
                       vec3f(0.74, 0.71, 0.66), vec3f(0.80, 0.77, 0.72), vec3f(0.50, 0.48, 0.44));
        albedo *= smoothstep(0.0, 0.012, edge) * 0.25 + 0.75;
    } else {
        albedo = tiles(p.xz * 1.25, footprint * 1.25,
                       vec3f(0.40, 0.32, 0.25), vec3f(0.47, 0.38, 0.30), vec3f(0.22, 0.18, 0.15));
        albedo *= smoothstep(0.16, 0.2, edge) * 0.2 + 0.8;
    }
    let lit = albedo * (SKY_AMBIENT * 0.5 + SUN_COLOR * U.sun.y * 0.95);
    return mix(lit, vec3f(0.66, 0.80, 0.95), 1.0 - exp(-dist * 0.018));
}

fn tonemap(c: vec3f) -> vec3f {
    let x = c * 0.85;
    return clamp((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14), vec3f(0.0), vec3f(1.0));
}

@fragment
fn fs(in: VSOut) -> @location(0) vec4f {
    let ndc = vec2f(in.uv.x * 2.0 - 1.0, 1.0 - in.uv.y * 2.0);
    let ro = U.camPos.xyz;
    let rd = normalize(U.camForward.xyz + U.camRight.xyz * (ndc.x * U.params.x * U.params.y) +
                       U.camUp.xyz * (ndc.y * U.params.y));
    let rim = U.params.w;
    let pixel = U.params2.w;

    var color: vec3f;
    if (rd.y > -1e-4) {
        color = sky(rd);
    } else {
        // Where the ray crosses the plane of the pool's rim
        let tRim = (rim - ro.y) / rd.y;
        let pRim = ro + rd * tRim;
        if (max(abs(pRim.x), abs(pRim.z)) >= 1.0) {
            color = deck(pRim, tRim, tRim * pixel / -rd.y);
        } else {
            let tWater = -ro.y / rd.y;
            var pw = ro + rd * tWater;
            if (max(abs(pw.x), abs(pw.z)) >= 1.0) {
                // Inner wall between the rim and the water line
                let hit = boxExit(pRim, rd, vec3f(-1.0, -1.0, -1.0), vec3f(1.0, rim + 1.0, 1.0));
                color = wallAbove(pRim + rd * hit.t, hit.n, (tRim + hit.t) * pixel);
            } else {
                // Water surface: refine the hit against the height field
                var tHit = tWater;
                for (var i = 0; i < 2; i++) {
                    let h = textureSampleLevel(waterTex, linearSampler, pw.xz * 0.5 + 0.5, 0.0).r;
                    tHit = (h - ro.y) / rd.y;
                    pw = ro + rd * tHit;
                }
                pw = vec3f(clamp(pw.x, -0.999, 0.999), pw.y, clamp(pw.z, -0.999, 0.999));
                let water = textureSampleLevel(waterTex, linearSampler, pw.xz * 0.5 + 0.5, 0.0);
                let n = normalize(vec3f(-water.b, 1.0, -water.a));
                let footprint = tHit * pixel;

                var reflected = reflect(rd, n);
                reflected.y = abs(reflected.y) + 1e-3;
                let above = aboveWater(pw, normalize(reflected), footprint);
                let below = underwater(pw, refract(rd, n, 0.75), footprint);

                let fresnel = 0.02 + 0.98 * pow(1.0 - max(dot(-rd, n), 0.0), 5.0);
                color = mix(below, above, fresnel);
            }
        }
    }

    return vec4f(pow(tonemap(color), vec3f(1.0 / 2.2)), 1.0);
}
)";

        gpu::RenderPipelineOptions opts;
        opts.format = WGPUTextureFormat_RGBA16Float;
        simPipeline_ = gpu::renderPipeline(device, simCode, "Pool Waves", opts);

        opts.format = WGPUTextureFormat_R16Float;
        opts.blend = &gpu::kAdditiveBlend;
        causticPipeline_ = gpu::renderPipeline(device, causticCode, "Pool Caustics", opts);

        opts.format = window_->surfaceFormat();
        opts.blend = nullptr;
        scenePipeline_ = gpu::renderPipeline(device, sceneCode, "Pool Scene", opts);
    }
};
