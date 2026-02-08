#pragma once

// MSVC warnings: C4324 (structure padding due to alignas) is intentional for cache-line alignment
#ifdef _MSC_VER
#pragma warning(push)
#pragma warning(disable: 4324)
#endif

// MGFX Sender Classes
//
// Lock-free communication from audio thread to UI thread.
// Similar to iPlug2's ISender template classes.
//
// Usage:
//   // Define your data packet
//   struct MyData {
//       Widget::Tag targetTag;
//       float values[2];
//   };
//
//   // Create a sender
//   Sender<MyData, 64> mSender;
//
//   // In audio thread:
//   mSender.push({.targetTag = 1, .values = {0.5f, 0.8f}});
//
//   // In UI thread (call each frame):
//   mSender.process([&](const MyData& data) {
//       // Handle data, update widgets, etc.
//   });

#include "mgfx_widget.h"
#include "mgfx_window_function.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <functional>

namespace mgfx {

// ─────────────────────────────────────────────────────────────────────────────
// Generic Sender - Lock-Free SPSC Queue
// ─────────────────────────────────────────────────────────────────────────────

/// Generic lock-free sender for audio→UI communication.
///
/// @tparam T Data packet type (should be trivially copyable)
/// @tparam Capacity Maximum number of items in the queue (must be power of 2)
template<typename T, size_t Capacity = 64>
class Sender {
    static_assert((Capacity & (Capacity - 1)) == 0, "Capacity must be power of 2");

public:
    Sender() : mHead(0), mTail(0) {}

    /// Push a data packet (audio thread).
    /// @return true if successful, false if queue is full.
    /// @note Lock-free, real-time safe.
    bool push(const T& item) {
        size_t head = mHead.load(std::memory_order_relaxed);
        size_t next = (head + 1) & (Capacity - 1);
        if (next == mTail.load(std::memory_order_acquire)) {
            return false;  // Full - drop the data
        }
        mData[head] = item;
        mHead.store(next, std::memory_order_release);
        return true;
    }

    /// Process all queued items (UI thread).
    /// @param func Callback for each item
    /// @return Number of items processed
    /// @note Call this once per frame from the UI thread.
    template<typename Func>
    size_t process(Func&& func) {
        size_t count = 0;
        T item;
        while (pop(item)) {
            func(item);
            ++count;
        }
        return count;
    }

    /// Check if queue has any data (UI thread).
    bool hasData() const {
        return mTail.load(std::memory_order_relaxed) !=
               mHead.load(std::memory_order_acquire);
    }

    /// Clear all queued items (UI thread).
    void clear() {
        mTail.store(mHead.load(std::memory_order_relaxed),
                    std::memory_order_relaxed);
    }

private:
    bool pop(T& item) {
        size_t tail = mTail.load(std::memory_order_relaxed);
        if (tail == mHead.load(std::memory_order_acquire)) {
            return false;  // Empty
        }
        item = mData[tail];
        mTail.store((tail + 1) & (Capacity - 1), std::memory_order_release);
        return true;
    }

    alignas(64) std::array<T, Capacity> mData;  // Cache line aligned
    alignas(64) std::atomic<size_t> mHead;
    alignas(64) std::atomic<size_t> mTail;
};

// ─────────────────────────────────────────────────────────────────────────────
// Peak Data Packet
// ─────────────────────────────────────────────────────────────────────────────

/// Peak level data for up to MaxChannels.
template<size_t MaxChannels = 2>
struct PeakData {
    Widget::Tag targetTag = Widget::kNoTag;
    int channelCount = 0;
    int channelOffset = 0;
    std::array<float, MaxChannels> peaks{};
};

// ─────────────────────────────────────────────────────────────────────────────
// Peak Sender - Send Peak Levels from Audio Thread
// ─────────────────────────────────────────────────────────────────────────────

/// Sends peak levels from the audio thread to the UI.
///
/// @tparam MaxChannels Maximum number of channels to track
/// @tparam QueueSize Size of the lock-free queue (power of 2)
template<size_t MaxChannels = 2, size_t QueueSize = 64>
class PeakSender {
public:
    using Data = PeakData<MaxChannels>;

