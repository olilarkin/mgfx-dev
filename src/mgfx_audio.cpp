// MGFX Audio Data Bridge Implementation
//
// Double-buffered shared memory for lock-free audio→JS communication.

#include "mgfx_audio.h"

#ifdef MGFX_HAS_JS

#include "mgfx_js.h"

#include <algorithm>
#include <atomic>
#include <cstdlib>
#include <cstring>

// Platform-specific aligned allocation
#if defined(_MSC_VER)
#include <malloc.h>
#define ALIGNED_ALLOC(alignment, size) _aligned_malloc(size, alignment)
#define ALIGNED_FREE(ptr) _aligned_free(ptr)
#else
#define ALIGNED_ALLOC(alignment, size) std::aligned_alloc(alignment, size)
#define ALIGNED_FREE(ptr) std::free(ptr)
#endif

namespace mgfx {

namespace {
constexpr size_t CACHE_LINE_SIZE = 64;  // Typical cache line size for alignment
}

struct AudioDataBridge::Impl {
    AudioBridgeConfig config;

    // Double buffers (cache-line aligned for performance)
    void* buffers[2] = {nullptr, nullptr};
    size_t bufferSize = 0;

    // Atomic index: 0 or 1, indicates which buffer JS should read
    std::atomic<int> readIndex{0};

    // Frame counter for change detection
    std::atomic<uint32_t> frameCounter{0};

    // JS binding state
    JsContext* boundContext = nullptr;
    std::string boundName;

    Impl(const AudioBridgeConfig& cfg)
        : config(cfg)
    {
        // Calculate buffer layout
        // [Header][FFT data][Waveform data][Custom data]
        size_t headerSize = sizeof(AudioDataHeader);
        size_t fftDataSize = config.fftSize * config.numChannels * sizeof(float);
        size_t waveformDataSize = config.waveformSize * config.numChannels * sizeof(float);
        size_t customDataSize = config.customDataSize * sizeof(float);

        // Round up to cache line alignment
        bufferSize = headerSize + fftDataSize + waveformDataSize + customDataSize;
        bufferSize = (bufferSize + CACHE_LINE_SIZE - 1) & ~(CACHE_LINE_SIZE - 1);

        // Allocate double buffers
        buffers[0] = ALIGNED_ALLOC(CACHE_LINE_SIZE, bufferSize);
        buffers[1] = ALIGNED_ALLOC(CACHE_LINE_SIZE, bufferSize);

        // Zero initialize both buffers
        std::memset(buffers[0], 0, bufferSize);
        std::memset(buffers[1], 0, bufferSize);

        // Initialize headers in both buffers
        initHeader(static_cast<AudioDataHeader*>(buffers[0]));
        initHeader(static_cast<AudioDataHeader*>(buffers[1]));
    }

    ~Impl()
    {
        if (buffers[0]) ALIGNED_FREE(buffers[0]);
        if (buffers[1]) ALIGNED_FREE(buffers[1]);
    }

    void initHeader(AudioDataHeader* header)
    {
        header->fftSize = static_cast<uint32_t>(config.fftSize);
        header->waveformSize = static_cast<uint32_t>(config.waveformSize);
        header->numChannels = static_cast<uint32_t>(config.numChannels);
        header->frameCounter = 0;
        header->customDataSize = static_cast<uint32_t>(config.customDataSize);

        // Calculate offsets
        header->fftOffset = sizeof(AudioDataHeader);
        header->waveformOffset = header->fftOffset +
            static_cast<uint32_t>(config.fftSize * config.numChannels * sizeof(float));
        header->customOffset = header->waveformOffset +
            static_cast<uint32_t>(config.waveformSize * config.numChannels * sizeof(float));
    }

    void* getWriteBuffer()
    {
        // Write to the buffer that JS is NOT reading
        return buffers[1 - readIndex.load(std::memory_order_acquire)];
    }

    const void* getReadBuffer() const
    {
        return buffers[readIndex.load(std::memory_order_acquire)];
    }

    float* getFFTPtr(void* buffer, size_t channel)
    {
        auto* header = static_cast<AudioDataHeader*>(buffer);
        auto* base = static_cast<uint8_t*>(buffer);
        return reinterpret_cast<float*>(base + header->fftOffset) +
               (channel * config.fftSize);
    }

    float* getWaveformPtr(void* buffer, size_t channel)
    {
        auto* header = static_cast<AudioDataHeader*>(buffer);
        auto* base = static_cast<uint8_t*>(buffer);
        return reinterpret_cast<float*>(base + header->waveformOffset) +
               (channel * config.waveformSize);
    }

