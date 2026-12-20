#include <mgfx/mgfx_audio.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <thread>

int main() {
    constexpr size_t size = 64;
    constexpr unsigned frames = 50000;
    mgfx::AudioDataBridge bridge({size, size, 1, size});
    if (bridge.hasNewData()) return 1;
    auto publish = [&](unsigned id) {
        std::array<float, size> samples;
        samples.fill(static_cast<float>(id));
        bridge.writeFFT(samples.data(), size);
        bridge.writeWaveform(samples.data(), size);
        bridge.writeCustom(samples.data(), size);
        bridge.swapBuffers();
    };
    publish(1);
    if (!bridge.hasNewData() || bridge.hasNewData()) return 2;
    auto fft = bridge.readFFT();
    auto* header = static_cast<const mgfx::AudioDataHeader*>(bridge.readBuffer());
    std::atomic<unsigned> progress{1};
    std::thread producer([&] {
        for (unsigned i = 2; i <= frames; ++i) {
            publish(i);
            progress.store(i);
        }
    });
    // Force several swaps with the original span and header still in use.
    while (progress.load() < 100) std::this_thread::yield();
    bool valid = header->frameCounter == 1 && fft[0] == 1 && bridge.readWaveform()[0] == 1;
    unsigned id;
    do {
        id = bridge.frameCounter();
        auto samples = bridge.readFFT();
        std::this_thread::yield();
        size_t count = 0;
        auto* wave = bridge.readWaveformPtr(0, count);
        auto matches = [id](float x) { return x == static_cast<float>(id); };
        auto custom = bridge.readCustom();
        valid &= count == size && samples.size() == size && custom.size() == size &&
                 std::all_of(samples.begin(), samples.end(), matches) &&
                 std::all_of(wave, wave + count, matches) &&
                 std::all_of(custom.begin(), custom.end(), matches) &&
                 static_cast<const mgfx::AudioDataHeader*>(bridge.readBuffer())->frameCounter == id;
    } while (id != frames);
    producer.join();
    return valid && bridge.hasNewData() && !bridge.hasNewData() ? 0 : 3;
}
