// MGFX Audio Data Bridge Implementation
//
// Triple-buffered shared memory for lock-free audio data sharing.

#include "mgfx_audio.h"

#include <algorithm>
#include <atomic>
#include <cstdlib>
#include <cstring>

#ifdef MGFX_HAS_JS
#include "mgfx_js.h"
#endif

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

    // The producer and consumer each own a buffer. Only the middle buffer
    // changes hands. Its dirty bit and index must move in one atomic exchange.
    static constexpr int ready = 4;
    void* buffers[3]{};
    size_t bufferSize = 0;
    std::atomic<int> middle{1};

    int writer = 2;
    uint32_t sequence = 0;

    int reader = 0;
    uint32_t lastSeenFrame = 0;
    bool polling = false;

#ifdef MGFX_HAS_JS
    // JS binding state
    JsContext* boundContext = nullptr;
    std::string boundName;
#endif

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

        for (auto& buffer : buffers) {
            buffer = ALIGNED_ALLOC(CACHE_LINE_SIZE, bufferSize);
            if (!buffer) {
                for (auto* allocated : buffers) ALIGNED_FREE(allocated);
                throw std::bad_alloc();
            }
            std::memset(buffer, 0, bufferSize);
            initHeader(static_cast<AudioDataHeader*>(buffer));
        }
    }

    ~Impl()
    {
        for (auto* buffer : buffers) ALIGNED_FREE(buffer);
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
        return buffers[writer];
    }

    void acquireLatest()
    {
        // Only this consumer clears ready. A concurrent publish can only
        // replace the pending frame with a newer complete one.
        if (middle.load(std::memory_order_acquire) & ready) {
            reader = middle.exchange(reader, std::memory_order_acq_rel) & ~ready;
        }
    }

    const void* getReadBuffer()
    {
        // Direct readers take the latest frame on each call. Polling readers
        // keep all channels together until the next poll.
        if (!polling) acquireLatest();
        return buffers[reader];
    }

    float* getFFTPtr(void* buffer, size_t channel)
    {
        auto* base = static_cast<uint8_t*>(buffer);
        auto* header = static_cast<AudioDataHeader*>(buffer);
        return reinterpret_cast<float*>(base + header->fftOffset) +
               (channel * config.fftSize);
    }

    const float* getFFTPtrConst(const void* buffer, size_t channel) const
    {
        auto* base = static_cast<const uint8_t*>(buffer);
        auto* header = static_cast<const AudioDataHeader*>(buffer);
        return reinterpret_cast<const float*>(base + header->fftOffset) +
               (channel * config.fftSize);
    }

    float* getWaveformPtr(void* buffer, size_t channel)
    {
        auto* base = static_cast<uint8_t*>(buffer);
        auto* header = static_cast<AudioDataHeader*>(buffer);
        return reinterpret_cast<float*>(base + header->waveformOffset) +
               (channel * config.waveformSize);
    }

    const float* getWaveformPtrConst(const void* buffer, size_t channel) const
    {
        auto* base = static_cast<const uint8_t*>(buffer);
        auto* header = static_cast<const AudioDataHeader*>(buffer);
        return reinterpret_cast<const float*>(base + header->waveformOffset) +
               (channel * config.waveformSize);
    }

    float* getCustomPtr(void* buffer)
    {
        auto* base = static_cast<uint8_t*>(buffer);
        auto* header = static_cast<AudioDataHeader*>(buffer);
        return reinterpret_cast<float*>(base + header->customOffset);
    }

    const float* getCustomPtrConst(const void* buffer) const
    {
        auto* base = static_cast<const uint8_t*>(buffer);
        auto* header = static_cast<const AudioDataHeader*>(buffer);
        return reinterpret_cast<const float*>(base + header->customOffset);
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
#ifdef MGFX_HAS_JS
    unbindFromJS();
#endif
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
    auto* header = static_cast<AudioDataHeader*>(impl_->getWriteBuffer());
    header->frameCounter = ++impl_->sequence;
    const int published = impl_->writer | Impl::ready;
    impl_->writer = impl_->middle.exchange(published, std::memory_order_acq_rel) & ~Impl::ready;
}

