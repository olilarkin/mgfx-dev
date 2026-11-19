#pragma once

#include "../example.h"
#include "../gpu_util.h"
#include "../orbit_controls.h"
#include <imgui.h>
#include <algorithm>
#include <cmath>
#include <random>
#include <string>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

// Particle Liquid - 3D MLS-MPM fluid with screen-space surface rendering
//
// Simulation (compute, per substep):
//   clear grid -> P2G (mass + momentum) -> P2G (pressure + viscosity)
//   -> grid update (gravity, walls) -> G2P (velocity, affine field, advect)
// Particles scatter to the grid in parallel using fixed-point atomics, so
// there is no neighbour search and no sorting: cost is linear in particles.
//
// Rendering (no meshing):
//   1. Sphere impostors write view-space depth + particle speed (RG32F)
//      with a depth test.
//   2. Sphere impostors accumulate thickness additively at half resolution.
//   3. A separable bilateral blur fuses the spheres into a smooth surface.
//   4. The composite pass rebuilds normals from depth and shades the liquid:
//      Fresnel reflection, refraction of the analytic backdrop, Beer-Lambert
//      absorption by thickness, and whitewater where the liquid moves fast.
class ParticleLiquidExample : public Example {
public:
    explicit ParticleLiquidExample(mgfx::Context& ctx) : ctx_(ctx), window_(ctx.windows()[0]) {
        WGPUDevice device = ctx_.device();

        orbit_.setTarget(glm::vec3(static_cast<float>(kGridX) * 0.5f, static_cast<float>(kGridY) * 0.27f,
                                   static_cast<float>(kGridZ) * 0.5f));
        orbit_.setDistanceLimits(25.0f, 220.0f);
        orbit_.setPitchLimits(0.04f, 1.5f);
        orbit_.setDistance(80.0f);
        orbit_.setYaw(0.5f);
        orbit_.setPitch(0.24f);

        linearSampler_ = gpu::sampler(device, WGPUFilterMode_Linear);
        simBuffer_ = gpu::uniformBuffer(device, sizeof(SimParams));
        viewBuffer_ = gpu::uniformBuffer(device, sizeof(ViewParams));
        filterBuffers_[0] = gpu::uniformBuffer(device, sizeof(FilterParams));
        filterBuffers_[1] = gpu::uniformBuffer(device, sizeof(FilterParams));
        particleBuffer_ = gpu::buffer(device, kMaxParticles * sizeof(Particle),
                                      WGPUBufferUsage_Storage | WGPUBufferUsage_CopyDst);
        cellBuffer_ = gpu::buffer(device, kCellCount * 16, WGPUBufferUsage_Storage);

        createPipelines();

        using gpu::bind;
        clearGroup_ = gpu::bindGroup(device, clearPipeline_, {bind(0, cellBuffer_)});
        p2gMassGroup_ = gpu::bindGroup(device, p2gMassPipeline_,
            {bind(0, simBuffer_), bind(1, particleBuffer_), bind(2, cellBuffer_)});
        p2gStressGroup_ = gpu::bindGroup(device, p2gStressPipeline_,
            {bind(0, simBuffer_), bind(1, particleBuffer_), bind(2, cellBuffer_)});
        gridGroup_ = gpu::bindGroup(device, gridPipeline_, {bind(0, simBuffer_), bind(1, cellBuffer_)});
        g2pGroup_ = gpu::bindGroup(device, g2pPipeline_,
            {bind(0, simBuffer_), bind(1, particleBuffer_), bind(2, cellBuffer_)});
        depthGroup_ = gpu::bindGroup(device, depthPipeline_, {bind(0, viewBuffer_), bind(1, particleBuffer_)});
        thicknessGroup_ = gpu::bindGroup(device, thicknessPipeline_,
            {bind(0, viewBuffer_), bind(1, particleBuffer_)});

        // The surface is smooth, so on HiDPI displays it can be built at half
        // resolution: 4x fewer pixels to fill, and half the blur taps
        halfRes_ = window_->displayScale() >= 1.5f;

        resetParticles();
        createTargets();
    }

    ~ParticleLiquidExample() override {
        releaseTargets();
        gpu::release(clearGroup_);
        gpu::release(p2gMassGroup_);
        gpu::release(p2gStressGroup_);
        gpu::release(gridGroup_);
        gpu::release(g2pGroup_);
        gpu::release(depthGroup_);
        gpu::release(thicknessGroup_);
        gpu::release(clearPipeline_);
        gpu::release(p2gMassPipeline_);
        gpu::release(p2gStressPipeline_);
        gpu::release(gridPipeline_);
        gpu::release(g2pPipeline_);
        gpu::release(depthPipeline_);
        gpu::release(thicknessPipeline_);
        gpu::release(filterPipeline_);
        gpu::release(compositePipeline_);
        gpu::release(particleBuffer_);
        gpu::release(cellBuffer_);
        gpu::release(simBuffer_);
        gpu::release(viewBuffer_);
        gpu::release(filterBuffers_[0]);
        gpu::release(filterBuffers_[1]);
        gpu::release(linearSampler_);
    }

    const char* name() const override { return "Particle Liquid"; }

    const char* description() const override {
        return "3D MLS-MPM liquid:\n"
               "- Compute-shader particle/grid transfers\n"
               "- Lock-free scatter with atomics\n"
               "- Screen-space surface: depth blur,\n"
               "  refraction, absorption, Fresnel\n"
               "Move the mouse through the water to stir,\n"
               "drag to orbit, scroll to zoom.";
    }

    void onUpdate(float deltaTime) override {
        const float dt = std::min(deltaTime, 0.1f);
        time_ += dt;
        if (!paused_) stepAccum_ += dt * kStepsPerSecond;
    }

