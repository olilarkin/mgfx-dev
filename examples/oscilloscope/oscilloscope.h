#pragma once

#include "view_controls_2d.h"
#include "oscilloscope_settings.h"
#include <mgfx/mgfx_context.h>
#include <mgfx/mgfx_bloom.h>
#include <mgfx/mgfx_dialogs.h>
#include <mgfx/mgfx_player.h>
#include <mgfx/mgfx_rtsan.h>
#include <webgpu/webgpu.h>
#include <SDL3/SDL_audio.h>
#include <SDL3/SDL_init.h>
#include <SDL3/SDL_log.h>
#include <SDL3/SDL_properties.h>
#include <SDL3/SDL_video.h>
#include <glm/glm.hpp>
#ifdef MGFX_HAS_IMGUI
#include <imgui.h>
#endif
#include <cmath>
#include <vector>
#include <array>
#include <deque>
#include <random>
#include <mutex>
#include <atomic>
#include <cstring>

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
// Oscilloscope Example - Analog Phosphor-Style Visualization
// ============================================================================
// Features:
// - Multiple display modes: Waveform, Lissajous/XY, Goniometer
// - Phosphor persistence/decay simulation
// - Test signal generators (sine, quad osc, FM, noise, etc.)
// - Audio file playback support
// - Bloom post-processing for analog glow
// - Smooth anti-aliased line rendering via instanced quads
// - Comprehensive ImGui controls
//
// Inspired by:
// - Signalizer (https://github.com/jthorborg/signalizer)
// - faveworm (https://github.com/dfl/faveworm)
// - Oscilloscope (https://github.com/kritzikratzi/Oscilloscope)
// ============================================================================

class Oscilloscope {
public:
    explicit Oscilloscope(mgfx::Context& ctx)
        : ctx_(ctx)
        , window_(ctx.windows()[0])
        , rng_(std::random_device{}())
    {
        // Initialize sample buffers
        samplesL_.resize(kMaxSamples, 0.0f);
        samplesR_.resize(kMaxSamples, 0.0f);

        // Create resources
        createPhosphorResources();
        createLinePipeline();
        createParticlePipeline();
        createBlitPipeline();
        createGridPipeline();
        createCRTPipeline();

        // Create bloom effect
        int w = window_->pixelWidth();
        int h = window_->pixelHeight();
        bloom_ = mgfx::BloomEffect::Create(ctx_.device(), ctx_.queue(), w, h, sampleCount_);
        if (bloom_) {
            bloom_->setConfig(bloomConfig_);
        }
    }

    ~Oscilloscope() {
        cleanupAudioOutput();
        audioPlayer_.reset();
        if (generatorAudioInitialized_) SDL_QuitSubSystem(SDL_INIT_AUDIO);
        bloom_.reset();
        releaseCRTPipeline();
        releaseGridPipeline();
        releaseBlitPipeline();
        releaseParticlePipeline();
        releaseLinePipeline();
        releasePhosphorResources();
    }

    const char* name() const { return "Oscilloscope"; }

    const char* description() const {
        return "Analog phosphor oscilloscope:\n"
               "- Waveform, Lissajous/XY, Goniometer modes\n"
               "- Phosphor persistence simulation\n"
               "- Test signal generators\n"
               "- Bloom post-processing for glow\n"
               "- Smooth anti-aliased rendering";
    }

    void onUpdate(float deltaTime) {
        time_ += deltaTime;
        timeSinceLastTrigger_ += deltaTime * 1000.0f; // Convert to ms

        // All passes sharing an attachment must agree on its sample count.
        uint32_t w = static_cast<uint32_t>(window_->pixelWidth());
        uint32_t h = static_cast<uint32_t>(window_->pixelHeight());
        if (pendingSampleCount_ != sampleCount_) {
            sampleCount_ = pendingSampleCount_;
            releaseCRTPipeline();
            releaseGridPipeline();
            releaseBlitPipeline();
            releaseParticlePipeline();
            releaseLinePipeline();
            releasePhosphorResources();
            createPhosphorResources();
            createLinePipeline();
            createParticlePipeline();
            createBlitPipeline();
            createGridPipeline();
            createCRTPipeline();
            particleVertexCount_ = 0;
            if (bloom_) {
                bloom_->setSampleCount(sampleCount_);
                bloom_->resize(static_cast<int>(w), static_cast<int>(h));
            }
        } else if (w != textureWidth_ || h != textureHeight_) {
            recreateTextures(static_cast<int>(w), static_cast<int>(h));
        }

        // Generate test signal or process audio
        generateTestSignal(deltaTime);

        // Update line vertices from samples
        updateLineVertices();

        // Render to phosphor texture with decay
        renderToPhosphor();
    }

    void onRender(WGPURenderPassEncoder encoder) {
        if (!bloom_) return;

        // Render scene with bloom
        bloom_->render(
            [this](WGPURenderPassEncoder pass, int width, int height) {
                renderScene(pass, width, height);
            },
            encoder,
            window_->surfaceFormat()
        );
    }

    void onImGui() {
#ifdef MGFX_HAS_IMGUI
        // Display Mode
        if (ImGui::CollapsingHeader("Display", ImGuiTreeNodeFlags_DefaultOpen)) {
            const char* displayModes[] = {"Waveform", "Lissajous (XY)", "Goniometer"};
            ImGui::Combo("Mode", &displayMode_, displayModes, 3);
            if (ImGui::IsItemHovered()) {
                ImGui::SetTooltip(
                    "Waveform: Time-domain display (amplitude vs time)\n"
                    "Lissajous (XY): Left channel on X, Right on Y\n"
                    "Goniometer: M/S stereo display (mono=vertical, stereo=horizontal)");
            }

            if (displayMode_ == 0) { // Waveform
                ImGui::Checkbox("Dual Channel", &dualChannel_);
                if (ImGui::IsItemHovered()) {
                    ImGui::SetTooltip("Show both Left and Right channels stacked");
                }

                // Timebase control (logarithmic for better range)
                float logTime = std::log10(timePerDiv_ * 1000.0f);
                if (ImGui::SliderFloat("Time/Div", &logTime, 0.0f, 4.0f, "")) {
                    timePerDiv_ = std::pow(10.0f, logTime) / 1000.0f;
                }
                if (ImGui::IsItemHovered()) {
                    ImGui::SetTooltip("Time per division (1ms - 10s)\nControls horizontal zoom/timebase");
                }
                ImGui::SameLine();
                if (timePerDiv_ >= 1.0f) {
                    ImGui::Text("%.1f s", timePerDiv_);
                } else if (timePerDiv_ >= 0.1f) {
                    ImGui::Text("%.0f ms", timePerDiv_ * 1000.0f);
                } else {
                    ImGui::Text("%.1f ms", timePerDiv_ * 1000.0f);
                }
            }

            ImGui::SliderFloat("Amplitude", &amplitude_, 0.1f, 2.0f);
            if (ImGui::IsItemHovered()) {
                ImGui::SetTooltip("Vertical scale multiplier for the signal");
            }

            // Trigger
            ImGui::Separator();
            ImGui::Checkbox("Trigger", &triggerEnabled_);
            if (ImGui::IsItemHovered()) {
                ImGui::SetTooltip("Enable trigger synchronization for stable display");
            }

            if (triggerEnabled_) {
                const char* triggerModes[] = {"Auto", "Normal", "Single"};
                ImGui::Combo("Mode##trigger", &triggerMode_, triggerModes, 3);
                if (ImGui::IsItemHovered()) {
                    ImGui::SetTooltip(
                        "Auto: Always runs, uses trigger when found\n"
                        "Normal: Only updates when triggered, holds last trace otherwise\n"
                        "Single: Captures one trace, then stops until re-armed");
                }

                if (triggerMode_ == 2) { // Single
                    ImGui::SameLine();
                    if (ImGui::Button(armed_ ? "Armed" : "Arm")) {
                        armed_ = true;
                        holdingLastTrace_ = false;
                    }
                    if (ImGui::IsItemHovered()) {
                        ImGui::SetTooltip("Arm the single-shot trigger to capture the next event");
                    }
                }

                const char* edges[] = {"Rising", "Falling"};
                ImGui::Combo("Edge", &triggerEdge_, edges, 2);
                if (ImGui::IsItemHovered()) {
                    ImGui::SetTooltip(
                        "Rising: Trigger when signal crosses level going up\n"
                        "Falling: Trigger when signal crosses level going down");
                }

                ImGui::SliderFloat("Level", &triggerLevel_, -1.0f, 1.0f);
                if (ImGui::IsItemHovered()) {
                    ImGui::SetTooltip("Voltage threshold for trigger detection");
                }

                const char* sources[] = {"Left", "Right"};
                ImGui::Combo("Source##trigger", &triggerSource_, sources, 2);
                if (ImGui::IsItemHovered()) {
                    ImGui::SetTooltip("Which channel to use for trigger detection");
                }

                ImGui::SliderFloat("Pre-trigger", &preTriggerPercent_, 0.0f, 50.0f, "%.0f%%");
                if (ImGui::IsItemHovered()) {
                    ImGui::SetTooltip(
                        "Percentage of display to show before trigger point\n"
                        "Allows viewing signal leading up to the trigger event");
                }

                ImGui::SliderFloat("Holdoff", &holdoffTime_, 0.0f, 100.0f, "%.1f ms");
                if (ImGui::IsItemHovered()) {
                    ImGui::SetTooltip(
                        "Minimum time between triggers\n"
                        "Helps stabilize display with complex/repetitive signals");
                }

                // Show trigger status indicator
                ImVec4 statusColor;
                const char* statusText;
                const char* statusTooltip;
                if (triggerMode_ == 2 && !armed_) {
                    statusColor = ImVec4(1.0f, 1.0f, 0.0f, 1.0f);
                    statusText = "STOP";
                    statusTooltip = "Single-shot captured, click Arm to capture again";
                } else if (triggered_) {
                    statusColor = ImVec4(0.0f, 1.0f, 0.0f, 1.0f);
                    statusText = "TRIG'D";
                    statusTooltip = "Trigger found, display synchronized";
                } else if (holdingLastTrace_) {
                    statusColor = ImVec4(1.0f, 0.5f, 0.0f, 1.0f);
                    statusText = "HOLD";
                    statusTooltip = "No trigger found, holding last captured trace";
                } else {
                    statusColor = ImVec4(1.0f, 0.0f, 0.0f, 1.0f);
                    statusText = "WAIT";
                    statusTooltip = "Waiting for trigger event";
                }
                ImGui::TextColored(statusColor, "%s", statusText);
                if (ImGui::IsItemHovered()) {
                    ImGui::SetTooltip("%s", statusTooltip);
                }
            }
        }

        // Signal Generator
        if (ImGui::CollapsingHeader("Signal Generator", ImGuiTreeNodeFlags_DefaultOpen)) {
            const char* signalSources[] = {"Quadrature Osc", "Sine Wave", "Square Wave",
                                           "Sawtooth", "FM Synthesis", "Lissajous Pattern",
                                           "Noise", "Audio File"};
            ImGui::Combo("Source##signal", &signalSource_, signalSources, 8);
            if (ImGui::IsItemHovered()) {
                ImGui::SetTooltip(
                    "Quadrature Osc: Sin/Cos pair, good for circular Lissajous\n"
                    "Sine Wave: Pure sine on both channels\n"
                    "Square Wave: Digital square wave\n"
                    "Sawtooth: Ramp waveform\n"
                    "FM Synthesis: Frequency-modulated sine\n"
                    "Lissajous Pattern: Classic X-Y patterns\n"
                    "Noise: Random signal\n"
                    "Audio File: Load and visualize audio files");
            }

            ImGui::SliderFloat("Frequency", &frequency_, 0.1f, 20.0f, "%.1f Hz");
            if (ImGui::IsItemHovered()) {
                ImGui::SetTooltip("Base frequency of the signal generator");
            }

            // Audio output toggle (only for generated signals, not audio files)
            if (signalSource_ < 7) {
                if (ImGui::Checkbox("Audio Output", &audioOutputEnabled_)) {
                    if (audioOutputEnabled_) {
                        initAudioOutput();
                    } else {
                        cleanupAudioOutput();
                    }
                }
                if (ImGui::IsItemHovered()) {
                    ImGui::SetTooltip("Listen to the generated signal through speakers");
                }

                if (audioOutputEnabled_) {
                    ImGui::SameLine();
                    ImGui::SetNextItemWidth(100);
                    ImGui::SliderFloat("##vol", &audioOutputVolume_, 0.0f, 1.0f, "%.2f");
                }
            }

            // Sync mode for stable display
            if (signalSource_ < 6) {
                ImGui::Checkbox("Sync (stable)", &syncMode_);
                if (ImGui::IsItemHovered()) {
                    ImGui::SetTooltip("Reset signal phase each frame for perfectly stable display");
                }
            }

            if (signalSource_ == 0 || signalSource_ == 5) { // Quadrature or Lissajous
                ImGui::SliderFloat("Freq Ratio", &freqRatio_, 1.0f, 8.0f, "%.2f");
                if (ImGui::IsItemHovered()) {
                    ImGui::SetTooltip(
                        "Ratio between X and Y frequencies\n"
                        "Integer ratios (2:1, 3:2) create stable patterns");
                }

                ImGui::SliderFloat("Phase Offset", &phaseOffset_, 0.0f,
                                   static_cast<float>(M_PI * 2.0), "%.2f rad");
                if (ImGui::IsItemHovered()) {
                    ImGui::SetTooltip("Phase difference between channels (radians)");
                }
            }

            if (signalSource_ == 4) { // FM
                ImGui::SliderFloat("Mod Frequency", &modFrequency_, 0.1f, 10.0f);
                if (ImGui::IsItemHovered()) {
                    ImGui::SetTooltip("Frequency of the modulating signal");
                }

                ImGui::SliderFloat("Mod Depth", &modDepth_, 0.0f, 5.0f);
                if (ImGui::IsItemHovered()) {
                    ImGui::SetTooltip("Modulation index (how much the frequency varies)");
                }
            }

            if (signalSource_ == 7) { // Audio File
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
        }

        // Phosphor & Rendering
        if (ImGui::CollapsingHeader("Phosphor", ImGuiTreeNodeFlags_DefaultOpen)) {
            const char* renderModes[] = {"Lines", "Particles"};
            ImGui::Combo("Render Mode", &renderMode_, renderModes, 2);
            if (ImGui::IsItemHovered()) {
                ImGui::SetTooltip(
                    "Lines: Smooth connected line segments\n"
                    "Particles: Point cloud with analog phosphor feel");
            }

            ImGui::SliderFloat("Persistence", &phosphorPersistence_, 0.0f, 0.99f);
            if (ImGui::IsItemHovered()) {
                ImGui::SetTooltip(
                    "How long the trace remains visible (phosphor decay)\n"
                    "0 = instant fade, 0.99 = long persistence");
            }

            ImGui::SliderFloat("Intensity##phosphor", &phosphorIntensity_, 0.5f, 5.0f);
            if (ImGui::IsItemHovered()) {
                ImGui::SetTooltip("Brightness of the trace");
            }

            ImGui::ColorEdit3("Trace Color", traceColor_);
            if (ImGui::IsItemHovered()) {
                ImGui::SetTooltip("Phosphor color (classic scopes used green or blue)");
            }

            ImGui::Checkbox("Hue LFO", &hueLfoEnabled_);
            if (ImGui::IsItemHovered()) {
                ImGui::SetTooltip("Modulate trace hue with a low frequency oscillator");
            }

            if (hueLfoEnabled_) {
                ImGui::SliderFloat("LFO Rate", &hueLfoRate_, 0.05f, 5.0f, "%.2f Hz");
                if (ImGui::IsItemHovered()) {
                    ImGui::SetTooltip("LFO frequency in Hz");
                }

                ImGui::SliderFloat("LFO Depth", &hueLfoDepth_, 0.0f, 1.0f);
                if (ImGui::IsItemHovered()) {
                    ImGui::SetTooltip("Amount of hue modulation (0 = none, 1 = full spectrum)");
                }
            }

            if (renderMode_ == 0) {
                ImGui::SliderFloat("Line Width", &lineWidth_, 1.0f, 8.0f);
                if (ImGui::IsItemHovered()) {
                    ImGui::SetTooltip("Thickness of the trace line in pixels");
                }
            } else {
                ImGui::SliderInt("Particle Count", &particleCount_, 512, kMaxParticles);
                if (ImGui::IsItemHovered()) {
                    ImGui::SetTooltip("Number of particles distributed along the trace");
                }

                ImGui::SliderFloat("Particle Size", &particleSize_, 1.0f, 12.0f);
                if (ImGui::IsItemHovered()) {
                    ImGui::SetTooltip("Size of each particle in pixels");
                }

                ImGui::SliderFloat("Jitter", &particleJitter_, 0.0f, 0.02f, "%.4f");
                if (ImGui::IsItemHovered()) {
                    ImGui::SetTooltip("Random position offset for analog noise effect");
                }

                ImGui::SliderFloat("Velocity Effect", &velocityIntensity_, 0.0f, 2.0f);
                if (ImGui::IsItemHovered()) {
                    ImGui::SetTooltip(
                        "How much beam velocity affects brightness\n"
                        "Slower beam = brighter spot (like real CRT)");
                }
            }
        }

        // Bloom
        if (ImGui::CollapsingHeader("Bloom", ImGuiTreeNodeFlags_DefaultOpen)) {
            bool changed = false;

            changed |= ImGui::SliderFloat("Threshold", &bloomConfig_.threshold, 0.0f, 1.0f);
            if (ImGui::IsItemHovered()) {
                ImGui::SetTooltip("Brightness threshold for bloom effect\n0 = bloom everything");
            }

            changed |= ImGui::SliderFloat("Intensity##bloom", &bloomConfig_.intensity, 0.0f, 5.0f);
            if (ImGui::IsItemHovered()) {
                ImGui::SetTooltip("Strength of the glow effect");
            }

            changed |= ImGui::SliderInt("Blur Passes", &bloomConfig_.blurPasses, 1, 5);
            if (ImGui::IsItemHovered()) {
                ImGui::SetTooltip("Number of blur iterations (more = softer, wider glow)");
            }

            if (changed && bloom_) {
                bloom_->setConfig(bloomConfig_);
            }
        }

        // CRT Effect
        if (ImGui::CollapsingHeader("CRT Effect", ImGuiTreeNodeFlags_DefaultOpen)) {
            ImGui::Checkbox("Enable CRT", &enableCRT_);
            if (ImGui::IsItemHovered()) {
                ImGui::SetTooltip("Enable CRT monitor simulation effects");
            }

            if (enableCRT_) {
                ImGui::SliderFloat("Scanlines", &crtScanlineIntensity_, 0.0f, 0.5f);
                if (ImGui::IsItemHovered()) {
                    ImGui::SetTooltip("Visibility of horizontal scanlines");
                }

                ImGui::SliderFloat("Curvature", &crtCurvature_, 0.0f, 0.1f);
                if (ImGui::IsItemHovered()) {
                    ImGui::SetTooltip("Screen barrel distortion (curved CRT glass)");
                }

                ImGui::SliderFloat("Chromatic", &crtChromatic_, 0.0f, 0.01f, "%.4f");
                if (ImGui::IsItemHovered()) {
                    ImGui::SetTooltip("RGB color fringing at edges");
                }

                ImGui::SliderFloat("Vignette##crt", &crtVignette_, 0.0f, 1.0f);
                if (ImGui::IsItemHovered()) {
                    ImGui::SetTooltip("Edge darkening effect");
                }

                ImGui::SliderFloat("Flicker", &crtFlicker_, 0.0f, 0.1f);
                if (ImGui::IsItemHovered()) {
                    ImGui::SetTooltip("Random brightness variation (CRT refresh flicker)");
                }
            }
        }

        // Grid & Display
        if (ImGui::CollapsingHeader("Grid")) {
            ImGui::Checkbox("Show Grid", &showGrid_);
            if (ImGui::IsItemHovered()) {
                ImGui::SetTooltip("Display measurement grid overlay");
            }

            if (showGrid_) {
                ImGui::SliderFloat("Grid Opacity", &gridOpacity_, 0.0f, 1.0f);
                if (ImGui::IsItemHovered()) {
                    ImGui::SetTooltip("Transparency of the grid lines");
                }

                ImGui::SliderInt("Divisions", &gridDivisions_, 2, 20);
                if (ImGui::IsItemHovered()) {
                    ImGui::SetTooltip("Number of grid divisions per axis");
                }
            }

            ImGui::ColorEdit3("Background", backgroundColor_);
            if (ImGui::IsItemHovered()) {
                ImGui::SetTooltip("Screen background color");
            }
        }

        // Quality
        if (ImGui::CollapsingHeader("Quality")) {
            const char* msaaOptions[] = {"1x (Off)", "4x"};
            int msaaIndex = (pendingSampleCount_ == 4) ? 1 : 0;
            if (ImGui::Combo("MSAA", &msaaIndex, msaaOptions, 2)) {
                pendingSampleCount_ = (msaaIndex == 1) ? 4 : 1;
            }
            if (ImGui::IsItemHovered()) {
                ImGui::SetTooltip("Multisample anti-aliasing for smoother lines");
            }
        }

        // View controls hint
        ImGui::Separator();
        ImGui::Text("Drag: Pan | Scroll: Zoom");
        if (ImGui::Button("Reset View")) viewControls_.reset();
        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("Reset pan and zoom to default");
        }
#endif
    }

