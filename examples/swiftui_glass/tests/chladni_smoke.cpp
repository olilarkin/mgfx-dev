#include "chladni_demo.h"
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>

void require(bool ok, const char* message) {
    if (!ok) { std::fprintf(stderr, "FAIL: %s\n", message); std::exit(1); }
}
uint64_t snapshot(mgfx::Context& context, mgfx::Window* window, bool expectPhonePlate = false) {
    uint64_t hash = 1469598103934665603ULL;
    unsigned bright = 0;
    bool captured = false;
    mgfx::FrameCapture capture(context, window);
    capture.capture([&](const mgfx::FrameData& frame, bool success) {
        require(success && frame.pixels, "GPU readback");
        int widestPlateRow = 0;
        for (int y = 0; y < frame.height; ++y) {
            int platePixels = 0;
            for (int x = 0; x < frame.width; ++x) {
                const auto* p = frame.pixels + y * frame.bytesPerRow + x * 4;
                for (int c = 0; c < 3; ++c) { hash ^= p[c]; hash *= 1099511628211ULL; }
                if (p[0] > 45 || p[1] > 45 || p[2] > 45) ++bright;
                if (p[0] > 18 || p[1] > 18 || p[2] > 18) ++platePixels;
            }
            if (y > frame.height / 4 && y < frame.height * 7 / 10)
                widestPlateRow = std::max(widestPlateRow, platePixels);
        }
        if (expectPhonePlate)
            require(widestPlateRow > frame.width * 8 / 10, "phone plate uses the available width without a desktop sidebar");
        captured = true;
    });
    context.invalidateAll(); context.runFrame();
    require(captured && bright > 1000, "visible plate, sand and spectrum");
    return hash;
}
int main() {
    mgfx::Config config;
    config.width = 1000; config.height = 700; config.hidden = true;
    auto context = mgfx::Context::Create(config);
    require(context && !context->windows().empty(), "GPU context and window");
    auto* window = context->windows()[0];
    // Verify the settings shared with Swift match all five original presets.
    for (int cycle = 0; cycle < 2; ++cycle) {
        mgfx::ChladniDemo scene(*context, window);
        require(scene.isValid(), "modal synthesis and sand pipelines");
        scene.setNativeHost(true);
        window->setSkiaRenderCallback([&](SkCanvas* canvas) {
            scene.renderSkia(canvas, window->pixelWidth(), window->pixelHeight());
        });
        window->setRenderCallback([&](WGPURenderPassEncoder pass) { scene.renderGpu(pass); });
        for (int preset = 0; preset < 5; ++preset) {
            auto settings = MGFXChladniPresetSettings(preset);
            settings.volume = 0;
            scene.selectPreset(preset);
            require(std::abs(scene.driveFrequency() - settings.frequency) < .01f, "native preset matches original");
            scene.applySettings(settings);
            scene.nativeAction(0);
            for (int frame = 0; frame < 5; ++frame) { scene.update(1.f / 60); snapshot(*context, window); }
            scene.nativeAction(4);
            require(scene.driveFrequency() > settings.frequency, "next resonance tunes driver");
        }
        scene.setTour(true);
        scene.update(1.f / 60);
        require(scene.tourEnabled() && scene.driveEnabled(), "tour starts driver");
        scene.setSuspended(true);
        auto held = snapshot(*context, window);
        scene.update(1);
        require(snapshot(*context, window) == held, "pause freezes plate, scope and sand");
        scene.setSuspended(false);
        scene.setTour(false);
        window->setSizePixels(1000, 700, 2000, 1400);
        snapshot(*context, window);
        mgfx::Event pointer{};
        pointer.type = mgfx::Event::Type::MouseButtonDown;
        pointer.button.button = 1;
        pointer.button.x = 226.7f; pointer.button.y = 590;
        scene.onEvent(pointer);
        require(std::abs(scene.driveFrequency() - std::sqrt(20.f * 20000.f)) < 2.f,
                "Retina spectrum hit testing uses native coordinates");
        pointer.type = mgfx::Event::Type::MouseButtonUp;
        scene.onEvent(pointer);
        // Portrait phone at 3x scale: a visible floating pane must not shrink
        // the plate to the 24 points left by a desktop sidebar reservation.
        window->setSizePixels(402, 740, 1206, 2220);
        snapshot(*context, window, true);
        pointer.type = mgfx::Event::Type::MouseButtonDown;
        pointer.button.x = 138.5f; pointer.button.y = 650.f;
        scene.onEvent(pointer);
        require(std::abs(scene.driveFrequency() - std::sqrt(20.f * 20000.f)) < 2.f,
                "portrait phone spectrum hit testing uses the expanded layout");
        pointer.type = mgfx::Event::Type::MouseButtonUp;
        scene.onEvent(pointer);
        window->setSizePixels(1000, 700, 2000, 1400);
        scene.setSuspended(true);
        const auto withPanel = snapshot(*context, window);
        scene.setControlPanelVisible(false);
        require(snapshot(*context, window) != withPanel, "hiding native controls reclaims the sidebar on a wide canvas");
        scene.setSuspended(false);
        scene.nativeAction(1); scene.nativeAction(2);
        scene.update(1.f / 60); snapshot(*context, window);
        window->setSkiaRenderCallback({}); window->setRenderCallback({});
        window->setSizePixels(1000, 700, 1000, 700);
    }
    // Read actual synthesized samples independently of audio-device pacing.
    mgfx::ModalPlate plate(*context);
    plate.setDriveEnabled(true); plate.setDriveFrequency(360);
    plate.strike(.37f, .29f, .8f);
    float peak = 0;
    for (int block = 0; block < 4; ++block) {
        const float* samples = plate.synthesize();
        require(samples != nullptr, "audio GPU readback");
        for (int i = 0; i < mgfx::ModalPlate::kBufferSize * 2; ++i) {
            require(std::isfinite(samples[i]), "finite audio");
            peak = std::max(peak, std::abs(samples[i]));
        }
    }
    require(peak > .0001f, "GPU synthesis produces sound");
    std::puts("PASS: native presets, rendering, resonance, tour, pause, Retina input, phone layout/tuning, hidden controls, resize, audio synthesis, recreation");
}