    float* getCustomPtr(void* buffer)
    {
        auto* header = static_cast<AudioDataHeader*>(buffer);
        auto* base = static_cast<uint8_t*>(buffer);
        return reinterpret_cast<float*>(base + header->customOffset);
    }
};

// ─────────────────────────────────────────────────────────────────────────────
// AudioDataBridge implementation
// ─────────────────────────────────────────────────────────────────────────────

AudioDataBridge::AudioDataBridge(const AudioBridgeConfig& config)
    : impl_(std::make_unique<Impl>(config))
{
}

AudioDataBridge::~AudioDataBridge()
{
    unbindFromJS();
}

AudioDataBridge::AudioDataBridge(AudioDataBridge&&) noexcept = default;
AudioDataBridge& AudioDataBridge::operator=(AudioDataBridge&&) noexcept = default;

void AudioDataBridge::writeFFT(const float* magnitudes, size_t count, size_t channel)
{
    if (!magnitudes || channel >= impl_->config.numChannels)
        return;

    count = std::min(count, impl_->config.fftSize);
    float* dst = impl_->getFFTPtr(impl_->getWriteBuffer(), channel);
    std::memcpy(dst, magnitudes, count * sizeof(float));
}

void AudioDataBridge::writeWaveform(const float* samples, size_t count, size_t channel)
{
    if (!samples || channel >= impl_->config.numChannels)
        return;

    count = std::min(count, impl_->config.waveformSize);
    float* dst = impl_->getWaveformPtr(impl_->getWriteBuffer(), channel);
    std::memcpy(dst, samples, count * sizeof(float));
}

void AudioDataBridge::writeCustom(const float* data, size_t count, size_t offset)
{
    if (!data || impl_->config.customDataSize == 0)
        return;

    if (offset >= impl_->config.customDataSize)
        return;

    count = std::min(count, impl_->config.customDataSize - offset);
    float* dst = impl_->getCustomPtr(impl_->getWriteBuffer()) + offset;
    std::memcpy(dst, data, count * sizeof(float));
}

void AudioDataBridge::swapBuffers()
{
    // Update frame counter in the write buffer
    auto* writeBuffer = impl_->getWriteBuffer();
    auto* header = static_cast<AudioDataHeader*>(writeBuffer);
    uint32_t newCounter = impl_->frameCounter.fetch_add(1, std::memory_order_relaxed) + 1;
    header->frameCounter = newCounter;

    // Memory fence to ensure all writes are visible
    std::atomic_thread_fence(std::memory_order_release);

    // Swap: make the write buffer the new read buffer
    int oldReadIndex = impl_->readIndex.load(std::memory_order_relaxed);
    impl_->readIndex.store(1 - oldReadIndex, std::memory_order_release);
}

size_t AudioDataBridge::fftSize() const { return impl_->config.fftSize; }
size_t AudioDataBridge::waveformSize() const { return impl_->config.waveformSize; }
size_t AudioDataBridge::numChannels() const { return impl_->config.numChannels; }
size_t AudioDataBridge::customDataSize() const { return impl_->config.customDataSize; }

uint32_t AudioDataBridge::frameCounter() const
{
    return impl_->frameCounter.load(std::memory_order_acquire);
}

const void* AudioDataBridge::readBuffer() const
{
    return impl_->getReadBuffer();
}

void* AudioDataBridge::writeBuffer()
{
    return impl_->getWriteBuffer();
}

size_t AudioDataBridge::bufferSize() const
{
    return impl_->bufferSize;
}

bool AudioDataBridge::isBound() const
{
    return impl_->boundContext != nullptr;
}

void AudioDataBridge::unbindFromJS()
{
    impl_->boundContext = nullptr;
    impl_->boundName.clear();
}

// Note: bindToJS implementation requires access to JsContext internals,
// so it's implemented in mgfx_js.cpp via a friend function pattern
// or we need to add it here with forward declarations.

// For now, we'll implement a minimal version that works with the
// existing CHOC API without needing SharedArrayBuffer extensions.
// The JS side will poll the data via registered functions.

// Forward declaration for the JS binding function (defined in mgfx_js.cpp)
void registerAudioBridgeBindings(JsContext& js, AudioDataBridge& bridge, const char* name);

void AudioDataBridge::bindToJS(JsContext& js, const char* name)
{
    impl_->boundContext = &js;
    impl_->boundName = name;

    // The actual binding is done through registerAudioBridge in mgfx_js.cpp
    registerAudioBridgeBindings(js, *this, name);
}

} // namespace mgfx

#endif // MGFX_HAS_JS