    // Control-surface-independent API, for hosts that do not use the ImGui panel.
    void applySettings(const MGFXOscilloscopeSettings& s) {
        // SDL invokes the generator callback under the stream lock. Protect the
        // fields it reads while the native pane edits a running generator.
        if (audioOutputStream_) SDL_LockAudioStream(audioOutputStream_);
        displayMode_ = s.displayMode;
        dualChannel_ = s.dualChannel;
        amplitude_ = s.amplitude;
        timePerDiv_ = s.timePerDiv;
        triggerEnabled_ = s.triggerEnabled;
        triggerMode_ = s.triggerMode;
        triggerEdge_ = s.triggerEdge;
        triggerLevel_ = s.triggerLevel;
        triggerSource_ = s.triggerSource;
        preTriggerPercent_ = s.preTriggerPercent;
        holdoffTime_ = s.holdoffTime;
        signalSource_ = s.signalSource;
        frequency_ = s.frequency;
        freqRatio_ = s.freqRatio;
        phaseOffset_ = s.phaseOffset;
        modFrequency_ = s.modFrequency;
        modDepth_ = s.modDepth;
        syncMode_ = s.syncMode;
        audioOutputVolume_ = s.audioOutputVolume;
        phosphorPersistence_ = s.phosphorPersistence;
        phosphorIntensity_ = s.phosphorIntensity;
        traceColor_[0] = s.traceRed;
        traceColor_[1] = s.traceGreen;
        traceColor_[2] = s.traceBlue;
        lineWidth_ = s.lineWidth;
        hueLfoEnabled_ = s.hueLfoEnabled;
        hueLfoRate_ = s.hueLfoRate;
        hueLfoDepth_ = s.hueLfoDepth;
        renderMode_ = s.renderMode;
        particleCount_ = s.particleCount;
        particleSize_ = s.particleSize;
        particleJitter_ = s.particleJitter;
        velocityIntensity_ = s.velocityIntensity;
        showGrid_ = s.showGrid;
        gridOpacity_ = s.gridOpacity;
        gridDivisions_ = s.gridDivisions;
        backgroundColor_[0] = s.backgroundRed;
        backgroundColor_[1] = s.backgroundGreen;
        backgroundColor_[2] = s.backgroundBlue;
        bloomConfig_.threshold = s.bloomThreshold;
        bloomConfig_.intensity = s.bloomIntensity;
        bloomConfig_.blurPasses = s.bloomPasses;
        enableCRT_ = s.enableCRT;
        crtScanlineIntensity_ = s.crtScanlineIntensity;
        crtCurvature_ = s.crtCurvature;
        crtChromatic_ = s.crtChromatic;
        crtVignette_ = s.crtVignette;
        crtFlicker_ = s.crtFlicker;
        pendingSampleCount_ = s.sampleCount;
        if (audioOutputStream_) SDL_UnlockAudioStream(audioOutputStream_);
        if (s.audioOutputEnabled != audioOutputEnabled_) {
            if (s.audioOutputEnabled) {
                audioOutputEnabled_ = true;
                initAudioOutput();
            } else {
                cleanupAudioOutput();
                audioOutputEnabled_ = false;
            }
        }
        if (audioPlayer_) {
            audioPlayer_->setVolume(s.playbackVolume);
            audioPlayer_->setLooping(s.playbackLoop);
        }
        viewControls_.setZoom(s.zoom);
        viewControls_.setPan({s.panX, s.panY});
        if (bloom_) bloom_->setConfig(bloomConfig_);
    }

    void armTrigger() { armed_ = true; holdingLastTrace_ = false; }
    bool triggered() const { return triggered_; }
    bool armed() const { return armed_; }
    bool holdingTrace() const { return holdingLastTrace_; }
    bool audioOutputEnabled() const { return audioOutputEnabled_; }
    mgfx::AudioPlayer* audioPlayer() const { return audioPlayer_.get(); }

    bool onEvent(const mgfx::Event& event) {
        return viewControls_.onEvent(event,
            static_cast<float>(window_->width()),
            static_cast<float>(window_->height()));
    }

private:
    static constexpr int kMaxSamples = 16384;
    static constexpr int kMaxLineVertices = kMaxSamples * 6 * 2; // 2 triangles per segment, up to 2 channels

    mgfx::Context& ctx_;
    mgfx::Window* window_;
    std::unique_ptr<mgfx::BloomEffect> bloom_;
    std::mt19937 rng_;
    ViewControls2D viewControls_;

    float time_ = 0.0f;
    uint32_t textureWidth_ = 0;
    uint32_t textureHeight_ = 0;
    int sampleCount_ = 1;
    int pendingSampleCount_ = 1;

    // Sample buffers (stereo)
    std::vector<float> samplesL_;
    std::vector<float> samplesR_;
    int sampleCount2_ = 2048;

    // ─────────────────────────────────────────────────────────────────────────
    // Display Settings
    // ─────────────────────────────────────────────────────────────────────────
    int displayMode_ = 0;          // 0=Waveform, 1=Lissajous, 2=Goniometer
    bool dualChannel_ = true;
    float amplitude_ = 0.8f;

    // Trigger
    bool triggerEnabled_ = true;
    int triggerEdge_ = 0;          // 0=Rising, 1=Falling
    float triggerLevel_ = 0.0f;
    int triggerSource_ = 0;        // 0=Left, 1=Right

    // Trigger modes
    int triggerMode_ = 0;          // 0=Auto, 1=Normal, 2=Single
    bool triggered_ = false;       // Did we find a trigger this frame?
    bool armed_ = true;            // Is single-shot armed?
    bool holdingLastTrace_ = false; // Are we showing held trace?
    float preTriggerPercent_ = 10.0f; // Percentage of screen before trigger (0-50%)
    float holdoffTime_ = 0.0f;     // Holdoff in ms (0 = disabled)
    float timeSinceLastTrigger_ = 1000.0f; // Start high to allow immediate trigger

    // Timebase (time per division, 10 divisions total)
    float timePerDiv_ = 0.01f;     // 10ms per division = 100ms total window

    // ─────────────────────────────────────────────────────────────────────────
    // Signal Generator
    // ─────────────────────────────────────────────────────────────────────────
    int signalSource_ = 1;         // 0=Quad, 1=Sine, 2=Square, 3=Saw, 4=FM, 5=Lissajous, 6=Noise
    float frequency_ = 3.0f;
    float freqRatio_ = 1.5f;
    float phaseOffset_ = static_cast<float>(M_PI / 2.0);
    float modFrequency_ = 2.0f;
    float modDepth_ = 2.0f;
    float signalPhaseL_ = 0.0f;
    float signalPhaseR_ = 0.0f;
    bool syncMode_ = true;         // When true, signal starts at phase 0 each frame (stable display)

    // Audio output (listen to the generated signal)
    bool audioOutputEnabled_ = false;
    float audioOutputVolume_ = 0.3f;
    bool generatorAudioInitialized_ = false;
    SDL_AudioDeviceID audioOutputDevice_ = 0;
    SDL_AudioStream* audioOutputStream_ = nullptr;
    std::atomic<double> audioOutputPhaseL_{0.0};
    std::atomic<double> audioOutputPhaseR_{0.0};
    std::atomic<double> audioOutputModPhase_{0.0};
    std::array<float, 8192> audioOutputBuffer_{};  // Pre-allocated for audio callback

    // ─────────────────────────────────────────────────────────────────────────
    // Phosphor Settings
    // ─────────────────────────────────────────────────────────────────────────
    float phosphorPersistence_ = 0.0f;
    float phosphorIntensity_ = 0.5f;
    float traceColor_[3] = {0.2f, 1.0f, 0.4f};  // Green phosphor
    float lineWidth_ = 3.0f;

    // Hue LFO
    bool hueLfoEnabled_ = false;
    float hueLfoRate_ = 0.5f;     // Hz
    float hueLfoDepth_ = 0.5f;    // 0-1 (fraction of hue range)

    // Particle rendering mode
    int renderMode_ = 1;           // 0=Lines, 1=Particles
    int particleCount_ = 4096;     // Number of particles per frame
    float particleSize_ = 4.0f;    // Base particle size
    float particleJitter_ = 0.002f; // Random position jitter
    float velocityIntensity_ = 0.5f; // How much velocity affects brightness

    // Grid
    bool showGrid_ = true;
    float gridOpacity_ = 0.15f;
    int gridDivisions_ = 8;
    float backgroundColor_[3] = {0.02f, 0.02f, 0.05f};

    // Bloom config
    mgfx::BloomConfig bloomConfig_ = {
        .threshold = 0.0f,
        .intensity = 2.0f,
        .blurPasses = 4,
        .enableToneMapping = true,
        .enableGammaCorrection = true,
        .blurWeights = {0.5f, 0.35f, 0.25f, 0.15f, 0.1f}
    };

