#pragma once

#include "mgfx_context.h"
#include "mgfx_offscreen3d.h"
#include "mgfx_dialogs.h"
#include "mgfx_player.h"
#include "spectral_history.h"
#include "bars3d.h"
#include "waterfall.h"
#include "bars3d_history.h"
#include "wireframe_mesh.h"
#include "unknown_pleasures.h"
#include "circular_spectrum.h"
#include "oscilloscope3d.h"
#include "sphere_deform.h"
#include "tunnel.h"
#include "particle_fountain.h"
#include "terrain_flythrough.h"
#include "frequency_rings.h"
#include "aurora.h"
#include "../wgpu_demo/orbit_controls.h"

#include <webgpu/webgpu.h>
#include <SDL3/SDL_audio.h>
#include <SDL3/SDL_log.h>
#include <SDL3/SDL_properties.h>
#include <SDL3/SDL_video.h>
#include <SDL3/SDL_keycode.h>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <imgui.h>

// Skia includes
#include "include/core/SkCanvas.h"
#include "include/core/SkImage.h"
#include "include/core/SkSamplingOptions.h"

#include <cmath>
#include <vector>
#include <array>
#include <atomic>
#include <cstring>
#include <complex>
#include <memory>

// Signalsmith Linear FFT
#include <signalsmith-linear/fft.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

// ============================================================================
// Spectral 3D Demo - Multi-visualization 3D Audio Analyzer
// ============================================================================
//
// A 3D spectral analysis demo with multiple visualization modes:
// - 3D Bars: Instanced cubes showing current spectrum
// - 3D Bars (History): Grid of bars showing spectrum over time
// - Waterfall: Scrolling 3D surface showing spectrum over time
// - Wireframe Mesh: Green wireframe surface
// - Unknown Pleasures: Joy Division album cover style stacked lines
//
// Uses the same proven audio pipeline as the spectrogram demo with
// orbit camera controls for 3D navigation.
//
// ============================================================================

// Visualization modes (only one shown at a time)
enum class VisualizationMode {
    Bars3D,
    Bars3DHistory,
    Waterfall,
    WireframeMesh,
    UnknownPleasures,
    CircularSpectrum,
    Oscilloscope3D,
    SphereDeform,
    Tunnel,
    ParticleFountain,
    TerrainFlythrough,
    FrequencyRings,
    Aurora,
    COUNT
};

class Spectral3D {
public:
    // Spectral history configuration - use full FFT resolution
    static constexpr size_t kNumBins = 512;      // Full frequency bins (no dropping)
    static constexpr size_t kHistorySize = 128;  // Historical frames
    static constexpr int kAudioRingSize = 32768;
    static constexpr int kSampleRate = 44100;

    using History = SpectralHistory<kNumBins, kHistorySize>;

