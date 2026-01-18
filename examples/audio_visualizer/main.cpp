#include "audio_player.h"
#include "example_app.h"
#include "mgfx_canvas.h"
#include "mgfx_controls_meters.h"
#include "mgfx_dialogs.h"
#include "mgfx_widget_context.h"
#include "mgfx_sender.h"

#include "include/core/SkCanvas.h"
#include <SDL3/SDL_log.h>
#include <SDL3/SDL_keycode.h>
#include <SDL3/SDL_properties.h>
#include <SDL3/SDL_video.h>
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

    // Create dialog context for file dialogs
    void* nativeWindow = nullptr;
    SDL_Window* sdlWindow = window->sdlWindow();
    if (sdlWindow) {
#ifdef __APPLE__
        nativeWindow = SDL_GetPointerProperty(
            SDL_GetWindowProperties(sdlWindow),
            SDL_PROP_WINDOW_COCOA_WINDOW_POINTER,
            nullptr
        );
#elif defined(_WIN32)
        nativeWindow = SDL_GetPointerProperty(
            SDL_GetWindowProperties(sdlWindow),
            SDL_PROP_WINDOW_WIN32_HWND_POINTER,
            nullptr
        );
#endif
    }
    mgfx::dialogs::DialogContext dialogs(nativeWindow);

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

    // Layout constants
    constexpr float kMeterWidth = 40.f;
    constexpr float kMeterGap = 5.f;
    constexpr float kPadding = 10.f;

    // Create visualization widgets (one visible at a time)
    auto* scope = widgetCtx->root()->createChild<mgfx::VectorScope>(mgfx::Rect(), 4096);
    scope->setShowGrid(true);
    scope->setLineColor(0xFF3498DB);
    scope->setName("waveform-scope");
    auto scopeStyle = scope->style();
    scopeStyle.bgColor = 0x00000000;  // Transparent background
    scopeStyle.roundness = 0.f;
    scope->setStyle(scopeStyle);

    auto* spectrum = widgetCtx->root()->createChild<mgfx::VectorSpectrum>(mgfx::Rect(), kFFTSize / 2);
    spectrum->setRangeDB(-80.f, 0.f);
    spectrum->setFrequencyScale(mgfx::VectorSpectrum::Scale::Logarithmic);
    spectrum->setDisplayStyle(mgfx::VectorSpectrum::DisplayStyle::Bars);
    spectrum->setGradient(0xFF2ECC71, 0xFFE74C3C);
    spectrum->setPeakHoldEnabled(true);
    spectrum->setName("frequency-spectrum");
    auto spectrumStyle = spectrum->style();
    spectrumStyle.bgColor = 0x00000000;  // Transparent background
    spectrumStyle.roundness = 0.f;
    spectrum->setStyle(spectrumStyle);

    auto* display = widgetCtx->root()->createChild<mgfx::VectorDisplay>(mgfx::Rect(), 1024);
    display->setRange(-60.0, 6.0);
    display->setFilled(true);
    display->setName("level-history");
    auto displayStyle = display->style();
    displayStyle.bgColor = 0x00000000;  // Transparent background
    displayStyle.roundness = 0.f;
    display->setStyle(displayStyle);

    // Stereo LED meters on the right (always visible)
    // 16 segments with green/yellow/red zones
    auto* meterL = widgetCtx->root()->createChild<mgfx::VectorLEDMeter>(mgfx::Rect(), 16);
    meterL->setRange(-60.0, 0.0);
    meterL->setDirection(mgfx::MeterBase::Direction::Vertical);
    meterL->setThresholds(-12.0, -3.0);  // Yellow at -12dB, red at -3dB
    meterL->setName("meter-left");
    auto styleL = meterL->style();
    styleL.roundness = 0.f;
    meterL->setStyle(styleL);

    auto* meterR = widgetCtx->root()->createChild<mgfx::VectorLEDMeter>(mgfx::Rect(), 16);
    meterR->setRange(-60.0, 0.0);
    meterR->setDirection(mgfx::MeterBase::Direction::Vertical);
    meterR->setThresholds(-12.0, -3.0);  // Yellow at -12dB, red at -3dB
    meterR->setName("meter-right");
    auto styleR = meterR->style();
    styleR.roundness = 0.f;
    meterR->setStyle(styleR);

    // Layout function - updates all widget bounds based on window size
    auto updateLayout = [&]() {
        float W = static_cast<float>(window->pixelWidth());
        float H = static_cast<float>(window->pixelHeight());

        widgetCtx->root()->setBounds(mgfx::Rect(0, 0, W, H));

        float metersWidth = 2 * kMeterWidth + kMeterGap;
        float mainWidth = W - metersWidth - 3 * kPadding;

        // Main visualization area (LTRB: left, top, right, bottom)
        mgfx::Rect mainBounds(kPadding, kPadding, kPadding + mainWidth, H - kPadding);
        scope->setBounds(mainBounds);
        spectrum->setBounds(mainBounds);
        display->setBounds(mainBounds);

        // Meters on right
        float meterLeft = W - metersWidth - kPadding;
        meterL->setBounds(mgfx::Rect(meterLeft, kPadding, meterLeft + kMeterWidth, H - kPadding));
        float meterRLeft = meterLeft + kMeterWidth + kMeterGap;
        meterR->setBounds(mgfx::Rect(meterRLeft, kPadding, meterRLeft + kMeterWidth, H - kPadding));
    };

    // Initial layout
    updateLayout();

    // Handle window resize and keyboard
    window->setEventCallback([&](const mgfx::Event& event) {
        if (event.type == mgfx::Event::Type::WindowResized) {
            updateLayout();
        } else if (event.type == mgfx::Event::Type::KeyDown) {
            if (event.key.keycode == SDLK_SPACE) {
                player.isPlaying() ? player.pause() : player.play();
            }
        }
    });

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

    // Background color (black by default)
    float bgColor[3] = {0.f, 0.f, 0.f};
    // Waveform line color (blue by default: 0xFF3498DB)
    float waveformColor[3] = {0x34/255.f, 0x98/255.f, 0xDB/255.f};
    // History fill color (same blue by default)
    float historyColor[3] = {0x34/255.f, 0x98/255.f, 0xDB/255.f};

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

            // File info and open button
            if (player.isLoaded()) {
                ImGui::Text("%.1f / %.1fs  |  %d ch  |  %d Hz",
                            player.position(), player.duration(),
                            player.channels(), player.sampleRate());
            } else {
                ImGui::TextColored(ImVec4(1, 0.5f, 0, 1), "No file loaded");
            }
            ImGui::SameLine();
            if (ImGui::Button("Open...")) {
                auto path = dialogs.promptForFile(
                    mgfx::dialogs::FileDialogMode::Open,
                    "wav;aif;aiff;mp3;ogg;flac"
                );
                if (path) {
                    if (player.loadAudio(path->string())) {
                        player.play();
                    } else {
                        SDL_Log("Failed to load: %s", player.lastError().c_str());
                    }
                }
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

            // Background color
            ImGui::ColorEdit3("Background", bgColor, ImGuiColorEditFlags_NoInputs);

            // View-specific settings
            if (currentView == 0) {  // Waveform
                if (ImGui::ColorEdit3("Line Color", waveformColor, ImGuiColorEditFlags_NoInputs)) {
                    uint32_t color = 0xFF000000 |
                        (static_cast<uint8_t>(waveformColor[0] * 255.f) << 16) |
                        (static_cast<uint8_t>(waveformColor[1] * 255.f) << 8) |
                        static_cast<uint8_t>(waveformColor[2] * 255.f);
                    scope->setLineColor(color);
                }
            } else if (currentView == 1) {  // Spectrum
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
            } else if (currentView == 2) {  // History
                if (ImGui::ColorEdit3("Fill Color", historyColor, ImGuiColorEditFlags_NoInputs)) {
                    auto s = display->style();
                    s.fgColor = 0xFF000000 |
                        (static_cast<uint8_t>(historyColor[0] * 255.f) << 16) |
                        (static_cast<uint8_t>(historyColor[1] * 255.f) << 8) |
                        static_cast<uint8_t>(historyColor[2] * 255.f);
                    display->setStyle(s);
                }
            }
        }
        ImGui::End();
    });

    // Skia render callback
    window->setSkiaRenderCallback([&](SkCanvas* canvas) {
        // Clear background with user-selected color
        SkColor clearColor = SkColorSetRGB(
            static_cast<uint8_t>(bgColor[0] * 255.f),
            static_cast<uint8_t>(bgColor[1] * 255.f),
            static_cast<uint8_t>(bgColor[2] * 255.f));
        canvas->clear(clearColor);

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