// ─────────────────────────────────────────────────────────────────────────────
// C++ Read API
// ─────────────────────────────────────────────────────────────────────────────

bool AudioDataBridge::hasNewData()
{
    uint32_t current = frameCounter();
    if (current != impl_->lastSeenFrame) {
        impl_->lastSeenFrame = current;
        return true;
    }
    return false;
}

#if __cplusplus >= 202002L
std::span<const float> AudioDataBridge::readFFT(size_t channel) const
{
    if (channel >= impl_->config.numChannels)
        return {};
    return {impl_->getFFTPtrConst(impl_->getReadBuffer(), channel),
            impl_->config.fftSize};
}

std::span<const float> AudioDataBridge::readWaveform(size_t channel) const
{
    if (channel >= impl_->config.numChannels)
        return {};
    return {impl_->getWaveformPtrConst(impl_->getReadBuffer(), channel),
            impl_->config.waveformSize};
}

std::span<const float> AudioDataBridge::readCustom() const
{
    if (impl_->config.customDataSize == 0)
        return {};
    return {impl_->getCustomPtrConst(impl_->getReadBuffer()),
            impl_->config.customDataSize};
}
#endif

const float* AudioDataBridge::readFFTPtr(size_t channel, size_t& outSize) const
{
    if (channel >= impl_->config.numChannels) {
        outSize = 0;
        return nullptr;
    }
    outSize = impl_->config.fftSize;
    return impl_->getFFTPtrConst(impl_->getReadBuffer(), channel);
}

const float* AudioDataBridge::readWaveformPtr(size_t channel, size_t& outSize) const
{
    if (channel >= impl_->config.numChannels) {
        outSize = 0;
        return nullptr;
    }
    outSize = impl_->config.waveformSize;
    return impl_->getWaveformPtrConst(impl_->getReadBuffer(), channel);
}

const float* AudioDataBridge::readCustomPtr(size_t& outSize) const
{
    if (impl_->config.customDataSize == 0) {
        outSize = 0;
        return nullptr;
    }
    outSize = impl_->config.customDataSize;
    return impl_->getCustomPtrConst(impl_->getReadBuffer());
}

// ─────────────────────────────────────────────────────────────────────────────
// Configuration Queries
// ─────────────────────────────────────────────────────────────────────────────

size_t AudioDataBridge::fftSize() const { return impl_->config.fftSize; }
size_t AudioDataBridge::waveformSize() const { return impl_->config.waveformSize; }
size_t AudioDataBridge::numChannels() const { return impl_->config.numChannels; }
size_t AudioDataBridge::customDataSize() const { return impl_->config.customDataSize; }

uint32_t AudioDataBridge::frameCounter() const
{
    impl_->polling = true;
    impl_->acquireLatest();
    return static_cast<const AudioDataHeader*>(impl_->getReadBuffer())->frameCounter;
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

// ─────────────────────────────────────────────────────────────────────────────
// JavaScript Integration (conditional)
// ─────────────────────────────────────────────────────────────────────────────

#ifdef MGFX_HAS_JS

bool AudioDataBridge::isBound() const
{
    return impl_->boundContext != nullptr;
}

void AudioDataBridge::unbindFromJS()
{
    impl_->boundContext = nullptr;
    impl_->boundName.clear();
}

// Forward declaration - implemented in js/mgfx_js_audio.cpp
void registerAudioBridgeBindings(JsContext& js, AudioDataBridge& bridge, const char* name);

void AudioDataBridge::bindToJS(JsContext& js, const char* name)
{
    impl_->boundContext = &js;
    impl_->boundName = name;

    registerAudioBridgeBindings(js, *this, name);
}

#endif // MGFX_HAS_JS

} // namespace mgfx