    explicit Spectral3D(mgfx::Context& ctx)
        : ctx_(ctx)
        , window_(ctx.windows()[0])
    {
        // Initialize FFT
        fft_.resize(static_cast<size_t>(fftSize_));
        fftInput_.resize(static_cast<size_t>(fftSize_));
        fftOutput_.resize(static_cast<size_t>(fftSize_ / 2 + 1));
        windowFunc_.resize(static_cast<size_t>(fftSize_));
        magnitudes_.resize(static_cast<size_t>(fftSize_ / 2));
        computeWindow();

        // Create offscreen 3D texture with MSAA
        offscreen_ = mgfx::Offscreen3DTexture::Create(
            ctx_.device(), ctx_.queue(),
            window_->pixelWidth(), window_->pixelHeight(),
            WGPUTextureFormat_BGRA8Unorm,
            true,   // with depth buffer
            4       // 4x MSAA
        );

        // Initialize visualizers
        bars_ = std::make_unique<Bars3DVisualizer>(kNumBins);
        bars_->initialize(ctx_.device(), ctx_.queue(),
                         WGPUTextureFormat_BGRA8Unorm,
                         WGPUTextureFormat_Depth24Plus, 4);
        bars_->setPosition(glm::vec3(0.0f, 0.0f, 0.0f));

        bars3dHistory_ = std::make_unique<Bars3DHistoryVisualizer>();
        bars3dHistory_->initialize(ctx_.device(), ctx_.queue(),
                                   WGPUTextureFormat_BGRA8Unorm,
                                   WGPUTextureFormat_Depth24Plus, 4);
        bars3dHistory_->setPosition(glm::vec3(0.0f, 0.0f, -2.0f));

        waterfall_ = std::make_unique<WaterfallVisualizer>();
        waterfall_->initialize(ctx_.device(), ctx_.queue(),
                              WGPUTextureFormat_BGRA8Unorm,
                              WGPUTextureFormat_Depth24Plus, 4);
        waterfall_->setPosition(glm::vec3(0.0f, 0.0f, 0.0f));

        wireframeMesh_ = std::make_unique<WireframeMeshVisualizer>();
        wireframeMesh_->initialize(ctx_.device(), ctx_.queue(),
                                   WGPUTextureFormat_BGRA8Unorm,
                                   WGPUTextureFormat_Depth24Plus, 4);
        wireframeMesh_->setPosition(glm::vec3(0.0f, 0.0f, 0.0f));

        unknownPleasures_ = std::make_unique<UnknownPleasuresVisualizer>();
        unknownPleasures_->initialize(ctx_.device(), ctx_.queue(),
                                      WGPUTextureFormat_BGRA8Unorm,
                                      WGPUTextureFormat_Depth24Plus, 4);
        unknownPleasures_->setPosition(glm::vec3(0.0f, 0.0f, 0.0f));

        circularSpectrum_ = std::make_unique<CircularSpectrumVisualizer>();
        circularSpectrum_->initialize(ctx_.device(), ctx_.queue(),
                                      WGPUTextureFormat_BGRA8Unorm,
                                      WGPUTextureFormat_Depth24Plus, 4);
        circularSpectrum_->setPosition(glm::vec3(0.0f, 0.0f, 0.0f));
        circularSpectrum_->setScale(glm::vec3(2.0f));

        oscilloscope3d_ = std::make_unique<Oscilloscope3DVisualizer>();
        oscilloscope3d_->initialize(ctx_.device(), ctx_.queue(),
                                    WGPUTextureFormat_BGRA8Unorm,
                                    WGPUTextureFormat_Depth24Plus, 4);
        oscilloscope3d_->setPosition(glm::vec3(0.0f, 0.0f, 0.0f));

        sphereDeform_ = std::make_unique<SphereDeformVisualizer>();
        sphereDeform_->initialize(ctx_.device(), ctx_.queue(),
                                  WGPUTextureFormat_BGRA8Unorm,
                                  WGPUTextureFormat_Depth24Plus, 4);
        sphereDeform_->setPosition(glm::vec3(0.0f, 0.0f, 0.0f));

        tunnel_ = std::make_unique<TunnelVisualizer>();
        tunnel_->initialize(ctx_.device(), ctx_.queue(),
                           WGPUTextureFormat_BGRA8Unorm,
                           WGPUTextureFormat_Depth24Plus, 4);
        tunnel_->setPosition(glm::vec3(0.0f, 0.0f, 0.0f));

        particleFountain_ = std::make_unique<ParticleFountainVisualizer>();
        particleFountain_->initialize(ctx_.device(), ctx_.queue(),
                                      WGPUTextureFormat_BGRA8Unorm,
                                      WGPUTextureFormat_Depth24Plus, 4);
        particleFountain_->setPosition(glm::vec3(0.0f, 0.0f, 0.0f));
        particleFountain_->setScale(glm::vec3(2.0f));

        terrainFlythrough_ = std::make_unique<TerrainFlythroughVisualizer>();
        terrainFlythrough_->initialize(ctx_.device(), ctx_.queue(),
                                       WGPUTextureFormat_BGRA8Unorm,
                                       WGPUTextureFormat_Depth24Plus, 4);
        terrainFlythrough_->setPosition(glm::vec3(0.0f, 0.0f, 0.0f));

        frequencyRings_ = std::make_unique<FrequencyRingsVisualizer>();
        frequencyRings_->initialize(ctx_.device(), ctx_.queue(),
                                    WGPUTextureFormat_BGRA8Unorm,
                                    WGPUTextureFormat_Depth24Plus, 4);
        frequencyRings_->setPosition(glm::vec3(0.0f, 0.0f, 0.0f));
        frequencyRings_->setScale(glm::vec3(1.5f));

        aurora_ = std::make_unique<AuroraVisualizer>();
        aurora_->initialize(ctx_.device(), ctx_.queue(),
                           WGPUTextureFormat_BGRA8Unorm,
                           WGPUTextureFormat_Depth24Plus, 4);
        aurora_->setPosition(glm::vec3(0.0f, 0.0f, -2.0f));

        // Configure camera
        camera_.setTarget(glm::vec3(0.0f, 0.5f, 0.0f));
        camera_.setDistance(8.0f);
        camera_.setPitch(0.4f);
        camera_.setYaw(0.0f);
        camera_.setDistanceLimits(2.0f, 50.0f);

        // Create floor grid
        createFloorGrid();

        // Initialize audio output for test signal
        initAudioOutput();
    }

    ~Spectral3D() {
        cleanupAudioOutput();
        cleanupMicrophoneCapture();
        releaseFloorGrid();
    }

    const char* name() const { return "Spectral 3D"; }

    void setVisualizationMode(VisualizationMode mode) {
        vizMode_ = mode;
        // Adjust camera for specific modes
        switch (mode) {
            case VisualizationMode::UnknownPleasures:
                // Front-facing view for Unknown Pleasures (like the album cover)
                camera_.setTarget(glm::vec3(0.0f, 1.2f, 0.0f));
                camera_.setDistance(5.0f);
                camera_.setPitch(0.0f);
                camera_.setYaw(0.0f);
                break;
            case VisualizationMode::CircularSpectrum:
                // Top-down view for circular spectrum
                camera_.setTarget(glm::vec3(0.0f, 0.0f, 0.0f));
                camera_.setDistance(4.0f);
                camera_.setPitch(1.2f);  // Looking down
                camera_.setYaw(0.0f);
                break;
            case VisualizationMode::FrequencyRings:
                // Angled view for rings
                camera_.setTarget(glm::vec3(0.0f, 0.5f, 0.0f));
                camera_.setDistance(5.0f);
                camera_.setPitch(0.8f);
                camera_.setYaw(0.0f);
                break;
            case VisualizationMode::SphereDeform:
                // Close view for sphere
                camera_.setTarget(glm::vec3(0.0f, 0.0f, 0.0f));
                camera_.setDistance(4.0f);
                camera_.setPitch(0.3f);
                camera_.setYaw(0.0f);
                break;
            case VisualizationMode::Tunnel:
                // Looking down the tunnel from outside
                camera_.setTarget(glm::vec3(0.0f, 0.0f, -5.0f));
                camera_.setDistance(3.0f);
                camera_.setPitch(0.0f);
                camera_.setYaw(0.0f);
                break;
            case VisualizationMode::ParticleFountain:
                // Side view for particles - closer
                camera_.setTarget(glm::vec3(0.0f, 1.0f, 0.0f));
                camera_.setDistance(5.0f);
                camera_.setPitch(0.3f);
                camera_.setYaw(0.0f);
                break;
            case VisualizationMode::TerrainFlythrough:
                // Top-down view for terrain
                camera_.setTarget(glm::vec3(0.0f, 0.0f, 0.0f));
                camera_.setDistance(15.0f);
                camera_.setPitch(1.0f);  // Looking mostly down
                camera_.setYaw(0.0f);
                break;
            case VisualizationMode::Aurora:
                // View aurora from in front
                camera_.setTarget(glm::vec3(0.0f, 1.5f, 0.0f));
                camera_.setDistance(10.0f);
                camera_.setPitch(0.3f);
                camera_.setYaw(0.0f);
                break;
            default:
                // Default 3D view for other modes
                camera_.setTarget(glm::vec3(0.0f, 0.5f, 0.0f));
                camera_.setDistance(8.0f);
                camera_.setPitch(0.4f);
                camera_.setYaw(0.0f);
                break;
        }
    }
    VisualizationMode visualizationMode() const { return vizMode_; }