    void onRender(WGPURenderPassEncoder encoder) override {
        const auto pw = static_cast<uint32_t>(std::max(window_->pixelWidth(), 0));
        const auto ph = static_cast<uint32_t>(std::max(window_->pixelHeight(), 0));
        if (pw == 0 || ph == 0) return;
        if (pw != targetWidth_ || ph != targetHeight_ || halfRes_ != targetHalfRes_) createTargets();

        const int steps = std::min(static_cast<int>(stepAccum_), 4);
        stepAccum_ -= static_cast<float>(static_cast<int>(stepAccum_));

        writeSimUniforms(steps);
        writeViewUniforms();

        WGPUDevice device = ctx_.device();
        WGPUCommandEncoder commands = wgpuDeviceCreateCommandEncoder(device, nullptr);

        // ---- Simulation ----
        if (steps > 0) {
            const uint32_t particleGroups = (particleCount_ + 63) / 64;
            const uint32_t cellGroups = (kCellCount + 63) / 64;
            WGPUComputePassEncoder pass = wgpuCommandEncoderBeginComputePass(commands, nullptr);
            for (int i = 0; i < steps; i++) {
                dispatch(pass, clearPipeline_, clearGroup_, cellGroups);
                dispatch(pass, p2gMassPipeline_, p2gMassGroup_, particleGroups);
                dispatch(pass, p2gStressPipeline_, p2gStressGroup_, particleGroups);
                dispatch(pass, gridPipeline_, gridGroup_, cellGroups);
                dispatch(pass, g2pPipeline_, g2pGroup_, particleGroups);
            }
            wgpuComputePassEncoderEnd(pass);
            wgpuComputePassEncoderRelease(pass);
        }

        // ---- Surface buffers ----
        WGPURenderPassEncoder pass = gpu::beginPass(commands, depthRaw_.view, true, {1e6, 0.0, 0.0, 0.0},
                                                    depthBuffer_.view);
        wgpuRenderPassEncoderSetPipeline(pass, depthPipeline_);
        wgpuRenderPassEncoderSetBindGroup(pass, 0, depthGroup_, 0, nullptr);
        wgpuRenderPassEncoderDraw(pass, 6, particleCount_, 0, 0);
        gpu::endPass(pass);

        pass = gpu::beginPass(commands, thickness_.view, true);
        wgpuRenderPassEncoderSetPipeline(pass, thicknessPipeline_);
        wgpuRenderPassEncoderSetBindGroup(pass, 0, thicknessGroup_, 0, nullptr);
        wgpuRenderPassEncoderDraw(pass, 6, particleCount_, 0, 0);
        gpu::endPass(pass);

        // Separable bilateral blur: raw -> scratch -> smooth (-> scratch -> smooth ...)
        for (int i = 0; i < smoothIterations_; i++) {
            gpu::fullscreenPass(commands, depthScratch_.view, filterPipeline_, filterGroups_[i == 0 ? 0 : 2]);
            gpu::fullscreenPass(commands, depthSmooth_.view, filterPipeline_, filterGroups_[1]);
        }

        gpu::submit(ctx_.queue(), commands);

        // ---- Composite into the window ----
        wgpuRenderPassEncoderSetPipeline(encoder, compositePipeline_);
        wgpuRenderPassEncoderSetBindGroup(encoder, 0, compositeGroups_[smoothIterations_ > 0 ? 1 : 0], 0, nullptr);
        wgpuRenderPassEncoderDraw(encoder, 3, 1, 0, 0);
    }

    void onImGui() override {
        ImGui::Checkbox("Paused", &paused_);
        ImGui::SameLine();
        if (ImGui::Button("Reset")) resetParticles();

        const char* counts[] = {"50k", "100k", "200k"};
        const uint32_t countValues[] = {50000, 100000, 200000};
        int countIndex = requestedCount_ <= 50000 ? 0 : (requestedCount_ <= 100000 ? 1 : 2);
        if (ImGui::Combo("Particles", &countIndex, counts, 3)) {
            requestedCount_ = countValues[countIndex];
            resetParticles();
        }

        ImGui::SeparatorText("Simulation");
        ImGui::SliderFloat("Wave height", &waveAmplitude_, 0.0f, 26.0f);
        ImGui::SliderFloat("Wave period", &wavePeriod_, 1.5f, 8.0f, "%.1f s");
        ImGui::SliderFloat("Gravity", &gravity_, 0.05f, 0.6f);
        ImGui::SliderFloat("Stiffness", &stiffness_, 0.5f, 8.0f);
        ImGui::SliderFloat("Viscosity", &viscosity_, 0.0f, 1.0f);

        ImGui::SeparatorText("Rendering");
        ImGui::SliderFloat("Particle size", &sphereRadius_, 0.5f, 1.5f);
        ImGui::SliderFloat("Smoothing", &smoothRadius_, 0.5f, 5.0f);
        ImGui::SliderInt("Smooth passes", &smoothIterations_, 0, 3);
        ImGui::Checkbox("Half-res surface", &halfRes_);
        ImGui::SliderFloat("Absorption", &absorption_, 0.0f, 3.0f);
        ImGui::ColorEdit3("Water colour", waterColor_);
    }

    bool onEvent(const mgfx::Event& event) override {
        const bool uiHasMouse = ImGui::GetIO().WantCaptureMouse;
        if (event.type == mgfx::Event::Type::MouseButtonDown && uiHasMouse) return false;
        if (event.type == mgfx::Event::Type::MouseWheel && uiHasMouse) return false;

        // Hovering (no button held) stirs the liquid along the mouse ray
        if (event.type == mgfx::Event::Type::MouseMotion && !orbit_.isInteracting() && !uiHasMouse) {
            mouseX_ = event.motion.x;
            mouseY_ = event.motion.y;
            mouseDX_ += event.motion.xrel;
            mouseDY_ += event.motion.yrel;
            return true;
        }
        return orbit_.onEvent(event);
    }

private:
    // Simulation grid (cells); the liquid is confined to a box inside it
    static constexpr uint32_t kGridX = 64;
    static constexpr uint32_t kGridY = 48;
    static constexpr uint32_t kGridZ = 32;
    static constexpr uint32_t kCellCount = kGridX * kGridY * kGridZ;
    static constexpr uint32_t kMaxParticles = 200000;
    static constexpr float kWallMargin = 2.0f;        // keeps the 3x3x3 kernel inside the grid
    static constexpr float kSpacing = 0.6f;           // initial particle spacing in cells
    static constexpr float kSimDt = 0.2f;
    static constexpr float kStepsPerSecond = 120.0f;
    static constexpr float kTanHalfFov = 0.41421356f; // 45 degree vertical field of view
    static constexpr WGPUTextureFormat kSurfaceFormat = WGPUTextureFormat_RG32Float;   // depth, speed

    // Mirrors `Particle` in the shaders (80 bytes)
    struct Particle {
        float pos[3];
        float pad0;
        float vel[3];
        float pad1;
        float affine[12];   // mat3x3f: APIC velocity gradient
    };

    // Mirrors `Sim` in the shaders (128 bytes)
    struct SimParams {
        float grid[4];        // size xyz, particle count
        float boxMin[4];      // xyz, w = velocity of the moving wall
        float boxMax[4];      // xyz (x is the moving wall)
        float fluid[4];       // dt, gravity, stiffness, rest density
        float fluid2[4];      // viscosity
        float rayOrigin[4];   // xyz, w = stir radius (0 = off)
        float rayDir[4];
        float push[4];        // velocity added to stirred particles
    };

    // Mirrors `View` in the shaders (288 bytes)
    struct ViewParams {
        float view[16];
        float proj[16];
        float camPos[4];
        float camRight[4];
        float camUp[4];
        float camForward[4];
        float sun[4];
        float params[4];      // aspect, tan(fov/2), sphere radius, thickness per unit chord
        float boxMin[4];      // tank min, w = angle subtended by a pixel
        float boxMax[4];      // tank max (x = moving wall), w = x of the fixed end of the tank
        float screen[4];      // surface buffer width, height; time; absorption
        float tint[4];        // absorption colour
    };

