#pragma once

/**
 * @ingroup Optional
 * @file mgfx_chuck.h
 * @brief Chuck audio language integration for real-time and offline audio synthesis
 *
 * Integrates the Chuck programming language as an audio synthesis engine within MGFX.
 * Supports both real-time audio output via SDL3 and offline rendering for video production.
 *
 * Features:
 * - Compile and run Chuck code from strings or files
 * - Real-time audio via SDL3 audio callback
 * - Offline rendering with deterministic audio/visual sync
 * - Lock-free sync data for beat/tempo-synced visuals
 * - Global variable communication between C++ and Chuck
 *
 * Enable with CMake option: `-DMGFX_ENABLE_CHUCK=ON`
 *
 * @example Real-time usage:
 * ```cpp
 * mgfx::Chuck chuck;
 * chuck.compileCode(R"(
 *     SinOsc s => dac;
 *     440 => s.freq;
 *     1::second => now;
 * )");
 * chuck.start();  // Start real-time audio
 * // ... render loop with syncData() for visuals
 * chuck.stop();
 * ```
 *
 * @example Offline usage:
 * ```cpp
 * mgfx::Chuck chuck({.realtime = false});
 * chuck.compileCode("...");
 * while (frameCount < maxFrames) {
 *     auto audio = chuck.advanceFrame(60);  // Advance for 60fps
 *     writer.write(audio);
 *     renderFrame(chuck.syncData());
 * }
 * ```
 */

// Export macro for shared library builds
#if defined(_WIN32)
  #if defined(MGFX_EXPORTS)
    #define MGFX_CHUCK_API __declspec(dllexport)
  #elif defined(MGFX_SHARED)
    #define MGFX_CHUCK_API __declspec(dllimport)
  #else
    #define MGFX_CHUCK_API
  #endif
#else
  #if defined(MGFX_EXPORTS)
    #define MGFX_CHUCK_API __attribute__((visibility("default")))
  #else
    #define MGFX_CHUCK_API
  #endif
#endif

#include <atomic>
#include <memory>
#include <string>
#include <vector>

namespace mgfx {

/// Configuration for Chuck audio engine
struct ChuckConfig {
    int sampleRate = 44100;       ///< Audio sample rate in Hz
    int inputChannels = 0;        ///< Number of input channels (0 = no mic input)
    int outputChannels = 2;       ///< Number of output channels
    int bufferSize = 256;         ///< Audio buffer size in frames
    bool realtime = true;         ///< Use real-time audio (false for offline rendering)
    bool vmHalt = false;          ///< Halt VM when no shreds running
};

/// Synchronization data for beat/tempo-synced visuals
/// All members are atomic for lock-free reading from the render thread.
struct ChuckSyncData {
    std::atomic<double> time{0.0};        ///< Current time in seconds
    std::atomic<float> beat{0.0f};        ///< Current beat number (0.0, 1.0, 2.0, ...)
    std::atomic<int> bar{0};              ///< Current bar/measure number
    std::atomic<float> phase{0.0f};       ///< Phase within current beat (0.0 to 1.0)
    std::atomic<float> bpm{120.0f};       ///< Tempo in beats per minute
    std::atomic<uint64_t> samplePos{0};   ///< Sample position since start
};

/// Chuck audio language integration for MGFX
///
/// Provides a C++ wrapper around the ChucK audio programming language,
/// enabling real-time and offline audio synthesis for graphics applications.
class MGFX_CHUCK_API Chuck {
public:
    /// Create a Chuck audio engine with the specified configuration
    explicit Chuck(const ChuckConfig& config = {});
    ~Chuck();

    // Non-copyable, movable
    Chuck(const Chuck&) = delete;
    Chuck& operator=(const Chuck&) = delete;
    Chuck(Chuck&&) noexcept;
    Chuck& operator=(Chuck&&) noexcept;

    // ─────────────────────────────────────────────────────────────────────────
    // Initialization
    // ─────────────────────────────────────────────────────────────────────────

    /// Check if the Chuck engine initialized successfully
    bool isValid() const;

    /// Get the sample rate
    int sampleRate() const;

    /// Get the number of output channels
    int outputChannels() const;

    // ─────────────────────────────────────────────────────────────────────────
    // Code Compilation
    // ─────────────────────────────────────────────────────────────────────────

