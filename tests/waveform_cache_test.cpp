#include "mgfx_waveform.h"
#include "mgfx_waveform_cache.h"
#include <chrono>
#include <filesystem>

namespace {
struct Signal final : mgfx::WaveformDecoder {
    uint32_t sampleRate() const override { return 48000; }
    uint32_t channelCount() const override { return 2; }
    uint64_t totalSamples() const override { return mgfx::WaveformConfig::CHUNK_SIZE + 17; }
    bool cacheRawSamples() const override { return raw; }
    uint64_t cacheRevision() const override { return 1; }
    bool hasColors() const override { return true; }
    void getColors(uint64_t, uint64_t n, mgfx::SampleColor* out, uint32_t ch) override {
        std::fill_n(out, n, static_cast<mgfx::SampleColor>(ch + 1));
    }
    uint64_t decode(uint64_t start, uint64_t n, float* out, uint32_t ch) override {
        for (uint64_t i = 0; i < n; ++i)
            out[i] = static_cast<float>((start + i) % 97 + ch) / 100;
        return n;
    }
    bool raw = false;
};
} // namespace

int main() {
    const auto path = "chunks-" + std::to_string(
        std::chrono::steady_clock::now().time_since_epoch().count()) + ".cache";
    Signal signal;
    mgfx::WaveformCache cache;
    mgfx::WaveformData data;
    mgfx::WaveformChunk actual, expected;
    if (!cache.buildFromDecoder(signal, path, data).success ||
        cache.loadChunk(path, 0, 0, actual).success) return 1;
    signal.raw = true;
    if (cache.isCacheValidFor(path, signal) ||
        !cache.buildFromDecoder(signal, path, data).success ||
        !cache.loadFromFile(path, data).success) return 2;
    for (uint32_t ch : {0u, 1u}) {
        for (uint64_t i : {0u, 1u}) {
            if (!cache.loadChunk(path, ch, i, actual).success ||
                !cache.loadChunkFromDecoder(signal, ch, i, expected).success ||
                actual.startSample != expected.startSample || actual.samples != expected.samples ||
                actual.colors != expected.colors) return 3;
        }
    }
    if (cache.loadChunk(path, 2, 0, actual).success ||
        cache.loadChunk(path, 0, UINT64_MAX, actual).success) return 4;
    std::filesystem::resize_file(path, std::filesystem::file_size(path) - 1);
    const bool truncated = !cache.loadChunk(path, 1, 1, actual).success;
    std::filesystem::remove(path);
    return truncated ? 0 : 5;
}