    // CRT effect parameters
    bool enableCRT_ = true;
    float crtScanlineIntensity_ = 0.15f;
    float crtCurvature_ = 0.03f;
    float crtChromatic_ = 0.002f;
    float crtVignette_ = 0.25f;
    float crtFlicker_ = 0.01f;

    // ─────────────────────────────────────────────────────────────────────────
    // Audio File Support
    // ─────────────────────────────────────────────────────────────────────────
    std::unique_ptr<mgfx::AudioPlayer> audioPlayer_;
    std::string audioFileName_;

    // Ring buffer for thread-safe audio sample transfer
    static constexpr size_t kAudioRingSize = 16384;
    std::array<float, kAudioRingSize> audioRingL_{};
    std::array<float, kAudioRingSize> audioRingR_{};
    std::array<float, kMaxSamples> audioHistoryL_{};
    std::array<float, kMaxSamples> audioHistoryR_{};
    size_t audioHistoryWrite_ = 0;
    size_t audioHistoryCount_ = 0;
    std::atomic<size_t> audioWritePos_{0};
    std::atomic<size_t> audioReadPos_{0};
    std::atomic<int> audioChannels_{2};

    // ─────────────────────────────────────────────────────────────────────────
    // GPU Resources
    // ─────────────────────────────────────────────────────────────────────────

    // Phosphor accumulation textures (ping-pong)
    WGPUTexture phosphorTextureA_ = nullptr;
    WGPUTextureView phosphorViewA_ = nullptr;
    WGPUTexture phosphorTextureB_ = nullptr;
    WGPUTextureView phosphorViewB_ = nullptr;
    bool phosphorPingPong_ = false;

    // MSAA resolve texture
    WGPUTexture msaaTexture_ = nullptr;
    WGPUTextureView msaaView_ = nullptr;

    // Line rendering
    WGPUShaderModule lineShader_ = nullptr;
    WGPURenderPipeline linePipeline_ = nullptr;
    WGPUBuffer lineVertexBuffer_ = nullptr;
    WGPUBuffer lineUniformBuffer_ = nullptr;
    WGPUBindGroupLayout lineBindGroupLayout_ = nullptr;
    WGPUBindGroup lineBindGroup_ = nullptr;
    int lineVertexCount_ = 0;
    int particleVertexCount_ = 0;
    bool traceUpdated_ = false;
    float traceTriggerOffset_ = 0.f;

    // Grid rendering
    WGPUShaderModule gridShader_ = nullptr;
    WGPURenderPipeline gridPipeline_ = nullptr;
    WGPUBuffer gridUniformBuffer_ = nullptr;
    WGPUBindGroupLayout gridBindGroupLayout_ = nullptr;
    WGPUBindGroup gridBindGroup_ = nullptr;

    // Blit/decay pipeline
    WGPUShaderModule blitShader_ = nullptr;
    WGPURenderPipeline blitPipeline_ = nullptr;
    WGPUBuffer blitUniformBuffer_ = nullptr;
    WGPUSampler blitSampler_ = nullptr;
    WGPUBindGroupLayout blitBindGroupLayout_ = nullptr;
    WGPUBindGroup blitBindGroupA_ = nullptr;
    WGPUBindGroup blitBindGroupB_ = nullptr;

    // Final blit to bloom
    WGPURenderPipeline finalBlitPipeline_ = nullptr;
    WGPUBindGroup finalBlitBindGroupA_ = nullptr;
    WGPUBindGroup finalBlitBindGroupB_ = nullptr;

    // CRT post-processing
    WGPUShaderModule crtShader_ = nullptr;
    WGPURenderPipeline crtPipeline_ = nullptr;
    WGPUBuffer crtUniformBuffer_ = nullptr;
    WGPUBindGroupLayout crtBindGroupLayout_ = nullptr;
    WGPUBindGroup crtBindGroupA_ = nullptr;
    WGPUBindGroup crtBindGroupB_ = nullptr;

    // Particle rendering
    WGPUShaderModule particleShader_ = nullptr;
    WGPURenderPipeline particlePipeline_ = nullptr;
    WGPUBuffer particleVertexBuffer_ = nullptr;
    WGPUBuffer particleUniformBuffer_ = nullptr;
    WGPUBindGroupLayout particleBindGroupLayout_ = nullptr;
    WGPUBindGroup particleBindGroup_ = nullptr;
    static constexpr int kMaxParticles = 16384;

    // ─────────────────────────────────────────────────────────────────────────
    // Vertex Structures
    // ─────────────────────────────────────────────────────────────────────────
    struct LineVertex {
        float position[2];   // NDC position
        float normal[2];     // Perpendicular for width extrusion
        float intensity;     // For glow falloff
        float padding;
    };

    struct ParticleVertex {
        float position[2];   // NDC position
        float intensity;     // Brightness (velocity-based)
        float size;          // Particle size
    };

    // ─────────────────────────────────────────────────────────────────────────
    // Color Utilities
    // ─────────────────────────────────────────────────────────────────────────

    // Convert RGB to HSV (h in [0,1], s in [0,1], v in [0,1])
    static void rgbToHsv(float r, float g, float b, float& h, float& s, float& v) {
        float maxC = std::max({r, g, b});
        float minC = std::min({r, g, b});
        float delta = maxC - minC;

        v = maxC;
        s = (maxC > 0.0f) ? (delta / maxC) : 0.0f;

        if (delta < 0.0001f) {
            h = 0.0f;
        } else if (maxC == r) {
            h = std::fmod((g - b) / delta, 6.0f) / 6.0f;
        } else if (maxC == g) {
            h = ((b - r) / delta + 2.0f) / 6.0f;
        } else {
            h = ((r - g) / delta + 4.0f) / 6.0f;
        }
        if (h < 0.0f) h += 1.0f;
    }

    // Convert HSV to RGB
    static void hsvToRgb(float h, float s, float v, float& r, float& g, float& b) {
        if (s <= 0.0f) {
            r = g = b = v;
            return;
        }
        h = std::fmod(h, 1.0f);
        if (h < 0.0f) h += 1.0f;
        h *= 6.0f;

        int i = static_cast<int>(h);
        float f = h - static_cast<float>(i);
        float p = v * (1.0f - s);
        float q = v * (1.0f - s * f);
        float t = v * (1.0f - s * (1.0f - f));

        switch (i) {
            case 0: r = v; g = t; b = p; break;
            case 1: r = q; g = v; b = p; break;
            case 2: r = p; g = v; b = t; break;
            case 3: r = p; g = q; b = v; break;
            case 4: r = t; g = p; b = v; break;
            default: r = v; g = p; b = q; break;
        }
    }

    // Get the current trace color with LFO modulation applied
    void getModulatedTraceColor(float& r, float& g, float& b) const {
        if (!hueLfoEnabled_) {
            r = traceColor_[0];
            g = traceColor_[1];
            b = traceColor_[2];
            return;
        }

        float h, s, v;
        rgbToHsv(traceColor_[0], traceColor_[1], traceColor_[2], h, s, v);

        // Apply LFO modulation to hue
        float lfoValue = std::sin(time_ * hueLfoRate_ * 2.0f * static_cast<float>(M_PI));
        h += lfoValue * hueLfoDepth_ * 0.5f;  // 0.5 because sin goes -1 to 1

        hsvToRgb(h, s, v, r, g, b);
    }

    // ─────────────────────────────────────────────────────────────────────────
    // Signal Generation
    // ─────────────────────────────────────────────────────────────────────────

    void generateTestSignal(float /*dt*/) {
        float sampleRate = 44100.0f;

        // Calculate samples needed for the display window (10 divisions)
        float totalTime = timePerDiv_ * 10.0f;  // Total time shown on screen
        int numSamples = static_cast<int>(sampleRate * totalTime);
        numSamples = std::min(numSamples, kMaxSamples);
        numSamples = std::max(numSamples, 256);

        sampleCount2_ = numSamples;

        if (signalSource_ == 7) {
            // Consume new audio once and retain a rolling display window. A UI
            // frame must not exhaust the ring and draw zeroes for its remainder.
            size_t read = audioReadPos_.load(std::memory_order_relaxed);
            const size_t write = audioWritePos_.load(std::memory_order_acquire);
            while (read < write) {
                audioHistoryL_[audioHistoryWrite_ % kMaxSamples] = audioRingL_[read % kAudioRingSize];
                audioHistoryR_[audioHistoryWrite_ % kMaxSamples] = audioRingR_[read % kAudioRingSize];
                ++audioHistoryWrite_;
                ++read;
                audioHistoryCount_ = std::min(audioHistoryCount_ + 1, size_t(kMaxSamples));
            }
            audioReadPos_.store(read, std::memory_order_release);
            const size_t count = std::min(audioHistoryCount_, size_t(numSamples));
            const size_t padding = size_t(numSamples) - count;
            for (int i = 0; i < numSamples; ++i) {
                const size_t index = size_t(i);
                if (index < padding) {
                    samplesL_[i] = samplesR_[i] = 0.f;
                } else {
                    const size_t history = (audioHistoryWrite_ - count + index - padding) % kMaxSamples;
                    samplesL_[i] = audioHistoryL_[history];
                    samplesR_[i] = audioHistoryR_[history];
                }
            }
            return;
        }

        // In sync mode, reset phase each frame for stable display
        // (like a real scope with perfect triggering on a periodic signal)
        if (syncMode_) {
            signalPhaseL_ = 0.0f;
            signalPhaseR_ = 0.0f;
        }

        // Calculate phase increment based on effective sample rate
        // (when samples are capped, each sample represents more time)
        float effectiveSampleRate = static_cast<float>(numSamples) / totalTime;
        float phaseInc = 2.0f * static_cast<float>(M_PI) * frequency_ / effectiveSampleRate;

        for (int i = 0; i < sampleCount2_; i++) {
            float t = static_cast<float>(i) / effectiveSampleRate;
            float sampleL = 0.0f;
            float sampleR = 0.0f;

            switch (signalSource_) {
                case 0: // Quadrature Oscillator
                    sampleL = std::sin(signalPhaseL_);
                    sampleR = std::cos(signalPhaseR_ * freqRatio_ + phaseOffset_);
                    signalPhaseL_ += phaseInc;
                    signalPhaseR_ += phaseInc;
                    break;

                case 1: // Sine Wave
                    sampleL = std::sin(signalPhaseL_);
                    sampleR = std::sin(signalPhaseR_ + phaseOffset_);
                    signalPhaseL_ += phaseInc;
                    signalPhaseR_ += phaseInc;
                    break;

                case 2: // Square Wave
                    sampleL = std::sin(signalPhaseL_) > 0.0f ? 1.0f : -1.0f;
                    sampleR = std::sin(signalPhaseR_ + phaseOffset_) > 0.0f ? 1.0f : -1.0f;
                    signalPhaseL_ += phaseInc;
                    signalPhaseR_ += phaseInc;
                    break;

                case 3: // Sawtooth
                    sampleL = 2.0f * std::fmod(signalPhaseL_ / (2.0f * static_cast<float>(M_PI)), 1.0f) - 1.0f;
                    sampleR = 2.0f * std::fmod((signalPhaseR_ + phaseOffset_) / (2.0f * static_cast<float>(M_PI)), 1.0f) - 1.0f;
                    signalPhaseL_ += phaseInc;
                    signalPhaseR_ += phaseInc;
                    break;

                case 4: { // FM Synthesis
                    float mod = std::sin(2.0f * static_cast<float>(M_PI) * modFrequency_ * t + time_ * modFrequency_) * modDepth_;
                    sampleL = std::sin(signalPhaseL_ + mod);
                    sampleR = std::sin(signalPhaseR_ + mod * 0.7f + phaseOffset_);
                    signalPhaseL_ += phaseInc;
                    signalPhaseR_ += phaseInc;
                    break;
                }

                case 5: { // Lissajous Pattern
                    float freqL = frequency_;
                    float freqR = frequency_ * freqRatio_;
                    sampleL = std::sin(2.0f * static_cast<float>(M_PI) * freqL * t + time_ * freqL);
                    sampleR = std::sin(2.0f * static_cast<float>(M_PI) * freqR * t + time_ * freqR + phaseOffset_);
                    break;
                }

                case 6: { // Noise
                    std::uniform_real_distribution<float> dist(-1.0f, 1.0f);
                    sampleL = dist(rng_);
                    sampleR = dist(rng_);
                    break;
                }

                default:
                    break;
            }

            samplesL_[i] = sampleL;
            samplesR_[i] = sampleR;
        }

        // Wrap phase
        if (signalPhaseL_ > 2.0f * static_cast<float>(M_PI) * 1000.0f) {
            signalPhaseL_ -= 2.0f * static_cast<float>(M_PI) * 1000.0f;
            signalPhaseR_ -= 2.0f * static_cast<float>(M_PI) * 1000.0f;
        }
    }

    // Returns sub-sample trigger position using linear interpolation
    // Returns -1.0f if no trigger found
    float findTriggerPoint(const std::vector<float>& samples, int count) {
        if (!triggerEnabled_) return 0.0f;

        // Check holdoff - don't trigger during holdoff period
        if (holdoffTime_ > 0.0f && timeSinceLastTrigger_ < holdoffTime_) {
            return -1.0f; // No trigger during holdoff
        }

        for (int i = 1; i < count - 1; i++) {
            float prev = samples[i - 1];
            float curr = samples[i];

            bool foundTrigger = false;
            if (triggerEdge_ == 0) { // Rising
                foundTrigger = (prev < triggerLevel_ && curr >= triggerLevel_);
            } else { // Falling
                foundTrigger = (prev > triggerLevel_ && curr <= triggerLevel_);
            }

            if (foundTrigger) {
                // Linear interpolation to find exact crossing point
                float delta = curr - prev;
                if (std::abs(delta) > 1e-6f) {
                    float t = (triggerLevel_ - prev) / delta;
                    return static_cast<float>(i - 1) + t;
                }
                return static_cast<float>(i);
            }
        }
        return -1.0f; // No trigger found
    }

    // ─────────────────────────────────────────────────────────────────────────
    // Audio File Loading
    // ─────────────────────────────────────────────────────────────────────────

    void loadAudioFile() {
        // Get native window handle for file dialog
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
#elif defined(__linux__)
            nativeWindow = sdlWindow;  // dialogs belong to the SDL window on Linux
#endif
        }

        // Open file dialog
        mgfx::dialogs::DialogContext dialogs(nativeWindow);

        auto pathOpt = dialogs.promptForFile(
            mgfx::dialogs::FileDialogMode::Open,
            "wav;mp3;ogg"
        );

        if (!pathOpt) return;
        loadAudioPath(pathOpt->string());
    }

