#pragma once

#include "../example.h"
#include "../gpu_util.h"
#include <imgui.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <random>
#include <string>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

// FFT Ocean - open water synthesised from a wind-driven wave spectrum
//
// Per frame, entirely in compute shaders:
//   1. Evolve: a JONSWAP spectrum (generated on the CPU when the wind changes)
//      is advanced to the current time for three cascades of 256x256 waves
//      (patch sizes of roughly 250 m, 37 m and 5 m), each owning its own band
//      of wavelengths so they add detail without repeating visibly.
//   2. Inverse FFT: 16 butterfly passes turn the spectra into displacement,
//      slopes and the horizontal stretch used for foam. Eight real signals are
//      packed into four complex ones, so each cascade needs only two textures,
//      and all cascades are transformed together as layers of one array.
//   3. Assemble + mip chain: displacement for the vertex shader, and a mipped
//      slope / foam map for the fragment shader.
//
// The surface is a single camera-independent grid whose spacing grows with
// distance (sinh warp), shaded with Fresnel sky reflection, a GGX sun
// glitter path, subsurface scattering through wave crests and persistent foam
// where the surface folds over.
class FftOceanExample : public Example {
public:
    explicit FftOceanExample(mgfx::Context& ctx) : ctx_(ctx), window_(ctx.windows()[0]) {
        // Gaussian random numbers behind the spectrum; fixed so that changing the
        // wind reshapes the same sea instead of producing a new one
        std::mt19937 rng(1234);
        std::normal_distribution<float> gauss(0.0f, 1.0f);
        noise_.resize(static_cast<size_t>(kCascades) * kN * kN * 2);
        for (float& v : noise_) v = gauss(rng);

        createResources();
        createPipelines();
        createBindGroups();
    }

    ~FftOceanExample() override {
        for (auto& g : fftGroups_) gpu::release(g);
        for (auto& g : mipGroups_) gpu::release(g);
        for (auto& b : stageBuffers_) gpu::release(b);
        for (int i = 0; i < 2; i++) {
            gpu::release(assembleGroups_[i]);
            gpu::release(oceanGroups_[i]);
            fft_[i].release();
            disp_[i].release();
        }
        gpu::release(evolveGroup_);
        gpu::release(skyGroup_);
        gpu::release(tonemapGroup_);
        for (auto& v : derivMipViews_) {
            if (v) wgpuTextureViewRelease(v);
        }
        h0_.release();
        derivs_.release();
        hdr_.release();
        depth_.release();
        gpu::release(evolvePipeline_);
        gpu::release(fftPipeline_);
        gpu::release(assemblePipeline_);
        gpu::release(mipPipeline_);
        gpu::release(skyPipeline_);
        gpu::release(oceanPipeline_);
        gpu::release(tonemapPipeline_);
        gpu::release(simBuffer_);
        gpu::release(sceneBuffer_);
        gpu::release(indexBuffer_);
        gpu::release(sampler_);
    }

    const char* name() const override { return "FFT Ocean"; }

    const char* description() const override {
        return "Open ocean from a wind-wave spectrum:\n"
               "- JONSWAP spectrum, 3 cascades of 256x256\n"
               "- Inverse FFT in compute shaders\n"
               "- Choppy displacement + persistent foam\n"
               "- Fresnel sky reflection, sun glitter,\n"
               "  subsurface scattering\n"
               "Drag to look around, scroll to zoom.";
    }

    void onUpdate(float deltaTime) override {
        frameDt_ = paused_ ? 0.0f : std::min(deltaTime, 0.1f) * timeScale_;
        time_ += frameDt_;
    }

    void onRender(WGPURenderPassEncoder encoder) override {
        const auto pw = static_cast<uint32_t>(std::max(window_->pixelWidth(), 0));
        const auto ph = static_cast<uint32_t>(std::max(window_->pixelHeight(), 0));
        if (pw == 0 || ph == 0) return;
        if (pw != hdr_.width || ph != hdr_.height) createTargets(pw, ph);

        const bool simulate = spectrumDirty_ || frameDt_ > 0.0f || firstFrame_;
        if (spectrumDirty_) generateSpectrum();
        if (simulate) {
            dispIndex_ = 1 - dispIndex_;
            writeSimUniforms();
        }
        writeSceneUniforms(static_cast<float>(pw) / static_cast<float>(ph));

        WGPUCommandEncoder commands = wgpuDeviceCreateCommandEncoder(ctx_.device(), nullptr);

        if (simulate) {
            WGPUComputePassEncoder pass = wgpuCommandEncoderBeginComputePass(commands, nullptr);
            const uint32_t groups = kN / 8;
            dispatch(pass, evolvePipeline_, evolveGroup_, groups, kCascades);
            wgpuComputePassEncoderSetPipeline(pass, fftPipeline_);
            for (uint32_t i = 0; i < kFftPasses; i++) {
                wgpuComputePassEncoderSetBindGroup(pass, 0, fftGroups_[i], 0, nullptr);
                wgpuComputePassEncoderDispatchWorkgroups(pass, groups, groups, kCascades * 2);
            }
            dispatch(pass, assemblePipeline_, assembleGroups_[dispIndex_], groups, kCascades);
            wgpuComputePassEncoderSetPipeline(pass, mipPipeline_);
            for (uint32_t level = 1; level < kMips; level++) {
                const uint32_t g = std::max(1u, (kN >> level) / 8);
                wgpuComputePassEncoderSetBindGroup(pass, 0, mipGroups_[level - 1], 0, nullptr);
                wgpuComputePassEncoderDispatchWorkgroups(pass, g, g, kCascades);
            }
            wgpuComputePassEncoderEnd(pass);
            wgpuComputePassEncoderRelease(pass);
            firstFrame_ = false;
        }

        // Sky, then the water surface on top of it
        gpu::fullscreenPass(commands, hdr_.view, skyPipeline_, skyGroup_);

        WGPURenderPassEncoder pass = gpu::beginPass(commands, hdr_.view, false, {}, depth_.view);
        wgpuRenderPassEncoderSetPipeline(pass, oceanPipeline_);
        wgpuRenderPassEncoderSetBindGroup(pass, 0, oceanGroups_[dispIndex_], 0, nullptr);
        wgpuRenderPassEncoderSetIndexBuffer(pass, indexBuffer_, WGPUIndexFormat_Uint32, 0, WGPU_WHOLE_SIZE);
        wgpuRenderPassEncoderDrawIndexed(pass, kIndexCount, 1, 0, 0, 0);
        gpu::endPass(pass);

        gpu::submit(ctx_.queue(), commands);

        wgpuRenderPassEncoderSetPipeline(encoder, tonemapPipeline_);
        wgpuRenderPassEncoderSetBindGroup(encoder, 0, tonemapGroup_, 0, nullptr);
        wgpuRenderPassEncoderDraw(encoder, 3, 1, 0, 0);
    }