    // Mirrors `Filter` in the shader (24 bytes)
    struct FilterParams {
        float dir[2];
        float radiusPixels;   // blur radius in pixels at depth 1
        float depthSigma;
        float maxRadius;
        float pad;
    };

    mgfx::Context& ctx_;
    mgfx::Window* window_;
    OrbitControls orbit_;

    WGPUSampler linearSampler_ = nullptr;
    WGPUBuffer simBuffer_ = nullptr;
    WGPUBuffer viewBuffer_ = nullptr;
    WGPUBuffer filterBuffers_[2] = {nullptr, nullptr};   // horizontal, vertical
    WGPUBuffer particleBuffer_ = nullptr;
    WGPUBuffer cellBuffer_ = nullptr;

    WGPUComputePipeline clearPipeline_ = nullptr;
    WGPUComputePipeline p2gMassPipeline_ = nullptr;
    WGPUComputePipeline p2gStressPipeline_ = nullptr;
    WGPUComputePipeline gridPipeline_ = nullptr;
    WGPUComputePipeline g2pPipeline_ = nullptr;
    WGPURenderPipeline depthPipeline_ = nullptr;
    WGPURenderPipeline thicknessPipeline_ = nullptr;
    WGPURenderPipeline filterPipeline_ = nullptr;
    WGPURenderPipeline compositePipeline_ = nullptr;

    WGPUBindGroup clearGroup_ = nullptr;
    WGPUBindGroup p2gMassGroup_ = nullptr;
    WGPUBindGroup p2gStressGroup_ = nullptr;
    WGPUBindGroup gridGroup_ = nullptr;
    WGPUBindGroup g2pGroup_ = nullptr;
    WGPUBindGroup depthGroup_ = nullptr;
    WGPUBindGroup thicknessGroup_ = nullptr;

    // Surface buffers (window-sized, or half that on HiDPI displays)
    uint32_t targetWidth_ = 0;
    uint32_t targetHeight_ = 0;
    bool targetHalfRes_ = false;
    gpu::Texture depthRaw_;       // r = view-space depth of the nearest sphere, g = its speed
    gpu::Texture depthScratch_;
    gpu::Texture depthSmooth_;
    gpu::Texture depthBuffer_;
    gpu::Texture thickness_;      // half the resolution of the depth buffers
    WGPUBindGroup filterGroups_[3] = {nullptr, nullptr, nullptr};   // H(raw), V(scratch), H(smooth)
    WGPUBindGroup compositeGroups_[2] = {nullptr, nullptr};         // raw depth, smoothed depth

    // State
    uint32_t particleCount_ = 0;
    uint32_t requestedCount_ = 100000;
    float time_ = 0.0f;
    float stepAccum_ = 0.0f;
    float wavePhase_ = 0.0f;
    float wallX_ = 0.0f;          // current position of the moving wall
    bool paused_ = false;
    float mouseX_ = 0.0f;
    float mouseY_ = 0.0f;
    float mouseDX_ = 0.0f;
    float mouseDY_ = 0.0f;

    // Tunables
    float waveAmplitude_ = 16.0f;
    float wavePeriod_ = 3.6f;
    float gravity_ = 0.3f;
    float stiffness_ = 3.0f;
    float restDensity_ = 4.0f;
    float viscosity_ = 0.1f;
    float sphereRadius_ = 0.95f;
    float smoothRadius_ = 3.0f;
    int smoothIterations_ = 2;
    bool halfRes_ = false;
    float absorption_ = 1.0f;
    float waterColor_[3] = {0.16f, 0.62f, 0.86f};

    static void dispatch(WGPUComputePassEncoder pass, WGPUComputePipeline pipeline, WGPUBindGroup group,
                         uint32_t groups) {
        wgpuComputePassEncoderSetPipeline(pass, pipeline);
        wgpuComputePassEncoderSetBindGroup(pass, 0, group, 0, nullptr);
        wgpuComputePassEncoderDispatchWorkgroups(pass, groups, 1, 1);
    }

    // Fills a block at one end of the tank (a dam break)
    void resetParticles() {
        const float lo = kWallMargin + 1.0f;
        const auto nz = static_cast<uint32_t>((static_cast<float>(kGridZ) - 2.0f * lo) / kSpacing);
        const uint32_t ny = std::min<uint32_t>(44, std::max<uint32_t>(1, requestedCount_ / (nz * 30)));
        const uint32_t nx = (requestedCount_ + ny * nz - 1) / (ny * nz);

        std::vector<Particle> particles;
        particles.reserve(requestedCount_);
        std::mt19937 rng(1234);
        std::uniform_real_distribution<float> jitter(-0.12f, 0.12f);
        for (uint32_t x = 0; x < nx && particles.size() < requestedCount_; x++) {
            for (uint32_t y = 0; y < ny && particles.size() < requestedCount_; y++) {
                for (uint32_t z = 0; z < nz && particles.size() < requestedCount_; z++) {
                    Particle p = {};
                    p.pos[0] = lo + (static_cast<float>(x) + 0.5f) * kSpacing + jitter(rng);
                    p.pos[1] = lo + (static_cast<float>(y) + 0.5f) * kSpacing + jitter(rng);
                    p.pos[2] = lo + (static_cast<float>(z) + 0.5f) * kSpacing + jitter(rng);
                    particles.push_back(p);
                }
            }
        }
        particleCount_ = static_cast<uint32_t>(particles.size());
        wgpuQueueWriteBuffer(ctx_.queue(), particleBuffer_, 0, particles.data(),
                             particles.size() * sizeof(Particle));
        wavePhase_ = 0.0f;
    }

