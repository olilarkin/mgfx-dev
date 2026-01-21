#pragma once

#include "mgfx.h"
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
};

// Voice represents a plucked string with multiple harmonics
struct Voice {
    static constexpr int kMaxHarmonics = 32;

    bool active = false;
    float startTime = 0.0f;           // Time when voice was triggered
    float baseFrequency = 0.0f;       // Fundamental frequency
    float pluckPosition = 0.5f;       // 0.0-1.0, where string was plucked
    int stringIndex = 0;              // Which string (for visualization)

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
    static constexpr int kNumStrings = 15;       // Diatonic scale + octave

    // String tuning (C major diatonic scale, 2 octaves)
    // C3, D3, E3, F3, G3, A3, B3, C4, D4, E4, F4, G4, A4, B4, C5
    static constexpr std::array<float, kNumStrings> kStringFrequencies = {
        130.81f,  // C3
        146.83f,  // D3
        164.81f,  // E3
        174.61f,  // F3
        196.00f,  // G3
        220.00f,  // A3
        246.94f,  // B3
        261.63f,  // C4
        293.66f,  // D4
        329.63f,  // E4
        349.23f,  // F4
        392.00f,  // G4
        440.00f,  // A4
        493.88f,  // B4
        523.25f   // C5
    };

    static constexpr std::array<const char*, kNumStrings> kStringNotes = {
        "C3", "D3", "E3", "F3", "G3", "A3", "B3",
        "C4", "D4", "E4", "F4", "G4", "A4", "B4", "C5"
    };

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
    void pluck(int stringIndex, float pluckPosition, float amplitude);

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
    int findFreeVoice();
    void computeHarmonics(Voice& voice, float amplitude);
};

} // namespace mgfx
