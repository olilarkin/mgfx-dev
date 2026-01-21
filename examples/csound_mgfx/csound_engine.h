// MGFX - CsoundEngine: Csound API wrapper for audio synthesis
// Provides both real-time playback and offline rendering modes

#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

// Forward declare Csound types to avoid header inclusion in public API
struct CSOUND_;
typedef struct CSOUND_ CSOUND;
typedef double MYFLT;

namespace mgfx {

// Configuration for CsoundEngine
struct CsoundConfig {
    uint32_t sampleRate = 48000;  // Desired sample rate (may be overridden by CSD)
    uint32_t ksmps = 50;          // Control samples (50 divides evenly into 400 for 120fps)
    uint32_t numChannels = 2;     // Output channels
    bool realTime = false;        // If true, use real-time audio output
    std::string audioDevice;      // Real-time audio device (empty = default)
};

// CsoundEngine - Wrapper around Csound for synchronized audio generation
//
// Usage (offline):
//   CsoundEngine cs;
//   cs.load("composition.csd");
//   while (!cs.finished()) {
//       cs.performKsmps();
//       const MYFLT* audio = cs.getOutputBuffer();
//       float envelope = cs.getControlChannel("envelope");
//       // Process audio and control data...
//   }
//
// Usage (real-time):
//   CsoundEngine cs({.realTime = true});
//   cs.load("composition.csd");
//   cs.setAudioCallback([](const float* out, size_t frames, int channels) {
//       // Called from audio thread with each buffer
//   });
//   cs.start();  // Begins audio thread
//   // ... later ...
//   cs.stop();
//
class CsoundEngine {
public:
    // Audio callback signature (called from audio thread in real-time mode)
    using AudioCallback = std::function<void(const float* output, size_t frames, int channels)>;

    CsoundEngine(const CsoundConfig& config = {});
    ~CsoundEngine();

    // Non-copyable, moveable
    CsoundEngine(const CsoundEngine&) = delete;
    CsoundEngine& operator=(const CsoundEngine&) = delete;
    CsoundEngine(CsoundEngine&&) noexcept;
    CsoundEngine& operator=(CsoundEngine&&) noexcept;

    // Load a CSD file or string
    // Returns false on error (check lastError() for details)
    bool load(const std::string& csdPath);
    bool loadFromString(const std::string& csdText);

    // Real-time mode: start/stop audio thread
    bool start();  // Returns false if already running or not in real-time mode
    void stop();
    bool isRunning() const;

    // Offline mode: advance one control period (ksmps samples)
    // Returns false if score has ended or error occurred
    bool performKsmps();

    // Get audio output buffer after performKsmps()
    // Buffer contains ksmps * numChannels interleaved samples
    const MYFLT* getOutputBuffer() const;

    // Control channel access (thread-safe, k-rate)
    MYFLT getControlChannel(const char* name) const;
    void setControlChannel(const char* name, MYFLT value);

    // String channel access
    std::string getStringChannel(const char* name) const;
    void setStringChannel(const char* name, const std::string& value);

    // Properties (valid after load())
    uint32_t sampleRate() const;
    uint32_t ksmps() const;
    uint32_t numChannels() const;
    double scoreDuration() const;  // Duration in seconds (0 if unknown)

    // State
    bool finished() const;  // True if score has ended
    double currentTime() const;  // Current playback time in seconds

    // Reset to beginning (reload the CSD)
    bool reset();

    // Set callback for real-time audio output (called from audio thread)
    void setAudioCallback(AudioCallback callback);

    // Error handling
    const std::string& lastError() const;
    bool hasError() const;

    // Get raw Csound instance (for advanced usage)
    CSOUND* rawCsound() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

// Utility: Write audio samples to a WAV file
// samples: interleaved float samples
// Returns false on error
bool writeWavFile(const std::string& path,
                  const std::vector<float>& samples,
                  uint32_t sampleRate,
                  uint32_t numChannels);

// Utility: Read audio samples from a WAV file
// Returns empty vector on error
std::vector<float> readWavFile(const std::string& path,
                               uint32_t* outSampleRate = nullptr,
                               uint32_t* outNumChannels = nullptr);

}  // namespace mgfx