    void writeSimUniforms(int steps) {
        // The +x wall sweeps back and forth to keep waves rolling
        const float omega = 6.2831853f / (wavePeriod_ * kStepsPerSecond * kSimDt);   // per unit sim time
        wavePhase_ += omega * kSimDt * static_cast<float>(steps);
        const float wallX = static_cast<float>(kGridX) - kWallMargin - waveAmplitude_ * (0.5f - 0.5f * std::cos(wavePhase_));
        const float wallVelocity = -waveAmplitude_ * 0.5f * std::sin(wavePhase_) * omega;

        SimParams sim = {};
        sim.grid[0] = static_cast<float>(kGridX);
        sim.grid[1] = static_cast<float>(kGridY);
        sim.grid[2] = static_cast<float>(kGridZ);
        sim.grid[3] = static_cast<float>(particleCount_);
        sim.boxMin[0] = sim.boxMin[1] = sim.boxMin[2] = kWallMargin;
        sim.boxMin[3] = wallVelocity;
        sim.boxMax[0] = wallX;
        sim.boxMax[1] = static_cast<float>(kGridY) - kWallMargin;
        sim.boxMax[2] = static_cast<float>(kGridZ) - kWallMargin;
        sim.fluid[0] = kSimDt;
        sim.fluid[1] = gravity_;
        sim.fluid[2] = stiffness_;
        sim.fluid[3] = restDensity_;
        sim.fluid2[0] = viscosity_;

        // Stir along the mouse ray when the mouse moved this frame
        if (mouseDX_ != 0.0f || mouseDY_ != 0.0f) {
            const float w = static_cast<float>(std::max(window_->width(), 1));
            const float h = static_cast<float>(std::max(window_->height(), 1));
            const glm::mat4 invView = glm::inverse(orbit_.getViewMatrix());
            const glm::vec3 right(invView[0]), up(invView[1]), forward(-invView[2]), eye(invView[3]);
            const float nx = (mouseX_ / w * 2.0f - 1.0f) * (w / h) * kTanHalfFov;
            const float ny = (1.0f - mouseY_ / h * 2.0f) * kTanHalfFov;
            const glm::vec3 dir = glm::normalize(forward + right * nx + up * ny);
            // Mouse motion in world units at the orbit target's distance
            const float unitsPerPixel = 2.0f * kTanHalfFov * orbit_.distance() / h;
            glm::vec3 push = (right * mouseDX_ - up * mouseDY_) * unitsPerPixel * 0.2f;
            const float len = glm::length(push);
            if (len > 2.5f) push *= 2.5f / len;
            sim.rayOrigin[0] = eye.x;
            sim.rayOrigin[1] = eye.y;
            sim.rayOrigin[2] = eye.z;
            sim.rayOrigin[3] = 5.0f;
            sim.rayDir[0] = dir.x;
            sim.rayDir[1] = dir.y;
            sim.rayDir[2] = dir.z;
            sim.push[0] = push.x;
            sim.push[1] = push.y;
            sim.push[2] = push.z;
            if (steps > 0) mouseDX_ = mouseDY_ = 0.0f;
        }

        wgpuQueueWriteBuffer(ctx_.queue(), simBuffer_, 0, &sim, sizeof(sim));
        wallX_ = wallX;
    }

    void writeViewUniforms() {
        const float width = static_cast<float>(depthRaw_.width);
        const float height = static_cast<float>(depthRaw_.height);
        const float aspect = width / height;
        const glm::mat4 view = orbit_.getViewMatrix();
        const glm::mat4 proj = glm::perspectiveRH_ZO(2.0f * std::atan(kTanHalfFov), aspect, 1.0f, 800.0f);
        const glm::mat4 invView = glm::inverse(view);
        const glm::vec3 sun = glm::normalize(glm::vec3(0.45f, 0.72f, 0.35f));

        // Overlapping spheres over-estimate thickness: normalise by the volume
        // of sphere per unit volume of liquid (rest density ~ 1/spacing^3)
        const float sphereVolume = 4.18879f * sphereRadius_ * sphereRadius_ * sphereRadius_;
        const float overlap = sphereVolume / (kSpacing * kSpacing * kSpacing);

        ViewParams v = {};
        std::memcpy(v.view, glm::value_ptr(view), sizeof(v.view));
        std::memcpy(v.proj, glm::value_ptr(proj), sizeof(v.proj));
        auto set = [](float* dst, const glm::vec3& src) {
            dst[0] = src.x;
            dst[1] = src.y;
            dst[2] = src.z;
        };
        set(v.camPos, glm::vec3(invView[3]));
        set(v.camRight, glm::vec3(invView[0]));
        set(v.camUp, glm::vec3(invView[1]));
        set(v.camForward, -glm::vec3(invView[2]));
        set(v.sun, sun);
        v.params[0] = aspect;
        v.params[1] = kTanHalfFov;
        v.params[2] = sphereRadius_;
        v.params[3] = 1.0f / overlap;
        v.boxMin[0] = v.boxMin[1] = v.boxMin[2] = kWallMargin;
        v.boxMax[0] = wallX_;
        v.boxMax[1] = static_cast<float>(kGridY) - kWallMargin;
        v.boxMax[2] = static_cast<float>(kGridZ) - kWallMargin;
        v.boxMax[3] = static_cast<float>(kGridX) - kWallMargin;   // fixed end of the tank
        v.boxMin[3] = 2.0f * kTanHalfFov / height;                // angle subtended by a pixel
        v.screen[0] = width;
        v.screen[1] = height;
        v.screen[2] = time_;
        v.screen[3] = absorption_;
        // Absorption is the complement of the colour the water should take on
        for (int i = 0; i < 3; i++) v.tint[i] = -std::log(std::clamp(waterColor_[i], 0.02f, 0.98f)) * 0.06f;
        wgpuQueueWriteBuffer(ctx_.queue(), viewBuffer_, 0, &v, sizeof(v));

        FilterParams f = {};
        f.radiusPixels = smoothRadius_ * height / (2.0f * kTanHalfFov);
        f.depthSigma = sphereRadius_ * 4.0f;
        f.maxRadius = 24.0f;
        f.dir[0] = 1.0f;
        wgpuQueueWriteBuffer(ctx_.queue(), filterBuffers_[0], 0, &f, sizeof(f));
        f.dir[0] = 0.0f;
        f.dir[1] = 1.0f;
        wgpuQueueWriteBuffer(ctx_.queue(), filterBuffers_[1], 0, &f, sizeof(f));
    }

    void releaseTargets() {
        for (auto& g : filterGroups_) gpu::release(g);
        for (auto& g : compositeGroups_) gpu::release(g);
        depthRaw_.release();
        depthScratch_.release();
        depthSmooth_.release();
        depthBuffer_.release();
        thickness_.release();
    }

    void createTargets() {
        releaseTargets();
        WGPUDevice device = ctx_.device();
        targetWidth_ = static_cast<uint32_t>(std::max(window_->pixelWidth(), 1));
        targetHeight_ = static_cast<uint32_t>(std::max(window_->pixelHeight(), 1));
        targetHalfRes_ = halfRes_;
        const uint32_t w = halfRes_ ? (targetWidth_ + 1) / 2 : targetWidth_;
        const uint32_t h = halfRes_ ? (targetHeight_ + 1) / 2 : targetHeight_;

        depthRaw_.create(device, w, h, kSurfaceFormat);
        depthScratch_.create(device, w, h, kSurfaceFormat);
        depthSmooth_.create(device, w, h, kSurfaceFormat);
        depthBuffer_.create(device, w, h, WGPUTextureFormat_Depth32Float, WGPUTextureUsage_RenderAttachment);
        thickness_.create(device, (w + 1) / 2, (h + 1) / 2, WGPUTextureFormat_R16Float);

        using gpu::bind;
        filterGroups_[0] = gpu::bindGroup(device, filterPipeline_, {bind(0, filterBuffers_[0]), bind(1, depthRaw_.view)});
        filterGroups_[1] = gpu::bindGroup(device, filterPipeline_, {bind(0, filterBuffers_[1]), bind(1, depthScratch_.view)});
        filterGroups_[2] = gpu::bindGroup(device, filterPipeline_, {bind(0, filterBuffers_[0]), bind(1, depthSmooth_.view)});
        compositeGroups_[0] = gpu::bindGroup(device, compositePipeline_,
            {bind(0, viewBuffer_), bind(1, depthRaw_.view), bind(2, thickness_.view), bind(3, linearSampler_)});
        compositeGroups_[1] = gpu::bindGroup(device, compositePipeline_,
            {bind(0, viewBuffer_), bind(1, depthSmooth_.view), bind(2, thickness_.view), bind(3, linearSampler_)});
    }

