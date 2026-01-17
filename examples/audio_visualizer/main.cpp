#include "audio_player.h"
#include "example_app.h"
#include "mgfx_canvas.h"
#include "mgfx_controls_meters.h"
#include "mgfx_widget_context.h"
#include "mgfx_sender.h"

#include "include/core/SkCanvas.h"
#include <SDL3/SDL_log.h>
#include <imgui.h>

#include <array>
#include <cmath>
#include <filesystem>

// FFT and buffer sizes
static constexpr size_t kFFTSize = 1024;
static constexpr size_t kBufferSize = 512;
static constexpr size_t kMaxChannels = 2;

// Audio data senders (lock-free audio->UI communication)
static mgfx::SpectrumSender<kFFTSize, kMaxChannels> spectrumSender;
static mgfx::BufferSender<kBufferSize, kMaxChannels> bufferSender;
static mgfx::PeakSender<kMaxChannels> peakSender;

// Convert linear amplitude to dB
static float linearToDb(float linear) {
    return 20.f * std::log10(std::max(linear, 1e-6f));
}

int main(int argc, char* argv[]) {
    // Parse command line
    std::string audioPath;
    mgfx::ArgParser args("audio_visualizer", "Audio Visualization Demo");
    args.addString("audio", 'a', "Audio file to play (.wav)", &audioPath);
    if (!args.parse(argc, argv)) return args.help() ? 0 : 1;

    // If no audio file specified, try default
    if (audioPath.empty()) {
        // Check positional args
        auto& positional = args.positionalArgs();
        if (!positional.empty()) {
            audioPath = positional[0];
        }
    }

    // Window config
    mgfx::Config config;
    config.title = "Audio Visualizer";
    config.width = 1280;
    config.height = 800;
    config.resizable = true;
    config.enableImGui = true;
    args.applyToConfig(config);

    auto ctx = mgfx::Context::Create(config);
    if (!ctx) return 1;

    auto* window = ctx->windows()[0];

    // Create audio player
    mgfx::AudioPlayer player;
    if (!player.isValid()) {
        SDL_Log("Failed to create audio player: %s", player.lastError().c_str());
        return 1;
    }

    // Load audio file if specified
    if (!audioPath.empty()) {
        if (!player.loadWAV(audioPath)) {
            SDL_Log("Failed to load audio file: %s", player.lastError().c_str());
        } else {
            // Auto-play when file is loaded
            player.play();
        }
    }

    // Create widget context
    auto widgetCtx = std::make_unique<mgfx::WidgetContext>(window);

    // Layout: main visualization on left, meters on right
    float W = static_cast<float>(window->pixelWidth());
    float H = static_cast<float>(window->pixelHeight());
    widgetCtx->root()->setBounds(mgfx::Rect(0, 0, W, H));

    constexpr float kMeterWidth = 40.f;
    constexpr float kMeterGap = 5.f;
    constexpr float kPadding = 10.f;
    float metersWidth = 2 * kMeterWidth + kMeterGap;
    float mainWidth = W - metersWidth - 2 * kPadding;

    // Main visualization area (LTRB: left, top, right, bottom)
    mgfx::Rect mainBounds(kPadding, kPadding, kPadding + mainWidth, H - kPadding);

    // Create visualization widgets (one visible at a time)
    auto* scope = widgetCtx->root()->createChild<mgfx::VectorScope>(mainBounds, 4096);
    scope->setShowGrid(true);
    scope->setLineColor(0xFF3498DB);
    scope->setName("waveform-scope");

    auto* spectrum = widgetCtx->root()->createChild<mgfx::VectorSpectrum>(mainBounds, kFFTSize / 2);
    spectrum->setRangeDB(-80.f, 0.f);
    spectrum->setFrequencyScale(mgfx::VectorSpectrum::Scale::Logarithmic);
    spectrum->setDisplayStyle(mgfx::VectorSpectrum::DisplayStyle::Bars);
    spectrum->setGradient(0xFF2ECC71, 0xFFE74C3C);
    spectrum->setPeakHoldEnabled(true);
    spectrum->setName("frequency-spectrum");

    auto* display = widgetCtx->root()->createChild<mgfx::VectorDisplay>(mainBounds, 1024);
    display->setRange(-60.0, 6.0);
    display->setFilled(true);
    display->setName("level-history");

    // Stereo peak meters on the right (always visible)
    // Using LTRB: left, top, right, bottom
    float meterLeft = W - metersWidth - kPadding;
    auto* meterL = widgetCtx->root()->createChild<mgfx::VectorMeter>(
        mgfx::Rect(meterLeft, kPadding, meterLeft + kMeterWidth, H - kPadding));
    meterL->setRange(-60.0, 0.0);
    meterL->setDirection(mgfx::MeterBase::Direction::Vertical);
    meterL->setName("meter-left");
    auto styleL = meterL->style();
    styleL.roundness = 0.f;
    meterL->setStyle(styleL);

    float meterRLeft = meterLeft + kMeterWidth + kMeterGap;
    auto* meterR = widgetCtx->root()->createChild<mgfx::VectorMeter>(
        mgfx::Rect(meterRLeft, kPadding, meterRLeft + kMeterWidth, H - kPadding));
    meterR->setRange(-60.0, 0.0);
    meterR->setDirection(mgfx::MeterBase::Direction::Vertical);
    meterR->setName("meter-right");
    auto styleR = meterR->style();
    styleR.roundness = 0.f;
    meterR->setStyle(styleR);

    // Widget visibility - switch between main views (meters always visible)
    int currentView = 0;  // 0=scope, 1=spectrum, 2=history
    auto updateVisibility = [&]() {
        scope->setHidden(currentView != 0);
        spectrum->setHidden(currentView != 1);
        display->setHidden(currentView != 2);
    };
    updateVisibility();

    // Set up audio callback to feed senders
    player.setSampleCallback([](const float* samples, size_t frameCount, int channels) {
        // Convert interleaved samples to channel pointers
        std::array<std::vector<float>, kMaxChannels> channelData;
        std::array<const float*, kMaxChannels> channelPtrs;

        int chans = std::min(channels, static_cast<int>(kMaxChannels));
        for (int ch = 0; ch < chans; ++ch) {
            channelData[ch].resize(frameCount);
            for (size_t i = 0; i < frameCount; ++i) {
                channelData[ch][i] = samples[i * channels + ch];
            }
            channelPtrs[ch] = channelData[ch].data();
        }

        // Feed the senders (lock-free, audio-thread safe)
        spectrumSender.processBlock(channelPtrs.data(), static_cast<int>(frameCount),
                                     mgfx::Widget::kNoTag, chans);
        bufferSender.processBlock(channelPtrs.data(), static_cast<int>(frameCount),
                                   mgfx::Widget::kNoTag, chans);
        peakSender.processBlock(channelPtrs.data(), static_cast<int>(frameCount),
                                 mgfx::Widget::kNoTag, chans);
    });

    // ImGui state
    int fftWindowType = 1;  // Hann
    int displayStyleIdx = 0;
    float playbackVolume = 1.0f;
    bool looping = false;

    // ImGui control panel
    window->setImGuiCallback([&]() {
        ImGui::SetNextWindowPos(ImVec2(10, 10), ImGuiCond_FirstUseEver);
        ImGui::SetNextWindowSize(ImVec2(400, 200), ImGuiCond_FirstUseEver);

        if (ImGui::Begin("Audio Visualizer", nullptr, ImGuiWindowFlags_NoCollapse)) {
            // View selector
            ImGui::Text("View:");
            ImGui::SameLine();
            if (ImGui::RadioButton("Waveform", &currentView, 0)) updateVisibility();
            ImGui::SameLine();
            if (ImGui::RadioButton("Spectrum", &currentView, 1)) updateVisibility();
            ImGui::SameLine();
            if (ImGui::RadioButton("History", &currentView, 2)) updateVisibility();

            ImGui::Separator();

            // File info
            if (player.isLoaded()) {
                ImGui::Text("%.1f / %.1fs  |  %d ch  |  %d Hz",
                            player.position(), player.duration(),
                            player.channels(), player.sampleRate());
            } else {
                ImGui::TextColored(ImVec4(1, 0.5f, 0, 1),
                    "Drag & drop a .wav file or: audio_visualizer <file.wav>");
            }

            // Transport controls
            if (ImGui::Button(player.isPlaying() ? "Pause" : "Play")) {
                player.isPlaying() ? player.pause() : player.play();
            }
            ImGui::SameLine();
            if (ImGui::Button("Stop")) {
                player.stop();
            }
            ImGui::SameLine();
            ImGui::Checkbox("Loop", &looping);
            if (looping != player.isLooping()) player.setLooping(looping);

            // Position slider
            float pos = player.position();
            float dur = std::max(player.duration(), 0.1f);
            if (ImGui::SliderFloat("Position", &pos, 0.0f, dur, "%.1f s")) {
                player.seek(pos);
            }

            // Volume
            if (ImGui::SliderFloat("Volume", &playbackVolume, 0.0f, 1.0f)) {
                player.setVolume(playbackVolume);
            }

            ImGui::Separator();

            // View-specific settings
            if (currentView == 1) {  // Spectrum
                ImGui::SetNextItemWidth(120);
                if (ImGui::Combo("Window", &fftWindowType, "Rectangular\0Hann\0Hamming\0Blackman-Harris\0")) {
                    spectrumSender.setWindowType(static_cast<mgfx::WindowType>(fftWindowType));
                }
                ImGui::SameLine();
                ImGui::SetNextItemWidth(100);
                if (ImGui::Combo("Style", &displayStyleIdx, "Bars\0Line\0Filled\0")) {
                    spectrum->setDisplayStyle(
                        static_cast<mgfx::VectorSpectrum::DisplayStyle>(displayStyleIdx));
                }
                static bool logScale = true;
                if (ImGui::Checkbox("Log Scale", &logScale)) {
                    spectrum->setFrequencyScale(logScale
                        ? mgfx::VectorSpectrum::Scale::Logarithmic
                        : mgfx::VectorSpectrum::Scale::Linear);
                }
                ImGui::SameLine();
                static bool peakHold = true;
                if (ImGui::Checkbox("Peak Hold", &peakHold)) {
                    spectrum->setPeakHoldEnabled(peakHold);
                }
            }
        }
        ImGui::End();
    });

    // Skia render callback
    window->setSkiaRenderCallback([&](SkCanvas* canvas) {
        // Clear background
        canvas->clear(SK_ColorBLACK);

        // Process sender queues (UI thread)
        // Spectrum data
        spectrumSender.process([&](const auto& data) {
            // Average left and right channels for mono spectrum display
            std::vector<float> avgMagnitudes(kFFTSize / 2);
            for (size_t i = 0; i < kFFTSize / 2; ++i) {
                float sum = 0.f;
                for (int ch = 0; ch < data.channelCount; ++ch) {
                    sum += data.magnitudes[ch][i];
                }
                // Convert normalized magnitude to dB
                float mag = sum / data.channelCount;
                avgMagnitudes[i] = linearToDb(mag);
            }
            spectrum->setSpectrumFromAudio(avgMagnitudes.data(), avgMagnitudes.size());
        });

        // Waveform data
        bufferSender.process([&](const auto& data) {
            if (data.channelCount > 0) {
                scope->pushSamples(data.samples[0].data(), data.samples[0].size());
            }
        });

        // Peak levels
        peakSender.process([&](const auto& data) {
            if (data.channelCount >= 1) {
                float dbL = linearToDb(data.peaks[0]);
                meterL->setValueFromAudio(dbL);
                display->pushValue(dbL);
            }
            if (data.channelCount >= 2) {
                float dbR = linearToDb(data.peaks[1]);
                meterR->setValueFromAudio(dbR);
            } else if (data.channelCount >= 1) {
                // Mono: mirror to right channel
                float dbL = linearToDb(data.peaks[0]);
                meterR->setValueFromAudio(dbL);
            }
        });

        // Draw all widgets
        mgfx::Canvas2D canvas2d(canvas);
        widgetCtx->draw(canvas2d);
    });

    // Run
    ctx->run(args.toRunOptions());

    return 0;
}
