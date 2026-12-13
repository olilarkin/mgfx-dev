#include <mgfx/mgfx_context.h>
#include <mgfx/mgfx_waveform.h>
#include "include/core/SkBitmap.h"
#include "include/core/SkCanvas.h"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <numbers>
#include <thread>

namespace {

// 440 Hz at 44 kHz, ten periods with a peak of -6 dBFS.
struct Sine final : mgfx::WaveformDecoder {
    uint32_t sampleRate() const override { return 44000; }
    uint64_t totalSamples() const override { return 1000; }
    uint32_t channelCount() const override { return 1; }
    uint64_t decode(uint64_t start, uint64_t count, float* out, uint32_t) override {
        for (uint64_t i = 0; i < count; ++i) {
            out[i] = 0.501187f * std::sin(2 * std::numbers::pi_v<float> * ((start + i) % 100) / 100);
        }
        return count;
    }
};

} // namespace

int main() {
    mgfx::ContextOptions options;
    options.pluginMode = true;
    auto ctx = mgfx::Context::Create(options);
    if (!ctx) return 1;

    mgfx::WaveformEditor editor(*ctx);
    const auto path = "sine-" + std::to_string(
        std::chrono::steady_clock::now().time_since_epoch().count()) + ".cache";
    editor.load(std::make_unique<Sine>(), path);
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
    while (editor.isBuilding() && std::chrono::steady_clock::now() < deadline) {
        ctx->runFrame();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    if (!editor.isLoaded()) {
        editor.unload();
        std::filesystem::remove(path);
        std::fprintf(stderr, "Failed to load sine waveform\n");
        return 1;
    }
    std::filesystem::remove(path);

    mgfx::WaveformStyle style;
    style.showGrid = style.showTimeRuler = style.showDbScale = false;
    editor.setStyle(style);
    SkBitmap image;
    image.allocN32Pixels(800, 200);
    SkCanvas canvas(image);
    auto green = [&](int x, int y) { return SkColorGetG(image.getColor(x, y)) > 80; };

    // Every 256-sample bin spans both polarities, including the final partial bin.
    editor.render(&canvas, 0, 0, 800, 200);
    for (int x = 0; x < 800; ++x) {
        if (!green(x, 100) || green(x, 40)) {
            std::fprintf(stderr, "Gap or excessive gain in cached envelope at x=%d\n", x);
            return 1;
        }
    }

    editor.setSampleDecoder(std::make_unique<Sine>());
    editor.render(&canvas, 0, 0, 800, 200);
    // 80 pixels per cycle. Full scale is 95 pixels from the centre.
    for (int x = 1; x < 799; ++x) {
        const double expected = 100 - 95 * std::pow(10.0, -6.0 / 20) *
            std::sin(2 * std::numbers::pi * (x + 0.5) / 80);
        const int y = static_cast<int>(expected);
        if ((!green(x, y - 1) && !green(x, y) && !green(x, y + 1)) ||
            green(x, y - 8) || green(x, y + 8)) {
            std::fprintf(stderr, "Expected a narrow sine trace at (%d, %d)\n", x, y);
            return 1;
        }
    }
    return 0;
}
