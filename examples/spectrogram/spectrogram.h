#pragma once

#include "mgfx_context.h"
#include "mgfx_bloom.h"
#include "mgfx_dialogs.h"
#include "mgfx_player.h"
#include "mgfx_rtsan.h"
#include "mgfx_window_function.h"
#include "resonate_analyzer.h"
#include <webgpu/webgpu.h>
#include <SDL3/SDL_audio.h>
#include <SDL3/SDL_log.h>
#include <SDL3/SDL_properties.h>
#include <SDL3/SDL_video.h>
#include <SDL3/SDL_keycode.h>
#include <glm/glm.hpp>
#include <imgui.h>
#include <algorithm>
#include <cmath>
#include <vector>
#include <array>
#include <mutex>
#include <atomic>
#include <cstring>
#include <complex>
#include <cstdint>

// Signalsmith Linear FFT (suppress warnings from third-party header)
#ifdef _MSC_VER
#pragma warning(push)
#pragma warning(disable : 4244)  // conversion from double to float
#endif
#ifdef __clang__
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wimplicit-float-conversion"
#endif
#include <signalsmith-linear/fft.h>
#ifdef __clang__
#pragma clang diagnostic pop
#endif
#ifdef _MSC_VER
#pragma warning(pop)
#endif

// Colormap-shaders library (suppress unused parameter warnings)
#ifdef _MSC_VER
#pragma warning(push)
#pragma warning(disable : 4100)  // unreferenced parameter
#endif
#ifdef __clang__
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wunused-parameter"
#endif
#include <colormap/colormap.h>
#ifdef __clang__
#pragma clang diagnostic pop
#endif
#ifdef _MSC_VER
#pragma warning(pop)
#endif

// Helper function for WebGPU string views
inline WGPUStringView toStringView(const char* str) {
    WGPUStringView sv;
    sv.data = str;
    sv.length = strlen(str);
    return sv;
}

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

// ============================================================================
// Spectrogram Example - Real-time Audio Frequency Analysis
// ============================================================================
//
// A professional spectrogram visualization with smooth scrolling waterfall
// display, multiple colormaps, and frequency scaling options.
//
// FEATURES:
// - Multiple audio sources: Test signals, audio files, microphone
// - High-quality FFT via Signalsmith Linear (Accelerate on macOS)
// - Low-latency Resonate analysis with log-spaced resonator banks
// - Smooth scrolling waterfall display with WebGPU shaders
// - Multiple colormaps (Viridis, Magma, Plasma, Inferno, Turbo, Jet, etc.)
// - Frequency scaling: Linear, Logarithmic, Mel
// - Optional bloom post-processing for glow effect
// - Play/pause with spacebar
//
// ARCHITECTURE:
//
//   Audio Input ──► Ring Buffer ──► Analyzer ──► Magnitude Texture ──► Shader ──► Display
//       │              │              │                 │                │
//   - Test signal   Lock-free     FFT or Resonate   R16Float         Colormap
//   - Audio file    circular      spectral frame    512 columns      lookup +
//   - Microphone    buffer        generation        x 4096 bins      freq scale
//
// AUDIO PIPELINE:
//
//   1. Audio samples arrive from one of three sources:
//      - Test signals: Generated procedurally (sine sweep, noise, chirp, etc.)
//      - Audio file: Via mgfx::AudioPlayer with sample callback
//      - Microphone: Via SDL3 audio capture device
//
//   2. Samples are written to a lock-free ring buffer (32K samples)
//      - Atomic write position updated by audio thread
//      - Read position tracked separately for analyzer processing
//
// FFT PROCESSING:
//
//   1. Window function applied to reduce spectral leakage:
//      - Rectangular, Hann, Hamming, or Blackman-Harris
//      - Computed once when window type or FFT size changes
//
//   2. FFT computed via Signalsmith Linear library:
//      - Uses Apple Accelerate framework on macOS (vDSP)
//      - Falls back to optimized C++ implementation elsewhere
//      - Sizes: 512, 1024, 2048, 4096, 8192
//
//   3. Magnitude calculated and converted to dB:
//      - mag = sqrt(re² + im²) / fftSize
//      - dB = 20 * log10(mag)
//      - Normalized to 0-1 based on dB floor/ceiling
//
//   4. Overlap controls time resolution vs frequency resolution tradeoff:
//      - hopSize = fftSize * (1 - overlapPercent/100)
//      - 75% overlap = 4x time resolution, more CPU
//
//   5. Optional time-frequency reassignment (Auger & Flandrin 1995):
//      - Two extra FFTs per frame with the time-ramped window t·h(t) and the
//        derivative window h'(t)
//      - Each bin's energy is moved to its local centre of gravity:
//          k̂ = k - N/(2π) · Im(X_dh · X*) / |X|²   (instantaneous frequency)
//          t̂ = t + Re(X_th · X*) / |X|²            (group delay)
//      - Energy is accumulated into a short ring of columns, so time
//        reassignment adds ~fftSize/2 samples of display latency
//      - Requires a window that tapers to zero (Hann or Blackman-Harris)
//
// RENDERING (WebGPU):
//
//   1. Spectrogram Texture (R16Float, 512 x 4096):
//      - Each column = one FFT or Resonate frame
//      - Each row = one FFT bin or resonator
//      - Circular buffer: writeColumn wraps around
//      - Half-float for GPU efficiency
//
//   2. Colormap Texture (RGBA8, 256 x 1):
//      - 1D lookup table generated from colormap functions
//      - Supports: Viridis, Magma, Plasma, Inferno, Turbo, Jet, Hot, etc.
//      - Linear interpolation via texture sampler
//
//   3. Fragment Shader:
//      - Samples magnitude from spectrogram texture
//      - Applies frequency scaling (linear/log/mel) to Y coordinate
//      - Looks up color from colormap texture
//      - Scrolling via UV offset based on write position
//
// FREQUENCY SCALING:
//
//   Linear: Direct mapping, equal spacing for all frequencies
//
//   Logarithmic: v = (2^(logMin + y*(logMax-logMin)) - minFreq) / (maxFreq - minFreq)
//                Better matches human pitch perception
//
//   Mel: Based on mel = 2595 * log10(1 + f/700)
//        Approximates human auditory system's frequency resolution
//
// CONTROLS:
//
//   Spacebar     - Toggle play/pause (freezes spectrogram and audio)
//   ImGui panel  - Full control over all parameters
//
// REFERENCES:
//
//   - Signalsmith Linear: https://github.com/Signalsmith-Audio/linear
//   - Resonate: https://alexandrefrancois.org/Resonate/
//   - Colormap Shaders: https://github.com/kbinani/colormap-shaders
//
// ============================================================================

class Spectrogram {
public:
    explicit Spectrogram(mgfx::Context& ctx)
        : ctx_(ctx)
        , window_(ctx.windows()[0])
    {
        // Initialize FFT
        resizeFFT();

        // Initialize magnitude buffer for one analyzer column
        columnData_.resize(static_cast<size_t>(kSpectrogramHeight));
        configureResonators(false);

        // Create WebGPU resources
        createSpectrogramTexture();
        createColormapTexture();
        createRenderPipeline();

        // Create bloom effect
        int w = window_->pixelWidth();
        int h = window_->pixelHeight();
        bloom_ = mgfx::BloomEffect::Create(ctx_.device(), ctx_.queue(), w, h, 1);
        if (bloom_) {
            bloom_->setConfig(bloomConfig_);
        }

        // Initialize audio output for listening
        initAudioOutput();
    }

    ~Spectrogram() {
        cleanupAudioOutput();
        cleanupMicrophoneCapture();
        bloom_.reset();
        releaseRenderPipeline();
        releaseColormapTexture();
        releaseSpectrogramTexture();
    }

    const char* name() const { return "Spectrogram"; }

    const char* description() const {
        return "Real-time audio spectrogram:\n"
               "- FFT analysis with configurable size\n"
               "- Resonate low-latency analysis with log-spaced resonators\n"
               "- Test signals, audio files, microphone input\n"
               "- Multiple colormaps and frequency scales\n"
               "- Smooth scrolling waterfall display";
    }

    void onEvent(const mgfx::Event& event) {
        if (event.type == mgfx::Event::Type::WindowResized) {
            uint32_t w = static_cast<uint32_t>(window_->pixelWidth());
            uint32_t h = static_cast<uint32_t>(window_->pixelHeight());
            if (w > 0 && h > 0 && bloom_) {
                bloom_->resize(static_cast<int>(w), static_cast<int>(h));
            }
        }

        // Spacebar toggles play/pause
        if (event.type == mgfx::Event::Type::KeyDown &&
            event.key.keycode == SDLK_SPACE) {
            togglePlayPause();
        }
    }

    void togglePlayPause() {
        paused_ = !paused_;

        // Also pause/resume audio player if active
        if (audioSource_ == 1 && audioPlayer_ && audioPlayer_->isLoaded()) {
            if (paused_) {
                audioPlayer_->pause();
            } else {
                audioPlayer_->play();
            }
        }
    }

    bool isPaused() const { return paused_; }

    /// Switch to the FFT analyzer, optionally with time-frequency reassignment.
    void setFFTMode(bool reassign) {
        analyzerMode_ = 0;
        reassign_ = reassign;
        magnitudes_.resize(static_cast<size_t>(fftSize_ / 2));
        resetAnalysisCursor();
        clearSpectrogramTexture();
    }

    void onUpdate(float deltaTime) {
        time_ += deltaTime;

        // Skip all processing when paused
        if (paused_) {
            return;
        }

        // Generate or capture audio samples
        processAudio(deltaTime);

        // Process all available analyzer frames.
        // With FFT overlap or low Resonate hops, we may need several frames to keep up.
        // Limit iterations to prevent infinite loop if something goes wrong
        for (int i = 0; i < 100; i++) {
            if (!processAnalysis()) break;
        }
    }

