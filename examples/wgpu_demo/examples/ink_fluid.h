#pragma once

#include "../example.h"
#include "../gpu_util.h"
#include <imgui.h>
#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

// Ink Fluid - real-time 2D incompressible Navier-Stokes ("stable fluids")
//
// Everything runs in fragment passes on small half-float textures:
//   1. advect velocity  (semi-Lagrangian, bilinear)
//   2. advect dye       (high resolution, carried by the low resolution flow)
//   3. splats           (instanced additive quads: emitters + mouse)
//   4. vorticity confinement
//   5. divergence
//   6. pressure         (Jacobi, warm-started from the previous frame)
//
// The usual "subtract pressure gradient" pass is folded into the advection
// passes (they sample velocity - grad(p) directly), which saves a full-screen
// pass and keeps the ping-pong parity of the velocity texture constant.
class InkFluidExample : public Example {
public:
    explicit InkFluidExample(mgfx::Context& ctx) : ctx_(ctx), window_(ctx.windows()[0]) {
        WGPUDevice device = ctx_.device();
        linearSampler_ = gpu::sampler(device, WGPUFilterMode_Linear);
        paramsBuffer_ = gpu::uniformBuffer(device, sizeof(Params));
        splatBuffer_ = gpu::uniformBuffer(device, sizeof(SplatBlock));
        createPipelines();
        createTargets();
    }

    ~InkFluidExample() override {
        releaseTargets();
        gpu::release(advectVelPipeline_);
        gpu::release(advectDyePipeline_);
        gpu::release(splatVelPipeline_);
        gpu::release(splatDyePipeline_);
        gpu::release(vorticityPipeline_);
        gpu::release(divergencePipeline_);
        gpu::release(pressurePipeline_);
        gpu::release(displayPipeline_);
        gpu::release(paramsBuffer_);
        gpu::release(splatBuffer_);
        gpu::release(linearSampler_);
    }

    const char* name() const override { return "Ink Fluid"; }

    const char* description() const override {
        return "2D Navier-Stokes fluid:\n"
               "- Semi-Lagrangian advection\n"
               "- Vorticity confinement\n"
               "- Warm-started Jacobi pressure solve\n"
               "- Hi-res dye on a low-res flow field\n"
               "Drag with the mouse to stir.";
    }

    void onUpdate(float deltaTime) override {
        dt_ = std::clamp(deltaTime, 1.0f / 240.0f, 1.0f / 30.0f);
    }

    void onRender(WGPURenderPassEncoder encoder) override {
        const auto pw = static_cast<uint32_t>(window_->pixelWidth());
        const auto ph = static_cast<uint32_t>(window_->pixelHeight());
        if (pw == 0 || ph == 0) return;
        if (pw != targetWidth_ || ph != targetHeight_) createTargets();

        if (!paused_) {
            time_ += dt_;
            simulate();
        } else {
            pendingSplats_.clear();
        }

        wgpuRenderPassEncoderSetPipeline(encoder, displayPipeline_);
        wgpuRenderPassEncoderSetBindGroup(encoder, 0, displayGroups_[dyeIndex_], 0, nullptr);
        wgpuRenderPassEncoderDraw(encoder, 3, 1, 0, 0);
    }

    void onImGui() override {
        ImGui::Checkbox("Paused", &paused_);
        ImGui::SameLine();
        if (ImGui::Button("Clear")) createTargets();
        ImGui::Checkbox("Auto emitters", &emitters_);
        ImGui::SliderFloat("Jet force", &jetForce_, 0.0f, 6000.0f);
        ImGui::SliderFloat("Vorticity", &vorticity_, 0.0f, 60.0f);
        ImGui::SliderFloat("Velocity fade", &velocityFade_, 0.0f, 2.0f);
        ImGui::SliderFloat("Dye fade", &dyeFade_, 0.0f, 2.0f);
        ImGui::SliderInt("Pressure iters", &pressureIterations_, 2, 60);
        ImGui::SliderFloat("Gloss", &gloss_, 0.0f, 2.0f);
        ImGui::Separator();
        ImGui::Text("Flow: %u x %u", velocity_[0].width, velocity_[0].height);
        ImGui::Text("Dye:  %u x %u", dye_[0].width, dye_[0].height);
    }

