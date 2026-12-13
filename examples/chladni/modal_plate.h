#pragma once

#include <mgfx/mgfx.h>
#include <webgpu/webgpu.h>
#include <array>
#include <cstdint>
#include <vector>

namespace mgfx {

// Modal synthesis of a vibrating rectangular plate, computed entirely on the GPU.
//
// The plate is a bank of up to 64x64 = 4096 vibration modes. Mode (m, n) has the
// shape cos(m*pi*x) * cos(n*pi*y) (free edges) or sin((m+1)*pi*x) * sin((n+1)*pi*y)
// (pinned edges), and is modelled as a complex one-pole resonator:
//
//     z' = (-decay + i*omega) * z + force
//
// The complex state z of every mode lives in a GPU storage buffer. Each audio
// buffer runs two compute passes:
//
//   1. update - one invocation per mode. Folds strikes (impulses) and the
//               sinusoidal driver into per-mode coefficients for this buffer and
//               advances the stored state to the end of the buffer (closed form,
//               so it is exact for any buffer length).
//   2. synth  - one invocation per audio sample. Sums every mode at that sample,
//               weighted by the mode shape at two pickup positions (left/right).
//
// The per-mode coefficient buffer written by the update pass is also what the
// visualizer reads to compute the vibration amplitude field (the Chladni figure),
// so the picture and the sound come from the same GPU state.
class ModalPlate {
public:
    static constexpr int kSampleRate = 44100;
    static constexpr int kBufferSize = 1024;         // Samples per GPU dispatch
    static constexpr int kGrid = 64;                 // Max mode index per axis
    static constexpr int kMaxModes = kGrid * kGrid;  // 4096
    static constexpr int kMaxStrikes = 4;            // Strikes folded into one buffer
    static constexpr int kWorkgroupSize = 64;

    enum class Edges : uint32_t { Free = 0, Pinned = 1 };

    // Physical parameters. Change freely between buffers: the modal state is a set
    // of phasors, so retuning the plate keeps every mode phase-continuous.
    struct Settings {
        float fundamental = 18.0f;   // Hz, frequency unit of the mode series
        float stiffness = 1.0f;      // Exponent: 1 = stiff plate (f ~ k^2), 0.5 = membrane (f ~ k)
        float aspect = 1.0f;         // Plate width : height
        Edges edges = Edges::Free;
        float damping = 0.6f;        // Decay rate in 1/s at low frequencies
        float dampingHF = 1.2f;      // Extra decay rate per kHz
        float hardness = 6000.0f;    // Mallet hardness: excitation low-pass cutoff in Hz
        int gridSize = kGrid;        // Modes per axis actually simulated (<= kGrid)
        float masterGain = 1.0f;
        float pickupL[2] = {0.23f, 0.31f};
        float pickupR[2] = {0.77f, 0.36f};
    };

    struct ModeInfo {
        float frequency;
        int m;
        int n;
    };

    explicit ModalPlate(Context& ctx);
    ~ModalPlate();

    ModalPlate(const ModalPlate&) = delete;
    ModalPlate& operator=(const ModalPlate&) = delete;

    bool isValid() const { return updatePipeline_ != nullptr && synthPipeline_ != nullptr; }

    Settings settings;

    // Hit the plate at (x, y) in [0,1]^2. velocity is roughly 0..1.
    // Strikes take effect in the next synthesized buffer.
    void strike(float x, float y, float velocity);

    // Sinusoidal driver (the "speaker under the plate" of the classic experiment)
    void setDriveEnabled(bool enabled) { driveEnabled_ = enabled; }
    bool driveEnabled() const { return driveEnabled_; }
    void setDriveFrequency(float hz);
    float driveFrequency() const { return driveFrequency_; }
    void setDriveLevel(float level) { driveLevel_ = level; }
    float driveLevel() const { return driveLevel_; }
    void setDrivePosition(float x, float y);
    const float* drivePosition() const { return drivePos_; }

    // Silence the plate (zeroes the modal state on the next buffer)
    void damp() { clearPending_ = true; }

    // Run the compute passes for one buffer and read the audio back.
    // Returns kBufferSize stereo interleaved frames, valid until the next call.
    const float* synthesize();

    // CPU mirror of the mode table (same formulas as the shader), sorted by
    // frequency. Only modes below the cutoff frequency are listed.
    const std::vector<ModeInfo>& modes();
    float modeFrequency(int m, int n) const;
    float modeDecay(float frequency) const;
    float modeShape(int m, int n, float x, float y) const;
    float maxFrequency() const { return 0.45f * static_cast<float>(kSampleRate); }

    // GPU resources shared with the visualizer
    WGPUBuffer paramsBuffer() const { return paramsBuffer_; }
    WGPUBuffer modeBuffer() const { return modeBuffer_; }
    static const char* shaderPrelude();

    float lastComputeTimeMs() const { return lastComputeTimeMs_; }
    float outputPeak() const { return outputPeak_; }

private:
    struct StrikeGpu {
        float pos[2];
        float amp;
        float offset;
    };

    // Must match `Params` in the shader prelude
    struct Params {
        float sampleRate;
        uint32_t sampleCount;
        uint32_t gridSize;
        uint32_t strikeCount;
        float fundamental;
        float stiffness;
        float aspect;
        uint32_t edges;
        float damping;
        float dampingHF;
        float maxFreq;
        float masterGain;
        float driveFreq;
        float drivePhase;
        float driveAmp;
        float hardness;
        float drivePos[2];
        float pickupL[2];
        float pickupR[2];
        float clearState;
        float pad;
        StrikeGpu strikes[kMaxStrikes];
    };
    static_assert(sizeof(Params) == 160, "Params must match the WGSL struct layout");

    Context& ctx_;

    WGPUShaderModule updateShader_ = nullptr;
    WGPUShaderModule synthShader_ = nullptr;
    WGPUComputePipeline updatePipeline_ = nullptr;
    WGPUComputePipeline synthPipeline_ = nullptr;
    WGPUBindGroupLayout updateLayout_ = nullptr;
    WGPUBindGroupLayout synthLayout_ = nullptr;
    WGPUBindGroup updateBindGroup_ = nullptr;
    WGPUBindGroup synthBindGroup_ = nullptr;

    WGPUBuffer paramsBuffer_ = nullptr;   // Params uniform
    WGPUBuffer stateBuffer_ = nullptr;    // Complex modal state, vec2f per mode
    WGPUBuffer modeBuffer_ = nullptr;     // Per-buffer mode coefficients
    WGPUBuffer strikeBuffer_ = nullptr;   // Per-strike, per-mode impulse phasors
    WGPUBuffer outputBuffer_ = nullptr;   // Stereo samples
    WGPUBuffer stagingBuffer_ = nullptr;  // CPU readback

    std::vector<StrikeGpu> pendingStrikes_;
    bool driveEnabled_ = false;
    float driveFrequency_ = 220.0f;
    float driveLevel_ = 0.5f;
    float drivePos_[2] = {0.5f, 0.5f};
    double drivePhase_ = 0.0;  // In turns, at the start of the next buffer
    bool clearPending_ = false;

    std::vector<float> cpuOutput_;
    float lastComputeTimeMs_ = 0.0f;
    float outputPeak_ = 0.0f;

    // Mode table cache
    std::vector<ModeInfo> modes_;
    Settings modesBuiltFor_{};
    bool modesValid_ = false;

    void createPipelines();
    void createBuffers();
    void writeParams();
};

} // namespace mgfx
