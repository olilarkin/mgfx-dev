#pragma once

/**
 * @ingroup Optional
 * @file mgfx_player.h
 * @brief Audio file player with transport controls and sample callback
 *
 * Full-featured audio playback with play/pause/stop/seek, volume control,
 * looping, and position tracking. Provides a callback with audio samples
 * during playback for visualization.
 *
 * Complements SfxEngine which is fire-and-forget only.
 *
 * Enable with CMake option: `-DMGFX_ENABLE_SFX=ON`
 */

#include "mgfx_types.h"
#include <cstddef>
#include <functional>
#include <memory>
#include <string>
#include <string_view>

namespace mgfx {

class ResourceManager;
struct AudioData;

/// Audio file player with sample callback for visualization
class MGFX_API AudioPlayer {
public:
    /// Callback invoked with audio samples during playback.
    /// @param samples Interleaved float samples (normalized -1.0 to 1.0)
    /// @param frameCount Number of frames (samples per channel)
    /// @param channels Number of channels (1=mono, 2=stereo)
    /// @note Called from audio thread - must be lock-free
    using SampleCallback = std::function<void(const float* samples,
                                               size_t frameCount,
                                               int channels)>;

    AudioPlayer();
    ~AudioPlayer();

    // Non-copyable
    AudioPlayer(const AudioPlayer&) = delete;
    AudioPlayer& operator=(const AudioPlayer&) = delete;

    /// Check if audio system initialized successfully
    bool isValid() const;

    /// Load a WAV file for playback
    /// @param path Path to WAV file
    /// @return true if loaded successfully
    bool loadWAV(const std::string& path);

    /// Load an audio file for playback (WAV, MP3, OGG)
    /// @param path Path to audio file
    /// @return true if loaded successfully
    bool loadAudio(const std::string& path);

    /// Load an audio file from a ResourceManager virtual path
    /// Supports res:// paths and all resource loading backends.
    /// @param resources ResourceManager to load from
    /// @param path Virtual path (e.g., "res://music/track.mp3")
    /// @return true if loaded successfully
    bool loadAudio(ResourceManager& resources, std::string_view path);

    /// Load from pre-decoded audio data
    /// @param audio Decoded audio data from ResourceManager::loadAudio()
    /// @return true if loaded successfully
    bool loadFromAudioData(const AudioData& audio);

    /// Check if a file is loaded
    bool isLoaded() const;

    // -------------------------------------------------------------------------
    // Transport Controls
    // -------------------------------------------------------------------------

    /// Start or resume playback
    void play();

    /// Pause playback (resume with play())
    void pause();

    /// Stop playback and reset position to start
    void stop();

    /// Check if currently playing
    bool isPlaying() const;

    /// Check if paused (not playing but position > 0)
    bool isPaused() const;

    // -------------------------------------------------------------------------
    // Playback Settings
    // -------------------------------------------------------------------------

    /// Set playback volume (0.0 to 1.0)
    void setVolume(float vol);

    /// Get current volume
    float volume() const;

    /// Enable/disable looping
    void setLooping(bool loop);

    /// Check if looping is enabled
    bool isLooping() const;

    // -------------------------------------------------------------------------
    // Position & Duration
    // -------------------------------------------------------------------------

    /// Get total duration in seconds
    float duration() const;

    /// Get current playback position in seconds
    float position() const;

    /// Seek to position in seconds
    void seek(float seconds);

    // -------------------------------------------------------------------------
    // Audio Info
    // -------------------------------------------------------------------------

    /// Get number of channels (1=mono, 2=stereo)
    int channels() const;

    /// Get sample rate in Hz
    int sampleRate() const;

    // -------------------------------------------------------------------------
    // Visualization Callback
    // -------------------------------------------------------------------------

    /// Set callback to receive audio samples during playback
    /// @param cb Callback function (called from audio thread)
    /// @note The callback must be lock-free for real-time safety
    void setSampleCallback(SampleCallback cb);

    /// Get last error message (if any operation failed)
    std::string lastError() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace mgfx