    bool onEvent(const mgfx::Event& event) override {
        switch (event.type) {
            case mgfx::Event::Type::MouseButtonDown:
                if (event.button.button == 1 && !ImGui::GetIO().WantCaptureMouse) {
                    dragging_ = true;
                    strokeHue_ = std::fmod(strokeHue_ + 0.31f, 1.0f);
                    return true;
                }
                break;
            case mgfx::Event::Type::MouseButtonUp:
                if (event.button.button == 1 && dragging_) {
                    dragging_ = false;
                    return true;
                }
                break;
            case mgfx::Event::Type::MouseMotion:
                if (dragging_) {
                    const float w = static_cast<float>(std::max(window_->width(), 1));
                    const float h = static_cast<float>(std::max(window_->height(), 1));
                    // Mouse delta in flow-grid cells; one frame of motion becomes a velocity impulse
                    const float cellsPerPixel = static_cast<float>(kFlowRes) / std::min(w, h);
                    float rgb[3];
                    hsvToRgb(strokeHue_, 0.9f, 1.0f, rgb);
                    addSplat(event.motion.x / w, event.motion.y / h,
                             event.motion.xrel * cellsPerPixel * 30.0f,
                             event.motion.yrel * cellsPerPixel * 30.0f,
                             rgb[0] * 0.35f, rgb[1] * 0.35f, rgb[2] * 0.35f, 0.03f * std::min(1.0f, w / h));
                    return true;
                }
                break;
            default:
                break;
        }
        return false;
    }

private:
    static constexpr uint32_t kFlowRes = 256;   // flow grid cells along the short axis
    static constexpr uint32_t kDyeRes = 1024;   // dye texels along the short axis
    static constexpr size_t kMaxSplats = 16;

    static constexpr WGPUTextureFormat kVelocityFormat = WGPUTextureFormat_RG16Float;
    static constexpr WGPUTextureFormat kScalarFormat = WGPUTextureFormat_R16Float;
    static constexpr WGPUTextureFormat kDyeFormat = WGPUTextureFormat_RGBA16Float;

    // Mirrors `Params` in the shaders (48 bytes)
    struct Params {
        float flowTexel[2];
        float dyeTexel[2];
        float dt;
        float velocityKeep;  // per-frame multiplier
        float dyeKeep;       // per-frame multiplier
        float vorticity;
        float aspect;
        float time;
        float gloss;
        float pad;
    };

    // Mirrors `Splat` (32 bytes) / `Splats` in the shaders
    struct Splat {
        float pos[2];     // uv
        float vel[2];     // flow cells / second added at the centre
        float color[3];   // dye added at the centre
        float radius;     // in units of the window height
    };
    struct SplatBlock {
        float aspect;
        float pad[3];
        Splat splats[kMaxSplats];
    };

    mgfx::Context& ctx_;
    mgfx::Window* window_;

    WGPUSampler linearSampler_ = nullptr;
    WGPUBuffer paramsBuffer_ = nullptr;
    WGPUBuffer splatBuffer_ = nullptr;

    WGPURenderPipeline advectVelPipeline_ = nullptr;
    WGPURenderPipeline advectDyePipeline_ = nullptr;
    WGPURenderPipeline splatVelPipeline_ = nullptr;
    WGPURenderPipeline splatDyePipeline_ = nullptr;
    WGPURenderPipeline vorticityPipeline_ = nullptr;
    WGPURenderPipeline divergencePipeline_ = nullptr;
    WGPURenderPipeline pressurePipeline_ = nullptr;
    WGPURenderPipeline displayPipeline_ = nullptr;

    // Resolution-dependent resources
    uint32_t targetWidth_ = 0;
    uint32_t targetHeight_ = 0;
    gpu::Texture velocity_[2];   // [0] = projected-on-read state, [1] = scratch
    gpu::Texture pressure_[2];
    gpu::Texture divergence_;
    gpu::Texture dye_[2];
    int dyeIndex_ = 0;           // dye texture holding the latest state

    WGPUBindGroup advectVelGroup_ = nullptr;
    WGPUBindGroup advectDyeGroups_[2] = {nullptr, nullptr};
    WGPUBindGroup splatVelGroup_ = nullptr;
    WGPUBindGroup splatDyeGroup_ = nullptr;
    WGPUBindGroup vorticityGroup_ = nullptr;
    WGPUBindGroup divergenceGroup_ = nullptr;
    WGPUBindGroup pressureGroups_[2] = {nullptr, nullptr};
    WGPUBindGroup displayGroups_[2] = {nullptr, nullptr};