    /// Process a block of audio samples (audio thread).
    /// @param inputs Array of channel pointers (deinterleaved)
    /// @param nFrames Number of frames in the block
    /// @param tag Widget tag to receive the data
    /// @param nChans Number of channels to process
    /// @param chanOffset Channel offset in the data packet
    /// @note Lock-free, real-time safe.
    void processBlock(const float* const* inputs, int nFrames,
                      Widget::Tag tag = Widget::kNoTag,
                      int nChans = MaxChannels, int chanOffset = 0)
    {
        Data data;
        data.targetTag = tag;
        data.channelCount = std::min(nChans, static_cast<int>(MaxChannels));
        data.channelOffset = chanOffset;

        for (int ch = 0; ch < data.channelCount; ++ch) {
            float peak = 0.f;
            const float* in = inputs[ch];
            for (int i = 0; i < nFrames; ++i) {
                float abs = std::fabs(in[i]);
                if (abs > peak) peak = abs;
            }
            data.peaks[ch] = peak;
        }

        mSender.push(data);
    }

    /// Process interleaved audio samples (audio thread).
    /// @param interleavedSamples Interleaved sample data (L R L R ...)
    /// @param nFrames Number of frames
    /// @param nChans Number of interleaved channels
    /// @param tag Widget tag to receive the data
    /// @note Lock-free, real-time safe. No allocation.
    void processBlockInterleaved(const float* interleavedSamples, int nFrames,
                                 int nChans, Widget::Tag tag = Widget::kNoTag)
    {
        Data data;
        data.targetTag = tag;
        data.channelCount = std::min(nChans, static_cast<int>(MaxChannels));
        data.channelOffset = 0;

        for (int ch = 0; ch < data.channelCount; ++ch) {
            float peak = 0.f;
            for (int i = 0; i < nFrames; ++i) {
                float abs = std::fabs(interleavedSamples[i * nChans + ch]);
                if (abs > peak) peak = abs;
            }
            data.peaks[ch] = peak;
        }

        mSender.push(data);
    }

    /// Transmit to widget context, updating widgets by tag (UI thread).
    /// @param ctx The widget context
    /// @param callback Function called for each peak update
    void transmit(WidgetContext& ctx,
                  std::function<void(Widget*, const Data&)> callback)
    {
        mSender.process([&](const Data& data) {
            if (data.targetTag != Widget::kNoTag && callback) {
                Widget* widget = ctx.widgetWithTag(data.targetTag);
                if (widget) {
                    callback(widget, data);
                }
            }
        });
    }

    /// Process all queued items with a custom callback (UI thread).
    template<typename Func>
    size_t process(Func&& func) {
        return mSender.process(std::forward<Func>(func));
    }

    /// Check if there's data to process.
    bool hasData() const { return mSender.hasData(); }

private:
    Sender<Data, QueueSize> mSender;
};

// ─────────────────────────────────────────────────────────────────────────────
// FFT Utilities
// ─────────────────────────────────────────────────────────────────────────────

/// Simple radix-2 FFT for spectrum analysis.
template<size_t FFTSize>
class SimpleFFT {
    static_assert((FFTSize & (FFTSize - 1)) == 0, "FFTSize must be power of 2");

public:
    SimpleFFT() {
        // Precompute twiddle factors
        for (size_t i = 0; i < FFTSize / 2; ++i) {
            double angle = -2.0 * M_PI * i / FFTSize;
            mTwiddleReal[i] = static_cast<float>(std::cos(angle));
            mTwiddleImag[i] = static_cast<float>(std::sin(angle));
        }

        // Precompute bit-reversal indices
        for (size_t i = 0; i < FFTSize; ++i) {
            size_t j = 0, n = i;
            for (size_t k = 0; k < log2N(); ++k) {
                j = (j << 1) | (n & 1);
                n >>= 1;
            }
            mBitReverse[i] = j;
        }
    }