public:
    bool loadAudioPath(const std::string& path) {
        // Tear down the previous callback before resetting its sample buffers.
        audioPlayer_.reset();
        audioReadPos_.store(0, std::memory_order_relaxed);
        audioWritePos_.store(0, std::memory_order_relaxed);
        audioHistoryWrite_ = audioHistoryCount_ = 0;
        // Create audio player if needed
        if (!audioPlayer_) {
            audioPlayer_ = std::make_unique<mgfx::AudioPlayer>();
        }

        // Load the file
        if (audioPlayer_->loadAudio(path)) {
            // Extract filename for display
            size_t lastSlash = path.find_last_of("/\\");
            audioFileName_ = (lastSlash != std::string::npos)
                ? path.substr(lastSlash + 1)
                : path;

            audioChannels_.store(audioPlayer_->channels(), std::memory_order_relaxed);

            // Set up sample callback to feed ring buffer
            audioPlayer_->setSampleCallback(
                [this](const float* samples, size_t frameCount, int channels) {
                    // Write interleaved samples to ring buffers
                    const size_t writePos = audioWritePos_.load(std::memory_order_relaxed);
                    const size_t readPos = audioReadPos_.load(std::memory_order_acquire);
                    const size_t available = kAudioRingSize - (writePos - readPos);
                    const size_t written = std::min(frameCount, available);
                    // Drop new samples on overrun rather than overwrite slots
                    // the UI may currently be reading (SPSC ownership).
                    for (size_t i = 0; i < written; i++) {
                        size_t idx = (writePos + i) % kAudioRingSize;
                        if (channels == 2) {
                            audioRingL_[idx] = samples[i * 2];
                            audioRingR_[idx] = samples[i * 2 + 1];
                        } else {
                            // Mono: duplicate to both channels
                            audioRingL_[idx] = samples[i];
                            audioRingR_[idx] = samples[i];
                        }
                    }

                    audioWritePos_.store(writePos + written, std::memory_order_release);
                }
            );

            // Start playback
            audioPlayer_->setLooping(true);
            audioPlayer_->play();
            return true;
        }
        return false;
    }