    void onImGui() override {
        ImGui::Checkbox("Paused", &paused_);
        ImGui::SliderFloat("Time scale", &timeScale_, 0.1f, 3.0f);
        ImGui::Separator();
        bool changed = false;
        changed |= ImGui::SliderFloat("Wind speed (m/s)", &windSpeed_, 2.0f, 25.0f);
        changed |= ImGui::SliderFloat("Wind direction", &windDirection_, 0.0f, 6.283f);
        changed |= ImGui::SliderFloat("Fetch (km)", &fetchKm_, 5.0f, 800.0f, "%.0f", ImGuiSliderFlags_Logarithmic);
        changed |= ImGui::SliderFloat("Directionality", &spread_, 1.0f, 30.0f);
        if (changed) spectrumDirty_ = true;
        ImGui::SliderFloat("Choppiness", &choppiness_, 0.0f, 1.6f);
        ImGui::SliderFloat("Foam", &foam_, 0.0f, 1.0f);
        ImGui::Separator();
        ImGui::SliderFloat("Sun elevation", &sunElevation_, 0.02f, 1.3f);
        ImGui::SliderFloat("Sun azimuth", &sunAzimuth_, 0.0f, 6.283f);
        ImGui::SliderFloat("Clouds", &clouds_, 0.0f, 1.0f);
        ImGui::SliderFloat("Exposure", &exposure_, 0.2f, 3.0f);
        ImGui::Separator();
        ImGui::Text("Wave height (Hs): %.2f m", 4.0f * heightSigma_);
        ImGui::Text("Waves: %u cascades of %u x %u", kCascades, kN, kN);
        ImGui::Text("Surface: %u x %u grid", kGrid, kGrid);
    }

    bool onEvent(const mgfx::Event& event) override {
        switch (event.type) {
            case mgfx::Event::Type::MouseButtonDown:
                if (event.button.button == 1 && !ImGui::GetIO().WantCaptureMouse) {
                    orbiting_ = true;
                    return true;
                }
                break;
            case mgfx::Event::Type::MouseButtonUp:
                if (event.button.button == 1 && orbiting_) {
                    orbiting_ = false;
                    return true;
                }
                break;
            case mgfx::Event::Type::MouseMotion:
                if (orbiting_) {
                    yaw_ -= event.motion.xrel * 0.005f;
                    pitch_ = std::clamp(pitch_ + event.motion.yrel * 0.005f, 0.02f, 1.45f);
                    return true;
                }
                break;
            case mgfx::Event::Type::MouseWheel:
                if (!ImGui::GetIO().WantCaptureMouse) {
                    distance_ = std::clamp(distance_ * (1.0f - event.wheel.y * 0.1f), 10.0f, 600.0f);
                    return true;
                }
                break;
            default:
                break;
        }
        return false;
    }

private:
    static constexpr uint32_t kN = 256;                  // waves per cascade side
    static constexpr uint32_t kLogN = 8;
    static constexpr uint32_t kCascades = 3;
    static constexpr uint32_t kFftPasses = kLogN * 2;    // rows, then columns
    static constexpr uint32_t kMips = 7;                 // 256 .. 4
    static constexpr uint32_t kGrid = 512;               // surface vertices per side
    static constexpr uint32_t kIndexCount = (kGrid - 1) * (kGrid - 1) * 6;
    static constexpr float kGridRadius = 3000.0f;        // half extent of the surface, metres
    static constexpr float kGridCore = 8.0f;             // radius of the evenly spaced centre
    static constexpr float kGravity = 9.81f;
    static constexpr float kPi = 3.14159265f;
    // Patch size of each cascade in metres. Non-integer ratios keep the tiling
    // of one cascade from lining up with the next.
    static constexpr float kLengths[kCascades] = {251.0f, 37.0f, 5.3f};
    // A cascade hands over to the next one at wavelengths of 1/6 of that
    // cascade's patch, where it still has ~6 texels per wave.
    static constexpr float kBandSplit = 6.0f;

    // Mirrors `Sim` in the compute shaders (32 bytes)
    struct SimParams {
        float lengths[4];
        float misc[4];        // time, choppiness, dt, reset foam
    };

    // Mirrors `Stage` in the FFT shader (16 bytes)
    struct StageParams {
        uint32_t stage, axis, pad0, pad1;
    };

    // Mirrors `Scene` in the render shaders (240 bytes)
    struct Scene {
        float viewProj[16];
        float invViewProj[16];
        float eye[4];         // xyz, time
        float sunDir[4];      // xyz, cloud cover
        float sunColor[4];    // rgb, foam threshold
        float lengths[4];     // cascade patch sizes, fog distance
        float grid[4];        // core radius, sinh scale, vertices per side, 2 / (vertices - 1)
        float variance[4];    // slope variance per cascade, exposure
        float misc[4];        // 1 / significant wave height, unused
    };

    // 2D array texture with a view over all layers and mips
    struct ArrayTexture {
        WGPUTexture tex = nullptr;
        WGPUTextureView view = nullptr;
        WGPUTextureFormat format = WGPUTextureFormat_Undefined;
        uint32_t layers = 0;

        void create(WGPUDevice device, uint32_t size, uint32_t layerCount, WGPUTextureFormat fmt,
                    WGPUTextureUsage usage, uint32_t mips = 1) {
            WGPUTextureDescriptor desc = {};
            desc.size = {size, size, layerCount};
            desc.format = fmt;
            desc.usage = usage;
            desc.dimension = WGPUTextureDimension_2D;
            desc.mipLevelCount = mips;
            desc.sampleCount = 1;
            tex = wgpuDeviceCreateTexture(device, &desc);
            format = fmt;
            layers = layerCount;
            view = createView(0, mips);
        }

