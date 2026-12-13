#pragma once

#include "mgfx.h"
#include "mgfx_bloom.h"
#include "mgfx_dialogs.h"
#include "mgfx_offscreen3d.h"
#include "cymatics_audio.h"

#include "include/core/SkFont.h"
#include "include/core/SkRect.h"

#include <webgpu/webgpu.h>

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

class CymaticsGpuDemo {
public:
    static constexpr uint32_t kNumParticles = 131072; // 128K GPU compute particles!
    static constexpr size_t kFFTSize = 1024;
    static constexpr size_t kNumBands = 64;

    enum class FieldMode : int {
        ChladniCymatics = 0,
        CurlNebula = 1,
        HarmonicAttractor = 2,
        Ferrofluid = 3
    };

    explicit CymaticsGpuDemo(mgfx::Context& ctx);
    ~CymaticsGpuDemo();

    CymaticsGpuDemo(const CymaticsGpuDemo&) = delete;
    CymaticsGpuDemo& operator=(const CymaticsGpuDemo&) = delete;

    void onRender(SkCanvas* canvas);
    void onEvent(const mgfx::Event& event);
    void setFieldMode(int m) { fieldMode_ = std::clamp(m, 0, 3); }
    void setPalette(int p) { palette_ = std::clamp(p, 0, 3); }
    void loadAudioFile(const std::string& path) { audio_.loadAudioFile(path); }

private:
    struct Pill {
        std::string group;
        int index = 0;
        std::string label;
        SkRect bounds;
        bool active = false;
        uint32_t accent = 0xFF00E5FF;
    };

    void initGpuResources();
    void releaseGpuResources();
    void updateAudioAnalysis(float dt);
    void dispatchCompute(float dt, float aspect);
    void drawHud(SkCanvas* canvas, float w, float h);
    void computeHudLayout(float w, float h);
    void drawPill(SkCanvas* canvas, const Pill& p, bool hovered);
    void drawTextLeft(SkCanvas* canvas, const char* s, float x, float y, const SkFont& f, uint32_t c);
    void drawTextRight(SkCanvas* canvas, const char* s, float rx, float y, const SkFont& f, uint32_t c);
    void drawTextCentered(SkCanvas* canvas, const char* s, float cx, float y, const SkFont& f, uint32_t c);
    void openAudioFileDialog();

    mgfx::Context& ctx_;
    mgfx::Window* window_ = nullptr;
    std::unique_ptr<mgfx::dialogs::DialogContext> dialogs_;

    cymatics::CymaticsAudioEngine audio_;
    std::unique_ptr<mgfx::Offscreen3DTexture> offscreen_;
    std::unique_ptr<mgfx::BloomEffect> bloom_;

    // WebGPU Compute + Render resources
    WGPUBuffer particleBuffer_ = nullptr;
    WGPUBuffer simUniformBuffer_ = nullptr;
    WGPUBuffer spectrumBuffer_ = nullptr;

    WGPUComputePipeline computePipeline_ = nullptr;
    WGPUBindGroupLayout computeBgl_ = nullptr;
    WGPUBindGroup computeBindGroup_ = nullptr;

    WGPURenderPipeline renderPipeline_ = nullptr;
    WGPUBindGroupLayout renderBgl_ = nullptr;
    WGPUBindGroup renderBindGroup_ = nullptr;

    // Audio FFT analysis
    signalsmith::linear::Pow2RealFFT<float> fft_{kFFTSize};
    std::array<float, kFFTSize> hann_{};
    std::array<float, kFFTSize> audioL_{};
    std::array<float, kFFTSize> audioR_{};
    std::array<float, kFFTSize> fftIn_{};
    std::array<std::complex<float>, kFFTSize / 2> fftOut_{};
    std::array<float, kNumBands> bandsSmooth_{};

    float bassEnergy_ = 0.0f;
    float midEnergy_ = 0.0f;
    float trebleEnergy_ = 0.0f;
    float prevBass_ = 0.0f;
    float beatPulse_ = 0.0f;
    float spectralCentroid_ = 0.35f;

    // Chladni resonant mode targets
    float chladniN_ = 3.0f;
    float chladniM_ = 5.0f;
    float chladniTargetN_ = 3.0f;
    float chladniTargetM_ = 5.0f;
    int chladniStep_ = 0;
    float chladniTimer_ = 0.0f;

    // Interactive state
    int fieldMode_ = 0;
    int palette_ = 0;
    bool bloomEnabled_ = true;
    bool showHud_ = true;

    float mouseX_ = 0.0f;
    float mouseY_ = 0.0f;
    float logicalW_ = 1280.0f;
    float logicalH_ = 800.0f;
    int mouseForceMode_ = 0; // 0=none, 1=attract/vortex, -1=repel

    // HUD layout
    SkFont fontTitle_;
    SkFont fontSmall_;
    SkFont fontMono_;
    SkRect topBarRect_{};
    SkRect bottomBarRect_{};
    SkRect miniSpecRect_{};
    std::vector<Pill> pills_;

    std::chrono::high_resolution_clock::time_point lastFrameTime_;
    float elapsedTime_ = 0.0f;
    float fpsSmooth_ = 60.0f;
};