    // State
    std::vector<Splat> pendingSplats_;
    float dt_ = 1.0f / 60.0f;
    float time_ = 0.0f;
    bool paused_ = false;
    bool emitters_ = true;
    bool dragging_ = false;
    float strokeHue_ = 0.0f;

    // Tunables
    float jetForce_ = 2600.0f;
    float vorticity_ = 10.0f;
    float velocityFade_ = 0.15f;
    float dyeFade_ = 0.6f;
    float gloss_ = 1.0f;
    int pressureIterations_ = 20;

    static void hsvToRgb(float h, float s, float v, float* rgb) {
        for (int i = 0; i < 3; i++) {
            const float k = std::fmod(5.0f - 2.0f * static_cast<float>(i) + h * 6.0f, 6.0f);
            const float f = std::clamp(std::min(k, 4.0f - k), 0.0f, 1.0f);
            rgb[i] = v - v * s * f;
        }
    }

    void addSplat(float u, float v, float vx, float vy, float r, float g, float b, float radius) {
        if (pendingSplats_.size() >= kMaxSplats) return;
        pendingSplats_.push_back({{u, v}, {vx, vy}, {r, g, b}, radius});
    }

    // ========== Simulation ==========

    void simulate() {
        const float aspect = static_cast<float>(targetWidth_) / static_cast<float>(targetHeight_);

        if (emitters_) {
            // Jets on a slowly rotating ring, aimed roughly at the centre.
            // Sized relative to the window's short side.
            const float unitX = aspect >= 1.0f ? 1.0f / aspect : 1.0f;   // short-side units -> uv
            const float unitY = aspect >= 1.0f ? 1.0f : aspect;
            const int count = 4;
            for (int i = 0; i < count; i++) {
                const float fi = static_cast<float>(i);
                const float angle = time_ * 0.21f + fi * 6.2831853f / static_cast<float>(count);
                const float aim = angle + 3.1415927f + 0.9f * std::sin(time_ * 0.63f + fi * 1.7f);
                const float ring = 0.33f + 0.05f * std::sin(time_ * 0.4f + fi);
                const float pulse = 0.75f + 0.25f * std::sin(time_ * 1.3f + fi * 2.1f);
                float rgb[3];
                hsvToRgb(std::fmod(time_ * 0.035f + fi * 0.27f, 1.0f), 0.9f, 1.0f, rgb);
                const float dye = 9.0f * dt_ * pulse;
                addSplat(0.5f + ring * std::cos(angle) * unitX, 0.5f + ring * std::sin(angle) * unitY,
                         std::cos(aim) * jetForce_ * pulse * dt_, std::sin(aim) * jetForce_ * pulse * dt_,
                         rgb[0] * dye, rgb[1] * dye, rgb[2] * dye, 0.028f * unitY);
            }
        }

        Params params = {};
        params.flowTexel[0] = 1.0f / static_cast<float>(velocity_[0].width);
        params.flowTexel[1] = 1.0f / static_cast<float>(velocity_[0].height);
        params.dyeTexel[0] = 1.0f / static_cast<float>(dye_[0].width);
        params.dyeTexel[1] = 1.0f / static_cast<float>(dye_[0].height);
        params.dt = dt_;
        params.velocityKeep = std::exp(-velocityFade_ * dt_);
        params.dyeKeep = std::exp(-dyeFade_ * dt_);
        params.vorticity = vorticity_;
        params.aspect = aspect;
        params.time = time_;
        params.gloss = gloss_;
        wgpuQueueWriteBuffer(ctx_.queue(), paramsBuffer_, 0, &params, sizeof(params));

        const auto splatCount = static_cast<uint32_t>(pendingSplats_.size());
        if (splatCount > 0) {
            SplatBlock block = {};
            block.aspect = aspect;
            std::copy(pendingSplats_.begin(), pendingSplats_.end(), block.splats);
            wgpuQueueWriteBuffer(ctx_.queue(), splatBuffer_, 0, &block, sizeof(block));
            pendingSplats_.clear();
        }

        const int src = dyeIndex_;
        const int dst = 1 - dyeIndex_;

        WGPUCommandEncoder encoder = wgpuDeviceCreateCommandEncoder(ctx_.device(), nullptr);

        // Advection (both read the projected field velocity[0] - grad(pressure[0]))
        gpu::fullscreenPass(encoder, velocity_[1].view, advectVelPipeline_, advectVelGroup_);
        gpu::fullscreenPass(encoder, dye_[dst].view, advectDyePipeline_, advectDyeGroups_[src]);

        // Forces and dye sources, blended additively onto the advected fields
        if (splatCount > 0) {
            WGPURenderPassEncoder pass = gpu::beginPass(encoder, velocity_[1].view, false);
            wgpuRenderPassEncoderSetPipeline(pass, splatVelPipeline_);
            wgpuRenderPassEncoderSetBindGroup(pass, 0, splatVelGroup_, 0, nullptr);
            wgpuRenderPassEncoderDraw(pass, 6, splatCount, 0, 0);
            gpu::endPass(pass);

            pass = gpu::beginPass(encoder, dye_[dst].view, false);
            wgpuRenderPassEncoderSetPipeline(pass, splatDyePipeline_);
            wgpuRenderPassEncoderSetBindGroup(pass, 0, splatDyeGroup_, 0, nullptr);
            wgpuRenderPassEncoderDraw(pass, 6, splatCount, 0, 0);
            gpu::endPass(pass);
        }

        // Vorticity confinement + wall boundary: velocity[1] -> velocity[0]
        gpu::fullscreenPass(encoder, velocity_[0].view, vorticityPipeline_, vorticityGroup_);

        // Pressure solve for velocity[0]; an even iteration count ends in pressure[0]
        gpu::fullscreenPass(encoder, divergence_.view, divergencePipeline_, divergenceGroup_);
        const int iterations = std::max(2, pressureIterations_ & ~1);
        for (int i = 0; i < iterations; i++) {
            gpu::fullscreenPass(encoder, pressure_[1 - (i & 1)].view, pressurePipeline_, pressureGroups_[i & 1]);
        }

        gpu::submit(ctx_.queue(), encoder);
        dyeIndex_ = dst;
    }