        WGPUTextureView createView(uint32_t baseMip, uint32_t mipCount) const {
            WGPUTextureViewDescriptor desc = {};
            desc.format = format;
            desc.dimension = WGPUTextureViewDimension_2DArray;
            desc.baseMipLevel = baseMip;
            desc.mipLevelCount = mipCount;
            desc.baseArrayLayer = 0;
            desc.arrayLayerCount = layers;
            desc.aspect = WGPUTextureAspect_All;
            return wgpuTextureCreateView(tex, &desc);
        }

        void release() {
            if (view) { wgpuTextureViewRelease(view); view = nullptr; }
            if (tex) { wgpuTextureRelease(tex); tex = nullptr; }
        }
    };

    mgfx::Context& ctx_;
    mgfx::Window* window_;

    // Simulation resources
    std::vector<float> noise_;
    ArrayTexture h0_;                 // initial spectrum: h0(k), h0(-k)
    ArrayTexture fft_[2];             // ping-pong, two layers per cascade
    ArrayTexture disp_[2];            // xyz displacement, a = foam state (ping-pong between frames)
    ArrayTexture derivs_;             // slope xz, stretch, foam; mipped
    WGPUTextureView derivMipViews_[kMips] = {};
    WGPUBuffer simBuffer_ = nullptr;
    WGPUBuffer stageBuffers_[kFftPasses] = {};
    int dispIndex_ = 0;

    WGPUComputePipeline evolvePipeline_ = nullptr;
    WGPUComputePipeline fftPipeline_ = nullptr;
    WGPUComputePipeline assemblePipeline_ = nullptr;
    WGPUComputePipeline mipPipeline_ = nullptr;
    WGPUBindGroup evolveGroup_ = nullptr;
    WGPUBindGroup fftGroups_[kFftPasses] = {};
    WGPUBindGroup assembleGroups_[2] = {nullptr, nullptr};
    WGPUBindGroup mipGroups_[kMips - 1] = {};

    // Rendering resources
    gpu::Texture hdr_;
    gpu::Texture depth_;
    WGPUBuffer sceneBuffer_ = nullptr;
    WGPUBuffer indexBuffer_ = nullptr;
    WGPUSampler sampler_ = nullptr;
    WGPURenderPipeline skyPipeline_ = nullptr;
    WGPURenderPipeline oceanPipeline_ = nullptr;
    WGPURenderPipeline tonemapPipeline_ = nullptr;
    WGPUBindGroup skyGroup_ = nullptr;
    WGPUBindGroup oceanGroups_[2] = {nullptr, nullptr};
    WGPUBindGroup tonemapGroup_ = nullptr;

    // Camera: orbits a point just above the waves
    float yaw_ = 0.4f;
    float pitch_ = 0.1f;
    float distance_ = 70.0f;
    bool orbiting_ = false;

    // State
    float time_ = 0.0f;
    float frameDt_ = 0.0f;
    bool paused_ = false;
    bool firstFrame_ = true;
    bool spectrumDirty_ = true;
    float heightSigma_ = 0.3f;                       // standard deviation of the wave height
    float slopeVariance_[kCascades] = {0.0f, 0.0f, 0.0f};

    // Tunables
    float timeScale_ = 1.0f;
    float windSpeed_ = 11.0f;
    float windDirection_ = 2.1f;
    float fetchKm_ = 150.0f;
    float spread_ = 5.0f;
    float choppiness_ = 1.1f;
    float foam_ = 0.45f;
    float sunElevation_ = 0.2f;
    float sunAzimuth_ = 3.35f;
    float clouds_ = 0.45f;
    float exposure_ = 1.0f;

    static void dispatch(WGPUComputePassEncoder pass, WGPUComputePipeline pipeline, WGPUBindGroup group,
                         uint32_t groups, uint32_t layers) {
        wgpuComputePassEncoderSetPipeline(pass, pipeline);
        wgpuComputePassEncoderSetBindGroup(pass, 0, group, 0, nullptr);
        wgpuComputePassEncoderDispatchWorkgroups(pass, groups, groups, layers);
    }

    // ---- Spectrum -------------------------------------------------------------