private:
    // ─────────────────────────────────────────────────────────────────────────
    // Audio Output (listen to generated signals)
    // ─────────────────────────────────────────────────────────────────────────

    void initAudioOutput() {
        if (audioOutputDevice_) return; // Already initialized
        if (!generatorAudioInitialized_) {
            if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) {
                audioOutputEnabled_ = false;
                return;
            }
            generatorAudioInitialized_ = true;
        }

        SDL_AudioSpec spec = {};
        spec.freq = 44100;
        spec.format = SDL_AUDIO_F32;
        spec.channels = 2;

        audioOutputDevice_ = SDL_OpenAudioDevice(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec);
        if (!audioOutputDevice_) {
            SDL_Log("Failed to open audio output device: %s", SDL_GetError());
            audioOutputEnabled_ = false;
            return;
        }

        audioOutputStream_ = SDL_CreateAudioStream(&spec, &spec);
        if (!audioOutputStream_) {
            SDL_Log("Failed to create audio stream: %s", SDL_GetError());
            SDL_CloseAudioDevice(audioOutputDevice_);
            audioOutputDevice_ = 0;
            audioOutputEnabled_ = false;
            return;
        }

        SDL_BindAudioStream(audioOutputDevice_, audioOutputStream_);
        SDL_SetAudioStreamGetCallback(audioOutputStream_, audioOutputCallback, this);

        audioOutputPhaseL_.store(0.0);
        audioOutputPhaseR_.store(0.0);
    }

    void cleanupAudioOutput() {
        if (audioOutputStream_) {
            SDL_DestroyAudioStream(audioOutputStream_);
            audioOutputStream_ = nullptr;
        }
        if (audioOutputDevice_) {
            SDL_CloseAudioDevice(audioOutputDevice_);
            audioOutputDevice_ = 0;
        }
    }

    static void SDLCALL audioOutputCallback(void* userdata, SDL_AudioStream* stream,
                                             int additional_amount, int /*total_amount*/) {
        mgfx::ScopedRealtimeCheck rtsanCheck;
        auto* self = static_cast<Oscilloscope*>(userdata);
        if (additional_amount <= 0 || !self->audioOutputEnabled_) return;

        // Don't output for audio file mode - it has its own playback
        if (self->signalSource_ == 7) return;

        constexpr int sampleRate = 44100;
        int frameCount = additional_amount / (2 * sizeof(float)); // stereo float32
        frameCount = std::min(frameCount, static_cast<int>(self->audioOutputBuffer_.size() / 2));
        auto& buffer = self->audioOutputBuffer_;

        double phaseL = self->audioOutputPhaseL_.load(std::memory_order_relaxed);
        double phaseR = self->audioOutputPhaseR_.load(std::memory_order_relaxed);
        double modPhase = self->audioOutputModPhase_.load(std::memory_order_relaxed);
        double phaseInc = 2.0 * M_PI * self->frequency_ * 440.0 / sampleRate; // Scale to audible
        double modPhaseInc = 2.0 * M_PI * self->modFrequency_ * 440.0 / sampleRate;
        float volume = self->audioOutputVolume_;

        for (int i = 0; i < frameCount; i++) {
            float sampleL = 0.0f;
            float sampleR = 0.0f;

            switch (self->signalSource_) {
                case 0: // Quadrature Oscillator
                    sampleL = static_cast<float>(std::sin(phaseL));
                    sampleR = static_cast<float>(std::cos(phaseR * self->freqRatio_ + self->phaseOffset_));
                    phaseL += phaseInc;
                    phaseR += phaseInc;
                    break;

                case 1: // Sine Wave
                    sampleL = static_cast<float>(std::sin(phaseL));
                    sampleR = static_cast<float>(std::sin(phaseR + self->phaseOffset_));
                    phaseL += phaseInc;
                    phaseR += phaseInc;
                    break;

                case 2: // Square Wave
                    sampleL = std::sin(phaseL) > 0.0 ? 1.0f : -1.0f;
                    sampleR = std::sin(phaseR + self->phaseOffset_) > 0.0 ? 1.0f : -1.0f;
                    phaseL += phaseInc;
                    phaseR += phaseInc;
                    break;

                case 3: // Sawtooth
                    sampleL = static_cast<float>(2.0 * std::fmod(phaseL / (2.0 * M_PI), 1.0) - 1.0);
                    sampleR = static_cast<float>(2.0 * std::fmod((phaseR + self->phaseOffset_) / (2.0 * M_PI), 1.0) - 1.0);
                    phaseL += phaseInc;
                    phaseR += phaseInc;
                    break;

                case 4: { // FM Synthesis
                    double mod = std::sin(modPhase) * self->modDepth_;
                    sampleL = static_cast<float>(std::sin(phaseL + mod));
                    sampleR = static_cast<float>(std::sin(phaseR + mod * 0.7 + self->phaseOffset_));
                    phaseL += phaseInc;
                    phaseR += phaseInc;
                    modPhase += modPhaseInc;
                    break;
                }

                case 5: { // Lissajous Pattern
                    sampleL = static_cast<float>(std::sin(phaseL));
                    sampleR = static_cast<float>(std::sin(phaseR + self->phaseOffset_));
                    phaseL += phaseInc;
                    phaseR += phaseInc * self->freqRatio_;
                    break;
                }

                case 6: { // Noise
                    sampleL = static_cast<float>(rand()) / static_cast<float>(RAND_MAX) * 2.0f - 1.0f;
                    sampleR = static_cast<float>(rand()) / static_cast<float>(RAND_MAX) * 2.0f - 1.0f;
                    break;
                }

                default:
                    break;
            }

            buffer[i * 2] = sampleL * volume;
            buffer[i * 2 + 1] = sampleR * volume;
        }

        // Wrap phases
        while (phaseL > 2.0 * M_PI * 1000.0) phaseL -= 2.0 * M_PI * 1000.0;
        while (phaseR > 2.0 * M_PI * 1000.0) phaseR -= 2.0 * M_PI * 1000.0;
        while (modPhase > 2.0 * M_PI * 1000.0) modPhase -= 2.0 * M_PI * 1000.0;

        self->audioOutputPhaseL_.store(phaseL, std::memory_order_relaxed);
        self->audioOutputPhaseR_.store(phaseR, std::memory_order_relaxed);
        self->audioOutputModPhase_.store(modPhase, std::memory_order_relaxed);

        {
            mgfx::ScopedRealtimeDisable suppress;
            SDL_PutAudioStreamData(stream, buffer.data(), frameCount * 2 * static_cast<int>(sizeof(float)));
        }
    }

    // ─────────────────────────────────────────────────────────────────────────
    // Line Vertex Generation
    // ─────────────────────────────────────────────────────────────────────────

    // Interpolate sample value at fractional index
    float sampleAt(const std::vector<float>& samples, float idx) const {
        int i0 = static_cast<int>(idx);
        int i1 = i0 + 1;
        if (i0 < 0) return samples[0];
        if (i1 >= static_cast<int>(samples.size())) return samples.back();
        float t = idx - static_cast<float>(i0);
        return samples[i0] * (1.0f - t) + samples[i1] * t;
    }

    void updateLineVertices() {
        traceUpdated_ = false;
        std::vector<LineVertex> vertices;
        vertices.reserve(kMaxLineVertices);

        const auto& triggerSrc = triggerSource_ == 0 ? samplesL_ : samplesR_;
        float rawTriggerOffset = findTriggerPoint(triggerSrc, sampleCount2_);

        // Handle trigger modes
        triggered_ = (rawTriggerOffset >= 0.0f);

        float triggerOffset = 0.0f;
        switch (triggerEnabled_ ? triggerMode_ : 0) {
            case 0: // Auto - always draw, use trigger if found
                if (triggered_) {
                    triggerOffset = rawTriggerOffset;
                    timeSinceLastTrigger_ = 0.0f;
                } else {
                    triggerOffset = 0.0f;
                }
                holdingLastTrace_ = false;
                break;

            case 1: // Normal - only draw if triggered, else hold last
                if (triggered_) {
                    triggerOffset = rawTriggerOffset;
                    timeSinceLastTrigger_ = 0.0f;
                    holdingLastTrace_ = false;
                } else {
                    holdingLastTrace_ = true;
                    return; // Keep previous frame's vertices
                }
                break;

            case 2: // Single - draw once when triggered, then hold
                if (!armed_) {
                    holdingLastTrace_ = true;
                    return; // Keep captured trace
                }
                if (!triggered_) {
                    // Waiting for trigger - don't update vertices
                    return;
                }
                // Triggered and armed - capture and disarm
                triggerOffset = rawTriggerOffset;
                timeSinceLastTrigger_ = 0.0f;
                armed_ = false;
                holdingLastTrace_ = true;
                break;
        }

        traceUpdated_ = true;
        traceTriggerOffset_ = triggerOffset;

        // Apply pre-trigger offset (show samples before trigger point)
        float preTriggerSamples = (static_cast<float>(sampleCount2_) * preTriggerPercent_ / 100.0f);
        float adjustedTrigger = std::max(0.0f, triggerOffset - preTriggerSamples);

        // Display samples from adjusted trigger point
        int displaySamples = static_cast<int>(sampleCount2_ - adjustedTrigger);

        if (displaySamples < 2) {
            lineVertexCount_ = 0;
            return;
        }

        // Generate line strip with width
        auto addLineSegment = [&](float x0, float y0, float x1, float y1, float intensity) {
            // Calculate perpendicular
            float dx = x1 - x0;
            float dy = y1 - y0;
            float len = std::sqrt(dx * dx + dy * dy);
            if (len < 0.0001f) return;

            float nx = -dy / len;
            float ny = dx / len;

            // Create quad (2 triangles)
            // Normalize line width to NDC
            float w = lineWidth_ / static_cast<float>(textureWidth_) * 2.0f;

            LineVertex v0 = {{x0 - nx * w, y0 - ny * w}, {-nx, -ny}, intensity, 0.0f};
            LineVertex v1 = {{x0 + nx * w, y0 + ny * w}, {nx, ny}, intensity, 0.0f};
            LineVertex v2 = {{x1 + nx * w, y1 + ny * w}, {nx, ny}, intensity, 0.0f};
            LineVertex v3 = {{x1 - nx * w, y1 - ny * w}, {-nx, -ny}, intensity, 0.0f};

            // Triangle 1
            vertices.push_back(v0);
            vertices.push_back(v1);
            vertices.push_back(v2);

            // Triangle 2
            vertices.push_back(v0);
            vertices.push_back(v2);
            vertices.push_back(v3);
        };

        float prevX = 0.0f, prevY = 0.0f;
        float prevX2 = 0.0f, prevY2 = 0.0f;  // For second channel in dual mode
        bool hasPrev = false;

        for (int i = 0; i < displaySamples; i++) {
            float sampleIdx = adjustedTrigger + static_cast<float>(i);
            if (sampleIdx >= static_cast<float>(sampleCount2_ - 1)) break;

            float x = 0.0f, y = 0.0f;
            float x2 = 0.0f, y2 = 0.0f;  // For second channel
            float sL = sampleAt(samplesL_, sampleIdx) * amplitude_;
            float sR = sampleAt(samplesR_, sampleIdx) * amplitude_;

            switch (displayMode_) {
                case 0: // Waveform - time on X, amplitude on Y
                    x = (static_cast<float>(i) / static_cast<float>(displaySamples - 1)) * 2.0f - 1.0f;
                    if (dualChannel_) {
                        // Dual channel: L in top half, R in bottom half
                        y = sL * 0.45f + 0.5f;   // L: scale to top half
                        x2 = x;
                        y2 = sR * 0.45f - 0.5f;  // R: scale to bottom half
                    } else {
                        y = sL;  // Single channel: full height
                    }
                    break;

                case 1: // Lissajous/XY - L on X, R on Y
                    x = sL;
                    y = sR;
                    break;

                case 2: { // Goniometer - rotated 45 degrees
                    // M/S encoding: M = (L+R)/sqrt(2), S = (L-R)/sqrt(2)
                    float m = (sL + sR) * 0.7071f;
                    float s = (sL - sR) * 0.7071f;
                    x = s;  // Side = horizontal
                    y = m;  // Mid = vertical
                    break;
                }
            }

            // Calculate intensity based on velocity (faster = dimmer in analog scopes)
            float intensity = 1.0f;
            if (hasPrev) {
                float vel = std::sqrt((x - prevX) * (x - prevX) + (y - prevY) * (y - prevY));
                intensity = std::exp(-vel * 2.0f); // Exponential falloff
                intensity = std::max(0.3f, intensity);

                addLineSegment(prevX, prevY, x, y, intensity);

                // Draw second channel in waveform dual mode
                if (displayMode_ == 0 && dualChannel_) {
                    float vel2 = std::sqrt((x2 - prevX2) * (x2 - prevX2) + (y2 - prevY2) * (y2 - prevY2));
                    float intensity2 = std::exp(-vel2 * 2.0f);
                    intensity2 = std::max(0.3f, intensity2);
                    addLineSegment(prevX2, prevY2, x2, y2, intensity2);
                }
            }

            prevX = x;
            prevY = y;
            prevX2 = x2;
            prevY2 = y2;
            hasPrev = true;
        }

        lineVertexCount_ = std::min(static_cast<int>(vertices.size()), kMaxLineVertices);

        if (lineVertexCount_ > 0) {
            wgpuQueueWriteBuffer(ctx_.queue(), lineVertexBuffer_, 0,
                                 vertices.data(), sizeof(LineVertex) * lineVertexCount_);
        }
    }

    // ─────────────────────────────────────────────────────────────────────────
    // Particle Generation (Arc-Length Parameterized)
    // ─────────────────────────────────────────────────────────────────────────

    int generateParticles() {
        // Reuse the captured GPU vertices while Normal/Single mode holds.
        // Both trace renderers use the exact same trigger decision and offset.
        if (!traceUpdated_) return particleVertexCount_;
        const float triggerOffset = traceTriggerOffset_;

        // Apply pre-trigger offset
        float preTriggerSamples = (static_cast<float>(sampleCount2_) * preTriggerPercent_ / 100.0f);
        float adjustedTrigger = std::max(0.0f, triggerOffset - preTriggerSamples);

        // Display samples from adjusted trigger point
        int displaySamples = static_cast<int>(sampleCount2_ - adjustedTrigger);

        if (displaySamples < 2) {
            return 0;
        }

        // Helper to compute position for a fractional sample index
        // channel: 0 = left (or combined), 1 = right (for dual channel waveform)
        auto getSamplePos = [&](float sampleIdx, int channel = 0) -> std::pair<float, float> {
            float sL = sampleAt(samplesL_, sampleIdx) * amplitude_;
            float sR = sampleAt(samplesR_, sampleIdx) * amplitude_;
            float x = 0.0f, y = 0.0f;

            switch (displayMode_) {
                case 0: { // Waveform
                    float localIdx = sampleIdx - adjustedTrigger;
                    x = (localIdx / static_cast<float>(displaySamples - 1)) * 2.0f - 1.0f;
                    if (dualChannel_) {
                        if (channel == 0) {
                            y = sL * 0.45f + 0.5f;  // L: top half
                        } else {
                            y = sR * 0.45f - 0.5f;  // R: bottom half
                        }
                    } else {
                        y = sL;
                    }
                    break;
                }
                case 1: // Lissajous/XY
                    x = sL;
                    y = sR;
                    break;
                case 2: { // Goniometer
                    float m = (sL + sR) * 0.7071f;
                    float s = (sL - sR) * 0.7071f;
                    x = s;
                    y = m;
                    break;
                }
            }

            // Apply view transform
            glm::vec2 offset = viewControls_.getOffset();
            float scale = viewControls_.getScale();
            x = (x - offset.x) * scale;
            y = (y - offset.y) * scale;

            return {x, y};
        };

        // Determine number of channels to render
        int numChannels = (displayMode_ == 0 && dualChannel_) ? 2 : 1;
        int particlesPerChannel = particleCount_ / numChannels;

        // Simple RNG for jitter
        auto fastRand = [](uint32_t& seed) -> float {
            seed = seed * 1664525u + 1013904223u;
            return (static_cast<float>(seed & 0xFFFFFF) / static_cast<float>(0xFFFFFF)) * 2.0f - 1.0f;
        };
        uint32_t rngSeed = static_cast<uint32_t>(time_ * 1000.0f);

        std::vector<ParticleVertex> allParticles;
        allParticles.reserve(particleCount_);

        for (int channel = 0; channel < numChannels; channel++) {
            // First pass: compute positions and cumulative arc length for this channel
            std::vector<float> arcLengths(displaySamples);
            std::vector<std::pair<float, float>> positions(displaySamples);

            arcLengths[0] = 0.0f;
            positions[0] = getSamplePos(adjustedTrigger, channel);

            int actualDisplaySamples = displaySamples;
            for (int i = 1; i < displaySamples; i++) {
                float sampleIdx = adjustedTrigger + static_cast<float>(i);
                if (sampleIdx >= static_cast<float>(sampleCount2_ - 1)) {
                    actualDisplaySamples = i;
                    break;
                }

                positions[i] = getSamplePos(sampleIdx, channel);
                float dx = positions[i].first - positions[i - 1].first;
                float dy = positions[i].second - positions[i - 1].second;
                arcLengths[i] = arcLengths[i - 1] + std::sqrt(dx * dx + dy * dy);
            }

            float totalArcLength = arcLengths[actualDisplaySamples - 1];
            if (totalArcLength < 0.001f) {
                continue; // Skip this channel if no arc length
            }

            // Second pass: distribute particles evenly along arc length
            float arcStep = totalArcLength / static_cast<float>(particlesPerChannel);
            int searchIdx = 0;

            for (int p = 0; p < particlesPerChannel; p++) {
                float targetArc = static_cast<float>(p) * arcStep;

                // Find segment containing this arc length
                while (searchIdx < actualDisplaySamples - 1 && arcLengths[searchIdx + 1] < targetArc) {
                    searchIdx++;
                }

                // Interpolate within segment
                float segmentStart = arcLengths[searchIdx];
                float segmentEnd = (searchIdx + 1 < actualDisplaySamples) ? arcLengths[searchIdx + 1] : segmentStart;
                float segmentLen = segmentEnd - segmentStart;

                float t = 0.0f;
                if (segmentLen > 0.0001f) {
                    t = (targetArc - segmentStart) / segmentLen;
                }

                int idx0 = searchIdx;
                int idx1 = std::min(searchIdx + 1, actualDisplaySamples - 1);

                float x = positions[idx0].first + t * (positions[idx1].first - positions[idx0].first);
                float y = positions[idx0].second + t * (positions[idx1].second - positions[idx0].second);

                // Calculate intensity based on local velocity (segment length)
                float localVel = segmentLen;
                float velFactor = 1.0f / (1.0f + localVel * velocityIntensity_ * 100.0f);
                float intensity = 0.4f + 0.6f * velFactor;

                // Add jitter for analog feel
                float jitterX = fastRand(rngSeed) * particleJitter_;
                float jitterY = fastRand(rngSeed) * particleJitter_;

                ParticleVertex particle;
                particle.position[0] = x + jitterX;
                particle.position[1] = y + jitterY;
                particle.intensity = intensity;
                particle.size = particleSize_ * (0.8f + 0.4f * intensity);

                allParticles.push_back(particle);
            }
        } // end channel loop

        int numParticles = static_cast<int>(allParticles.size());
        if (numParticles > 0) {
            wgpuQueueWriteBuffer(ctx_.queue(), particleVertexBuffer_, 0,
                                 allParticles.data(), sizeof(ParticleVertex) * numParticles);
        }

        particleVertexCount_ = numParticles;
        return numParticles;
    }

    // ─────────────────────────────────────────────────────────────────────────
    // Resource Creation
    // ─────────────────────────────────────────────────────────────────────────

    void createPhosphorResources() {
        WGPUDevice device = ctx_.device();

        textureWidth_ = static_cast<uint32_t>(window_->pixelWidth());
        textureHeight_ = static_cast<uint32_t>(window_->pixelHeight());
        if (textureWidth_ == 0) textureWidth_ = 1;
        if (textureHeight_ == 0) textureHeight_ = 1;

        // Phosphor textures (HDR for accumulation)
        WGPUTextureDescriptor texDesc = {};
        texDesc.size = {textureWidth_, textureHeight_, 1};
        texDesc.mipLevelCount = 1;
        texDesc.sampleCount = 1;
        texDesc.dimension = WGPUTextureDimension_2D;
        texDesc.format = WGPUTextureFormat_RGBA16Float;
        texDesc.usage = WGPUTextureUsage_RenderAttachment | WGPUTextureUsage_TextureBinding;

        phosphorTextureA_ = wgpuDeviceCreateTexture(device, &texDesc);
        phosphorTextureB_ = wgpuDeviceCreateTexture(device, &texDesc);

        WGPUTextureViewDescriptor viewDesc = {};
        viewDesc.format = WGPUTextureFormat_RGBA16Float;
        viewDesc.dimension = WGPUTextureViewDimension_2D;
        viewDesc.mipLevelCount = 1;
        viewDesc.arrayLayerCount = 1;

        phosphorViewA_ = wgpuTextureCreateView(phosphorTextureA_, &viewDesc);
        phosphorViewB_ = wgpuTextureCreateView(phosphorTextureB_, &viewDesc);

        // MSAA texture if needed
        if (sampleCount_ > 1) {
            WGPUTextureDescriptor msaaDesc = texDesc;
            msaaDesc.sampleCount = static_cast<uint32_t>(sampleCount_);
            msaaDesc.usage = WGPUTextureUsage_RenderAttachment;
            msaaTexture_ = wgpuDeviceCreateTexture(device, &msaaDesc);
            msaaView_ = wgpuTextureCreateView(msaaTexture_, &viewDesc);
        }
    }

    void releasePhosphorResources() {
        if (msaaView_) { wgpuTextureViewRelease(msaaView_); msaaView_ = nullptr; }
        if (msaaTexture_) { wgpuTextureRelease(msaaTexture_); msaaTexture_ = nullptr; }
        if (phosphorViewB_) { wgpuTextureViewRelease(phosphorViewB_); phosphorViewB_ = nullptr; }
        if (phosphorTextureB_) { wgpuTextureRelease(phosphorTextureB_); phosphorTextureB_ = nullptr; }
        if (phosphorViewA_) { wgpuTextureViewRelease(phosphorViewA_); phosphorViewA_ = nullptr; }
        if (phosphorTextureA_) { wgpuTextureRelease(phosphorTextureA_); phosphorTextureA_ = nullptr; }
    }

    void recreateTextures(int w, int h) {
        releaseCRTBindGroups();
        releaseBlitBindGroups();
        releasePhosphorResources();

        textureWidth_ = static_cast<uint32_t>(w);
        textureHeight_ = static_cast<uint32_t>(h);

        createPhosphorResources();
        createBlitBindGroups();
        createCRTBindGroups();

        if (bloom_) {
            bloom_->resize(w, h);
        }
    }

    void createLinePipeline() {
        WGPUDevice device = ctx_.device();

        // Shader for anti-aliased lines
        const char* shaderSource = R"(
struct Uniforms {
    color: vec3f,
    intensity: f32,
    viewOffset: vec2f,
    viewScale: f32,
    padding: f32,
}

@group(0) @binding(0) var<uniform> uniforms: Uniforms;

struct VertexInput {
    @location(0) position: vec2f,
    @location(1) normal: vec2f,
    @location(2) intensity: f32,
}

struct VertexOutput {
    @builtin(position) position: vec4f,
    @location(0) normal: vec2f,
    @location(1) intensity: f32,
}

@vertex
fn vs_main(in: VertexInput) -> VertexOutput {
    var out: VertexOutput;

    // Apply view transform
    var pos = in.position;
    pos = (pos - uniforms.viewOffset) * uniforms.viewScale;

    out.position = vec4f(pos, 0.0, 1.0);
    out.normal = in.normal;
    out.intensity = in.intensity;
    return out;
}

@fragment
fn fs_main(in: VertexOutput) -> @location(0) vec4f {
    // Anti-aliasing based on distance from line center
    let dist = length(in.normal);
    let aa = 1.0 - smoothstep(0.0, 1.0, dist);

    // Glow falloff
    let glow = exp(-dist * dist * 2.0);

    // Combine intensity with anti-aliasing
    let finalIntensity = uniforms.intensity * in.intensity * (aa * 0.8 + glow * 0.2);

    return vec4f(uniforms.color * finalIntensity, aa);
}
)";

        WGPUShaderSourceWGSL wgslSource = {};
        wgslSource.chain.sType = WGPUSType_ShaderSourceWGSL;
        wgslSource.code = toStringView(shaderSource);

        WGPUShaderModuleDescriptor shaderDesc = {};
        shaderDesc.nextInChain = &wgslSource.chain;
        lineShader_ = wgpuDeviceCreateShaderModule(device, &shaderDesc);

        // Vertex buffer
        WGPUBufferDescriptor vbDesc = {};
        vbDesc.size = sizeof(LineVertex) * kMaxLineVertices;
        vbDesc.usage = WGPUBufferUsage_Vertex | WGPUBufferUsage_CopyDst;
        lineVertexBuffer_ = wgpuDeviceCreateBuffer(device, &vbDesc);

        // Uniform buffer
        WGPUBufferDescriptor ubDesc = {};
        ubDesc.size = 32; // 3 floats color + 1 intensity + 2 offset + 1 scale + 1 padding
        ubDesc.usage = WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst;
        lineUniformBuffer_ = wgpuDeviceCreateBuffer(device, &ubDesc);

        // Bind group layout
        WGPUBindGroupLayoutEntry layoutEntry = {};
        layoutEntry.binding = 0;
        layoutEntry.visibility = WGPUShaderStage_Vertex | WGPUShaderStage_Fragment;
        layoutEntry.buffer.type = WGPUBufferBindingType_Uniform;

        WGPUBindGroupLayoutDescriptor layoutDesc = {};
        layoutDesc.entryCount = 1;
        layoutDesc.entries = &layoutEntry;
        lineBindGroupLayout_ = wgpuDeviceCreateBindGroupLayout(device, &layoutDesc);

        WGPUPipelineLayoutDescriptor plDesc = {};
        plDesc.bindGroupLayoutCount = 1;
        plDesc.bindGroupLayouts = &lineBindGroupLayout_;
        WGPUPipelineLayout pipelineLayout = wgpuDeviceCreatePipelineLayout(device, &plDesc);

        // Vertex layout
        WGPUVertexAttribute attrs[3] = {};
        attrs[0].format = WGPUVertexFormat_Float32x2;
        attrs[0].offset = offsetof(LineVertex, position);
        attrs[0].shaderLocation = 0;
        attrs[1].format = WGPUVertexFormat_Float32x2;
        attrs[1].offset = offsetof(LineVertex, normal);
        attrs[1].shaderLocation = 1;
        attrs[2].format = WGPUVertexFormat_Float32;
        attrs[2].offset = offsetof(LineVertex, intensity);
        attrs[2].shaderLocation = 2;

        WGPUVertexBufferLayout vertexLayout = {};
        vertexLayout.arrayStride = sizeof(LineVertex);
        vertexLayout.stepMode = WGPUVertexStepMode_Vertex;
        vertexLayout.attributeCount = 3;
        vertexLayout.attributes = attrs;

        // Blending for additive phosphor
        WGPUBlendState blendState = {};
        blendState.color.srcFactor = WGPUBlendFactor_SrcAlpha;
        blendState.color.dstFactor = WGPUBlendFactor_One; // Additive
        blendState.color.operation = WGPUBlendOperation_Add;
        blendState.alpha.srcFactor = WGPUBlendFactor_One;
        blendState.alpha.dstFactor = WGPUBlendFactor_One;
        blendState.alpha.operation = WGPUBlendOperation_Add;

        WGPUColorTargetState colorTarget = {};
        colorTarget.format = WGPUTextureFormat_RGBA16Float;
        colorTarget.blend = &blendState;
        colorTarget.writeMask = WGPUColorWriteMask_All;

        WGPUFragmentState fragment = {};
        fragment.module = lineShader_;
        fragment.entryPoint = toStringView("fs_main");
        fragment.targetCount = 1;
        fragment.targets = &colorTarget;

        WGPURenderPipelineDescriptor pipelineDesc = {};
        pipelineDesc.layout = pipelineLayout;
        pipelineDesc.vertex.module = lineShader_;
        pipelineDesc.vertex.entryPoint = toStringView("vs_main");
        pipelineDesc.vertex.bufferCount = 1;
        pipelineDesc.vertex.buffers = &vertexLayout;
        pipelineDesc.primitive.topology = WGPUPrimitiveTopology_TriangleList;
        pipelineDesc.multisample.count = static_cast<uint32_t>(sampleCount_);
        pipelineDesc.multisample.mask = ~0u;
        pipelineDesc.fragment = &fragment;

        linePipeline_ = wgpuDeviceCreateRenderPipeline(device, &pipelineDesc);
        wgpuPipelineLayoutRelease(pipelineLayout);

        // Bind group
        WGPUBindGroupEntry bindEntry = {};
        bindEntry.binding = 0;
        bindEntry.buffer = lineUniformBuffer_;
        bindEntry.size = 32;

        WGPUBindGroupDescriptor bgDesc = {};
        bgDesc.layout = lineBindGroupLayout_;
        bgDesc.entryCount = 1;
        bgDesc.entries = &bindEntry;
        lineBindGroup_ = wgpuDeviceCreateBindGroup(device, &bgDesc);
    }

    void releaseLinePipeline() {
        if (lineBindGroup_) { wgpuBindGroupRelease(lineBindGroup_); lineBindGroup_ = nullptr; }
        if (lineBindGroupLayout_) { wgpuBindGroupLayoutRelease(lineBindGroupLayout_); lineBindGroupLayout_ = nullptr; }
        if (linePipeline_) { wgpuRenderPipelineRelease(linePipeline_); linePipeline_ = nullptr; }
        if (lineUniformBuffer_) { wgpuBufferRelease(lineUniformBuffer_); lineUniformBuffer_ = nullptr; }
        if (lineVertexBuffer_) { wgpuBufferRelease(lineVertexBuffer_); lineVertexBuffer_ = nullptr; }
        if (lineShader_) { wgpuShaderModuleRelease(lineShader_); lineShader_ = nullptr; }
    }

    void recreateLinePipeline() {
        releaseLinePipeline();
        createLinePipeline();
    }

    void createBlitPipeline() {
        WGPUDevice device = ctx_.device();

        // Blit shader with decay
        const char* shaderSource = R"(
struct BlitUniforms {
    decay: f32,
    padding: vec3f,
}

@group(0) @binding(0) var inputTexture: texture_2d<f32>;
@group(0) @binding(1) var inputSampler: sampler;
@group(0) @binding(2) var<uniform> uniforms: BlitUniforms;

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
        vec2f(0.0, 1.0), vec2f(1.0, 1.0), vec2f(1.0, 0.0),
        vec2f(0.0, 1.0), vec2f(1.0, 0.0), vec2f(0.0, 0.0)
    );

    var out: VertexOutput;
    out.position = vec4f(positions[vertexIndex], 0.0, 1.0);
    out.uv = uvs[vertexIndex];
    return out;
}