    void createPipelines() {
        WGPUDevice device = ctx_.device();

        // ================= Simulation =================

        const std::string simCommon = R"(
struct Sim {
    grid: vec4f,        // size xyz, particle count
    boxMin: vec4f,      // xyz, w = velocity of the moving wall
    boxMax: vec4f,
    fluid: vec4f,       // dt, gravity, stiffness, rest density
    fluid2: vec4f,      // viscosity
    rayOrigin: vec4f,   // xyz, w = stir radius
    rayDir: vec4f,
    push: vec4f,
}
@group(0) @binding(0) var<uniform> S: Sim;

struct Particle {
    pos: vec3f,
    vel: vec3f,
    C: mat3x3f,
}

// Grid quantities are accumulated as fixed-point integers so that many
// particles can add to the same cell concurrently with atomicAdd.
const FIXED: f32 = 1048576.0;

fn encode(v: f32) -> i32 {
    return i32(v * FIXED);
}

fn cellIndex(c: vec3i) -> u32 {
    let g = vec3i(S.grid.xyz);
    return u32(c.x + g.x * (c.y + g.y * c.z));
}

// Quadratic B-spline weights of the 3 cells around a particle, per axis
fn splineWeights(d: vec3f) -> array<vec3f, 3> {
    return array<vec3f, 3>(0.5 * (0.5 - d) * (0.5 - d), 0.75 - d * d, 0.5 * (0.5 + d) * (0.5 + d));
}
)";

        const std::string atomicCells = R"(
struct Cell {
    mx: atomic<i32>,
    my: atomic<i32>,
    mz: atomic<i32>,
    mass: atomic<i32>,
}
@group(0) @binding(1) var<storage, read> particles: array<Particle>;
@group(0) @binding(2) var<storage, read_write> cells: array<Cell>;
)";

        const std::string clearCode = R"(
@group(0) @binding(0) var<storage, read_write> cells: array<vec4i>;

@compute @workgroup_size(64)
fn main(@builtin(global_invocation_id) id: vec3u) {
    if (id.x < arrayLength(&cells)) {
        cells[id.x] = vec4i(0);
    }
}
)";

        // Particle -> grid, pass 1: mass and (affine) momentum
        const std::string p2gMassCode = simCommon + atomicCells + R"(
@compute @workgroup_size(64)
fn main(@builtin(global_invocation_id) id: vec3u) {
    if (id.x >= u32(S.grid.w)) { return; }
    let p = particles[id.x];
    let base = vec3i(floor(p.pos));
    var w = splineWeights(p.pos - floor(p.pos) - 0.5);

    for (var gx = 0; gx < 3; gx++) {
        for (var gy = 0; gy < 3; gy++) {
            for (var gz = 0; gz < 3; gz++) {
                let weight = w[gx].x * w[gy].y * w[gz].z;
                let cell = base + vec3i(gx, gy, gz) - 1;
                let dist = vec3f(cell) + 0.5 - p.pos;
                let momentum = weight * (p.vel + p.C * dist);
                let i = cellIndex(cell);
                atomicAdd(&cells[i].mx, encode(momentum.x));
                atomicAdd(&cells[i].my, encode(momentum.y));
                atomicAdd(&cells[i].mz, encode(momentum.z));
                atomicAdd(&cells[i].mass, encode(weight));
            }
        }
    }
}
)";

        // Particle -> grid, pass 2: density -> pressure (Tait equation of
        // state) + viscosity, applied to the grid as an internal force
        const std::string p2gStressCode = simCommon + atomicCells + R"(
@compute @workgroup_size(64)
fn main(@builtin(global_invocation_id) id: vec3u) {
    if (id.x >= u32(S.grid.w)) { return; }
    let p = particles[id.x];
    let base = vec3i(floor(p.pos));
    var w = splineWeights(p.pos - floor(p.pos) - 0.5);

    var density = 0.0;
    for (var gx = 0; gx < 3; gx++) {
        for (var gy = 0; gy < 3; gy++) {
            for (var gz = 0; gz < 3; gz++) {
                let weight = w[gx].x * w[gy].y * w[gz].z;
                let i = cellIndex(base + vec3i(gx, gy, gz) - 1);
                density += weight * f32(atomicLoad(&cells[i].mass)) / FIXED;
            }
        }
    }

    let dt = S.fluid.x;
    let volume = 1.0 / density;
    let compression = min(density / S.fluid.w, 3.0);
    let pressure = max(-0.1, S.fluid.z * (pow(compression, 5.0) - 1.0));
    var stress = mat3x3f(vec3f(-pressure, 0.0, 0.0), vec3f(0.0, -pressure, 0.0), vec3f(0.0, 0.0, -pressure));
    stress += (p.C + transpose(p.C)) * S.fluid2.x;
    let force = stress * (-volume * 4.0 * dt);

    for (var gx = 0; gx < 3; gx++) {
        for (var gy = 0; gy < 3; gy++) {
            for (var gz = 0; gz < 3; gz++) {
                let weight = w[gx].x * w[gy].y * w[gz].z;
                let cell = base + vec3i(gx, gy, gz) - 1;
                let dist = vec3f(cell) + 0.5 - p.pos;
                let momentum = (force * weight) * dist;
                let i = cellIndex(cell);
                atomicAdd(&cells[i].mx, encode(momentum.x));
                atomicAdd(&cells[i].my, encode(momentum.y));
                atomicAdd(&cells[i].mz, encode(momentum.z));
            }
        }
    }
}
)";

        // Grid update: momentum -> velocity, gravity, walls. The result is
        // written back in place as floats (xyz = velocity, w = mass).
        const std::string gridCode = simCommon + R"(
@group(0) @binding(1) var<storage, read_write> cells: array<vec4i>;

