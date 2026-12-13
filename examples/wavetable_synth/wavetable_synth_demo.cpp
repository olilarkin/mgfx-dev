#include "wavetable_synth_demo.h"
#include "mgfx_fonts.h"
#include "mgfx_graphite.h"

#include "include/core/SkCanvas.h"
#include "include/core/SkColor.h"
#include "include/core/SkFontMgr.h"
#include "include/core/SkFontStyle.h"
#include "include/core/SkImage.h"
#include "include/core/SkPaint.h"
#include "include/core/SkPath.h"
#include "include/core/SkPathBuilder.h"
#include "include/core/SkRRect.h"
#include "include/core/SkSamplingOptions.h"
#include "include/core/SkShader.h"
#include "include/effects/SkGradient.h"

#include <SDL3/SDL_keycode.h>

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace {

// Subtle audio-reactive obsidian aurora backdrop in SkSL
const char* kBackdropSkSL = R"(
uniform float2 uRes;
uniform float uTime;
uniform float uEnergy;
uniform float uMorph;

half4 main(float2 fragCoord) {
    float2 uv = fragCoord / max(uRes, float2(1.0));
    float2 p = uv - float2(0.5, 0.45);

    // Deep obsidian base
    float3 col = float3(0.032, 0.042, 0.068);

    // Soft floating cyan & violet ambient nebula blooms
    float2 c1 = float2(0.28 + 0.08 * sin(uTime * 0.35), 0.30 + 0.06 * cos(uTime * 0.27));
    float2 c2 = float2(0.75 + 0.07 * cos(uTime * 0.29), 0.42 + 0.08 * sin(uTime * 0.23));
    float d1 = length((uv - c1) * float2(1.3, 1.0));
    float d2 = length((uv - c2) * float2(1.3, 1.0));

    float g1 = exp(-d1 * d1 * 5.2) * (0.14 + 0.16 * uEnergy);
    float g2 = exp(-d2 * d2 * 4.8) * (0.11 + 0.14 * uMorph);

    col += float3(0.0, 0.72, 0.95) * g1;
    col += float3(0.68, 0.16, 0.88) * g2;

    // Subtle micro-dot technical grid
    float2 grid = fract(fragCoord / 28.0);
    float dotMask = smoothstep(0.07, 0.02, length(grid - float2(0.5)));
    col += float3(0.10, 0.16, 0.26) * dotMask * 0.22;

    // Soft vignette
    float vig = 1.0 - dot(p, p) * 0.72;
    col *= clamp(vig, 0.45, 1.0);

    return half4(half3(col), 1.0);
}
)";

constexpr uint32_t kColCyan    = 0xFF00E5FF;
constexpr uint32_t kColMagenta = 0xFFE040FB;
constexpr uint32_t kColAmber   = 0xFFFFB300;
constexpr uint32_t kColGreen   = 0xFF00E676;
constexpr uint32_t kColText    = 0xFFEAF2FF;
constexpr uint32_t kColMuted   = 0xFF7B8CA6;

SkColor withAlpha(uint32_t argb, uint8_t alpha) {
    return (argb & 0x00FFFFFFu) | (static_cast<uint32_t>(alpha) << 24);
}

SkColor4f toColor4f(uint32_t argb) {
    return SkColor4f::FromColor(argb);
}

bool isBlackMidi(int midi) {
    int n = midi % 12;
    return n == 1 || n == 3 || n == 6 || n == 8 || n == 10;
}

} // namespace

WavetableSynthDemo::WavetableSynthDemo(mgfx::Context& ctx)
    : ctx_(ctx)
    , window_(ctx.windows()[0])
    , lastFrameTime_(std::chrono::high_resolution_clock::now())
{
    // Compile SkSL backdrop shader
    auto res = mgfx::RuntimeShader::MakeShader(kBackdropSkSL);
    if (res.ok()) {
        bgShader_ = std::move(*res);
    }

    // Initialize platform fonts via mgfx::getFontManager()
    auto fontMgr = mgfx::getFontManager();
    auto boldTf = fontMgr->matchFamilyStyle("Segoe UI", SkFontStyle::Bold());
    if (!boldTf) boldTf = fontMgr->matchFamilyStyle(nullptr, SkFontStyle::Bold());
    auto regTf = fontMgr->matchFamilyStyle("Segoe UI", SkFontStyle::Normal());
    if (!regTf) regTf = fontMgr->matchFamilyStyle(nullptr, SkFontStyle::Normal());
    auto monoTf = fontMgr->matchFamilyStyle("Consolas", SkFontStyle::Normal());
    if (!monoTf) monoTf = fontMgr->matchFamilyStyle("Menlo", SkFontStyle::Normal());
    if (!monoTf) monoTf = regTf;

    fontTitle_     = SkFont(boldTf, 18.0f);
    fontCardTitle_ = SkFont(boldTf, 12.0f);
    fontLabel_     = SkFont(regTf, 11.0f);
    fontSmall_     = SkFont(regTf, 9.5f);
    fontMono_      = SkFont(monoTf, 10.5f);

    // Precompute Hann window for FFT
    for (size_t i = 0; i < kFFTSize; ++i) {
        hannWindow_[i] = 0.5f * (1.0f - std::cos(static_cast<float>(2.0 * M_PI * i) / static_cast<float>(kFFTSize - 1)));
    }
    spectrumSmooth_.fill(-90.0f);
    spectrumPeak_.fill(-90.0f);

    // Initialize 3D WebGPU renderer + offscreen MSAA texture
    renderer3d_ = std::make_unique<aura::Wavetable3DRenderer>(ctx_.device(), ctx_.queue(), 4);
    offscreen3d_ = mgfx::Offscreen3DTexture::Create(
        ctx_.device(), ctx_.queue(), 640, 360,
        WGPUTextureFormat_BGRA8Unorm, true, 4
    );

    // Hook callbacks
#ifdef MGFX_HAS_GRAPHITE
    window_->setSkiaRenderCallback([this](SkCanvas* canvas) { onRender(canvas); });
#endif
    window_->setEventCallback([this](const mgfx::Event& event) { onEvent(event); });
}

WavetableSynthDemo::~WavetableSynthDemo() = default;

void WavetableSynthDemo::updateAnalysis(float dt) {
    // Ensure synth runs even if headless/no audio device
    synth_.pumpIfSilent(dt);

    // Read recent stereo audio
    synth_.readRecentAudio(audioBufL_.data(), audioBufR_.data(), kFFTSize);

    // Compute FFT of mono sum
    for (size_t i = 0; i < kFFTSize; ++i) {
        fftInput_[i] = 0.5f * (audioBufL_[i] + audioBufR_[i]) * hannWindow_[i];
    }
    fft_.fft(fftInput_.data(), fftOutput_.data());

    const float scale = 2.0f / static_cast<float>(kFFTSize);
    const float smoothUp = std::min(1.0f, dt * 28.0f);
    const float smoothDown = std::min(1.0f, dt * 8.5f);
    const float peakFall = dt * 22.0f;

    for (size_t i = 0; i < kFFTSize / 2; ++i) {
        float mag = std::abs(fftOutput_[i]) * scale;
        float db = 20.0f * std::log10(std::max(mag, 1e-5f));
        db = std::clamp(db, -85.0f, 6.0f);
        if (db > spectrumSmooth_[i]) {
            spectrumSmooth_[i] += (db - spectrumSmooth_[i]) * smoothUp;
        } else {
            spectrumSmooth_[i] += (db - spectrumSmooth_[i]) * smoothDown;
        }
        if (spectrumSmooth_[i] > spectrumPeak_[i]) {
            spectrumPeak_[i] = spectrumSmooth_[i];
        } else {
            spectrumPeak_[i] = std::max(spectrumSmooth_[i], spectrumPeak_[i] - peakFall);
        }
    }

    // Smooth meters
    float pL = synth_.peakL();
    float pR = synth_.peakR();
    float rL = synth_.rmsL();
    float rR = synth_.rmsR();
    float atk = std::min(1.0f, dt * 35.0f);
    float rel = std::min(1.0f, dt * 7.0f);
    meterPeakL_ += (pL - meterPeakL_) * (pL > meterPeakL_ ? atk : rel);
    meterPeakR_ += (pR - meterPeakR_) * (pR > meterPeakR_ ? atk : rel);
    meterRmsL_  += (rL - meterRmsL_)  * (rL > meterRmsL_  ? atk : rel);
    meterRmsR_  += (rR - meterRmsR_)  * (rR > meterRmsR_  ? atk : rel);
    meterHoldL_ = std::max(meterPeakL_, meterHoldL_ - dt * 0.28f);
    meterHoldR_ = std::max(meterPeakR_, meterHoldR_ - dt * 0.28f);
    audioEnergy_ = std::clamp((meterRmsL_ + meterRmsR_) * 1.6f, 0.0f, 1.0f);

    // Subtle idle camera breathe
    if (!orbiting3D_) {
        camAzimuth_ = -0.46f + 0.11f * std::sin(elapsedTime_ * 0.32f);
    }

    // Update 3D wavetable mesh if bank or warp changed
    int curBank = synth_.params().bank.load(std::memory_order_relaxed);
    float curWarp = synth_.params().warp.load(std::memory_order_relaxed);
    if (curBank != lastBank_ || std::abs(curWarp - lastWarp_) > 0.002f) {
        renderer3d_->updateMesh(synth_.bankData(curBank), curWarp);
        lastBank_ = curBank;
        lastWarp_ = curWarp;
    }
    renderer3d_->updateActiveSlice(synth_.liveModMorph());
}