    const char* description() const {
        return "3D spectral analysis with multiple visualizations:\n"
               "- 3D Bars: Instanced cubes for current spectrum\n"
               "- Waterfall: 3D surface showing spectrum history\n"
               "- Orbit camera controls for navigation";
    }

    void onEvent(const mgfx::Event& event) {
        // Handle camera controls
        camera_.onEvent(event);

        // Spacebar toggles play/pause
        if (event.type == mgfx::Event::Type::KeyDown &&
            event.key.keycode == SDLK_SPACE) {
            paused_ = !paused_;
        }
    }

    void onUpdate(float deltaTime) {
        time_ += deltaTime;

        if (paused_) return;

        // Process all available FFTs
        for (int i = 0; i < 100; i++) {
            if (!processFFT()) break;
        }

        // Update only the active visualizer
        switch (vizMode_) {
            case VisualizationMode::Bars3D:
                bars_->update(history_, deltaTime);
                break;
            case VisualizationMode::Bars3DHistory:
                bars3dHistory_->updateFromHistory(history_, deltaTime);
                break;
            case VisualizationMode::Waterfall:
                waterfall_->updateFromHistory(history_, deltaTime);
                break;
            case VisualizationMode::WireframeMesh:
                wireframeMesh_->updateFromHistory(history_, deltaTime);
                break;
            case VisualizationMode::UnknownPleasures:
                unknownPleasures_->updateFromHistory(history_, deltaTime);
                break;
            case VisualizationMode::CircularSpectrum:
                circularSpectrum_->updateFromHistory(history_, deltaTime);
                break;
            case VisualizationMode::Oscilloscope3D:
                oscilloscope3d_->updateFromHistory(history_, deltaTime);
                break;
            case VisualizationMode::SphereDeform:
                sphereDeform_->updateFromHistory(history_, deltaTime);
                break;
            case VisualizationMode::Tunnel:
                tunnel_->updateFromHistory(history_, deltaTime);
                break;
            case VisualizationMode::ParticleFountain:
                particleFountain_->updateFromHistory(history_, deltaTime);
                break;
            case VisualizationMode::TerrainFlythrough:
                terrainFlythrough_->updateFromHistory(history_, deltaTime);
                break;
            case VisualizationMode::FrequencyRings:
                frequencyRings_->updateFromHistory(history_, deltaTime);
                break;
            case VisualizationMode::Aurora:
                aurora_->updateFromHistory(history_, deltaTime);
                break;
            case VisualizationMode::COUNT:
                break;
        }
    }

    void onRender(WGPURenderPassEncoder /*encoder*/) {
        // Resize offscreen if window changed
        int w = window_->pixelWidth();
        int h = window_->pixelHeight();
        if (offscreen_->width() != w || offscreen_->height() != h) {
            offscreen_->resize(w, h);
        }

        // Get view-projection matrix from orbit controls
        float aspect = static_cast<float>(w) / static_cast<float>(h);
        glm::mat4 viewProj = camera_.getViewProjectionMatrix(aspect, 45.0f, 0.1f, 100.0f);
        glm::vec3 cameraPos = camera_.getPosition();

        // Choose background color based on mode
        float bgR = 0.05f, bgG = 0.05f, bgB = 0.08f;
        if (vizMode_ == VisualizationMode::UnknownPleasures) {
            // Black background for Unknown Pleasures style
            bgR = bgG = bgB = 0.0f;
        }

        // Render to offscreen texture
        offscreen_->render(
            [this, &viewProj, &cameraPos](WGPURenderPassEncoder pass, int /*width*/, int /*height*/) {
                // Render floor grid (except for modes that don't need it)
                bool showFloor = (vizMode_ != VisualizationMode::UnknownPleasures &&
                                  vizMode_ != VisualizationMode::Tunnel &&
                                  vizMode_ != VisualizationMode::Aurora &&
                                  vizMode_ != VisualizationMode::TerrainFlythrough);
                if (showFloor) {
                    renderFloorGrid(pass, viewProj);
                }

                // Render only the active visualizer
                switch (vizMode_) {
                    case VisualizationMode::Bars3D:
                        bars_->render(pass, viewProj, cameraPos);
                        break;
                    case VisualizationMode::Bars3DHistory:
                        bars3dHistory_->render(pass, viewProj, cameraPos);
                        break;
                    case VisualizationMode::Waterfall:
                        waterfall_->render(pass, viewProj, cameraPos);
                        break;
                    case VisualizationMode::WireframeMesh:
                        wireframeMesh_->render(pass, viewProj, cameraPos);
                        break;
                    case VisualizationMode::UnknownPleasures:
                        unknownPleasures_->render(pass, viewProj, cameraPos);
                        break;
                    case VisualizationMode::CircularSpectrum:
                        circularSpectrum_->render(pass, viewProj, cameraPos);
                        break;
                    case VisualizationMode::Oscilloscope3D:
                        oscilloscope3d_->render(pass, viewProj, cameraPos);
                        break;
                    case VisualizationMode::SphereDeform:
                        sphereDeform_->render(pass, viewProj, cameraPos);
                        break;
                    case VisualizationMode::Tunnel:
                        tunnel_->render(pass, viewProj, cameraPos);
                        break;
                    case VisualizationMode::ParticleFountain:
                        particleFountain_->render(pass, viewProj, cameraPos);
                        break;
                    case VisualizationMode::TerrainFlythrough:
                        terrainFlythrough_->render(pass, viewProj, cameraPos);
                        break;
                    case VisualizationMode::FrequencyRings:
                        frequencyRings_->render(pass, viewProj, cameraPos);
                        break;
                    case VisualizationMode::Aurora:
                        aurora_->render(pass, viewProj, cameraPos);
                        break;
                    case VisualizationMode::COUNT:
                        break;
                }
            },
            bgR, bgG, bgB, 1.0f
        );
    }

