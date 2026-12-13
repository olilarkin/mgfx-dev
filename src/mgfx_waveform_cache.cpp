#include "mgfx_waveform_cache.h"
#include "mgfx_waveform.h"
#include <cstring>
#include <cmath>

namespace mgfx {

// xxHash64 constants
static constexpr uint64_t PRIME64_1 = 0x9E3779B185EBCA87ULL;
static constexpr uint64_t PRIME64_2 = 0xC2B2AE3D27D4EB4FULL;
static constexpr uint64_t PRIME64_3 = 0x165667B19E3779F9ULL;
static constexpr uint64_t PRIME64_4 = 0x85EBCA77C2B2AE63ULL;
static constexpr uint64_t PRIME64_5 = 0x27D4EB2F165667C5ULL;

static inline uint64_t rotl64(uint64_t x, int r) {
    return (x << r) | (x >> (64 - r));
}

static inline uint64_t xxh64_round(uint64_t acc, uint64_t input) {
    acc += input * PRIME64_2;
    acc = rotl64(acc, 31);
    acc *= PRIME64_1;
    return acc;
}

static inline uint64_t xxh64_mergeRound(uint64_t acc, uint64_t val) {
    val = xxh64_round(0, val);
    acc ^= val;
    acc = acc * PRIME64_1 + PRIME64_4;
    return acc;
}

uint64_t xxHash64(const void* data, size_t length, uint64_t seed) {
    const uint8_t* p = static_cast<const uint8_t*>(data);
    const uint8_t* const end = p + length;
    uint64_t h64;

    if (length >= 32) {
        const uint8_t* const limit = end - 32;
        uint64_t v1 = seed + PRIME64_1 + PRIME64_2;
        uint64_t v2 = seed + PRIME64_2;
        uint64_t v3 = seed + 0;
        uint64_t v4 = seed - PRIME64_1;

        do {
            uint64_t k1, k2, k3, k4;
            std::memcpy(&k1, p, 8); p += 8;
            std::memcpy(&k2, p, 8); p += 8;
            std::memcpy(&k3, p, 8); p += 8;
            std::memcpy(&k4, p, 8); p += 8;
            v1 = xxh64_round(v1, k1);
            v2 = xxh64_round(v2, k2);
            v3 = xxh64_round(v3, k3);
            v4 = xxh64_round(v4, k4);
        } while (p <= limit);

        h64 = rotl64(v1, 1) + rotl64(v2, 7) + rotl64(v3, 12) + rotl64(v4, 18);
        h64 = xxh64_mergeRound(h64, v1);
        h64 = xxh64_mergeRound(h64, v2);
        h64 = xxh64_mergeRound(h64, v3);
        h64 = xxh64_mergeRound(h64, v4);
    } else {
        h64 = seed + PRIME64_5;
    }

    h64 += static_cast<uint64_t>(length);

    while (p + 8 <= end) {
        uint64_t k1;
        std::memcpy(&k1, p, 8);
        k1 *= PRIME64_2;
        k1 = rotl64(k1, 31);
        k1 *= PRIME64_1;
        h64 ^= k1;
        h64 = rotl64(h64, 27) * PRIME64_1 + PRIME64_4;
        p += 8;
    }

    if (p + 4 <= end) {
        uint32_t k1;
        std::memcpy(&k1, p, 4);
        h64 ^= static_cast<uint64_t>(k1) * PRIME64_1;
        h64 = rotl64(h64, 23) * PRIME64_2 + PRIME64_3;
        p += 4;
    }

    while (p < end) {
        h64 ^= static_cast<uint64_t>(*p) * PRIME64_5;
        h64 = rotl64(h64, 11) * PRIME64_1;
        p++;
    }

    h64 ^= h64 >> 33;
    h64 *= PRIME64_2;
    h64 ^= h64 >> 29;
    h64 *= PRIME64_3;
    h64 ^= h64 >> 32;

    return h64;
}

uint64_t computeDecoderHash(WaveformDecoder& decoder) {
    // Hash based on metadata + samples from start, middle, and end
    uint64_t hash = 0;

    // Include metadata (need local vars to take address)
    uint32_t sampleRate = decoder.sampleRate();
    uint64_t totalSamples = decoder.totalSamples();
    uint32_t channelCount = decoder.channelCount();
    hash = xxHash64(&sampleRate, sizeof(uint32_t), hash);
    hash = xxHash64(&totalSamples, sizeof(uint64_t), hash);
    hash = xxHash64(&channelCount, sizeof(uint32_t), hash);

    // Sample first, middle, and last chunks of channel 0
    const size_t sampleCount = 1024;
    std::vector<float> samples(sampleCount);

    uint64_t total = decoder.totalSamples();
    uint64_t positions[] = {0, total / 2, total > sampleCount ? total - sampleCount : 0};

    for (uint64_t pos : positions) {
        uint64_t count = std::min(static_cast<uint64_t>(sampleCount), total - pos);
        if (count > 0) {
            decoder.decode(pos, count, samples.data(), 0);
            hash = xxHash64(samples.data(), count * sizeof(float), hash);
        }
    }

    return hash;
}

WaveformCache::WaveformCache() = default;

WaveformCache::~WaveformCache() {
    cancelAndWait();
}

void WaveformCache::cancelAndWait() {
    cancelBuild();
    if (buildThread_.joinable()) buildThread_.join();
}

bool WaveformCache::isBuilding() const {
    return isBuilding_.load();
}

float WaveformCache::buildProgress() const {
    return buildProgress_.load();
}

void WaveformCache::cancelBuild() {
    buildCancelled_.store(true);
}

bool WaveformCache::isCacheValidFor(const std::string& cachePath, const WaveformDecoder& decoder) {
    std::ifstream file(cachePath, std::ios::binary);
    if (!file) return false;

    WaveformCacheHeader header;
    file.read(reinterpret_cast<char*>(&header), sizeof(header));
    if (!file || !header.isValid()) return false;

    // Check metadata matches
    if (header.sampleRate != decoder.sampleRate()) return false;
    if (header.totalSamples != decoder.totalSamples()) return false;
    if (header.channelCount != decoder.channelCount()) return false;

    // Note: Could also verify sourceFileHash here if we want stricter validation

    return true;
}

CacheResult WaveformCache::loadFromFile(const std::string& cachePath, WaveformData& outData) {
    std::ifstream file(cachePath, std::ios::binary);
    if (!file) {
        return CacheResult::fail("Cannot open cache file");
    }

    // Read header
    WaveformCacheHeader header;
    file.read(reinterpret_cast<char*>(&header), sizeof(header));
    if (!file || !header.isValid()) {
        return CacheResult::fail("Invalid cache file header");
    }

    outData.sampleRate = header.sampleRate;
    outData.totalSamples = header.totalSamples;
    outData.channels.resize(header.channelCount);

    // Read LOD directory
    std::vector<std::vector<LODDirectoryEntry>> lodDirs(header.channelCount);
    for (uint32_t ch = 0; ch < header.channelCount; ++ch) {
        lodDirs[ch].resize(header.lodLevelCount);
        file.read(reinterpret_cast<char*>(lodDirs[ch].data()),
                  header.lodLevelCount * sizeof(LODDirectoryEntry));
    }

    if (!file) {
        return CacheResult::fail("Failed to read LOD directory");
    }

    // Read LOD data for each channel
    for (uint32_t ch = 0; ch < header.channelCount; ++ch) {
        outData.channels[ch].lodLevels.resize(header.lodLevelCount);

        uint32_t samplesPerMip = WaveformConfig::BASE_SAMPLES_PER_MIP;
        for (uint32_t level = 0; level < header.lodLevelCount; ++level) {
            auto& lod = outData.channels[ch].lodLevels[level];
            auto& entry = lodDirs[ch][level];

            lod.level = level;
            lod.samplesPerMip = samplesPerMip;
            lod.mips.resize(entry.mipCount);

            // Seek to LOD data
            file.seekg(static_cast<std::streamoff>(entry.offset));
            if (!file) {
                return CacheResult::fail("Failed to seek to LOD data");
            }

            // Read mips (currently uncompressed)
            file.read(reinterpret_cast<char*>(lod.mips.data()),
                      entry.mipCount * sizeof(WaveformMip));

            if (!file) {
                return CacheResult::fail("Failed to read LOD mips");
            }

            samplesPerMip *= WaveformConfig::MIP_FACTOR;
        }

        // Compute peak value from coarsest LOD
        float peak = 0.0f;
        const auto& coarsestLod = outData.channels[ch].lodLevels.back();
        for (const auto& mip : coarsestLod.mips) {
            peak = std::max(peak, std::abs(mip.min));
            peak = std::max(peak, std::abs(mip.max));
        }
        outData.channels[ch].peakValue = peak > 0.0f ? peak : 1.0f;
    }

    return CacheResult::ok();
}

void WaveformCache::buildLODPyramid(WaveformDecoder& decoder, WaveformData& data,
                                     std::function<void(float)> onProgress) {
    data.sampleRate = decoder.sampleRate();
    data.totalSamples = decoder.totalSamples();
    data.channels.resize(decoder.channelCount());

    const uint64_t totalSamples = decoder.totalSamples();
    const uint32_t numChannels = decoder.channelCount();
    const bool hasColors = decoder.hasColors();

    // Calculate number of LOD levels needed
    uint32_t numLevels = 1;
    uint64_t mipsAtLevel0 = WaveformLOD::mipCountForSamples(totalSamples,
                                                            WaveformConfig::BASE_SAMPLES_PER_MIP);
    uint64_t mipsNeeded = mipsAtLevel0;
    while (mipsNeeded > 1 && numLevels < WaveformConfig::MAX_LOD_LEVELS) {
        mipsNeeded = (mipsNeeded + WaveformConfig::MIP_FACTOR - 1) / WaveformConfig::MIP_FACTOR;
        ++numLevels;
    }

    // Initialize LOD structures
    for (uint32_t ch = 0; ch < numChannels; ++ch) {
        data.channels[ch].lodLevels.resize(numLevels);

        uint32_t samplesPerMip = WaveformConfig::BASE_SAMPLES_PER_MIP;
        for (uint32_t level = 0; level < numLevels; ++level) {
            auto& lod = data.channels[ch].lodLevels[level];
            lod.level = level;
            lod.samplesPerMip = samplesPerMip;

            uint64_t mipCount = WaveformLOD::mipCountForSamples(totalSamples, samplesPerMip);
            lod.mips.resize(mipCount);

            samplesPerMip *= WaveformConfig::MIP_FACTOR;
        }
    }

    // Build level 0 from raw samples
    std::vector<float> sampleBuffer(WaveformConfig::BASE_SAMPLES_PER_MIP);
    std::vector<SampleColor> colorBuffer;
    if (hasColors) {
        colorBuffer.resize(WaveformConfig::BASE_SAMPLES_PER_MIP);
    }

    uint64_t processedSamples = 0;
    for (uint64_t startSample = 0; startSample < totalSamples;
         startSample += WaveformConfig::BASE_SAMPLES_PER_MIP) {

        if (buildCancelled_.load()) return;

        uint64_t count = std::min(static_cast<uint64_t>(WaveformConfig::BASE_SAMPLES_PER_MIP),
                                  totalSamples - startSample);
        uint64_t mipIndex = startSample / WaveformConfig::BASE_SAMPLES_PER_MIP;

        for (uint32_t ch = 0; ch < numChannels; ++ch) {
            decoder.decode(startSample, count, sampleBuffer.data(), ch);
            if (buildCancelled_.load()) return;

            const SampleColor* colors = nullptr;
            if (hasColors) {
                decoder.getColors(startSample, count, colorBuffer.data(), ch);
                colors = colorBuffer.data();
            }

            data.channels[ch].lodLevels[0].mips[mipIndex] =
                WaveformMip::fromSamples(sampleBuffer.data(), static_cast<size_t>(count), colors);
        }

        processedSamples += count;
        float progress = 0.8f * static_cast<float>(processedSamples) / static_cast<float>(totalSamples);
        buildProgress_.store(progress);
        if (onProgress) onProgress(progress);
    }

    // Build higher LOD levels by combining lower levels
    for (uint32_t level = 1; level < numLevels; ++level) {
        if (buildCancelled_.load()) return;

        for (uint32_t ch = 0; ch < numChannels; ++ch) {
            auto& prevLod = data.channels[ch].lodLevels[level - 1];
            auto& currLod = data.channels[ch].lodLevels[level];

            for (size_t i = 0; i < currLod.mips.size(); ++i) {
                if ((i % 1024) == 0 && buildCancelled_.load()) return;
                size_t startIdx = i * WaveformConfig::MIP_FACTOR;
                size_t endIdx = std::min(startIdx + WaveformConfig::MIP_FACTOR,
                                         prevLod.mips.size());
                size_t count = endIdx - startIdx;

                if (count > 0) {
                    currLod.mips[i] = WaveformMip::combine(&prevLod.mips[startIdx], count);
                }
            }
        }

        // Reserve the final percent for writing the cache.
        float progress = 0.8f + 0.19f * static_cast<float>(level) / static_cast<float>(numLevels - 1);
        buildProgress_.store(progress);
        if (onProgress) onProgress(progress);
    }

    // Compute peak value for each channel from coarsest LOD
    for (uint32_t ch = 0; ch < numChannels; ++ch) {
        float peak = 0.0f;
        const auto& coarsestLod = data.channels[ch].lodLevels.back();
        for (const auto& mip : coarsestLod.mips) {
            peak = std::max(peak, std::abs(mip.min));
            peak = std::max(peak, std::abs(mip.max));
        }
        data.channels[ch].peakValue = peak > 0.0f ? peak : 1.0f;
    }
}

CacheResult WaveformCache::writeToFile(const std::string& path, const WaveformData& data,
                                        const WaveformDecoder& decoder) {
    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    if (!file) {
        return CacheResult::fail("Cannot create cache file");
    }

    // Prepare header
    WaveformCacheHeader header{};
    header.setMagic();
    header.version = WAVEFORM_CACHE_VERSION;
    header.sampleRate = data.sampleRate;
    header.totalSamples = data.totalSamples;
    header.channelCount = static_cast<uint32_t>(data.channels.size());
    header.lodLevelCount = data.channels.empty() ? 0 :
                           static_cast<uint32_t>(data.channels[0].lodLevels.size());
    header.sourceFileHash = computeDecoderHash(const_cast<WaveformDecoder&>(decoder));
    header.sourceModTime = 0; // TODO: Get file mod time if applicable
    header.setHasColors(decoder.hasColors());

    // Write header
    file.write(reinterpret_cast<const char*>(&header), sizeof(header));

    // Calculate LOD directory positions
    uint64_t dirSize = header.channelCount * header.lodLevelCount * sizeof(LODDirectoryEntry);
    uint64_t dataOffset = sizeof(WaveformCacheHeader) + dirSize;

    // Build and write LOD directories
    std::vector<std::vector<LODDirectoryEntry>> lodDirs(header.channelCount);

    for (uint32_t ch = 0; ch < header.channelCount; ++ch) {
        lodDirs[ch].resize(header.lodLevelCount);

        for (uint32_t level = 0; level < header.lodLevelCount; ++level) {
            auto& entry = lodDirs[ch][level];
            auto& lod = data.channels[ch].lodLevels[level];

            entry.offset = dataOffset;
            entry.mipCount = static_cast<uint32_t>(lod.mips.size());
            entry.compressedSize = 0; // Uncompressed for now

            dataOffset += lod.mips.size() * sizeof(WaveformMip);
        }

        file.write(reinterpret_cast<const char*>(lodDirs[ch].data()),
                   header.lodLevelCount * sizeof(LODDirectoryEntry));
    }

    // Write LOD data
    for (uint32_t ch = 0; ch < header.channelCount; ++ch) {
        for (uint32_t level = 0; level < header.lodLevelCount; ++level) {
            auto& lod = data.channels[ch].lodLevels[level];
            file.write(reinterpret_cast<const char*>(lod.mips.data()),
                       lod.mips.size() * sizeof(WaveformMip));
        }
    }

    file.close();
    if (!file) {
        return CacheResult::fail("Failed to write cache data");
    }

    return CacheResult::ok();
}

CacheResult WaveformCache::buildFromDecoder(WaveformDecoder& decoder,
                                             const std::string& cachePath,
                                             WaveformData& outData,
                                             std::function<void(float)> onProgress) {
    beginBuild();
    auto result = runBuild(decoder, cachePath, outData, onProgress);
    isBuilding_.store(false);
    return result;
}

void WaveformCache::beginBuild() {
    cancelAndWait();
    // Reset before launching. A worker must never undo a cancellation that
    // arrived between thread creation and its first instruction.
    buildCancelled_.store(false);
    buildProgress_.store(0.0f);
    isBuilding_.store(true);
}

CacheResult WaveformCache::runBuild(WaveformDecoder& decoder, const std::string& path,
                                    WaveformData& data,
                                    const std::function<void(float)>& onProgress) {
    try {
        if (buildCancelled_.load()) return CacheResult::fail("Build cancelled");
        buildLODPyramid(decoder, data, onProgress);
        if (buildCancelled_.load()) return CacheResult::fail("Build cancelled");
        auto result = writeToFile(path, data, decoder);
        if (buildCancelled_.load()) return CacheResult::fail("Build cancelled");
        if (result.success) {
            buildProgress_.store(1.0f);
            if (onProgress) onProgress(1.0f);
        }
        return result;
    } catch (...) {
        return CacheResult::fail("Waveform build failed");
    }
}

void WaveformCache::buildFromDecoderAsync(std::unique_ptr<WaveformDecoder> decoder,
                                          const std::string& cachePath,
                                          std::function<void(float)> onProgress,
                                          std::function<void(CacheResult, WaveformData)> onComplete) {
    beginBuild();
    try {
        buildThread_ = std::thread([this, decoder = std::move(decoder), cachePath,
                                    onProgress = std::move(onProgress),
                                    onComplete = std::move(onComplete)] {
            WaveformData data;
            auto result = runBuild(*decoder, cachePath, data, onProgress);
            if (onComplete) onComplete(std::move(result), std::move(data));
            isBuilding_.store(false);
        });
    } catch (...) {
        isBuilding_.store(false);
        throw;
    }
}

CacheResult WaveformCache::loadChunk(const std::string& /*cachePath*/,
                                      uint32_t /*channel*/, uint64_t /*chunkIndex*/,
                                      WaveformChunk& /*outChunk*/) {
    // TODO: Implement raw chunk loading from cache file
    // For now, we only support loading from decoder
    return CacheResult::fail("Chunk loading from cache not yet implemented");
}

CacheResult WaveformCache::loadChunkFromDecoder(WaveformDecoder& decoder,
                                                 uint32_t channel, uint64_t chunkIndex,
                                                 WaveformChunk& outChunk) {
    if (channel >= decoder.channelCount()) {
        return CacheResult::fail("Invalid channel");
    }

    uint64_t startSample = chunkIndex * WaveformConfig::CHUNK_SIZE;
    if (startSample >= decoder.totalSamples()) {
        return CacheResult::fail("Chunk index out of range");
    }

    uint64_t count = std::min(static_cast<uint64_t>(WaveformConfig::CHUNK_SIZE),
                              decoder.totalSamples() - startSample);

    outChunk.startSample = startSample;
    outChunk.samples.resize(count);

    uint64_t decoded = decoder.decode(startSample, count, outChunk.samples.data(), channel);
    if (decoded != count) {
        return CacheResult::fail("Decoder returned fewer samples than expected");
    }

    if (decoder.hasColors()) {
        outChunk.colors.resize(count);
        decoder.getColors(startSample, count, outChunk.colors.data(), channel);
    } else {
        outChunk.colors.clear();
    }

    return CacheResult::ok();
}

} // namespace mgfx