    // ========== Resources ==========

    void releaseTargets() {
        gpu::release(advectVelGroup_);
        gpu::release(splatVelGroup_);
        gpu::release(splatDyeGroup_);
        gpu::release(vorticityGroup_);
        gpu::release(divergenceGroup_);
        for (int i = 0; i < 2; i++) {
            gpu::release(advectDyeGroups_[i]);
            gpu::release(pressureGroups_[i]);
            gpu::release(displayGroups_[i]);
            velocity_[i].release();
            pressure_[i].release();
            dye_[i].release();
        }
        divergence_.release();
    }

    // (Re)creates all simulation textures at the current window aspect. New
    // textures are zero-initialised, so this also resets the simulation.
    void createTargets() {
        releaseTargets();
        WGPUDevice device = ctx_.device();

        targetWidth_ = static_cast<uint32_t>(std::max(window_->pixelWidth(), 1));
        targetHeight_ = static_cast<uint32_t>(std::max(window_->pixelHeight(), 1));
        const float aspect = static_cast<float>(targetWidth_) / static_cast<float>(targetHeight_);

        // Square cells: the short axis gets the nominal resolution
        auto dims = [aspect](uint32_t res, uint32_t& w, uint32_t& h) {
            if (aspect >= 1.0f) {
                w = static_cast<uint32_t>(std::lround(static_cast<float>(res) * aspect));
                h = res;
            } else {
                w = res;
                h = static_cast<uint32_t>(std::lround(static_cast<float>(res) / aspect));
            }
        };
        uint32_t fw = 0, fh = 0, dw = 0, dh = 0;
        dims(kFlowRes, fw, fh);
        dims(kDyeRes, dw, dh);

        for (int i = 0; i < 2; i++) {
            velocity_[i].create(device, fw, fh, kVelocityFormat);
            pressure_[i].create(device, fw, fh, kScalarFormat);
            dye_[i].create(device, dw, dh, kDyeFormat);
        }
        divergence_.create(device, fw, fh, kScalarFormat);
        dyeIndex_ = 0;

        using gpu::bind;
        advectVelGroup_ = gpu::bindGroup(device, advectVelPipeline_,
            {bind(0, paramsBuffer_), bind(1, velocity_[0].view), bind(2, pressure_[0].view), bind(3, linearSampler_)});
        splatVelGroup_ = gpu::bindGroup(device, splatVelPipeline_, {bind(0, splatBuffer_)});
        splatDyeGroup_ = gpu::bindGroup(device, splatDyePipeline_, {bind(0, splatBuffer_)});
        vorticityGroup_ = gpu::bindGroup(device, vorticityPipeline_,
            {bind(0, paramsBuffer_), bind(1, velocity_[1].view)});
        divergenceGroup_ = gpu::bindGroup(device, divergencePipeline_, {bind(1, velocity_[0].view)});
        for (int i = 0; i < 2; i++) {
            advectDyeGroups_[i] = gpu::bindGroup(device, advectDyePipeline_,
                {bind(0, paramsBuffer_), bind(1, velocity_[0].view), bind(2, pressure_[0].view),
                 bind(3, linearSampler_), bind(4, dye_[i].view)});
            pressureGroups_[i] = gpu::bindGroup(device, pressurePipeline_,
                {bind(1, pressure_[i].view), bind(2, divergence_.view)});
            displayGroups_[i] = gpu::bindGroup(device, displayPipeline_,
                {bind(0, paramsBuffer_), bind(1, dye_[i].view), bind(3, linearSampler_)});
        }
    }