    /// Apply window function to samples.
    void applyWindow(float* samples, WindowType type) const {
        switch (type) {
            case WindowType::Rectangular:
                break;
            case WindowType::Hann:
                for (size_t i = 0; i < FFTSize; ++i) {
                    float w = 0.5f * (1.0f - std::cos(2.0f * static_cast<float>(M_PI) * i / (FFTSize - 1)));
                    samples[i] *= w;
                }
                break;
            case WindowType::Hamming:
                for (size_t i = 0; i < FFTSize; ++i) {
                    float w = 0.54f - 0.46f * std::cos(2.0f * static_cast<float>(M_PI) * i / (FFTSize - 1));
                    samples[i] *= w;
                }
                break;
            case WindowType::BlackmanHarris:
                for (size_t i = 0; i < FFTSize; ++i) {
                    float n = static_cast<float>(i) / (FFTSize - 1);
                    float w = 0.35875f - 0.48829f * std::cos(2.0f * static_cast<float>(M_PI) * n)
                            + 0.14128f * std::cos(4.0f * static_cast<float>(M_PI) * n)
                            - 0.01168f * std::cos(6.0f * static_cast<float>(M_PI) * n);
                    samples[i] *= w;
                }
                break;
        }
    }

    /// Compute FFT and return magnitudes (normalized 0-1).
    void computeMagnitudes(const float* input, float* magnitudes) {
        // Bit-reverse copy
        for (size_t i = 0; i < FFTSize; ++i) {
            mReal[mBitReverse[i]] = input[i];
            mImag[mBitReverse[i]] = 0.f;
        }

        // Cooley-Tukey FFT
        for (size_t stage = 1; stage <= log2N(); ++stage) {
            size_t m = size_t(1) << stage;
            size_t halfM = m / 2;
            size_t step = FFTSize / m;

            for (size_t k = 0; k < FFTSize; k += m) {
                for (size_t j = 0; j < halfM; ++j) {
                    size_t idx = j * step;
                    float tReal = mTwiddleReal[idx] * mReal[k + j + halfM]
                                - mTwiddleImag[idx] * mImag[k + j + halfM];
                    float tImag = mTwiddleReal[idx] * mImag[k + j + halfM]
                                + mTwiddleImag[idx] * mReal[k + j + halfM];

                    float uReal = mReal[k + j];
                    float uImag = mImag[k + j];

                    mReal[k + j] = uReal + tReal;
                    mImag[k + j] = uImag + tImag;
                    mReal[k + j + halfM] = uReal - tReal;
                    mImag[k + j + halfM] = uImag - tImag;
                }
            }
        }

        // Compute magnitudes (first half only due to symmetry)
        float maxMag = 1.0f;
        for (size_t i = 0; i < FFTSize / 2; ++i) {
            float mag = std::sqrt(mReal[i] * mReal[i] + mImag[i] * mImag[i]);
            magnitudes[i] = mag;
            if (mag > maxMag) maxMag = mag;
        }

        // Normalize
        float invMax = 1.0f / maxMag;
        for (size_t i = 0; i < FFTSize / 2; ++i) {
            magnitudes[i] *= invMax;
        }
    }

private:
    static constexpr size_t log2N() {
        size_t n = FFTSize, log = 0;
        while (n > 1) { n >>= 1; ++log; }
        return log;
    }

    std::array<float, FFTSize / 2> mTwiddleReal;
    std::array<float, FFTSize / 2> mTwiddleImag;
    std::array<size_t, FFTSize> mBitReverse;
    std::array<float, FFTSize> mReal;
    std::array<float, FFTSize> mImag;
};

// ─────────────────────────────────────────────────────────────────────────────
// Spectrum Data Packet
// ─────────────────────────────────────────────────────────────────────────────

/// Spectrum data for up to MaxChannels.
template<size_t FFTSize, size_t MaxChannels = 2>
struct SpectrumData {
    Widget::Tag targetTag = Widget::kNoTag;
    int channelCount = 0;
    std::array<std::array<float, FFTSize / 2>, MaxChannels> magnitudes{};
};

// ─────────────────────────────────────────────────────────────────────────────
// Spectrum Sender - Perform FFT and Send Spectrum Data
// ─────────────────────────────────────────────────────────────────────────────

/// Sends FFT spectrum data from the audio thread to the UI.
///
/// @tparam FFTSize FFT size (must be power of 2)
/// @tparam MaxChannels Maximum number of channels
/// @tparam QueueSize Size of the lock-free queue (power of 2)
template<size_t FFTSize = 1024, size_t MaxChannels = 2, size_t QueueSize = 8>
class SpectrumSender {
    static_assert((FFTSize & (FFTSize - 1)) == 0, "FFTSize must be power of 2");

public:
    using Data = SpectrumData<FFTSize, MaxChannels>;
    static constexpr size_t kBinCount = FFTSize / 2;

