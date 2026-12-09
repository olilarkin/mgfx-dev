#pragma once

#include <SDL3/SDL_audio.h>
#include <atomic>
#include <cstdint>
#include <functional>
#include <array>

namespace mgfx {

#ifdef _MSC_VER
#pragma warning(push)
#pragma warning(disable : 4324)  // structure was padded due to alignment specifier
#endif

// Lock-free SPSC ring buffer for audio samples (stereo float pairs)
// Producer: GPU readback thread
// Consumer: SDL audio callback
template<size_t Capacity>
class AudioRingBuffer {
    static_assert((Capacity & (Capacity - 1)) == 0, "Capacity must be power of 2");

public:
    AudioRingBuffer() : head_(0), tail_(0) {}

    // Push stereo sample pair (called from GPU readback)
    bool push(float left, float right) {
        size_t head = head_.load(std::memory_order_relaxed);
        size_t next = (head + 1) & (Capacity - 1);
        if (next == tail_.load(std::memory_order_acquire)) {
            return false;  // Full
        }
        buffer_[head * 2] = left;
        buffer_[head * 2 + 1] = right;
        head_.store(next, std::memory_order_release);
        return true;
    }

    // Push block of stereo samples
    size_t pushBlock(const float* stereoSamples, size_t frameCount) {
        size_t pushed = 0;
        for (size_t i = 0; i < frameCount; ++i) {
            if (!push(stereoSamples[i * 2], stereoSamples[i * 2 + 1])) {
                break;
            }
            ++pushed;
        }
        return pushed;
    }

    // Pop stereo sample pair (called from audio thread)
    bool pop(float& left, float& right) {
        size_t tail = tail_.load(std::memory_order_relaxed);
        if (tail == head_.load(std::memory_order_acquire)) {
            return false;  // Empty
        }
        left = buffer_[tail * 2];
        right = buffer_[tail * 2 + 1];
        tail_.store((tail + 1) & (Capacity - 1), std::memory_order_release);
        return true;
    }

    // Pop block of stereo samples
    size_t popBlock(float* stereoSamples, size_t frameCount) {
        size_t popped = 0;
        for (size_t i = 0; i < frameCount; ++i) {
            if (!pop(stereoSamples[i * 2], stereoSamples[i * 2 + 1])) {
                break;
            }
            ++popped;
        }
        return popped;
    }

    // Get number of available frames
    size_t available() const {
        size_t head = head_.load(std::memory_order_acquire);
        size_t tail = tail_.load(std::memory_order_relaxed);
        return (head - tail) & (Capacity - 1);
    }

    // Get free space in frames
    size_t freeSpace() const {
        return Capacity - 1 - available();
    }

    void clear() {
        tail_.store(head_.load(std::memory_order_relaxed), std::memory_order_relaxed);
    }

private:
    alignas(64) std::array<float, Capacity * 2> buffer_;  // Stereo interleaved
    alignas(64) std::atomic<size_t> head_;
    alignas(64) std::atomic<size_t> tail_;
};

#ifdef _MSC_VER
#pragma warning(pop)
#endif

// Audio generator class - manages SDL3 audio output
// Pulls samples from a ring buffer in the audio callback
class AudioGenerator {
public:
    static constexpr int kSampleRate = 44100;
    static constexpr int kChannels = 2;
    static constexpr size_t kBufferCapacity = 8192;  // ~186ms at 44100Hz

    AudioGenerator();
    ~AudioGenerator();

    // Non-copyable
    AudioGenerator(const AudioGenerator&) = delete;
    AudioGenerator& operator=(const AudioGenerator&) = delete;

    bool isValid() const { return deviceId_ != 0 && stream_ != nullptr; }
    int sampleRate() const { return deviceSpec_.freq; }

    // Push audio samples to the buffer (thread-safe)
    // Returns number of frames actually pushed
    size_t pushSamples(const float* stereoSamples, size_t frameCount);

    // Get buffer statistics
    size_t bufferedFrames() const { return buffer_.available(); }
    size_t bufferFreeSpace() const { return buffer_.freeSpace(); }

    // Volume control (0.0 - 1.0)
    void setVolume(float vol) { volume_.store(vol); }
    float volume() const { return volume_.load(); }

    // Statistics
    uint64_t samplesPlayed() const { return samplesPlayed_.load(); }
    uint64_t underruns() const { return underruns_.load(); }
    void resetStats() { samplesPlayed_ = 0; underruns_ = 0; }

private:
    bool audioInitialized_ = false;
    SDL_AudioDeviceID deviceId_ = 0;
    SDL_AudioStream* stream_ = nullptr;
    SDL_AudioSpec deviceSpec_ = {};

    AudioRingBuffer<kBufferCapacity> buffer_;
    std::array<float, kBufferCapacity * kChannels> outputBuffer_{};
    std::atomic<float> volume_{1.0f};
    std::atomic<uint64_t> samplesPlayed_{0};
    std::atomic<uint64_t> underruns_{0};

    static void SDLCALL audioCallback(void* userdata, SDL_AudioStream* stream, int additionalAmount, int totalAmount);
    void fillAudioBuffer(int additionalAmount);
};

} // namespace mgfx
