#include <mgfx/mgfx.h>
#include "oscilloscope.h"
#include <cstdio>
#include <cstdlib>
#include <string>

namespace {
void require(bool condition, const char* message) {
    if (!condition) {
        std::fprintf(stderr, "FAIL: %s\n", message);
        std::exit(1);
    }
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
}

int main(int argc, char** argv) {
    mgfx::Config config;
    config.title = "Oscilloscope native controls smoke test";
    config.width = 480;
    config.height = 320;
    config.hidden = true;
    auto context = mgfx::Context::Create(config);
    require(context != nullptr, "GPU context");
    wgpuDevicePushErrorScope(context->device(), WGPUErrorFilter_Validation);
    Oscilloscope scope(*context);
    auto* window = context->windows()[0];
    window->setRenderCallback([&](WGPURenderPassEncoder pass) { scope.onRender(pass); });
    finishValidation(*context, "initialization");

    auto settings = MGFXOscilloscopeDefaultSettings();
    settings.frequency = 10;
    settings.timePerDiv = 0.1f;
    int cases = 0;
    // Exercise every generator, display and renderer, both sample counts,
    // with and without the CRT pass. Each native control uses this same API.
    for (int samples : {1, 4}) {
        for (int render = 0; render < 2; ++render) {
            for (int mode = 0; mode < 3; ++mode) {
                for (int source = 0; source < 7; ++source) {
                    wgpuDevicePushErrorScope(context->device(), WGPUErrorFilter_Validation);
                    settings.sampleCount = samples;
                    settings.renderMode = render;
                    settings.displayMode = mode;
                    settings.signalSource = source;
                    settings.enableCRT = source % 2 == 0;
                    scope.applySettings(settings);
                    scope.onUpdate(1.f / 60.f);
                    context->runFrame();
                    scope.onUpdate(1.f / 60.f);
                    context->runFrame();
                    const std::string label = "samples=" + std::to_string(samples) +
                        " render=" + std::to_string(render) + " mode=" + std::to_string(mode) +
                        " source=" + std::to_string(source);
                    finishValidation(*context, label.c_str());
                    ++cases;
                }
            }
        }
    }
    // A held single-shot must still contain visible trace pixels in either
    // renderer, even with zero persistence and no measurement grid.
    for (int render = 0; render < 2; ++render) {
        wgpuDevicePushErrorScope(context->device(), WGPUErrorFilter_Validation);
        settings = MGFXOscilloscopeDefaultSettings();
        settings.renderMode = render;
        settings.triggerMode = 2;
        settings.frequency = 10;
        settings.timePerDiv = 0.1f;
        settings.showGrid = false;
        settings.enableCRT = false;
        scope.applySettings(settings);
        scope.armTrigger();
        scope.onUpdate(1.f / 60.f);
        require(!scope.armed() && scope.holdingTrace(), "single shot captures and disarms");
        context->runFrame();
        scope.onUpdate(1.f / 60.f);
        bool captured = false;
        mgfx::FrameCapture capture(*context, window);
        capture.capture([&](const mgfx::FrameData& frame, bool success) {
            require(success && frame.pixels, "read back held trace");
            size_t brightPixels = 0;
            for (int y = 0; y < frame.height; ++y) {
                const auto* row = frame.pixels + y * frame.bytesPerRow;
                for (int x = 0; x < frame.width; ++x) {
                    // The default trace is green at half intensity. Detect
                    // trace color above the dark background, not white pixels.
                    const auto* pixel = row + x * 4;
                    if (pixel[1] > 100 && pixel[1] > std::max(pixel[0], pixel[2]) + 20) {
                        ++brightPixels;
                    }
                }
            }
            std::printf("Held renderer %d: %zu trace pixels\n", render, brightPixels);
            require(brightPixels > 100, "held trace remains visible");
            captured = true;
        });
        context->runFrame();
        require(captured, "capture callback completes");
        settings.triggerEnabled = false;
        scope.applySettings(settings);
        scope.onUpdate(1.f / 60.f);
        require(!scope.holdingTrace(), "disabled trigger free-runs after single shot");
        finishValidation(*context, "single-shot hold");
    }
    wgpuDevicePushErrorScope(context->device(), WGPUErrorFilter_Validation);
    window->setSize(720, 480);
    scope.onUpdate(1.f / 60.f);
    context->runFrame();
    finishValidation(*context, "resize");

    settings.audioOutputEnabled = true;
    settings.audioOutputVolume = 0;
    scope.applySettings(settings);
    require(scope.audioOutputEnabled(), "embedded-compatible generator audio initialization");
    settings.audioOutputEnabled = false;
    scope.applySettings(settings);
    require(!scope.audioOutputEnabled(), "generator audio cleanup");

    if (argc > 1) {
        require(scope.loadAudioPath(argv[1]), "load audio fixture");
        auto* player = scope.audioPlayer();
        require(player && player->isLoaded() && player->isPlaying(), "file playback starts");
        player->setVolume(0);
        player->pause();
        require(!player->isPlaying(), "pause audio");
        player->seek(0.1f);
        require(player->position() >= 0.09f, "seek audio");
        player->play();
        require(player->isPlaying(), "resume audio");
        player->stop();
        require(!player->isPlaying() && player->position() == 0, "stop audio");
        require(!scope.loadAudioPath("/nonexistent/mgfx-test.wav"), "report invalid audio");
    }
    window->setRenderCallback({});
    std::printf("PASS: %d rendering combinations, single-shot trace readback, resize%s\n",
                cases, argc > 1 ? ", audio load/play/pause/seek/stop/errors" : "");
}
