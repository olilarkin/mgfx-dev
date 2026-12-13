#include "ParticleScene.h"
#include <mgfx/mgfx.h>
#include <cstdio>
#include <cstdlib>
#include <cstdint>

void require(bool ok, const char* message) {
    if (!ok) { std::fprintf(stderr, "FAIL: %s\n", message); std::exit(1); }
}
uint64_t snapshot(mgfx::Context& context, mgfx::Window* window) {
    uint64_t hash = 1469598103934665603ULL;
    bool captured = false;
    unsigned bright = 0;
    mgfx::FrameCapture capture(context, window);
    capture.capture([&](const mgfx::FrameData& frame, bool success) {
        require(success && frame.pixels, "GPU readback");
        for (int y = 0; y < frame.height; ++y) {
            for (int x = 0; x < frame.width; ++x) {
                const auto* p = frame.pixels + y * frame.bytesPerRow + x * 4;
                for (int c = 0; c < 3; ++c) { hash ^= p[c]; hash *= 1099511628211ULL; }
                if (p[0] > 30 || p[1] > 30 || p[2] > 30) ++bright;
            }
        }
        captured = true;
    });
    context.invalidateAll();
    context.runFrame();
    require(captured && bright > 100, "particles visible");
    return hash;
}
int main() {
    mgfx::Config config;
    config.width = 480; config.height = 320; config.hidden = true;
    auto context = mgfx::Context::Create(config);
    require(context != nullptr, "GPU context");
    auto* window = context->windows()[0];
    for (int cycle = 0; cycle < 2; ++cycle) {
        ParticleScene scene(*context);
        window->setRenderCallback([&](WGPURenderPassEncoder pass) { scene.render(pass); });
        uint64_t previous = 0;
        for (int shape = 0; shape < 4; ++shape) {
            scene.settings(shape, .1f, .012f, 2.f, .2f, 1.5f, 4, false);
            for (int i = 0; i < 80; ++i) scene.update(1.f / 60, false);
            auto current = snapshot(*context, window);
            require(current != previous, "shape morph changes image");
            previous = current;
        }
        scene.update(0, true);
        auto held = snapshot(*context, window);
        scene.update(0, true);
        require(snapshot(*context, window) == held, "pause holds particles");
        scene.look(80, 30); scene.zoom(2); scene.update(0, true);
        require(snapshot(*context, window) != held, "native camera moves");
        window->setSizePixels(640, 360, 640, 360);
        scene.update(0, true);
        snapshot(*context, window);
        require(scene.apply(0, "function shape(i,n) { let t=i/n*6.283; return {x:Math.cos(t),y:Math.sin(t),z:0,r:1,g:.2,b:.4,spinY:1,waveSpeed:2,vx:.1}; }").empty(), "custom JS shape");
        scene.update(1.f / 60, false);
        auto animated = snapshot(*context, window);
        for (int i = 0; i < 10; ++i) scene.update(0, true);
        require(snapshot(*context, window) == animated, "animated custom shape pauses exactly");
        scene.restoreShape(0);
        require(!scene.apply(0, "invalid (").empty(), "JS errors reported");
        require(scene.apply(1, "MGFX").empty(), "text outlines");
        require(scene.apply(2, "M 0 0 L 100 0 L 50 100 Z").empty(), "SVG shape");
        for (int i = 0; i < 80; ++i) scene.update(1.f / 60, false);
        snapshot(*context, window);
        window->setRenderCallback({});
    }
    std::puts("PASS: particles, morph, pause, camera, resize, JS/text/SVG, teardown/recreation");
}