    // JONSWAP wind-wave spectrum with a cos^2s directional spread, sampled on
    // each cascade's wave-vector grid. Cascades cover disjoint bands of |k|.
    void generateSpectrum() {
        const double g = kGravity;
        const double wind = windSpeed_;
        const double fetch = static_cast<double>(fetchKm_) * 1000.0;
        const double alpha = 0.076 * std::pow(wind * wind / (fetch * g), 0.22);
        const double peak = 22.0 * std::cbrt(g * g / (wind * fetch));       // peak angular frequency
        const double s = spread_;
        // Normalises cos^2s(theta / 2) over the circle
        const double spreadNorm = std::tgamma(s + 1.0) / (2.0 * std::sqrt(kPi) * std::tgamma(s + 0.5));

        std::vector<float> h0(static_cast<size_t>(kN) * kN * 2);
        std::vector<float> texels(static_cast<size_t>(kN) * kN * 4);
        const int n = static_cast<int>(kN);
        double heightVariance = 0.0;

        for (uint32_t c = 0; c < kCascades; c++) {
            const double dk = 2.0 * kPi / kLengths[c];
            const double kLow = c == 0 ? 0.0 : 2.0 * kPi / kLengths[c] * kBandSplit;
            const double kHigh = c + 1 == kCascades ? 1e30 : 2.0 * kPi / kLengths[c + 1] * kBandSplit;
            const float* noise = &noise_[static_cast<size_t>(c) * kN * kN * 2];
            double slopeVariance = 0.0;

            for (int y = 0; y < n; y++) {
                for (int x = 0; x < n; x++) {
                    const double kx = dk * (x < n / 2 ? x : x - n);
                    const double kz = dk * (y < n / 2 ? y : y - n);
                    const double k = std::sqrt(kx * kx + kz * kz);
                    double amplitude = 0.0;
                    if (k > kLow && k <= kHigh && x != n / 2 && y != n / 2) {
                        const double w = std::sqrt(g * k);
                        const double sigma = w <= peak ? 0.07 : 0.09;
                        const double r = std::exp(-(w - peak) * (w - peak) / (2.0 * sigma * sigma * peak * peak));
                        const double energy = alpha * g * g / std::pow(w, 5.0) *
                                              std::exp(-1.25 * std::pow(peak / w, 4.0)) * std::pow(3.3, r);
                        const double theta = std::atan2(kz, kx) - windDirection_;
                        const double direction = spreadNorm * std::pow(std::abs(std::cos(theta * 0.5)), 2.0 * s);
                        // Frequency spectrum -> density over the wave-vector plane
                        const double density = energy * direction * (g / (2.0 * w)) / k;
                        amplitude = std::sqrt(density) * dk * 0.5;
                        heightVariance += density * dk * dk;
                        slopeVariance += k * k * density * dk * dk;
                    }
                    const size_t i = (static_cast<size_t>(y) * kN + static_cast<size_t>(x)) * 2;
                    h0[i] = noise[i] * static_cast<float>(amplitude);
                    h0[i + 1] = noise[i + 1] * static_cast<float>(amplitude);
                }
            }

            // Each texel also carries the amplitude of the opposite wave vector
            for (int y = 0; y < n; y++) {
                for (int x = 0; x < n; x++) {
                    const size_t i = static_cast<size_t>(y) * kN + static_cast<size_t>(x);
                    const size_t j = static_cast<size_t>((n - y) % n) * kN + static_cast<size_t>((n - x) % n);
                    texels[i * 4] = h0[i * 2];
                    texels[i * 4 + 1] = h0[i * 2 + 1];
                    texels[i * 4 + 2] = h0[j * 2];
                    texels[i * 4 + 3] = h0[j * 2 + 1];
                }
            }

            WGPUTexelCopyTextureInfo dest = {};
            dest.texture = h0_.tex;
            dest.origin = {0, 0, c};
            dest.aspect = WGPUTextureAspect_All;
            WGPUTexelCopyBufferLayout layout = {};
            layout.bytesPerRow = kN * 16;
            layout.rowsPerImage = kN;
            WGPUExtent3D extent = {kN, kN, 1};
            wgpuQueueWriteTexture(ctx_.queue(), &dest, texels.data(), texels.size() * sizeof(float), &layout,
                                  &extent);
            slopeVariance_[c] = static_cast<float>(slopeVariance);
        }

        heightSigma_ = static_cast<float>(std::sqrt(heightVariance));
        spectrumDirty_ = false;
    }

    // ---- Uniforms -------------------------------------------------------------

    void writeSimUniforms() {
        SimParams sim = {};
        for (uint32_t c = 0; c < kCascades; c++) sim.lengths[c] = kLengths[c];
        sim.misc[0] = time_;
        sim.misc[1] = choppiness_;
        sim.misc[2] = frameDt_;
        sim.misc[3] = firstFrame_ ? 1.0f : 0.0f;
        wgpuQueueWriteBuffer(ctx_.queue(), simBuffer_, 0, &sim, sizeof(sim));
    }

    void writeSceneUniforms(float aspect) {
        // Keep the orbit centre clear of the highest crests
        const glm::vec3 target(0.0f, 2.0f + 4.0f * heightSigma_, 0.0f);
        const glm::vec3 eye = target + distance_ * glm::vec3(std::cos(pitch_) * std::sin(yaw_), std::sin(pitch_),
                                                             std::cos(pitch_) * std::cos(yaw_));
        const glm::mat4 view = glm::lookAt(eye, target, glm::vec3(0.0f, 1.0f, 0.0f));
        const glm::mat4 proj = glm::perspectiveRH_ZO(glm::radians(50.0f), aspect, 0.5f, 20000.0f);
        const glm::mat4 viewProj = proj * view;
        const glm::mat4 invViewProj = glm::inverse(viewProj);

        const glm::vec3 sun(std::cos(sunElevation_) * std::sin(sunAzimuth_), std::sin(sunElevation_),
                            std::cos(sunElevation_) * std::cos(sunAzimuth_));
        // Warm and dim near the horizon, white and bright overhead
        const float high = glm::smoothstep(0.0f, 0.5f, sun.y);
        const glm::vec3 sunColor = glm::mix(glm::vec3(1.0f, 0.42f, 0.14f), glm::vec3(1.0f, 0.95f, 0.86f), high) *
                                   glm::mix(2.4f, 3.4f, high);

        Scene scene = {};
        std::memcpy(scene.viewProj, glm::value_ptr(viewProj), sizeof(scene.viewProj));
        std::memcpy(scene.invViewProj, glm::value_ptr(invViewProj), sizeof(scene.invViewProj));
        auto set = [](float* dst, const glm::vec3& v, float w) {
            dst[0] = v.x;
            dst[1] = v.y;
            dst[2] = v.z;
            dst[3] = w;
        };
        set(scene.eye, eye, time_);
        set(scene.sunDir, sun, clouds_);
        // Foam appears where the surface is compressed below this fraction of its rest area
        set(scene.sunColor, sunColor, glm::mix(0.35f, 1.05f, foam_));
        for (uint32_t c = 0; c < kCascades; c++) {
            scene.lengths[c] = kLengths[c];
            scene.variance[c] = slopeVariance_[c];
        }
        scene.lengths[3] = 1500.0f;
        scene.grid[0] = kGridCore;
        scene.grid[1] = std::asinh(kGridRadius / kGridCore);
        scene.grid[2] = static_cast<float>(kGrid);
        scene.grid[3] = 2.0f / static_cast<float>(kGrid - 1);
        scene.variance[3] = exposure_;
        scene.misc[0] = 1.0f / std::max(4.0f * heightSigma_, 0.05f);
        wgpuQueueWriteBuffer(ctx_.queue(), sceneBuffer_, 0, &scene, sizeof(scene));
    }

    // ---- Resources ------------------------------------------------------------