void WavetableSynthDemo::computeLayout(float w, float h) {
    logicalW_ = w;
    logicalH_ = h;

    const float pad = 12.0f;
    const float gap = 10.0f;
    const float headerH = 48.0f;
    const float kbH = std::clamp(h * 0.135f, 88.0f, 118.0f);
    const float bodyH = h - headerH - kbH - pad * 2.0f - gap * 2.0f;
    const float topRowH = bodyH * 0.61f;
    const float midRowH = bodyH - topRowH - gap;

    headerRect_ = SkRect::MakeXYWH(pad, pad, w - pad * 2.0f, headerH);

    float topY = headerRect_.bottom() + gap;
    float wtW = (w - pad * 2.0f - gap) * 0.56f;
    float fltW = (w - pad * 2.0f - gap) - wtW;
    wtCardRect_ = SkRect::MakeXYWH(pad, topY, wtW, topRowH);
    filterCardRect_ = SkRect::MakeXYWH(wtCardRect_.right() + gap, topY, fltW, topRowH);

    // Inner viewports
    const float cardHeadH = 30.0f;
    const float knobRowH = 82.0f;
    wtViewportRect_ = SkRect::MakeLTRB(
        wtCardRect_.left() + 10.0f,
        wtCardRect_.top() + cardHeadH + 4.0f,
        wtCardRect_.right() - 10.0f,
        wtCardRect_.bottom() - knobRowH - 6.0f
    );
    filterPlotRect_ = SkRect::MakeLTRB(
        filterCardRect_.left() + 12.0f,
        filterCardRect_.top() + cardHeadH + 6.0f,
        filterCardRect_.right() - 12.0f,
        filterCardRect_.bottom() - knobRowH - 6.0f
    );

    // Middle row: ADSR (34%), LFO+FX (38%), Scope+Meters (28%)
    float midY = wtCardRect_.bottom() + gap;
    float midAvailW = w - pad * 2.0f - gap * 2.0f;
    float envW = midAvailW * 0.34f;
    float lfoW = midAvailW * 0.39f;
    float scpW = midAvailW - envW - lfoW;

    envCardRect_ = SkRect::MakeXYWH(pad, midY, envW, midRowH);
    lfoCardRect_ = SkRect::MakeXYWH(envCardRect_.right() + gap, midY, lfoW, midRowH);
    scopeCardRect_ = SkRect::MakeXYWH(lfoCardRect_.right() + gap, midY, scpW, midRowH);

    envPlotRect_ = SkRect::MakeLTRB(
        envCardRect_.left() + 12.0f,
        envCardRect_.top() + cardHeadH + 6.0f,
        envCardRect_.right() - 12.0f,
        envCardRect_.bottom() - 28.0f
    );

    float lfoPlotH = std::max(44.0f, (midRowH - cardHeadH - 18.0f) * 0.40f);
    lfoPlotRect_ = SkRect::MakeLTRB(
        lfoCardRect_.left() + 12.0f,
        lfoCardRect_.top() + cardHeadH + 4.0f,
        lfoCardRect_.right() - 12.0f,
        lfoCardRect_.top() + cardHeadH + 4.0f + lfoPlotH
    );

    float metersW = 58.0f;
    scopePlotRect_ = SkRect::MakeLTRB(
        scopeCardRect_.left() + 12.0f,
        scopeCardRect_.top() + cardHeadH + 6.0f,
        scopeCardRect_.right() - metersW - 18.0f,
        scopeCardRect_.bottom() - 12.0f
    );
    metersRect_ = SkRect::MakeLTRB(
        scopePlotRect_.right() + 10.0f,
        scopeCardRect_.top() + cardHeadH + 6.0f,
        scopeCardRect_.right() - 12.0f,
        scopeCardRect_.bottom() - 12.0f
    );

    // Bottom keyboard strip
    float kbY = envCardRect_.bottom() + gap;
    keyboardCardRect_ = SkRect::MakeXYWH(pad, kbY, w - pad * 2.0f, kbH);
    keyboardKeysRect_ = SkRect::MakeLTRB(
        keyboardCardRect_.left() + 112.0f,
        keyboardCardRect_.top() + 10.0f,
        keyboardCardRect_.right() - 12.0f,
        keyboardCardRect_.bottom() - 10.0f
    );

    // ── Build interactive pills ───────────────────────────────────────────────
    pills_.clear();

    // Presets in header
    const auto& presets = aura::getPresets();
    float px = headerRect_.left() + 218.0f;
    float py = headerRect_.top() + 11.0f;
    float ph = 26.0f;
    int activeP = synth_.activePreset();
    for (int i = 0; i < static_cast<int>(presets.size()); ++i) {
        float pw = 86.0f;
        pills_.push_back({"preset", i, presets[static_cast<size_t>(i)].name,
                          SkRect::MakeXYWH(px, py, pw, ph), i == activeP, kColCyan});
        px += pw + 6.0f;
    }

    // Auto Jam & Audio buttons on right of header
    float rightX = headerRect_.right() - 12.0f;
    bool muted = synth_.params().audioMuted.load(std::memory_order_relaxed);
    pills_.push_back({"audio", 0, muted ? "MUTED" : "AUDIO ON",
                      SkRect::MakeXYWH(rightX - 78.0f, py, 78.0f, ph), !muted, kColGreen});
    rightX -= 84.0f;
    bool jam = synth_.params().autoJam.load(std::memory_order_relaxed);
    pills_.push_back({"jam", 0, jam ? "AUTO JAM" : "JAM OFF",
                      SkRect::MakeXYWH(rightX - 84.0f, py, 84.0f, ph), jam, kColMagenta});

    // Wavetable bank selector pills in top-right of WT card
    int curBank = synth_.params().bank.load(std::memory_order_relaxed);
    const char* bankShort[aura::kNumBanks] = {"HARM", "ACID", "FM", "CHOIR", "FOLD"};
    float bRight = wtCardRect_.right() - 10.0f;
    for (int i = aura::kNumBanks - 1; i >= 0; --i) {
        float bw = 46.0f;
        pills_.push_back({"bank", i, bankShort[i],
                          SkRect::MakeXYWH(bRight - bw, wtCardRect_.top() + 6.0f, bw, 20.0f),
                          i == curBank, kColCyan});
        bRight -= bw + 4.0f;
    }

    // Filter mode pills in top-right of Filter card
    int fMode = synth_.params().filterMode.load(std::memory_order_relaxed);
    const char* fNames[3] = {"LP", "BP", "HP"};
    float fRight = filterCardRect_.right() - 10.0f;
    for (int i = 2; i >= 0; --i) {
        float fw = 34.0f;
        pills_.push_back({"filter", i, fNames[i],
                          SkRect::MakeXYWH(fRight - fw, filterCardRect_.top() + 6.0f, fw, 20.0f),
                          i == fMode, kColMagenta});
        fRight -= fw + 4.0f;
    }

    // LFO shape pills in top-right of LFO card
    int lShape = synth_.params().lfoShape.load(std::memory_order_relaxed);
    const char* lNames[4] = {"SIN", "TRI", "SAW", "S&H"};
    float lRight = lfoCardRect_.right() - 10.0f;
    for (int i = 3; i >= 0; --i) {
        float lw = 34.0f;
        pills_.push_back({"lfo", i, lNames[i],
                          SkRect::MakeXYWH(lRight - lw, lfoCardRect_.top() + 6.0f, lw, 20.0f),
                          i == lShape, kColAmber});
        lRight -= lw + 4.0f;
    }

    // ── Build interactive knobs ───────────────────────────────────────────────
    knobs_.clear();
    auto addKnobRow = [&](const SkRect& area, const std::vector<std::tuple<const char*, const char*, uint32_t, bool, float>>& defs) {
        float count = static_cast<float>(defs.size());
        float cellW = area.width() / count;
        float kSize = std::min({cellW - 8.0f, area.height() - 14.0f, 52.0f});
        for (size_t i = 0; i < defs.size(); ++i) {
            auto [id, label, col, hasMod, modVal] = defs[i];
            float cx = area.left() + cellW * (static_cast<float>(i) + 0.5f);
            float cy = area.top() + kSize * 0.5f + 4.0f;
            float val = getKnobValue(id);
            KnobSpec ks;
            ks.id = id;
            ks.label = label;
            ks.bounds = SkRect::MakeXYWH(cx - kSize * 0.5f, cy - kSize * 0.5f, kSize, kSize);
            ks.value = val;
            ks.hasMod = hasMod;
            ks.modValue = modVal;
            ks.accentColor = col;
            ks.valueText = formatKnobValue(id, val);
            knobs_.push_back(std::move(ks));
        }
    };

    // Wavetable bottom knob strip
    SkRect wtKnobStrip = SkRect::MakeLTRB(
        wtCardRect_.left() + 14.0f, wtViewportRect_.bottom() + 6.0f,
        wtCardRect_.right() - 14.0f, wtCardRect_.bottom() - 4.0f);
    addKnobRow(wtKnobStrip, {
        {"morph",  "MORPH",  kColCyan, true,  synth_.liveModMorph()},
        {"warp",   "WARP",   kColCyan, false, 0.0f},
        {"unison", "SPREAD", kColCyan, false, 0.0f},
        {"detune", "DETUNE", kColCyan, false, 0.0f}
    });

    // Filter bottom knob strip
    SkRect fltKnobStrip = SkRect::MakeLTRB(
        filterCardRect_.left() + 14.0f, filterPlotRect_.bottom() + 6.0f,
        filterCardRect_.right() - 14.0f, filterCardRect_.bottom() - 4.0f);
    addKnobRow(fltKnobStrip, {
        {"cutoff", "CUTOFF",  kColMagenta, true,  synth_.liveModCutoff()},
        {"reso",   "RESO",    kColMagenta, false, 0.0f},
        {"envflt", "ENV AMT", kColMagenta, false, 0.0f}
    });

    // LFO + Space FX knob strip
    SkRect lfoKnobStrip = SkRect::MakeLTRB(
        lfoCardRect_.left() + 8.0f, lfoPlotRect_.bottom() + 6.0f,
        lfoCardRect_.right() - 8.0f, lfoCardRect_.bottom() - 4.0f);
    addKnobRow(lfoKnobStrip, {
        {"lfo_rate",   "RATE",   kColAmber, false, 0.0f},
        {"lfo_morph",  "LFO>WT", kColAmber, false, 0.0f},
        {"lfo_cutoff", "LFO>FL", kColAmber, false, 0.0f},
        {"chorus",     "CHORUS", kColGreen, false, 0.0f},
        {"delay",      "DELAY",  kColGreen, false, 0.0f}
    });
}

