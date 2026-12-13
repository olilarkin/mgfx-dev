#pragma once

#include "mgfx_waveform_data.h"
#include <string>
#include <functional>
#include <memory>
#include <thread>
#include <atomic>
#include <fstream>

namespace mgfx {

class WaveformDecoder;

// Cache file format version
constexpr uint32_t WAVEFORM_CACHE_VERSION = 1;

// Cache file header (64 bytes)
struct WaveformCacheHeader {
    char magic[8];              // "MGFXWAVE"
    uint32_t version;           // WAVEFORM_CACHE_VERSION
    uint32_t sampleRate;
    uint64_t totalSamples;
    uint32_t channelCount;
    uint32_t lodLevelCount;
    uint64_t sourceFileHash;    // xxHash64 of source (for validation)
    uint64_t sourceModTime;     // Source file modification time
    uint32_t flags;             // Bit 0: hasColors
    uint32_t reserved[3];       // Future use

    bool isValid() const {
        return magic[0] == 'M' && magic[1] == 'G' && magic[2] == 'F' &&
               magic[3] == 'X' && magic[4] == 'W' && magic[5] == 'A' &&
               magic[6] == 'V' && magic[7] == 'E' &&
               version == WAVEFORM_CACHE_VERSION;
    }

    void setMagic() {
        magic[0] = 'M'; magic[1] = 'G'; magic[2] = 'F'; magic[3] = 'X';
        magic[4] = 'W'; magic[5] = 'A'; magic[6] = 'V'; magic[7] = 'E';
    }

    bool hasColors() const { return (flags & 1) != 0; }
    void setHasColors(bool v) { flags = v ? (flags | 1) : (flags & ~1u); }
};

static_assert(sizeof(WaveformCacheHeader) == 64, "Header must be 64 bytes");

// LOD directory entry
struct LODDirectoryEntry {
    uint64_t offset;           // Offset in file
    uint32_t mipCount;         // Number of mips
    uint32_t compressedSize;   // Size in bytes (0 = uncompressed)
};

// Chunk directory entry (for raw samples)
struct ChunkDirectoryEntry {
    uint64_t offset;
    uint32_t sampleCount;
    uint32_t compressedSize;   // 0 = uncompressed
};

// Result of cache operations
struct CacheResult {
    bool success = false;
    std::string error;

    static CacheResult ok() { return {true, ""}; }
    static CacheResult fail(const std::string& msg) { return {false, msg}; }
};

// Waveform cache manager
// Handles reading/writing LOD cache files and building pyramids from decoders
class WaveformCache {
public:
    WaveformCache();
    ~WaveformCache();

    // Non-copyable
    WaveformCache(const WaveformCache&) = delete;
    WaveformCache& operator=(const WaveformCache&) = delete;

    // --- Loading ---

    // Try to load existing cache file
    // Returns false if cache doesn't exist or is invalid
    CacheResult loadFromFile(const std::string& cachePath, WaveformData& outData);

    // Check if cache is valid for given decoder (matches sample rate, channels, etc.)
    bool isCacheValidFor(const std::string& cachePath, const WaveformDecoder& decoder);

    // --- Building ---

    // Build cache from decoder (blocking)
    // Progress callback receives 0.0-1.0
    CacheResult buildFromDecoder(WaveformDecoder& decoder,
                                  const std::string& cachePath,
                                  WaveformData& outData,
                                  std::function<void(float)> onProgress = nullptr);

    // Start and join builds on the owning thread. These low-level callbacks
    // run on the worker. WaveformEditor marshals UI callbacks to its context.
    void buildFromDecoderAsync(std::unique_ptr<WaveformDecoder> decoder,
                                const std::string& cachePath,
                                std::function<void(float)> onProgress = nullptr,
                                std::function<void(CacheResult, WaveformData)> onComplete = nullptr);

    // Check async build status
    bool isBuilding() const;
    float buildProgress() const;
    void cancelBuild();
    void cancelAndWait();

    // --- Raw Sample Loading ---

    // Load a raw sample chunk from cache (for sample-level viewing)
    CacheResult loadChunk(const std::string& cachePath,
                          uint32_t channel, uint64_t chunkIndex,
                          WaveformChunk& outChunk);

    // Load raw samples from decoder (fallback if not cached)
    CacheResult loadChunkFromDecoder(WaveformDecoder& decoder,
                                      uint32_t channel, uint64_t chunkIndex,
                                      WaveformChunk& outChunk);

private:
    // Build LOD pyramid from samples
    void buildLODPyramid(WaveformDecoder& decoder, WaveformData& data,
                         std::function<void(float)> onProgress);

    // Write cache file
    CacheResult writeToFile(const std::string& path, const WaveformData& data,
                            const WaveformDecoder& decoder);

    void beginBuild();
    CacheResult runBuild(WaveformDecoder& decoder, const std::string& path,
                         WaveformData& data, const std::function<void(float)>& onProgress);

    std::thread buildThread_;
    std::atomic<bool> buildCancelled_{false};
    std::atomic<float> buildProgress_{0.0f};
    std::atomic<bool> isBuilding_{false};
};

// Simple xxHash64 for cache validation
// Based on xxHash algorithm by Yann Collet
uint64_t xxHash64(const void* data, size_t length, uint64_t seed = 0);

// Compute hash of decoder's audio content (fast, samples only first/last chunks)
uint64_t computeDecoderHash(WaveformDecoder& decoder);

} // namespace mgfx
