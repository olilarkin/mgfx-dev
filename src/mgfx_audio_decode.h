#pragma once

/**
 * @ingroup Resources
 * @file mgfx_audio_decode.h
 * @brief Audio decoding utilities for WAV, MP3, and OGG files
 *
 * Internal utilities for decoding audio files to PCM data.
 * Used by ResourceManager::loadAudio() and SfxEngine.
 */

#include "mgfx_types.h"

#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vector>

namespace mgfx {

/**
 * Decoded audio data container.
 *
 * Contains interleaved float32 PCM samples ready for playback.
 * Use with SfxEngine::loadFromAudioData() or for custom processing.
 */
struct MGFX_API AudioData {
    std::vector<float> samples;  ///< Interleaved float32 PCM samples
    int channels = 0;            ///< Number of channels (1=mono, 2=stereo)
    int sampleRate = 0;          ///< Sample rate in Hz (e.g., 44100, 48000)
    float duration = 0.0f;       ///< Duration in seconds

    /// Check if audio data is valid
    bool isValid() const { return !samples.empty() && channels > 0 && sampleRate > 0; }

    /// Implicit bool conversion for validity check
    explicit operator bool() const { return isValid(); }
};

namespace audio {

/**
 * Decode WAV audio data.
 * @param data Raw WAV file bytes
 * @param size Size of data in bytes
 * @return Decoded audio data, or empty if decoding failed
 */
MGFX_API AudioData decodeWAV(const void* data, size_t size);

/**
 * Decode MP3 audio data.
 * @param data Raw MP3 file bytes
 * @param size Size of data in bytes
 * @return Decoded audio data, or empty if decoding failed
 */
MGFX_API AudioData decodeMP3(const void* data, size_t size);

/**
 * Decode OGG Vorbis audio data.
 * @param data Raw OGG file bytes
 * @param size Size of data in bytes
 * @return Decoded audio data, or empty if decoding failed
 */
MGFX_API AudioData decodeOGG(const void* data, size_t size);

/**
 * Decode FLAC audio data.
 * @param data Raw FLAC file bytes
 * @param size Size of data in bytes
 * @return Decoded audio data, or empty if decoding failed
 */
MGFX_API AudioData decodeFLAC(const void* data, size_t size);

/**
 * Decode audio data based on file extension.
 *
 * Supported formats:
 * - .wav (always available)
 * - .mp3, .ogg, .flac
 *
 * @param data Raw audio file bytes
 * @param size Size of data in bytes
 * @param extension File extension including dot (e.g., ".wav", ".mp3")
 * @return Decoded audio data, or empty if format not supported or decoding failed
 */
MGFX_API AudioData decode(const void* data, size_t size, std::string_view extension);

} // namespace audio
} // namespace mgfx
