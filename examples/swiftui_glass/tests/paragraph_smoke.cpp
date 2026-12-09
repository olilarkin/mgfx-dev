#include "ParagraphScene.h"
#include "include/core/SkTypeface.h"
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>

namespace {
void require(bool valid, const char* message) {
    if (!valid) { std::fprintf(stderr, "FAIL: %s\n", message); std::exit(1); }
}
struct Snapshot {
    uint64_t hash = 1469598103934665603ULL;
    unsigned bright = 0;
    int width = 0, height = 0;
    int left = 100000, top = 100000, right = 0, bottom = 0;
};
Snapshot snapshot(mgfx::Context& context, mgfx::Window* window) {
    Snapshot result;
    bool captured = false;
    mgfx::FrameCapture capture(context, window);
    capture.capture([&](const mgfx::FrameData& frame, bool success) {
        require(success && frame.pixels, "GPU readback");
        result.width = frame.width; result.height = frame.height;
        for (int y = 0; y < frame.height; ++y) {
            for (int x = 0; x < frame.width; ++x) {
                const auto* p = frame.pixels + y * frame.bytesPerRow + x * 4;
                for (int c = 0; c < 3; ++c) { result.hash ^= p[c]; result.hash *= 1099511628211ULL; }
                if (p[0] > 60 || p[1] > 60 || p[2] > 60) {
                    ++result.bright;
                    result.left = std::min(result.left, x); result.right = std::max(result.right, x);
                    result.top = std::min(result.top, y); result.bottom = std::max(result.bottom, y);
                }
            }
        }
        captured = true;
    });
    context.invalidateAll(); context.runFrame();
    require(captured && result.bright > 500, "visible paragraph text");
    return result;
}
}

int main(int argc, char** argv) {
    require(argc == 2, "pass the app's bundled ParagraphFonts directory");
    mgfx::ResourceManager fonts(argv[1]);
    for (const char* path : {"Roboto-Regular.ttf", "Roboto-Bold.ttf", "DroidSans.ttf",
                             "Akronim-Regular.ttf", "Inconsolata-Medium.ttf", "SourceCodePro-Regular.ttf"}) {
        require(fonts.loadTypeface(path) != nullptr, "bundled font decodes");
    }
    mgfx::Config config;
    config.width = 1000; config.height = 700; config.hidden = true;
    auto context = mgfx::Context::Create(config);
    require(context != nullptr, "GPU context");
    auto* window = context->windows()[0];
    for (int cycle = 0; cycle < 2; ++cycle) {
        ParagraphScene scene(*context, argv[1]);
        window->setSkiaRenderCallback([&](SkCanvas* canvas) { scene.render(canvas); });
        std::array<uint64_t, 6> hashes{};
        for (int page = 0; page < 6; ++page) {
            scene.settings(page, 0);
            const auto frame = snapshot(*context, window);
            hashes[page] = frame.hash;
            if (page == 0) {
                require(std::abs(frame.left + frame.right - frame.width) < 24, "short sample centered horizontally");
                require(std::abs(frame.top + frame.bottom - frame.height) < 32, "short sample centered vertically");
            }
            require(snapshot(*context, window).hash == hashes[page], "static pages remain stable");
            for (int previous = 0; previous < page; ++previous)
                require(hashes[page] != hashes[previous], "six distinct pages");
        }
        scene.settings(1, 0);
        const auto top = snapshot(*context, window);
        require(scene.scrollRange() > 0, "font families can scroll");
        scene.settings(1, 1);
        require(snapshot(*context, window).hash != top.hash, "bottom of long page is reachable");
        window->setSizePixels(500, 350, 1000, 700);
        scene.settings(2, 0);
        const auto retina = snapshot(*context, window);
        require(retina.width == 1000 && retina.height == 700, "explicit Retina backing size");
        window->setSizePixels(500, 350, 500, 350);
        const auto resized = snapshot(*context, window);
        require(resized.width == 500 && resized.height == 350, "logical resize");
        scene.settings(0, 0);
        snapshot(*context, window);
        window->setSkiaRenderCallback({});
        window->setSizePixels(1000, 700, 1000, 700);
    }
    std::puts("PASS: paragraph pages, bundled fonts, scrolling, Retina resize and recreation");
}
