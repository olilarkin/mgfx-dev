#pragma once

// MGFX Audio Data Bridge
//
// Provides lock-free sharing of audio data between C++ audio threads and
// consumers (C++ visualization, JavaScript, etc.) via triple-buffering.
//
// Usage (C++ side - audio thread):
//   mgfx::AudioDataBridge bridge({.fftSize = 1024, .waveformSize = 512});
//
//   // In audio callback (real-time safe):
//   bridge.writeFFT(fftMagnitudes, 1024, 0);      // Left channel
//   bridge.writeFFT(fftMagnitudes, 1024, 1);      // Right channel
//   bridge.writeWaveform(samples, 512, 0);
//   bridge.swapBuffers();  // Make data visible to readers
//
// Usage (C++ side - UI thread):
//   if (bridge.hasNewData()) {
//       auto fft = bridge.readFFT(0);    // std::span<const float>
//       auto wave = bridge.readWaveform(0);
//       drawSpectrum(fft.data(), fft.size());
//   }
//
// Usage (JavaScript side - requires MGFX_HAS_JS):
//   bridge.bindToJS(jsContext);
//   // In JS: audioData.getFFT(0), audioData.getWaveform(0), etc.

#include "mgfx_types.h"

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>

#if __cplusplus >= 202002L
#include <span>
#endif

namespace mgfx {

#ifdef MGFX_HAS_JS
class JsContext;
#endif

/// Configuration for audio data bridge
struct AudioBridgeConfig {
    size_t fftSize = 1024;           ///< Number of FFT magnitude bins per channel
    size_t waveformSize = 512;       ///< Number of waveform samples per channel
    size_t numChannels = 2;          ///< Number of audio channels (default: stereo)
    size_t customDataSize = 0;       ///< Extra user-defined data floats
};

/// Header structure at the start of each buffer
struct AudioDataHeader {
    uint32_t fftSize;           ///< FFT bin count
    uint32_t waveformSize;      ///< Waveform sample count
    uint32_t numChannels;       ///< Channel count
    uint32_t frameCounter;      ///< Incremented on each swap (for change detection)
    uint32_t customDataSize;    ///< Custom data float count
    uint32_t fftOffset;         ///< Byte offset to FFT data
    uint32_t waveformOffset;    ///< Byte offset to waveform data
    uint32_t customOffset;      ///< Byte offset to custom data
};

/// Triple-buffered bridge for lock-free audio data sharing.
///
/// Thread-safety:
/// - write*() and swapBuffers() are lock-free and safe to call from audio thread
/// - Use one audio producer and one UI consumer (including JS).
/// - bindToJS() must be called from UI thread before starting audio
/// - Poll hasNewData() or frameCounter() before each UI update. Either call selects
///   the latest complete frame. All read methods, spans and pointers then use that
///   frame until the next poll, even across any number of audio swaps.
/// - Without polling, each read acquires the latest frame. Its view lasts until
///   the next UI read or poll. Copy data to retain it beyond that point.
class MGFX_API AudioDataBridge {
public:
    /// Create a bridge with the specified configuration.
    /// Allocates aligned memory for triple-buffered audio data.
    explicit AudioDataBridge(const AudioBridgeConfig& config = {});
    ~AudioDataBridge();

    // Non-copyable
    AudioDataBridge(const AudioDataBridge&) = delete;
    AudioDataBridge& operator=(const AudioDataBridge&) = delete;

    // Movable
    AudioDataBridge(AudioDataBridge&&) noexcept;
    AudioDataBridge& operator=(AudioDataBridge&&) noexcept;

    // ─────────────────────────────────────────────────────────────────────────
    // C++ Audio Thread API (lock-free, real-time safe)
    // ─────────────────────────────────────────────────────────────────────────

    /// Write FFT magnitude data for a channel.
    /// @param magnitudes Normalized magnitude values (typically 0.0 to 1.0)
    /// @param count Number of values to write (clamped to fftSize)
    /// @param channel Channel index (0 = left, 1 = right, etc.)
    /// @note Call from audio thread. Lock-free.
    void writeFFT(const float* magnitudes, size_t count, size_t channel = 0);