    void onSkiaRender(SkCanvas* canvas) {
        // Get offscreen render as Skia image and draw to canvas
        auto* recorder = window_->graphiteRecorder();
        if (!recorder) return;

        sk_sp<SkImage> image = offscreen_->makeImage(recorder);
        if (image) {
            canvas->drawImage(image, 0, 0, SkSamplingOptions(SkFilterMode::kLinear));
        }
    }

    void onImGui() {
#ifdef MGFX_HAS_IMGUI
        // Status
        if (paused_) {
            ImGui::TextColored(ImVec4(1.0f, 0.5f, 0.0f, 1.0f), "PAUSED");
        } else {
            ImGui::TextColored(ImVec4(0.0f, 1.0f, 0.0f, 1.0f), "PLAYING");
        }
        ImGui::SameLine();
        if (ImGui::Button(paused_ ? "Play (Space)" : "Pause (Space)")) {
            paused_ = !paused_;
        }
        ImGui::Separator();

        // Audio Source
        if (ImGui::CollapsingHeader("Audio Source", ImGuiTreeNodeFlags_DefaultOpen)) {
            const char* sources[] = {"Test Signal", "Audio File", "Microphone"};
            if (ImGui::Combo("Source", &audioSource_, sources, 3)) {
                if (audioSource_ != 1 && audioPlayer_) {
                    audioPlayer_->stop();
                }
                if (audioSource_ == 2) {
                    initMicrophoneCapture();
                } else {
                    cleanupMicrophoneCapture();
                }
            }

            ImGui::Checkbox("Audio Output", &audioOutputEnabled_);
            ImGui::SameLine();
            ImGui::SetNextItemWidth(100);
            ImGui::SliderFloat("##Volume", &volume_, 0.0f, 1.0f, "%.2f");

            if (audioSource_ == 0) {
                const char* signalTypes[] = {"Sine Sweep", "Multi-tone", "Square Wave", "White Noise"};
                ImGui::Combo("Signal Type", &testSignalType_, signalTypes, 4);

                if (testSignalType_ == 0) {
                    ImGui::SliderFloat("Min Freq", &sweepMinFreq_, 20.0f, 1000.0f, "%.0f Hz");
                    ImGui::SliderFloat("Max Freq", &sweepMaxFreq_, 1000.0f, 20000.0f, "%.0f Hz");
                    ImGui::SliderFloat("Sweep Speed", &sweepSpeed_, 100.0f, 10000.0f, "%.0f Hz/s");
                }
                if (testSignalType_ == 1) {
                    ImGui::SliderFloat("Base Freq", &toneBaseFreq_, 50.0f, 500.0f, "%.0f Hz");
                    ImGui::SliderInt("Num Tones", &numTones_, 1, 16);
                }
                if (testSignalType_ == 2) {
                    ImGui::SliderFloat("Frequency", &squareFreq_, 20.0f, 2000.0f, "%.0f Hz");
                }
            }

            if (audioSource_ == 1) {
                if (audioPlayer_ && audioPlayer_->isLoaded()) {
                    ImGui::Text("File: %s", audioFileName_.c_str());
                    float vol = audioPlayer_->volume();
                    if (ImGui::SliderFloat("Volume", &vol, 0.0f, 1.0f)) {
                        audioPlayer_->setVolume(vol);
                    }
                }
                if (ImGui::Button("Load Audio File...")) {
                    loadAudioFile();
                }
            }

            if (audioSource_ == 2) {
                if (micCaptureDevice_) {
                    ImGui::TextColored(ImVec4(0, 1, 0, 1), "Microphone active");
                } else {
                    ImGui::TextColored(ImVec4(1, 0, 0, 1), "Microphone not available");
                    if (ImGui::Button("Retry")) {
                        initMicrophoneCapture();
                    }
                }
            }
        }

        // FFT Settings
        if (ImGui::CollapsingHeader("FFT Settings")) {
            const char* fftSizes[] = {"512", "1024", "2048", "4096"};
            int fftSizeIdx = 1;
            switch (fftSize_) {
                case 512: fftSizeIdx = 0; break;
                case 1024: fftSizeIdx = 1; break;
                case 2048: fftSizeIdx = 2; break;
                case 4096: fftSizeIdx = 3; break;
            }
            if (ImGui::Combo("FFT Size", &fftSizeIdx, fftSizes, 4)) {
                switch (fftSizeIdx) {
                    case 0: fftSize_ = 512; break;
                    case 1: fftSize_ = 1024; break;
                    case 2: fftSize_ = 2048; break;
                    case 3: fftSize_ = 4096; break;
                }
                resizeFFT();
            }

            const char* windowTypes[] = {"Rectangular", "Hann", "Hamming", "Blackman-Harris"};
            if (ImGui::Combo("Window", &windowType_, windowTypes, 4)) {
                computeWindow();
            }

            ImGui::SliderFloat("Overlap", &overlapPercent_, 0.0f, 95.0f, "%.0f%%");
            ImGui::SliderFloat("dB Floor", &dbFloor_, -120.0f, -20.0f);
            ImGui::SliderFloat("dB Ceiling", &dbCeiling_, -60.0f, 20.0f);
        }

        // Visualization Mode Selector
        if (ImGui::CollapsingHeader("Visualization", ImGuiTreeNodeFlags_DefaultOpen)) {
            const char* modeNames[] = {
                "3D Bars (Current)",
                "3D Bars (History)",
                "Waterfall Surface",
                "Wireframe Mesh",
                "Unknown Pleasures",
                "Circular Spectrum",
                "Oscilloscope 3D",
                "Sphere Deform",
                "Tunnel",
                "Particle Fountain",
                "Terrain Flythrough",
                "Frequency Rings",
                "Aurora Borealis"
            };
            int modeIdx = static_cast<int>(vizMode_);
            if (ImGui::Combo("Mode", &modeIdx, modeNames, static_cast<int>(VisualizationMode::COUNT))) {
                setVisualizationMode(static_cast<VisualizationMode>(modeIdx));
            }

            ImGui::Separator();

            // Show settings for active visualizer
            switch (vizMode_) {
                case VisualizationMode::Bars3D:
                    ImGui::Text("Current spectrum as 3D bars");
                    bars_->onImGui();
                    break;
                case VisualizationMode::Bars3DHistory:
                    ImGui::Text("3D grid showing spectrum history");
                    bars3dHistory_->onImGui();
                    break;
                case VisualizationMode::Waterfall:
                    ImGui::Text("Scrolling 3D surface");
                    waterfall_->onImGui();
                    break;
                case VisualizationMode::WireframeMesh:
                    ImGui::Text("Wireframe mesh surface");
                    wireframeMesh_->onImGui();
                    break;
                case VisualizationMode::UnknownPleasures:
                    ImGui::Text("Joy Division album cover style");
                    unknownPleasures_->onImGui();
                    break;
                case VisualizationMode::CircularSpectrum:
                    ImGui::Text("Circular spectrum bars");
                    circularSpectrum_->onImGui();
                    break;
                case VisualizationMode::Oscilloscope3D:
                    ImGui::Text("3D waveform ribbon");
                    oscilloscope3d_->onImGui();
                    break;
                case VisualizationMode::SphereDeform:
                    ImGui::Text("Deforming sphere");
                    sphereDeform_->onImGui();
                    break;
                case VisualizationMode::Tunnel:
                    ImGui::Text("Fly through spectrum tunnel");
                    tunnel_->onImGui();
                    break;
                case VisualizationMode::ParticleFountain:
                    ImGui::Text("Particles driven by audio");
                    particleFountain_->onImGui();
                    break;
                case VisualizationMode::TerrainFlythrough:
                    ImGui::Text("Infinite terrain from spectrum");
                    terrainFlythrough_->onImGui();
                    break;
                case VisualizationMode::FrequencyRings:
                    ImGui::Text("Concentric pulsing rings");
                    frequencyRings_->onImGui();
                    break;
                case VisualizationMode::Aurora:
                    ImGui::Text("Aurora borealis curtains");
                    aurora_->onImGui();
                    break;
                case VisualizationMode::COUNT:
                    break;
            }
        }

        // Camera
        if (ImGui::CollapsingHeader("Camera")) {
            ImGui::Text("Distance: %.2f", camera_.distance());
            ImGui::Text("Yaw: %.2f", camera_.yaw());
            ImGui::Text("Pitch: %.2f", camera_.pitch());
            ImGui::Text("Controls:");
            ImGui::BulletText("Left drag: Rotate");
            ImGui::BulletText("Right drag: Pan");
            ImGui::BulletText("Scroll: Zoom");
            ImGui::BulletText("Arrow keys: Rotate");
        }
#endif
    }

private:
    // ─────────────────────────────────────────────────────────────────────────
    // FFT Processing
    // ─────────────────────────────────────────────────────────────────────────