float WavetableSynthDemo::getKnobValue(const std::string& id) const {
    const auto& p = synth_.params();
    if (id == "morph")      return p.morph.load(std::memory_order_relaxed);
    if (id == "warp")       return p.warp.load(std::memory_order_relaxed);
    if (id == "unison")     return p.unisonSpread.load(std::memory_order_relaxed);
    if (id == "detune")     return p.detune.load(std::memory_order_relaxed);
    if (id == "cutoff")     return p.cutoff.load(std::memory_order_relaxed);
    if (id == "reso")       return p.resonance.load(std::memory_order_relaxed);
    if (id == "envflt")     return p.envToFilter.load(std::memory_order_relaxed) * 0.5f + 0.5f;
    if (id == "lfo_rate")   return p.lfoRate.load(std::memory_order_relaxed);
    if (id == "lfo_morph")  return p.lfoToMorph.load(std::memory_order_relaxed);
    if (id == "lfo_cutoff") return p.lfoToCutoff.load(std::memory_order_relaxed);
    if (id == "chorus")     return p.chorusMix.load(std::memory_order_relaxed);
    if (id == "delay")      return p.delayMix.load(std::memory_order_relaxed);
    return 0.5f;
}

void WavetableSynthDemo::setKnobValue(const std::string& id, float v) {
    v = std::clamp(v, 0.0f, 1.0f);
    auto& p = synth_.params();
    if (id == "morph")      p.morph.store(v, std::memory_order_relaxed);
    else if (id == "warp")       p.warp.store(v, std::memory_order_relaxed);
    else if (id == "unison")     p.unisonSpread.store(v, std::memory_order_relaxed);
    else if (id == "detune")     p.detune.store(v, std::memory_order_relaxed);
    else if (id == "cutoff")     p.cutoff.store(v, std::memory_order_relaxed);
    else if (id == "reso")       p.resonance.store(v, std::memory_order_relaxed);
    else if (id == "envflt")     p.envToFilter.store((v - 0.5f) * 2.0f, std::memory_order_relaxed);
    else if (id == "lfo_rate")   p.lfoRate.store(v, std::memory_order_relaxed);
    else if (id == "lfo_morph")  p.lfoToMorph.store(v, std::memory_order_relaxed);
    else if (id == "lfo_cutoff") p.lfoToCutoff.store(v, std::memory_order_relaxed);
    else if (id == "chorus")     p.chorusMix.store(v, std::memory_order_relaxed);
    else if (id == "delay")      p.delayMix.store(v, std::memory_order_relaxed);
}

std::string WavetableSynthDemo::formatKnobValue(const std::string& id, float v) const {
    char buf[32];
    if (id == "cutoff") {
        float hz = aura::normToCutoffHz(v);
        if (hz >= 1000.0f) std::snprintf(buf, sizeof(buf), "%.1fk", hz / 1000.0f);
        else std::snprintf(buf, sizeof(buf), "%.0fHz", hz);
    } else if (id == "lfo_rate") {
        std::snprintf(buf, sizeof(buf), "%.2fHz", aura::normToLfoHz(v));
    } else if (id == "envflt") {
        std::snprintf(buf, sizeof(buf), "%+.0f%%", (v - 0.5f) * 200.0f);
    } else {
        std::snprintf(buf, sizeof(buf), "%.0f%%", v * 100.0f);
    }
    return buf;
}

void WavetableSynthDemo::drawTextCentered(SkCanvas* canvas, const char* text, float cx, float baselineY,
                                          const SkFont& font, uint32_t color) {
    SkPaint p;
    p.setAntiAlias(true);
    p.setColor(color);
    float tw = font.measureText(text, std::strlen(text), SkTextEncoding::kUTF8);
    canvas->drawString(text, cx - tw * 0.5f, baselineY, font, p);
}

void WavetableSynthDemo::drawTextLeft(SkCanvas* canvas, const char* text, float x, float baselineY,
                                      const SkFont& font, uint32_t color) {
    SkPaint p;
    p.setAntiAlias(true);
    p.setColor(color);
    canvas->drawString(text, x, baselineY, font, p);
}

void WavetableSynthDemo::drawTextRight(SkCanvas* canvas, const char* text, float rightX, float baselineY,
                                       const SkFont& font, uint32_t color) {
    SkPaint p;
    p.setAntiAlias(true);
    p.setColor(color);
    float tw = font.measureText(text, std::strlen(text), SkTextEncoding::kUTF8);
    canvas->drawString(text, rightX - tw, baselineY, font, p);
}

void WavetableSynthDemo::drawBackground(SkCanvas* canvas, float w, float h) {
    if (bgShader_.isValid()) {
        mgfx::UniformData u;
        u.set("uRes", w, h)
         .set("uTime", elapsedTime_)
         .set("uEnergy", audioEnergy_)
         .set("uMorph", synth_.liveModMorph());
        if (auto sh = bgShader_.makeShader(u)) {
            SkPaint p;
            p.setShader(sh);
            canvas->drawRect(SkRect::MakeWH(w, h), p);
            return;
        }
    }
    canvas->clear(0xFF080B12);
}

void WavetableSynthDemo::drawCard(SkCanvas* canvas, const SkRect& r, const char* title,
                                  const char* subtitle, uint32_t accent) {
    SkRRect rr = SkRRect::MakeRectXY(r, 10.0f, 10.0f);

    // Subtle dark glass fill
    SkPaint fill;
    fill.setAntiAlias(true);
    SkPoint pts[2] = {{r.left(), r.top()}, {r.left(), r.bottom()}};
    SkColor4f cols[2] = {toColor4f(0xE6111724), toColor4f(0xEB0B0F19)};
    fill.setShader(SkShaders::LinearGradient(pts, SkGradient({cols, SkTileMode::kClamp}, {})));
    canvas->drawRRect(rr, fill);

    // Top accent glow line
    SkPaint accentLine;
    accentLine.setAntiAlias(true);
    SkPoint aPts[2] = {{r.left() + 14.0f, r.top()}, {r.left() + 140.0f, r.top()}};
    SkColor4f aCols[2] = {toColor4f(withAlpha(accent, 210)), toColor4f(withAlpha(accent, 0))};
    accentLine.setShader(SkShaders::LinearGradient(aPts, SkGradient({aCols, SkTileMode::kClamp}, {})));
    accentLine.setStrokeWidth(2.0f);
    accentLine.setStyle(SkPaint::kStroke_Style);
    canvas->drawLine(r.left() + 14.0f, r.top() + 0.8f, r.left() + 140.0f, r.top() + 0.8f, accentLine);

    // Crisp hairline border
    SkPaint border;
    border.setAntiAlias(true);
    border.setStyle(SkPaint::kStroke_Style);
    border.setStrokeWidth(1.0f);
    border.setColor(0xFF23304A);
    canvas->drawRRect(rr, border);

    // Title dot + title text
    float subtitleX = r.left() + 26.0f;
    if (title && title[0]) {
        SkPaint dot;
        dot.setAntiAlias(true);
        dot.setColor(accent);
        canvas->drawCircle(r.left() + 16.0f, r.top() + 16.0f, 3.2f, dot);
        drawTextLeft(canvas, title, r.left() + 26.0f, r.top() + 20.5f, fontCardTitle_, kColText);
        subtitleX += fontCardTitle_.measureText(title, std::strlen(title), SkTextEncoding::kUTF8) + 12.0f;
    }
    if (subtitle && subtitle[0]) {
        drawTextLeft(canvas, subtitle, subtitleX, r.top() + 20.0f, fontSmall_, kColMuted);
    }
}

void WavetableSynthDemo::drawHeader(SkCanvas* canvas) {
    SkRRect rr = SkRRect::MakeRectXY(headerRect_, 10.0f, 10.0f);
    SkPaint bg;
    bg.setAntiAlias(true);
    bg.setColor(0xE8101624);
    canvas->drawRRect(rr, bg);

    SkPaint border;
    border.setAntiAlias(true);
    border.setStyle(SkPaint::kStroke_Style);
    border.setStrokeWidth(1.0f);
    border.setColor(0xFF253552);
    canvas->drawRRect(rr, border);

    // Brand emblem: glowing wave icon
    float ix = headerRect_.left() + 18.0f;
    float iy = headerRect_.centerY();
    SkPaint iconGlow;
    iconGlow.setAntiAlias(true);
    iconGlow.setStyle(SkPaint::kStroke_Style);
    iconGlow.setStrokeCap(SkPaint::kRound_Cap);
    SkPathBuilder wave;
    for (int i = 0; i <= 16; ++i) {
        float t = static_cast<float>(i) / 16.0f;
        float x = ix + t * 24.0f;
        float y = iy + std::sin(t * static_cast<float>(2.0 * M_PI) + elapsedTime_ * 4.0f) * 8.0f * std::sin(t * static_cast<float>(M_PI));
        if (i == 0) wave.moveTo(x, y); else wave.lineTo(x, y);
    }
    SkPath wp = wave.detach();
    iconGlow.setColor(withAlpha(kColCyan, 70));
    iconGlow.setStrokeWidth(6.0f);
    canvas->drawPath(wp, iconGlow);
    iconGlow.setColor(kColCyan);
    iconGlow.setStrokeWidth(2.2f);
    canvas->drawPath(wp, iconGlow);

    drawTextLeft(canvas, "AURA", headerRect_.left() + 50.0f, headerRect_.centerY() + 6.0f, fontTitle_, kColText);
    drawTextLeft(canvas, "3D WAVETABLE", headerRect_.left() + 108.0f, headerRect_.centerY() + 4.5f, fontSmall_, kColCyan);

    // Telemetry readout next to right buttons
    char statBuf[64];
    std::snprintf(statBuf, sizeof(statBuf), "VOICES %d/8  |  %.0f FPS",
                  synth_.activeVoiceCount(), fpsSmooth_);
    drawTextRight(canvas, statBuf, headerRect_.right() - 190.0f, headerRect_.centerY() + 4.0f,
                  fontMono_, kColMuted);
}

