#pragma once

#include <cstdint>
#include <vector>
#include <unordered_map>
#include <optional>
#include <memory>
#include <cmath>
#include <algorithm>
#include <list>

namespace mgfx {

// RGB565 color for per-sample coloring (memory efficient)
using SampleColor = uint16_t;

// Pack RGB (0-255) into RGB565
inline constexpr SampleColor packRGB565(uint8_t r, uint8_t g, uint8_t b) {
    return static_cast<SampleColor>(
        ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)
    );
}

// Unpack RGB565 to floats (0-1)
inline void unpackRGB565(SampleColor c, float& r, float& g, float& b) {
    r = static_cast<float>((c >> 11) & 0x1F) / 31.0f;
    g = static_cast<float>((c >> 5) & 0x3F) / 63.0f;
    b = static_cast<float>(c & 0x1F) / 31.0f;
}

// LOD configuration constants
namespace WaveformConfig {
    constexpr uint32_t BASE_SAMPLES_PER_MIP = 256;    // Level 0: 256 samples per mip
    constexpr uint32_t MIP_FACTOR = 4;                 // Each level combines 4 mips
    constexpr uint32_t MAX_LOD_LEVELS = 12;            // Supports ~68 billion samples
    constexpr uint32_t CHUNK_SIZE = 65536;             // Raw samples per disk chunk
    constexpr uint32_t MAX_LOADED_CHUNKS = 64;         // LRU cache size (~4MB/channel)
    constexpr size_t DEFAULT_MEMORY_BUDGET_MB = 64;
}

// Per-mip summary data (16 bytes, GPU-friendly alignment)
struct WaveformMip {
    float min;              // Minimum sample value in range
    float max;              // Maximum sample value in range
    float rms;              // RMS of samples in range
    SampleColor color;      // Dominant color (RGB565)
    uint16_t _pad;          // Alignment padding

    // Compute mip from raw samples
    static WaveformMip fromSamples(const float* samples, size_t count,
                                    const SampleColor* colors = nullptr) {
        WaveformMip mip{};
        if (count == 0) return mip;

        mip.min = samples[0];
        mip.max = samples[0];
        double sumSq = 0.0;

        // Color accumulation (simple average in RGB space)
        uint32_t rSum = 0, gSum = 0, bSum = 0;
        bool hasColors = colors != nullptr;

        for (size_t i = 0; i < count; ++i) {
            float s = samples[i];
            mip.min = std::min(mip.min, s);
            mip.max = std::max(mip.max, s);
            sumSq += static_cast<double>(s) * s;

            if (hasColors) {
                SampleColor c = colors[i];
                rSum += (c >> 11) & 0x1F;
                gSum += (c >> 5) & 0x3F;
                bSum += c & 0x1F;
            }
        }

        mip.rms = static_cast<float>(std::sqrt(sumSq / count));

        if (hasColors) {
            uint32_t n = static_cast<uint32_t>(count);
            mip.color = static_cast<SampleColor>(
                ((rSum / n) << 11) | ((gSum / n) << 5) | (bSum / n)
            );
        } else {
            mip.color = 0; // Default: no color
        }

        return mip;
    }

    // Combine multiple mips into one (for building higher LOD levels)
    static WaveformMip combine(const WaveformMip* mips, size_t count) {
        WaveformMip result{};
        if (count == 0) return result;

        result.min = mips[0].min;
        result.max = mips[0].max;
        double sumRmsSq = 0.0;
        uint32_t rSum = 0, gSum = 0, bSum = 0;

        for (size_t i = 0; i < count; ++i) {
            result.min = std::min(result.min, mips[i].min);
            result.max = std::max(result.max, mips[i].max);
            sumRmsSq += static_cast<double>(mips[i].rms) * mips[i].rms;

            SampleColor c = mips[i].color;
            rSum += (c >> 11) & 0x1F;
            gSum += (c >> 5) & 0x3F;
            bSum += c & 0x1F;
        }

        result.rms = static_cast<float>(std::sqrt(sumRmsSq / count));
        uint32_t n = static_cast<uint32_t>(count);
        result.color = static_cast<SampleColor>(
            ((rSum / n) << 11) | ((gSum / n) << 5) | (bSum / n)
        );

        return result;
    }
};

static_assert(sizeof(WaveformMip) == 16, "WaveformMip must be 16 bytes for GPU alignment");

// A single LOD level containing mip data
struct WaveformLOD {
    std::vector<WaveformMip> mips;  // Summarized data
    uint32_t samplesPerMip;          // How many original samples each mip represents
    uint32_t level;                  // LOD level (0 = finest, increasing = coarser)

    // Number of mips needed for given sample count at this level
    static uint64_t mipCountForSamples(uint64_t totalSamples, uint32_t samplesPerMip) {
        return (totalSamples + samplesPerMip - 1) / samplesPerMip;
    }
};

// Raw sample chunk for sample-level viewing
struct WaveformChunk {
    uint64_t startSample;               // First sample index in this chunk
    std::vector<float> samples;         // Raw sample data
    std::vector<SampleColor> colors;    // Optional per-sample colors (may be empty)
};