@fragment
fn fs_main(in: VertexOutput) -> @location(0) vec4f {
    let color = textureSample(inputTexture, inputSampler, in.uv);
    return color * uniforms.decay;
}
)";

        WGPUShaderSourceWGSL wgslSource = {};
        wgslSource.chain.sType = WGPUSType_ShaderSourceWGSL;
        wgslSource.code = toStringView(shaderSource);

        WGPUShaderModuleDescriptor shaderDesc = {};
        shaderDesc.nextInChain = &wgslSource.chain;
        blitShader_ = wgpuDeviceCreateShaderModule(device, &shaderDesc);

        // Uniform buffer (32 bytes for alignment)
        WGPUBufferDescriptor ubDesc = {};
        ubDesc.size = 32;
        ubDesc.usage = WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst;
        blitUniformBuffer_ = wgpuDeviceCreateBuffer(device, &ubDesc);

        // Sampler
        WGPUSamplerDescriptor samplerDesc = {};
        samplerDesc.addressModeU = WGPUAddressMode_ClampToEdge;
        samplerDesc.addressModeV = WGPUAddressMode_ClampToEdge;
        samplerDesc.magFilter = WGPUFilterMode_Linear;
        samplerDesc.minFilter = WGPUFilterMode_Linear;
        samplerDesc.maxAnisotropy = 1;
        blitSampler_ = wgpuDeviceCreateSampler(device, &samplerDesc);

        // Bind group layout
        WGPUBindGroupLayoutEntry entries[3] = {};
        entries[0].binding = 0;
        entries[0].visibility = WGPUShaderStage_Fragment;
        entries[0].texture.sampleType = WGPUTextureSampleType_Float;
        entries[0].texture.viewDimension = WGPUTextureViewDimension_2D;

        entries[1].binding = 1;
        entries[1].visibility = WGPUShaderStage_Fragment;
        entries[1].sampler.type = WGPUSamplerBindingType_Filtering;

        entries[2].binding = 2;
        entries[2].visibility = WGPUShaderStage_Fragment;
        entries[2].buffer.type = WGPUBufferBindingType_Uniform;

        WGPUBindGroupLayoutDescriptor layoutDesc = {};
        layoutDesc.entryCount = 3;
        layoutDesc.entries = entries;
        blitBindGroupLayout_ = wgpuDeviceCreateBindGroupLayout(device, &layoutDesc);

        WGPUPipelineLayoutDescriptor plDesc = {};
        plDesc.bindGroupLayoutCount = 1;
        plDesc.bindGroupLayouts = &blitBindGroupLayout_;
        WGPUPipelineLayout pipelineLayout = wgpuDeviceCreatePipelineLayout(device, &plDesc);

        // Pipeline for decay pass (to phosphor texture)
        WGPUColorTargetState colorTarget = {};
        colorTarget.format = WGPUTextureFormat_RGBA16Float;
        colorTarget.writeMask = WGPUColorWriteMask_All;

        WGPUFragmentState fragment = {};
        fragment.module = blitShader_;
        fragment.entryPoint = toStringView("fs_main");
        fragment.targetCount = 1;
        fragment.targets = &colorTarget;

        WGPURenderPipelineDescriptor pipelineDesc = {};
        pipelineDesc.layout = pipelineLayout;
        pipelineDesc.vertex.module = blitShader_;
        pipelineDesc.vertex.entryPoint = toStringView("vs_main");
        pipelineDesc.primitive.topology = WGPUPrimitiveTopology_TriangleList;
        pipelineDesc.multisample.count = static_cast<uint32_t>(sampleCount_);
        pipelineDesc.multisample.mask = ~0u;
        pipelineDesc.fragment = &fragment;

        blitPipeline_ = wgpuDeviceCreateRenderPipeline(device, &pipelineDesc);

        // Pipeline for final blit (to bloom HDR texture with depth)
        WGPUColorTargetState bloomTarget = {};
        bloomTarget.format = mgfx::BloomEffect::kHDRFormat;
        bloomTarget.writeMask = WGPUColorWriteMask_All;

        WGPUFragmentState bloomFragment = {};
        bloomFragment.module = blitShader_;
        bloomFragment.entryPoint = toStringView("fs_main");
        bloomFragment.targetCount = 1;
        bloomFragment.targets = &bloomTarget;

        // Bloom render pass has depth stencil, so pipeline needs to match
        WGPUDepthStencilState depthState = {};
        depthState.format = WGPUTextureFormat_Depth24Plus;
        depthState.depthWriteEnabled = WGPUOptionalBool_False;
        depthState.depthCompare = WGPUCompareFunction_Always;

        WGPURenderPipelineDescriptor bloomPipelineDesc = {};
        bloomPipelineDesc.layout = pipelineLayout;
        bloomPipelineDesc.vertex.module = blitShader_;
        bloomPipelineDesc.vertex.entryPoint = toStringView("vs_main");
        bloomPipelineDesc.primitive.topology = WGPUPrimitiveTopology_TriangleList;
        bloomPipelineDesc.depthStencil = &depthState;
        bloomPipelineDesc.multisample.count = static_cast<uint32_t>(sampleCount_);
        bloomPipelineDesc.multisample.mask = ~0u;
        bloomPipelineDesc.fragment = &bloomFragment;

        finalBlitPipeline_ = wgpuDeviceCreateRenderPipeline(device, &bloomPipelineDesc);

        wgpuPipelineLayoutRelease(pipelineLayout);

        createBlitBindGroups();
    }

    void createBlitBindGroups() {
        WGPUDevice device = ctx_.device();

        // Bind group A (sample from A)
        WGPUBindGroupEntry entriesA[3] = {};
        entriesA[0].binding = 0;
        entriesA[0].textureView = phosphorViewA_;
        entriesA[1].binding = 1;
        entriesA[1].sampler = blitSampler_;
        entriesA[2].binding = 2;
        entriesA[2].buffer = blitUniformBuffer_;
        entriesA[2].size = 32;

        WGPUBindGroupDescriptor bgDescA = {};
        bgDescA.layout = blitBindGroupLayout_;
        bgDescA.entryCount = 3;
        bgDescA.entries = entriesA;
        blitBindGroupA_ = wgpuDeviceCreateBindGroup(device, &bgDescA);
        finalBlitBindGroupA_ = wgpuDeviceCreateBindGroup(device, &bgDescA);

        // Bind group B (sample from B)
        WGPUBindGroupEntry entriesB[3] = {};
        entriesB[0].binding = 0;
        entriesB[0].textureView = phosphorViewB_;
        entriesB[1].binding = 1;
        entriesB[1].sampler = blitSampler_;
        entriesB[2].binding = 2;
        entriesB[2].buffer = blitUniformBuffer_;
        entriesB[2].size = 32;

        WGPUBindGroupDescriptor bgDescB = {};
        bgDescB.layout = blitBindGroupLayout_;
        bgDescB.entryCount = 3;
        bgDescB.entries = entriesB;
        blitBindGroupB_ = wgpuDeviceCreateBindGroup(device, &bgDescB);
        finalBlitBindGroupB_ = wgpuDeviceCreateBindGroup(device, &bgDescB);
    }

    void releaseBlitBindGroups() {
        if (finalBlitBindGroupB_) { wgpuBindGroupRelease(finalBlitBindGroupB_); finalBlitBindGroupB_ = nullptr; }
        if (finalBlitBindGroupA_) { wgpuBindGroupRelease(finalBlitBindGroupA_); finalBlitBindGroupA_ = nullptr; }
        if (blitBindGroupB_) { wgpuBindGroupRelease(blitBindGroupB_); blitBindGroupB_ = nullptr; }
        if (blitBindGroupA_) { wgpuBindGroupRelease(blitBindGroupA_); blitBindGroupA_ = nullptr; }
    }

    void releaseBlitPipeline() {
        releaseBlitBindGroups();
        if (finalBlitPipeline_) { wgpuRenderPipelineRelease(finalBlitPipeline_); finalBlitPipeline_ = nullptr; }
        if (blitBindGroupLayout_) { wgpuBindGroupLayoutRelease(blitBindGroupLayout_); blitBindGroupLayout_ = nullptr; }
        if (blitPipeline_) { wgpuRenderPipelineRelease(blitPipeline_); blitPipeline_ = nullptr; }
        if (blitSampler_) { wgpuSamplerRelease(blitSampler_); blitSampler_ = nullptr; }
        if (blitUniformBuffer_) { wgpuBufferRelease(blitUniformBuffer_); blitUniformBuffer_ = nullptr; }
        if (blitShader_) { wgpuShaderModuleRelease(blitShader_); blitShader_ = nullptr; }
    }

    void createGridPipeline() {
        WGPUDevice device = ctx_.device();

        const char* shaderSource = R"(
struct GridUniforms {
    color: vec4f,
    divisions: f32,
    viewOffset: vec2f,
    viewScale: f32,
}

@group(0) @binding(0) var<uniform> uniforms: GridUniforms;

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

    var out: VertexOutput;
    out.position = vec4f(positions[vertexIndex], 0.0, 1.0);
    out.uv = positions[vertexIndex] * 0.5 + 0.5;
    return out;
}

@fragment
fn fs_main(in: VertexOutput) -> @location(0) vec4f {
    // Transform UV by view
    var uv = (in.uv - 0.5) * 2.0;
    uv = (uv / uniforms.viewScale) + uniforms.viewOffset;
    uv = uv * 0.5 + 0.5;

    let gridUV = uv * uniforms.divisions;
    let gridLines = abs(fract(gridUV - 0.5) - 0.5);
    let lineWidth = 0.003 * uniforms.divisions;  // Thin lines

    let gridMask = 1.0 - smoothstep(lineWidth * 0.5, lineWidth, min(gridLines.x, gridLines.y));

    // Center crosshairs (slightly thicker)
    let centerUV = abs(uv - 0.5) * 2.0;
    let centerMask = 1.0 - smoothstep(0.002, 0.004, min(centerUV.x, centerUV.y));

    let alpha = max(gridMask * 0.5, centerMask) * uniforms.color.a;

    return vec4f(uniforms.color.rgb, alpha);
}
)";

        WGPUShaderSourceWGSL wgslSource = {};
        wgslSource.chain.sType = WGPUSType_ShaderSourceWGSL;
        wgslSource.code = toStringView(shaderSource);

        WGPUShaderModuleDescriptor shaderDesc = {};
        shaderDesc.nextInChain = &wgslSource.chain;
        gridShader_ = wgpuDeviceCreateShaderModule(device, &shaderDesc);

        // Uniform buffer (48 bytes to match WGSL alignment)
        WGPUBufferDescriptor ubDesc = {};
        ubDesc.size = 48;
        ubDesc.usage = WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst;
        gridUniformBuffer_ = wgpuDeviceCreateBuffer(device, &ubDesc);

        // Bind group layout
        WGPUBindGroupLayoutEntry layoutEntry = {};
        layoutEntry.binding = 0;
        layoutEntry.visibility = WGPUShaderStage_Vertex | WGPUShaderStage_Fragment;
        layoutEntry.buffer.type = WGPUBufferBindingType_Uniform;

        WGPUBindGroupLayoutDescriptor layoutDesc = {};
        layoutDesc.entryCount = 1;
        layoutDesc.entries = &layoutEntry;
        gridBindGroupLayout_ = wgpuDeviceCreateBindGroupLayout(device, &layoutDesc);

        WGPUPipelineLayoutDescriptor plDesc = {};
        plDesc.bindGroupLayoutCount = 1;
        plDesc.bindGroupLayouts = &gridBindGroupLayout_;
        WGPUPipelineLayout pipelineLayout = wgpuDeviceCreatePipelineLayout(device, &plDesc);

        // Blending
        WGPUBlendState blendState = {};
        blendState.color.srcFactor = WGPUBlendFactor_SrcAlpha;
        blendState.color.dstFactor = WGPUBlendFactor_OneMinusSrcAlpha;
        blendState.color.operation = WGPUBlendOperation_Add;
        blendState.alpha.srcFactor = WGPUBlendFactor_One;
        blendState.alpha.dstFactor = WGPUBlendFactor_OneMinusSrcAlpha;
        blendState.alpha.operation = WGPUBlendOperation_Add;

        WGPUColorTargetState colorTarget = {};
        colorTarget.format = WGPUTextureFormat_RGBA16Float;
        colorTarget.blend = &blendState;
        colorTarget.writeMask = WGPUColorWriteMask_All;

        WGPUFragmentState fragment = {};
        fragment.module = gridShader_;
        fragment.entryPoint = toStringView("fs_main");
        fragment.targetCount = 1;
        fragment.targets = &colorTarget;

        WGPURenderPipelineDescriptor pipelineDesc = {};
        pipelineDesc.layout = pipelineLayout;
        pipelineDesc.vertex.module = gridShader_;
        pipelineDesc.vertex.entryPoint = toStringView("vs_main");
        pipelineDesc.primitive.topology = WGPUPrimitiveTopology_TriangleList;
        pipelineDesc.multisample.count = static_cast<uint32_t>(sampleCount_);
        pipelineDesc.multisample.mask = ~0u;
        pipelineDesc.fragment = &fragment;

        gridPipeline_ = wgpuDeviceCreateRenderPipeline(device, &pipelineDesc);
        wgpuPipelineLayoutRelease(pipelineLayout);

        // Bind group
        WGPUBindGroupEntry bindEntry = {};
        bindEntry.binding = 0;
        bindEntry.buffer = gridUniformBuffer_;
        bindEntry.size = 48;

        WGPUBindGroupDescriptor bgDesc = {};
        bgDesc.layout = gridBindGroupLayout_;
        bgDesc.entryCount = 1;
        bgDesc.entries = &bindEntry;
        gridBindGroup_ = wgpuDeviceCreateBindGroup(device, &bgDesc);
    }

    void releaseGridPipeline() {
        if (gridBindGroup_) { wgpuBindGroupRelease(gridBindGroup_); gridBindGroup_ = nullptr; }
        if (gridBindGroupLayout_) { wgpuBindGroupLayoutRelease(gridBindGroupLayout_); gridBindGroupLayout_ = nullptr; }
        if (gridPipeline_) { wgpuRenderPipelineRelease(gridPipeline_); gridPipeline_ = nullptr; }
        if (gridUniformBuffer_) { wgpuBufferRelease(gridUniformBuffer_); gridUniformBuffer_ = nullptr; }
        if (gridShader_) { wgpuShaderModuleRelease(gridShader_); gridShader_ = nullptr; }
    }

    void createCRTPipeline() {
        WGPUDevice device = ctx_.device();

        const char* shaderSource = R"(
struct CRTUniforms {
    resolution: vec2f,
    time: f32,
    scanlineIntensity: f32,
    curvature: f32,
    chromatic: f32,
    vignette: f32,
    flicker: f32,
}

@group(0) @binding(0) var inputTexture: texture_2d<f32>;
@group(0) @binding(1) var inputSampler: sampler;
@group(0) @binding(2) var<uniform> uniforms: CRTUniforms;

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

    var out: VertexOutput;
    out.position = vec4f(positions[vertexIndex], 0.0, 1.0);
    out.uv = positions[vertexIndex] * 0.5 + 0.5;
    return out;
}