    void resizeFFT() {
        fft_.resize(static_cast<size_t>(fftSize_));
        fftInput_.resize(static_cast<size_t>(fftSize_));
        fftOutput_.resize(static_cast<size_t>(fftSize_ / 2 + 1));
        windowFunc_.resize(static_cast<size_t>(fftSize_));
        magnitudes_.resize(static_cast<size_t>(fftSize_ / 2));
        computeWindow();
    }

    void computeWindow() {
        int n = fftSize_;
        for (int i = 0; i < n; i++) {
            float x = static_cast<float>(i) / static_cast<float>(n - 1);
            switch (windowType_) {
                case 0: // Rectangular
                    windowFunc_[static_cast<size_t>(i)] = 1.0f;
                    break;
                case 1: // Hann
                    windowFunc_[static_cast<size_t>(i)] = 0.5f * (1.0f - std::cos(2.0f * static_cast<float>(M_PI) * x));
                    break;
                case 2: // Hamming
                    windowFunc_[static_cast<size_t>(i)] = 0.54f - 0.46f * std::cos(2.0f * static_cast<float>(M_PI) * x);
                    break;
                case 3: // Blackman-Harris
                    windowFunc_[static_cast<size_t>(i)] = 0.35875f
                        - 0.48829f * std::cos(2.0f * static_cast<float>(M_PI) * x)
                        + 0.14128f * std::cos(4.0f * static_cast<float>(M_PI) * x)
                        - 0.01168f * std::cos(6.0f * static_cast<float>(M_PI) * x);
                    break;
            }
        }
    }