    void createPipelines() {
        WGPUDevice device = ctx_.device();

        const std::string paramsDecl = R"(
struct Params {
    flowTexel: vec2f,
    dyeTexel: vec2f,
    dt: f32,
    velocityKeep: f32,
    dyeKeep: f32,
    vorticity: f32,
    aspect: f32,
    time: f32,
    gloss: f32,
}
@group(0) @binding(0) var<uniform> P: Params;
)";

        // Divergence-free velocity, evaluated on the fly as v - grad(p).
        // Velocities are in flow-grid cells per second, in texture space (y down).
        const std::string projectedDecl = R"(
@group(0) @binding(1) var velocityTex: texture_2d<f32>;
@group(0) @binding(2) var pressureTex: texture_2d<f32>;
@group(0) @binding(3) var linearSampler: sampler;

fn projected(uv: vec2f) -> vec2f {
    let t = P.flowTexel;
    let v = textureSampleLevel(velocityTex, linearSampler, uv, 0.0).xy;
    let pl = textureSampleLevel(pressureTex, linearSampler, uv - vec2f(t.x, 0.0), 0.0).x;
    let pr = textureSampleLevel(pressureTex, linearSampler, uv + vec2f(t.x, 0.0), 0.0).x;
    let pt = textureSampleLevel(pressureTex, linearSampler, uv - vec2f(0.0, t.y), 0.0).x;
    let pb = textureSampleLevel(pressureTex, linearSampler, uv + vec2f(0.0, t.y), 0.0).x;
    return v - 0.5 * vec2f(pr - pl, pb - pt);
}
)";

        const std::string advectVelCode = std::string(gpu::kFullscreenVS) + paramsDecl + projectedDecl + R"(
@fragment
fn fs(in: VSOut) -> @location(0) vec4f {
    let origin = in.uv - P.dt * projected(in.uv) * P.flowTexel;
    return vec4f(projected(origin) * P.velocityKeep, 0.0, 1.0);
}
)";

        const std::string advectDyeCode = std::string(gpu::kFullscreenVS) + paramsDecl + projectedDecl + R"(
@group(0) @binding(4) var dyeTex: texture_2d<f32>;

@fragment
fn fs(in: VSOut) -> @location(0) vec4f {
    let origin = in.uv - P.dt * projected(in.uv) * P.flowTexel;
    return textureSampleLevel(dyeTex, linearSampler, origin, 0.0) * P.dyeKeep;
}
)";

        // Instanced gaussian splats; the quad only covers the gaussian's footprint
        const std::string splatCode = R"(
struct Splat {
    pos: vec2f,
    vel: vec2f,
    color: vec3f,
    radius: f32,
}
struct Splats {
    aspect: f32,
    splats: array<Splat, 16>,
}
@group(0) @binding(0) var<uniform> S: Splats;