    void createResources() {
        WGPUDevice device = ctx_.device();
        const WGPUTextureUsage storage = WGPUTextureUsage_StorageBinding | WGPUTextureUsage_TextureBinding;

        h0_.create(device, kN, kCascades, WGPUTextureFormat_RGBA32Float,
                   WGPUTextureUsage_CopyDst | WGPUTextureUsage_TextureBinding);
        for (int i = 0; i < 2; i++) {
            fft_[i].create(device, kN, kCascades * 2, WGPUTextureFormat_RGBA32Float, storage);
            disp_[i].create(device, kN, kCascades, WGPUTextureFormat_RGBA16Float, storage);
        }
        derivs_.create(device, kN, kCascades, WGPUTextureFormat_RGBA16Float, storage, kMips);
        for (uint32_t level = 0; level < kMips; level++) derivMipViews_[level] = derivs_.createView(level, 1);

        simBuffer_ = gpu::uniformBuffer(device, sizeof(SimParams));
        sceneBuffer_ = gpu::uniformBuffer(device, sizeof(Scene));
        for (uint32_t i = 0; i < kFftPasses; i++) {
            stageBuffers_[i] = gpu::uniformBuffer(device, sizeof(StageParams));
            const StageParams stage = {i % kLogN, i / kLogN, 0, 0};
            wgpuQueueWriteBuffer(ctx_.queue(), stageBuffers_[i], 0, &stage, sizeof(stage));
        }

        // Trilinear + anisotropic, tiling: the slope map is viewed at grazing angles
        WGPUSamplerDescriptor samplerDesc = {};
        samplerDesc.addressModeU = WGPUAddressMode_Repeat;
        samplerDesc.addressModeV = WGPUAddressMode_Repeat;
        samplerDesc.addressModeW = WGPUAddressMode_Repeat;
        samplerDesc.magFilter = WGPUFilterMode_Linear;
        samplerDesc.minFilter = WGPUFilterMode_Linear;
        samplerDesc.mipmapFilter = WGPUMipmapFilterMode_Linear;
        samplerDesc.lodMaxClamp = static_cast<float>(kMips - 1);
        samplerDesc.maxAnisotropy = 16;
        sampler_ = wgpuDeviceCreateSampler(device, &samplerDesc);

        // Surface grid: positions are derived from the vertex index in the shader
        std::vector<uint32_t> indices;
        indices.reserve(kIndexCount);
        for (uint32_t y = 0; y + 1 < kGrid; y++) {
            for (uint32_t x = 0; x + 1 < kGrid; x++) {
                const uint32_t i = y * kGrid + x;
                indices.insert(indices.end(), {i, i + kGrid, i + 1, i + 1, i + kGrid, i + kGrid + 1});
            }
        }
        const uint64_t indexBytes = indices.size() * sizeof(uint32_t);
        indexBuffer_ = gpu::buffer(device, indexBytes, WGPUBufferUsage_Index | WGPUBufferUsage_CopyDst);
        wgpuQueueWriteBuffer(ctx_.queue(), indexBuffer_, 0, indices.data(), indexBytes);
    }

    void createBindGroups() {
        WGPUDevice device = ctx_.device();
        using gpu::bind;

        evolveGroup_ = gpu::bindGroup(device, evolvePipeline_,
            {bind(0, simBuffer_), bind(1, h0_.view), bind(2, fft_[0].view)});
        // An even number of passes, so the result lands back in fft_[0]
        for (uint32_t i = 0; i < kFftPasses; i++) {
            fftGroups_[i] = gpu::bindGroup(device, fftPipeline_,
                {bind(0, stageBuffers_[i]), bind(1, fft_[i % 2].view), bind(2, fft_[1 - i % 2].view)});
        }
        for (int i = 0; i < 2; i++) {
            assembleGroups_[i] = gpu::bindGroup(device, assemblePipeline_,
                {bind(0, simBuffer_), bind(1, fft_[0].view), bind(2, disp_[1 - i].view), bind(3, disp_[i].view),
                 bind(4, derivMipViews_[0])});
            oceanGroups_[i] = gpu::bindGroup(device, oceanPipeline_,
                {bind(0, sceneBuffer_), bind(1, sampler_), bind(2, disp_[i].view), bind(3, derivs_.view)});
        }
        for (uint32_t level = 1; level < kMips; level++) {
            mipGroups_[level - 1] = gpu::bindGroup(device, mipPipeline_,
                {bind(0, derivMipViews_[level - 1]), bind(1, derivMipViews_[level])});
        }
        skyGroup_ = gpu::bindGroup(device, skyPipeline_, {bind(0, sceneBuffer_)});
    }

    void createTargets(uint32_t width, uint32_t height) {
        WGPUDevice device = ctx_.device();
        hdr_.create(device, width, height, WGPUTextureFormat_RGBA16Float);
        depth_.create(device, width, height, WGPUTextureFormat_Depth32Float, WGPUTextureUsage_RenderAttachment);
        gpu::release(tonemapGroup_);
        tonemapGroup_ = gpu::bindGroup(device, tonemapPipeline_, {gpu::bind(0, sceneBuffer_), gpu::bind(1, hdr_.view)});
    }

    // ---- Shaders --------------------------------------------------------------

    void createPipelines() {
        WGPUDevice device = ctx_.device();

        const std::string simDecl = R"(
struct Sim {
    lengths: vec4f,    // patch size of each cascade
    misc: vec4f,       // time, choppiness, dt, reset foam
}
@group(0) @binding(0) var<uniform> P: Sim;

fn cmul(a: vec2f, b: vec2f) -> vec2f {
    return vec2f(a.x * b.x - a.y * b.y, a.x * b.y + a.y * b.x);
}
)";