void WavetableSynthDemo::drawWavetableCard(SkCanvas* canvas) {
    int bank = synth_.params().bank.load(std::memory_order_relaxed);
    drawCard(canvas, wtCardRect_, "OSC // 3D WAVETABLE", aura::getBankName(bank), kColCyan);

    // Render 3D WebGPU wavetable into Offscreen3DTexture at exact pixel size
    const float scale = window_->effectiveScale();
    int vpW = std::max(64, static_cast<int>(std::round(wtViewportRect_.width() * scale)));
    int vpH = std::max(64, static_cast<int>(std::round(wtViewportRect_.height() * scale)));
    if (offscreen3d_->width() != vpW || offscreen3d_->height() != vpH) {
        offscreen3d_->resize(vpW, vpH);
    }

    float liveMorph = synth_.liveModMorph();
    offscreen3d_->render(
        [&](WGPURenderPassEncoder pass, int rw, int rh) {
            renderer3d_->render(pass, rw, rh, camAzimuth_, camElevation_, camDistance_,
                                liveMorph, audioEnergy_, elapsedTime_);
        },
        0.025f, 0.038f, 0.068f, 1.0f
    );

    // Composite zero-copy WebGPU image into clipped rounded viewport
    SkRRect vpRR = SkRRect::MakeRectXY(wtViewportRect_, 7.0f, 7.0f);
    canvas->save();
    canvas->clipRRect(vpRR, true);

    if (auto* recorder = window_->graphiteRecorder()) {
        if (auto img = offscreen3d_->makeImage(recorder)) {
            canvas->drawImageRect(img, wtViewportRect_, SkSamplingOptions(SkFilterMode::kLinear));
        }
    }

    // Corner HUD badges inside 3D viewport
    char zBuf[48];
    std::snprintf(zBuf, sizeof(zBuf), "SLICE %02d / 64  (%.0f%%)",
                  static_cast<int>(liveMorph * 63.0f) + 1, liveMorph * 100.0f);
    drawTextLeft(canvas, zBuf, wtViewportRect_.left() + 10.0f, wtViewportRect_.top() + 18.0f,
                 fontMono_, withAlpha(kColCyan, 230));
    drawTextRight(canvas, "DRAG TO ORBIT  |  SCROLL ZOOM",
                  wtViewportRect_.right() - 10.0f, wtViewportRect_.bottom() - 8.0f,
                  fontSmall_, withAlpha(kColMuted, 185));
    canvas->restore();

    // Inner bezel stroke
    SkPaint bezel;
    bezel.setAntiAlias(true);
    bezel.setStyle(SkPaint::kStroke_Style);
    bezel.setStrokeWidth(1.0f);
    bezel.setColor(0xFF1F3454);
    canvas->drawRRect(vpRR, bezel);
}

void WavetableSynthDemo::drawFilterCard(SkCanvas* canvas) {
    drawCard(canvas, filterCardRect_, "FILTER // FFT", "2-POLE SVF", kColMagenta);

    SkRRect rr = SkRRect::MakeRectXY(filterPlotRect_, 7.0f, 7.0f);
    SkPaint bg;
    bg.setAntiAlias(true);
    bg.setColor(0xFF070B14);
    canvas->drawRRect(rr, bg);

    canvas->save();
    canvas->clipRRect(rr, true);

    const float x0 = filterPlotRect_.left();
    const float y0 = filterPlotRect_.top();
    const float pw = filterPlotRect_.width();
    const float ph = filterPlotRect_.height();

    auto freqToX = [&](float hz) {
        float n = std::log(std::clamp(hz, 30.0f, 18000.0f) / 30.0f) / std::log(18000.0f / 30.0f);
        return x0 + n * pw;
    };
    auto dbToY = [&](float db) {
        float n = (db + 36.0f) / 54.0f; // -36 dB .. +18 dB
        return y0 + ph * (1.0f - std::clamp(n, 0.0f, 1.0f));
    };

    // Grid lines
    SkPaint grid;
    grid.setAntiAlias(true);
    grid.setColor(0xFF162136);
    grid.setStrokeWidth(1.0f);
    const float gridFreqs[] = {50.0f, 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f, 5000.0f, 10000.0f};
    for (float f : gridFreqs) {
        float gx = freqToX(f);
        canvas->drawLine(gx, y0, gx, y0 + ph, grid);
    }
    for (float db : {-24.0f, -12.0f, 0.0f, 12.0f}) {
        float gy = dbToY(db);
        grid.setColor(db == 0.0f ? 0xFF283A5A : 0xFF141E30);
        canvas->drawLine(x0, gy, x0 + pw, gy, grid);
    }

    // Real-time FFT Spectrum underneath filter curve
    SkPathBuilder specFill, specLine;
    const int specSteps = 128;
    for (int i = 0; i <= specSteps; ++i) {
        float t = static_cast<float>(i) / static_cast<float>(specSteps);
        float hz = 30.0f * std::pow(18000.0f / 30.0f, t);
        float binF = hz * static_cast<float>(kFFTSize) / static_cast<float>(aura::kSampleRate);
        int b0 = std::clamp(static_cast<int>(binF), 1, static_cast<int>(kFFTSize / 2) - 2);
        float fr = binF - std::floor(binF);
        float db = spectrumSmooth_[static_cast<size_t>(b0)] * (1.0f - fr)
                 + spectrumSmooth_[static_cast<size_t>(b0 + 1)] * fr;
        float normSpec = std::clamp((db + 78.0f) / 72.0f, 0.0f, 1.0f);
        float sx = x0 + t * pw;
        float sy = y0 + ph * (1.0f - normSpec * 0.88f);
        if (i == 0) {
            specFill.moveTo(sx, y0 + ph);
            specFill.lineTo(sx, sy);
            specLine.moveTo(sx, sy);
        } else {
            specFill.lineTo(sx, sy);
            specLine.lineTo(sx, sy);
        }
    }
    specFill.lineTo(x0 + pw, y0 + ph);
    specFill.close();

    SkPaint specFillPaint;
    specFillPaint.setAntiAlias(true);
    SkPoint spPts[2] = {{x0, y0}, {x0, y0 + ph}};
    SkColor4f spCols[2] = {toColor4f(0x7000E5FF), toColor4f(0x080055AA)};
    specFillPaint.setShader(SkShaders::LinearGradient(spPts, SkGradient({spCols, SkTileMode::kClamp}, {})));
    canvas->drawPath(specFill.detach(), specFillPaint);

    SkPaint specLinePaint;
    specLinePaint.setAntiAlias(true);
    specLinePaint.setStyle(SkPaint::kStroke_Style);
    specLinePaint.setStrokeWidth(1.3f);
    specLinePaint.setColor(0xA000E5FF);
    canvas->drawPath(specLine.detach(), specLinePaint);

    // Filter transfer response curve
    SkPathBuilder fltFill, fltLine;
    const int curveSteps = 140;
    for (int i = 0; i <= curveSteps; ++i) {
        float t = static_cast<float>(i) / static_cast<float>(curveSteps);
        float hz = 30.0f * std::pow(18000.0f / 30.0f, t);
        float db = synth_.evaluateFilterMagnitudeDb(hz);
        float sx = x0 + t * pw;
        float sy = dbToY(db);
        if (i == 0) {
            fltFill.moveTo(sx, y0 + ph);
            fltFill.lineTo(sx, sy);
            fltLine.moveTo(sx, sy);
        } else {
            fltFill.lineTo(sx, sy);
            fltLine.lineTo(sx, sy);
        }
    }
    fltFill.lineTo(x0 + pw, y0 + ph);
    fltFill.close();

    SkPaint fltFillPaint;
    fltFillPaint.setAntiAlias(true);
    SkPoint fpPts[2] = {{x0, y0}, {x0, y0 + ph}};
    SkColor4f fpCols[2] = {toColor4f(0x52E040FB), toColor4f(0x04E040FB)};
    fltFillPaint.setShader(SkShaders::LinearGradient(fpPts, SkGradient({fpCols, SkTileMode::kClamp}, {})));
    canvas->drawPath(fltFill.detach(), fltFillPaint);

    SkPath fltPath = fltLine.detach();
    SkPaint fltStroke;
    fltStroke.setAntiAlias(true);
    fltStroke.setStyle(SkPaint::kStroke_Style);
    fltStroke.setColor(withAlpha(kColMagenta, 65));
    fltStroke.setStrokeWidth(7.0f);
    canvas->drawPath(fltPath, fltStroke);
    fltStroke.setColor(kColMagenta);
    fltStroke.setStrokeWidth(2.2f);
    canvas->drawPath(fltPath, fltStroke);

    // Interactive Cutoff/Resonance puck
    float cutHz = aura::normToCutoffHz(synth_.liveModCutoff());
    float puckX = freqToX(cutHz);
    float puckY = dbToY(synth_.evaluateFilterMagnitudeDb(cutHz));
    SkPaint puckGlow;
    puckGlow.setAntiAlias(true);
    puckGlow.setColor(withAlpha(kColMagenta, 70));
    canvas->drawCircle(puckX, puckY, 13.0f, puckGlow);
    puckGlow.setColor(kColMagenta);
    canvas->drawCircle(puckX, puckY, 6.0f, puckGlow);
    puckGlow.setColor(0xFFFFFFFF);
    canvas->drawCircle(puckX, puckY, 2.5f, puckGlow);

    // Frequency labels
    drawTextLeft(canvas, "100", freqToX(100.0f) - 8.0f, y0 + ph - 5.0f, fontSmall_, kColMuted);
    drawTextLeft(canvas, "1k", freqToX(1000.0f) - 5.0f, y0 + ph - 5.0f, fontSmall_, kColMuted);
    drawTextLeft(canvas, "10k", freqToX(10000.0f) - 8.0f, y0 + ph - 5.0f, fontSmall_, kColMuted);

    char cutText[32];
    if (cutHz >= 1000.0f) std::snprintf(cutText, sizeof(cutText), "%.2f kHz", cutHz / 1000.0f);
    else std::snprintf(cutText, sizeof(cutText), "%.0f Hz", cutHz);
    drawTextRight(canvas, cutText, x0 + pw - 8.0f, y0 + 16.0f, fontMono_, kColMagenta);

    canvas->restore();

    SkPaint bezel;
    bezel.setAntiAlias(true);
    bezel.setStyle(SkPaint::kStroke_Style);
    bezel.setColor(0xFF23304A);
    canvas->drawRRect(rr, bezel);
}