struct SplatOut {
    @builtin(position) pos: vec4f,
    @location(0) local: vec2f,
    @location(1) @interpolate(flat) index: u32,
}

@vertex
fn vs(@builtin(vertex_index) vi: u32, @builtin(instance_index) ii: u32) -> SplatOut {
    var corners = array<vec2f, 6>(
        vec2f(-1.0, -1.0), vec2f(1.0, -1.0), vec2f(1.0, 1.0),
        vec2f(-1.0, -1.0), vec2f(1.0, 1.0), vec2f(-1.0, 1.0));
    let extent = 2.6;  // gaussian is ~0.1% at the quad edge
    let local = corners[vi] * extent;
    let s = S.splats[ii];
    let uv = s.pos + local * s.radius * vec2f(1.0 / S.aspect, 1.0);
    var o: SplatOut;
    o.pos = vec4f(uv.x * 2.0 - 1.0, 1.0 - uv.y * 2.0, 0.0, 1.0);
    o.local = local;
    o.index = ii;
    return o;
}

@fragment
fn fsVelocity(in: SplatOut) -> @location(0) vec4f {
    return vec4f(S.splats[in.index].vel * exp(-dot(in.local, in.local)), 0.0, 0.0);
}

@fragment
fn fsDye(in: SplatOut) -> @location(0) vec4f {
    return vec4f(S.splats[in.index].color * exp(-dot(in.local, in.local)), 0.0);
}
)";

        const std::string vorticityCode = std::string(gpu::kFullscreenVS) + paramsDecl + R"(
@group(0) @binding(1) var velocityTex: texture_2d<f32>;

fn vel(p: vec2i) -> vec2f {
    let hi = vec2i(textureDimensions(velocityTex)) - 1;
    return textureLoad(velocityTex, clamp(p, vec2i(0), hi), 0).xy;
}

fn curl(p: vec2i) -> f32 {
    return 0.5 * ((vel(p + vec2i(1, 0)).y - vel(p - vec2i(1, 0)).y) -
                  (vel(p + vec2i(0, 1)).x - vel(p - vec2i(0, 1)).x));
}

@fragment
fn fs(in: VSOut) -> @location(0) vec4f {
    let p = vec2i(in.pos.xy);
    let hi = vec2i(textureDimensions(velocityTex)) - 1;
    var v = vel(p);

    // Push velocity back into vortices that numerical diffusion smeared out:
    // f = eps * (N x w), N = grad|w| / |grad|w||
    let w = curl(p);
    let n = 0.5 * vec2f(abs(curl(p + vec2i(1, 0))) - abs(curl(p - vec2i(1, 0))),
                        abs(curl(p + vec2i(0, 1))) - abs(curl(p - vec2i(0, 1))));
    v += P.vorticity * P.dt * w * vec2f(n.y, -n.x) / (length(n) + 1e-4);

    // Solid walls: no flow through the border
    if (p.x == 0 || p.x == hi.x) { v.x = 0.0; }
    if (p.y == 0 || p.y == hi.y) { v.y = 0.0; }
    return vec4f(v, 0.0, 1.0);
}
)";

        const std::string divergenceCode = std::string(gpu::kFullscreenVS) + R"(
@group(0) @binding(1) var velocityTex: texture_2d<f32>;

fn vel(p: vec2i) -> vec2f {
    let hi = vec2i(textureDimensions(velocityTex)) - 1;
    return textureLoad(velocityTex, clamp(p, vec2i(0), hi), 0).xy;
}

@fragment
fn fs(in: VSOut) -> @location(0) vec4f {
    let p = vec2i(in.pos.xy);
    let d = 0.5 * (vel(p + vec2i(1, 0)).x - vel(p - vec2i(1, 0)).x +
                   vel(p + vec2i(0, 1)).y - vel(p - vec2i(0, 1)).y);
    return vec4f(d, 0.0, 0.0, 1.0);
}
)";

        const std::string pressureCode = std::string(gpu::kFullscreenVS) + R"(
@group(0) @binding(1) var pressureTex: texture_2d<f32>;
@group(0) @binding(2) var divergenceTex: texture_2d<f32>;

fn prs(p: vec2i) -> f32 {
    let hi = vec2i(textureDimensions(pressureTex)) - 1;
    return textureLoad(pressureTex, clamp(p, vec2i(0), hi), 0).x;
}

