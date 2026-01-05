#pragma once

// MGFX Audio Data Bridge
//
// Provides lock-free sharing of audio data between C++ DSP threads and
// JavaScript visualization code. Uses double-buffering with SharedArrayBuffer
// for zero-copy access from JavaScript.
//
// Usage (C++ side - audio thread):
//   mgfx::AudioDataBridge bridge({.fftSize = 1024, .waveformSize = 512});
//   bridge.bindToJS(jsContext);
//
//   // In audio callback (real-time safe):
//   bridge.writeFFT(fftMagnitudes, 1024, 0);      // Left channel
//   bridge.writeFFT(fftMagnitudes, 1024, 1);      // Right channel
//   bridge.writeWaveform(samples, 512, 0);
//   bridge.swapBuffers();  // Make data visible to JS
//
// Usage (JavaScript side):
//   // audioData is automatically exposed
//   function render() {
//       if (audioData.hasNewData()) {
//           const fftL = audioData.getFFT(0);    // Float32Array view
//           const fftR = audioData.getFFT(1);
//           const wave = audioData.getWaveform(0);
//           drawSpectrum(fftL);
//       }
//       requestAnimationFrame(render);
//   }

#ifdef MGFX_HAS_JS

#include "mgfx_types.h"

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>

namespace mgfx {

// Forward declarations
class JsContext;

/// Configuration for audio data bridge
struct AudioBridgeConfig {
    size_t fftSize = 1024;           ///< Number of FFT magnitude bins per channel
    size_t waveformSize = 512;       ///< Number of waveform samples per channel
    size_t numChannels = 2;          ///< Number of audio channels (default: stereo)
    size_t customDataSize = 0;       ///< Extra user-defined data floats
};

/// Header structure at the start of each buffer (readable from JS)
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

/// Bridges audio data from C++ DSP thread to JavaScript visualization.
///
/// Thread-safety:
/// - write*() and swapBuffers() are lock-free and safe to call from audio thread
/// - bindToJS() must be called from UI thread before starting audio
/// - Uses double-buffering: audio writes to back buffer, JS reads from front
class MGFX_API AudioDataBridge {
public:
    /// Create a bridge with the specified configuration.
    /// Allocates aligned memory for double-buffered audio data.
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

    /// Swap front and back buffers, making current writes visible to JS.
    /// Call once per audio block after all writes are complete.
    /// @note Lock-free. Uses memory fence for visibility.
    void swapBuffers();

    // ─────────────────────────────────────────────────────────────────────────
    // Configuration Queries
    // ─────────────────────────────────────────────────────────────────────────

    size_t fftSize() const;
    size_t waveformSize() const;
    size_t numChannels() const;
    size_t customDataSize() const;

    /// Get the current frame counter (for change detection)
    uint32_t frameCounter() const;

    // ─────────────────────────────────────────────────────────────────────────
    // JavaScript Integration (UI thread only)
    // ─────────────────────────────────────────────────────────────────────────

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

    // ─────────────────────────────────────────────────────────────────────────
    // Direct Buffer Access (for advanced use cases)
    // ─────────────────────────────────────────────────────────────────────────

    /// Get pointer to the read buffer (front buffer visible to JS).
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

#endif // MGFX_HAS_JS