void WavetableSynthDemo::drawEnvelopeCard(SkCanvas* canvas) {
    drawCard(canvas, envCardRect_, "ENV // ADSR", "DRAG HANDLES", kColCyan);

    SkRRect rr = SkRRect::MakeRectXY(envPlotRect_, 6.0f, 6.0f);
    SkPaint bg;
    bg.setAntiAlias(true);
    bg.setColor(0xFF070B14);
    canvas->drawRRect(rr, bg);

    const float x0 = envPlotRect_.left() + 10.0f;
    const float x1 = envPlotRect_.right() - 10.0f;
    const float y0 = envPlotRect_.top() + 10.0f;
    const float y1 = envPlotRect_.bottom() - 8.0f;
    const float pw = x1 - x0;
    const float ph = y1 - y0;

    float a = synth_.params().attack.load(std::memory_order_relaxed);
    float d = synth_.params().decay.load(std::memory_order_relaxed);
    float s = synth_.params().sustain.load(std::memory_order_relaxed);
    float r = synth_.params().release.load(std::memory_order_relaxed);

    float ax = x0 + (0.04f + a * 0.28f) * pw;
    float dx = ax + (0.06f + d * 0.28f) * pw;
    float sx = std::min(dx + 0.16f * pw, x1 - 0.14f * pw);
    float rx = std::min(sx + (0.06f + r * 0.26f) * pw, x1);
    float sy = y1 - s * ph;

    SkPathBuilder envFill, envLine;
    envFill.moveTo(x0, y1);
    envFill.lineTo(ax, y0);
    envFill.quadTo((ax + dx) * 0.5f, sy + (y0 - sy) * 0.25f, dx, sy);
    envFill.lineTo(sx, sy);
    envFill.quadTo((sx + rx) * 0.5f, y1 - (y1 - sy) * 0.28f, rx, y1);
    envFill.close();

    envLine.moveTo(x0, y1);
    envLine.lineTo(ax, y0);
    envLine.quadTo((ax + dx) * 0.5f, sy + (y0 - sy) * 0.25f, dx, sy);
    envLine.lineTo(sx, sy);
    envLine.quadTo((sx + rx) * 0.5f, y1 - (y1 - sy) * 0.28f, rx, y1);

    SkPaint fillP;
    fillP.setAntiAlias(true);
    SkPoint pts[2] = {{x0, y0}, {x0, y1}};
    SkColor4f cols[2] = {toColor4f(0x5500E5FF), toColor4f(0x0500E5FF)};
    fillP.setShader(SkShaders::LinearGradient(pts, SkGradient({cols, SkTileMode::kClamp}, {})));
    canvas->drawPath(envFill.detach(), fillP);

    SkPath lp = envLine.detach();
    SkPaint stroke;
    stroke.setAntiAlias(true);
    stroke.setStyle(SkPaint::kStroke_Style);
    stroke.setColor(withAlpha(kColCyan, 65));
    stroke.setStrokeWidth(6.0f);
    canvas->drawPath(lp, stroke);
    stroke.setColor(kColCyan);
    stroke.setStrokeWidth(2.0f);
    canvas->drawPath(lp, stroke);

    // Live animated envelope tracer dot
    float envLvl = synth_.liveEnvLevel();
    float envProg = synth_.liveEnvProgress();
    if (envLvl > 0.01f) {
        float dotX = x0;
        if (envProg < 0.25f) dotX = x0 + (ax - x0) * (envProg / 0.25f);
        else if (envProg < 0.5f) dotX = ax + (dx - ax) * ((envProg - 0.25f) / 0.25f);
        else if (envProg < 0.75f) dotX = dx + (sx - dx) * ((envProg - 0.5f) / 0.25f);
        else dotX = sx + (rx - sx) * ((envProg - 0.75f) / 0.25f);
        float dotY = y1 - envLvl * ph;
        SkPaint tr;
        tr.setAntiAlias(true);
        tr.setColor(withAlpha(0xFFFFFFFF, 95));
        canvas->drawCircle(dotX, dotY, 8.0f, tr);
        tr.setColor(0xFFFFFFFF);
        canvas->drawCircle(dotX, dotY, 3.2f, tr);
    }

    // Draggable handles: A, D/S, R
    SkPoint handles[3] = {{ax, y0}, {dx, sy}, {rx, y1}};
    for (int i = 0; i < 3; ++i) {
        bool active = (draggingEnvHandle_ == i);
        SkPaint hp;
        hp.setAntiAlias(true);
        hp.setColor(withAlpha(kColCyan, active ? 130 : 55));
        canvas->drawCircle(handles[i].x(), handles[i].y(), active ? 10.0f : 7.5f, hp);
        hp.setColor(0xFF0A1220);
        canvas->drawCircle(handles[i].x(), handles[i].y(), 4.5f, hp);
        hp.setStyle(SkPaint::kStroke_Style);
        hp.setStrokeWidth(1.8f);
        hp.setColor(kColCyan);
        canvas->drawCircle(handles[i].x(), handles[i].y(), 4.5f, hp);
    }

    // Bottom numeric summary
    char envTxt[64];
    std::snprintf(envTxt, sizeof(envTxt), "A %.0fms   D %.0fms   S %.0f%%   R %.0fms",
                  aura::normToAttackSec(a) * 1000.0f,
                  aura::normToDecaySec(d) * 1000.0f,
                  s * 100.0f,
                  aura::normToReleaseSec(r) * 1000.0f);
    drawTextCentered(canvas, envTxt, envCardRect_.centerX(), envCardRect_.bottom() - 9.0f,
                     fontMono_, kColMuted);

    SkPaint bezel;
    bezel.setAntiAlias(true);
    bezel.setStyle(SkPaint::kStroke_Style);
    bezel.setColor(0xFF23304A);
    canvas->drawRRect(rr, bezel);
}

void WavetableSynthDemo::drawLfoFxCard(SkCanvas* canvas) {
    drawCard(canvas, lfoCardRect_, "LFO // SPACE FX", "", kColAmber);

    SkRRect rr = SkRRect::MakeRectXY(lfoPlotRect_, 6.0f, 6.0f);
    SkPaint bg;
    bg.setAntiAlias(true);
    bg.setColor(0xFF070B14);
    canvas->drawRRect(rr, bg);

    const float x0 = lfoPlotRect_.left() + 8.0f;
    const float x1 = lfoPlotRect_.right() - 8.0f;
    const float cy = lfoPlotRect_.centerY();
    const float amp = lfoPlotRect_.height() * 0.36f;

    // Zero line
    SkPaint zeroLine;
    zeroLine.setColor(0xFF1B273D);
    canvas->drawLine(x0, cy, x1, cy, zeroLine);

    int shape = synth_.params().lfoShape.load(std::memory_order_relaxed);
    auto evalLfo = [&](float p) -> float {
        switch (shape) {
            case 0: return std::sin(p * static_cast<float>(2.0 * M_PI));
            case 1: return 1.0f - 4.0f * std::abs(p - 0.5f);
            case 2: return 1.0f - 2.0f * p;
            default: {
                int step = static_cast<int>(p * 8.0f);
                static const float sh[8] = {0.7f, -0.4f, 0.9f, -0.8f, 0.2f, 0.6f, -0.5f, 0.3f};
                return sh[step & 7];
            }
        }
    };

    SkPathBuilder pb;
    const int steps = 96;
    for (int i = 0; i <= steps; ++i) {
        float t = static_cast<float>(i) / static_cast<float>(steps);
        float x = x0 + t * (x1 - x0);
        float y = cy - evalLfo(t) * amp;
        if (i == 0) pb.moveTo(x, y); else pb.lineTo(x, y);
    }
    SkPath path = pb.detach();
    SkPaint lp;
    lp.setAntiAlias(true);
    lp.setStyle(SkPaint::kStroke_Style);
    lp.setColor(withAlpha(kColAmber, 60));
    lp.setStrokeWidth(5.5f);
    canvas->drawPath(path, lp);
    lp.setColor(kColAmber);
    lp.setStrokeWidth(1.8f);
    canvas->drawPath(path, lp);

    // Live LFO phase dot
    float ph = synth_.liveLfoPhase();
    float px = x0 + ph * (x1 - x0);
    float py = cy - evalLfo(ph) * amp;
    SkPaint dot;
    dot.setAntiAlias(true);
    dot.setColor(withAlpha(kColAmber, 110));
    canvas->drawCircle(px, py, 8.0f, dot);
    dot.setColor(0xFFFFFFFF);
    canvas->drawCircle(px, py, 3.0f, dot);

    SkPaint bezel;
    bezel.setAntiAlias(true);
    bezel.setStyle(SkPaint::kStroke_Style);
    bezel.setColor(0xFF23304A);
    canvas->drawRRect(rr, bezel);
}