    SpectrumSender() : mWritePos(0), mWindowType(WindowType::Hann) {
        for (auto& buf : mInputBuffer) buf.fill(0.f);
    }

    /// Set the window function type.
    void setWindowType(WindowType type) { mWindowType = type; }

    /// Process a block of audio samples (audio thread).
    /// @param inputs Array of channel pointers (deinterleaved)
    /// @param nFrames Number of frames in the block
    /// @param tag Widget tag to receive the data
    /// @param nChans Number of channels to process
    /// @note Lock-free, real-time safe.
    void processBlock(const float* const* inputs, int nFrames,
                      Widget::Tag tag = Widget::kNoTag,
                      int nChans = MaxChannels)
    {
        int chans = std::min(nChans, static_cast<int>(MaxChannels));

        for (int i = 0; i < nFrames; ++i) {
            for (int ch = 0; ch < chans; ++ch) {
                mInputBuffer[ch][mWritePos] = inputs[ch][i];
            }
            mWritePos = (mWritePos + 1) % FFTSize;

            // When buffer is full, compute FFT
            if (mWritePos == 0) {
                computeAndSend(chans, tag);
            }
        }
    }

    /// Process interleaved audio samples (audio thread).
    /// @param interleavedSamples Interleaved sample data (L R L R ...)
    /// @param nFrames Number of frames
    /// @param nChans Number of interleaved channels
    /// @param tag Widget tag to receive the data
    /// @note Lock-free, real-time safe. No allocation.
    void processBlockInterleaved(const float* interleavedSamples, int nFrames,
                                 int nChans, Widget::Tag tag = Widget::kNoTag)
    {
        int chans = std::min(nChans, static_cast<int>(MaxChannels));

        for (int i = 0; i < nFrames; ++i) {
            for (int ch = 0; ch < chans; ++ch) {
                mInputBuffer[ch][mWritePos] = interleavedSamples[i * nChans + ch];
            }
            mWritePos = (mWritePos + 1) % FFTSize;

            if (mWritePos == 0) {
                computeAndSend(chans, tag);
            }
        }
    }

    /// Process all queued items with a callback (UI thread).
    template<typename Func>
    size_t process(Func&& func) {
        return mSender.process(std::forward<Func>(func));
    }

    /// Transmit to widget context (UI thread).
    void transmit(WidgetContext& ctx,
                  std::function<void(Widget*, const Data&)> callback)
    {
        mSender.process([&](const Data& data) {
            if (data.targetTag != Widget::kNoTag && callback) {
                Widget* widget = ctx.widgetWithTag(data.targetTag);
                if (widget) {
                    callback(widget, data);
                }
            }
        });
    }

    bool hasData() const { return mSender.hasData(); }

private:
    void computeAndSend(int chans, Widget::Tag tag) {
        Data data;
        data.targetTag = tag;
        data.channelCount = chans;

        for (int ch = 0; ch < chans; ++ch) {
            std::array<float, FFTSize> windowed;
            std::copy(mInputBuffer[ch].begin(), mInputBuffer[ch].end(),
                      windowed.begin());
            mFFT.applyWindow(windowed.data(), mWindowType);
            mFFT.computeMagnitudes(windowed.data(),
                                   data.magnitudes[ch].data());
        }

        mSender.push(data);
    }