    void onRender(WGPURenderPassEncoder encoder) {
        if (!bloom_ || !enableBloom_) {
            // Direct render without bloom
            renderSpectrogram(encoder, window_->surfaceFormat());
        } else {
            // Render with bloom
            bloom_->render(
                [this](WGPURenderPassEncoder pass, int /*width*/, int /*height*/) {
                    renderSpectrogram(pass, mgfx::BloomEffect::kHDRFormat);
                },
                encoder,
                window_->surfaceFormat()
            );
        }
    }

    void onImGui() {
#ifdef MGFX_HAS_IMGUI
        // Play/Pause indicator and button
        if (paused_) {
            ImGui::TextColored(ImVec4(1.0f, 0.5f, 0.0f, 1.0f), "PAUSED");
        } else {
            ImGui::TextColored(ImVec4(0.0f, 1.0f, 0.0f, 1.0f), "PLAYING");
        }
        ImGui::SameLine();
        if (ImGui::Button(paused_ ? "Play (Space)" : "Pause (Space)")) {
            togglePlayPause();
        }
        ImGui::Separator();

        // Audio Source
        if (ImGui::CollapsingHeader("Audio Source", ImGuiTreeNodeFlags_DefaultOpen)) {
            ImGui::PushID("audio_source");

            const char* sources[] = {"Test Signal", "Audio File", "Microphone"};
            if (ImGui::Combo("Source", &audioSource_, sources, 3)) {
                // Stop audio file when switching away
                if (audioSource_ != 1 && audioPlayer_) {
                    audioPlayer_->stop();
                }
                // Handle microphone
                if (audioSource_ == 2) {
                    initMicrophoneCapture();
                } else {
                    cleanupMicrophoneCapture();
                }
            }

            // Audio output volume (for test signals and mic monitoring)
            ImGui::Checkbox("Audio Output", &audioOutputEnabled_);
            ImGui::SameLine();
            ImGui::SetNextItemWidth(100);
            ImGui::SliderFloat("##Volume", &volume_, 0.0f, 1.0f, "%.2f");
            if (ImGui::IsItemHovered()) {
                ImGui::SetTooltip("Output Volume");
            }

            if (audioSource_ == 0) {
                // Test signal controls
                const char* signalTypes[] = {"Sine Sweep", "White Noise", "Pink Noise",
                                             "Chirp", "Multi-tone", "Square Wave"};
                ImGui::Combo("Signal Type", &testSignalType_, signalTypes, 6);

                if (testSignalType_ == 0) { // Sine Sweep
                    ImGui::SliderFloat("Min Freq", &sweepMinFreq_, 20.0f, 1000.0f, "%.0f Hz");
                    ImGui::SliderFloat("Max Freq", &sweepMaxFreq_, 1000.0f, 20000.0f, "%.0f Hz");
                    ImGui::SliderFloat("Sweep Speed", &sweepSpeed_, 100.0f, 10000.0f, "%.0f Hz/s");
                }
                if (testSignalType_ == 4) { // Multi-tone
                    ImGui::SliderFloat("Base Freq", &toneBaseFreq_, 50.0f, 500.0f, "%.0f Hz");
                    ImGui::SliderInt("Num Tones", &numTones_, 1, 16);
                }
                if (testSignalType_ == 5) { // Square Wave
                    ImGui::SliderFloat("Frequency", &squareFreq_, 20.0f, 2000.0f, "%.0f Hz");
                }
            }

            if (audioSource_ == 1) {
                // Audio file controls
                if (audioPlayer_ && audioPlayer_->isLoaded()) {
                    ImGui::Text("File: %s", audioFileName_.c_str());
                    ImGui::Text("%.1fs / %.1fs | %s | %d Hz",
                        audioPlayer_->position(),
                        audioPlayer_->duration(),
                        audioPlayer_->channels() == 2 ? "Stereo" : "Mono",
                        audioPlayer_->sampleRate());

                    if (audioPlayer_->isPlaying()) {
                        if (ImGui::Button("Pause")) audioPlayer_->pause();
                    } else {
                        if (ImGui::Button("Play")) audioPlayer_->play();
                    }
                    ImGui::SameLine();
                    if (ImGui::Button("Stop")) audioPlayer_->stop();

                    float vol = audioPlayer_->volume();
                    if (ImGui::SliderFloat("Volume", &vol, 0.0f, 1.0f)) {
                        audioPlayer_->setVolume(vol);
                    }

                    bool loop = audioPlayer_->isLooping();
                    if (ImGui::Checkbox("Loop", &loop)) {
                        audioPlayer_->setLooping(loop);
                    }
                }

                if (ImGui::Button("Load Audio File...")) {
                    loadAudioFile();
                }
            }

            if (audioSource_ == 2) {
                // Microphone controls
                if (micCaptureDevice_) {
                    ImGui::TextColored(ImVec4(0, 1, 0, 1), "Microphone active");
                } else {
                    ImGui::TextColored(ImVec4(1, 0, 0, 1), "Microphone not available");
                    if (ImGui::Button("Retry")) {
                        initMicrophoneCapture();
                    }
                }
            }

            ImGui::PopID();
        }

        // Analyzer Settings
        if (ImGui::CollapsingHeader("Analyzer", ImGuiTreeNodeFlags_DefaultOpen)) {
            ImGui::PushID("analyzer");

            const char* analyzers[] = {"FFT", "Resonate"};
            if (ImGui::Combo("Mode", &analyzerMode_, analyzers, 2)) {
                resetAnalysisCursor();
                if (analyzerMode_ == 1) {
                    configureResonators(true);
                } else {
                    magnitudes_.resize(static_cast<size_t>(fftSize_ / 2));
                    clearSpectrogramTexture();
                }
            }

            if (analyzerMode_ == 0) {
                const char* fftSizes[] = {"512", "1024", "2048", "4096", "8192"};
                int fftSizeIdx = 0;
                switch (fftSize_) {
                    case 512: fftSizeIdx = 0; break;
                    case 1024: fftSizeIdx = 1; break;
                    case 2048: fftSizeIdx = 2; break;
                    case 4096: fftSizeIdx = 3; break;
                    case 8192: fftSizeIdx = 4; break;
                }
                if (ImGui::Combo("FFT Size", &fftSizeIdx, fftSizes, 5)) {
                    switch (fftSizeIdx) {
                        case 0: fftSize_ = 512; break;
                        case 1: fftSize_ = 1024; break;
                        case 2: fftSize_ = 2048; break;
                        case 3: fftSize_ = 4096; break;
                        case 4: fftSize_ = 8192; break;
                    }
                    resizeFFT();
                    clearSpectrogramTexture();
                }

                const char* windowTypes[] = {"Rectangular", "Hann", "Hamming", "Blackman-Harris"};
                if (ImGui::Combo("Window", &windowType_, windowTypes, 4)) {
                    computeWindow();
                    resetReassignment();
                }

                bool canReassign = windowSupportsReassignment();
                ImGui::BeginDisabled(!canReassign);
                if (ImGui::Checkbox("Reassigned", &reassign_)) {
                    clearSpectrogramTexture();
                }
                ImGui::EndDisabled();
                if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
                    ImGui::SetTooltip(canReassign
                        ? "Sharpen partials/transients via time-frequency reassignment (3 FFTs per frame)"
                        : "Reassignment needs a window that tapers to zero (Hann or Blackman-Harris)");
                }
                if (reassign_ && canReassign) {
                    ImGui::Indent();
                    if (ImGui::Checkbox("Reassign time", &reassignTime_)) {
                        clearSpectrogramTexture();
                    }
                    if (ImGui::IsItemHovered()) {
                        ImGui::SetTooltip("Also correct each bin's time position (adds ~FFT/2 latency)");
                    }
                    ImGui::Unindent();
                }

                ImGui::SliderFloat("Overlap", &overlapPercent_, 0.0f, 95.0f, "%.0f%%");
                if (ImGui::IsItemHovered()) {
                    ImGui::SetTooltip("Higher overlap = smoother display but more CPU");
                }
            } else {
                bool changed = false;

                const char* resonateLayouts[] = {"Range", "CQT"};
                changed |= ImGui::Combo("Layout", &resonateLayout_, resonateLayouts, 2);

                if (resonateLayout_ == 0) {
                    changed |= ImGui::SliderFloat("Min Freq", &resonateMinFreq_, 20.0f,
                                                  1000.0f, "%.1f Hz");
                    changed |= ImGui::SliderFloat("Max Freq", &resonateMaxFreq_, 1000.0f,
                                                  22050.0f, "%.0f Hz");
                    changed |= ImGui::SliderInt("Bins/Octave", &resonateBinsPerOctave_, 12, 96);

                    if (resonateMaxFreq_ <= resonateMinFreq_) {
                        resonateMaxFreq_ = resonateMinFreq_ + 10.0f;
                        changed = true;
                    }
                } else {
                    changed |= ImGui::SliderFloat("CQT Fmin", &cqtMinFreq_, 16.0f,
                                                  1000.0f, "%.2f Hz");
                    changed |= ImGui::SliderInt("CQT Bins", &cqtNumBins_, 12,
                                                kSpectrogramHeight);
                    changed |= ImGui::SliderInt("CQT Bins/Octave", &cqtBinsPerOctave_,
                                                12, 96);
                }

                changed |= ImGui::SliderInt("Column Hop", &resonateHopSize_, 16, 512,
                                            "%d samples");
                changed |= ImGui::SliderFloat("Time Scale", &resonateTimeScale_, 0.25f, 4.0f,
                                              "%.2f");
                changed |= ImGui::SliderFloat("Output Smooth", &resonateSmoothScale_, 0.25f,
                                              4.0f, "%.2f");
                changed |= ImGui::SliderFloat("Analyzer Gain", &resonateGainDb_, -24.0f, 24.0f,
                                              "%.1f dB");

                if (changed) {
                    configureResonators(true);
                }

                float hopMs = 1000.0f * static_cast<float>(resonateHopSize_) /
                              static_cast<float>(kSampleRate);
                ImGui::Text("Resonators: %d | %.1f-%.0f Hz | Hop: %.2f ms | %s",
                            static_cast<int>(resonateAnalyzer_.size()),
                            resonateAnalyzer_.minFrequency(), resonateAnalyzer_.maxFrequency(),
                            hopMs,
                            ResonateAnalyzer::usesAccelerate() ? "Accelerate" : "Scalar");
            }

            ImGui::PopID();
        }