void WavetableSynthDemo::drawScopeMetersCard(SkCanvas* canvas) {
    drawCard(canvas, scopeCardRect_, "OUTPUT // SCOPE", "", kColGreen);

    // Oscilloscope plot
    SkRRect rr = SkRRect::MakeRectXY(scopePlotRect_, 6.0f, 6.0f);
    SkPaint bg;
    bg.setAntiAlias(true);
    bg.setColor(0xFF070B14);
    canvas->drawRRect(rr, bg);

    canvas->save();
    canvas->clipRRect(rr, true);

    const float x0 = scopePlotRect_.left();
    const float y0 = scopePlotRect_.top();
    const float pw = scopePlotRect_.width();
    const float ph = scopePlotRect_.height();
    const float cy = y0 + ph * 0.5f;

    SkPaint grid;
    grid.setColor(0xFF162136);
    canvas->drawLine(x0, cy, x0 + pw, cy, grid);
    canvas->drawLine(x0 + pw * 0.5f, y0, x0 + pw * 0.5f, y0 + ph, grid);

    // Find rising zero-crossing for stable trigger
    size_t trig = 0;
    const size_t dispLen = 420;
    for (size_t i = 1; i + dispLen < kFFTSize; ++i) {
        if (audioBufL_[i - 1] <= 0.0f && audioBufL_[i] > 0.0f) {
            trig = i;
            break;
        }
    }

    auto drawTrace = [&](const std::array<float, kFFTSize>& buf, uint32_t col) {
        SkPathBuilder pb;
        for (size_t i = 0; i < dispLen; ++i) {
            float t = static_cast<float>(i) / static_cast<float>(dispLen - 1);
            float sx = x0 + t * pw;
            float sy = cy - std::clamp(buf[trig + i], -1.0f, 1.0f) * (ph * 0.42f);
            if (i == 0) pb.moveTo(sx, sy); else pb.lineTo(sx, sy);
        }
        SkPath p = pb.detach();
        SkPaint st;
        st.setAntiAlias(true);
        st.setStyle(SkPaint::kStroke_Style);
        st.setColor(withAlpha(col, 55));
        st.setStrokeWidth(5.0f);
        canvas->drawPath(p, st);
        st.setColor(col);
        st.setStrokeWidth(1.6f);
        canvas->drawPath(p, st);
    };

    drawTrace(audioBufR_, kColMagenta);
    drawTrace(audioBufL_, kColCyan);

    canvas->restore();

    SkPaint bezel;
    bezel.setAntiAlias(true);
    bezel.setStyle(SkPaint::kStroke_Style);
    bezel.setColor(0xFF23304A);
    canvas->drawRRect(rr, bezel);

    // Stereo Vertical LED Peak/RMS Meters
    auto drawMeterBar = [&](float mx, float mw, float peakLin, float rmsLin, float holdLin, const char* chLabel) {
        SkRect mRect = SkRect::MakeXYWH(mx, metersRect_.top(), mw, metersRect_.height() - 16.0f);
        SkRRect mrr = SkRRect::MakeRectXY(mRect, 4.0f, 4.0f);
        SkPaint mbg;
        mbg.setAntiAlias(true);
        mbg.setColor(0xFF070B14);
        canvas->drawRRect(mrr, mbg);

        auto linToNorm = [](float lin) {
            float db = 20.0f * std::log10(std::max(lin, 1e-4f));
            return std::clamp((db + 48.0f) / 51.0f, 0.0f, 1.0f);
        };

        float pNorm = linToNorm(peakLin);
        float rNorm = linToNorm(rmsLin);
        float hNorm = linToNorm(holdLin);

        canvas->save();
        canvas->clipRRect(mrr, true);

        // Peak bar gradient
        SkPoint gPts[2] = {{mx, mRect.bottom()}, {mx, mRect.top()}};
        SkColor4f gCols[3] = {toColor4f(kColGreen), toColor4f(kColAmber), toColor4f(0xFFFF3D71)};
        float gPos[3] = {0.0f, 0.72f, 0.96f};
        SkPaint barPaint;
        barPaint.setAntiAlias(true);
        barPaint.setShader(SkShaders::LinearGradient(gPts, SkGradient({gCols, gPos, SkTileMode::kClamp}, {})));

        float pH = pNorm * mRect.height();
        barPaint.setAlpha(155);
        canvas->drawRect(SkRect::MakeLTRB(mx + 2.0f, mRect.bottom() - pH, mx + mw - 2.0f, mRect.bottom()), barPaint);

        float rH = rNorm * mRect.height();
        barPaint.setAlpha(245);
        canvas->drawRect(SkRect::MakeLTRB(mx + 2.0f, mRect.bottom() - rH, mx + mw - 2.0f, mRect.bottom()), barPaint);

        // Subtle LED segment dividers
        SkPaint seg;
        seg.setColor(0xA0070B14);
        for (float sy = mRect.top() + 4.0f; sy < mRect.bottom(); sy += 5.0f) {
            canvas->drawLine(mx, sy, mx + mw, sy, seg);
        }

        // Peak hold bar
        if (hNorm > 0.02f) {
            float hy = mRect.bottom() - hNorm * mRect.height();
            SkPaint hp;
            hp.setColor(0xFFFFFFFF);
            canvas->drawRect(SkRect::MakeXYWH(mx + 1.0f, hy - 1.5f, mw - 2.0f, 2.5f), hp);
        }
        canvas->restore();

        canvas->drawRRect(mrr, bezel);
        drawTextCentered(canvas, chLabel, mx + mw * 0.5f, metersRect_.bottom() - 2.0f, fontSmall_, kColMuted);
    };

    float barW = (metersRect_.width() - 6.0f) * 0.5f;
    drawMeterBar(metersRect_.left(), barW, meterPeakL_, meterRmsL_, meterHoldL_, "L");
    drawMeterBar(metersRect_.left() + barW + 6.0f, barW, meterPeakR_, meterRmsR_, meterHoldR_, "R");
}

void WavetableSynthDemo::drawKeyboardStrip(SkCanvas* canvas) {
    SkRRect rr = SkRRect::MakeRectXY(keyboardCardRect_, 10.0f, 10.0f);
    SkPaint bg;
    bg.setAntiAlias(true);
    bg.setColor(0xE80E1420);
    canvas->drawRRect(rr, bg);

    SkPaint border;
    border.setAntiAlias(true);
    border.setStyle(SkPaint::kStroke_Style);
    border.setColor(0xFF23304A);
    canvas->drawRRect(rr, border);

    // Left panel: live pitch/mod wheel indicator & keyboard hint
    float lx = keyboardCardRect_.left() + 14.0f;
    drawTextLeft(canvas, "PLAY KEYS", lx, keyboardCardRect_.top() + 26.0f, fontCardTitle_, kColText);
    drawTextLeft(canvas, "A-K  Notes", lx, keyboardCardRect_.top() + 46.0f, fontSmall_, kColMuted);
    drawTextLeft(canvas, "Z / X  Octave", lx, keyboardCardRect_.top() + 62.0f, fontSmall_, kColMuted);
    char octBuf[24];
    std::snprintf(octBuf, sizeof(octBuf), "OCT: C%d", keyboardOctave_);
    drawTextLeft(canvas, octBuf, lx, keyboardCardRect_.bottom() - 16.0f, fontMono_, kColCyan);

    // Piano keys: MIDI 48 (C3) .. 77 (F5) = 30 keys (18 white keys)
    const int startMidi = 48;
    const int numKeys = 30;
    uint64_t mask = synth_.activeNoteMask();

    int totalWhites = 0;
    for (int i = 0; i < numKeys; ++i) {
        if (!isBlackMidi(startMidi + i)) ++totalWhites;
    }

    float kw = keyboardKeysRect_.width() / static_cast<float>(totalWhites);
    float kh = keyboardKeysRect_.height();
    float kx0 = keyboardKeysRect_.left();
    float ky0 = keyboardKeysRect_.top();

    // 1. White keys
    int wIdx = 0;
    for (int i = 0; i < numKeys; ++i) {
        int midi = startMidi + i;
        if (isBlackMidi(midi)) continue;
        bool active = ((mask & (1ULL << static_cast<unsigned>(i))) != 0) || (midi == mousePressedMidiNote_);
        SkRect kr = SkRect::MakeXYWH(kx0 + static_cast<float>(wIdx) * kw + 1.0f, ky0, kw - 2.0f, kh);
        SkRRect krr = SkRRect::MakeRectXY(kr, 4.0f, 4.0f);

        SkPaint kp;
        kp.setAntiAlias(true);
        if (active) {
            SkPoint pts[2] = {{kr.left(), kr.top()}, {kr.left(), kr.bottom()}};
            SkColor4f cols[2] = {toColor4f(0xFF00E5FF), toColor4f(0xFF007EA8)};
            kp.setShader(SkShaders::LinearGradient(pts, SkGradient({cols, SkTileMode::kClamp}, {})));
        } else {
            SkPoint pts[2] = {{kr.left(), kr.top()}, {kr.left(), kr.bottom()}};
            SkColor4f cols[2] = {toColor4f(0xFFDCE6F5), toColor4f(0xFFB5C4DB)};
            kp.setShader(SkShaders::LinearGradient(pts, SkGradient({cols, SkTileMode::kClamp}, {})));
        }
        canvas->drawRRect(krr, kp);

        if (midi % 12 == 0) {
            char cLbl[8];
            std::snprintf(cLbl, sizeof(cLbl), "C%d", (midi / 12) - 1);
            drawTextCentered(canvas, cLbl, kr.centerX(), kr.bottom() - 7.0f, fontSmall_,
                             active ? 0xFF04141C : 0xFF475773);
        }
        ++wIdx;
    }

    // 2. Black keys
    wIdx = 0;
    for (int i = 0; i < numKeys; ++i) {
        int midi = startMidi + i;
        if (!isBlackMidi(midi)) {
            ++wIdx;
            continue;
        }
        bool active = ((mask & (1ULL << static_cast<unsigned>(i))) != 0) || (midi == mousePressedMidiNote_);
        float bw = kw * 0.62f;
        float bh = kh * 0.62f;
        float bx = kx0 + static_cast<float>(wIdx) * kw - bw * 0.5f;
        SkRect kr = SkRect::MakeXYWH(bx, ky0, bw, bh);
        SkRRect krr = SkRRect::MakeRectXY(kr, 3.0f, 3.0f);

        SkPaint kp;
        kp.setAntiAlias(true);
        if (active) {
            kp.setColor(kColMagenta);
        } else {
            SkPoint pts[2] = {{kr.left(), kr.top()}, {kr.left(), kr.bottom()}};
            SkColor4f cols[2] = {toColor4f(0xFF1F293D), toColor4f(0xFF0A0E17)};
            kp.setShader(SkShaders::LinearGradient(pts, SkGradient({cols, SkTileMode::kClamp}, {})));
        }
        canvas->drawRRect(krr, kp);

        SkPaint kb;
        kb.setAntiAlias(true);
        kb.setStyle(SkPaint::kStroke_Style);
        kb.setColor(active ? 0xFFFFFFFF : 0xFF314261);
        canvas->drawRRect(krr, kb);
    }
}

