#pragma once

#include <mgfx/mgfx.h>
#include <webgpu/webgpu.h>
#include <array>
#include <cstdint>
#include <functional>
#include <vector>

namespace mgfx {

// Oscillator parameters for additive synthesis
struct Oscillator {
    float frequency = 0.0f;   // Hz
    float amplitude = 0.0f;   // 0.0 - 1.0
    float phase = 0.0f;       // 0.0 - 1.0
    float decay = 0.0f;       // Decay rate (higher = faster decay)
    uint32_t startSample = 0; // Sample offset within buffer (for sample-accurate timing)
    uint32_t sampleAge = 0;   // Total samples elapsed at buffer start (for attack ramp)
    float padding[2] = {};    // Pad to 32 bytes for GPU alignment
};

// Voice represents a plucked string with multiple harmonics
struct Voice {
    static constexpr int kMaxHarmonics = 32;

    bool active = false;
    float startTime = 0.0f;           // Time when voice was triggered
    float baseFrequency = 0.0f;       // Fundamental frequency
    float pluckPosition = 0.5f;       // 0.0-1.0, where string was plucked
    int stringIndex = 0;              // Which string (for visualization)
    uint32_t startSampleOffset = 0;   // Sample offset for sample-accurate timing
    uint32_t samplesElapsed = 0;      // Total samples since voice started (for attack ramp)

    // Harmonic amplitudes (computed from pluck position)
    std::array<float, kMaxHarmonics> harmonicAmplitudes{};
    std::array<float, kMaxHarmonics> harmonicDecays{};
};

// GPU audio synthesizer using WebGPU compute shaders
class GPUSynthesizer {
public:
    static constexpr int kSampleRate = 44100;
    static constexpr int kBufferSize = 1024;     // Samples per GPU dispatch
    static constexpr int kMaxVoices = 16;        // More voices for autoharp chords
    static constexpr int kMaxOscillators = kMaxVoices * Voice::kMaxHarmonics;
    static constexpr int kWorkgroupSize = 64;
    static constexpr int kNumStrings = 15;       // Scale + extended range

    // Scale definitions
    enum class Scale {
        CMajor,           // Western diatonic
        Hijaz,            // Arabic maqam - augmented 2nd
        Bayati,           // Arabic maqam - neutral tone approximation
        PhrygianDominant, // Flamenco/Middle Eastern
        DoubleHarmonic,   // Byzantine/Arabic
        HungarianMinor,   // Eastern European
        NumScales
    };

    static const char* scaleName(Scale s);
    static std::array<float, kNumStrings> getScaleFrequencies(Scale s);
    static std::array<const char*, kNumStrings> getScaleNotes(Scale s);

    explicit GPUSynthesizer(Context& ctx);
    ~GPUSynthesizer();

    // Non-copyable
    GPUSynthesizer(const GPUSynthesizer&) = delete;
    GPUSynthesizer& operator=(const GPUSynthesizer&) = delete;

    bool isValid() const { return computePipeline_ != nullptr; }

    // Trigger a pluck on a string
    // stringIndex: 0-5 (E2 to E4)
    // pluckPosition: 0.0-1.0 (where on string, 0.5 = middle)
    // amplitude: 0.0-1.0 (how hard)
    // sampleOffset: sample offset within current buffer for sample-accurate timing (0 = immediate)
    void pluck(int stringIndex, float pluckPosition, float amplitude, uint32_t sampleOffset = 0);

    // Run the compute shader and get audio samples
    // Returns pointer to stereo interleaved samples (kBufferSize * 2 floats)
    // The pointer is valid until the next call to synthesize()
    const float* synthesize();

    // Get current time (for visualization sync)
    float currentTime() const { return currentTime_; }

    // Get voice state (for visualization)
    const std::array<Voice, kMaxVoices>& voices() const { return voices_; }

    // Global damping control (0.0 = no extra damping, higher = more)
    void setDamping(float damping) { extraDamping_ = damping; }
    float damping() const { return extraDamping_; }

    // Sympathetic resonance
    void setResonanceEnabled(bool enabled) { resonanceEnabled_ = enabled; }
    bool resonanceEnabled() const { return resonanceEnabled_; }
    void setResonanceAmount(float amount) { resonanceAmount_ = std::clamp(amount, 0.0f, 1.0f); }
    float resonanceAmount() const { return resonanceAmount_; }

    // Scale selection
    void setScale(Scale scale);
    Scale scale() const { return currentScale_; }
    const std::array<float, kNumStrings>& stringFrequencies() const { return stringFrequencies_; }
    const std::array<const char*, kNumStrings>& stringNotes() const { return stringNotes_; }

    // Performance stats
    float lastComputeTimeMs() const { return lastComputeTimeMs_; }

private:
    Context& ctx_;

    // WebGPU resources
    WGPUShaderModule computeShader_ = nullptr;
    WGPUComputePipeline computePipeline_ = nullptr;
    WGPUBindGroupLayout bindGroupLayout_ = nullptr;

    // Buffers
    WGPUBuffer uniformBuffer_ = nullptr;      // Time offset, sample count, etc.
    WGPUBuffer oscillatorBuffer_ = nullptr;   // Oscillator parameters
    WGPUBuffer outputBuffer_ = nullptr;       // GPU output (stereo samples)
    WGPUBuffer stagingBuffer_ = nullptr;      // For CPU readback

    // Bind groups for ping-pong (not needed for output-only, but keeping for future)
    WGPUBindGroup bindGroup_ = nullptr;

    // Voice management
    std::array<Voice, kMaxVoices> voices_{};
    float currentTime_ = 0.0f;
    float extraDamping_ = 0.0f;

    // Sympathetic resonance state
    bool resonanceEnabled_ = false;
    float resonanceAmount_ = 0.5f;
    std::array<float, kNumStrings> sympatheticEnergy_{};  // Accumulated energy per string
    static constexpr float kResonanceDecay = 0.995f;       // Energy decay per buffer
    static constexpr float kResonanceMaxEnergy = 0.3f;     // Cap to prevent feedback
    static constexpr float kResonanceBuildupRate = 0.02f;  // How fast energy accumulates

    // Scale state
    Scale currentScale_ = Scale::CMajor;
    std::array<float, kNumStrings> stringFrequencies_;
    std::array<const char*, kNumStrings> stringNotes_;

    // CPU-side output buffer
    std::vector<float> cpuOutputBuffer_;

    // Stats
    float lastComputeTimeMs_ = 0.0f;

    // Uniform data structure (must match shader)
    struct Uniforms {
        float timeOffset;
        uint32_t sampleCount;
        uint32_t oscillatorCount;
        float sampleRate;
        float masterGain;      // Auto-adjusted based on active voices
        float padding[3];      // Align to 16 bytes
    };

    void createComputePipeline();
    void createBuffers();
    void updateOscillators();
    void updateResonance();  // Compute sympathetic resonance
    int findFreeVoice();
    void computeHarmonics(Voice& voice, float amplitude);
};

} // namespace mgfx