@compute @workgroup_size(64)
fn main(@builtin(global_invocation_id) id: vec3u) {
    let i = id.x;
    if (i >= arrayLength(&cells)) { return; }
    let c = cells[i];
    var result = vec4f(0.0);
    if (c.w > 0) {
        var v = vec3f(c.xyz) / f32(c.w);
        v.y -= S.fluid.y * S.fluid.x;

        let g = vec3u(S.grid.xyz);
        let center = vec3f(f32(i % g.x), f32((i / g.x) % g.y), f32(i / (g.x * g.y))) + 0.5;
        let lo = S.boxMin.xyz + 1.0;
        let hi = S.boxMax.xyz - 1.0;
        if (center.x < lo.x) { v.x = max(v.x, 0.0); }
        if (center.x > hi.x) { v.x = min(v.x, S.boxMin.w); }   // moving wall drags the liquid along
        if (center.y < lo.y) { v.y = max(v.y, 0.0); }
        if (center.y > hi.y) { v.y = min(v.y, 0.0); }
        if (center.z < lo.z) { v.z = max(v.z, 0.0); }
        if (center.z > hi.z) { v.z = min(v.z, 0.0); }
        result = vec4f(v, f32(c.w) / FIXED);
    }
    cells[i] = bitcast<vec4i>(result);
}
)";

        // Grid -> particle: new velocity + affine field, then advect
        const std::string g2pCode = simCommon + R"(
@group(0) @binding(1) var<storage, read_write> particles: array<Particle>;
@group(0) @binding(2) var<storage, read> cells: array<vec4f>;

@compute @workgroup_size(64)
fn main(@builtin(global_invocation_id) id: vec3u) {
    if (id.x >= u32(S.grid.w)) { return; }
    var pos = particles[id.x].pos;
    let base = vec3i(floor(pos));
    var w = splineWeights(pos - floor(pos) - 0.5);

    var vel = vec3f(0.0);
    var B = mat3x3f(vec3f(0.0), vec3f(0.0), vec3f(0.0));
    for (var gx = 0; gx < 3; gx++) {
        for (var gy = 0; gy < 3; gy++) {
            for (var gz = 0; gz < 3; gz++) {
                let weight = w[gx].x * w[gy].y * w[gz].z;
                let cell = base + vec3i(gx, gy, gz) - 1;
                let dist = vec3f(cell) + 0.5 - pos;
                let v = cells[cellIndex(cell)].xyz * weight;
                vel += v;
                B += mat3x3f(v * dist.x, v * dist.y, v * dist.z);
            }
        }
    }

    let dt = S.fluid.x;
    let lo = S.boxMin.xyz;
    let hi = S.boxMax.xyz;

    // Stir: push particles near the mouse ray
    let stirRadius = S.rayOrigin.w;
    if (stirRadius > 0.0) {
        let rel = pos - S.rayOrigin.xyz;
        let along = dot(rel, S.rayDir.xyz);
        let d = length(rel - S.rayDir.xyz * along);
        if (along > 0.0 && d < stirRadius) {
            let falloff = 1.0 - d / stirRadius;
            vel += S.push.xyz * falloff * falloff;
        }
    }

    // Soft walls: steer particles that are about to leave the box
    let ahead = pos + vel * dt * 3.0;
    vel += 0.3 * (max(lo + 1.0 - ahead, vec3f(0.0)) - max(ahead - (hi - 1.0), vec3f(0.0)));

    // Keep within the CFL limit of one cell per step
    let speed = length(vel);
    let maxSpeed = 0.9 / dt;
    if (speed > maxSpeed) { vel *= maxSpeed / speed; }

    pos = clamp(pos + vel * dt, lo + 0.05, hi - 0.05);

    particles[id.x].pos = pos;
    particles[id.x].vel = vel;
    particles[id.x].C = B * 4.0;
}
)";

        clearPipeline_ = gpu::computePipeline(device, clearCode, "Liquid Clear Grid");
        p2gMassPipeline_ = gpu::computePipeline(device, p2gMassCode, "Liquid P2G Mass");
        p2gStressPipeline_ = gpu::computePipeline(device, p2gStressCode, "Liquid P2G Stress");
        gridPipeline_ = gpu::computePipeline(device, gridCode, "Liquid Grid Update");
        g2pPipeline_ = gpu::computePipeline(device, g2pCode, "Liquid G2P");

        // ================= Rendering =================

        const std::string viewDecl = R"(
struct View {
    view: mat4x4f,
    proj: mat4x4f,
    camPos: vec4f,
    camRight: vec4f,
    camUp: vec4f,
    camForward: vec4f,
    sun: vec4f,
    params: vec4f,     // aspect, tan(fov/2), sphere radius, thickness per unit chord
    boxMin: vec4f,     // tank min, w = angle subtended by a pixel
    boxMax: vec4f,     // tank max (x = moving wall), w = x of the fixed end of the tank
    screen: vec4f,     // surface buffer width, height; time; absorption
    tint: vec4f,
}
@group(0) @binding(0) var<uniform> V: View;
)";

        // Camera-facing quads shaded as spheres
        const std::string sphereCode = viewDecl + R"(
struct Particle {
    pos: vec3f,
    vel: vec3f,
    C: mat3x3f,
}
@group(0) @binding(1) var<storage, read> particles: array<Particle>;

struct SphereOut {
    @builtin(position) pos: vec4f,
    @location(0) local: vec2f,
    @location(1) center: vec3f,   // view space
    @location(2) @interpolate(flat) speed: f32,
}

@vertex
fn vs(@builtin(vertex_index) vi: u32, @builtin(instance_index) ii: u32) -> SphereOut {
    var corners = array<vec2f, 6>(
        vec2f(-1.0, -1.0), vec2f(1.0, -1.0), vec2f(1.0, 1.0),
        vec2f(-1.0, -1.0), vec2f(1.0, 1.0), vec2f(-1.0, 1.0));
    let local = corners[vi];
    let center = (V.view * vec4f(particles[ii].pos, 1.0)).xyz;
    var o: SphereOut;
    o.pos = V.proj * vec4f(center + vec3f(local * V.params.z, 0.0), 1.0);
    o.local = local;
    o.center = center;
    o.speed = length(particles[ii].vel);
    return o;
}

struct DepthOut {
    @location(0) surface: vec4f,
    @builtin(frag_depth) depth: f32,
}

@fragment
fn fsDepth(in: SphereOut) -> DepthOut {
    let r2 = dot(in.local, in.local);
    if (r2 > 1.0) { discard; }
    let p = in.center + vec3f(in.local, sqrt(1.0 - r2)) * V.params.z;
    let clip = V.proj * vec4f(p, 1.0);
    var o: DepthOut;
    o.surface = vec4f(-p.z, in.speed, 0.0, 1.0);
    o.depth = clip.z / clip.w;
    return o;
}