    /// Compile and spork Chuck code from a string
    /// @param code Chuck source code
    /// @param args Optional arguments (colon-separated, e.g., "1:foo:bar")
    /// @return true if compilation succeeded
    bool compileCode(const std::string& code, const std::string& args = "");

    /// Compile and spork Chuck code from a file
    /// @param path Path to .ck file
    /// @param args Optional arguments (colon-separated)
    /// @return true if compilation succeeded
    bool compileFile(const std::string& path, const std::string& args = "");

    /// Remove all currently running shreds
    void removeAllShreds();

    // ─────────────────────────────────────────────────────────────────────────
    // Real-Time Audio (call from main thread)
    // ─────────────────────────────────────────────────────────────────────────

    /// Start real-time audio output via SDL3
    /// Only valid when config.realtime is true.
    bool start();

    /// Stop real-time audio output
    void stop();

    /// Check if audio is currently running
    bool isRunning() const;

    // ─────────────────────────────────────────────────────────────────────────
    // Offline Rendering (call from render thread)
    // ─────────────────────────────────────────────────────────────────────────

    /// Advance Chuck by one video frame's worth of audio
    /// Returns the generated audio samples (interleaved, float32).
    /// Only valid when config.realtime is false.
    /// @param fps Video frame rate (e.g., 60)
    /// @return Audio samples for this frame
    std::vector<float> advanceFrame(int fps);

    /// Advance Chuck by a specific number of samples
    /// @param numSamples Number of audio frames to generate
    /// @return Audio samples (interleaved)
    std::vector<float> advanceSamples(size_t numSamples);

    // ─────────────────────────────────────────────────────────────────────────
    // Synchronization Data (lock-free, call from any thread)
    // ─────────────────────────────────────────────────────────────────────────

    /// Get synchronization data for beat-synced visuals
    /// The returned reference is valid for the lifetime of this Chuck instance.
    /// All atomic members can be read from any thread without locks.
    const ChuckSyncData& syncData() const;

    // ─────────────────────────────────────────────────────────────────────────
    // Global Variable Communication
    // ─────────────────────────────────────────────────────────────────────────

    /// Set a global float variable in Chuck
    /// @param name Variable name (must be declared as "global float name" in Chuck)
    /// @param value Value to set
    /// @return true if the variable exists
    bool setGlobalFloat(const std::string& name, float value);

    /// Get a global float variable from Chuck
    /// @param name Variable name
    /// @return Value, or 0.0 if not found
    float getGlobalFloat(const std::string& name);

    /// Set a global int variable in Chuck
    bool setGlobalInt(const std::string& name, int value);

    /// Get a global int variable from Chuck
    int getGlobalInt(const std::string& name);

    /// Set a global string variable in Chuck
    bool setGlobalString(const std::string& name, const std::string& value);

    /// Get a global string variable from Chuck
    std::string getGlobalString(const std::string& name);

    /// Broadcast a global event in Chuck
    /// @param name Event name (must be declared as "global Event name" in Chuck)
    void broadcastGlobalEvent(const std::string& name);

    /// Signal a global event in Chuck (wakes one waiting shred)
    void signalGlobalEvent(const std::string& name);

    // ─────────────────────────────────────────────────────────────────────────
    // Error Handling
    // ─────────────────────────────────────────────────────────────────────────

    /// Get the last error message
    std::string lastError() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

/// Simple WAV file writer for offline audio output
class MGFX_CHUCK_API ChuckAudioWriter {
public:
    /// Create a WAV writer
    /// @param path Output file path (should end in .wav)
    /// @param sampleRate Sample rate in Hz
    /// @param channels Number of audio channels
    ChuckAudioWriter(const std::string& path, int sampleRate, int channels);
    ~ChuckAudioWriter();

    // Non-copyable
    ChuckAudioWriter(const ChuckAudioWriter&) = delete;
    ChuckAudioWriter& operator=(const ChuckAudioWriter&) = delete;

    /// Check if the writer is valid and ready
    bool isValid() const;

    /// Write audio samples
    /// @param samples Interleaved float samples
    /// @return true if write succeeded
    bool write(const std::vector<float>& samples);

    /// Write audio samples from raw buffer
    /// @param samples Pointer to float samples
    /// @param count Number of samples (frames * channels)
    bool write(const float* samples, size_t count);

    /// Close the file and finalize the WAV header
    void close();

    /// Get total samples written
    size_t samplesWritten() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace mgfx
