// JavaScript Audio Visualizer Example
// Demonstrates AudioPlayer → FFT → AudioDataBridge → JS Canvas 2D drawing

#include <mgfx/mgfx_player.h>
#include "../common/example_app.h"

#ifdef MGFX_HAS_JS
#include <mgfx/mgfx_js.h>
#include <mgfx/mgfx_canvas.h>
#include <mgfx/mgfx_audio.h>
#include <mgfx/mgfx_controls_meters.h>
#include <mgfx/mgfx_dialogs.h>
#include <mgfx/mgfx_widget_context.h>
#include <mgfx/mgfx_sender.h>
#include <mgfx/mgfx_window_function.h>

#include <include/core/SkCanvas.h>
#include <SDL3/SDL_log.h>
#include <SDL3/SDL_keycode.h>
#include <SDL3/SDL_properties.h>
#include <SDL3/SDL_video.h>
#include <imgui.h>

#ifdef MGFX_HAS_RTSAN
#include <rtsan_standalone/rtsan_standalone.h>
#endif

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <functional>
#include <iostream>
#endif

int main(int argc, char* argv[]) {
#ifndef MGFX_HAS_JS
    std::cerr << "This example requires MGFX_ENABLE_JS to be enabled.\n";
    return 1;
#else
#ifdef MGFX_HAS_RTSAN
    __rtsan::Initialize();
#endif
    // Parse command line
    std::string audioPath;
    mgfx::ArgParser args("js_audio_visualizer", "JavaScript Audio Visualizer");
    args.addString("audio", 'a', "Audio file to play", &audioPath);
    if (!args.parse(argc, argv)) return args.help() ? 0 : 1;

    if (audioPath.empty() && !args.positionalArgs().empty()) {
        audioPath = args.positionalArgs()[0];
    }

    // Window config
    mgfx::Config config;
    config.title = "JS Audio Visualizer";
    config.width = 1280;
    config.height = 800;
    config.resizable = true;
    config.enableImGui = true;
    args.applyToConfig(config);

    auto ctx = mgfx::Context::Create(config);
    if (!ctx) return 1;
    auto* window = ctx->windows()[0];

    // Native dialogs
    void* nativeWindow = nullptr;
    SDL_Window* sdlWindow = window->sdlWindow();
    if (sdlWindow) {
#ifdef __APPLE__
        nativeWindow = SDL_GetPointerProperty(
            SDL_GetWindowProperties(sdlWindow),
            SDL_PROP_WINDOW_COCOA_WINDOW_POINTER, nullptr);
#elif defined(_WIN32)
        nativeWindow = SDL_GetPointerProperty(
            SDL_GetWindowProperties(sdlWindow),
            SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr);
#elif defined(__linux__)
        nativeWindow = sdlWindow;  // dialogs belong to the SDL window on Linux
#endif
    }
    mgfx::dialogs::DialogContext dialogs(nativeWindow);

    // Audio player
    mgfx::AudioPlayer player;
    if (!player.isValid()) {
        SDL_Log("Failed to create audio player: %s", player.lastError().c_str());
        return 1;
    }

    // FFT and bridge
    static constexpr size_t kFFTSize = 1024;
    static constexpr size_t kBridgeFFTSize = 512;   // Half of FFT (Nyquist)
    static constexpr size_t kWaveformSize = 512;
    static constexpr size_t kNumChannels = 2;
    static constexpr size_t kCustomDataSize = 4;     // peakL, peakR, rmsL, rmsR

    mgfx::AudioDataBridge bridge({
        .fftSize = kBridgeFFTSize,
        .waveformSize = kWaveformSize,
        .numChannels = kNumChannels,
        .customDataSize = kCustomDataSize
    });

    // Per-channel FFT state on audio thread (static for lock-free safety)
    static mgfx::SimpleFFT<kFFTSize> fftEngine;
    static std::array<std::array<float, kFFTSize>, kNumChannels> fftInputBuffers{};
    static std::array<std::array<float, kBridgeFFTSize>, kNumChannels> fftMagnitudes{};
    static std::array<std::array<float, kWaveformSize>, kNumChannels> waveformBuffers{};
    static size_t fftWritePos = 0;

    // Audio callback: accumulate samples → window → FFT → bridge → swap
    player.setSampleCallback([&bridge](const float* samples, size_t frameCount, int channels) {
        int chans = std::min(channels, static_cast<int>(kNumChannels));

        for (size_t i = 0; i < frameCount; ++i) {
            for (int ch = 0; ch < chans; ++ch) {
                float sample = samples[i * channels + ch];
                fftInputBuffers[ch][fftWritePos] = sample;
                waveformBuffers[ch][fftWritePos % kWaveformSize] = sample;
            }
            fftWritePos++;

            if (fftWritePos >= kFFTSize) {
                fftWritePos = 0;

                // Compute peak and RMS for each channel
                float customData[kCustomDataSize] = {};
                for (int ch = 0; ch < chans; ++ch) {
                    float peak = 0.f;
                    float sumSq = 0.f;
                    for (size_t j = 0; j < kFFTSize; ++j) {
                        float s = std::fabs(fftInputBuffers[ch][j]);
                        if (s > peak) peak = s;
                        sumSq += fftInputBuffers[ch][j] * fftInputBuffers[ch][j];
                    }
                    customData[ch] = peak;                                         // peak
                    customData[ch + kNumChannels] = std::sqrt(sumSq / kFFTSize);   // rms
                }

                // Window + FFT per channel
                for (int ch = 0; ch < chans; ++ch) {
                    std::array<float, kFFTSize> windowed;
                    std::copy_n(fftInputBuffers[ch].data(), kFFTSize, windowed.data());
                    fftEngine.applyWindow(windowed.data(), mgfx::WindowType::Hann);
                    fftEngine.computeMagnitudes(windowed.data(), fftMagnitudes[ch].data());

                    bridge.writeFFT(fftMagnitudes[ch].data(), kBridgeFFTSize, ch);
                    bridge.writeWaveform(waveformBuffers[ch].data(), kWaveformSize, ch);
                }
                bridge.writeCustom(customData, kCustomDataSize);
                bridge.swapBuffers();
            }
        }
    });

    // Load audio if specified
    if (!audioPath.empty()) {
        if (player.loadAudio(audioPath)) {
            player.play();
        } else {
            SDL_Log("Failed to load audio: %s", player.lastError().c_str());
        }
    }

    // JavaScript context
    std::unique_ptr<mgfx::JsContext> jsCtx;
    std::unique_ptr<mgfx::WidgetContext> widgetContext;
    std::filesystem::path currentScriptPath;

    // Find scripts directory
    // (in a browser there is no executable file: argv[0] is a name only)
    std::error_code exeEc;
    auto exePath = std::filesystem::canonical(argv[0], exeEc);
    if (exeEc) exePath = std::filesystem::absolute(argv[0], exeEc).lexically_normal();
    auto scriptsDir = exePath.parent_path() / "js_audio_visualizer_scripts";
#ifdef __APPLE__
    if (!std::filesystem::exists(scriptsDir)) {
        scriptsDir = exePath.parent_path().parent_path() / "Resources" / "js_audio_visualizer_scripts";
    }
#endif

    // Script loading
    auto loadScript = [&](const std::filesystem::path& path) -> bool {
        auto absolutePath = std::filesystem::absolute(path);
        auto basePath = absolutePath.parent_path();

        jsCtx = std::make_unique<mgfx::JsContext>(ctx.get(), window);
        jsCtx->setBasePath(basePath);
        jsCtx->setErrorCallback([](const std::string& message, const std::string& stack) {
            std::cerr << "\n[JS Error] " << message << "\n";
            if (!stack.empty()) std::cerr << stack << "\n";
        });

        // Bind audio data bridge to JS as "audio"
        bridge.bindToJS(*jsCtx, "audio");

        // Create widget context and bind widget API to JS
        widgetContext = std::make_unique<mgfx::WidgetContext>(window);
        mgfx::registerWidgetBindings(*jsCtx, *widgetContext);

        if (!jsCtx->loadModule(absolutePath.filename().string())) {
            std::cerr << "Failed to load: " << path << "\n";
            bridge.unbindFromJS();
            widgetContext.reset();
            jsCtx.reset();
            return false;
        }

        currentScriptPath = absolutePath;
        std::cout << "Loaded: " << path << "\n";
        return true;
    };

    // Enumerate available scripts
    std::vector<std::filesystem::path> availableScripts;
    int selectedScriptIndex = -1;

    auto refreshScriptList = [&]() {
        availableScripts.clear();
        selectedScriptIndex = -1;

        auto scanDir = [&](const std::filesystem::path& dir) {
            if (!std::filesystem::exists(dir)) return;
            for (const auto& entry : std::filesystem::directory_iterator(dir)) {
                if (entry.is_regular_file() && entry.path().extension() == ".js") {
                    availableScripts.push_back(entry.path());
                }
            }
        };

        if (!currentScriptPath.empty()) {
            scanDir(currentScriptPath.parent_path());
        } else {
            scanDir(scriptsDir);
        }

        std::sort(availableScripts.begin(), availableScripts.end(),
                  [](const auto& a, const auto& b) {
                      return a.filename().string() < b.filename().string();
                  });

        for (size_t i = 0; i < availableScripts.size(); ++i) {
            try {
                if (!currentScriptPath.empty() &&
                    std::filesystem::equivalent(availableScripts[i], currentScriptPath)) {
                    selectedScriptIndex = static_cast<int>(i);
                    break;
                }
            } catch (...) {}
        }
    };

    // Load default script
    auto defaultScript = scriptsDir / "widgets_visualizer.js";
    if (std::filesystem::exists(defaultScript)) {
        loadScript(defaultScript);
    }
    refreshScriptList();

    // ImGui state
    float playbackVolume = 1.0f;
    bool looping = false;
    std::filesystem::path pendingScriptLoad;

    // ImGui panel: transport controls + script selector
    window->setImGuiCallback([&]() {
        ImGui::SetNextWindowPos(ImVec2(10, 10), ImGuiCond_FirstUseEver);
        ImGui::SetNextWindowSize(ImVec2(420, 220), ImGuiCond_FirstUseEver);

        if (ImGui::Begin("Audio Visualizer", nullptr, ImGuiWindowFlags_NoCollapse)) {
            // File info + open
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
                    mgfx::dialogs::FileDialogMode::Open, "wav;mp3;ogg;flac");
                if (path) {
                    if (player.loadAudio(path->string())) {
                        player.play();
                    }
                }
            }

            // Transport
            if (ImGui::Button(player.isPlaying() ? "Pause" : "Play")) {
                player.isPlaying() ? player.pause() : player.play();
            }
            ImGui::SameLine();
            if (ImGui::Button("Stop")) { player.stop(); }
            ImGui::SameLine();
            ImGui::Checkbox("Loop", &looping);
            if (looping != player.isLooping()) player.setLooping(looping);

            // Position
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

            // Script selector
            if (!availableScripts.empty()) {
                ImGui::Text("Script:");
                ImGui::SameLine();

                std::vector<std::string> filenames;
                for (const auto& s : availableScripts) {
                    filenames.push_back(s.filename().string());
                }

                const char* preview = selectedScriptIndex >= 0
                    ? filenames[selectedScriptIndex].c_str() : "Select...";
                if (ImGui::BeginCombo("##scripts", preview)) {
                    for (size_t i = 0; i < availableScripts.size(); ++i) {
                        bool selected = (static_cast<int>(i) == selectedScriptIndex);
                        if (ImGui::Selectable(filenames[i].c_str(), selected)) {
                            pendingScriptLoad = availableScripts[i];
                        }
                        if (selected) ImGui::SetItemDefaultFocus();
                    }
                    ImGui::EndCombo();
                }
                ImGui::SameLine();
                if (ImGui::Button("Reload") && !currentScriptPath.empty()) {
                    pendingScriptLoad = currentScriptPath;
                }
            }

            ImGui::Separator();
            ImGui::Text("Keys: Space=play/pause, 1/2/3=views, Ctrl+R=reload");
        }
        ImGui::End();
    });

    // Event handling
    window->setEventCallback([&](const mgfx::Event& event) {
        if (jsCtx) jsCtx->dispatchEvent(event);

        if (event.type == mgfx::Event::Type::KeyDown) {
            if (event.key.keycode == SDLK_SPACE) {
                player.isPlaying() ? player.pause() : player.play();
            }
            bool hasCtrlOrCmd = !!(event.key.mod & mgfx::KeyMod::Ctrl) ||
                                !!(event.key.mod & mgfx::KeyMod::Gui);
            if (event.key.keycode == 'r' && hasCtrlOrCmd && !currentScriptPath.empty()) {
                std::cout << "Reloading JavaScript...\n";
                if (loadScript(currentScriptPath)) {
                    std::cout << "Reload successful.\n";
                }
            }
        }
    });

    // Skia render callback
    static auto startTime = std::chrono::steady_clock::now();

    window->setSkiaRenderCallback([&](SkCanvas* skCanvas) {
        // Handle deferred script loads
        if (!pendingScriptLoad.empty()) {
            auto pathToLoad = pendingScriptLoad;
            pendingScriptLoad.clear();
            if (loadScript(pathToLoad)) {
                refreshScriptList();
            }
        }

        // Clear to black
        skCanvas->clear(SK_ColorBLACK);

        if (!jsCtx) return;

        // HiDPI
        float scale = window->effectiveScale();
        skCanvas->save();
        skCanvas->scale(scale, scale);

        // Canvas2D for JS
        mgfx::Canvas2D canvas(skCanvas);
        jsCtx->setCurrentCanvas(&canvas);

        auto now = std::chrono::steady_clock::now();
        double timestamp = std::chrono::duration<double, std::milli>(now - startTime).count();
        jsCtx->processTimers();
        jsCtx->processAnimationFrame(timestamp);

        // Draw native widgets (visualization meters etc.)
        if (widgetContext) {
            widgetContext->drawAll(canvas);
        }

        jsCtx->setCurrentCanvas(nullptr);
        skCanvas->restore();
    });

    ctx->run(args.toRunOptions());
    return 0;
#endif
}
