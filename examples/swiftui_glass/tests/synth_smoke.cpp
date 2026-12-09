#include "wgpu_synth.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>

void require(bool ok, const char* message) {
    if (!ok) { std::fprintf(stderr, "FAIL: %s\n", message); std::exit(1); }
}

uint64_t snapshot(mgfx::Context& context, mgfx::Window* window) {
    uint64_t hash = 1469598103934665603ULL;
    unsigned bright = 0;
    bool captured = false;
    mgfx::FrameCapture capture(context, window);
    capture.capture([&](const mgfx::FrameData& frame, bool success) {
        require(success && frame.pixels, "GPU frame readback");
        for (int y = 0; y < frame.height; ++y) {
            for (int x = 0; x < frame.width; ++x) {
                const auto* p = frame.pixels + y * frame.bytesPerRow + x * 4;
                for (int c = 0; c < 3; ++c) { hash ^= p[c]; hash *= 1099511628211ULL; }
                if (p[0] > 100 || p[1] > 100 || p[2] > 100) ++bright;
            }
        }
        captured = true;
    });
    context.invalidateAll(); context.runFrame();
    require(captured && bright > 1000, "visible chord bars, strings and labels");
    return hash;
}

int main() {
    mgfx::Config config;
    config.width = 1000; config.height = 700; config.hidden = true;
    auto context = mgfx::Context::Create(config);
    require(context && !context->windows().empty(), "GPU context");
    auto* window = context->windows()[0];
    for (int cycle = 0; cycle < 2; ++cycle) {
        mgfx::GPUAudioSynthDemo scene(*context, window);
        require(scene.isValid(), "GPU string synth pipeline");
        bool controls = true;
        window->setSkiaRenderCallback([&](SkCanvas* canvas) {
            scene.renderNative(canvas, window->pixelWidth(), window->pixelHeight(), controls);
        });
        auto settings = MGFXSynthDefaultSettings();
        settings.volume = 0;
        uint64_t previous = 0;
        for (int scale = 0; scale < 6; ++scale) {
            settings.scale = scale;
            scene.applySettings(settings);
            require(scene.chords().size() == (scale == 0 ? 7 : 5), "scale-specific chord bars");
            require(scene.settings().scale == scale, "native scale setting");
            auto image = snapshot(*context, window);
            require(image != previous, "scale changes visible notes and chord labels");
            previous = image;
        }
        settings.scale = 0;
        settings.resonance = true;
        settings.resonanceAmount = .8f;
        settings.damping = 4;
        scene.applySettings(settings);
        require(scene.settings().resonance && scene.settings().damping == 4, "native timbre settings");
        snapshot(*context, window);
        // Desktop canvas reserves 378 logical points beside the controls.
        const float fit = 622.f / 760.f;
        scene.nativePointer(0, 210 * fit, 30 * fit);
        scene.nativePointer(2, 210 * fit, 30 * fit);
        require(scene.settings().chord == 1, "native chord hit testing");
        scene.nativePointer(0, 300 * fit, 65 * fit);
        scene.nativePointer(1, 300 * fit, 600 * fit);
        scene.nativePointer(2, 300 * fit, 600 * fit);
        require(scene.activeVoiceCount() > 0, "pointer strum triggers voices");
        scene.setSuspended(true);
        const auto held = snapshot(*context, window);
        scene.update(1);
        scene.strum();
        require(snapshot(*context, window) == held, "pause freezes animation and blocks strumming");
        settings.volume = .23f;
        scene.applySettings(settings);
        require(scene.suspended() && std::abs(scene.volume() - .23f) < .001f, "volume edits preserve suspension");
        window->setSizePixels(1000, 700, 2000, 1400);
        snapshot(*context, window);
        scene.setSuspended(false);
        scene.nativePointer(0, 210 * fit, 30 * fit);
        scene.nativePointer(2, 210 * fit, 30 * fit);
        require(scene.settings().chord == 1, "Retina chord coordinates remain logical");
        const auto withControls = snapshot(*context, window);
        controls = false;
        require(snapshot(*context, window) != withControls, "hidden controls expand canvas");
        window->setSizePixels(402, 740, 1206, 2220);
        controls = true;
        snapshot(*context, window);
        scene.nativePointer(0, 305 * 402.f / 760.f, 30 * 402.f / 760.f);
        scene.nativePointer(2, 305 * 402.f / 760.f, 30 * 402.f / 760.f);
        require(scene.settings().chord == 2, "phone layout uses full width and correct input");
        settings.arpeggiator = true;
        settings.volume = 0;
        for (int pattern = 0; pattern < 6; ++pattern) {
            mgfx::GPUAudioSynthDemo arpScene(*context, window);
            settings.pattern = pattern; settings.division = pattern;
            arpScene.applySettings(settings);
            require(arpScene.activeVoiceCount() == 0, "fresh arpeggiator starts silent");
            arpScene.update(.5f);
            require(arpScene.activeVoiceCount() > 0, "arpeggiator triggers notes");
        }
        scene.setSuspended(true);
        window->setSkiaRenderCallback({});
        window->setSizePixels(1000, 700, 1000, 700);
    }
    // Verify real GPU audio independently of device pacing or system volume.
    mgfx::GPUSynthesizer synth(*context);
    require(synth.isValid(), "audio synthesis pipeline");
    for (int scale = 0; scale < 6; ++scale) {
        synth.setScale(static_cast<mgfx::GPUSynthesizer::Scale>(scale));
        synth.pluck(4, .37f, .8f);
        float peak = 0;
        for (int block = 0; block < 4; ++block) {
            const float* samples = synth.synthesize();
            require(samples != nullptr, "GPU audio readback");
            for (int i = 0; i < mgfx::GPUSynthesizer::kBufferSize * 2; ++i) {
                require(std::isfinite(samples[i]), "finite synthesized audio");
                peak = std::max(peak, std::abs(samples[i]));
            }
        }
        require(peak > .0001f, "plucked string produces audio in every scale");
    }
    std::puts("PASS: six scales, chord selection, strum, timbre, pause, Retina/phone input, resize, arpeggiator, audio, recreation");
}