// Barrel distortion for CRT curvature
fn barrelDistort(uv: vec2f, amount: f32) -> vec2f {
    let centered = uv - 0.5;
    let r2 = dot(centered, centered);
    let distorted = centered * (1.0 + amount * r2);
    return distorted + 0.5;
}

@fragment
fn fs_main(in: VertexOutput) -> @location(0) vec4f {
    // Apply barrel distortion (CRT curvature)
    let uv = barrelDistort(in.uv, uniforms.curvature * 4.0);

    // Chromatic aberration - separate RGB channels with clamped UVs
    let caOffset = uniforms.chromatic;
    let uvR = clamp(barrelDistort(in.uv, uniforms.curvature * 4.0 - caOffset), vec2f(0.0), vec2f(1.0));
    let uvG = clamp(uv, vec2f(0.0), vec2f(1.0));
    let uvB = clamp(barrelDistort(in.uv, uniforms.curvature * 4.0 + caOffset), vec2f(0.0), vec2f(1.0));

    let r = textureSample(inputTexture, inputSampler, uvR).r;
    let g = textureSample(inputTexture, inputSampler, uvG).g;
    let b = textureSample(inputTexture, inputSampler, uvB).b;
    var color = vec3f(r, g, b);

    // Black out areas outside the curved screen
    let outOfBounds = step(1.0, max(abs(uv.x - 0.5) * 2.0, abs(uv.y - 0.5) * 2.0));
    color *= 1.0 - outOfBounds;

    // Scanlines
    let scanline = sin(uv.y * uniforms.resolution.y * 3.14159) * 0.5 + 0.5;
    let scanlineMask = 1.0 - uniforms.scanlineIntensity * (1.0 - scanline);
    color *= scanlineMask;

    // Screen flicker
    let flicker = 1.0 - uniforms.flicker * (0.5 + 0.5 * sin(uniforms.time * 60.0));
    color *= flicker;

    // Vignette
    let centered = uv - 0.5;
    let vignetteFactor = 1.0 - dot(centered, centered) * uniforms.vignette * 2.0;
    color *= max(vignetteFactor, 0.0);

    return vec4f(color, 1.0);
}
)";

        WGPUShaderSourceWGSL wgslSource = {};
        wgslSource.chain.sType = WGPUSType_ShaderSourceWGSL;
        wgslSource.code = toStringView(shaderSource);

        WGPUShaderModuleDescriptor shaderDesc = {};
        shaderDesc.nextInChain = &wgslSource.chain;
        crtShader_ = wgpuDeviceCreateShaderModule(device, &shaderDesc);

        // Uniform buffer (32 bytes)
        WGPUBufferDescriptor ubDesc = {};
        ubDesc.size = 32;
        ubDesc.usage = WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst;
        crtUniformBuffer_ = wgpuDeviceCreateBuffer(device, &ubDesc);

        // Bind group layout
        WGPUBindGroupLayoutEntry layoutEntries[3] = {};
        layoutEntries[0].binding = 0;
        layoutEntries[0].visibility = WGPUShaderStage_Fragment;
        layoutEntries[0].texture.sampleType = WGPUTextureSampleType_Float;
        layoutEntries[0].texture.viewDimension = WGPUTextureViewDimension_2D;

        layoutEntries[1].binding = 1;
        layoutEntries[1].visibility = WGPUShaderStage_Fragment;
        layoutEntries[1].sampler.type = WGPUSamplerBindingType_Filtering;

        layoutEntries[2].binding = 2;
        layoutEntries[2].visibility = WGPUShaderStage_Fragment;
        layoutEntries[2].buffer.type = WGPUBufferBindingType_Uniform;

        WGPUBindGroupLayoutDescriptor layoutDesc = {};
        layoutDesc.entryCount = 3;
        layoutDesc.entries = layoutEntries;
        crtBindGroupLayout_ = wgpuDeviceCreateBindGroupLayout(device, &layoutDesc);

        WGPUPipelineLayoutDescriptor plDesc = {};
        plDesc.bindGroupLayoutCount = 1;
        plDesc.bindGroupLayouts = &crtBindGroupLayout_;
        WGPUPipelineLayout pipelineLayout = wgpuDeviceCreatePipelineLayout(device, &plDesc);

        // Use RGBA16Float to match bloom input format
        WGPUColorTargetState colorTarget = {};
        colorTarget.format = WGPUTextureFormat_RGBA16Float;
        colorTarget.writeMask = WGPUColorWriteMask_All;

        WGPUFragmentState fragment = {};
        fragment.module = crtShader_;
        fragment.entryPoint = toStringView("fs_main");
        fragment.targetCount = 1;
        fragment.targets = &colorTarget;

        WGPUDepthStencilState depthState = {};
        depthState.format = WGPUTextureFormat_Depth24Plus;
        depthState.depthWriteEnabled = WGPUOptionalBool_False;
        depthState.depthCompare = WGPUCompareFunction_Always;

        WGPURenderPipelineDescriptor pipelineDesc = {};
        pipelineDesc.layout = pipelineLayout;
        pipelineDesc.vertex.module = crtShader_;
        pipelineDesc.vertex.entryPoint = toStringView("vs_main");
        pipelineDesc.primitive.topology = WGPUPrimitiveTopology_TriangleList;
        pipelineDesc.multisample.count = static_cast<uint32_t>(sampleCount_);
        pipelineDesc.multisample.mask = ~0u;
        pipelineDesc.fragment = &fragment;
        pipelineDesc.depthStencil = &depthState;

        crtPipeline_ = wgpuDeviceCreateRenderPipeline(device, &pipelineDesc);
        wgpuPipelineLayoutRelease(pipelineLayout);

        // Create bind groups for both phosphor textures
        createCRTBindGroups();
    }

    void releaseCRTBindGroups() {
        if (crtBindGroupA_) { wgpuBindGroupRelease(crtBindGroupA_); crtBindGroupA_ = nullptr; }
        if (crtBindGroupB_) { wgpuBindGroupRelease(crtBindGroupB_); crtBindGroupB_ = nullptr; }
    }

    void createCRTBindGroups() {
        WGPUDevice device = ctx_.device();

        WGPUBindGroupEntry bindEntries[3] = {};
        bindEntries[0].binding = 0;
        bindEntries[1].binding = 1;
        bindEntries[1].sampler = blitSampler_;
        bindEntries[2].binding = 2;
        bindEntries[2].buffer = crtUniformBuffer_;
        bindEntries[2].size = 32;

        WGPUBindGroupDescriptor bgDesc = {};
        bgDesc.layout = crtBindGroupLayout_;
        bgDesc.entryCount = 3;
        bgDesc.entries = bindEntries;

        bindEntries[0].textureView = phosphorViewA_;
        crtBindGroupA_ = wgpuDeviceCreateBindGroup(device, &bgDesc);

        bindEntries[0].textureView = phosphorViewB_;
        crtBindGroupB_ = wgpuDeviceCreateBindGroup(device, &bgDesc);
    }

    void releaseCRTPipeline() {
        releaseCRTBindGroups();
        if (crtBindGroupLayout_) { wgpuBindGroupLayoutRelease(crtBindGroupLayout_); crtBindGroupLayout_ = nullptr; }
        if (crtPipeline_) { wgpuRenderPipelineRelease(crtPipeline_); crtPipeline_ = nullptr; }
        if (crtUniformBuffer_) { wgpuBufferRelease(crtUniformBuffer_); crtUniformBuffer_ = nullptr; }
        if (crtShader_) { wgpuShaderModuleRelease(crtShader_); crtShader_ = nullptr; }
    }

    void createParticlePipeline() {
        WGPUDevice device = ctx_.device();

        // Particle shader - renders soft glowing dots with Gaussian falloff
        const char* shaderSource = R"(
struct ParticleUniforms {
    color: vec3f,
    intensity: f32,
}

@group(0) @binding(0) var<uniform> uniforms: ParticleUniforms;

struct VertexInput {
    @location(0) position: vec2f,
    @location(1) intensity: f32,
    @location(2) size: f32,
    @builtin(vertex_index) vertexIndex: u32,
}

struct VertexOutput {
    @builtin(position) position: vec4f,
    @location(0) uv: vec2f,
    @location(1) intensity: f32,
}

@vertex
fn vs_main(in: VertexInput) -> VertexOutput {
    // Expand point to quad (6 vertices per particle for 2 triangles)
    let quadIndex = in.vertexIndex % 6u;
    var quadOffset: vec2f;
    switch (quadIndex) {
        case 0u: { quadOffset = vec2f(-1.0, -1.0); }
        case 1u: { quadOffset = vec2f( 1.0, -1.0); }
        case 2u: { quadOffset = vec2f( 1.0,  1.0); }
        case 3u: { quadOffset = vec2f(-1.0, -1.0); }
        case 4u: { quadOffset = vec2f( 1.0,  1.0); }
        case 5u: { quadOffset = vec2f(-1.0,  1.0); }
        default: { quadOffset = vec2f(0.0, 0.0); }
    }

    // Scale by particle size (in NDC units, roughly pixels/1000)
    let pixelSize = in.size * 0.002;
    let offset = quadOffset * pixelSize;

    var out: VertexOutput;
    out.position = vec4f(in.position + offset, 0.0, 1.0);
    out.uv = quadOffset;
    out.intensity = in.intensity;
    return out;
}

@fragment
fn fs_main(in: VertexOutput) -> @location(0) vec4f {
    // Gaussian falloff for soft glow
    let dist = length(in.uv);
    let falloff = exp(-dist * dist * 2.0);

    // Combine with particle intensity and global intensity
    let brightness = falloff * in.intensity * uniforms.intensity;

    return vec4f(uniforms.color * brightness, brightness);
}
)";

        WGPUShaderSourceWGSL wgslSource = {};
        wgslSource.chain.sType = WGPUSType_ShaderSourceWGSL;
        wgslSource.code = toStringView(shaderSource);

        WGPUShaderModuleDescriptor shaderDesc = {};
        shaderDesc.nextInChain = &wgslSource.chain;
        particleShader_ = wgpuDeviceCreateShaderModule(device, &shaderDesc);

        // Vertex buffer for particles (each particle = 1 vertex, expanded to quad in shader)
        WGPUBufferDescriptor vbDesc = {};
        vbDesc.size = kMaxParticles * sizeof(ParticleVertex);
        vbDesc.usage = WGPUBufferUsage_Vertex | WGPUBufferUsage_CopyDst;
        particleVertexBuffer_ = wgpuDeviceCreateBuffer(device, &vbDesc);

        // Uniform buffer (16 bytes: vec3 color + float intensity)
        WGPUBufferDescriptor ubDesc = {};
        ubDesc.size = 32;  // Padded to 16-byte alignment
        ubDesc.usage = WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst;
        particleUniformBuffer_ = wgpuDeviceCreateBuffer(device, &ubDesc);

        // Vertex buffer layout
        WGPUVertexAttribute attributes[3] = {};
        attributes[0].format = WGPUVertexFormat_Float32x2;  // position
        attributes[0].offset = 0;
        attributes[0].shaderLocation = 0;
        attributes[1].format = WGPUVertexFormat_Float32;    // intensity
        attributes[1].offset = 8;
        attributes[1].shaderLocation = 1;
        attributes[2].format = WGPUVertexFormat_Float32;    // size
        attributes[2].offset = 12;
        attributes[2].shaderLocation = 2;

        WGPUVertexBufferLayout vertexLayout = {};
        vertexLayout.arrayStride = sizeof(ParticleVertex);
        vertexLayout.stepMode = WGPUVertexStepMode_Instance;  // One instance per particle
        vertexLayout.attributeCount = 3;
        vertexLayout.attributes = attributes;

        // Bind group layout
        WGPUBindGroupLayoutEntry layoutEntry = {};
        layoutEntry.binding = 0;
        layoutEntry.visibility = WGPUShaderStage_Vertex | WGPUShaderStage_Fragment;
        layoutEntry.buffer.type = WGPUBufferBindingType_Uniform;

        WGPUBindGroupLayoutDescriptor layoutDesc = {};
        layoutDesc.entryCount = 1;
        layoutDesc.entries = &layoutEntry;
        particleBindGroupLayout_ = wgpuDeviceCreateBindGroupLayout(device, &layoutDesc);

        WGPUPipelineLayoutDescriptor plDesc = {};
        plDesc.bindGroupLayoutCount = 1;
        plDesc.bindGroupLayouts = &particleBindGroupLayout_;
        WGPUPipelineLayout pipelineLayout = wgpuDeviceCreatePipelineLayout(device, &plDesc);

        // Additive blending for phosphor accumulation
        WGPUBlendState blendState = {};
        blendState.color.srcFactor = WGPUBlendFactor_SrcAlpha;
        blendState.color.dstFactor = WGPUBlendFactor_One;  // Additive
        blendState.color.operation = WGPUBlendOperation_Add;
        blendState.alpha.srcFactor = WGPUBlendFactor_One;
        blendState.alpha.dstFactor = WGPUBlendFactor_One;
        blendState.alpha.operation = WGPUBlendOperation_Add;

        WGPUColorTargetState colorTarget = {};
        colorTarget.format = WGPUTextureFormat_RGBA16Float;
        colorTarget.blend = &blendState;
        colorTarget.writeMask = WGPUColorWriteMask_All;

        WGPUFragmentState fragment = {};
        fragment.module = particleShader_;
        fragment.entryPoint = toStringView("fs_main");
        fragment.targetCount = 1;
        fragment.targets = &colorTarget;

        WGPURenderPipelineDescriptor pipelineDesc = {};
        pipelineDesc.layout = pipelineLayout;
        pipelineDesc.vertex.module = particleShader_;
        pipelineDesc.vertex.entryPoint = toStringView("vs_main");
        pipelineDesc.vertex.bufferCount = 1;
        pipelineDesc.vertex.buffers = &vertexLayout;
        pipelineDesc.primitive.topology = WGPUPrimitiveTopology_TriangleList;
        pipelineDesc.multisample.count = static_cast<uint32_t>(sampleCount_);
        pipelineDesc.multisample.mask = ~0u;
        pipelineDesc.fragment = &fragment;

        particlePipeline_ = wgpuDeviceCreateRenderPipeline(device, &pipelineDesc);
        wgpuPipelineLayoutRelease(pipelineLayout);

        // Bind group
        WGPUBindGroupEntry bindEntry = {};
        bindEntry.binding = 0;
        bindEntry.buffer = particleUniformBuffer_;
        bindEntry.size = 32;

        WGPUBindGroupDescriptor bgDesc = {};
        bgDesc.layout = particleBindGroupLayout_;
        bgDesc.entryCount = 1;
        bgDesc.entries = &bindEntry;
        particleBindGroup_ = wgpuDeviceCreateBindGroup(device, &bgDesc);
    }

    void releaseParticlePipeline() {
        if (particleBindGroup_) { wgpuBindGroupRelease(particleBindGroup_); particleBindGroup_ = nullptr; }
        if (particleBindGroupLayout_) { wgpuBindGroupLayoutRelease(particleBindGroupLayout_); particleBindGroupLayout_ = nullptr; }
        if (particlePipeline_) { wgpuRenderPipelineRelease(particlePipeline_); particlePipeline_ = nullptr; }
        if (particleUniformBuffer_) { wgpuBufferRelease(particleUniformBuffer_); particleUniformBuffer_ = nullptr; }
        if (particleVertexBuffer_) { wgpuBufferRelease(particleVertexBuffer_); particleVertexBuffer_ = nullptr; }
        if (particleShader_) { wgpuShaderModuleRelease(particleShader_); particleShader_ = nullptr; }
    }

    // ─────────────────────────────────────────────────────────────────────────
    // Rendering
    // ─────────────────────────────────────────────────────────────────────────

    void renderToPhosphor() {
        WGPUDevice device = ctx_.device();
        WGPUQueue queue = ctx_.queue();

        // Determine source and target textures
        WGPUTextureView dstView = phosphorPingPong_ ? phosphorViewB_ : phosphorViewA_;
        WGPUBindGroup srcBindGroup = phosphorPingPong_ ? blitBindGroupA_ : blitBindGroupB_;

        // Update decay uniform
        struct { float decay; float pad[3]; } decayData = {phosphorPersistence_, {0, 0, 0}};
        wgpuQueueWriteBuffer(queue, blitUniformBuffer_, 0, &decayData, sizeof(decayData));

        // Pass 1: Decay previous frame to destination
        {
            WGPURenderPassColorAttachment colorAtt = {};
            colorAtt.view = sampleCount_ > 1 ? msaaView_ : dstView;
            colorAtt.resolveTarget = sampleCount_ > 1 ? dstView : nullptr;
            colorAtt.depthSlice = WGPU_DEPTH_SLICE_UNDEFINED;
            colorAtt.loadOp = WGPULoadOp_Clear;
            colorAtt.storeOp = WGPUStoreOp_Store;
            colorAtt.clearValue = {backgroundColor_[0], backgroundColor_[1], backgroundColor_[2], 1.0f};

            WGPURenderPassDescriptor passDesc = {};
            passDesc.colorAttachmentCount = 1;
            passDesc.colorAttachments = &colorAtt;

            WGPUCommandEncoder encoder = wgpuDeviceCreateCommandEncoder(device, nullptr);
            WGPURenderPassEncoder pass = wgpuCommandEncoderBeginRenderPass(encoder, &passDesc);

            wgpuRenderPassEncoderSetPipeline(pass, blitPipeline_);
            wgpuRenderPassEncoderSetBindGroup(pass, 0, srcBindGroup, 0, nullptr);
            wgpuRenderPassEncoderDraw(pass, 6, 1, 0, 0);

            wgpuRenderPassEncoderEnd(pass);
            wgpuRenderPassEncoderRelease(pass);

            WGPUCommandBuffer cmd = wgpuCommandEncoderFinish(encoder, nullptr);
            wgpuCommandEncoderRelease(encoder);
            wgpuQueueSubmit(queue, 1, &cmd);
            wgpuCommandBufferRelease(cmd);
        }

        // Pass 2: Draw grid overlay (behind the trace)
        if (showGrid_) {
            // Match WGSL alignment: vec2f needs 8-byte alignment
            struct {
                float color[4];      // 16 bytes at offset 0
                float divisions;     // 4 bytes at offset 16
                float pad1;          // 4 bytes padding for vec2f alignment
                float viewOffset[2]; // 8 bytes at offset 24
                float viewScale;     // 4 bytes at offset 32
                float pad2[3];       // 12 bytes padding to 48 total
            } gridUniforms = {};

            gridUniforms.color[0] = 0.15f;
            gridUniforms.color[1] = 0.4f;
            gridUniforms.color[2] = 0.2f;
            gridUniforms.color[3] = gridOpacity_;
            gridUniforms.divisions = static_cast<float>(gridDivisions_);

            glm::vec2 offset = viewControls_.getOffset();
            gridUniforms.viewOffset[0] = offset.x;
            gridUniforms.viewOffset[1] = offset.y;
            gridUniforms.viewScale = viewControls_.getScale();

            wgpuQueueWriteBuffer(queue, gridUniformBuffer_, 0, &gridUniforms, sizeof(gridUniforms));

            WGPURenderPassColorAttachment colorAtt = {};
            colorAtt.view = sampleCount_ > 1 ? msaaView_ : dstView;
            colorAtt.resolveTarget = sampleCount_ > 1 ? dstView : nullptr;
            colorAtt.depthSlice = WGPU_DEPTH_SLICE_UNDEFINED;
            colorAtt.loadOp = WGPULoadOp_Load;
            colorAtt.storeOp = WGPUStoreOp_Store;

            WGPURenderPassDescriptor passDesc = {};
            passDesc.colorAttachmentCount = 1;
            passDesc.colorAttachments = &colorAtt;

            WGPUCommandEncoder encoder = wgpuDeviceCreateCommandEncoder(device, nullptr);
            WGPURenderPassEncoder pass = wgpuCommandEncoderBeginRenderPass(encoder, &passDesc);

            wgpuRenderPassEncoderSetPipeline(pass, gridPipeline_);
            wgpuRenderPassEncoderSetBindGroup(pass, 0, gridBindGroup_, 0, nullptr);
            wgpuRenderPassEncoderDraw(pass, 6, 1, 0, 0);

            wgpuRenderPassEncoderEnd(pass);
            wgpuRenderPassEncoderRelease(pass);

            WGPUCommandBuffer cmd = wgpuCommandEncoderFinish(encoder, nullptr);
            wgpuCommandEncoderRelease(encoder);
            wgpuQueueSubmit(queue, 1, &cmd);
            wgpuCommandBufferRelease(cmd);
        }

        // Pass 3: Draw trace (lines or particles)
        if (renderMode_ == 0 && lineVertexCount_ > 0) {
            // Line rendering mode
            struct {
                float color[3];
                float intensity;
                float viewOffset[2];
                float viewScale;
                float padding;
            } lineUniforms;

            getModulatedTraceColor(lineUniforms.color[0], lineUniforms.color[1], lineUniforms.color[2]);
            lineUniforms.intensity = phosphorIntensity_;

            glm::vec2 offset = viewControls_.getOffset();
            lineUniforms.viewOffset[0] = offset.x;
            lineUniforms.viewOffset[1] = offset.y;
            lineUniforms.viewScale = viewControls_.getScale();
            lineUniforms.padding = 0.0f;

            wgpuQueueWriteBuffer(queue, lineUniformBuffer_, 0, &lineUniforms, sizeof(lineUniforms));

            WGPURenderPassColorAttachment colorAtt = {};
            colorAtt.view = sampleCount_ > 1 ? msaaView_ : dstView;
            colorAtt.resolveTarget = sampleCount_ > 1 ? dstView : nullptr;
            colorAtt.depthSlice = WGPU_DEPTH_SLICE_UNDEFINED;
            colorAtt.loadOp = WGPULoadOp_Load;
            colorAtt.storeOp = WGPUStoreOp_Store;

            WGPURenderPassDescriptor passDesc = {};
            passDesc.colorAttachmentCount = 1;
            passDesc.colorAttachments = &colorAtt;

            WGPUCommandEncoder encoder = wgpuDeviceCreateCommandEncoder(device, nullptr);
            WGPURenderPassEncoder pass = wgpuCommandEncoderBeginRenderPass(encoder, &passDesc);

            wgpuRenderPassEncoderSetPipeline(pass, linePipeline_);
            wgpuRenderPassEncoderSetBindGroup(pass, 0, lineBindGroup_, 0, nullptr);
            wgpuRenderPassEncoderSetVertexBuffer(pass, 0, lineVertexBuffer_, 0,
                                                  sizeof(LineVertex) * lineVertexCount_);
            wgpuRenderPassEncoderDraw(pass, static_cast<uint32_t>(lineVertexCount_), 1, 0, 0);

            wgpuRenderPassEncoderEnd(pass);
            wgpuRenderPassEncoderRelease(pass);

            WGPUCommandBuffer cmd = wgpuCommandEncoderFinish(encoder, nullptr);
            wgpuCommandEncoderRelease(encoder);
            wgpuQueueSubmit(queue, 1, &cmd);
            wgpuCommandBufferRelease(cmd);
        }
        else if (renderMode_ == 1 && sampleCount2_ > 1) {
            // Particle rendering mode
            int numParticles = generateParticles();

            if (numParticles > 0) {
                // Update particle uniforms
                struct {
                    float color[3];
                    float intensity;
                    float padding[4];
                } particleUniforms = {};

                getModulatedTraceColor(particleUniforms.color[0], particleUniforms.color[1], particleUniforms.color[2]);
                particleUniforms.intensity = phosphorIntensity_;

                wgpuQueueWriteBuffer(queue, particleUniformBuffer_, 0, &particleUniforms, sizeof(particleUniforms));

                WGPURenderPassColorAttachment colorAtt = {};
                colorAtt.view = sampleCount_ > 1 ? msaaView_ : dstView;
            colorAtt.resolveTarget = sampleCount_ > 1 ? dstView : nullptr;
                colorAtt.depthSlice = WGPU_DEPTH_SLICE_UNDEFINED;
                colorAtt.loadOp = WGPULoadOp_Load;
                colorAtt.storeOp = WGPUStoreOp_Store;

                WGPURenderPassDescriptor passDesc = {};
                passDesc.colorAttachmentCount = 1;
                passDesc.colorAttachments = &colorAtt;

                WGPUCommandEncoder encoder = wgpuDeviceCreateCommandEncoder(device, nullptr);
                WGPURenderPassEncoder pass = wgpuCommandEncoderBeginRenderPass(encoder, &passDesc);

                wgpuRenderPassEncoderSetPipeline(pass, particlePipeline_);
                wgpuRenderPassEncoderSetBindGroup(pass, 0, particleBindGroup_, 0, nullptr);
                wgpuRenderPassEncoderSetVertexBuffer(pass, 0, particleVertexBuffer_, 0,
                                                      sizeof(ParticleVertex) * numParticles);
                // 6 vertices per particle (2 triangles for quad)
                wgpuRenderPassEncoderDraw(pass, 6, static_cast<uint32_t>(numParticles), 0, 0);

                wgpuRenderPassEncoderEnd(pass);
                wgpuRenderPassEncoderRelease(pass);

                WGPUCommandBuffer cmd = wgpuCommandEncoderFinish(encoder, nullptr);
                wgpuCommandEncoderRelease(encoder);
                wgpuQueueSubmit(queue, 1, &cmd);
                wgpuCommandBufferRelease(cmd);
            }
        }

        // Swap ping-pong
        phosphorPingPong_ = !phosphorPingPong_;
    }

    void renderScene(WGPURenderPassEncoder pass, int width, int height) {
        WGPUQueue queue = ctx_.queue();

        // Determine which phosphor texture to sample
        WGPUBindGroup finalBindGroup = phosphorPingPong_ ? finalBlitBindGroupA_ : finalBlitBindGroupB_;
        WGPUBindGroup crtBindGroup = phosphorPingPong_ ? crtBindGroupA_ : crtBindGroupB_;

        if (enableCRT_ && crtPipeline_) {
            // Update CRT uniforms
            struct {
                float resolution[2];
                float time;
                float scanlineIntensity;
                float curvature;
                float chromatic;
                float vignette;
                float flicker;
            } crtUniforms;

            crtUniforms.resolution[0] = static_cast<float>(width);
            crtUniforms.resolution[1] = static_cast<float>(height);
            crtUniforms.time = time_;
            crtUniforms.scanlineIntensity = crtScanlineIntensity_;
            crtUniforms.curvature = crtCurvature_;
            crtUniforms.chromatic = crtChromatic_;
            crtUniforms.vignette = crtVignette_;
            crtUniforms.flicker = crtFlicker_;

            wgpuQueueWriteBuffer(queue, crtUniformBuffer_, 0, &crtUniforms, sizeof(crtUniforms));

            // Render with CRT effect
            wgpuRenderPassEncoderSetPipeline(pass, crtPipeline_);
            wgpuRenderPassEncoderSetBindGroup(pass, 0, crtBindGroup, 0, nullptr);
            wgpuRenderPassEncoderDraw(pass, 6, 1, 0, 0);
        } else {
            // Update blit uniform for no decay (just copy)
            struct { float decay; float pad[3]; } blitData = {1.0f, {0, 0, 0}};
            wgpuQueueWriteBuffer(queue, blitUniformBuffer_, 0, &blitData, sizeof(blitData));

            // Blit phosphor (with grid baked in) to bloom input
            wgpuRenderPassEncoderSetPipeline(pass, finalBlitPipeline_);
            wgpuRenderPassEncoderSetBindGroup(pass, 0, finalBindGroup, 0, nullptr);
            wgpuRenderPassEncoderDraw(pass, 6, 1, 0, 0);
        }
    }
};