// Per-channel waveform data with full LOD pyramid
struct WaveformChannel {
    std::vector<WaveformLOD> lodLevels;  // [0] = finest, [N] = coarsest
    float peakValue = 1.0f;               // Maximum absolute sample value (for auto-scaling)

    // Loaded raw sample chunks (chunk index -> data)
    std::unordered_map<uint64_t, WaveformChunk> loadedChunks;

    // Get mip for a sample position at given LOD level
    const WaveformMip* getMipAt(uint32_t lodLevel, uint64_t samplePos) const {
        if (lodLevel >= lodLevels.size()) return nullptr;
        const auto& lod = lodLevels[lodLevel];
        uint64_t mipIndex = samplePos / lod.samplesPerMip;
        if (mipIndex >= lod.mips.size()) return nullptr;
        return &lod.mips[mipIndex];
    }
};

// View state for the waveform display
struct WaveformView {
    // Visible range in samples (can be fractional for smooth animation)
    double startSample = 0.0;
    double endSample = 44100.0;  // Default 1 second at 44.1kHz

    // Animation targets for smooth zooming
    double targetStartSample = 0.0;
    double targetEndSample = 44100.0;
    float zoomProgress = 1.0f;  // 0 = animating, 1 = done

    // Selection (sample range, optional)
    std::optional<std::pair<uint64_t, uint64_t>> selection;

    // Playhead position (optional)
    std::optional<uint64_t> playhead;

    // Channel visibility
    std::vector<bool> channelVisible;

    // Visual gain multiplier (affects display only, not audio)
    // 1.0 = normal, >1.0 = amplified, <1.0 = attenuated
    float visualGain = 1.0f;

    // Computed properties
    double samplesPerPixel(double viewportWidth) const {
        return (endSample - startSample) / viewportWidth;
    }

    double pixelsPerSample(double viewportWidth) const {
        double spp = samplesPerPixel(viewportWidth);
        return spp > 0.0 ? 1.0 / spp : 0.0;
    }

    double visibleSamples() const {
        return endSample - startSample;
    }

    // Sample position at pixel X
    double sampleAtPixel(double pixelX, double viewportWidth) const {
        return startSample + (pixelX / viewportWidth) * (endSample - startSample);
    }

    // Pixel X for sample position
    double pixelForSample(double sample, double viewportWidth) const {
        if (endSample <= startSample) return 0.0;
        return ((sample - startSample) / (endSample - startSample)) * viewportWidth;
    }

    // Select appropriate LOD level for current zoom
    // Returns {lodLevel, samplesPerMip}
    std::pair<uint32_t, uint32_t> selectLOD(double viewportWidth) const {
        double spp = samplesPerPixel(viewportWidth);

        // Target: ~1-2 mips per pixel for smooth rendering
        // Find LOD level where samplesPerMip is closest to spp
        uint32_t samplesPerMip = WaveformConfig::BASE_SAMPLES_PER_MIP;
        uint32_t level = 0;

        while (level < WaveformConfig::MAX_LOD_LEVELS - 1) {
            uint32_t nextSamplesPerMip = samplesPerMip * WaveformConfig::MIP_FACTOR;
            if (nextSamplesPerMip > spp * 2.0) break; // Don't go coarser than 2 mips/pixel
            samplesPerMip = nextSamplesPerMip;
            ++level;
        }

        return {level, samplesPerMip};
    }

    // Update animation (call each frame)
    // Returns true if still animating
    bool updateAnimation(float deltaSeconds) {
        if (zoomProgress >= 1.0f) return false;

        zoomProgress += deltaSeconds * 8.0f; // ~125ms animation
        if (zoomProgress >= 1.0f) {
            zoomProgress = 1.0f;
            startSample = targetStartSample;
            endSample = targetEndSample;
            return false;
        }

        // Ease out cubic
        float t = 1.0f - zoomProgress;
        float eased = 1.0f - (t * t * t);

        startSample = startSample + (targetStartSample - startSample) * eased;
        endSample = endSample + (targetEndSample - endSample) * eased;
        return true;
    }

    // Zoom centered on a sample position
    void zoomAt(double pivotSample, double factor, uint64_t totalSamples) {
        double newRange = (endSample - startSample) / factor;

        // Maintain pivot position ratio
        double pivotRatio = (pivotSample - startSample) / (endSample - startSample);

        targetStartSample = pivotSample - newRange * pivotRatio;
        targetEndSample = pivotSample + newRange * (1.0 - pivotRatio);

        // Clamp to valid range
        if (targetStartSample < 0) {
            targetEndSample -= targetStartSample;
            targetStartSample = 0;
        }
        if (targetEndSample > static_cast<double>(totalSamples)) {
            double overflow = targetEndSample - totalSamples;
            targetStartSample = std::max(0.0, targetStartSample - overflow);
            targetEndSample = static_cast<double>(totalSamples);
        }

        // Minimum zoom: at least 16 samples visible for sample-level viewing
        if (targetEndSample - targetStartSample < 16.0) {
            double center = (targetStartSample + targetEndSample) / 2.0;
            targetStartSample = center - 8.0;
            targetEndSample = center + 8.0;
        }

        zoomProgress = 0.0f;
    }

