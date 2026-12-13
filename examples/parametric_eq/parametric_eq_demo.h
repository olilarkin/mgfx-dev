#pragma once

#include "mgfx.h"
#include "mgfx_dialogs.h"
#include "mgfx_shader.h"
#include "eq_dsp.h"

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

class ParametricEqDemo {
public:
    explicit ParametricEqDemo(mgfx::Context& ctx);
    ~ParametricEqDemo();

    ParametricEqDemo(const ParametricEqDemo&) = delete;
    ParametricEqDemo& operator=(const ParametricEqDemo&) = delete;

    void onRender(SkCanvas* canvas);
    void onEvent(const mgfx::Event& event);
    void loadAudioFile(const std::string& path);
    void setPreset(int idx) { engine_.applyPreset(idx); }

private:
    struct Pill {
        std::string group;
        int index = 0;
        std::string label;
        SkRect bounds;
        bool active = false;
        uint32_t accent = 0xFF00E5FF;
    };

    struct MiniKnob {
        std::string id;
        std::string label;
        SkRect bounds;
        float normValue = 0.5f;
        uint32_t accent = 0xFF00E5FF;
        std::string valueText;
    };

    void updateAnalysis(float dt);
    void computeLayout(float w, float h);
    void drawBackground(SkCanvas* canvas, float w, float h);
    void drawHeader(SkCanvas* canvas);
    void drawEqStage(SkCanvas* canvas);
    void drawBandInspectorBar(SkCanvas* canvas);
    void drawGoniometerCard(SkCanvas* canvas);
    void drawLoudnessCard(SkCanvas* canvas);
    void drawPill(SkCanvas* canvas, const Pill& p, bool hovered);
    void drawMiniKnob(SkCanvas* canvas, const MiniKnob& k, bool hovered, bool dragging);

    // Coordinate conversions for EQ plot (20 Hz .. 20 kHz, -18 dB .. +18 dB)
    float freqToX(float hz) const;
    float xToFreq(float x) const;
    float dbToY(float db) const;
    float yToDb(float y) const;

    void drawTextLeft(SkCanvas* canvas, const char* s, float x, float y, const SkFont& f, uint32_t c);
    void drawTextRight(SkCanvas* canvas, const char* s, float rx, float y, const SkFont& f, uint32_t c);
    void drawTextCentered(SkCanvas* canvas, const char* s, float cx, float y, const SkFont& f, uint32_t c);
    std::string freqToNoteName(float hz) const;
    void openAudioFileDialog();

    mgfx::Window* window_ = nullptr;
    std::unique_ptr<mgfx::dialogs::DialogContext> dialogs_;

    clarity::ParametricEqEngine engine_;
    mgfx::RuntimeShader bgShader_;

    SkFont fontTitle_;
    SkFont fontCard_;
    SkFont fontLabel_;
    SkFont fontSmall_;
    SkFont fontMono_;
    SkFont fontBigNum_;

    // Dual FFT (Pre-EQ and Post-EQ)
    static constexpr size_t kFFTSize = 2048;
    signalsmith::linear::Pow2RealFFT<float> fft_{kFFTSize};
    std::array<float, kFFTSize> hann_{};
    std::array<float, kFFTSize> preL_{}, preR_{}, postL_{}, postR_{};
    std::array<float, kFFTSize> fftIn_{};
    std::array<std::complex<float>, kFFTSize / 2> fftOut_{};
    std::array<float, kFFTSize / 2> preSpecDb_{};
    std::array<float, kFFTSize / 2> postSpecDb_{};
    std::array<float, kFFTSize / 2> postPeakDb_{};

    // Smoothed metering
    float peakL_ = 0.0f, peakR_ = 0.0f;
    float rmsL_ = 0.0f, rmsR_ = 0.0f;
    float holdL_ = 0.0f, holdR_ = 0.0f;
    float corrSmooth_ = 0.85f;
    float midSmooth_ = 0.3f, sideSmooth_ = 0.15f;
    float lufsSmooth_ = -14.0f;
    float energySmooth_ = 0.0f;

    // Layout rects
    SkRect headerRect_{};
    SkRect eqCardRect_{};
    SkRect eqPlotRect_{};
    SkRect pianoRulerRect_{};
    SkRect inspectorRect_{};
    SkRect gonioCardRect_{};
    SkRect gonioPlotRect_{};
    SkRect corrBarRect_{};
    SkRect loudCardRect_{};

    std::vector<Pill> pills_;
    std::vector<MiniKnob> knobs_;

    // Interaction
    float mouseX_ = -1.0f;
    float mouseY_ = -1.0f;
    int selectedBand_ = 3;
    int hoveredBand_ = -1;
    int draggingBand_ = -1;
    std::string draggingKnobId_;
    float knobStartY_ = 0.0f;
    float knobStartVal_ = 0.0f;
    std::chrono::high_resolution_clock::time_point lastClickTime_{};
    int lastClickedBand_ = -1;

    std::chrono::high_resolution_clock::time_point lastFrameTime_;
    float elapsedTime_ = 0.0f;
    float fpsSmooth_ = 60.0f;
};
