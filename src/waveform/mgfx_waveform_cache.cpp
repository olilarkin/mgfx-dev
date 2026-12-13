#include "mgfx_waveform_cache.h"
#include "mgfx_waveform.h"
#include <stdexcept>
#include <cmath>

namespace mgfx {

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

    if (decoder.cacheRawSamples() && !header.rawOffset) return false;
    return header.hasColors() == decoder.hasColors() && header.sourceRevision != 0 &&
           header.sourceRevision == decoder.cacheRevision();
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

    if (!header.channelCount || !header.totalSamples || !header.lodLevelCount ||
        header.lodLevelCount > WaveformConfig::MAX_LOD_LEVELS)
        return CacheResult::fail("Invalid waveform dimensions");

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
            if (entry.mipCount != WaveformLOD::mipCountForSamples(header.totalSamples, samplesPerMip))
                return CacheResult::fail("Incorrect waveform level size");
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
            if (decoder.decode(startSample, count, sampleBuffer.data(), ch) != count)
                throw std::runtime_error("Incomplete waveform block");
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
                                        WaveformDecoder& decoder) {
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
    header.sourceRevision = decoder.cacheRevision();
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

    // Channel-major, fixed-stride chunks. Only the last chunk can be short.
    // Publish the offset after writing all samples, so interrupted builds
    // never advertise a complete sample section.
    if (decoder.cacheRawSamples()) {
        WaveformChunk chunk;
        for (uint32_t ch = 0; ch < header.channelCount; ++ch) {
            for (uint64_t i = 0; i * WaveformConfig::CHUNK_SIZE < header.totalSamples; ++i) {
                if (buildCancelled_) return CacheResult::fail("Build cancelled");
                auto result = loadChunkFromDecoder(decoder, ch, i, chunk);
                if (!result.success) return result;
                file.write(reinterpret_cast<const char*>(chunk.samples.data()),
                           chunk.samples.size() * sizeof(float));
                if (header.hasColors())
                    file.write(reinterpret_cast<const char*>(chunk.colors.data()),
                               chunk.colors.size() * sizeof(SampleColor));
                if (!file) return CacheResult::fail("Cannot write waveform chunk");
            }
        }
        header.rawOffset = dataOffset;
        file.seekp(0);
        file.write(reinterpret_cast<const char*>(&header), sizeof(header));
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

CacheResult WaveformCache::loadChunk(const std::string& path, uint32_t channel,
                                      uint64_t chunkIndex, WaveformChunk& outChunk) {
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    const auto length = file.tellg();
    WaveformCacheHeader header{};
    file.seekg(0);
    file.read(reinterpret_cast<char*>(&header), sizeof(header));
    if (!file || length < 0 || !header.isValid() || header.rawOffset < sizeof(header) ||
        header.rawOffset > static_cast<uint64_t>(length))
        return CacheResult::fail("Missing waveform sample section");

    constexpr uint64_t step = WaveformConfig::CHUNK_SIZE;
    if (channel >= header.channelCount || !header.totalSamples ||
        chunkIndex > (header.totalSamples - 1) / step)
        return CacheResult::fail("Chunk index out of range");

    const auto stride = sizeof(float) + (header.hasColors() ? sizeof(SampleColor) : 0);
    const uint64_t bytes = static_cast<uint64_t>(length) - header.rawOffset;
    if (header.totalSamples > bytes / stride / header.channelCount)
        return CacheResult::fail("Truncated waveform samples");

    WaveformChunk chunk;
    chunk.startSample = chunkIndex * step;
    const auto count = std::min(step, header.totalSamples - chunk.startSample);
    const auto index = channel * header.totalSamples + chunk.startSample;
    file.seekg(static_cast<std::streamoff>(header.rawOffset + index * stride));
    chunk.samples.resize(count);
    file.read(reinterpret_cast<char*>(chunk.samples.data()), count * sizeof(float));
    if (header.hasColors()) {
        chunk.colors.resize(count);
        file.read(reinterpret_cast<char*>(chunk.colors.data()), count * sizeof(SampleColor));
    }
    if (!file) return CacheResult::fail("Failed to read waveform chunk");
    outChunk = std::move(chunk);
    return CacheResult::ok();
}

CacheResult WaveformCache::loadChunkFromDecoder(WaveformDecoder& decoder,
                                                 uint32_t channel, uint64_t chunkIndex,
                                                 WaveformChunk& outChunk) {
    if (channel >= decoder.channelCount()) {
        return CacheResult::fail("Invalid channel");
    }

    if (!decoder.totalSamples() || chunkIndex > (decoder.totalSamples() - 1) / WaveformConfig::CHUNK_SIZE)
        return CacheResult::fail("Chunk index out of range");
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
