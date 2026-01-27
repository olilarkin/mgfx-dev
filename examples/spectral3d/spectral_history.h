#pragma once

#include <atomic>
#include <array>
#include <cstdint>
#include <cstring>
#include <algorithm>

// Thread-safe spectral history ring buffer for audio visualization
// Stores N frames of FFT magnitudes for multi-frame visualizations
//
// Template parameters:
//   NumBins: Number of frequency bins per frame (e.g., 512, 1024)
//   HistorySize: Number of historical frames to store (e.g., 128, 256)
//
// Thread safety:
//   - pushFrame() is called from the audio/FFT processing thread
//   - getFrame(), copyToBuffer(), etc. are called from render thread
//   - Uses atomic write index with acquire/release semantics
template <size_t NumBins = 512, size_t HistorySize = 128>
class SpectralHistory {
public:
    static constexpr size_t kNumBins = NumBins;
    static constexpr size_t kHistorySize = HistorySize;

    SpectralHistory() {
        // Initialize all frames to zero
        for (auto& frame : frames_) {
            frame.fill(0.0f);
        }
    }

    // Push a new FFT frame (called from audio thread)
    // magnitudes: array of normalized magnitudes [0, 1]
    // numBins: number of bins to copy (will be clamped to NumBins)
    void pushFrame(const float* magnitudes, size_t numBins) {
        size_t idx = writeIndex_.load(std::memory_order_relaxed);
        size_t next = (idx + 1) % HistorySize;

        // Copy magnitudes to next slot
        size_t copyCount = std::min(numBins, NumBins);
        std::memcpy(frames_[next].data(), magnitudes, copyCount * sizeof(float));

        // Zero remaining bins if source is smaller
        if (copyCount < NumBins) {
            std::memset(frames_[next].data() + copyCount, 0,
                       (NumBins - copyCount) * sizeof(float));
        }

        // Update write index
        writeIndex_.store(next, std::memory_order_release);
    }

    // Get the current (most recent) frame index
    size_t currentIndex() const {
        return writeIndex_.load(std::memory_order_acquire);
    }

    // Get a specific frame by offset from current (0 = current, 1 = previous, etc.)
    // Returns pointer to the frame data (NumBins floats)
    const float* getFrame(size_t offset = 0) const {
        size_t idx = currentIndex();
        size_t frameIdx = (idx + HistorySize - (offset % HistorySize)) % HistorySize;
        return frames_[frameIdx].data();
    }

    // Get magnitude at specific bin and history offset
    float getMagnitude(size_t bin, size_t historyOffset = 0) const {
        if (bin >= NumBins) return 0.0f;
        return getFrame(historyOffset)[bin];
    }

    // Copy all history frames to a linear buffer (oldest to newest)
    // Buffer should be at least NumBins * HistorySize floats
    void copyToBuffer(float* buffer) const {
        size_t idx = currentIndex();

        for (size_t h = 0; h < HistorySize; h++) {
            // Start from oldest frame
            size_t frameIdx = (idx + 1 + h) % HistorySize;
            std::memcpy(buffer + h * NumBins,
                       frames_[frameIdx].data(),
                       NumBins * sizeof(float));
        }
    }

    // Copy history to a buffer in reverse order (newest to oldest)
    void copyToBufferReversed(float* buffer) const {
        size_t idx = currentIndex();

        for (size_t h = 0; h < HistorySize; h++) {
            size_t frameIdx = (idx + HistorySize - h) % HistorySize;
            std::memcpy(buffer + h * NumBins,
                       frames_[frameIdx].data(),
                       NumBins * sizeof(float));
        }
    }

    // Get total number of frames received
    uint64_t frameCount() const {
        return frameCount_.load(std::memory_order_relaxed);
    }

    // Clear all history
    void clear() {
        for (auto& frame : frames_) {
            frame.fill(0.0f);
        }
        writeIndex_.store(0, std::memory_order_release);
        frameCount_.store(0, std::memory_order_release);
    }

private:
    std::array<std::array<float, NumBins>, HistorySize> frames_{};
    std::atomic<size_t> writeIndex_{0};
    std::atomic<uint64_t> frameCount_{0};
};