@fragment
fn fs(in: VSOut) -> @location(0) vec4f {
    let p = vec2i(in.pos.xy);
    let sum = prs(p - vec2i(1, 0)) + prs(p + vec2i(1, 0)) + prs(p - vec2i(0, 1)) + prs(p + vec2i(0, 1));
    return vec4f(0.25 * (sum - textureLoad(divergenceTex, p, 0).x), 0.0, 0.0, 1.0);
}
)";

        // Shades the dye like a glossy, slightly raised film of ink
        const std::string displayCode = std::string(gpu::kFullscreenVS) + paramsDecl + R"(
@group(0) @binding(1) var dyeTex: texture_2d<f32>;
@group(0) @binding(3) var linearSampler: sampler;

fn dye(uv: vec2f) -> vec3f {
    return textureSampleLevel(dyeTex, linearSampler, uv, 0.0).rgb;
}

fn amount(uv: vec2f) -> f32 {
    return length(dye(uv));
}

@fragment
fn fs(in: VSOut) -> @location(0) vec4f {
    let c = dye(in.uv);
    let a = length(c);

    // Treat dye density as a height field for lighting
    let t = P.dyeTexel * 2.5;
    let gx = amount(in.uv + vec2f(t.x, 0.0)) - amount(in.uv - vec2f(t.x, 0.0));
    let gy = amount(in.uv + vec2f(0.0, t.y)) - amount(in.uv - vec2f(0.0, t.y));
    let n = normalize(vec3f(-gx, -gy, 0.22));
    let l = normalize(vec3f(-0.45, -0.6, 0.66));
    let h = normalize(l + vec3f(0.0, 0.0, 1.0));
    let diffuse = mix(1.0, 0.45 + 0.75 * max(dot(n, l), 0.0), min(P.gloss, 1.0));
    let specular = pow(max(dot(n, h), 0.0), 48.0) * smoothstep(0.05, 0.6, a) * 0.5 * P.gloss;

    // Saturating exposure keeps hues intact where dye piles up
    var color = (vec3f(1.0) - exp(-c * 2.2)) * diffuse + vec3f(specular);

    // Deep blue backdrop showing through thin ink, plus a soft vignette
    let q = in.uv - 0.5;
    let backdrop = mix(vec3f(0.035, 0.045, 0.085), vec3f(0.008, 0.009, 0.02), smoothstep(0.0, 0.75, length(q)));
    color += backdrop * exp(-a * 3.0);
    color *= 1.0 - 0.35 * dot(q, q);

    return vec4f(pow(max(color, vec3f(0.0)), vec3f(1.0 / 2.2)), 1.0);
}
)";

        gpu::RenderPipelineOptions opts;
        opts.format = kVelocityFormat;
        advectVelPipeline_ = gpu::renderPipeline(device, advectVelCode, "Ink Advect Velocity", opts);
        vorticityPipeline_ = gpu::renderPipeline(device, vorticityCode, "Ink Vorticity", opts);

        opts.format = kDyeFormat;
        advectDyePipeline_ = gpu::renderPipeline(device, advectDyeCode, "Ink Advect Dye", opts);

        opts.format = kScalarFormat;
        divergencePipeline_ = gpu::renderPipeline(device, divergenceCode, "Ink Divergence", opts);
        pressurePipeline_ = gpu::renderPipeline(device, pressureCode, "Ink Pressure", opts);

        opts.format = window_->surfaceFormat();
        displayPipeline_ = gpu::renderPipeline(device, displayCode, "Ink Display", opts);

        WGPUShaderModule splatModule = gpu::shader(device, splatCode, "Ink Splat");
        gpu::RenderPipelineOptions splatOpts;
        splatOpts.blend = &gpu::kAdditiveBlend;
        splatOpts.format = kVelocityFormat;
        splatOpts.fs = "fsVelocity";
        splatVelPipeline_ = gpu::renderPipeline(device, splatModule, splatOpts);
        splatOpts.format = kDyeFormat;
        splatOpts.fs = "fsDye";
        splatDyePipeline_ = gpu::renderPipeline(device, splatModule, splatOpts);
        wgpuShaderModuleRelease(splatModule);
    }
};
