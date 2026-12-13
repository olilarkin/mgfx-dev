#include "SponzaScene.h"
#include <mgfx/mgfx.h>
#include <cstdio>
#include <cstdlib>
#include <cstdint>
#include <cmath>
#include <set>
#include <algorithm>

namespace {
void require(bool valid, const char* message) {
    if (!valid) { std::fprintf(stderr, "FAIL: %s\n", message); std::exit(1); }
}
void finishValidation(mgfx::Context& context, const char* label) {
    struct Result { bool complete = false; bool valid = false; } result;
    WGPUPopErrorScopeCallbackInfo info = {};
    info.mode = WGPUCallbackMode_WaitAnyOnly;
    info.userdata1 = &result;
    info.callback = [](WGPUPopErrorScopeStatus status, WGPUErrorType type,
                       WGPUStringView message, void* data, void*) {
        auto& r = *static_cast<Result*>(data);
        r.complete = true;
        r.valid = status == WGPUPopErrorScopeStatus_Success && type == WGPUErrorType_NoError;
        if (!r.valid && message.data) {
            std::fprintf(stderr, "GPU: %.*s\n", static_cast<int>(message.length), message.data);
        }
    };
    WGPUFutureWaitInfo wait = {};
    wait.future = wgpuDevicePopErrorScope(context.device(), info);
    const auto status = wgpuInstanceWaitAny(context.instance(), 1, &wait, 5000000000ULL);
    if (status != WGPUWaitStatus_Success || !wait.completed || !result.complete || !result.valid) {
        std::fprintf(stderr, "Validation failed: %s\n", label);
        std::exit(1);
    }
}
struct Snapshot { uint64_t hash = 1469598103934665603ULL; int width = 0, height = 0; unsigned range = 0; };
Snapshot snapshot(mgfx::Context& context, mgfx::Window* window) {
    Snapshot result;
    bool captured = false;
    mgfx::FrameCapture capture(context, window);
    capture.capture([&](const mgfx::FrameData& frame, bool success) {
        require(success && frame.pixels, "GPU readback");
        result.width = frame.width;
        result.height = frame.height;
        unsigned low = 255, high = 0;
        for (int y = 0; y < frame.height; ++y) {
            for (int x = 0; x < frame.width * 4; ++x) {
                const unsigned value = frame.pixels[y * frame.bytesPerRow + x];
                result.hash = (result.hash ^ value) * 1099511628211ULL;
                if (x % 4 != 3) { low = std::min(low, value); high = std::max(high, value); }
            }
        }
        result.range = high - low;
        captured = true;
    });
    context.invalidateAll();
    // Like the SwiftUI host, supply sizes and dispatch native events externally.
    window->renderFrame();
    require(captured, "capture completes");
    return result;
}
}

int main(int argc, char** argv) {
    require(argc >= 2, "pass the bundled Sponza.gltf path");
    mgfx::Config config;
    config.width = 480;
    config.height = 320;
    config.hidden = true;
    auto context = mgfx::Context::Create(config);
    require(context != nullptr && !context->windows().empty(), "GPU context and window");
    auto* window = context->windows()[0];
    wgpuDevicePushErrorScope(context->device(), WGPUErrorFilter_Validation);
    for (int iteration = 0; iteration < 2; ++iteration) {
        SponzaScene scene(*context, argv[1]);
        require(scene.loaded(), "bundled Sponza loads");
        auto settings = MGFXDeferredDefaultSettings();
        settings.cycleSpeed = 0;
        settings.taa = false; // Deterministic images for the pause assertions.
        scene.applySettings(settings, true);
        scene.update(0.f);
        window->setRenderCallback([&](WGPURenderPassEncoder pass) { scene.render(pass); });
        const auto day = snapshot(*context, window);
        require(day.range > 80, "textured scene has nonblank output");
        require(snapshot(*context, window).hash == day.hash, "paused scene is stable");
        scene.look(120.f, 0.f);
        const auto looked = snapshot(*context, window);
        require(looked.hash != day.hash, "native camera drag changes the view");
        scene.move(0, true);
        scene.update(.1f);
        const auto moved = snapshot(*context, window);
        require(moved.hash != looked.hash, "walk input moves the camera without an ImGui context");
        scene.clearInput();
        scene.update(.1f);
        require(snapshot(*context, window).hash == moved.hash, "focus loss clears held movement");
        scene.applySettings(settings, true);
        scene.update(0.f);
        require(snapshot(*context, window).hash == day.hash, "camera reset restores the view");
        settings.timeOfDay = 22;
        scene.applySettings(settings, false);
        const auto night = snapshot(*context, window);
        require(night.hash != day.hash, "time slider changes lighting");
        settings.cycleSpeed = 2;
        scene.applySettings(settings, false);
        scene.update(1.f);
        require(std::abs(scene.timeOfDay() - 22.2f) < .001f, "day/night cycle advances");
        scene.update(0.f);
        require(std::abs(scene.timeOfDay() - 22.2f) < .001f, "pause holds the time of day");
        settings.timeOfDay = 12;
        settings.cycleSpeed = 0;
        std::set<uint64_t> views;
        for (int view = 0; view < 8; ++view) {
            settings.visualization = view;
            scene.applySettings(settings, false);
            scene.update(0.f);
            views.insert(snapshot(*context, window).hash);
        }
        require(views.size() == 8, "all eight visualization modes produce distinct images");
        settings.visualization = 0;
        settings.firstPerson = false;
        scene.applySettings(settings, true);
        const auto orbit = snapshot(*context, window);
        scene.zoom(2.f);
        require(snapshot(*context, window).hash != orbit.hash, "orbit zoom changes the view");
        settings.taa = true;
        settings.tiledLighting = true;
        settings.tiledLights = 256;
        scene.applySettings(settings, false);
        scene.update(.016f);
        snapshot(*context, window);
        settings.ssao = settings.ssr = settings.hiZ = settings.bloom = settings.shadows = settings.ibl = false;
        settings.taa = false;
        scene.applySettings(settings, false);
        scene.update(0.f);
        snapshot(*context, window);
        settings = MGFXDeferredDefaultSettings();
        scene.applySettings(settings, true);
        window->setSizePixels(360, 240, 720, 480);
        scene.update(0.f);
        const auto resized = snapshot(*context, window);
        require(resized.width == 720 && resized.height == 480, "resize respects host backing pixels");
        require(resized.range > 80, "resized renderer covers the drawable");
        if (argc > 2) {
            mgfx::FrameCapture capture(*context, window);
            capture.captureToFile(argv[2]);
            window->invalidate();
            window->renderFrame();
        }
        window->setRenderCallback({});
        window->setSizePixels(480, 320, 480, 320);
    }
    finishValidation(*context, "Sponza native renderer lifecycle");
    std::puts("PASS: bundled Sponza, controls, camera, pause, visualizations, effects, resize, scene re-entry, GPU validation");
}
