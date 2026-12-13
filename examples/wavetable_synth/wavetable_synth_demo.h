#pragma once

#include "mgfx.h"
#include "mgfx_offscreen3d.h"
#include "mgfx_shader.h"
#include "wavetable_dsp.h"
#include "wavetable_3d.h"

#include "include/core/SkFont.h"
#include "include/core/SkRect.h"

#include <array>
#include <chrono>
#include <complex>
#include <memory>
#include <string>
#include <vector>

#ifdef _MSC_VER
#pragma warning(push)
#pragma warning(disable : 4244)
#endif
#include <signalsmith-linear/fft.h>
#ifdef _MSC_VER
#pragma warning(pop)
#endif

class SkCanvas;

class WavetableSynthDemo {
public:
    explicit WavetableSynthDemo(mgfx::Context& ctx);
    ~WavetableSynthDemo();

    WavetableSynthDemo(const WavetableSynthDemo&) = delete;
    WavetableSynthDemo& operator=(const WavetableSynthDemo&) = delete;

    void onRender(SkCanvas* canvas);
    void onEvent(const mgfx::Event& event);
    void setPreset(int index) { synth_.applyPreset(index); }

private:
    struct KnobSpec {
        std::string id;
        std::string label;
        SkRect bounds;
        float value = 0.5f;
        float modValue = 0.5f;   // Live modulated value (drawn as glowing second arc)
        bool hasMod = false;
        uint32_t accentColor = 0xFF00E5FF;
        std::string valueText;
    };

    struct PillSpec {
        std::string group;
        int index = 0;
        std::string label;
        SkRect bounds;
        bool active = false;
        uint32_t accentColor = 0xFF00E5FF;
    };

    // Layout & rendering helpers
    void updateAnalysis(float dt);
    void computeLayout(float w, float h);
    void drawBackground(SkCanvas* canvas, float w, float h);
    void drawHeader(SkCanvas* canvas);
    void drawCard(SkCanvas* canvas, const SkRect& r, const char* title, const char* subtitle, uint32_t accent);
    void drawWavetableCard(SkCanvas* canvas);
    void drawFilterCard(SkCanvas* canvas);
    void drawEnvelopeCard(SkCanvas* canvas);
    void drawLfoFxCard(SkCanvas* canvas);
    void drawScopeMetersCard(SkCanvas* canvas);
    void drawKeyboardStrip(SkCanvas* canvas);
    void drawKnob(SkCanvas* canvas, const KnobSpec& k, bool hovered, bool dragging);
    void drawPill(SkCanvas* canvas, const PillSpec& p, bool hovered);
    void drawTextCentered(SkCanvas* canvas, const char* text, float cx, float baselineY,
                          const SkFont& font, uint32_t color);
    void drawTextLeft(SkCanvas* canvas, const char* text, float x, float baselineY,
                      const SkFont& font, uint32_t color);
    void drawTextRight(SkCanvas* canvas, const char* text, float rightX, float baselineY,
                       const SkFont& font, uint32_t color);

    // Parameter mapping
    float getKnobValue(const std::string& id) const;
    void setKnobValue(const std::string& id, float v);
    std::string formatKnobValue(const std::string& id, float v) const;

    // Keyboard hit-testing
    int hitTestKeyboard(float x, float y) const;
    void handleComputerKey(int32_t keycode, bool down);

    mgfx::Context& ctx_;
    mgfx::Window* window_ = nullptr;

    aura::WavetableSynthEngine synth_;
    std::unique_ptr<aura::Wavetable3DRenderer> renderer3d_;
    std::unique_ptr<mgfx::Offscreen3DTexture> offscreen3d_;
    mgfx::RuntimeShader bgShader_;

    // Fonts
    SkFont fontTitle_;
    SkFont fontCardTitle_;
    SkFont fontLabel_;
    SkFont fontSmall_;
    SkFont fontMono_;

    // FFT & Scope Analysis
    static constexpr size_t kFFTSize = 1024;
    signalsmith::linear::Pow2RealFFT<float> fft_{kFFTSize};
    std::array<float, kFFTSize> hannWindow_{};
    std::array<float, kFFTSize> audioBufL_{};
    std::array<float, kFFTSize> audioBufR_{};
    std::array<float, kFFTSize> fftInput_{};
    std::array<std::complex<float>, kFFTSize / 2> fftOutput_{};
    std::array<float, kFFTSize / 2> spectrumSmooth_{};
    std::array<float, kFFTSize / 2> spectrumPeak_{};

    // Smoothed metering
    float meterPeakL_ = 0.0f, meterPeakR_ = 0.0f;
    float meterRmsL_ = 0.0f, meterRmsR_ = 0.0f;
    float meterHoldL_ = 0.0f, meterHoldR_ = 0.0f;
    float audioEnergy_ = 0.0f;

    // Cached mesh state
    int lastBank_ = -1;
    float lastWarp_ = -1.0f;

    // 3D Orbit camera state
    float camAzimuth_ = -0.46f;
    float camElevation_ = 0.42f;
    float camDistance_ = 4.15f;
    bool orbiting3D_ = false;
    float lastMouseX_ = 0.0f;
    float lastMouseY_ = 0.0f;

    // Layout rects (logical coords)
    float logicalW_ = 1280.0f;
    float logicalH_ = 800.0f;
    SkRect headerRect_{};
    SkRect wtCardRect_{};
    SkRect wtViewportRect_{};
    SkRect filterCardRect_{};
    SkRect filterPlotRect_{};
    SkRect envCardRect_{};
    SkRect envPlotRect_{};
    SkRect lfoCardRect_{};
    SkRect lfoPlotRect_{};
    SkRect scopeCardRect_{};
    SkRect scopePlotRect_{};
    SkRect metersRect_{};
    SkRect keyboardCardRect_{};
    SkRect keyboardKeysRect_{};

    std::vector<KnobSpec> knobs_;
    std::vector<PillSpec> pills_;

    // Interactive state
    float mouseX_ = -1.0f;
    float mouseY_ = -1.0f;
    std::string draggingKnobId_;
    float knobDragStartY_ = 0.0f;
    float knobDragStartVal_ = 0.0f;
    bool draggingFilterNode_ = false;
    int draggingEnvHandle_ = -1; // 0=A, 1=D/S, 2=R
    int mousePressedMidiNote_ = -1;
    int keyboardOctave_ = 4; // C4 base for computer keys
    std::array<bool, 128> computerKeyHeld_{};

    // Timing & FPS
    std::chrono::high_resolution_clock::time_point lastFrameTime_;
    float elapsedTime_ = 0.0f;
    float fpsSmooth_ = 60.0f;
};