    /// Write raw waveform samples for a channel.
    /// @param samples Sample values (typically -1.0 to 1.0)
    /// @param count Number of samples to write (clamped to waveformSize)
    /// @param channel Channel index
    /// @note Call from audio thread. Lock-free.
    void writeWaveform(const float* samples, size_t count, size_t channel = 0);

    /// Write custom data (e.g., RMS levels, envelope followers).
    /// @param data Custom float values
    /// @param count Number of values to write
    /// @param offset Offset into custom data area
    /// @note Call from audio thread. Lock-free.
    void writeCustom(const float* data, size_t count, size_t offset = 0);

    /// Publish the current frame and take a free buffer for the next block.
    /// Call once per audio block after all writes are complete.
    /// @note Lock-free. Write buffer pointers expire on publication.
    void swapBuffers();

    // ─────────────────────────────────────────────────────────────────────────
    // C++ Read API (UI thread)
    // ─────────────────────────────────────────────────────────────────────────

    /// Check if new data is available since last call.
    /// @return true if frameCounter has changed since last check.
    bool hasNewData();

#if __cplusplus >= 202002L
    /// Read FFT magnitude data for a channel (UI thread).
    /// @param channel Channel index (0 = left, 1 = right, etc.)
    /// @return span of magnitude floats, or empty span if channel is invalid
    std::span<const float> readFFT(size_t channel = 0) const;

    /// Read waveform data for a channel (UI thread).
    /// @param channel Channel index
    /// @return span of sample floats, or empty span if channel is invalid
    std::span<const float> readWaveform(size_t channel = 0) const;

    /// Read custom data (UI thread).
    /// @return span of custom data floats, or empty span if no custom data
    std::span<const float> readCustom() const;
#endif

    /// Read FFT data as raw pointer + size (UI thread).
    /// @param channel Channel index
    /// @param[out] outSize Number of floats available
    /// @return Pointer to FFT data, or nullptr if channel is invalid
    const float* readFFTPtr(size_t channel, size_t& outSize) const;

    /// Read waveform data as raw pointer + size (UI thread).
    /// @param channel Channel index
    /// @param[out] outSize Number of floats available
    /// @return Pointer to waveform data, or nullptr if channel is invalid
    const float* readWaveformPtr(size_t channel, size_t& outSize) const;

    /// Read custom data as raw pointer + size (UI thread).
    /// @param[out] outSize Number of floats available
    /// @return Pointer to custom data, or nullptr if no custom data
    const float* readCustomPtr(size_t& outSize) const;

    // ─────────────────────────────────────────────────────────────────────────
    // Configuration Queries
    // ─────────────────────────────────────────────────────────────────────────

    size_t fftSize() const;
    size_t waveformSize() const;
    size_t numChannels() const;
    size_t customDataSize() const;

    /// Select the latest complete frame and return its counter (UI thread).
    uint32_t frameCounter() const;

    // ─────────────────────────────────────────────────────────────────────────
    // JavaScript Integration (UI thread only, requires MGFX_HAS_JS)
    // ─────────────────────────────────────────────────────────────────────────

#ifdef MGFX_HAS_JS
    /// Bind this bridge to a JavaScript context.
    /// Exposes the audio data as a global object with the specified name.
    /// @param js The JsContext to bind to
    /// @param name Global variable name in JavaScript (default: "audioData")
    /// @note Call from UI thread before starting audio processing.
    void bindToJS(JsContext& js, const char* name = "audioData");

    /// Unbind from JavaScript context.
    void unbindFromJS();

    /// Check if bound to a JavaScript context
    bool isBound() const;
#endif

    // ─────────────────────────────────────────────────────────────────────────
    // Direct Buffer Access (for advanced use cases)
    // ─────────────────────────────────────────────────────────────────────────

    /// Get pointer to the read buffer (front buffer).
    /// @note The buffer layout is: [Header][FFT ch0][FFT ch1]...[Wave ch0][Wave ch1]...[Custom]
    const void* readBuffer() const;

    /// Get pointer to the write buffer (back buffer for audio thread).
    void* writeBuffer();

    /// Get total buffer size in bytes
    size_t bufferSize() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace mgfx
