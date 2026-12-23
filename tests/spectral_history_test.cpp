#include <mgfx/mgfx_spectral_history.h>
#include <thread>

int main() {
    constexpr size_t bins = 32, depth = 5, total = 50000;
    mgfx::SpectralHistory<bins, depth> history;
    std::array<float, bins> input{};
    std::array<float, bins * depth> output{};
    auto push = [&](size_t i) {
        input.fill(static_cast<float>(i));
        history.pushFrame(input.data(), bins);
    };
    auto contiguous = [&](bool reversed) {
        const float newest = output[reversed ? 0 : (depth - 1) * bins];
        for (size_t i = 0; i < depth; ++i) {
            const auto offset = reversed ? i : depth - 1 - i;
            const auto expected = std::max(0.0f, newest - static_cast<float>(offset));
            for (size_t j = 0; j < bins; ++j) {
                if (output[i * bins + j] != expected) return false;
            }
        }
        return true;
    };
    push(1);
    const auto* held = history.getFrame();
    std::thread producer([&] {
        for (size_t i = 2; i <= total; ++i) push(i);
    });
    while (history.frameCount() < 100) std::this_thread::yield();
    bool valid = std::all_of(held, held + bins, [](float x) { return x == 1; });
    do {
        history.copyToBuffer(output.data());
        valid &= contiguous(false);
        history.copyToBufferReversed(output.data());
        valid &= contiguous(true);
        const auto* frame = history.getFrame(2);
        const float first = frame[0];
        std::this_thread::yield();
        valid &= std::all_of(frame, frame + bins, [first](float x) { return x == first; });
    } while (history.frameCount() < total);
    producer.join();
    if (!valid || history.currentIndex() != total % depth) return 1;
    if (history.getMagnitude(0, depth + 1) != total - 1) return 2;

    history.clear();
    history.pushFrame(input.data(), 1);
    history.copyToBuffer(output.data());
    if (output[(depth - 1) * bins] != total || output.back() != 0 || output.front() != 0) return 3;
    mgfx::SpectralHistory<1, 1> single;
    single.pushFrame(input.data(), bins);
    return single.getMagnitude(0) == total ? 0 : 4;
}
