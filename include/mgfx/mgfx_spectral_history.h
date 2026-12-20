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
#include <memory>

namespace mgfx {

/// Spectrum history with a non-blocking, allocation-free producer.
///
/// @tparam NumBins Number of frequency bins per frame (e.g., 512, 1024)
/// @tparam HistorySize Number of historical frames to store (e.g., 128, 256)
///
/// Thread safety:
///   - pushFrame() is called from audio/FFT processing thread
///   - getFrame(), copyToBuffer(), etc. are called from render thread
///   - One producer and one consumer. Stop both before clear() or destruction.
template <size_t NumBins = 512, size_t HistorySize = 128>
class SpectralHistory {
public:
    static constexpr size_t kNumBins = NumBins;
    static constexpr size_t kHistorySize = HistorySize;

    SpectralHistory() : slots_(std::make_unique<Slot[]>(kSlots)) {}

    /// Push a new FFT frame (audio thread). Unused bins are zeroed.
    void pushFrame(const float* magnitudes, size_t numBins) {
        const auto sequence = frameCount_.load(std::memory_order_relaxed) + 1;
        auto& slot = slots_[sequence % kSlots];
        auto& frame = slot.frames[slot.writer];
        const auto count = std::min(numBins, NumBins);
        if (count) std::copy_n(magnitudes, count, frame.bins.begin());
        std::fill(frame.bins.begin() + count, frame.bins.end(), 0.0f);
        frame.sequence = sequence;
        slot.publish();
        frameCount_.store(sequence, std::memory_order_release);
    }

    /// Get the logical index of the most recently published frame.
    size_t currentIndex() const { return frameCount() % HistorySize; }

    /// Offset zero is the newest frame. The producer cannot invalidate the view.
    /// A later consumer read that refreshes the same slot can invalidate it.
    const float* getFrame(size_t offset = 0) const {
        offset %= HistorySize;
        for (;;) {
            const auto newest = frameCount();
            if (offset >= newest) return silence_.data();
            const auto sequence = newest - offset;
            const auto& frame = slots_[sequence % kSlots].acquire();
            if (frame.sequence == sequence) return frame.bins.data();
        }
    }

    float getMagnitude(size_t bin, size_t historyOffset = 0) const {
        return bin < NumBins ? getFrame(historyOffset)[bin] : 0.0f;
    }

    /// Copy NumBins * HistorySize floats, oldest to newest.
    void copyToBuffer(float* buffer) const { copyHistory(buffer, false); }

    /// Copy NumBins * HistorySize floats, newest to oldest.
    void copyToBufferReversed(float* buffer) const { copyHistory(buffer, true); }

    uint64_t frameCount() const { return frameCount_.load(std::memory_order_acquire); }

    /// Clear while processing is stopped. Unfilled history reads as silence.
    void clear() { frameCount_.store(0, std::memory_order_relaxed); }

private:
    static_assert(HistorySize > 0 && NumBins > 0);
    // One extra slot lets the producer prepare the next frame without
    // displacing the oldest member of the currently published history.
    static constexpr size_t kSlots = HistorySize + 1;
    using Bins = std::array<float, NumBins>;
    struct Frame {
        Bins bins{};
        uint64_t sequence = 0;
    };

    // Each slot has a producer frame, a pending frame and a consumer frame.
    // Only exchange transfers ownership. A slow reader never stalls a wrap.
    struct Slot {
        static constexpr int ready = 4;
        Frame frames[3];
        int writer = 0;
        std::atomic<int> pending{1};
        int reader = 2;

        void publish() {
            writer = pending.exchange(writer | ready, std::memory_order_acq_rel) & ~ready;
        }

        const Frame& acquire() {
            if (pending.load(std::memory_order_acquire) & ready) {
                reader = pending.exchange(reader, std::memory_order_acq_rel) & ~ready;
            }
            return frames[reader];
        }
    };

    void copyHistory(float* buffer, bool reversed) const {
        // Acquire oldest first in both directions. If the producer overtakes
        // us, restart from a newer window instead of mixing generations.
        for (;;) {
            const auto newest = frameCount();
            size_t i = 0;
            for (; i < HistorySize; ++i) {
                const auto offset = HistorySize - 1 - i;
                const Bins* bins = &silence_;
                if (offset < newest) {
                    const auto sequence = newest - offset;
                    const auto& frame = slots_[sequence % kSlots].acquire();
                    if (frame.sequence != sequence) break;
                    bins = &frame.bins;
                }
                std::copy_n(bins->data(), NumBins, buffer + (reversed ? offset : i) * NumBins);
            }
            if (i == HistorySize) return;
        }
    }

    inline static constexpr Bins silence_{};
    std::unique_ptr<Slot[]> slots_;
    std::atomic<uint64_t> frameCount_{0};
};

} // namespace mgfx
