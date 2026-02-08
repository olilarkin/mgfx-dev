#pragma once

// MGFX Spectral History
//
// Thread-safe ring buffer of FFT frames for multi-frame audio visualizations
// (spectrograms, 3D frequency plots, waterfall displays, etc.)
//
// Usage:
//   mgfx::SpectralHistory<512, 128> history;
//
//   // Audio/FFT thread:
//   history.pushFrame(magnitudes, numBins);
//
//   // Render thread:
//   const float* current = history.getFrame(0);   // Most recent
//   const float* prev = history.getFrame(1);       // Previous frame
//   history.copyToBuffer(linearBuffer);             // All frames oldest→newest

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <cstring>

namespace mgfx {

/// Lock-free ring buffer of FFT magnitude frames.
///
/// @tparam NumBins Number of frequency bins per frame (e.g., 512, 1024)
/// @tparam HistorySize Number of historical frames to store (e.g., 128, 256)
///
/// Thread safety:
///   - pushFrame() is called from audio/FFT processing thread
///   - getFrame(), copyToBuffer(), etc. are called from render thread
///   - Uses atomic write index with acquire/release semantics
template <size_t NumBins = 512, size_t HistorySize = 128>
class SpectralHistory {
public:
    static constexpr size_t kNumBins = NumBins;
    static constexpr size_t kHistorySize = HistorySize;

    SpectralHistory() {
        for (auto& frame : frames_) {
            frame.fill(0.0f);
        }
    }

    /// Push a new FFT frame (audio thread).
    /// @param magnitudes Array of normalized magnitudes [0, 1]
    /// @param numBins Number of bins to copy (clamped to NumBins)
    void pushFrame(const float* magnitudes, size_t numBins) {
        size_t idx = writeIndex_.load(std::memory_order_relaxed);
        size_t next = (idx + 1) % HistorySize;

        size_t copyCount = std::min(numBins, NumBins);
        std::memcpy(frames_[next].data(), magnitudes, copyCount * sizeof(float));

        if (copyCount < NumBins) {
            std::memset(frames_[next].data() + copyCount, 0,
                       (NumBins - copyCount) * sizeof(float));
        }

        writeIndex_.store(next, std::memory_order_release);
        frameCount_.fetch_add(1, std::memory_order_relaxed);
    }

    /// Get the current (most recent) frame index.
    size_t currentIndex() const {
        return writeIndex_.load(std::memory_order_acquire);
    }

    /// Get a frame by offset from current (0 = current, 1 = previous, etc.).
    /// @return Pointer to NumBins floats.
    const float* getFrame(size_t offset = 0) const {
        size_t idx = currentIndex();
        size_t frameIdx = (idx + HistorySize - (offset % HistorySize)) % HistorySize;
        return frames_[frameIdx].data();
    }

    /// Get magnitude at specific bin and history offset.
    float getMagnitude(size_t bin, size_t historyOffset = 0) const {
        if (bin >= NumBins) return 0.0f;
        return getFrame(historyOffset)[bin];
    }

    /// Copy all history frames to a linear buffer (oldest to newest).
    /// @param buffer Must be at least NumBins * HistorySize floats.
    void copyToBuffer(float* buffer) const {
        size_t idx = currentIndex();
        for (size_t h = 0; h < HistorySize; h++) {
            size_t frameIdx = (idx + 1 + h) % HistorySize;
            std::memcpy(buffer + h * NumBins,
                       frames_[frameIdx].data(),
                       NumBins * sizeof(float));
        }
    }

    /// Copy history in reverse order (newest to oldest).
    void copyToBufferReversed(float* buffer) const {
        size_t idx = currentIndex();
        for (size_t h = 0; h < HistorySize; h++) {
            size_t frameIdx = (idx + HistorySize - h) % HistorySize;
            std::memcpy(buffer + h * NumBins,
                       frames_[frameIdx].data(),
                       NumBins * sizeof(float));
        }
    }

    /// Get total number of frames received.
    uint64_t frameCount() const {
        return frameCount_.load(std::memory_order_relaxed);
    }

    /// Clear all history.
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

} // namespace mgfx
