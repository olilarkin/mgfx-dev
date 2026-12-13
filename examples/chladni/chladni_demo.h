#pragma once

#include <mgfx/mgfx.h>
#include "chladni_settings.h"
#include "audio_generator.h"
#include "modal_plate.h"
#include "plate_visualizer.h"
#include <webgpu/webgpu.h>
#include <array>
#include <memory>
#include <string>
#include <vector>

class SkCanvas;

namespace mgfx {

// Chladni Plate
//
// A vibrating metal plate you can hear and see. A WebGPU compute shader sums
// thousands of vibration modes per audio sample; the same modal state drives a
// sand simulation that settles into Chladni figures.
//
//   Skia   - background, mode spectrum, oscilloscope, text
//   WebGPU - audio synthesis, amplitude field, sand simulation, plate rendering
//   ImGui  - controls
class ChladniDemo {
public:
    ChladniDemo(Context& ctx, Window* window);
    ~ChladniDemo();

    ChladniDemo(const ChladniDemo&) = delete;
    ChladniDemo& operator=(const ChladniDemo&) = delete;

    void update(float deltaTime);
    void renderSkia(SkCanvas* canvas, int width, int height);
    void renderGpu(WGPURenderPassEncoder pass);
    void renderImGui();
    void onEvent(const Event& event);

    bool isValid() const { return plate_->isValid() && visualizer_->isValid(); }
    void applySettings(const MGFXChladniSettings& settings);
    void setSuspended(bool suspended);
    void nativeAction(int action);
    bool tourEnabled() const { return tour_; }
    bool driveEnabled() const { return plate_->driveEnabled(); }
    float driveFrequency() const { return plate_->driveFrequency(); }
    float outputPeak() const { return plate_->outputPeak(); }
    bool audioAvailable() const { return audio_->isValid(); }
    void setNativeHost(bool native) { nativeHost_ = native; }
    void setControlPanelVisible(bool visible) { controlPanelVisible_ = visible; }

    // Command-line options
    void setTour(bool enabled);
    void startDrive(float frequency);
    void selectPreset(int index) { applyPreset(index); }
    void setWavPath(const std::string& path) { wavPath_ = path; }

    // Write the recorded audio (if --wav was given). Call before exit.
    void finish();

private:
    struct Rect {
        float x = 0, y = 0, w = 0, h = 0;
        bool contains(float px, float py) const {
            return px >= x && px < x + w && py >= y && py < y + h;
        }
    };

    struct Preset {
        const char* name;
        float fundamental;
        float stiffness;
        ModalPlate::Edges edges;
        float damping;
        float dampingHF;
        float hardness;
    };
    static const std::array<Preset, 5> kPresets;

    bool suspended_ = false, nativeHost_ = false, controlPanelVisible_ = true;
    Window* window_;
    std::unique_ptr<AudioGenerator> audio_;
    std::unique_ptr<ModalPlate> plate_;
    std::unique_ptr<PlateVisualizer> visualizer_;

    // Layout in pixels, recomputed every frame
    float scale_ = 1.0f;
    int targetWidth_ = 0;
    int targetHeight_ = 0;
    Rect plateRect_;
    Rect stripRect_;
    Rect spectrumRect_;
    Rect scopeRect_;
    void updateLayout(int width, int height);

    // Interaction
    enum class Drag { None, Strike, Driver, Frequency };
    Drag drag_ = Drag::None;
    float lastTap_[2] = {0.0f, 0.0f};
    void strikeAt(float u, float v, float velocity);
    void setDriveFromSpectrum(float px);
    void stepResonance(int direction);
    void applyPreset(int index);
    int preset_ = 0;

    // Tour: walk up through the resonances the driver can excite
    bool tour_ = false;
    float tourTimer_ = 0.0f;
    int tourStep_ = 0;
    void updateTour(float deltaTime);

    // Audio
    float volume_ = 0.8f;
    double unplayedSamples_ = 0.0;  // Pacing when there is no audio device
    std::array<float, ModalPlate::kBufferSize> scope_{};
    float level_ = 0.0f;
    std::string wavPath_;
    std::vector<int16_t> wavData_;
    void generateAudio(float deltaTime);
    void consume(const float* stereo);

    // Spectrum helpers
    static constexpr float kMinFreq = 20.0f;
    static constexpr float kMaxFreq = 20000.0f;
    float freqToX(float frequency) const;
    float xToFreq(float px) const;

    void drawStrip(SkCanvas* canvas);
};

} // namespace mgfx