@fragment
fn fsThickness(in: SphereOut) -> @location(0) vec4f {
    let r2 = dot(in.local, in.local);
    if (r2 > 1.0) { discard; }
    return vec4f(2.0 * sqrt(1.0 - r2) * V.params.z * V.params.w, 0.0, 0.0, 1.0);
}
)";

        // One direction of a separable bilateral blur over view-space depth.
        // The kernel is a constant size in world space, and ignores samples
        // across depth discontinuities so silhouettes stay crisp.
        const std::string filterCode = std::string(gpu::kFullscreenVS) + R"(
struct Filter {
    dir: vec2f,
    radiusPixels: f32,
    depthSigma: f32,
    maxRadius: f32,
}
@group(0) @binding(0) var<uniform> F: Filter;
@group(0) @binding(1) var depthTex: texture_2d<f32>;

@fragment
fn fs(in: VSOut) -> @location(0) vec4f {
    let p = vec2i(in.pos.xy);
    let c = textureLoad(depthTex, p, 0).rg;
    let d = c.r;
    if (d > 1e5) { return vec4f(d, 0.0, 0.0, 1.0); }

    let hi = vec2i(textureDimensions(depthTex)) - 1;
    let radius = clamp(F.radiusPixels / d, 1.0, F.maxRadius);
    let invSigma2 = 1.0 / (0.5 * radius * radius);   // sigma = radius / 2
    let dir = vec2i(F.dir);
    let taps = i32(ceil(radius));

    var sum = c;   // depth and speed are blurred with the same weights
    var total = 1.0;
    for (var i = 1; i <= taps; i++) {
        let spatial = exp(-f32(i * i) * invSigma2);
        for (var s = -1; s <= 1; s += 2) {
            let q = textureLoad(depthTex, clamp(p + dir * (i * s), vec2i(0), hi), 0).rg;
            let dz = (q.r - d) / F.depthSigma;
            let weight = spatial * exp(-min(dz * dz, 60.0));
            sum += q * weight;
            total += weight;
        }
    }
    return vec4f(sum / total, 0.0, 1.0);
}
)";

        const std::string compositeCode = std::string(gpu::kFullscreenVS) + viewDecl + R"(
@group(0) @binding(1) var depthTex: texture_2d<f32>;
@group(0) @binding(2) var thicknessTex: texture_2d<f32>;
@group(0) @binding(3) var linearSampler: sampler;

const SUN_COLOR = vec3f(1.0, 0.94, 0.84);
const TANK_HEIGHT = 0.62;   // visible glass height as a fraction of the simulation box
const GLASS_GAP = 1.0;      // particle centres stay about a sphere radius inside the glass
const HORIZON = vec3f(0.56, 0.68, 0.85);

fn sky(rd: vec3f) -> vec3f {
    let up = max(rd.y, 0.0);
    var c = mix(HORIZON, vec3f(0.07, 0.21, 0.56), pow(up, 0.5));
    let s = max(dot(rd, V.sun.xyz), 0.0);
    c += SUN_COLOR * (pow(s, 40.0) * 0.3 + pow(s, 1800.0) * 40.0);
    return c;
}

// Studio floor: pale tiles, a soft shadow under the tank, fading to the horizon
fn ground(p: vec3f, dist: f32) -> vec3f {
    let q = p.xz / 12.0;
    let f = abs(fract(q) - 0.5);
    let w = clamp(dist * 0.0006, 0.004, 0.5);
    let grout = smoothstep(0.485 - w, 0.485 + w, max(f.x, f.y)) * exp(-dist * 0.006);
    let checker = (floor(q.x) + floor(q.y)) % 2.0;
    var albedo = mix(vec3f(0.125, 0.13, 0.14), vec3f(0.09, 0.095, 0.105), abs(checker) * exp(-dist * 0.004));
    albedo = mix(albedo, vec3f(0.045, 0.047, 0.052), grout);

    // Shadow of the liquid volume, offset away from the sun
    let lo = V.boxMin.xyz;
    let hi = V.boxMax.xyz;
    let s = p.xz - V.sun.xz / V.sun.y * 5.0;
    let outside = max(max(lo.xz - s, s - hi.xz), vec2f(0.0));
    let shade = 1.0 - 0.65 * exp(-dot(outside, outside) * 0.03);

    let lit = albedo * (vec3f(0.40, 0.47, 0.58) * (0.6 + 0.4 * shade) + SUN_COLOR * V.sun.y * 1.1 * shade);
    return mix(lit, HORIZON, 1.0 - exp(-dist * 0.0011));
}

// The moving wall that drives the waves, drawn as a pane of frosted glass.
// Returns rgb = colour, a = opacity; a = 0 when the ray misses it before tMax.
fn paddle(ro: vec3f, rd: vec3f, tMax: f32) -> vec4f {
    if (abs(rd.x) < 1e-5) { return vec4f(0.0); }
    let x = V.boxMax.x + GLASS_GAP;
    let t = (x - ro.x) / rd.x;
    if (t <= 0.0 || t >= tMax) { return vec4f(0.0); }
    let p = ro + rd * t;
    let lo = vec2f(V.boxMin.y - GLASS_GAP, V.boxMin.z - GLASS_GAP);
    let hi = vec2f(V.boxMin.y + (V.boxMax.y - V.boxMin.y) * TANK_HEIGHT, V.boxMax.z + GLASS_GAP);
    let q = p.yz;
    if (q.x < lo.x || q.x > hi.x || q.y < lo.y || q.y > hi.y) { return vec4f(0.0); }
    let edge = min(min(q.x - lo.x, hi.x - q.x), min(q.y - lo.y, hi.y - q.y));
    let rim = 1.0 - smoothstep(0.0, 0.5, edge);
    let facing = abs(rd.x);
    let glass = mix(vec3f(0.55, 0.68, 0.76), vec3f(0.92, 0.96, 1.0), rim);
    return vec4f(glass, mix(0.14 + 0.5 * pow(1.0 - facing, 3.0), 0.75, rim));
}

// Distance between a ray and a line segment: x = distance, y = ray parameter
fn raySegment(ro: vec3f, rd: vec3f, a: vec3f, b: vec3f) -> vec2f {
    let ab = b - a;
    let w = ro - a;
    let along = dot(rd, ab);
    let s = clamp((dot(w, ab) - along * dot(w, rd)) / max(dot(ab, ab) - along * along, 1e-6), 0.0, 1.0);
    let q = a + ab * s;
    let t = max(dot(q - ro, rd), 0.0);
    return vec2f(length(ro + rd * t - q), t);
}