    // Pan by sample offset
    void pan(double deltaSamples, uint64_t totalSamples) {
        double range = endSample - startSample;

        startSample -= deltaSamples;
        endSample -= deltaSamples;

        // Clamp
        if (startSample < 0) {
            startSample = 0;
            endSample = range;
        }
        if (endSample > static_cast<double>(totalSamples)) {
            endSample = static_cast<double>(totalSamples);
            startSample = std::max(0.0, endSample - range);
        }

        // Sync targets for immediate pan (no animation)
        targetStartSample = startSample;
        targetEndSample = endSample;
        zoomProgress = 1.0f;
    }

    // Zoom to fit all samples
    void zoomFit(uint64_t totalSamples) {
        targetStartSample = 0;
        targetEndSample = static_cast<double>(totalSamples);
        zoomProgress = 0.0f;
    }

    // Zoom to selection
    void zoomToSelection() {
        if (!selection) return;
        targetStartSample = static_cast<double>(selection->first);
        targetEndSample = static_cast<double>(selection->second);
        zoomProgress = 0.0f;
    }
};

// Complete waveform data for all channels
class WaveformData {
public:
    uint32_t sampleRate = 44100;
    uint64_t totalSamples = 0;
    std::vector<WaveformChannel> channels;

    // Check if data is loaded
    bool isLoaded() const { return totalSamples > 0 && !channels.empty(); }

    // Get duration in seconds
    double durationSeconds() const {
        return sampleRate > 0 ? static_cast<double>(totalSamples) / sampleRate : 0.0;
    }

    // Get mips for a visible range at appropriate LOD level
    void getMipsForRange(uint32_t channel, uint64_t startSample, uint64_t endSample,
                         uint32_t lodLevel, std::vector<WaveformMip>& out) const {
        out.clear();
        if (channel >= channels.size()) return;
        if (lodLevel >= channels[channel].lodLevels.size()) return;

        const auto& lod = channels[channel].lodLevels[lodLevel];
        uint64_t startMip = startSample / lod.samplesPerMip;
        uint64_t endMip = (endSample + lod.samplesPerMip - 1) / lod.samplesPerMip;

        startMip = std::min(startMip, static_cast<uint64_t>(lod.mips.size()));
        endMip = std::min(endMip, static_cast<uint64_t>(lod.mips.size()));

        for (uint64_t i = startMip; i < endMip; ++i) {
            out.push_back(lod.mips[i]);
        }
    }
};

// LRU cache for raw sample chunks
class WaveformChunkCache {
public:
    explicit WaveformChunkCache(size_t maxChunks = WaveformConfig::MAX_LOADED_CHUNKS)
        : maxChunks_(maxChunks) {}

    // Check if chunk is loaded
    bool hasChunk(uint32_t channel, uint64_t chunkIndex) const {
        auto key = makeKey(channel, chunkIndex);
        return chunks_.find(key) != chunks_.end();
    }

    // Get chunk (updates LRU order)
    WaveformChunk* getChunk(uint32_t channel, uint64_t chunkIndex) {
        auto key = makeKey(channel, chunkIndex);
        auto it = chunks_.find(key);
        if (it == chunks_.end()) return nullptr;

        // Move to front of LRU list
        lruOrder_.erase(it->second.lruIt);
        lruOrder_.push_front(key);
        it->second.lruIt = lruOrder_.begin();

        return &it->second.chunk;
    }

    // Insert chunk (may evict LRU)
    void insertChunk(uint32_t channel, uint64_t chunkIndex, WaveformChunk chunk) {
        auto key = makeKey(channel, chunkIndex);

        // Evict if at capacity
        while (chunks_.size() >= maxChunks_ && !lruOrder_.empty()) {
            auto evictKey = lruOrder_.back();
            lruOrder_.pop_back();
            chunks_.erase(evictKey);
        }

        // Insert new chunk
        lruOrder_.push_front(key);
        chunks_[key] = {std::move(chunk), lruOrder_.begin()};
    }

    // Clear all cached chunks
    void clear() {
        chunks_.clear();
        lruOrder_.clear();
    }

    // Current memory usage estimate
    size_t memoryUsage() const {
        size_t total = 0;
        for (const auto& [key, entry] : chunks_) {
            total += entry.chunk.samples.size() * sizeof(float);
            total += entry.chunk.colors.size() * sizeof(SampleColor);
        }
        return total;
    }

private:
    using CacheKey = uint64_t;

    static CacheKey makeKey(uint32_t channel, uint64_t chunkIndex) {
        return (static_cast<uint64_t>(channel) << 48) | chunkIndex;
    }

    struct CacheEntry {
        WaveformChunk chunk;
        std::list<CacheKey>::iterator lruIt;
    };

    size_t maxChunks_;
    std::unordered_map<CacheKey, CacheEntry> chunks_;
    std::list<CacheKey> lruOrder_;  // Front = most recent
};

} // namespace mgfx