void WavetableSynthDemo::drawKnob(SkCanvas* canvas, const KnobSpec& k, bool hovered, bool dragging) {
    float cx = k.bounds.centerX();
    float cy = k.bounds.centerY();
    float r = std::min(k.bounds.width(), k.bounds.height()) * 0.44f;

    const float startDeg = 135.0f;
    const float sweepMax = 270.0f;
    SkRect arcRect = SkRect::MakeLTRB(cx - r, cy - r, cx + r, cy + r);

    // Background track arc
    SkPaint track;
    track.setAntiAlias(true);
    track.setStyle(SkPaint::kStroke_Style);
    track.setStrokeCap(SkPaint::kRound_Cap);
    track.setStrokeWidth(3.6f);
    track.setColor(0xFF1D283E);
    canvas->drawArc(arcRect, startDeg, sweepMax, false, track);

    // Value arc (with outer glow)
    float valSweep = std::clamp(k.value, 0.0f, 1.0f) * sweepMax;
    if (valSweep > 0.5f) {
        SkPaint glow = track;
        glow.setStrokeWidth(7.5f);
        glow.setColor(withAlpha(k.accentColor, dragging ? 105 : 55));
        canvas->drawArc(arcRect, startDeg, valSweep, false, glow);

        SkPaint arc = track;
        arc.setStrokeWidth(3.6f);
        arc.setColor(k.accentColor);
        canvas->drawArc(arcRect, startDeg, valSweep, false, arc);
    }

    // Live animated modulation ring outside value arc!
    if (k.hasMod) {
        float modAngle = startDeg + std::clamp(k.modValue, 0.0f, 1.0f) * sweepMax;
        float baseAngle = startDeg + valSweep;
        float modSweep = modAngle - baseAngle;
        if (std::abs(modSweep) > 0.5f) {
            SkRect modRect = arcRect.makeOutset(4.5f, 4.5f);
            SkPaint mp;
            mp.setAntiAlias(true);
            mp.setStyle(SkPaint::kStroke_Style);
            mp.setStrokeCap(SkPaint::kRound_Cap);
            mp.setStrokeWidth(2.2f);
            mp.setColor(0xE0FFFFFF);
            canvas->drawArc(modRect, baseAngle, modSweep, false, mp);
        }
    }

    // Brushed metallic knob cap
    float capR = r * 0.68f;
    SkPaint cap;
    cap.setAntiAlias(true);
    SkColor4f capCols[2] = {
        toColor4f(hovered || dragging ? 0xFF2B3A57 : 0xFF1E2940),
        toColor4f(0xFF0D1320)
    };
    cap.setShader(SkShaders::RadialGradient({cx - capR * 0.25f, cy - capR * 0.25f}, capR * 1.4f,
                                            SkGradient({capCols, SkTileMode::kClamp}, {})));
    canvas->drawCircle(cx, cy, capR, cap);

    SkPaint rim;
    rim.setAntiAlias(true);
    rim.setStyle(SkPaint::kStroke_Style);
    rim.setStrokeWidth(1.0f);
    rim.setColor(hovered || dragging ? withAlpha(k.accentColor, 200) : 0xFF324466);
    canvas->drawCircle(cx, cy, capR, rim);

    // Pointer tick
    float angRad = (startDeg + valSweep) * static_cast<float>(M_PI / 180.0);
    float px0 = cx + std::cos(angRad) * (capR * 0.25f);
    float py0 = cy + std::sin(angRad) * (capR * 0.25f);
    float px1 = cx + std::cos(angRad) * (capR * 0.85f);
    float py1 = cy + std::sin(angRad) * (capR * 0.85f);
    SkPaint ptr;
    ptr.setAntiAlias(true);
    ptr.setStrokeCap(SkPaint::kRound_Cap);
    ptr.setStrokeWidth(2.2f);
    ptr.setColor(0xFFFFFFFF);
    canvas->drawLine(px0, py0, px1, py1, ptr);

    // Label & value text underneath
    drawTextCentered(canvas, k.label.c_str(), cx, k.bounds.bottom() + 10.0f, fontSmall_, kColMuted);
    drawTextCentered(canvas, k.valueText.c_str(), cx, k.bounds.bottom() + 21.0f, fontMono_,
                     dragging ? k.accentColor : kColText);
}

void WavetableSynthDemo::drawPill(SkCanvas* canvas, const PillSpec& p, bool hovered) {
    SkRRect rr = SkRRect::MakeRectXY(p.bounds, 5.0f, 5.0f);
    SkPaint bg;
    bg.setAntiAlias(true);
    if (p.active) {
        bg.setColor(withAlpha(p.accentColor, 48));
    } else if (hovered) {
        bg.setColor(0xFF1D283E);
    } else {
        bg.setColor(0xFF121A2B);
    }
    canvas->drawRRect(rr, bg);

    SkPaint border;
    border.setAntiAlias(true);
    border.setStyle(SkPaint::kStroke_Style);
    border.setStrokeWidth(1.0f);
    border.setColor(p.active ? p.accentColor : (hovered ? 0xFF3E537A : 0xFF23324D));
    canvas->drawRRect(rr, border);

    drawTextCentered(canvas, p.label.c_str(), p.bounds.centerX(), p.bounds.centerY() + 3.5f,
                     fontSmall_, p.active ? 0xFFFFFFFF : kColMuted);
}

void WavetableSynthDemo::onRender(SkCanvas* canvas) {
    auto now = std::chrono::high_resolution_clock::now();
    float dt = std::chrono::duration<float>(now - lastFrameTime_).count();
    lastFrameTime_ = now;
    dt = std::clamp(dt, 0.001f, 0.05f);
    elapsedTime_ += dt;
    fpsSmooth_ = fpsSmooth_ * 0.92f + (1.0f / dt) * 0.08f;

    updateAnalysis(dt);

    const float scale = window_->effectiveScale();
    const float logicalW = static_cast<float>(canvas->imageInfo().width()) / scale;
    const float logicalH = static_cast<float>(canvas->imageInfo().height()) / scale;

    canvas->save();
    canvas->scale(scale, scale);

    computeLayout(logicalW, logicalH);

    drawBackground(canvas, logicalW, logicalH);
    drawHeader(canvas);
    drawWavetableCard(canvas);
    drawFilterCard(canvas);
    drawEnvelopeCard(canvas);
    drawLfoFxCard(canvas);
    drawScopeMetersCard(canvas);
    drawKeyboardStrip(canvas);

    // Draw pills and knobs
    for (const auto& p : pills_) {
        bool hov = p.bounds.contains(mouseX_, mouseY_);
        drawPill(canvas, p, hov);
    }
    for (const auto& k : knobs_) {
        bool hov = k.bounds.contains(mouseX_, mouseY_);
        bool drag = (draggingKnobId_ == k.id);
        drawKnob(canvas, k, hov, drag);
    }

    canvas->restore();
}

int WavetableSynthDemo::hitTestKeyboard(float x, float y) const {
    if (!keyboardKeysRect_.contains(x, y)) return -1;
    const int startMidi = 48;
    const int numKeys = 30;

    int totalWhites = 0;
    for (int i = 0; i < numKeys; ++i) {
        if (!isBlackMidi(startMidi + i)) ++totalWhites;
    }

    float kw = keyboardKeysRect_.width() / static_cast<float>(totalWhites);
    float kh = keyboardKeysRect_.height();
    float kx0 = keyboardKeysRect_.left();
    float ky0 = keyboardKeysRect_.top();

    // Check black keys first (on top)
    int wIdx = 0;
    for (int i = 0; i < numKeys; ++i) {
        int midi = startMidi + i;
        if (!isBlackMidi(midi)) {
            ++wIdx;
            continue;
        }
        float bw = kw * 0.62f;
        float bh = kh * 0.62f;
        float bx = kx0 + static_cast<float>(wIdx) * kw - bw * 0.5f;
        if (SkRect::MakeXYWH(bx, ky0, bw, bh).contains(x, y)) {
            return midi;
        }
    }

    // Check white keys
    wIdx = 0;
    for (int i = 0; i < numKeys; ++i) {
        int midi = startMidi + i;
        if (isBlackMidi(midi)) continue;
        SkRect kr = SkRect::MakeXYWH(kx0 + static_cast<float>(wIdx) * kw, ky0, kw, kh);
        if (kr.contains(x, y)) return midi;
        ++wIdx;
    }
    return -1;
}