        // Display Settings
        if (ImGui::CollapsingHeader("Display", ImGuiTreeNodeFlags_DefaultOpen)) {
            ImGui::PushID("display");

            const char* freqScales[] = {"Linear", "Logarithmic", "Mel"};
            ImGui::Combo("Freq Scale", &freqScale_, freqScales, 3);

            ImGui::SliderFloat("dB Floor", &dbFloor_, -120.0f, -20.0f);
            ImGui::SliderFloat("dB Ceiling", &dbCeiling_, -60.0f, 20.0f);

            ImGui::SliderFloat("Contrast", &contrast_, 0.0f, 1.0f);
            if (ImGui::IsItemHovered()) {
                ImGui::SetTooltip("Schlick contrast: 0=low, 0.5=neutral, 1=high");
            }

            // Colormap selection
            const char* colormaps[] = {"Jet", "Hot", "Viridis", "Magma", "Plasma",
                                       "Inferno", "Turbo", "Grayscale", "Spectral", "Parula"};
            if (ImGui::Combo("Colormap", &colormapIdx_, colormaps, 10)) {
                updateColormapTexture();
            }

            ImGui::PopID();
        }

        // Bloom Effect
        if (ImGui::CollapsingHeader("Bloom", ImGuiTreeNodeFlags_DefaultOpen)) {
            ImGui::PushID("bloom");

            ImGui::Checkbox("Enable Bloom", &enableBloom_);

            if (enableBloom_ && bloom_) {
                bool changed = false;
                changed |= ImGui::SliderFloat("Threshold", &bloomConfig_.threshold, 0.0f, 1.0f);
                changed |= ImGui::SliderFloat("Intensity", &bloomConfig_.intensity, 0.0f, 3.0f);
                changed |= ImGui::SliderInt("Blur Passes", &bloomConfig_.blurPasses, 1, 5);
                if (changed) {
                    bloom_->setConfig(bloomConfig_);
                }
            }

            ImGui::PopID();
        }
#endif
    }