// Edges of the glass tank as anti-aliased lines. Edges hidden behind
// something at distance tMax are drawn fainter rather than removed.
fn tankFrame(ro: vec3f, rd: vec3f, tMax: f32) -> f32 {
    let lo = V.boxMin.xyz - GLASS_GAP;
    let hi = vec3f(V.boxMax.w, V.boxMin.y + (V.boxMax.y - V.boxMin.y) * TANK_HEIGHT, V.boxMax.z) + GLASS_GAP;
    var alpha = 0.0;
    for (var axis = 0; axis < 3; axis++) {
        for (var corner = 0; corner < 4; corner++) {
            var a = lo;
            let u = (axis + 1) % 3;
            let v = (axis + 2) % 3;
            if ((corner & 1) != 0) { a[u] = hi[u]; }
            if ((corner & 2) != 0) { a[v] = hi[v]; }
            var b = a;
            b[axis] = hi[axis];
            let hit = raySegment(ro, rd, a, b);
            let width = max(0.09, hit.y * V.boxMin.w * 1.1);
            let visible = select(0.22, 0.75, hit.y < tMax);
            alpha = max(alpha, (1.0 - smoothstep(width * 0.5, width, hit.x)) * visible);
        }
    }
    return alpha;
}

fn background(ro: vec3f, rd: vec3f) -> vec3f {
    var color: vec3f;
    let floorY = V.boxMin.y - GLASS_GAP;
    if (rd.y < -1e-4 && ro.y > floorY) {
        let t = (floorY - ro.y) / rd.y;
        color = ground(ro + rd * t, t);
    } else {
        color = sky(vec3f(rd.x, abs(rd.y), rd.z));
    }
    let pane = paddle(ro, rd, 1e9);
    return mix(color, pane.rgb, pane.a);
}

// r = view-space depth, g = speed of the liquid
fn surface(p: vec2i) -> vec2f {
    let hi = vec2i(textureDimensions(depthTex)) - 1;
    return textureLoad(depthTex, clamp(p, vec2i(0), hi), 0).rg;
}

fn viewDepth(p: vec2i) -> f32 {
    return surface(p).r;
}

// View-space position of the liquid surface at a pixel
fn viewPos(p: vec2i, depth: f32) -> vec3f {
    let ndc = (vec2f(p) + 0.5) / V.screen.xy * 2.0 - 1.0;
    return vec3f(ndc.x * V.params.x * V.params.y, -ndc.y * V.params.y, -1.0) * depth;
}

// Surface derivative along one screen axis, taken on whichever side of the
// pixel is continuous (avoids halos at silhouettes)
fn derivative(p: vec2i, offset: vec2i, center: vec3f) -> vec3f {
    let da = viewDepth(p + offset);
    let db = viewDepth(p - offset);
    let a = viewPos(p + offset, da) - center;
    let b = center - viewPos(p - offset, db);
    return select(b, a, abs(a.z) < abs(b.z));
}

fn tonemap(c: vec3f) -> vec3f {
    let x = c * 0.9;
    return clamp((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14), vec3f(0.0), vec3f(1.0));
}

@fragment
fn fs(in: VSOut) -> @location(0) vec4f {
    let pixel = vec2i(in.uv * V.screen.xy);   // texel in the (possibly half-res) surface buffers
    let ndc = vec2f(in.uv.x * 2.0 - 1.0, 1.0 - in.uv.y * 2.0);
    let ray = V.camForward.xyz + V.camRight.xyz * (ndc.x * V.params.x * V.params.y) +
              V.camUp.xyz * (ndc.y * V.params.y);
    let rd = normalize(ray);
    let ro = V.camPos.xyz;

    let surf = surface(pixel);
    let depth = surf.r;
    var color: vec3f;
    var hitDistance = 1e9;
    if (depth > 1e5) {
        color = background(ro, rd);
    } else {
        hitDistance = length(ray) * depth;
        let center = viewPos(pixel, depth);
        let dx = derivative(pixel, vec2i(1, 0), center);
        let dy = derivative(pixel, vec2i(0, 1), center);
        let nv = normalize(cross(dy, dx));
        let n = normalize(V.camRight.xyz * nv.x + V.camUp.xyz * nv.y - V.camForward.xyz * nv.z);
        let p = ro + ray * depth;
        let thickness = textureSampleLevel(thicknessTex, linearSampler, in.uv, 0.0).r;

        // Refraction: the backdrop seen through the liquid, tinted by how
        // much liquid the light passed through (Beer-Lambert)
        let bent = refract(rd, n, 0.75);
        let behind = background(p, bent);
        let transmit = exp(-V.tint.rgb * (thickness + 1.0) * V.screen.w);
        let sunlit = 0.35 + 0.65 * max(dot(n, V.sun.xyz), 0.0);
        let scatter = vec3f(0.01, 0.11, 0.17) * sunlit * (1.0 - transmit.r);
        let refracted = behind * transmit + scatter;

        // Reflection of the sky and floor
        let mirror = reflect(rd, n);
        let reflected = background(p + n * 0.5, mirror);
        let glint = SUN_COLOR * pow(max(dot(mirror, V.sun.xyz), 0.0), 160.0) * 4.0;

        let fresnel = 0.03 + 0.97 * pow(1.0 - max(dot(-rd, n), 0.0), 5.0);
        color = mix(refracted, reflected, fresnel) + glint;

        // Whitewater: fast-moving liquid traps air and turns white
        let foam = smoothstep(2.3, 4.3, surf.g) * 0.7;
        let foamLight = vec3f(0.30, 0.36, 0.45) + SUN_COLOR * max(dot(n, V.sun.xyz), 0.0) * 0.9;
        color = mix(color, vec3f(0.95, 0.97, 1.0) * foamLight, foam);

        // The paddle may be in front of the liquid
        let pane = paddle(ro, rd, hitDistance);
        color = mix(color, pane.rgb, pane.a);
    }
    color = mix(color, vec3f(0.9, 0.95, 1.0), tankFrame(ro, rd, hitDistance));

    return vec4f(pow(tonemap(color), vec3f(1.0 / 2.2)), 1.0);
}
)";

        WGPUShaderModule sphereModule = gpu::shader(device, sphereCode, "Liquid Spheres");
        gpu::RenderPipelineOptions opts;
        opts.format = kSurfaceFormat;
        opts.depthFormat = WGPUTextureFormat_Depth32Float;
        opts.fs = "fsDepth";
        depthPipeline_ = gpu::renderPipeline(device, sphereModule, opts);

        opts = {};
        opts.format = WGPUTextureFormat_R16Float;
        opts.blend = &gpu::kAdditiveBlend;
        opts.fs = "fsThickness";
        thicknessPipeline_ = gpu::renderPipeline(device, sphereModule, opts);
        wgpuShaderModuleRelease(sphereModule);

        opts = {};
        opts.format = kSurfaceFormat;
        filterPipeline_ = gpu::renderPipeline(device, filterCode, "Liquid Depth Filter", opts);

        opts.format = window_->surfaceFormat();
        compositePipeline_ = gpu::renderPipeline(device, compositeCode, "Liquid Composite", opts);
    }
};