    bool processFFT() {
        int hopSize = static_cast<int>(static_cast<float>(fftSize_) * (1.0f - overlapPercent_ / 100.0f));
        hopSize = std::max(hopSize, 64);

        size_t writePos = audioWritePos_.load(std::memory_order_acquire);
        size_t readPos = fftReadPos_;

        int available = static_cast<int>((writePos - readPos + kAudioRingSize) % kAudioRingSize);
        if (available < fftSize_) return false;

        // Copy samples with windowing
        for (int i = 0; i < fftSize_; i++) {
            size_t idx = (readPos + static_cast<size_t>(i)) % kAudioRingSize;
            fftInput_[static_cast<size_t>(i)] = audioRingL_[idx] * windowFunc_[static_cast<size_t>(i)];
        }

        fftReadPos_ = (readPos + static_cast<size_t>(hopSize)) % kAudioRingSize;

        // Perform FFT
        fft_.fft(fftInput_.data(), fftOutput_.data());

        // Calculate magnitudes in dB and normalize
        int numBins = fftSize_ / 2;
        for (int i = 0; i < numBins; i++) {
            float re = fftOutput_[static_cast<size_t>(i)].real();
            float im = fftOutput_[static_cast<size_t>(i)].imag();
            float mag = std::sqrt(re * re + im * im);
            mag /= static_cast<float>(fftSize_);

            float db = 20.0f * std::log10(std::max(mag, 1e-10f));
            float normalized = (db - dbFloor_) / (dbCeiling_ - dbFloor_);
            normalized = std::clamp(normalized, 0.0f, 1.0f);

            magnitudes_[static_cast<size_t>(i)] = normalized;
        }

        // Push full resolution to history (no downsampling)
        // Use all available bins up to kNumBins
        size_t binsToUse = std::min(static_cast<size_t>(numBins), kNumBins);
        history_.pushFrame(magnitudes_.data(), binsToUse);

        return true;
    }