private:
    // ─────────────────────────────────────────────────────────────────────────
    // Constants
    // ─────────────────────────────────────────────────────────────────────────
    static constexpr int kSpectrogramWidth = 512;   // Number of time columns
    static constexpr int kSpectrogramHeight = 4096; // Max frequency bins
    static constexpr int kColormapSize = 256;       // Colormap LUT size
    static constexpr int kAudioRingSize = 32768;    // Audio ring buffer size
    static constexpr int kSampleRate = 44100;       // Assumed sample rate

    struct RenderUniforms {
        float scrollOffset;
        float writeColumn;
        float freqScale;
        float contrast;
        float width;
        float height;
        float numBins;
        float analysisMode;
        float minFreq;
        float maxFreq;
        float nyquist;
        float padding;
    };

    // ─────────────────────────────────────────────────────────────────────────
    // Audio Processing
    // ─────────────────────────────────────────────────────────────────────────

    void processAudio(float deltaTime) {
        // Calculate how many samples to generate/process this frame
        int samplesNeeded = static_cast<int>(static_cast<float>(kSampleRate) * deltaTime);
        samplesNeeded = std::min(samplesNeeded, 4096);

        switch (audioSource_) {
            case 0: // Test signal - generated on audio thread via callback
                break;
            case 1: // Audio file
                processAudioFile();
                break;
            case 2: // Microphone
                processMicrophoneInput();
                break;
        }
    }

    void processAudioFile() {
        // Samples are written to ring buffer by audio callback
        // Nothing to do here
    }

    void processMicrophoneInput() {
        // Samples are written to ring buffer by SDL audio callback
        // Nothing to do here
    }

    // ─────────────────────────────────────────────────────────────────────────
    // Analyzer Processing
    // ─────────────────────────────────────────────────────────────────────────

    bool processAnalysis() {
        return (analyzerMode_ == 0) ? processFFT() : processResonate();
    }

    void resetAnalysisCursor() {
        analysisReadPos_ = audioWritePos_.load(std::memory_order_acquire);
        resetReassignment();
    }

    void resizeFFT() {
        size_t n = static_cast<size_t>(fftSize_);
        fft_.resize(n);
        fftInput_.resize(n);
        rawFrame_.resize(n);
        fftOutput_.resize(n / 2 + 1);
        fftOutT_.resize(n / 2 + 1);
        fftOutD_.resize(n / 2 + 1);
        windowFunc_.resize(n);
        windowT_.resize(n);
        windowD_.resize(n);
        magnitudes_.resize(n / 2);
        computeWindow();
        resetReassignment();
    }

    void computeWindow() {
        size_t n = static_cast<size_t>(fftSize_);
        mgfx::computeWindow(windowFunc_.data(), n, static_cast<mgfx::WindowType>(windowType_));

        // Auxiliary windows for reassignment:
        //   windowT_ = (i - centre) * h[i]   (time-ramped, in samples)
        //   windowD_ = dh/di                 (derivative, central difference)
        // Samples outside the window are treated as zero so any step at the
        // edges is included in the derivative.
        float centre = 0.5f * static_cast<float>(fftSize_ - 1);
        for (size_t i = 0; i < n; i++) {
            windowT_[i] = (static_cast<float>(i) - centre) * windowFunc_[i];
            float prev = (i > 0) ? windowFunc_[i - 1] : 0.0f;
            float next = (i + 1 < n) ? windowFunc_[i + 1] : 0.0f;
            windowD_[i] = 0.5f * (next - prev);
        }
    }

    // Reassignment needs a window that tapers to zero at its edges. Rectangular
    // and Hamming both step to zero outside the window, so their derivative
    // window spectra leak and sidelobe energy is moved to the wrong bins.
    bool windowSupportsReassignment() const {
        auto type = static_cast<mgfx::WindowType>(windowType_);
        return type == mgfx::WindowType::Hann || type == mgfx::WindowType::BlackmanHarris;
    }

    bool reassignActive() const {
        return reassign_ && windowSupportsReassignment();
    }

    void resetReassignment() {
        reassignAcc_.clear();
        reassignLookbehind_ = -1;
        reassignFrame_ = 0;
    }

    // Convert FFT bin power |X|² to the 0-1 display range
    float powerToNormalized(float power) const {
        float mag = std::sqrt(power) / static_cast<float>(fftSize_);
        float db = 20.0f * std::log10(std::max(mag, 1e-10f));
        float normalized = (db - dbFloor_) / (dbCeiling_ - dbFloor_);
        return std::clamp(normalized, 0.0f, 1.0f);
    }

    bool processFFT() {
        int hopSize = static_cast<int>(static_cast<float>(fftSize_) * (1.0f - overlapPercent_ / 100.0f));
        hopSize = std::max(hopSize, 64);

        // Check if we have enough samples for an FFT
        size_t writePos = audioWritePos_.load(std::memory_order_acquire);
        size_t readPos = analysisReadPos_;

        // Need fftSize_ samples to read, but only advance by hopSize
        int available = static_cast<int>((writePos - readPos + kAudioRingSize) % kAudioRingSize);
        if (available < fftSize_) return false;

        // Copy raw samples
        for (int i = 0; i < fftSize_; i++) {
            size_t idx = (readPos + static_cast<size_t>(i)) % kAudioRingSize;
            rawFrame_[static_cast<size_t>(i)] = audioRingL_[idx];
        }

        // Advance read position by hop size
        analysisReadPos_ = (readPos + static_cast<size_t>(hopSize)) % kAudioRingSize;

        // Perform FFT with the analysis window
        applyWindowAndFFT(windowFunc_, fftOutput_);

        if (reassignActive()) {
            processReassignedFrame(hopSize);
            return true;
        }

        // Calculate magnitudes in dB
        int numBins = fftSize_ / 2;
        for (int i = 0; i < numBins; i++) {
            magnitudes_[static_cast<size_t>(i)] = powerToNormalized(std::norm(fftOutput_[static_cast<size_t>(i)]));
        }

        // Update spectrogram texture
        updateSpectrogramColumn();
        return true;
    }

    void applyWindowAndFFT(const std::vector<float>& window, std::vector<std::complex<float>>& out) {
        for (size_t i = 0; i < rawFrame_.size(); i++) {
            fftInput_[i] = rawFrame_[i] * window[i];
        }
        fft_.fft(fftInput_.data(), out.data());
    }

    // Time-frequency reassignment: move each bin's power to its estimated
    // instantaneous frequency and group delay, accumulating into a ring of
    // columns. Column (frame - lookbehind) is complete once the current frame
    // has been added, so it is emitted to the texture.
    void processReassignedFrame(int hopSize) {
        applyWindowAndFFT(windowT_, fftOutT_);
        applyWindowAndFFT(windowD_, fftOutD_);

        int numBins = fftSize_ / 2;
        int lookbehind = reassignTime_ ? (fftSize_ / 2 + hopSize - 1) / hopSize + 1 : 0;
        int ringCols = 2 * lookbehind + 1;
        size_t ringSize = static_cast<size_t>(ringCols) * static_cast<size_t>(numBins);
        if (lookbehind != reassignLookbehind_ || reassignAcc_.size() != ringSize) {
            reassignAcc_.assign(ringSize, 0.0f);
            reassignLookbehind_ = lookbehind;
            reassignFrame_ = 0;
        }

        auto slot = [&](int64_t column) -> float* {
            int64_t s = ((column % ringCols) + ringCols) % ringCols;
            return reassignAcc_.data() + static_cast<size_t>(s) * static_cast<size_t>(numBins);
        };

        // Ignore bins well below the display floor: their reassignment
        // estimates are dominated by noise and division by tiny |X|²
        float n = static_cast<float>(fftSize_);
        float minMag = n * std::pow(10.0f, (dbFloor_ - 20.0f) / 20.0f);
        float minPower = minMag * minMag;
        float binsPerRadian = n / (2.0f * static_cast<float>(M_PI));
        float maxShift = 0.5f * n;
        float maxCol = static_cast<float>(std::max(lookbehind - 1, 0));

        for (int k = 0; k < numBins; k++) {
            const std::complex<float>& x = fftOutput_[static_cast<size_t>(k)];
            float power = std::norm(x);
            if (power < minPower) continue;

            // Instantaneous frequency (bins): k - N/(2π) · Im(X_dh · X*) / |X|²
            const std::complex<float>& xd = fftOutD_[static_cast<size_t>(k)];
            float kHat = static_cast<float>(k) - binsPerRadian * (xd * std::conj(x)).imag() / power;
            if (!(kHat >= 0.0f && kHat <= static_cast<float>(numBins - 1))) continue;

            // Group delay (samples from frame centre): Re(X_th · X*) / |X|²
            float colPos = 0.0f;
            if (lookbehind > 0) {
                const std::complex<float>& xt = fftOutT_[static_cast<size_t>(k)];
                float shift = (xt * std::conj(x)).real() / power;
                if (!(std::abs(shift) <= maxShift)) continue;
                colPos = std::clamp(shift / static_cast<float>(hopSize), -maxCol, maxCol);
            }

            // Bilinear splat across neighbouring bins and columns
            float k0f = std::floor(kHat);
            float fk = kHat - k0f;
            size_t k0 = static_cast<size_t>(k0f);
            size_t k1 = std::min(k0 + 1, static_cast<size_t>(numBins - 1));

            float c0f = std::floor(colPos);
            float fc = colPos - c0f;
            int64_t c0 = reassignFrame_ + static_cast<int64_t>(c0f);

            float* col0 = slot(c0);
            col0[k0] += power * (1.0f - fk) * (1.0f - fc);
            col0[k1] += power * fk * (1.0f - fc);
            if (fc > 0.0f) {
                float* col1 = slot(c0 + 1);
                col1[k0] += power * (1.0f - fk) * fc;
                col1[k1] += power * fk * fc;
            }
        }

        // Emit the oldest complete column
        float* done = slot(reassignFrame_ - lookbehind);
        for (int k = 0; k < numBins; k++) {
            magnitudes_[static_cast<size_t>(k)] = powerToNormalized(done[k]);
            done[k] = 0.0f;
        }
        reassignFrame_++;

        updateSpectrogramColumn();
    }

    void configureResonators(bool clearTexture) {
        if (resonateLayout_ == 0) {
            resonateAnalyzer_.configure(static_cast<float>(kSampleRate), resonateMinFreq_,
                                        resonateMaxFreq_, resonateBinsPerOctave_,
                                        resonateTimeScale_, resonateSmoothScale_,
                                        kSpectrogramHeight);
        } else {
            resonateAnalyzer_.configureCqt(static_cast<float>(kSampleRate), cqtMinFreq_,
                                           cqtNumBins_, cqtBinsPerOctave_,
                                           resonateTimeScale_, resonateSmoothScale_,
                                           kSpectrogramHeight,
                                           static_cast<float>(kSampleRate) * 0.5f);
        }

        resonateAnalyzer_.writeMagnitudes(magnitudes_, dbFloor_, dbCeiling_, resonateGainDb_);
        resetAnalysisCursor();

        if (clearTexture) {
            clearSpectrogramTexture();
        }
    }

    bool processResonate() {
        int hopSize = std::clamp(resonateHopSize_, 1, kAudioRingSize / 2);
        size_t writePos = audioWritePos_.load(std::memory_order_acquire);
        size_t readPos = analysisReadPos_;

        int available = static_cast<int>((writePos - readPos + kAudioRingSize) % kAudioRingSize);
        if (available < hopSize) return false;

        for (int i = 0; i < hopSize; ++i) {
            size_t idx = (readPos + static_cast<size_t>(i)) % kAudioRingSize;
            resonateAnalyzer_.processSample(audioRingL_[idx]);
        }

        analysisReadPos_ = (readPos + static_cast<size_t>(hopSize)) % kAudioRingSize;
        resonateAnalyzer_.writeMagnitudes(magnitudes_, dbFloor_, dbCeiling_, resonateGainDb_);
        updateSpectrogramColumn();
        return true;
    }

    // ─────────────────────────────────────────────────────────────────────────
    // Audio File Loading
    // ─────────────────────────────────────────────────────────────────────────

    void loadAudioFile() {
        void* nativeWindow = nullptr;
        SDL_Window* sdlWindow = window_->sdlWindow();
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
        auto pathOpt = dialogs.promptForFile(
            mgfx::dialogs::FileDialogMode::Open,
            "wav;mp3;ogg"
        );

        if (!pathOpt) return;
        std::string path = pathOpt->string();

        if (!audioPlayer_) {
            audioPlayer_ = std::make_unique<mgfx::AudioPlayer>();
        }

        if (audioPlayer_->loadAudio(path)) {
            size_t lastSlash = path.find_last_of("/\\");
            audioFileName_ = (lastSlash != std::string::npos)
                ? path.substr(lastSlash + 1)
                : path;

            audioPlayer_->setSampleCallback(
                [this](const float* samples, size_t frameCount, int channels) {
                    size_t writePos = audioWritePos_.load(std::memory_order_relaxed);

                    for (size_t i = 0; i < frameCount; i++) {
                        size_t idx = (writePos + i) % kAudioRingSize;
                        if (channels == 2) {
                            // Mix stereo to mono for FFT
                            audioRingL_[idx] = (samples[i * 2] + samples[i * 2 + 1]) * 0.5f;
                            audioRingR_[idx] = audioRingL_[idx];
                        } else {
                            audioRingL_[idx] = samples[i];
                            audioRingR_[idx] = samples[i];
                        }
                    }

                    audioWritePos_.store((writePos + frameCount) % kAudioRingSize,
                                         std::memory_order_release);
                }
            );

            audioPlayer_->setLooping(true);
            audioPlayer_->play();
        }
    }

    // ─────────────────────────────────────────────────────────────────────────
    // Microphone Capture
    // ─────────────────────────────────────────────────────────────────────────

    void initMicrophoneCapture() {
        if (micCaptureDevice_) return;

        SDL_AudioSpec spec = {};
        spec.freq = kSampleRate;
        spec.format = SDL_AUDIO_F32;
        spec.channels = 1;

        micCaptureDevice_ = SDL_OpenAudioDevice(SDL_AUDIO_DEVICE_DEFAULT_RECORDING, &spec);
        if (!micCaptureDevice_) {
            SDL_Log("Failed to open microphone: %s", SDL_GetError());
            return;
        }

        micCaptureStream_ = SDL_CreateAudioStream(&spec, &spec);
        if (!micCaptureStream_) {
            SDL_Log("Failed to create audio stream: %s", SDL_GetError());
            SDL_CloseAudioDevice(micCaptureDevice_);
            micCaptureDevice_ = 0;
            return;
        }

        SDL_BindAudioStream(micCaptureDevice_, micCaptureStream_);
        SDL_SetAudioStreamGetCallback(micCaptureStream_, microphoneCallback, this);
    }

    void cleanupMicrophoneCapture() {
        if (micCaptureStream_) {
            SDL_DestroyAudioStream(micCaptureStream_);
            micCaptureStream_ = nullptr;
        }
        if (micCaptureDevice_) {
            SDL_CloseAudioDevice(micCaptureDevice_);
            micCaptureDevice_ = 0;
        }
    }

    static void SDLCALL microphoneCallback(void* userdata, SDL_AudioStream* stream,
                                            int additional_amount, int /*total_amount*/) {
        mgfx::ScopedRealtimeCheck rtsanCheck;
        auto* self = static_cast<Spectrogram*>(userdata);
        if (additional_amount <= 0) return;

        // Static buffer to avoid allocation on audio thread
        static std::array<float, 4096> buffer;

        int frameCount = std::min(additional_amount / static_cast<int>(sizeof(float)), 4096);
        int bytesRead = SDL_GetAudioStreamData(stream, buffer.data(),
                                               frameCount * static_cast<int>(sizeof(float)));
        if (bytesRead <= 0) return;

        int samplesRead = bytesRead / static_cast<int>(sizeof(float));
        size_t writePos = self->audioWritePos_.load(std::memory_order_relaxed);

        for (int i = 0; i < samplesRead; i++) {
            size_t idx = (writePos + static_cast<size_t>(i)) % kAudioRingSize;
            self->audioRingL_[idx] = buffer[static_cast<size_t>(i)];
            self->audioRingR_[idx] = buffer[static_cast<size_t>(i)];
        }

        self->audioWritePos_.store((writePos + static_cast<size_t>(samplesRead)) % kAudioRingSize,
                                   std::memory_order_release);
    }

    // ─────────────────────────────────────────────────────────────────────────
    // Audio Output (pull-based via callback for glitch-free playback)
    // ─────────────────────────────────────────────────────────────────────────

    void initAudioOutput() {
        if (audioOutputDevice_) return;

        SDL_AudioSpec spec = {};
        spec.freq = kSampleRate;
        spec.format = SDL_AUDIO_F32;
        spec.channels = 1;

        audioOutputDevice_ = SDL_OpenAudioDevice(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec);
        if (!audioOutputDevice_) {
            SDL_Log("Failed to open audio output: %s", SDL_GetError());
            return;
        }

        audioOutputStream_ = SDL_CreateAudioStream(&spec, &spec);
        if (!audioOutputStream_) {
            SDL_Log("Failed to create audio output stream: %s", SDL_GetError());
            SDL_CloseAudioDevice(audioOutputDevice_);
            audioOutputDevice_ = 0;
            return;
        }

        SDL_BindAudioStream(audioOutputDevice_, audioOutputStream_);
        // Use pull callback - SDL calls us when it needs samples
        SDL_SetAudioStreamGetCallback(audioOutputStream_, audioOutputCallback, this);
        SDL_ResumeAudioDevice(audioOutputDevice_);
    }

    void cleanupAudioOutput() {
        if (audioOutputStream_) {
            SDL_SetAudioStreamGetCallback(audioOutputStream_, nullptr, nullptr);
            SDL_DestroyAudioStream(audioOutputStream_);
            audioOutputStream_ = nullptr;
        }
        if (audioOutputDevice_) {
            SDL_CloseAudioDevice(audioOutputDevice_);
            audioOutputDevice_ = 0;
        }
    }

    // Called on audio thread when SDL needs samples
    static void SDLCALL audioOutputCallback(void* userdata, SDL_AudioStream* stream,
                                             int additional_amount, int /*total_amount*/) {
        mgfx::ScopedRealtimeCheck rtsanCheck;
        auto* self = static_cast<Spectrogram*>(userdata);
        if (additional_amount <= 0 || self->paused_) return;

        int sampleCount = additional_amount / static_cast<int>(sizeof(float));

        // Static buffer - no allocation on audio thread
        static std::array<float, 4096> buffer;
        sampleCount = std::min(sampleCount, 4096);

        // Generate samples based on current audio source
        if (self->audioSource_ == 0) {
            // Test signal - generate on audio thread
            self->generateTestSignalRT(buffer.data(), sampleCount);
        } else {
            // For file/mic, output silence (they have their own playback)
            std::fill_n(buffer.data(), sampleCount, 0.0f);
        }

        // Apply volume
        if (self->audioOutputEnabled_) {
            for (int i = 0; i < sampleCount; i++) {
                buffer[static_cast<size_t>(i)] *= self->volume_;
            }
        } else {
            std::fill_n(buffer.data(), sampleCount, 0.0f);
        }

        {
            mgfx::ScopedRealtimeDisable suppress;
            SDL_PutAudioStreamData(stream, buffer.data(), sampleCount * static_cast<int>(sizeof(float)));
        }
    }

    // Real-time safe test signal generation (called from audio thread)
    void generateTestSignalRT(float* output, int numSamples) {
        for (int i = 0; i < numSamples; i++) {
            float sample = 0.0f;

            switch (testSignalType_) {
                case 0: { // Sine sweep (cyclic)
                    // Clamp frequency to current range (in case UI changed)
                    if (sweepFreq_ < sweepMinFreq_ || sweepFreq_ > sweepMaxFreq_) {
                        sweepFreq_ = sweepMinFreq_;
                    }
                    sweepPhase_ += 2.0 * M_PI * static_cast<double>(sweepFreq_) / static_cast<double>(kSampleRate);
                    sample = static_cast<float>(std::sin(sweepPhase_));
                    sweepFreq_ += sweepSpeed_ / static_cast<float>(kSampleRate);
                    if (sweepFreq_ > sweepMaxFreq_) sweepFreq_ = sweepMinFreq_;
                    break;
                }
                case 1: // White noise
                    sample = (static_cast<float>(rand()) / static_cast<float>(RAND_MAX)) * 2.0f - 1.0f;
                    break;
                case 2: { // Pink noise
                    float white = (static_cast<float>(rand()) / static_cast<float>(RAND_MAX)) * 2.0f - 1.0f;
                    pinkB0_ = 0.99886f * pinkB0_ + white * 0.0555179f;
                    pinkB1_ = 0.99332f * pinkB1_ + white * 0.0750759f;
                    pinkB2_ = 0.96900f * pinkB2_ + white * 0.1538520f;
                    pinkB3_ = 0.86650f * pinkB3_ + white * 0.3104856f;
                    pinkB4_ = 0.55000f * pinkB4_ + white * 0.5329522f;
                    pinkB5_ = -0.7616f * pinkB5_ - white * 0.0168980f;
                    sample = (pinkB0_ + pinkB1_ + pinkB2_ + pinkB3_ + pinkB4_ + pinkB5_ + white * 0.5362f) * 0.11f;
                    break;
                }
                case 3: { // Chirp
                    double chirpFreq = 100.0 + (signalPhase_ * static_cast<double>(chirpRate_));
                    if (chirpFreq > 15000.0) {
                        signalPhase_ = 0.0;
                        chirpFreq = 100.0;
                    }
                    sample = static_cast<float>(std::sin(2.0 * M_PI * chirpFreq * signalPhase_ / static_cast<double>(kSampleRate)));
                    break;
                }
                case 4: { // Multi-tone
                    double sum = 0.0;
                    for (int t = 0; t < numTones_; t++) {
                        double freq = static_cast<double>(toneBaseFreq_) * static_cast<double>(t + 1);
                        sum += std::sin(2.0 * M_PI * freq * signalPhase_ / static_cast<double>(kSampleRate));
                    }
                    sample = static_cast<float>(sum / static_cast<double>(numTones_));
                    break;
                }
                case 5: { // Square wave
                    double phase = std::fmod(signalPhase_ * static_cast<double>(squareFreq_) / static_cast<double>(kSampleRate), 1.0);
                    sample = phase < 0.5 ? 0.8f : -0.8f;
                    break;
                }
            }

            signalPhase_ += 1.0;
            output[i] = sample;

            // Write to ring buffer for FFT
            size_t writePos = audioWritePos_.load(std::memory_order_relaxed);
            audioRingL_[writePos % kAudioRingSize] = sample;
            audioRingR_[writePos % kAudioRingSize] = sample;
            audioWritePos_.store((writePos + 1) % kAudioRingSize, std::memory_order_release);
        }
    }

    // ─────────────────────────────────────────────────────────────────────────
    // Spectrogram Texture
    // ─────────────────────────────────────────────────────────────────────────

    void createSpectrogramTexture() {
        WGPUDevice device = ctx_.device();

        // Create spectrogram texture (R16Float for magnitude values)
        WGPUTextureDescriptor texDesc = {};
        texDesc.size = {kSpectrogramWidth, kSpectrogramHeight, 1};
        texDesc.mipLevelCount = 1;
        texDesc.sampleCount = 1;
        texDesc.dimension = WGPUTextureDimension_2D;
        texDesc.format = WGPUTextureFormat_R16Float;
        texDesc.usage = WGPUTextureUsage_TextureBinding | WGPUTextureUsage_CopyDst;

        spectrogramTexture_ = wgpuDeviceCreateTexture(device, &texDesc);

        WGPUTextureViewDescriptor viewDesc = {};
        viewDesc.format = WGPUTextureFormat_R16Float;
        viewDesc.dimension = WGPUTextureViewDimension_2D;
        viewDesc.mipLevelCount = 1;
        viewDesc.arrayLayerCount = 1;

        spectrogramView_ = wgpuTextureCreateView(spectrogramTexture_, &viewDesc);

        // Create sampler
        WGPUSamplerDescriptor samplerDesc = {};
        samplerDesc.addressModeU = WGPUAddressMode_Repeat;  // For horizontal scrolling
        samplerDesc.addressModeV = WGPUAddressMode_ClampToEdge;
        samplerDesc.magFilter = WGPUFilterMode_Linear;
        samplerDesc.minFilter = WGPUFilterMode_Linear;
        samplerDesc.maxAnisotropy = 1;

        spectrogramSampler_ = wgpuDeviceCreateSampler(device, &samplerDesc);

        clearSpectrogramTexture();
    }

    void clearSpectrogramTexture() {
        if (!spectrogramTexture_) return;

        std::vector<uint16_t> zeros(kSpectrogramWidth * kSpectrogramHeight, 0);
        WGPUTexelCopyBufferLayout layout = {};
        layout.bytesPerRow = kSpectrogramWidth * sizeof(uint16_t);
        layout.rowsPerImage = kSpectrogramHeight;

        WGPUTexelCopyTextureInfo dest = {};
        dest.texture = spectrogramTexture_;

        WGPUExtent3D extent = {kSpectrogramWidth, kSpectrogramHeight, 1};
        wgpuQueueWriteTexture(ctx_.queue(), &dest,
                              zeros.data(), zeros.size() * sizeof(uint16_t),
                              &layout, &extent);
        writeColumn_ = 0;
        resetReassignment();
    }

    void releaseSpectrogramTexture() {
        if (spectrogramSampler_) { wgpuSamplerRelease(spectrogramSampler_); spectrogramSampler_ = nullptr; }
        if (spectrogramView_) { wgpuTextureViewRelease(spectrogramView_); spectrogramView_ = nullptr; }
        if (spectrogramTexture_) { wgpuTextureRelease(spectrogramTexture_); spectrogramTexture_ = nullptr; }
    }

    void updateSpectrogramColumn() {
        // Write current analyzer magnitudes to the current column.
        int numBins = std::min(static_cast<int>(magnitudes_.size()), kSpectrogramHeight);

        // Convert to half-float (simple approximation)
        std::fill(columnData_.begin(), columnData_.end(), static_cast<uint16_t>(0));
        for (int i = 0; i < numBins; i++) {
            // Convert float to half-float (IEEE 754 binary16)
            float value = magnitudes_[static_cast<size_t>(i)];
            columnData_[static_cast<size_t>(i)] = floatToHalf(value);
        }

        // Write single column to texture
        WGPUTexelCopyBufferLayout layout = {};
        layout.bytesPerRow = sizeof(uint16_t);
        layout.rowsPerImage = kSpectrogramHeight;

        WGPUExtent3D extent = {1, static_cast<uint32_t>(kSpectrogramHeight), 1};
        WGPUTexelCopyTextureInfo dest = {};
        dest.texture = spectrogramTexture_;
        dest.origin = {static_cast<uint32_t>(writeColumn_), 0, 0};

        wgpuQueueWriteTexture(ctx_.queue(), &dest,
                              columnData_.data(), columnData_.size() * sizeof(uint16_t),
                              &layout, &extent);

        // Advance column
        writeColumn_ = (writeColumn_ + 1) % kSpectrogramWidth;
    }

    static uint16_t floatToHalf(float value) {
        // Simple float to half conversion
        uint32_t f = *reinterpret_cast<uint32_t*>(&value);
        uint32_t sign = (f >> 16) & 0x8000;
        int32_t exponent = ((f >> 23) & 0xFF) - 127 + 15;
        uint32_t mantissa = f & 0x7FFFFF;

        if (exponent <= 0) {
            return static_cast<uint16_t>(sign);
        } else if (exponent >= 31) {
            return static_cast<uint16_t>(sign | 0x7C00);
        }

        return static_cast<uint16_t>(sign | (static_cast<uint32_t>(exponent) << 10) | (mantissa >> 13));
    }

    // ─────────────────────────────────────────────────────────────────────────
    // Colormap Texture
    // ─────────────────────────────────────────────────────────────────────────

    void createColormapTexture() {
        WGPUDevice device = ctx_.device();

        WGPUTextureDescriptor texDesc = {};
        texDesc.size = {kColormapSize, 1, 1};
        texDesc.mipLevelCount = 1;
        texDesc.sampleCount = 1;
        texDesc.dimension = WGPUTextureDimension_2D;
        texDesc.format = WGPUTextureFormat_RGBA8Unorm;
        texDesc.usage = WGPUTextureUsage_TextureBinding | WGPUTextureUsage_CopyDst;

        colormapTexture_ = wgpuDeviceCreateTexture(device, &texDesc);

        WGPUTextureViewDescriptor viewDesc = {};
        viewDesc.format = WGPUTextureFormat_RGBA8Unorm;
        viewDesc.dimension = WGPUTextureViewDimension_2D;
        viewDesc.mipLevelCount = 1;
        viewDesc.arrayLayerCount = 1;

        colormapView_ = wgpuTextureCreateView(colormapTexture_, &viewDesc);

        WGPUSamplerDescriptor samplerDesc = {};
        samplerDesc.addressModeU = WGPUAddressMode_ClampToEdge;
        samplerDesc.addressModeV = WGPUAddressMode_ClampToEdge;
        samplerDesc.magFilter = WGPUFilterMode_Linear;
        samplerDesc.minFilter = WGPUFilterMode_Linear;
        samplerDesc.maxAnisotropy = 1;

        colormapSampler_ = wgpuDeviceCreateSampler(device, &samplerDesc);

        updateColormapTexture();
    }

    void releaseColormapTexture() {
        if (colormapSampler_) { wgpuSamplerRelease(colormapSampler_); colormapSampler_ = nullptr; }
        if (colormapView_) { wgpuTextureViewRelease(colormapView_); colormapView_ = nullptr; }
        if (colormapTexture_) { wgpuTextureRelease(colormapTexture_); colormapTexture_ = nullptr; }
    }

    void updateColormapTexture() {
        std::vector<uint8_t> colormapData(kColormapSize * 4);

        // Generate colormap LUT
        for (int i = 0; i < kColormapSize; i++) {
            float t = static_cast<float>(i) / static_cast<float>(kColormapSize - 1);
            float r, g, b;
            getColormapColor(t, r, g, b);

            colormapData[static_cast<size_t>(i * 4 + 0)] = static_cast<uint8_t>(r * 255.0f);
            colormapData[static_cast<size_t>(i * 4 + 1)] = static_cast<uint8_t>(g * 255.0f);
            colormapData[static_cast<size_t>(i * 4 + 2)] = static_cast<uint8_t>(b * 255.0f);
            colormapData[static_cast<size_t>(i * 4 + 3)] = 255;
        }

        WGPUTexelCopyBufferLayout layout = {};
        layout.bytesPerRow = kColormapSize * 4;
        layout.rowsPerImage = 1;

        WGPUTexelCopyTextureInfo dest = {};
        dest.texture = colormapTexture_;

        WGPUExtent3D extent = {kColormapSize, 1, 1};
        wgpuQueueWriteTexture(ctx_.queue(), &dest,
                              colormapData.data(), colormapData.size(),
                              &layout, &extent);
    }

    void getColormapColor(float t, float& r, float& g, float& b) {
        // Use colormap-shaders library for some, custom for others
        t = std::clamp(t, 0.0f, 1.0f);

        switch (colormapIdx_) {
            case 0: { // Jet (using colormap-shaders)
                colormap::MATLAB::Jet jet;
                auto c = jet.getColor(t);
                r = static_cast<float>(c.r);
                g = static_cast<float>(c.g);
                b = static_cast<float>(c.b);
                break;
            }
            case 1: { // Hot
                colormap::MATLAB::Hot hot;
                auto c = hot.getColor(t);
                r = static_cast<float>(c.r);
                g = static_cast<float>(c.g);
                b = static_cast<float>(c.b);
                break;
            }
            case 2: // Viridis (matplotlib style, hardcoded)
                viridis(t, r, g, b);
                break;
            case 3: // Magma
                magma(t, r, g, b);
                break;
            case 4: // Plasma
                plasma(t, r, g, b);
                break;
            case 5: // Inferno
                inferno(t, r, g, b);
                break;
            case 6: // Turbo
                turbo(t, r, g, b);
                break;
            case 7: // Grayscale
                r = g = b = t;
                break;
            case 8: { // Spectral
                colormap::IDL::CBSpectral spectral;
                auto c = spectral.getColor(t);
                r = static_cast<float>(c.r);
                g = static_cast<float>(c.g);
                b = static_cast<float>(c.b);
                break;
            }
            case 9: { // Parula
                colormap::MATLAB::Parula parula;
                auto c = parula.getColor(t);
                r = static_cast<float>(c.r);
                g = static_cast<float>(c.g);
                b = static_cast<float>(c.b);
                break;
            }
            default:
                r = g = b = t;
                break;
        }
    }

    // Matplotlib perceptually uniform colormaps (approximated)
    static void viridis(float t, float& r, float& g, float& b) {
        // Approximation of matplotlib viridis
        const float c0[3] = {0.267004f, 0.004874f, 0.329415f};
        const float c1[3] = {0.282327f, 0.140926f, 0.457517f};
        const float c2[3] = {0.253935f, 0.265254f, 0.529983f};
        const float c3[3] = {0.206756f, 0.371758f, 0.553117f};
        const float c4[3] = {0.163625f, 0.471133f, 0.558148f};
        const float c5[3] = {0.127568f, 0.566949f, 0.550556f};
        const float c6[3] = {0.134692f, 0.658636f, 0.517649f};
        const float c7[3] = {0.266941f, 0.748751f, 0.440573f};
        const float c8[3] = {0.477504f, 0.821444f, 0.318195f};
        const float c9[3] = {0.741388f, 0.873449f, 0.149561f};
        const float c10[3] = {0.993248f, 0.906157f, 0.143936f};

        const float* colors[] = {c0, c1, c2, c3, c4, c5, c6, c7, c8, c9, c10};
        interpolateColormap(t, colors, 11, r, g, b);
    }

    static void magma(float t, float& r, float& g, float& b) {
        const float c0[3] = {0.001462f, 0.000466f, 0.013866f};
        const float c1[3] = {0.078815f, 0.054184f, 0.211667f};
        const float c2[3] = {0.232077f, 0.059889f, 0.437695f};
        const float c3[3] = {0.390384f, 0.100379f, 0.501864f};
        const float c4[3] = {0.550287f, 0.161158f, 0.505719f};
        const float c5[3] = {0.716387f, 0.214982f, 0.474625f};
        const float c6[3] = {0.868793f, 0.287728f, 0.409303f};
        const float c7[3] = {0.967671f, 0.439703f, 0.359630f};
        const float c8[3] = {0.994738f, 0.624350f, 0.427397f};
        const float c9[3] = {0.996369f, 0.809579f, 0.583070f};
        const float c10[3] = {0.987053f, 0.991438f, 0.749504f};

        const float* colors[] = {c0, c1, c2, c3, c4, c5, c6, c7, c8, c9, c10};
        interpolateColormap(t, colors, 11, r, g, b);
    }

    static void plasma(float t, float& r, float& g, float& b) {
        const float c0[3] = {0.050383f, 0.029803f, 0.527975f};
        const float c1[3] = {0.254627f, 0.013882f, 0.615419f};
        const float c2[3] = {0.417642f, 0.000564f, 0.658390f};
        const float c3[3] = {0.562738f, 0.051545f, 0.641509f};
        const float c4[3] = {0.692840f, 0.165141f, 0.564522f};
        const float c5[3] = {0.798216f, 0.280197f, 0.469538f};
        const float c6[3] = {0.881443f, 0.392529f, 0.383229f};
        const float c7[3] = {0.949217f, 0.517763f, 0.295662f};
        const float c8[3] = {0.988260f, 0.652325f, 0.211364f};
        const float c9[3] = {0.988648f, 0.809579f, 0.145357f};
        const float c10[3] = {0.940015f, 0.975158f, 0.131326f};

        const float* colors[] = {c0, c1, c2, c3, c4, c5, c6, c7, c8, c9, c10};
        interpolateColormap(t, colors, 11, r, g, b);
    }

    static void inferno(float t, float& r, float& g, float& b) {
        const float c0[3] = {0.001462f, 0.000466f, 0.013866f};
        const float c1[3] = {0.087411f, 0.044556f, 0.224813f};
        const float c2[3] = {0.258234f, 0.038571f, 0.406152f};
        const float c3[3] = {0.416331f, 0.090834f, 0.432943f};
        const float c4[3] = {0.578304f, 0.148039f, 0.404411f};
        const float c5[3] = {0.735683f, 0.215906f, 0.330245f};
        const float c6[3] = {0.865006f, 0.316822f, 0.226055f};
        const float c7[3] = {0.954506f, 0.468744f, 0.099874f};
        const float c8[3] = {0.988362f, 0.645643f, 0.039050f};
        const float c9[3] = {0.961293f, 0.851063f, 0.147886f};
        const float c10[3] = {0.988362f, 0.998364f, 0.644924f};

        const float* colors[] = {c0, c1, c2, c3, c4, c5, c6, c7, c8, c9, c10};
        interpolateColormap(t, colors, 11, r, g, b);
    }

    static void turbo(float t, float& r, float& g, float& b) {
        // Google AI turbo colormap approximation
        const float c0[3] = {0.18995f, 0.07176f, 0.23217f};
        const float c1[3] = {0.25107f, 0.25237f, 0.63374f};
        const float c2[3] = {0.27628f, 0.42118f, 0.87089f};
        const float c3[3] = {0.22211f, 0.58416f, 0.93959f};
        const float c4[3] = {0.13602f, 0.73617f, 0.85066f};
        const float c5[3] = {0.17692f, 0.86356f, 0.65091f};
        const float c6[3] = {0.38292f, 0.94714f, 0.42941f};
        const float c7[3] = {0.62517f, 0.98438f, 0.22796f};
        const float c8[3] = {0.84773f, 0.95835f, 0.10979f};
        const float c9[3] = {0.98102f, 0.81952f, 0.08979f};
        const float c10[3] = {0.99324f, 0.56015f, 0.14986f};
        const float c11[3] = {0.91034f, 0.31497f, 0.20239f};
        const float c12[3] = {0.74617f, 0.12014f, 0.20723f};

        const float* colors[] = {c0, c1, c2, c3, c4, c5, c6, c7, c8, c9, c10, c11, c12};
        interpolateColormap(t, colors, 13, r, g, b);
    }

    static void interpolateColormap(float t, const float* const* colors, int numColors,
                                    float& r, float& g, float& b) {
        float idx = t * static_cast<float>(numColors - 1);
        int i0 = static_cast<int>(idx);
        int i1 = std::min(i0 + 1, numColors - 1);
        float frac = idx - static_cast<float>(i0);

        r = colors[i0][0] + frac * (colors[i1][0] - colors[i0][0]);
        g = colors[i0][1] + frac * (colors[i1][1] - colors[i0][1]);
        b = colors[i0][2] + frac * (colors[i1][2] - colors[i0][2]);
    }

    // ─────────────────────────────────────────────────────────────────────────
    // Render Pipeline
    // ─────────────────────────────────────────────────────────────────────────

    void createRenderPipeline() {
        WGPUDevice device = ctx_.device();

        // WGSL shader for spectrogram rendering
        const char* shaderSource = R"(
struct Uniforms {
    scrollOffset: f32,
    writeColumn: f32,
    freqScale: f32,
    contrast: f32,
    width: f32,
    height: f32,
    numBins: f32,
    analysisMode: f32,
    minFreq: f32,
    maxFreq: f32,
    nyquist: f32,
    padding: f32,
}

@group(0) @binding(0) var<uniform> uniforms: Uniforms;
@group(0) @binding(1) var spectrogramTex: texture_2d<f32>;
@group(0) @binding(2) var spectrogramSamp: sampler;
@group(0) @binding(3) var colormapTex: texture_2d<f32>;
@group(0) @binding(4) var colormapSamp: sampler;

struct VertexOutput {
    @builtin(position) position: vec4f,
    @location(0) uv: vec2f,
}

@vertex
fn vs_main(@builtin(vertex_index) vertexIndex: u32) -> VertexOutput {
    var positions = array<vec2f, 6>(
        vec2f(-1.0, -1.0), vec2f(1.0, -1.0), vec2f(1.0, 1.0),
        vec2f(-1.0, -1.0), vec2f(1.0, 1.0), vec2f(-1.0, 1.0)
    );
    var uvs = array<vec2f, 6>(
        vec2f(0.0, 0.0), vec2f(1.0, 0.0), vec2f(1.0, 1.0),
        vec2f(0.0, 0.0), vec2f(1.0, 1.0), vec2f(0.0, 1.0)
    );

    var out: VertexOutput;
    out.position = vec4f(positions[vertexIndex], 0.0, 1.0);
    out.uv = uvs[vertexIndex];
    return out;
}

fn linToLog(y: f32) -> f32 {
    let logMin = log2(uniforms.minFreq);
    let logMax = log2(uniforms.maxFreq);
    let logFreq = logMin + y * (logMax - logMin);
    return pow(2.0, logFreq);
}

fn log10_approx(x: f32) -> f32 {
    // log10(x) = log2(x) / log2(10) = log2(x) * 0.30103
    return log2(x) * 0.30102999566;
}

fn pow10(x: f32) -> f32 {
    // 10^x = 2^(x * log2(10)) = 2^(x * 3.32193)
    return pow(2.0, x * 3.32192809489);
}

fn linToMel(y: f32) -> f32 {
    let melMin = 2595.0 * log10_approx(1.0 + uniforms.minFreq / 700.0);
    let melMax = 2595.0 * log10_approx(1.0 + uniforms.maxFreq / 700.0);
    let mel = melMin + y * (melMax - melMin);
    return 700.0 * (pow10(mel / 2595.0) - 1.0);
}

fn frequencyForY(y: f32) -> f32 {
    if (uniforms.freqScale > 0.5 && uniforms.freqScale < 1.5) {
        return linToLog(y);
    } else if (uniforms.freqScale > 1.5) {
        return linToMel(y);
    }

    return uniforms.minFreq + y * (uniforms.maxFreq - uniforms.minFreq);
}

fn frequencyToTextureV(freq: f32, maxV: f32) -> f32 {
    if (uniforms.analysisMode > 0.5) {
        let safeFreq = clamp(freq, uniforms.minFreq, uniforms.maxFreq);
        let denom = max(log2(uniforms.maxFreq / uniforms.minFreq), 0.0001);
        return (log2(safeFreq / uniforms.minFreq) / denom) * maxV;
    }

    return ((freq - uniforms.minFreq) / (uniforms.maxFreq - uniforms.minFreq)) * maxV;
}

// Schlick contrast curve
// contrast: 0 = low contrast, 0.5 = neutral, 1 = high contrast
fn schlickContrast(x: f32, contrast: f32) -> f32 {
    // Map contrast 0-1 to k parameter: high contrast = low k
    // k = 1 is neutral, k < 1 increases contrast, k > 1 decreases
    let k = 1.0 - contrast * 0.95;  // Range: 0.05 to 1.0

    // Schlick bias applied as S-curve for contrast
    if (x < 0.5) {
        let t = 2.0 * x;
        return 0.5 * t / (t + k * (1.0 - t));
    } else {
        let t = 2.0 * (1.0 - x);
        return 1.0 - 0.5 * t / (t + k * (1.0 - t));
    }
}

@fragment
fn fs_main(in: VertexOutput) -> @location(0) vec4f {
    // Calculate texture coordinates with scrolling
    var u = in.uv.x + uniforms.scrollOffset;
    if (u >= 1.0) { u -= 1.0; }

    // Apply frequency scaling to v coordinate.
    // Scale factor to map to valid texture region (numBins out of 4096 rows)
    let maxV = uniforms.numBins / 4096.0;
    let freq = frequencyForY(in.uv.y);
    var v = frequencyToTextureV(freq, maxV);

    // Clamp v to valid bin range
    v = clamp(v, 0.0, maxV);

    // Sample magnitude from spectrogram texture
    var magnitude = textureSample(spectrogramTex, spectrogramSamp, vec2f(u, v)).r;

    // Apply Schlick contrast
    magnitude = schlickContrast(magnitude, uniforms.contrast);

    // Look up color from colormap
    let color = textureSample(colormapTex, colormapSamp, vec2f(magnitude, 0.5));

    return color;
}
)";

        WGPUShaderSourceWGSL wgslSource = {};
        wgslSource.chain.sType = WGPUSType_ShaderSourceWGSL;
        wgslSource.code = toStringView(shaderSource);

        WGPUShaderModuleDescriptor shaderDesc = {};
        shaderDesc.nextInChain = &wgslSource.chain;
        renderShader_ = wgpuDeviceCreateShaderModule(device, &shaderDesc);

        // Uniform buffer
        WGPUBufferDescriptor ubDesc = {};
        ubDesc.size = sizeof(RenderUniforms);
        ubDesc.usage = WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst;
        uniformBuffer_ = wgpuDeviceCreateBuffer(device, &ubDesc);

        // Bind group layout
        WGPUBindGroupLayoutEntry entries[5] = {};

        // Uniforms
        entries[0].binding = 0;
        entries[0].visibility = WGPUShaderStage_Vertex | WGPUShaderStage_Fragment;
        entries[0].buffer.type = WGPUBufferBindingType_Uniform;

        // Spectrogram texture
        entries[1].binding = 1;
        entries[1].visibility = WGPUShaderStage_Fragment;
        entries[1].texture.sampleType = WGPUTextureSampleType_Float;
        entries[1].texture.viewDimension = WGPUTextureViewDimension_2D;

        // Spectrogram sampler
        entries[2].binding = 2;
        entries[2].visibility = WGPUShaderStage_Fragment;
        entries[2].sampler.type = WGPUSamplerBindingType_Filtering;

        // Colormap texture
        entries[3].binding = 3;
        entries[3].visibility = WGPUShaderStage_Fragment;
        entries[3].texture.sampleType = WGPUTextureSampleType_Float;
        entries[3].texture.viewDimension = WGPUTextureViewDimension_2D;

        // Colormap sampler
        entries[4].binding = 4;
        entries[4].visibility = WGPUShaderStage_Fragment;
        entries[4].sampler.type = WGPUSamplerBindingType_Filtering;

        WGPUBindGroupLayoutDescriptor layoutDesc = {};
        layoutDesc.entryCount = 5;
        layoutDesc.entries = entries;
        bindGroupLayout_ = wgpuDeviceCreateBindGroupLayout(device, &layoutDesc);

        WGPUPipelineLayoutDescriptor plDesc = {};
        plDesc.bindGroupLayoutCount = 1;
        plDesc.bindGroupLayouts = &bindGroupLayout_;
        WGPUPipelineLayout pipelineLayout = wgpuDeviceCreatePipelineLayout(device, &plDesc);

        // Create pipelines for different output formats
        createPipelineForFormat(pipelineLayout, window_->surfaceFormat(), &renderPipeline_);
        createPipelineForFormat(pipelineLayout, mgfx::BloomEffect::kHDRFormat, &renderPipelineHDR_);

        wgpuPipelineLayoutRelease(pipelineLayout);

        // Create bind group
        createBindGroup();
    }

    void createPipelineForFormat(WGPUPipelineLayout layout, WGPUTextureFormat format,
                                  WGPURenderPipeline* outPipeline) {
        WGPUDevice device = ctx_.device();

        WGPUColorTargetState colorTarget = {};
        colorTarget.format = format;
        colorTarget.writeMask = WGPUColorWriteMask_All;

        WGPUFragmentState fragment = {};
        fragment.module = renderShader_;
        fragment.entryPoint = toStringView("fs_main");
        fragment.targetCount = 1;
        fragment.targets = &colorTarget;

        WGPURenderPipelineDescriptor pipelineDesc = {};
        pipelineDesc.layout = layout;
        pipelineDesc.vertex.module = renderShader_;
        pipelineDesc.vertex.entryPoint = toStringView("vs_main");
        pipelineDesc.primitive.topology = WGPUPrimitiveTopology_TriangleList;
        pipelineDesc.multisample.count = 1;
        pipelineDesc.multisample.mask = ~0u;
        pipelineDesc.fragment = &fragment;

        // Add depth stencil if HDR format (bloom needs it)
        WGPUDepthStencilState depthState = {};
        if (format == mgfx::BloomEffect::kHDRFormat) {
            depthState.format = WGPUTextureFormat_Depth24Plus;
            depthState.depthWriteEnabled = WGPUOptionalBool_False;
            depthState.depthCompare = WGPUCompareFunction_Always;
            pipelineDesc.depthStencil = &depthState;
        }

        *outPipeline = wgpuDeviceCreateRenderPipeline(device, &pipelineDesc);
    }

    void createBindGroup() {
        WGPUDevice device = ctx_.device();

        WGPUBindGroupEntry entries[5] = {};

        entries[0].binding = 0;
        entries[0].buffer = uniformBuffer_;
        entries[0].size = sizeof(RenderUniforms);

        entries[1].binding = 1;
        entries[1].textureView = spectrogramView_;

        entries[2].binding = 2;
        entries[2].sampler = spectrogramSampler_;

        entries[3].binding = 3;
        entries[3].textureView = colormapView_;

        entries[4].binding = 4;
        entries[4].sampler = colormapSampler_;

        WGPUBindGroupDescriptor bgDesc = {};
        bgDesc.layout = bindGroupLayout_;
        bgDesc.entryCount = 5;
        bgDesc.entries = entries;
        bindGroup_ = wgpuDeviceCreateBindGroup(device, &bgDesc);
    }

    void releaseRenderPipeline() {
        if (bindGroup_) { wgpuBindGroupRelease(bindGroup_); bindGroup_ = nullptr; }
        if (bindGroupLayout_) { wgpuBindGroupLayoutRelease(bindGroupLayout_); bindGroupLayout_ = nullptr; }
        if (renderPipeline_) { wgpuRenderPipelineRelease(renderPipeline_); renderPipeline_ = nullptr; }
        if (renderPipelineHDR_) { wgpuRenderPipelineRelease(renderPipelineHDR_); renderPipelineHDR_ = nullptr; }
        if (uniformBuffer_) { wgpuBufferRelease(uniformBuffer_); uniformBuffer_ = nullptr; }
        if (renderShader_) { wgpuShaderModuleRelease(renderShader_); renderShader_ = nullptr; }
    }

    void renderSpectrogram(WGPURenderPassEncoder encoder, WGPUTextureFormat format) {
        // Update uniforms
        RenderUniforms uniforms = {};

        uniforms.scrollOffset = static_cast<float>(writeColumn_) / static_cast<float>(kSpectrogramWidth);
        uniforms.writeColumn = static_cast<float>(writeColumn_);
        uniforms.freqScale = static_cast<float>(freqScale_);
        uniforms.contrast = contrast_;
        uniforms.width = static_cast<float>(window_->pixelWidth());
        uniforms.height = static_cast<float>(window_->pixelHeight());
        uniforms.numBins = static_cast<float>(activeBinCount());
        uniforms.analysisMode = static_cast<float>(analyzerMode_);
        uniforms.minFreq = (analyzerMode_ == 1) ? resonateAnalyzer_.minFrequency() : 20.0f;
        uniforms.maxFreq = (analyzerMode_ == 1) ? resonateAnalyzer_.maxFrequency() : 20000.0f;
        uniforms.nyquist = static_cast<float>(kSampleRate) * 0.5f;

        wgpuQueueWriteBuffer(ctx_.queue(), uniformBuffer_, 0, &uniforms, sizeof(uniforms));

        // Select pipeline based on format
        WGPURenderPipeline pipeline = (format == mgfx::BloomEffect::kHDRFormat)
            ? renderPipelineHDR_ : renderPipeline_;

        wgpuRenderPassEncoderSetPipeline(encoder, pipeline);
        wgpuRenderPassEncoderSetBindGroup(encoder, 0, bindGroup_, 0, nullptr);
        wgpuRenderPassEncoderDraw(encoder, 6, 1, 0, 0);
    }

    size_t activeBinCount() const {
        return (analyzerMode_ == 0)
            ? static_cast<size_t>(fftSize_ / 2)
            : resonateAnalyzer_.size();
    }

    // ─────────────────────────────────────────────────────────────────────────
    // Member Variables
    // ─────────────────────────────────────────────────────────────────────────

    // Context
    mgfx::Context& ctx_;
    mgfx::Window* window_;

    // Time
    float time_ = 0.0f;

    // Audio source
    int audioSource_ = 0;  // 0=test, 1=file, 2=mic
    std::unique_ptr<mgfx::AudioPlayer> audioPlayer_;
    std::string audioFileName_;

    // Microphone capture
    SDL_AudioDeviceID micCaptureDevice_ = 0;
    SDL_AudioStream* micCaptureStream_ = nullptr;

    // Audio output
    SDL_AudioDeviceID audioOutputDevice_ = 0;
    SDL_AudioStream* audioOutputStream_ = nullptr;
    float volume_ = 0.5f;
    bool audioOutputEnabled_ = true;

    // Audio ring buffer (lock-free)
    std::array<float, kAudioRingSize> audioRingL_{};
    std::array<float, kAudioRingSize> audioRingR_{};
    std::atomic<size_t> audioWritePos_{0};
    size_t analysisReadPos_ = 0;

    // Test signal generation
    int testSignalType_ = 0;
    double signalPhase_ = 0.0;
    double sweepPhase_ = 0.0;  // Accumulated phase for sweep (continuous)
    float sweepFreq_ = 20.0f;
    float sweepMinFreq_ = 20.0f;
    float sweepMaxFreq_ = 20000.0f;
    float sweepSpeed_ = 2000.0f;  // Hz/s
    float chirpRate_ = 0.5f;
    float toneBaseFreq_ = 200.0f;  // Base frequency for multi-tone
    int numTones_ = 5;
    float squareFreq_ = 440.0f;  // Square wave frequency

    // Pink noise state
    float pinkB0_ = 0.0f, pinkB1_ = 0.0f, pinkB2_ = 0.0f;
    float pinkB3_ = 0.0f, pinkB4_ = 0.0f, pinkB5_ = 0.0f;

    // FFT
    signalsmith::linear::Pow2RealFFT<float> fft_{2048};
    std::vector<float> fftInput_;
    std::vector<std::complex<float>> fftOutput_;
    std::vector<float> windowFunc_;
    std::vector<float> magnitudes_;
    std::vector<float> rawFrame_;

    // Reassignment (time-ramped / derivative window FFTs + column accumulator)
    std::vector<float> windowT_;
    std::vector<float> windowD_;
    std::vector<std::complex<float>> fftOutT_;
    std::vector<std::complex<float>> fftOutD_;
    std::vector<float> reassignAcc_;
    int reassignLookbehind_ = -1;
    int64_t reassignFrame_ = 0;
    bool reassign_ = false;
    bool reassignTime_ = true;
    std::vector<uint16_t> columnData_;

    int fftSize_ = 2048;
    int windowType_ = 1;  // Hann
    float overlapPercent_ = 75.0f;

    // Resonate
    ResonateAnalyzer resonateAnalyzer_;
    int analyzerMode_ = 1;  // 0=FFT, 1=Resonate
    int resonateLayout_ = 0;  // 0=range, 1=CQT
    float resonateMinFreq_ = 27.5f;
    float resonateMaxFreq_ = 20000.0f;
    int resonateBinsPerOctave_ = 48;
    float cqtMinFreq_ = 32.7032f;  // C1
    int cqtNumBins_ = 84;
    int cqtBinsPerOctave_ = 12;
    int resonateHopSize_ = 128;
    float resonateTimeScale_ = 1.0f;
    float resonateSmoothScale_ = 1.0f;
    float resonateGainDb_ = 0.0f;

    // Display settings
    int freqScale_ = 1;  // 0=linear, 1=log, 2=mel
    float dbFloor_ = -80.0f;
    float dbCeiling_ = 0.0f;
    int colormapIdx_ = 2;  // Viridis
    float contrast_ = 0.65f;  // Schlick contrast (0-1, 0.5 = neutral)

    // Spectrogram texture
    WGPUTexture spectrogramTexture_ = nullptr;
    WGPUTextureView spectrogramView_ = nullptr;
    WGPUSampler spectrogramSampler_ = nullptr;
    int writeColumn_ = 0;

    // Colormap texture
    WGPUTexture colormapTexture_ = nullptr;
    WGPUTextureView colormapView_ = nullptr;
    WGPUSampler colormapSampler_ = nullptr;

    // Render pipeline
    WGPUShaderModule renderShader_ = nullptr;
    WGPUBuffer uniformBuffer_ = nullptr;
    WGPUBindGroupLayout bindGroupLayout_ = nullptr;
    WGPUBindGroup bindGroup_ = nullptr;
    WGPURenderPipeline renderPipeline_ = nullptr;
    WGPURenderPipeline renderPipelineHDR_ = nullptr;

    // Bloom effect
    std::unique_ptr<mgfx::BloomEffect> bloom_;
    mgfx::BloomConfig bloomConfig_ = {0.3f, 1.0f, 3};
    bool enableBloom_ = false;

    // Play/pause state
    bool paused_ = false;
};
