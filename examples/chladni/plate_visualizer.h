#pragma once

#include <mgfx/mgfx.h>
#include "modal_plate.h"
#include <webgpu/webgpu.h>
#include <array>
#include <cstdint>

namespace mgfx {

// Draws the plate and the sand on it, using the modal state that ModalPlate
// keeps on the GPU. Per frame it runs four compute passes:
//
//   1. stats  - mean square vibration amplitude of the whole plate
//   2. rows   - first half of a separable transform: for each field column x and
//               mode row n, sum the modes over m
//   3. field  - second half: sum over n to get the vibration amplitude at every
//               field texel. Splitting the sum this way costs FIELD^2 * 64 terms
//               instead of FIELD^2 * 4096.
//   4. sand   - each grain takes a random step proportional to the local
//               amplitude, so grains gather where the plate stands still: the
//               nodal lines of the Chladni figure.
//
// Rendering is two draws into the window's render pass: the plate (a quad
// shaded from the amplitude field) and the grains (instanced additive quads).
class PlateVisualizer {
public:
    static constexpr int kFieldSize = 512;
    static constexpr int kMaxParticles = 400000;
    static constexpr int kMaxRipples = 4;

    struct Settings {
        int particleCount = 200000;
        float sandSpeed = 0.006f;      // Step per frame at 60 fps, in plate widths
        float sandSettle = 0.2f;       // Drift toward quieter regions (0 = pure random walk)
        float sandSpread = 0.15f;      // Residual jostling, sets the width of the sand lines
        float pointSize = 1.1f;        // Grain radius in logical pixels
        float sandBrightness = 0.14f;
        float fieldOpacity = 0.35f;    // Strength of the amplitude field tint
    };

    PlateVisualizer(Context& ctx, Window* window, ModalPlate& plate);
    ~PlateVisualizer();

    PlateVisualizer(const PlateVisualizer&) = delete;
    PlateVisualizer& operator=(const PlateVisualizer&) = delete;

    bool isValid() const { return platePipeline_ != nullptr && grainPipeline_ != nullptr; }

    Settings settings;

    // Run the compute passes for this frame
    void update(float deltaTime);

    // Draw into a render pass. The plate fills the given rectangle (pixels).
    void render(WGPURenderPassEncoder pass, float x, float y, float width, float height,
                float targetWidth, float targetHeight, float displayScale);

    // Spread the sand evenly over the plate again
    void scatter();

    // Expanding ring drawn where the plate was struck
    void addRipple(float x, float y, float strength);

private:
    // Must match `Vis` in the shader
    struct VisParams {
        float viewport[2];
        uint32_t fieldSize;
        uint32_t particleCount;
        uint32_t frame;
        float sandStep;
        float sandSettle;
        float pointSize;
        float fieldOpacity;
        float time;
        float driveOn;
        float sandBrightness;
        float sandSpread;
        float pad[3];
        float ripples[kMaxRipples][4];  // x, y, age (s), strength
    };
    static_assert(sizeof(VisParams) == 128, "VisParams must match the WGSL struct layout");

    Context& ctx_;
    Window* window_;
    ModalPlate& plate_;

    WGPUShaderModule statsShader_ = nullptr;
    WGPUShaderModule rowsShader_ = nullptr;
    WGPUShaderModule fieldShader_ = nullptr;
    WGPUShaderModule sandShader_ = nullptr;
    WGPUShaderModule renderShader_ = nullptr;

    WGPUComputePipeline statsPipeline_ = nullptr;
    WGPUComputePipeline rowsPipeline_ = nullptr;
    WGPUComputePipeline fieldPipeline_ = nullptr;
    WGPUComputePipeline sandPipeline_ = nullptr;
    WGPURenderPipeline platePipeline_ = nullptr;
    WGPURenderPipeline grainPipeline_ = nullptr;

    WGPUBindGroupLayout transformLayout_ = nullptr;  // params, read, read_write
    WGPUBindGroupLayout sandLayout_ = nullptr;
    WGPUBindGroupLayout renderLayout_ = nullptr;

    WGPUBindGroup statsBindGroup_ = nullptr;
    WGPUBindGroup rowsBindGroup_ = nullptr;
    WGPUBindGroup fieldBindGroup_ = nullptr;
    WGPUBindGroup sandBindGroup_ = nullptr;
    WGPUBindGroup renderBindGroup_ = nullptr;

    WGPUBuffer visBuffer_ = nullptr;       // VisParams uniform
    WGPUBuffer statsBuffer_ = nullptr;     // vec4f: mean square amplitude
    WGPUBuffer rowsBuffer_ = nullptr;      // vec4f, kFieldSize x kGrid
    WGPUBuffer fieldBuffer_ = nullptr;     // f32, kFieldSize x kFieldSize
    WGPUBuffer particleBuffer_ = nullptr;  // vec4f per grain: x, y, energy, unused

    VisParams vis_{};
    std::array<std::array<float, 4>, kMaxRipples> ripples_{};
    int nextRipple_ = 0;
    float time_ = 0.0f;
    uint32_t frame_ = 0;

    void createPipelines();
    void createBuffers();
    void writeVisParams();
};

} // namespace mgfx
