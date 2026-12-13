#pragma once

/**
 * @ingroup Optional
 * @file mgfx_sfx.h
 * @brief Simple sound effects system using SDL3 audio
 *
 * Fire-and-forget sound effect playback for games and applications.
 * Supports WAV, MP3, OGG, and FLAC loading and mixing multiple simultaneous sounds.
 *
 * Enable with CMake option: `-DMGFX_ENABLE_SFX=ON`
 */

#include "mgfx_types.h"
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace mgfx {

class SfxEngine;
class ResourceManager;
struct AudioData;

/// A loaded sound effect that can be played multiple times
class MGFX_API SoundEffect {
public:
    ~SoundEffect();

    // Non-copyable, movable
    SoundEffect(const SoundEffect&) = delete;
    SoundEffect& operator=(const SoundEffect&) = delete;
    SoundEffect(SoundEffect&&) noexcept;
    SoundEffect& operator=(SoundEffect&&) noexcept;

    /// Check if sound loaded successfully
    bool isValid() const;

    /// Get duration in seconds
    float duration() const;

private:
    friend class SfxEngine;
    struct Impl;
    std::unique_ptr<Impl> impl_;
    SoundEffect();
};

/// Simple sound effects engine for fire-and-forget audio playback
class MGFX_API SfxEngine {
public:
    SfxEngine();
    ~SfxEngine();

    // Non-copyable, movable
    SfxEngine(const SfxEngine&) = delete;
    SfxEngine& operator=(const SfxEngine&) = delete;
    SfxEngine(SfxEngine&&) noexcept;
    SfxEngine& operator=(SfxEngine&&) noexcept;

    /// Check if audio system initialized successfully
    bool isValid() const;

    /// Load a sound effect from an audio file (WAV, MP3, OGG, FLAC)
    /// @param path Path to audio file
    /// @return Sound effect (check isValid() for success)
    std::unique_ptr<SoundEffect> loadAudio(const std::string& path);

    /// Load a sound effect from a ResourceManager virtual path
    /// Supports res:// paths and all resource loading backends.
    /// @param resources ResourceManager to load from
    /// @param path Virtual path (e.g., "res://sounds/click.wav")
    /// @return Sound effect (check isValid() for success)
    std::unique_ptr<SoundEffect> loadAudio(ResourceManager& resources, std::string_view path);

    /// Create a sound effect from pre-decoded audio data
    /// @param audio Decoded audio data from ResourceManager::loadAudio()
    /// @return Sound effect (check isValid() for success)
    std::unique_ptr<SoundEffect> loadFromAudioData(const AudioData& audio);

    /// Play a sound effect (fire-and-forget)
    /// @param sfx Sound effect to play
    /// @param volume Volume multiplier (0.0 to 1.0)
    void play(SoundEffect* sfx, float volume = 1.0f);

    /// Set master volume for all sounds
    /// @param volume Master volume (0.0 to 1.0)
    void setMasterVolume(float volume);

    /// Get current master volume
    float masterVolume() const;

    /// Stop all currently playing sounds
    void stopAll();

    /// Get last error message (if any operation failed)
    std::string lastError() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace mgfx