        // ---- Evolve the spectrum to the current time ----
        // Writes straight into bit-reversed positions, which is the input order
        // the in-place style butterflies below expect.
        const std::string evolveCode = simDecl + R"(
@group(0) @binding(1) var h0Tex: texture_2d_array<f32>;
@group(0) @binding(2) var outTex: texture_storage_2d_array<rgba32float, write>;

const N: i32 = )" + std::to_string(kN) + R"(;
const BIT_SHIFT: u32 = )" + std::to_string(32 - kLogN) + R"(u;

// Two real signals share one complex FFT: a + i*b
fn pack(a: vec2f, b: vec2f) -> vec2f {
    return vec2f(a.x - b.y, a.y + b.x);
}

@compute @workgroup_size(8, 8, 1)
fn main(@builtin(global_invocation_id) gid: vec3u) {
    let c = gid.z;
    let n = vec2i(gid.xy);
    let k = vec2f(select(n, n - vec2i(N), n >= vec2i(N / 2))) * (6.2831853 / P.lengths[c]);
    let kLen = length(k);

    var out0 = vec4f(0.0);
    var out1 = vec4f(0.0);
    if (kLen > 1e-6 && n.x != N / 2 && n.y != N / 2) {
        let h0 = textureLoad(h0Tex, n, i32(c), 0);
        let phase = sqrt(9.81 * kLen) * P.misc.x;      // deep-water dispersion
        let e = vec2f(cos(phase), sin(phase));
        // h(k, t) = h0(k) e^(-iwt) + conj(h0(-k)) e^(iwt)
        let h = cmul(h0.xy, vec2f(e.x, -e.y)) + cmul(vec2f(h0.z, -h0.w), e);
        let ih = vec2f(-h.y, h.x);
        let dir = k / kLen;

        let dispX = ih * dir.x;                 // horizontal (choppy) displacement
        let dispZ = ih * dir.y;
        let slopeX = ih * k.x;                  // dh/dx
        let slopeZ = ih * k.y;
        let dxx = -h * (k.x * dir.x);           // d(dispX)/dx
        let dzz = -h * (k.y * dir.y);
        let dxz = -h * (k.x * dir.y);
        out0 = vec4f(pack(dispX, dispZ), pack(h, dxz));
        out1 = vec4f(pack(slopeX, slopeZ), pack(dxx, dzz));
    }

    let dst = vec2u(reverseBits(gid.x) >> BIT_SHIFT, reverseBits(gid.y) >> BIT_SHIFT);
    textureStore(outTex, dst, 2u * c, out0);
    textureStore(outTex, dst, 2u * c + 1u, out1);
}
)";

        // ---- One radix-2 butterfly pass of the inverse FFT ----
        const std::string fftCode = R"(
struct Stage {
    stage: u32,
    axis: u32,
    pad0: u32,
    pad1: u32,
}
@group(0) @binding(0) var<uniform> S: Stage;
@group(0) @binding(1) var src: texture_2d_array<f32>;
@group(0) @binding(2) var dst: texture_storage_2d_array<rgba32float, write>;

fn cmul(a: vec2f, b: vec2f) -> vec2f {
    return vec2f(a.x * b.x - a.y * b.y, a.x * b.y + a.y * b.x);
}

@compute @workgroup_size(8, 8, 1)
fn main(@builtin(global_invocation_id) gid: vec3u) {
    let p = vec2i(gid.xy);
    let layer = i32(gid.z);
    let span = i32(1u << S.stage);
    let axis = select(vec2i(0, 1), vec2i(1, 0), S.axis == 0u);
    let i = dot(p, axis);
    let j = i & (2 * span - 1);
    let lower = j >= span;                       // second half of the butterfly block

    let pa = select(p, p - axis * span, lower);
    let pb = pa + axis * span;
    let angle = 3.14159265 * f32(select(j, j - span, lower)) / f32(span);
    let w = vec2f(cos(angle), sin(angle));

    let a = textureLoad(src, pa, layer, 0);
    let b = textureLoad(src, pb, layer, 0);
    let wb = vec4f(cmul(w, b.xy), cmul(w, b.zw));
    textureStore(dst, p, layer, select(a + wb, a - wb, lower));
}
)";

        // ---- Unpack the FFT output into the maps the renderer samples ----
        const std::string assembleCode = simDecl + R"(
@group(0) @binding(1) var fftTex: texture_2d_array<f32>;
@group(0) @binding(2) var prevDisp: texture_2d_array<f32>;
@group(0) @binding(3) var outDisp: texture_storage_2d_array<rgba16float, write>;
@group(0) @binding(4) var outDerivs: texture_storage_2d_array<rgba16float, write>;

@compute @workgroup_size(8, 8, 1)
fn main(@builtin(global_invocation_id) gid: vec3u) {
    let p = vec2i(gid.xy);
    let c = i32(gid.z);
    let a = textureLoad(fftTex, p, 2 * c, 0);        // dispX, dispZ, height, dxz
    let b = textureLoad(fftTex, p, 2 * c + 1, 0);    // slopeX, slopeZ, dxx, dzz
    let chop = P.misc.y;

    // Area change of the surface under the horizontal displacement. Below 1
    // the surface is squeezed (crests); near 0 it is about to fold over.
    let jacobian = (1.0 + chop * b.z) * (1.0 + chop * b.w) - chop * chop * a.w * a.w;

    // Foam state: drops with the jacobian immediately, recovers slowly
    let prev = textureLoad(prevDisp, p, c, 0).a;
    var foam = min(jacobian, prev + P.misc.z * 0.35 / max(jacobian, 0.5));
    if (P.misc.w > 0.5) { foam = jacobian; }

    textureStore(outDisp, p, c, vec4f(chop * a.x, a.z, chop * a.y, foam));
    textureStore(outDerivs, p, c, vec4f(b.x, b.y, chop * (b.z + b.w), foam));
}
)";

        // ---- Box-filter one mip level of the slope/foam map ----
        const std::string mipCode = R"(
@group(0) @binding(0) var src: texture_2d_array<f32>;
@group(0) @binding(1) var dst: texture_storage_2d_array<rgba16float, write>;

@compute @workgroup_size(8, 8, 1)
fn main(@builtin(global_invocation_id) gid: vec3u) {
    if (any(gid.xy >= textureDimensions(dst))) { return; }
    let p = vec2i(gid.xy) * 2;
    let c = i32(gid.z);
    let sum = textureLoad(src, p, c, 0) + textureLoad(src, p + vec2i(1, 0), c, 0) +
              textureLoad(src, p + vec2i(0, 1), c, 0) + textureLoad(src, p + vec2i(1, 1), c, 0);
    textureStore(dst, vec2i(gid.xy), c, sum * 0.25);
}
)";

        // ---- Shared by the sky, ocean and tonemap shaders ----
        const std::string sceneDecl = R"(