    SimpleFFT<FFTSize> mFFT;
    std::array<std::array<float, FFTSize>, MaxChannels> mInputBuffer;
    size_t mWritePos;
    WindowType mWindowType;
    Sender<Data, QueueSize> mSender;
};

// ─────────────────────────────────────────────────────────────────────────────
// Buffer Data Packet
// ─────────────────────────────────────────────────────────────────────────────

/// Waveform buffer data for up to MaxChannels.
template<size_t BufferSize, size_t MaxChannels = 2>
struct BufferData {
    Widget::Tag targetTag = Widget::kNoTag;
    int channelCount = 0;
    std::array<std::array<float, BufferSize>, MaxChannels> samples{};
};

// ─────────────────────────────────────────────────────────────────────────────
// Buffer Sender - Send Waveform Buffers
// ─────────────────────────────────────────────────────────────────────────────

/// Sends waveform buffers from the audio thread to the UI.
///
/// @tparam BufferSize Number of samples per buffer
/// @tparam MaxChannels Maximum number of channels
/// @tparam QueueSize Size of the lock-free queue (power of 2)
template<size_t BufferSize = 512, size_t MaxChannels = 2, size_t QueueSize = 16>
class BufferSender {
public:
    using Data = BufferData<BufferSize, MaxChannels>;

    BufferSender() : mWritePos(0) {
        for (auto& buf : mBuffer) buf.fill(0.f);
    }

    /// Process a block of audio samples (audio thread).
    /// @param inputs Array of channel pointers (deinterleaved)
    /// @param nFrames Number of frames in the block
    /// @param tag Widget tag to receive the data
    /// @param nChans Number of channels to process
    /// @note Lock-free, real-time safe.
    void processBlock(const float* const* inputs, int nFrames,
                      Widget::Tag tag = Widget::kNoTag,
                      int nChans = MaxChannels)
    {
        int chans = std::min(nChans, static_cast<int>(MaxChannels));

        for (int i = 0; i < nFrames; ++i) {
            for (int ch = 0; ch < chans; ++ch) {
                mBuffer[ch][mWritePos] = inputs[ch][i];
            }
            mWritePos++;

            if (mWritePos >= BufferSize) {
                flushAndSend(chans, tag);
            }
        }
    }

    /// Process interleaved audio samples (audio thread).
    /// @param interleavedSamples Interleaved sample data (L R L R ...)
    /// @param nFrames Number of frames
    /// @param nChans Number of interleaved channels
    /// @param tag Widget tag to receive the data
    /// @note Lock-free, real-time safe. No allocation.
    void processBlockInterleaved(const float* interleavedSamples, int nFrames,
                                 int nChans, Widget::Tag tag = Widget::kNoTag)
    {
        int chans = std::min(nChans, static_cast<int>(MaxChannels));

        for (int i = 0; i < nFrames; ++i) {
            for (int ch = 0; ch < chans; ++ch) {
                mBuffer[ch][mWritePos] = interleavedSamples[i * nChans + ch];
            }
            mWritePos++;

            if (mWritePos >= BufferSize) {
                flushAndSend(chans, tag);
            }
        }
    }

    /// Process all queued items with a callback (UI thread).
    template<typename Func>
    size_t process(Func&& func) {
        return mSender.process(std::forward<Func>(func));
    }

    /// Transmit to widget context (UI thread).
    void transmit(WidgetContext& ctx,
                  std::function<void(Widget*, const Data&)> callback)
    {
        mSender.process([&](const Data& data) {
            if (data.targetTag != Widget::kNoTag && callback) {
                Widget* widget = ctx.widgetWithTag(data.targetTag);
                if (widget) {
                    callback(widget, data);
                }
            }
        });
    }

    bool hasData() const { return mSender.hasData(); }

private:
    void flushAndSend(int chans, Widget::Tag tag) {
        Data data;
        data.targetTag = tag;
        data.channelCount = chans;

        for (int ch = 0; ch < chans; ++ch) {
            std::copy(mBuffer[ch].begin(), mBuffer[ch].end(),
                      data.samples[ch].begin());
        }

        mSender.push(data);
        mWritePos = 0;
    }

    std::array<std::array<float, BufferSize>, MaxChannels> mBuffer;
    size_t mWritePos;
    Sender<Data, QueueSize> mSender;
};

} // namespace mgfx

#ifdef _MSC_VER
#pragma warning(pop)
#endif