void WavetableSynthDemo::handleComputerKey(int32_t keycode, bool down) {
    if (down && keycode == SDLK_SPACE) {
        bool cur = synth_.params().autoJam.load(std::memory_order_relaxed);
        synth_.params().autoJam.store(!cur, std::memory_order_relaxed);
        return;
    }
    if (down && keycode == SDLK_Z) {
        keyboardOctave_ = std::max(2, keyboardOctave_ - 1);
        return;
    }
    if (down && keycode == SDLK_X) {
        keyboardOctave_ = std::min(6, keyboardOctave_ + 1);
        return;
    }
    auto uk = static_cast<uint32_t>(keycode);
    if (down && uk >= SDLK_1 && uk <= SDLK_5) {
        synth_.applyPreset(static_cast<int>(uk - SDLK_1));
        return;
    }

    // Piano key mapping: A W S E D F T G Y H U J K
    static const std::pair<int32_t, int> keyMap[] = {
        {SDLK_A, 0}, {SDLK_W, 1}, {SDLK_S, 2}, {SDLK_E, 3},
        {SDLK_D, 4}, {SDLK_F, 5}, {SDLK_T, 6}, {SDLK_G, 7},
        {SDLK_Y, 8}, {SDLK_H, 9}, {SDLK_U, 10}, {SDLK_J, 11}, {SDLK_K, 12}
    };
    for (auto [kc, semitone] : keyMap) {
        if (keycode == kc) {
            int midi = (keyboardOctave_ + 1) * 12 + semitone;
            if (midi >= 0 && midi < 128) {
                if (down && !computerKeyHeld_[static_cast<size_t>(midi)]) {
                    computerKeyHeld_[static_cast<size_t>(midi)] = true;
                    synth_.params().autoJam.store(false, std::memory_order_relaxed);
                    synth_.noteOn(midi, 0.88f);
                } else if (!down && computerKeyHeld_[static_cast<size_t>(midi)]) {
                    computerKeyHeld_[static_cast<size_t>(midi)] = false;
                    synth_.noteOff(midi);
                }
            }
            return;
        }
    }
}

void WavetableSynthDemo::onEvent(const mgfx::Event& event) {
    switch (event.type) {
        case mgfx::Event::Type::MouseMotion: {
            mouseX_ = event.motion.x;
            mouseY_ = event.motion.y;

            if (orbiting3D_) {
                float dx = mouseX_ - lastMouseX_;
                float dy = mouseY_ - lastMouseY_;
                camAzimuth_ -= dx * 0.008f;
                camElevation_ = std::clamp(camElevation_ + dy * 0.008f, 0.12f, 1.25f);
                lastMouseX_ = mouseX_;
                lastMouseY_ = mouseY_;
            } else if (!draggingKnobId_.empty()) {
                float delta = (knobDragStartY_ - mouseY_) / 130.0f;
                setKnobValue(draggingKnobId_, knobDragStartVal_ + delta);
            } else if (draggingFilterNode_) {
                float nx = std::clamp((mouseX_ - filterPlotRect_.left()) / filterPlotRect_.width(), 0.0f, 1.0f);
                float ny = 1.0f - std::clamp((mouseY_ - filterPlotRect_.top()) / filterPlotRect_.height(), 0.0f, 1.0f);
                float hz = 30.0f * std::pow(18000.0f / 30.0f, nx);
                synth_.params().cutoff.store(aura::cutoffHzToNorm(hz), std::memory_order_relaxed);
                synth_.params().resonance.store(std::clamp(ny, 0.0f, 1.0f), std::memory_order_relaxed);
            } else if (draggingEnvHandle_ >= 0) {
                float nx = std::clamp((mouseX_ - envPlotRect_.left()) / envPlotRect_.width(), 0.0f, 1.0f);
                float ny = 1.0f - std::clamp((mouseY_ - envPlotRect_.top()) / envPlotRect_.height(), 0.0f, 1.0f);
                if (draggingEnvHandle_ == 0) {
                    synth_.params().attack.store(std::clamp((nx - 0.04f) / 0.28f, 0.0f, 1.0f), std::memory_order_relaxed);
                } else if (draggingEnvHandle_ == 1) {
                    float a = synth_.params().attack.load(std::memory_order_relaxed);
                    float aEnd = 0.04f + a * 0.28f;
                    synth_.params().decay.store(std::clamp((nx - aEnd - 0.06f) / 0.28f, 0.0f, 1.0f), std::memory_order_relaxed);
                    synth_.params().sustain.store(std::clamp(ny, 0.0f, 1.0f), std::memory_order_relaxed);
                } else if (draggingEnvHandle_ == 2) {
                    synth_.params().release.store(std::clamp((nx - 0.55f) / 0.42f, 0.0f, 1.0f), std::memory_order_relaxed);
                }
            } else if (mousePressedMidiNote_ >= 0) {
                int midi = hitTestKeyboard(mouseX_, mouseY_);
                if (midi >= 0 && midi != mousePressedMidiNote_) {
                    synth_.noteOff(mousePressedMidiNote_);
                    mousePressedMidiNote_ = midi;
                    synth_.noteOn(midi, 0.85f);
                }
            }
            break;
        }

        case mgfx::Event::Type::MouseButtonDown: {
            if (event.button.button != 1) break;
            float x = event.button.x;
            float y = event.button.y;
            mouseX_ = x;
            mouseY_ = y;

            // 1. Pills
            for (const auto& p : pills_) {
                if (p.bounds.contains(x, y)) {
                    if (p.group == "preset") {
                        synth_.applyPreset(p.index);
                    } else if (p.group == "bank") {
                        synth_.params().bank.store(p.index, std::memory_order_relaxed);
                    } else if (p.group == "filter") {
                        synth_.params().filterMode.store(p.index, std::memory_order_relaxed);
                    } else if (p.group == "lfo") {
                        synth_.params().lfoShape.store(p.index, std::memory_order_relaxed);
                    } else if (p.group == "jam") {
                        bool cur = synth_.params().autoJam.load(std::memory_order_relaxed);
                        synth_.params().autoJam.store(!cur, std::memory_order_relaxed);
                    } else if (p.group == "audio") {
                        bool cur = synth_.params().audioMuted.load(std::memory_order_relaxed);
                        synth_.params().audioMuted.store(!cur, std::memory_order_relaxed);
                    }
                    return;
                }
            }

            // 2. Knobs
            for (const auto& k : knobs_) {
                if (k.bounds.contains(x, y)) {
                    draggingKnobId_ = k.id;
                    knobDragStartY_ = y;
                    knobDragStartVal_ = k.value;
                    return;
                }
            }

            // 3. 3D Wavetable viewport orbit
            if (wtViewportRect_.contains(x, y)) {
                orbiting3D_ = true;
                lastMouseX_ = x;
                lastMouseY_ = y;
                return;
            }

            // 4. Filter curve direct drag
            if (filterPlotRect_.contains(x, y)) {
                draggingFilterNode_ = true;
                float nx = std::clamp((x - filterPlotRect_.left()) / filterPlotRect_.width(), 0.0f, 1.0f);
                float ny = 1.0f - std::clamp((y - filterPlotRect_.top()) / filterPlotRect_.height(), 0.0f, 1.0f);
                float hz = 30.0f * std::pow(18000.0f / 30.0f, nx);
                synth_.params().cutoff.store(aura::cutoffHzToNorm(hz), std::memory_order_relaxed);
                synth_.params().resonance.store(std::clamp(ny, 0.0f, 1.0f), std::memory_order_relaxed);
                return;
            }

            // 5. ADSR handles
            if (envPlotRect_.contains(x, y)) {
                float nx = (x - envPlotRect_.left()) / envPlotRect_.width();
                if (nx < 0.34f) draggingEnvHandle_ = 0;
                else if (nx < 0.68f) draggingEnvHandle_ = 1;
                else draggingEnvHandle_ = 2;
                return;
            }

            // 6. Piano keyboard
            int midi = hitTestKeyboard(x, y);
            if (midi >= 0) {
                synth_.params().autoJam.store(false, std::memory_order_relaxed);
                mousePressedMidiNote_ = midi;
                synth_.noteOn(midi, 0.88f);
                return;
            }
            break;
        }

        case mgfx::Event::Type::MouseButtonUp: {
            if (event.button.button == 1) {
                orbiting3D_ = false;
                draggingKnobId_.clear();
                draggingFilterNode_ = false;
                draggingEnvHandle_ = -1;
                if (mousePressedMidiNote_ >= 0) {
                    synth_.noteOff(mousePressedMidiNote_);
                    mousePressedMidiNote_ = -1;
                }
            }
            break;
        }

        case mgfx::Event::Type::MouseWheel: {
            if (wtViewportRect_.contains(mouseX_, mouseY_)) {
                camDistance_ = std::clamp(camDistance_ - event.wheel.y * 0.3f, 2.8f, 7.5f);
            } else {
                for (const auto& k : knobs_) {
                    if (k.bounds.contains(mouseX_, mouseY_)) {
                        setKnobValue(k.id, k.value + event.wheel.y * 0.04f);
                        break;
                    }
                }
            }
            break;
        }

        case mgfx::Event::Type::KeyDown:
            if (!event.key.repeat) {
                handleComputerKey(event.key.keycode, true);
            }
            break;

        case mgfx::Event::Type::KeyUp:
            handleComputerKey(event.key.keycode, false);
            break;

        default:
            break;
    }
}