struct Scene {
    viewProj: mat4x4f,
    invViewProj: mat4x4f,
    eye: vec4f,        // xyz, time
    sunDir: vec4f,     // xyz, cloud cover
    sunColor: vec4f,   // rgb, foam threshold
    lengths: vec4f,    // cascade patch sizes, fog distance
    grid: vec4f,       // core radius, sinh scale, vertices per side, 2 / (vertices - 1)
    variance: vec4f,   // slope variance per cascade, exposure
    misc: vec4f,       // 1 / significant wave height
}
@group(0) @binding(0) var<uniform> U: Scene;
)";

        const std::string skyFunctions = R"(
fn hash2(p: vec2f) -> f32 {
    return fract(sin(dot(p, vec2f(127.1, 311.7))) * 43758.5453);
}

fn valueNoise(p: vec2f) -> f32 {
    let i = floor(p);
    let f = fract(p);
    let u = f * f * (3.0 - 2.0 * f);
    return mix(mix(hash2(i), hash2(i + vec2f(1.0, 0.0)), u.x),
               mix(hash2(i + vec2f(0.0, 1.0)), hash2(i + vec2f(1.0, 1.0)), u.x), u.y);
}

fn fbm(p0: vec2f) -> f32 {
    var p = p0;
    var sum = 0.0;
    var amp = 0.5;
    for (var i = 0; i < 4; i++) {
        sum += amp * valueNoise(p);
        p = vec2f(p.x * 1.6 - p.y * 1.2, p.x * 1.2 + p.y * 1.6) + vec2f(17.3, 5.1);
        amp *= 0.5;
    }
    return sum;
}

// Clear-sky gradient: blue overhead, bright at the horizon, warm towards a low sun
fn skyGradient(rd: vec3f) -> vec3f {
    let sun = U.sunDir.xyz;
    let up = max(rd.y, 0.0);
    let low = 1.0 - smoothstep(0.05, 0.6, sun.y);         // 1 when the sun is near the horizon
    let towards = 0.5 + 0.5 * dot(normalize(rd.xz + vec2f(1e-5)), normalize(sun.xz + vec2f(1e-5)));

    let zenith = mix(vec3f(0.07, 0.21, 0.52), vec3f(0.035, 0.10, 0.30), low);
    let haze = mix(vec3f(0.56, 0.72, 0.90), vec3f(0.30, 0.40, 0.60), low);
    var c = mix(haze, zenith, pow(up, 0.5));
    // A warm band hugging the horizon, strongest below the sun
    let band = low * exp(-up * 5.0) * (0.3 + 0.7 * towards * towards * towards);
    c = mix(c, vec3f(1.1, 0.52, 0.18), band);

    // Forward scattering around the sun
    let s = max(dot(rd, sun), 0.0);
    c += U.sunColor.rgb * (pow(s, 8.0) * 0.03 + pow(s, 64.0) * 0.12);
    return c;
}

fn sky(rd: vec3f, sunDisk: bool) -> vec3f {
    var c = skyGradient(rd);
    let s = max(dot(rd, U.sunDir.xyz), 0.0);
    var cover = 0.0;
    if (U.sunDir.w > 0.0 && rd.y > 0.0) {
        // A single cloud layer on a plane overhead, drifting slowly
        let uv = rd.xz / (rd.y + 0.12) * 1.1 + vec2f(U.eye.w * 0.006, U.eye.w * 0.002);
        let density = fbm(uv);
        let edge = mix(0.78, 0.3, U.sunDir.w);
        cover = smoothstep(edge, edge + 0.22, density) * smoothstep(0.0, 0.1, rd.y);
        let shade = smoothstep(edge + 0.05, edge + 0.4, density);
        let lit = U.sunColor.rgb * (0.16 + 0.4 * pow(s, 8.0)) + skyGradient(vec3f(0.0, 1.0, 0.0)) * 0.8;
        c = mix(c, lit * mix(1.0, 0.45, shade), cover * 0.92);
    }
    if (sunDisk) {
        c += U.sunColor.rgb * (smoothstep(0.99994, 0.99998, s) * 40.0 * (1.0 - cover));
    }
    return c;
}
)";

        const std::string skyCode = std::string(gpu::kFullscreenVS) + sceneDecl + skyFunctions + R"(
@fragment
fn fs(in: VSOut) -> @location(0) vec4f {
    let ndc = vec2f(in.uv.x * 2.0 - 1.0, 1.0 - in.uv.y * 2.0);
    let far = U.invViewProj * vec4f(ndc, 1.0, 1.0);
    let rd = normalize(far.xyz / far.w - U.eye.xyz);
    // Below the horizon only shows beyond the edge of the water: continue the haze
    return vec4f(sky(vec3f(rd.x, max(rd.y, 0.0), rd.z), true), 1.0);
}
)";

        const std::string oceanCode = sceneDecl + skyFunctions + R"(
@group(0) @binding(1) var waveSampler: sampler;
@group(0) @binding(2) var dispTex: texture_2d_array<f32>;
@group(0) @binding(3) var derivTex: texture_2d_array<f32>;

