#include "mgfx_audio_decode.h"

#include <algorithm>
#include <cstring>

#ifdef MGFX_ENABLE_AUDIO_CODECS
#define DR_MP3_IMPLEMENTATION
#define DR_MP3_NO_STDIO
#include "dr_mp3.h"

#define STB_VORBIS_NO_STDIO
#define STB_VORBIS_NO_PUSHDATA_API
#include "stb_vorbis.c"
#endif

namespace mgfx {
namespace audio {

namespace {

// Convert int16 PCM to float32 PCM
void int16ToFloat(const int16_t* src, float* dst, size_t sampleCount) {
    for (size_t i = 0; i < sampleCount; ++i) {
        dst[i] = static_cast<float>(src[i]) / 32768.0f;
    }
}

// Convert uint8 PCM to float32 PCM
void uint8ToFloat(const uint8_t* src, float* dst, size_t sampleCount) {
    for (size_t i = 0; i < sampleCount; ++i) {
        dst[i] = (static_cast<float>(src[i]) - 128.0f) / 128.0f;
    }
}

// Read little-endian uint16
uint16_t readU16LE(const uint8_t* p) {
    return static_cast<uint16_t>(p[0]) | (static_cast<uint16_t>(p[1]) << 8);
}

// Read little-endian uint32
uint32_t readU32LE(const uint8_t* p) {
    return static_cast<uint32_t>(p[0]) |
           (static_cast<uint32_t>(p[1]) << 8) |
           (static_cast<uint32_t>(p[2]) << 16) |
           (static_cast<uint32_t>(p[3]) << 24);
}

} // namespace

AudioData decodeWAV(const void* data, size_t size) {
    AudioData result;

    if (!data || size < 44) {
        return result;  // Too small to be a valid WAV
    }

    const uint8_t* bytes = static_cast<const uint8_t*>(data);

    // Check RIFF header
    if (std::memcmp(bytes, "RIFF", 4) != 0) {
        return result;
    }

    // Check WAVE format
    if (std::memcmp(bytes + 8, "WAVE", 4) != 0) {
        return result;
    }

    // Find fmt chunk
    const uint8_t* ptr = bytes + 12;
    const uint8_t* end = bytes + size;
    const uint8_t* fmtChunk = nullptr;
    const uint8_t* dataChunk = nullptr;
    uint32_t fmtSize = 0;
    uint32_t dataSize = 0;

    while (ptr + 8 <= end) {
        uint32_t chunkSize = readU32LE(ptr + 4);

        if (std::memcmp(ptr, "fmt ", 4) == 0) {
            fmtChunk = ptr + 8;
            fmtSize = chunkSize;
        } else if (std::memcmp(ptr, "data", 4) == 0) {
            dataChunk = ptr + 8;
            dataSize = chunkSize;
        }

        // Move to next chunk (chunks are word-aligned)
        ptr += 8 + ((chunkSize + 1) & ~1u);
    }

    if (!fmtChunk || !dataChunk || fmtSize < 16) {
        return result;  // Missing required chunks
    }

    // Parse fmt chunk
    uint16_t audioFormat = readU16LE(fmtChunk);
    uint16_t numChannels = readU16LE(fmtChunk + 2);
    uint32_t sampleRate = readU32LE(fmtChunk + 4);
    // uint32_t byteRate = readU32LE(fmtChunk + 8);
    // uint16_t blockAlign = readU16LE(fmtChunk + 12);
    uint16_t bitsPerSample = readU16LE(fmtChunk + 14);

    // We only support PCM (format 1)
    if (audioFormat != 1) {
        return result;
    }

    // Validate parameters
    if (numChannels == 0 || numChannels > 8 || sampleRate == 0 || bitsPerSample == 0) {
        return result;
    }

    // Calculate sample count
    size_t bytesPerSample = bitsPerSample / 8;
    size_t totalSamples = dataSize / bytesPerSample;

    if (totalSamples == 0) {
        return result;
    }

    // Allocate output buffer
    result.samples.resize(totalSamples);
    result.channels = static_cast<int>(numChannels);
    result.sampleRate = static_cast<int>(sampleRate);

    // Convert to float32
    switch (bitsPerSample) {
        case 8:
            uint8ToFloat(dataChunk, result.samples.data(), totalSamples);
            break;
        case 16:
            int16ToFloat(reinterpret_cast<const int16_t*>(dataChunk),
                        result.samples.data(), totalSamples);
            break;
        case 32:
            // Assume 32-bit float
            std::memcpy(result.samples.data(), dataChunk, totalSamples * sizeof(float));
            break;
        default:
            result.samples.clear();
            return result;
    }

    // Calculate duration
    size_t framesCount = totalSamples / numChannels;
    result.duration = static_cast<float>(framesCount) / static_cast<float>(sampleRate);

    return result;
}

#ifdef MGFX_ENABLE_AUDIO_CODECS

AudioData decodeMP3(const void* data, size_t size) {
    AudioData result;

    drmp3 mp3;
    if (!drmp3_init_memory(&mp3, data, size, nullptr)) {
        return result;
    }

    // Get frame count
    drmp3_uint64 frameCount = drmp3_get_pcm_frame_count(&mp3);
    if (frameCount == 0) {
        drmp3_uninit(&mp3);
        return result;
    }

    size_t totalSamples = static_cast<size_t>(frameCount * mp3.channels);
    result.samples.resize(totalSamples);
    result.channels = static_cast<int>(mp3.channels);
    result.sampleRate = static_cast<int>(mp3.sampleRate);

    // Decode to float
    drmp3_uint64 framesRead = drmp3_read_pcm_frames_f32(&mp3, frameCount, result.samples.data());
    if (framesRead != frameCount) {
        // Partial read - resize to actual size
        result.samples.resize(static_cast<size_t>(framesRead * mp3.channels));
    }

    result.duration = static_cast<float>(framesRead) / static_cast<float>(mp3.sampleRate);

    drmp3_uninit(&mp3);
    return result;
}

AudioData decodeOGG(const void* data, size_t size) {
    AudioData result;

    int channels = 0;
    int sampleRate = 0;
    short* output = nullptr;

    int sampleCount = stb_vorbis_decode_memory(
        static_cast<const unsigned char*>(data),
        static_cast<int>(size),
        &channels,
        &sampleRate,
        &output
    );

    if (sampleCount <= 0 || !output) {
        return result;
    }

    size_t totalSamples = static_cast<size_t>(sampleCount * channels);
    result.samples.resize(totalSamples);
    result.channels = channels;
    result.sampleRate = sampleRate;

    // Convert int16 to float32
    int16ToFloat(output, result.samples.data(), totalSamples);

    result.duration = static_cast<float>(sampleCount) / static_cast<float>(sampleRate);

    free(output);
    return result;
}

#endif // MGFX_ENABLE_AUDIO_CODECS

AudioData decode(const void* data, size_t size, std::string_view extension) {
    // Convert extension to lowercase for comparison
    std::string ext(extension);
    std::transform(ext.begin(), ext.end(), ext.begin(),
                   [](unsigned char c) { return std::tolower(c); });

    if (ext == ".wav") {
        return decodeWAV(data, size);
    }

#ifdef MGFX_ENABLE_AUDIO_CODECS
    if (ext == ".mp3") {
        return decodeMP3(data, size);
    }
    if (ext == ".ogg") {
        return decodeOGG(data, size);
    }
#endif

    return AudioData{};  // Unsupported format
}

} // namespace audio
} // namespace mgfx
