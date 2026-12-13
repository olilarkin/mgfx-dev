#include "JavaScriptScene.h"
#include <mgfx/mgfx.h>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>

namespace {
void require(bool valid, const char* message) {
    if (!valid) { std::fprintf(stderr, "FAIL: %s\n", message); std::exit(1); }
}
struct Snapshot {
    uint64_t hash = 1469598103934665603ULL;
    int width = 0, height = 0;
    unsigned red = 0, green = 0, blue = 0;
};
Snapshot snapshot(mgfx::Context& context, mgfx::Window* window, bool hostFrame = false) {
    Snapshot result;
    bool captured = false;
    mgfx::FrameCapture capture(context, window);
    capture.capture([&](const mgfx::FrameData& frame, bool success) {
        require(success && frame.pixels, "GPU readback");
        result.width = frame.width;
        result.height = frame.height;
        for (int y = 0; y < frame.height; ++y) {
            for (int x = 0; x < frame.width * 4; ++x) {
                result.hash ^= frame.pixels[y * frame.bytesPerRow + x];
                result.hash *= 1099511628211ULL;
            }
        }
        // Bottom-right content must follow resize, not retain the old cull rect.
        const auto* pixel = frame.pixels + (frame.height - 2) * frame.bytesPerRow + (frame.width - 2) * 4;
        const bool bgra = frame.format == WGPUTextureFormat_BGRA8Unorm || frame.format == WGPUTextureFormat_BGRA8UnormSrgb;
        result.red = pixel[bgra ? 2 : 0];
        result.green = pixel[1];
        result.blue = pixel[bgra ? 0 : 2];
        captured = true;
    });
    context.invalidateAll();
    if (hostFrame) window->renderFrame();
    else context.runFrame();
    require(captured, "capture completes");
    return result;
}
}

int main(int argc, char** argv) {
    require(argc == 2, "pass the bundled bouncing_square.js path");
    std::ifstream file(argv[1]);
    const std::string source((std::istreambuf_iterator<char>(file)), {});
    require(!source.empty(), "example script exists");
    mgfx::Config config;
    config.width = 480;
    config.height = 320;
    config.hidden = true;
    auto context = mgfx::Context::Create(config);
    require(context != nullptr, "GPU context");
    auto* window = context->windows()[0];
    JavaScriptScene scene(window);
    double milliseconds = 0;
    bool paused = false;
    window->setSkiaRenderCallback([&](SkCanvas* canvas) { scene.render(canvas, milliseconds, paused); });
    require(scene.load(source), "MGFX JavaScript loads");
    const auto first = snapshot(*context, window);
    require(scene.error().empty(), "example renders without runtime errors");
    milliseconds = 1000;
    const auto animated = snapshot(*context, window);
    require(first.hash != animated.hash, "requestAnimationFrame animates the GPU canvas");
    paused = true;
    milliseconds = 2000;
    const auto held = snapshot(*context, window);
    require(held.hash == animated.hash, "pause preserves the last frame");
    require(!scene.load("const broken = ;"), "syntax errors are reported");
    require(!scene.error().empty(), "syntax diagnostic is available");
    require(snapshot(*context, window).hash == held.hash, "syntax error preserves the last good frame");
    const std::string replacement = R"(
        function draw() {
            ctx.fillStyle = '#ff00ff';
            ctx.fillRect(0, 0, canvas.width, canvas.height);
            requestAnimationFrame(draw);
        }
        requestAnimationFrame(draw);
    )";
    require(scene.load(replacement), "reload after syntax error");
    paused = false;
    const auto changed = snapshot(*context, window);
    require(scene.error().empty() && changed.hash != held.hash, "reloaded code changes output");
    require(changed.red > 245 && changed.blue > 245 && changed.green < 10, "script covers the canvas");
    require(scene.load("requestAnimationFrame(() => { throw new Error('runtime-check'); });"), "runtime error script parses");
    require(snapshot(*context, window).hash == changed.hash, "runtime error preserves the last good frame");
    require(scene.error().find("runtime-check") != std::string::npos, "runtime diagnostic is available");
    require(scene.load(replacement), "recover after runtime error");
    require(scene.load(R"(
        let receivedResize = false;
        window.addEventListener('resize', event => {
            if (event.width !== canvas.width || event.height !== canvas.height) {
                throw new Error('resize dimensions do not match canvas');
            }
            receivedResize = true;
        });
        function draw() {
            ctx.fillStyle = receivedResize ? '#ff00ff' : '#ff0000';
            ctx.fillRect(0, 0, canvas.width, canvas.height);
            requestAnimationFrame(draw);
        }
        requestAnimationFrame(draw);
    )"), "resize listener script loads");
    paused = true;
    window->setSize(720, 480);
    scene.resize();
    const auto resized = snapshot(*context, window);
    require(resized.width > changed.width && resized.height > changed.height, "drawable grows");
    require(resized.red > 245 && resized.blue > 245 && resized.green < 10, "new bounds are fully covered");
    require(scene.error().empty(), "resize event matches canvas dimensions while paused");
    window->setSizePixels(320, 240, 960, 720);
    scene.resize();
    const auto hostSized = snapshot(*context, window, true);
    require(hostSized.width == 960 && hostSized.height == 720, "host-provided drawable size");
    require(hostSized.red > 245 && hostSized.blue > 245 && hostSized.green < 10,
            "host scaling is independent of cached SDL display scale");
    paused = false;
    // New contexts must not retain old top-level const declarations or RAFs.
    for (int i = 0; i < 5; ++i) {
        require(scene.load(source), "repeat reload with top-level constants");
        snapshot(*context, window);
        require(scene.error().empty(), "repeat reload renders cleanly");
    }
    window->setSkiaRenderCallback({});
    std::puts("PASS: JavaScript animation, pause, edit/reload, syntax/runtime errors, recovery, resize, repeat reload");
}