    // ─────────────────────────────────────────────────────────────────────────
    // Audio Loading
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
                            audioRingL_[idx] = (samples[i * 2] + samples[i * 2 + 1]) * 0.5f;
                        } else {
                            audioRingL_[idx] = samples[i];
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
        auto* self = static_cast<Spectral3D*>(userdata);
        if (additional_amount <= 0) return;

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
        }

        self->audioWritePos_.store((writePos + static_cast<size_t>(samplesRead)) % kAudioRingSize,
                                   std::memory_order_release);
    }

    // ─────────────────────────────────────────────────────────────────────────
    // Audio Output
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

    static void SDLCALL audioOutputCallback(void* userdata, SDL_AudioStream* stream,
                                             int additional_amount, int /*total_amount*/) {
        auto* self = static_cast<Spectral3D*>(userdata);
        if (additional_amount <= 0 || self->paused_) return;

        int sampleCount = additional_amount / static_cast<int>(sizeof(float));
        static std::array<float, 4096> buffer;
        sampleCount = std::min(sampleCount, 4096);

        if (self->audioSource_ == 0) {
            self->generateTestSignalRT(buffer.data(), sampleCount);
        } else {
            std::fill_n(buffer.data(), sampleCount, 0.0f);
        }

        if (self->audioOutputEnabled_) {
            for (int i = 0; i < sampleCount; i++) {
                buffer[static_cast<size_t>(i)] *= self->volume_;
            }
        } else {
            std::fill_n(buffer.data(), sampleCount, 0.0f);
        }

        SDL_PutAudioStreamData(stream, buffer.data(), sampleCount * static_cast<int>(sizeof(float)));
    }

    void generateTestSignalRT(float* output, int numSamples) {
        for (int i = 0; i < numSamples; i++) {
            float sample = 0.0f;

            switch (testSignalType_) {
                case 0: { // Sine sweep
                    if (sweepFreq_ < sweepMinFreq_ || sweepFreq_ > sweepMaxFreq_) {
                        sweepFreq_ = sweepMinFreq_;
                    }
                    sweepPhase_ += 2.0 * M_PI * static_cast<double>(sweepFreq_) / static_cast<double>(kSampleRate);
                    sample = static_cast<float>(std::sin(sweepPhase_));
                    sweepFreq_ += sweepSpeed_ / static_cast<float>(kSampleRate);
                    if (sweepFreq_ > sweepMaxFreq_) sweepFreq_ = sweepMinFreq_;
                    break;
                }
                case 1: { // Multi-tone
                    double sum = 0.0;
                    for (int t = 0; t < numTones_; t++) {
                        double freq = static_cast<double>(toneBaseFreq_) * static_cast<double>(t + 1);
                        sum += std::sin(2.0 * M_PI * freq * signalPhase_ / static_cast<double>(kSampleRate));
                    }
                    sample = static_cast<float>(sum / static_cast<double>(numTones_));
                    break;
                }
                case 2: { // Square wave
                    double phase = std::fmod(signalPhase_ * static_cast<double>(squareFreq_) / static_cast<double>(kSampleRate), 1.0);
                    sample = phase < 0.5 ? 0.8f : -0.8f;
                    break;
                }
                case 3: // White noise
                    sample = (static_cast<float>(rand()) / RAND_MAX) * 2.0f - 1.0f;
                    break;
            }

            signalPhase_ += 1.0;
            output[i] = sample;

            // Write to ring buffer for FFT
            size_t writePos = audioWritePos_.load(std::memory_order_relaxed);
            audioRingL_[writePos % kAudioRingSize] = sample;
            audioWritePos_.store((writePos + 1) % kAudioRingSize, std::memory_order_release);
        }
    }

    // ─────────────────────────────────────────────────────────────────────────
    // Floor Grid
    // ─────────────────────────────────────────────────────────────────────────

    void createFloorGrid() {
        const char* shaderSource = R"(
struct Uniforms {
    mvp: mat4x4f,
}

@group(0) @binding(0) var<uniform> uniforms: Uniforms;

struct VertexOutput {
    @builtin(position) position: vec4f,
    @location(0) worldPos: vec2f,
}

@vertex
fn vs_main(@builtin(vertex_index) vertexIndex: u32) -> VertexOutput {
    // Full-screen quad at Y=0
    var positions = array<vec3f, 6>(
        vec3f(-20.0, 0.0, -20.0), vec3f(20.0, 0.0, -20.0), vec3f(20.0, 0.0, 20.0),
        vec3f(-20.0, 0.0, -20.0), vec3f(20.0, 0.0, 20.0), vec3f(-20.0, 0.0, 20.0)
    );

    var out: VertexOutput;
    let pos = positions[vertexIndex];
    out.position = uniforms.mvp * vec4f(pos, 1.0);
    out.worldPos = pos.xz;
    return out;
}

@fragment
fn fs_main(in: VertexOutput) -> @location(0) vec4f {
    // Grid lines
    let gridScale = 1.0;
    let lineWidth = 0.03;

    let fx = fract(in.worldPos.x / gridScale);
    let fz = fract(in.worldPos.y / gridScale);

    let lineX = step(fx, lineWidth) + step(1.0 - lineWidth, fx);
    let lineZ = step(fz, lineWidth) + step(1.0 - lineWidth, fz);
    let line = max(lineX, lineZ);

    // Fade with distance
    let dist = length(in.worldPos);
    let fade = 1.0 - smoothstep(5.0, 20.0, dist);

    let gridColor = vec3f(0.2, 0.3, 0.4);
    let alpha = line * fade * 0.5;

    if (alpha < 0.01) { discard; }
    return vec4f(gridColor, alpha);
}
)";

        WGPUShaderSourceWGSL wgslSource = {};
        wgslSource.chain.sType = WGPUSType_ShaderSourceWGSL;
        wgslSource.code = toStringView3D(shaderSource);

        WGPUShaderModuleDescriptor shaderDesc = {};
        shaderDesc.nextInChain = &wgslSource.chain;
        gridShader_ = wgpuDeviceCreateShaderModule(ctx_.device(), &shaderDesc);

        // Bind group layout
        WGPUBindGroupLayoutEntry entry = {};
        entry.binding = 0;
        entry.visibility = WGPUShaderStage_Vertex;
        entry.buffer.type = WGPUBufferBindingType_Uniform;

        WGPUBindGroupLayoutDescriptor bglDesc = {};
        bglDesc.entryCount = 1;
        bglDesc.entries = &entry;
        gridBindGroupLayout_ = wgpuDeviceCreateBindGroupLayout(ctx_.device(), &bglDesc);

        WGPUPipelineLayoutDescriptor plDesc = {};
        plDesc.bindGroupLayoutCount = 1;
        plDesc.bindGroupLayouts = &gridBindGroupLayout_;
        WGPUPipelineLayout pipelineLayout = wgpuDeviceCreatePipelineLayout(ctx_.device(), &plDesc);

        // Alpha blending
        WGPUBlendState blend = {};
        blend.color.srcFactor = WGPUBlendFactor_SrcAlpha;
        blend.color.dstFactor = WGPUBlendFactor_OneMinusSrcAlpha;
        blend.color.operation = WGPUBlendOperation_Add;
        blend.alpha.srcFactor = WGPUBlendFactor_One;
        blend.alpha.dstFactor = WGPUBlendFactor_OneMinusSrcAlpha;
        blend.alpha.operation = WGPUBlendOperation_Add;

        WGPUColorTargetState colorTarget = {};
        colorTarget.format = WGPUTextureFormat_BGRA8Unorm;
        colorTarget.blend = &blend;
        colorTarget.writeMask = WGPUColorWriteMask_All;

        WGPUFragmentState fragment = {};
        fragment.module = gridShader_;
        fragment.entryPoint = toStringView3D("fs_main");
        fragment.targetCount = 1;
        fragment.targets = &colorTarget;

        WGPUDepthStencilState depthState = {};
        depthState.format = WGPUTextureFormat_Depth24Plus;
        depthState.depthWriteEnabled = WGPUOptionalBool_False;  // Transparent, don't write depth
        depthState.depthCompare = WGPUCompareFunction_Less;

        WGPURenderPipelineDescriptor pipelineDesc = {};
        pipelineDesc.layout = pipelineLayout;
        pipelineDesc.vertex.module = gridShader_;
        pipelineDesc.vertex.entryPoint = toStringView3D("vs_main");
        pipelineDesc.primitive.topology = WGPUPrimitiveTopology_TriangleList;
        pipelineDesc.depthStencil = &depthState;
        pipelineDesc.multisample.count = 4;
        pipelineDesc.multisample.mask = ~0u;
        pipelineDesc.fragment = &fragment;

        gridPipeline_ = wgpuDeviceCreateRenderPipeline(ctx_.device(), &pipelineDesc);
        wgpuPipelineLayoutRelease(pipelineLayout);

        // Uniform buffer
        WGPUBufferDescriptor ubDesc = {};
        ubDesc.size = 64;
        ubDesc.usage = WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst;
        gridUniformBuffer_ = wgpuDeviceCreateBuffer(ctx_.device(), &ubDesc);

        // Bind group
        WGPUBindGroupEntry bgEntry = {};
        bgEntry.binding = 0;
        bgEntry.buffer = gridUniformBuffer_;
        bgEntry.size = 64;

        WGPUBindGroupDescriptor bgDesc = {};
        bgDesc.layout = gridBindGroupLayout_;
        bgDesc.entryCount = 1;
        bgDesc.entries = &bgEntry;
        gridBindGroup_ = wgpuDeviceCreateBindGroup(ctx_.device(), &bgDesc);
    }

    void renderFloorGrid(WGPURenderPassEncoder encoder, const glm::mat4& viewProj) {
        wgpuQueueWriteBuffer(ctx_.queue(), gridUniformBuffer_, 0,
                            glm::value_ptr(viewProj), 64);

        wgpuRenderPassEncoderSetPipeline(encoder, gridPipeline_);
        wgpuRenderPassEncoderSetBindGroup(encoder, 0, gridBindGroup_, 0, nullptr);
        wgpuRenderPassEncoderDraw(encoder, 6, 1, 0, 0);
    }

    void releaseFloorGrid() {
        if (gridBindGroup_) wgpuBindGroupRelease(gridBindGroup_);
        if (gridBindGroupLayout_) wgpuBindGroupLayoutRelease(gridBindGroupLayout_);
        if (gridUniformBuffer_) wgpuBufferRelease(gridUniformBuffer_);
        if (gridPipeline_) wgpuRenderPipelineRelease(gridPipeline_);
        if (gridShader_) wgpuShaderModuleRelease(gridShader_);
    }

    // ─────────────────────────────────────────────────────────────────────────
    // Member Variables
    // ─────────────────────────────────────────────────────────────────────────

    // Context
    mgfx::Context& ctx_;
    mgfx::Window* window_;

    // Time
    float time_ = 0.0f;
    bool paused_ = false;

    // Camera
    OrbitControls camera_;

    // Offscreen rendering
    std::unique_ptr<mgfx::Offscreen3DTexture> offscreen_;

    // Visualization mode
    VisualizationMode vizMode_ = VisualizationMode::Bars3DHistory;

    // Visualizers
    std::unique_ptr<Bars3DVisualizer> bars_;
    std::unique_ptr<Bars3DHistoryVisualizer> bars3dHistory_;
    std::unique_ptr<WaterfallVisualizer> waterfall_;
    std::unique_ptr<WireframeMeshVisualizer> wireframeMesh_;
    std::unique_ptr<UnknownPleasuresVisualizer> unknownPleasures_;
    std::unique_ptr<CircularSpectrumVisualizer> circularSpectrum_;
    std::unique_ptr<Oscilloscope3DVisualizer> oscilloscope3d_;
    std::unique_ptr<SphereDeformVisualizer> sphereDeform_;
    std::unique_ptr<TunnelVisualizer> tunnel_;
    std::unique_ptr<ParticleFountainVisualizer> particleFountain_;
    std::unique_ptr<TerrainFlythroughVisualizer> terrainFlythrough_;
    std::unique_ptr<FrequencyRingsVisualizer> frequencyRings_;
    std::unique_ptr<AuroraVisualizer> aurora_;

    // Spectral history
    History history_;

    // Floor grid
    WGPUShaderModule gridShader_ = nullptr;
    WGPURenderPipeline gridPipeline_ = nullptr;
    WGPUBindGroupLayout gridBindGroupLayout_ = nullptr;
    WGPUBindGroup gridBindGroup_ = nullptr;
    WGPUBuffer gridUniformBuffer_ = nullptr;

    // Audio source
    int audioSource_ = 0;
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

    // Audio ring buffer
    std::array<float, kAudioRingSize> audioRingL_{};
    std::atomic<size_t> audioWritePos_{0};
    size_t fftReadPos_ = 0;

    // Test signal generation
    int testSignalType_ = 0;
    double signalPhase_ = 0.0;
    double sweepPhase_ = 0.0;
    float sweepFreq_ = 20.0f;
    float sweepMinFreq_ = 20.0f;
    float sweepMaxFreq_ = 10000.0f;
    float sweepSpeed_ = 2000.0f;
    float toneBaseFreq_ = 200.0f;
    int numTones_ = 5;
    float squareFreq_ = 440.0f;

    // FFT
    signalsmith::linear::Pow2RealFFT<float> fft_{1024};
    std::vector<float> fftInput_;
    std::vector<std::complex<float>> fftOutput_;
    std::vector<float> windowFunc_;
    std::vector<float> magnitudes_;

    int fftSize_ = 1024;
    int windowType_ = 1;  // Hann
    float overlapPercent_ = 75.0f;
    float dbFloor_ = -80.0f;
    float dbCeiling_ = 0.0f;
};
