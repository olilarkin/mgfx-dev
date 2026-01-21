#pragma once

/**
 * @ingroup Optional
 * @file mgfx_cmajor.h
 * @brief Cmajor JIT audio engine for real-time synthesis and effects
 *
 * Integrates the Cmajor language runtime for tightly synchronized,
 * JIT-compiled audio synthesis and DSP algorithms. Patches are loaded
 * from .cmajorpatch files and render directly in the audio callback.
 *
 * Enable with CMake option: `-DMGFX_ENABLE_CMAJOR=ON`
 */

#include "mgfx_types.h"
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <string_view>

namespace mgfx {

/// Cmajor JIT audio engine for real-time synthesis and effects
class MGFX_API CmajorEngine {
public:
    /// Audio callback for visualization/analysis
    /// @param samples Interleaved float output samples
    /// @param frameCount Number of frames rendered
    /// @param channels Number of output channels
    /// @note Called from audio thread - must be lock-free
    using AudioCallback = std::function<void (const float* samples,
                                              size_t frameCount,
                                              int channels)>;

    /// Configuration for the engine
    struct Config {
        std::string libraryPath;        ///< Path to libCmajPerformer.dylib
        int sampleRate = 44100;         ///< Sample rate in Hz
        int blockSize = 256;            ///< Max frames per block
        int inputChannels = 0;          ///< Number of input channels
        int outputChannels = 2;         ///< Number of output channels
    };

    /// Create engine with configuration
    /// @param config Engine configuration including library path
    explicit CmajorEngine (const Config& config);
    ~CmajorEngine();

    // Non-copyable
    CmajorEngine (const CmajorEngine&) = delete;
    CmajorEngine& operator= (const CmajorEngine&) = delete;

    /// Check if engine initialized successfully
    bool isValid() const;

    /// Get initialization error message (if any)
    std::string lastError() const;

    // -------------------------------------------------------------------------
    // Patch Loading
    // -------------------------------------------------------------------------

    /// Load a Cmajor patch from file
    /// @param patchPath Path to .cmajorpatch file
    /// @param synchronous If true, block until loaded; if false, load in background
    /// @return true if loading started successfully
    bool loadPatch (const std::string& patchPath, bool synchronous = true);

    /// Unload the current patch
    void unload();

    /// Check if a patch is loaded and ready to play
    bool isLoaded() const;

    /// Check if the patch is currently playable
    bool isPlayable() const;

    /// Get the loaded patch name
    std::string patchName() const;

    /// Get patch description
    std::string patchDescription() const;

    /// Enable/disable auto-rebuild when patch files change
    void setAutoRebuild (bool enable);

    // -------------------------------------------------------------------------
    // Playback Control
    // -------------------------------------------------------------------------

    /// Start audio processing
    void start();

    /// Stop audio processing
    void stop();

    /// Check if audio is running
    bool isRunning() const;

    // -------------------------------------------------------------------------
    // Audio Settings
    // -------------------------------------------------------------------------

    /// Set output volume (0.0 to 1.0)
    void setVolume (float vol);

    /// Get current volume
    float volume() const;

    /// Get sample rate
    int sampleRate() const;

    /// Get number of output channels
    int outputChannels() const;

    // -------------------------------------------------------------------------
    // MIDI Input
    // -------------------------------------------------------------------------

    /// Send a MIDI message to the patch
    /// @param data MIDI message bytes
    /// @param length Number of bytes (1-3 for short messages)
    /// @param frameOffset Frame offset within current block (0 = start)
    void sendMIDI (const uint8_t* data, uint32_t length, uint32_t frameOffset = 0);

    /// Send a note on message
    void sendNoteOn (int channel, int note, int velocity);

    /// Send a note off message
    void sendNoteOff (int channel, int note, int velocity = 0);

    /// Send a control change message
    void sendCC (int channel, int controller, int value);

    /// Send a pitch bend message
    /// @param channel MIDI channel (0-15)
    /// @param value Pitch bend value (0-16383, center = 8192)
    void sendPitchBend (int channel, int value);

    // -------------------------------------------------------------------------
    // Parameter Control
    // -------------------------------------------------------------------------

    /// Set a parameter value by endpoint ID
    /// @param endpointID Cmajor endpoint identifier
    /// @param value Parameter value
    /// @param framesToReach Frames to ramp to value (0 = immediate)
    void setParameter (std::string_view endpointID, float value, uint32_t framesToReach = 0);

    /// Post an event to an endpoint
    /// @param endpointID Cmajor endpoint identifier
    /// @param value Event value (can be complex JSON-like structure)
    void postEvent (std::string_view endpointID, const std::string& value);

    // -------------------------------------------------------------------------
    // Callbacks
    // -------------------------------------------------------------------------

    /// Set callback to receive rendered audio samples
    /// @param cb Callback function (called from audio thread)
    void setAudioCallback (AudioCallback cb);

    // -------------------------------------------------------------------------
    // Statistics
    // -------------------------------------------------------------------------

    /// Get number of samples played since start
    uint64_t samplesPlayed() const;

    /// Get number of buffer underruns
    uint64_t underruns() const;

    /// Reset statistics counters
    void resetStats();

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace mgfx