const TEXELS: f32 = )" + std::to_string(kN) + R"(.0;
const SCATTER = vec3f(0.02, 0.19, 0.17);
const DEEP = vec3f(0.004, 0.022, 0.05);

struct OceanOut {
    @builtin(position) pos: vec4f,
    @location(0) world: vec3f,
    @location(1) base: vec2f,      // position on the undisplaced surface
}

@vertex
fn vs(@builtin(vertex_index) vi: u32) -> OceanOut {
    // Grid spacing grows with distance from the centre: x = a sinh(b u)
    let side = u32(U.grid.z);
    let u = vec2f(f32(vi % side), f32(vi / side)) * U.grid.w - 1.0;
    let base = U.grid.x * sinh(U.grid.y * u);
    let cell = U.grid.x * U.grid.y * U.grid.w * cosh(U.grid.y * u);
    let spacing = max(cell.x, cell.y);

    // Only displace by waves the local grid spacing can represent
    let w0 = 1.0 - smoothstep(5.0, 24.0, spacing);
    let w1 = 1.0 - smoothstep(0.35, 1.6, spacing);
    let w2 = 1.0 - smoothstep(0.06, 0.28, spacing);
    var d = textureSampleLevel(dispTex, waveSampler, base / U.lengths.x, 0, 0.0).xyz * w0;
    d += textureSampleLevel(dispTex, waveSampler, base / U.lengths.y, 1, 0.0).xyz * w1;
    d += textureSampleLevel(dispTex, waveSampler, base / U.lengths.z, 2, 0.0).xyz * w2;

    var o: OceanOut;
    o.world = vec3f(base.x, 0.0, base.y) + d;
    o.base = base;
    o.pos = U.viewProj * vec4f(o.world, 1.0);
    return o;
}

@fragment
fn fs(in: OceanOut) -> @location(0) vec4f {
    let m0 = textureSample(derivTex, waveSampler, in.base / U.lengths.x, 0);
    let m1 = textureSample(derivTex, waveSampler, in.base / U.lengths.y, 1);
    let m2 = textureSample(derivTex, waveSampler, in.base / U.lengths.z, 2);
    let m = m0 + m1 + m2;

    // Detail lost to mip filtering comes back as roughness
    let fx = length(dpdx(in.base));
    let fy = length(dpdy(in.base));
    let footprint = max(min(fx, fy), max(fx, fy) / 16.0) * TEXELS;
    let lost = smoothstep(vec3f(1.0), vec3f(8.0), vec3f(footprint) / U.lengths.xyz);
    let alpha2 = clamp(0.0006 + dot(lost, U.variance.xyz), 0.0006, 0.2);
    let alpha = sqrt(alpha2);

    // Slopes are measured on the undisplaced surface; the horizontal squeeze steepens them
    let slope = m.xy / max(1.0 + m.z, 0.3);
    var n = normalize(vec3f(-slope.x, 1.0, -slope.y));

    let toEye = U.eye.xyz - in.world;
    let dist = length(toEye);
    let v = toEye / dist;
    let sun = U.sunDir.xyz;
    let sunColor = U.sunColor.rgb;
    // Normals facing away from the viewer would reflect the underside
    n = normalize(n + v * max(0.02 - dot(n, v), 0.0));
    let nv = max(dot(n, v), 0.0);
    let nl = max(dot(n, sun), 0.0);

    // Reflection of the sky, with Fresnel softened by roughness
    let fresnel = 0.02 + 0.98 * pow(1.0 - nv, 5.0 * exp(-2.69 * alpha)) / (1.0 + 22.7 * pow(alpha, 1.5));
    var r = reflect(-v, n);
    r.y = abs(r.y) + 0.01;
    let reflected = sky(normalize(r), false);

    // Sun glitter
    let h = normalize(v + sun);
    let nh = max(dot(n, h), 0.0);
    let denom = nh * nh * (alpha2 - 1.0) + 1.0;
    let ggx = alpha2 / (3.14159265 * denom * denom);
    let fh = 0.02 + 0.98 * pow(1.0 - max(dot(v, h), 0.0), 5.0);
    let specular = sunColor * min(ggx * fh * 0.25 / max(nv, 0.12), 40.0) * step(0.0, dot(n, sun));

    // Light scattered back out of the water: strongest through tall crests
    // seen against the sun
    let ambient = skyGradient(vec3f(0.0, 1.0, 0.0));
    let crest = max(in.world.y, 0.0) * U.misc.x;
    let through = crest * pow(max(dot(sun, -v), 0.0), 4.0) * pow(0.5 - 0.5 * dot(sun, n), 3.0) * 6.0;
    let scatter = SCATTER * sunColor * (through + 0.3 * nv * nv + 0.12 * nl) + DEEP * ambient * 2.0 +
                  SCATTER * ambient * 0.12;

    var color = mix(scatter, reflected, fresnel) + specular;

    // Foam where the three cascades together compress the surface
    let jacobian = m.w - 2.0;
    let foam = smoothstep(0.0, 0.35, U.sunColor.w - jacobian);
    let foamColor = (sunColor * (0.25 + 0.55 * nl) + ambient * 0.7) * 0.8;
    color = mix(color, foamColor, foam * 0.9);

    // Haze towards the horizon
    let haze = sky(normalize(vec3f(-v.x, 0.01, -v.z)), false);
    let f = dist / U.lengths.w;
    color = mix(haze, color, exp(-f * f));
    return vec4f(color, 1.0);
}
)";

        const std::string tonemapCode = std::string(gpu::kFullscreenVS) + sceneDecl + R"(
@group(0) @binding(1) var hdrTex: texture_2d<f32>;

@fragment
fn fs(in: VSOut) -> @location(0) vec4f {
    let x = textureLoad(hdrTex, vec2i(in.pos.xy), 0).rgb * U.variance.w * 0.5;
    let mapped = clamp((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14), vec3f(0.0), vec3f(1.0));
    return vec4f(pow(mapped, vec3f(1.0 / 2.2)), 1.0);
}
)";

        evolvePipeline_ = gpu::computePipeline(device, evolveCode, "Ocean Evolve");
        fftPipeline_ = gpu::computePipeline(device, fftCode, "Ocean FFT");
        assemblePipeline_ = gpu::computePipeline(device, assembleCode, "Ocean Assemble");
        mipPipeline_ = gpu::computePipeline(device, mipCode, "Ocean Mips");

        gpu::RenderPipelineOptions opts;
        opts.format = WGPUTextureFormat_RGBA16Float;
        skyPipeline_ = gpu::renderPipeline(device, skyCode, "Ocean Sky", opts);
        opts.depthFormat = WGPUTextureFormat_Depth32Float;
        oceanPipeline_ = gpu::renderPipeline(device, oceanCode, "Ocean Surface", opts);

        opts.depthFormat = WGPUTextureFormat_Undefined;
        opts.format = window_->surfaceFormat();
        tonemapPipeline_ = gpu::renderPipeline(device, tonemapCode, "Ocean Tonemap", opts);
    }
};
