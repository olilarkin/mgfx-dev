#include "parametric_eq_demo.h"
#include "mgfx_fonts.h"

#include "include/core/SkCanvas.h"
#include "include/core/SkColor.h"
#include "include/core/SkFontMgr.h"
#include "include/core/SkFontStyle.h"
#include "include/core/SkPaint.h"
#include "include/core/SkPath.h"
#include "include/core/SkPathBuilder.h"
#include "include/core/SkRRect.h"
#include "include/core/SkShader.h"
#include "include/effects/SkGradient.h"

#include <SDL3/SDL_keycode.h>
#include <SDL3/SDL_properties.h>
#include <SDL3/SDL_video.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace {

const char* kEqBackdropSkSL = R"(
uniform float2 uRes;
uniform float uTime;
uniform float uEnergy;

half4 main(float2 fragCoord) {
    float2 uv = fragCoord / max(uRes, float2(1.0));
    float2 p = uv - float2(0.5);

    // Deep studio graphite-navy base
    float3 col = float3(0.036, 0.044, 0.064);

    // Subtle warm-gold & cool-cyan studio lighting
    float d1 = length((uv - float2(0.32, 0.25)) * float2(1.4, 1.0));
    float d2 = length((uv - float2(0.84, 0.72)) * float2(1.4, 1.0));
    col += float3(0.0, 0.56, 0.78) * exp(-d1 * d1 * 5.0) * (0.09 + 0.09 * uEnergy);
    col += float3(0.85, 0.52, 0.12) * exp(-d2 * d2 * 5.2) * (0.07 + 0.06 * sin(uTime * 0.4) * 0.5 + 0.03);

    float vig = 1.0 - dot(p, p) * 0.65;
    col *= clamp(vig, 0.5, 1.0);
    return half4(half3(col), 1.0);
}
)";

constexpr uint32_t kColCyan    = 0xFF00E5FF;
constexpr uint32_t kColGold    = 0xFFFFCA28;
constexpr uint32_t kColMagenta = 0xFFE040FB;
constexpr uint32_t kColGreen   = 0xFF00E676;
constexpr uint32_t kColRed     = 0xFFFF5252;
constexpr uint32_t kColText    = 0xFFEBF2FF;
constexpr uint32_t kColMuted   = 0xFF7D8FA8;

constexpr float kMinFreq = 20.0f;
constexpr float kMaxFreq = 20000.0f;
constexpr float kMinDb   = -18.0f;
constexpr float kMaxDb   = 18.0f;

SkColor withAlpha(uint32_t argb, uint8_t a) {
    return (argb & 0x00FFFFFFu) | (static_cast<uint32_t>(a) << 24);
}

SkColor4f toC4f(uint32_t argb) {
    return SkColor4f::FromColor(argb);
}

void* getNativeWindow(SDL_Window* sdlWin) {
    if (!sdlWin) return nullptr;
#ifdef __APPLE__
    return SDL_GetPointerProperty(SDL_GetWindowProperties(sdlWin),
                                  SDL_PROP_WINDOW_COCOA_WINDOW_POINTER, nullptr);
#elif defined(_WIN32)
    return SDL_GetPointerProperty(SDL_GetWindowProperties(sdlWin),
                                  SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr);
#else
    return nullptr;
#endif
}

} // namespace

ParametricEqDemo::ParametricEqDemo(mgfx::Context& ctx)
    : window_(ctx.windows()[0])
    , lastFrameTime_(std::chrono::high_resolution_clock::now())
{
    dialogs_ = std::make_unique<mgfx::dialogs::DialogContext>(getNativeWindow(window_->sdlWindow()));

    auto shRes = mgfx::RuntimeShader::MakeShader(kEqBackdropSkSL);
    if (shRes.ok()) {
        bgShader_ = std::move(*shRes);
    }

    auto fontMgr = mgfx::getFontManager();
    auto boldTf = fontMgr->matchFamilyStyle("Segoe UI", SkFontStyle::Bold());
    if (!boldTf) boldTf = fontMgr->matchFamilyStyle(nullptr, SkFontStyle::Bold());
    auto regTf = fontMgr->matchFamilyStyle("Segoe UI", SkFontStyle::Normal());
    if (!regTf) regTf = fontMgr->matchFamilyStyle(nullptr, SkFontStyle::Normal());
    auto monoTf = fontMgr->matchFamilyStyle("Consolas", SkFontStyle::Normal());
    if (!monoTf) monoTf = fontMgr->matchFamilyStyle("Menlo", SkFontStyle::Normal());
    if (!monoTf) monoTf = regTf;

    fontTitle_  = SkFont(boldTf, 17.5f);
    fontCard_   = SkFont(boldTf, 11.5f);
    fontLabel_  = SkFont(regTf, 11.0f);
    fontSmall_  = SkFont(regTf, 9.5f);
    fontMono_   = SkFont(monoTf, 10.5f);
    fontBigNum_ = SkFont(boldTf, 24.0f);

    for (size_t i = 0; i < kFFTSize; ++i) {
        hann_[i] = 0.5f * (1.0f - std::cos(static_cast<float>(2.0 * M_PI * i) / static_cast<float>(kFFTSize - 1)));
    }
    preSpecDb_.fill(-90.0f);
    postSpecDb_.fill(-90.0f);
    postPeakDb_.fill(-90.0f);

#ifdef MGFX_HAS_GRAPHITE
    window_->setSkiaRenderCallback([this](SkCanvas* canvas) { onRender(canvas); });
#endif
    window_->setEventCallback([this](const mgfx::Event& event) { onEvent(event); });
}

ParametricEqDemo::~ParametricEqDemo() = default;

void ParametricEqDemo::loadAudioFile(const std::string& path) {
    engine_.loadAudioFile(path);
}

void ParametricEqDemo::openAudioFileDialog() {
    if (!dialogs_) return;
    auto path = dialogs_->promptForFile(mgfx::dialogs::FileDialogMode::Open, "wav;mp3;ogg;flac");
    if (path && !path->empty()) {
        engine_.loadAudioFile(path->string());
    }
}

float ParametricEqDemo::freqToX(float hz) const {
    float f = std::clamp(hz, kMinFreq, kMaxFreq);
    float n = std::log(f / kMinFreq) / std::log(kMaxFreq / kMinFreq);
    return eqPlotRect_.left() + n * eqPlotRect_.width();
}

float ParametricEqDemo::xToFreq(float x) const {
    float n = std::clamp((x - eqPlotRect_.left()) / std::max(eqPlotRect_.width(), 1.0f), 0.0f, 1.0f);
    return kMinFreq * std::pow(kMaxFreq / kMinFreq, n);
}

float ParametricEqDemo::dbToY(float db) const {
    float n = (std::clamp(db, kMinDb, kMaxDb) - kMinDb) / (kMaxDb - kMinDb);
    return eqPlotRect_.bottom() - n * eqPlotRect_.height();
}

float ParametricEqDemo::yToDb(float y) const {
    float n = (eqPlotRect_.bottom() - y) / std::max(eqPlotRect_.height(), 1.0f);
    return std::clamp(kMinDb + n * (kMaxDb - kMinDb), kMinDb, kMaxDb);
}

std::string ParametricEqDemo::freqToNoteName(float hz) const {
    static const char* names[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    float midiF = 69.0f + 12.0f * std::log2(std::max(hz, 1.0f) / 440.0f);
    int midi = static_cast<int>(std::round(midiF));
    int cents = static_cast<int>(std::round((midiF - static_cast<float>(midi)) * 100.0f));
    int noteIdx = ((midi % 12) + 12) % 12;
    int octave = (midi / 12) - 1;
    char buf[24];
    std::snprintf(buf, sizeof(buf), "%s%d %+dc", names[noteIdx], octave, cents);
    return buf;
}

void ParametricEqDemo::drawTextLeft(SkCanvas* canvas, const char* s, float x, float y,
                                    const SkFont& f, uint32_t c) {
    SkPaint p; p.setAntiAlias(true); p.setColor(c);
    canvas->drawString(s, x, y, f, p);
}

void ParametricEqDemo::drawTextRight(SkCanvas* canvas, const char* s, float rx, float y,
                                     const SkFont& f, uint32_t c) {
    SkPaint p; p.setAntiAlias(true); p.setColor(c);
    float tw = f.measureText(s, std::strlen(s), SkTextEncoding::kUTF8);
    canvas->drawString(s, rx - tw, y, f, p);
}

void ParametricEqDemo::drawTextCentered(SkCanvas* canvas, const char* s, float cx, float y,
                                        const SkFont& f, uint32_t c) {
    SkPaint p; p.setAntiAlias(true); p.setColor(c);
    float tw = f.measureText(s, std::strlen(s), SkTextEncoding::kUTF8);
    canvas->drawString(s, cx - tw * 0.5f, y, f, p);
}

void ParametricEqDemo::updateAnalysis(float dt) {
    engine_.pumpIfSilent(dt);
    engine_.readRecentPrePost(preL_.data(), preR_.data(), postL_.data(), postR_.data(), kFFTSize);

    const float scale = 2.0f / static_cast<float>(kFFTSize);
    const float up = std::min(1.0f, dt * 26.0f);
    const float down = std::min(1.0f, dt * 7.5f);
    const float peakFall = dt * 16.0f;

    auto computeFft = [&](const std::array<float, kFFTSize>& l,
                          const std::array<float, kFFTSize>& r,
                          std::array<float, kFFTSize / 2>& outSmooth,
                          std::array<float, kFFTSize / 2>* outPeak) {
        for (size_t i = 0; i < kFFTSize; ++i) {
            fftIn_[i] = 0.5f * (l[i] + r[i]) * hann_[i];
        }
        fft_.fft(fftIn_.data(), fftOut_.data());
        for (size_t i = 0; i < kFFTSize / 2; ++i) {
            float mag = std::abs(fftOut_[i]) * scale;
            float db = std::clamp(20.0f * std::log10(std::max(mag, 1e-5f)), -86.0f, 6.0f);
            outSmooth[i] += (db - outSmooth[i]) * (db > outSmooth[i] ? up : down);
            if (outPeak) {
                if (outSmooth[i] > (*outPeak)[i]) (*outPeak)[i] = outSmooth[i];
                else (*outPeak)[i] = std::max(outSmooth[i], (*outPeak)[i] - peakFall);
            }
        }
    };

    computeFft(preL_, preR_, preSpecDb_, nullptr);
    computeFft(postL_, postR_, postSpecDb_, &postPeakDb_);

    float pL = engine_.peakL(), pR = engine_.peakR();
    float rL = engine_.rmsL(), rR = engine_.rmsR();
    float atk = std::min(1.0f, dt * 32.0f);
    float rel = std::min(1.0f, dt * 6.5f);
    peakL_ += (pL - peakL_) * (pL > peakL_ ? atk : rel);
    peakR_ += (pR - peakR_) * (pR > peakR_ ? atk : rel);
    rmsL_  += (rL - rmsL_)  * (rL > rmsL_  ? atk : rel);
    rmsR_  += (rR - rmsR_)  * (rR > rmsR_  ? atk : rel);
    holdL_ = std::max(peakL_, holdL_ - dt * 0.25f);
    holdR_ = std::max(peakR_, holdR_ - dt * 0.25f);

    corrSmooth_ += (engine_.correlation() - corrSmooth_) * std::min(1.0f, dt * 10.0f);
    midSmooth_  += (engine_.midLevel() - midSmooth_)     * std::min(1.0f, dt * 12.0f);
    sideSmooth_ += (engine_.sideLevel() - sideSmooth_)   * std::min(1.0f, dt * 12.0f);
    lufsSmooth_ += (engine_.lufsEstimate() - lufsSmooth_)* std::min(1.0f, dt * 4.5f);
    energySmooth_ = std::clamp((rmsL_ + rmsR_) * 1.6f, 0.0f, 1.0f);
}

void ParametricEqDemo::computeLayout(float w, float h) {
    const float pad = 12.0f;
    const float gap = 10.0f;
    const float headerH = 48.0f;

    headerRect_ = SkRect::MakeXYWH(pad, pad, w - pad * 2.0f, headerH);

    float bodyY = headerRect_.bottom() + gap;
    float bodyH = h - bodyY - pad;
    float dockW = std::clamp(w * 0.25f, 270.0f, 340.0f);
    float eqW = w - pad * 2.0f - gap - dockW;

    eqCardRect_ = SkRect::MakeXYWH(pad, bodyY, eqW, bodyH);
    const float inspectorH = 74.0f;
    const float rulerH = 22.0f;
    eqPlotRect_ = SkRect::MakeLTRB(
        eqCardRect_.left() + 42.0f,
        eqCardRect_.top() + 34.0f,
        eqCardRect_.right() - 16.0f,
        eqCardRect_.bottom() - inspectorH - rulerH - 12.0f
    );
    pianoRulerRect_ = SkRect::MakeLTRB(
        eqPlotRect_.left(),
        eqPlotRect_.bottom() + 2.0f,
        eqPlotRect_.right(),
        eqPlotRect_.bottom() + 2.0f + rulerH
    );
    inspectorRect_ = SkRect::MakeLTRB(
        eqCardRect_.left() + 12.0f,
        eqCardRect_.bottom() - inspectorH - 4.0f,
        eqCardRect_.right() - 12.0f,
        eqCardRect_.bottom() - 10.0f
    );

    float dockX = eqCardRect_.right() + gap;
    float gonioH = bodyH * 0.54f;
    float loudH = bodyH - gonioH - gap;
    gonioCardRect_ = SkRect::MakeXYWH(dockX, bodyY, dockW, gonioH);
    loudCardRect_ = SkRect::MakeXYWH(dockX, gonioCardRect_.bottom() + gap, dockW, loudH);

    gonioPlotRect_ = SkRect::MakeLTRB(
        gonioCardRect_.left() + 14.0f,
        gonioCardRect_.top() + 34.0f,
        gonioCardRect_.right() - 14.0f,
        gonioCardRect_.bottom() - 48.0f
    );
    corrBarRect_ = SkRect::MakeLTRB(
        gonioCardRect_.left() + 16.0f,
        gonioCardRect_.bottom() - 28.0f,
        gonioCardRect_.right() - 16.0f,
        gonioCardRect_.bottom() - 14.0f
    );

    // ── Pills ─────────────────────────────────────────────────────────────────
    pills_.clear();

    // Header EQ presets
    const auto& presets = clarity::getEqPresets();
    float px = headerRect_.left() + 206.0f;
    float py = headerRect_.top() + 11.0f;
    float ph = 26.0f;
    int activeP = engine_.activePreset();
    for (int i = 0; i < static_cast<int>(presets.size()); ++i) {
        float pw = (i == 4) ? 54.0f : 88.0f;
        pills_.push_back({"preset", i, presets[static_cast<size_t>(i)].name,
                          SkRect::MakeXYWH(px, py, pw, ph), i == activeP, kColGold});
        px += pw + 5.0f;
    }

    // Audio sources on header right-center
    int src = engine_.source.load(std::memory_order_relaxed);
    const char* srcLabels[4] = {"GROOVE", "PAD", "PINK", "OPEN..."};
    px += 12.0f;
    for (int i = 0; i < 4; ++i) {
        float sw = (i == 3) ? 62.0f : 58.0f;
        pills_.push_back({"source", i, srcLabels[i],
                          SkRect::MakeXYWH(px, py, sw, ph), src == i, kColCyan});
        px += sw + 4.0f;
    }

    // Bypass & Audio Mute on far right
    float rx = headerRect_.right() - 12.0f;
    bool muted = engine_.muted.load(std::memory_order_relaxed);
    pills_.push_back({"mute", 0, muted ? "MUTED" : "AUDIO ON",
                      SkRect::MakeXYWH(rx - 74.0f, py, 74.0f, ph), !muted, kColGreen});
    rx -= 80.0f;
    bool byp = engine_.bypass.load(std::memory_order_relaxed);
    pills_.push_back({"bypass", 0, byp ? "BYPASSED" : "ACTIVE",
                      SkRect::MakeXYWH(rx - 76.0f, py, 76.0f, ph), !byp, byp ? kColRed : kColGold});

    // Selected Band Inspector pills (Band 1..6 selector + Filter Type + Enable)
    float ix = inspectorRect_.left() + 10.0f;
    float iyTop = inspectorRect_.top() + 8.0f;
    float iyBot = inspectorRect_.top() + 36.0f;

    for (int i = 0; i < clarity::kNumBands; ++i) {
        char lbl[8];
        std::snprintf(lbl, sizeof(lbl), "B%d", i + 1);
        const auto& b = engine_.band(i);
        pills_.push_back({"band", i, lbl,
                          SkRect::MakeXYWH(ix + static_cast<float>(i) * 38.0f, iyTop, 34.0f, 22.0f),
                          i == selectedBand_, b.color});
    }

    // Selected band enable toggle
    const auto& sb = engine_.band(selectedBand_);
    bool sbOn = sb.enabled.load(std::memory_order_relaxed);
    pills_.push_back({"band_en", selectedBand_, sbOn ? "ENABLED" : "OFF",
                      SkRect::MakeXYWH(ix, iyBot, 72.0f, 22.0f), sbOn, sb.color});

    // Band filter type selector
    int sbType = sb.type.load(std::memory_order_relaxed);
    for (int t = 0; t < 6; ++t) {
        auto bt = static_cast<clarity::BandType>(t);
        pills_.push_back({"band_type", t, clarity::bandTypeShort(bt),
                          SkRect::MakeXYWH(ix + 80.0f + static_cast<float>(t) * 44.0f, iyBot, 40.0f, 22.0f),
                          sbType == t, sb.color});
    }

    // ── Mini Knobs on right side of inspector bar (Freq, Gain, Q, Width, Out) ─
    knobs_.clear();
    float kRight = inspectorRect_.right() - 12.0f;
    float kSize = 38.0f;
    float ky = inspectorRect_.top() + 6.0f;

    auto addKnob = [&](const char* id, const char* lbl, float normV, uint32_t col, const std::string& txt) {
        kRight -= 66.0f;
        knobs_.push_back({id, lbl, SkRect::MakeXYWH(kRight + 14.0f, ky, kSize, kSize), normV, col, txt});
    };

    char buf[32];
    float outDb = engine_.outputGainDb.load(std::memory_order_relaxed);
    std::snprintf(buf, sizeof(buf), "%+.1fdB", outDb);
    addKnob("out_gain", "OUT", (outDb + 12.0f) / 24.0f, kColGold, buf);

    float wid = engine_.stereoWidth.load(std::memory_order_relaxed);
    std::snprintf(buf, sizeof(buf), "%.0f%%", wid * 100.0f);
    addKnob("width", "WIDTH", wid / 2.0f, kColMagenta, buf);

    float bQ = sb.q.load(std::memory_order_relaxed);
    std::snprintf(buf, sizeof(buf), "%.2f", bQ);
    addKnob("band_q", "Q", std::log(bQ / 0.3f) / std::log(12.0f / 0.3f), sb.color, buf);

    float bG = sb.gainDb.load(std::memory_order_relaxed);
    std::snprintf(buf, sizeof(buf), "%+.1fdB", bG);
    addKnob("band_gain", "GAIN", (bG - kMinDb) / (kMaxDb - kMinDb), sb.color, buf);

    float bF = sb.freq.load(std::memory_order_relaxed);
    if (bF >= 1000.0f) std::snprintf(buf, sizeof(buf), "%.2fk", bF / 1000.0f);
    else std::snprintf(buf, sizeof(buf), "%.0fHz", bF);
    addKnob("band_freq", "FREQ", std::log(bF / kMinFreq) / std::log(kMaxFreq / kMinFreq), sb.color, buf);
}

void ParametricEqDemo::drawBackground(SkCanvas* canvas, float w, float h) {
    if (bgShader_.isValid()) {
        mgfx::UniformData u;
        u.set("uRes", w, h).set("uTime", elapsedTime_).set("uEnergy", energySmooth_);
        if (auto sh = bgShader_.makeShader(u)) {
            SkPaint p; p.setShader(sh);
            canvas->drawRect(SkRect::MakeWH(w, h), p);
            return;
        }
    }
    canvas->clear(0xFF090C13);
}

void ParametricEqDemo::drawHeader(SkCanvas* canvas) {
    SkRRect rr = SkRRect::MakeRectXY(headerRect_, 10.0f, 10.0f);
    SkPaint bg; bg.setAntiAlias(true); bg.setColor(0xE8101624);
    canvas->drawRRect(rr, bg);
    SkPaint br; br.setAntiAlias(true); br.setStyle(SkPaint::kStroke_Style); br.setColor(0xFF243450);
    canvas->drawRRect(rr, br);

    // Bell-curve emblem
    float bx = headerRect_.left() + 18.0f;
    float by = headerRect_.centerY();
    SkPathBuilder pb;
    for (int i = 0; i <= 20; ++i) {
        float t = static_cast<float>(i) / 20.0f;
        float x = bx + t * 24.0f;
        float g = std::exp(-18.0f * (t - 0.5f) * (t - 0.5f));
        float y = by + 6.0f - g * 14.0f;
        if (i == 0) pb.moveTo(x, y); else pb.lineTo(x, y);
    }
    SkPath bp = pb.detach();
    SkPaint lp; lp.setAntiAlias(true); lp.setStyle(SkPaint::kStroke_Style); lp.setStrokeCap(SkPaint::kRound_Cap);
    lp.setColor(withAlpha(kColGold, 80)); lp.setStrokeWidth(5.5f); canvas->drawPath(bp, lp);
    lp.setColor(kColGold); lp.setStrokeWidth(2.2f); canvas->drawPath(bp, lp);

    drawTextLeft(canvas, "CLARITY", headerRect_.left() + 50.0f, headerRect_.centerY() + 6.0f, fontTitle_, kColText);
    drawTextLeft(canvas, "PRO EQ", headerRect_.left() + 132.0f, headerRect_.centerY() + 4.5f, fontSmall_, kColGold);
}

void ParametricEqDemo::drawEqStage(SkCanvas* canvas) {
    // Card container
    SkRRect cardRR = SkRRect::MakeRectXY(eqCardRect_, 10.0f, 10.0f);
    SkPaint cardBg; cardBg.setAntiAlias(true); cardBg.setColor(0xE60F1522);
    canvas->drawRRect(cardRR, cardBg);
    SkPaint cardBr; cardBr.setAntiAlias(true); cardBr.setStyle(SkPaint::kStroke_Style); cardBr.setColor(0xFF23324D);
    canvas->drawRRect(cardRR, cardBr);

    // Card header bar
    SkPaint dot; dot.setAntiAlias(true); dot.setColor(kColGold);
    canvas->drawCircle(eqCardRect_.left() + 16.0f, eqCardRect_.top() + 17.0f, 3.2f, dot);
    drawTextLeft(canvas, "PARAMETRIC EQ // PRE & POST FFT", eqCardRect_.left() + 26.0f, eqCardRect_.top() + 21.0f,
                 fontCard_, kColText);
    drawTextRight(canvas, "DRAG NODE: FREQ/GAIN  |  WHEEL: Q  |  R-CLICK: TYPE  |  DROP AUDIO FILE",
                  eqCardRect_.right() - 16.0f, eqCardRect_.top() + 20.5f, fontSmall_, kColMuted);

    // Plot interior background
    SkRRect plotRR = SkRRect::MakeRectXY(eqPlotRect_, 6.0f, 6.0f);
    SkPaint plotBg; plotBg.setAntiAlias(true); plotBg.setColor(0xFF070B13);
    canvas->drawRRect(plotRR, plotBg);

    canvas->save();
    canvas->clipRRect(plotRR, true);

    // Logarithmic frequency grid
    const float freqs[] = {30, 50, 100, 200, 300, 500, 1000, 2000, 3000, 5000, 10000, 15000};
    SkPaint grid; grid.setAntiAlias(true); grid.setStrokeWidth(1.0f);
    for (float f : freqs) {
        float gx = freqToX(f);
        bool major = (f == 100 || f == 1000 || f == 10000);
        grid.setColor(major ? 0xFF22314C : 0xFF131C2E);
        canvas->drawLine(gx, eqPlotRect_.top(), gx, eqPlotRect_.bottom(), grid);
    }

    // Horizontal dB grid
    for (float db = -15.0f; db <= 15.0f; db += 3.0f) {
        float gy = dbToY(db);
        bool isZero = (std::abs(db) < 0.01f);
        bool isMajor = (static_cast<int>(std::abs(db)) % 6 == 0);
        grid.setColor(isZero ? 0xFF33476B : (isMajor ? 0xFF1A263D : 0xFF111929));
        grid.setStrokeWidth(isZero ? 1.3f : 1.0f);
        canvas->drawLine(eqPlotRect_.left(), gy, eqPlotRect_.right(), gy, grid);
    }

    // ── 1. Pre-EQ & Post-EQ Real-Time FFT Spectra (1/12-Octave Smoothed) ──────
    auto buildSpectrum = [&](const std::array<float, kFFTSize / 2>& specDb,
                             SkPathBuilder& fillB, SkPathBuilder& lineB) {
        const int steps = 200;
        const float halfOctFactor = std::pow(2.0f, 1.0f / 18.0f);
        for (int i = 0; i <= steps; ++i) {
            float t = static_cast<float>(i) / static_cast<float>(steps);
            float hz = kMinFreq * std::pow(kMaxFreq / kMinFreq, t);
            float hzLo = hz / halfOctFactor;
            float hzHi = hz * halfOctFactor;
            float binLoF = hzLo * static_cast<float>(kFFTSize) / static_cast<float>(clarity::kSampleRate);
            float binHiF = hzHi * static_cast<float>(kFFTSize) / static_cast<float>(clarity::kSampleRate);

            float db = -86.0f;
            int bLo = std::clamp(static_cast<int>(std::floor(binLoF)), 1, static_cast<int>(kFFTSize / 2) - 2);
            int bHi = std::clamp(static_cast<int>(std::ceil(binHiF)), bLo, static_cast<int>(kFFTSize / 2) - 1);
            if (bHi - bLo <= 1) {
                float binF = hz * static_cast<float>(kFFTSize) / static_cast<float>(clarity::kSampleRate);
                int b0 = std::clamp(static_cast<int>(binF), 1, static_cast<int>(kFFTSize / 2) - 2);
                float fr = binF - std::floor(binF);
                db = specDb[static_cast<size_t>(b0)] * (1.0f - fr)
                   + specDb[static_cast<size_t>(b0 + 1)] * fr;
            } else {
                // RMS-weighted average across the fractional octave window for silky studio curve
                float sumPow = 0.0f;
                int cnt = 0;
                for (int b = bLo; b <= bHi; ++b) {
                    sumPow += std::pow(10.0f, specDb[static_cast<size_t>(b)] * 0.1f);
                    ++cnt;
                }
                db = 10.0f * std::log10(std::max(sumPow / static_cast<float>(std::max(cnt, 1)), 1e-9f));
            }

            // +3dB/oct mastering visual tilt
            float tilt = 3.0f * std::log2(std::max(hz, 20.0f) / 1000.0f);
            float norm = std::clamp((db + tilt + 74.0f) / 70.0f, 0.0f, 1.0f);
            float sx = eqPlotRect_.left() + t * eqPlotRect_.width();
            float sy = eqPlotRect_.bottom() - norm * eqPlotRect_.height() * 0.90f;
            if (i == 0) {
                fillB.moveTo(sx, eqPlotRect_.bottom());
                fillB.lineTo(sx, sy);
                lineB.moveTo(sx, sy);
            } else {
                fillB.lineTo(sx, sy);
                lineB.lineTo(sx, sy);
            }
        }
        fillB.lineTo(eqPlotRect_.right(), eqPlotRect_.bottom());
        fillB.close();
    };

    // Pre-EQ ghost spectrum
    {
        SkPathBuilder preFill, preLine;
        buildSpectrum(preSpecDb_, preFill, preLine);
        SkPaint pf; pf.setAntiAlias(true); pf.setColor(0x186688B0);
        canvas->drawPath(preFill.detach(), pf);
        SkPaint pl; pl.setAntiAlias(true); pl.setStyle(SkPaint::kStroke_Style);
        pl.setStrokeWidth(1.0f); pl.setColor(0x557B96BA);
        canvas->drawPath(preLine.detach(), pl);
    }

    // Post-EQ vivid spectrum + peak hold
    {
        SkPathBuilder postFill, postLine, peakFill, peakLine;
        buildSpectrum(postSpecDb_, postFill, postLine);
        buildSpectrum(postPeakDb_, peakFill, peakLine);

        SkPaint pf; pf.setAntiAlias(true);
        SkPoint pts[2] = {{eqPlotRect_.left(), eqPlotRect_.top()}, {eqPlotRect_.left(), eqPlotRect_.bottom()}};
        SkColor4f cols[3] = {toC4f(0x6400E5FF), toC4f(0x363D5AFE), toC4f(0x06091830)};
        float pos[3] = {0.0f, 0.55f, 1.0f};
        pf.setShader(SkShaders::LinearGradient(pts, SkGradient({cols, pos, SkTileMode::kClamp}, {})));
        canvas->drawPath(postFill.detach(), pf);

        SkPaint pl; pl.setAntiAlias(true); pl.setStyle(SkPaint::kStroke_Style);
        pl.setStrokeWidth(1.4f); pl.setColor(0xB800E5FF);
        canvas->drawPath(postLine.detach(), pl);

        SkPaint pk; pk.setAntiAlias(true); pk.setStyle(SkPaint::kStroke_Style);
        pk.setStrokeWidth(1.0f); pk.setColor(0x50A8ECFF);
        canvas->drawPath(peakLine.detach(), pk);
    }

    // ── 2. Per-Band Translucent Fill Curves ───────────────────────────────────
    const float zeroY = dbToY(0.0f);
    const int curveSteps = 260;
    const bool isBypass = engine_.bypass.load(std::memory_order_relaxed);

    if (!isBypass) {
        for (int b = 0; b < clarity::kNumBands; ++b) {
            const auto& bp = engine_.band(b);
            if (!bp.enabled.load(std::memory_order_relaxed)) continue;
            bool isSel = (b == selectedBand_ || b == hoveredBand_);

            SkPathBuilder bFill, bLine;
            for (int i = 0; i <= curveSteps; ++i) {
                float t = static_cast<float>(i) / static_cast<float>(curveSteps);
                float hz = kMinFreq * std::pow(kMaxFreq / kMinFreq, t);
                float db = engine_.evaluateBandDb(b, hz);
                float sx = eqPlotRect_.left() + t * eqPlotRect_.width();
                float sy = dbToY(db);
                if (i == 0) {
                    bFill.moveTo(sx, zeroY);
                    bFill.lineTo(sx, sy);
                    bLine.moveTo(sx, sy);
                } else {
                    bFill.lineTo(sx, sy);
                    bLine.lineTo(sx, sy);
                }
            }
            bFill.lineTo(eqPlotRect_.right(), zeroY);
            bFill.close();

            SkPaint bf; bf.setAntiAlias(true);
            bf.setColor(withAlpha(bp.color, isSel ? 54 : 24));
            canvas->drawPath(bFill.detach(), bf);

            if (isSel) {
                SkPaint bl; bl.setAntiAlias(true); bl.setStyle(SkPaint::kStroke_Style);
                bl.setStrokeWidth(1.4f); bl.setColor(withAlpha(bp.color, 185));
                canvas->drawPath(bLine.detach(), bl);
            }
        }
    }

    // ── 3. Composite Master EQ Transfer Curve (Glowing Gold) ──────────────────
    {
        SkPathBuilder totalFill, totalLine;
        for (int i = 0; i <= curveSteps; ++i) {
            float t = static_cast<float>(i) / static_cast<float>(curveSteps);
            float hz = kMinFreq * std::pow(kMaxFreq / kMinFreq, t);
            float db = engine_.evaluateTotalDb(hz);
            float sx = eqPlotRect_.left() + t * eqPlotRect_.width();
            float sy = dbToY(db);
            if (i == 0) {
                totalFill.moveTo(sx, zeroY);
                totalFill.lineTo(sx, sy);
                totalLine.moveTo(sx, sy);
            } else {
                totalFill.lineTo(sx, sy);
                totalLine.lineTo(sx, sy);
            }
        }
        totalFill.lineTo(eqPlotRect_.right(), zeroY);
        totalFill.close();

        SkPaint tf; tf.setAntiAlias(true);
        tf.setColor(isBypass ? 0x10FFFFFF : 0x1EFFCA28);
        canvas->drawPath(totalFill.detach(), tf);

        SkPath lp = totalLine.detach();
        SkPaint st; st.setAntiAlias(true); st.setStyle(SkPaint::kStroke_Style);
        st.setStrokeJoin(SkPaint::kRound_Join);
        if (!isBypass) {
            st.setColor(withAlpha(kColGold, 50)); st.setStrokeWidth(9.0f); canvas->drawPath(lp, st);
            st.setColor(withAlpha(kColGold, 110)); st.setStrokeWidth(4.5f); canvas->drawPath(lp, st);
            st.setColor(0xFFFFF1B8); st.setStrokeWidth(2.2f); canvas->drawPath(lp, st);
        } else {
            st.setColor(0x70FFFFFF); st.setStrokeWidth(1.8f); canvas->drawPath(lp, st);
        }
    }

    // ── 4. Draggable Band Nodes (1..6) ────────────────────────────────────────
    for (int b = 0; b < clarity::kNumBands; ++b) {
        const auto& bp = engine_.band(b);
        bool en = bp.enabled.load(std::memory_order_relaxed);
        auto bType = static_cast<clarity::BandType>(bp.type.load(std::memory_order_relaxed));
        float f = bp.freq.load(std::memory_order_relaxed);
        float g = (bType == clarity::BandType::LowCut || bType == clarity::BandType::HighCut || bType == clarity::BandType::Notch)
                  ? 0.0f : bp.gainDb.load(std::memory_order_relaxed);
        float q = bp.q.load(std::memory_order_relaxed);

        float nx = freqToX(f);
        float ny = dbToY(g);
        bool isSel = (b == selectedBand_);
        bool isHov = (b == hoveredBand_ || b == draggingBand_);

        // Stem line to 0 dB
        if (en && std::abs(g) > 0.3f) {
            SkPaint stem; stem.setAntiAlias(true);
            stem.setColor(withAlpha(bp.color, isSel ? 120 : 55));
            stem.setStrokeWidth(1.2f);
            canvas->drawLine(nx, zeroY, nx, ny, stem);
        }

        // Q-width visual arc around selected node
        if (isSel && en) {
            float qNorm = std::clamp(std::log(q / 0.3f) / std::log(12.0f / 0.3f), 0.0f, 1.0f);
            float qr = 15.5f;
            SkPaint qp; qp.setAntiAlias(true); qp.setStyle(SkPaint::kStroke_Style);
            qp.setStrokeCap(SkPaint::kRound_Cap); qp.setStrokeWidth(2.0f);
            qp.setColor(withAlpha(bp.color, 180));
            SkRect qRect = SkRect::MakeLTRB(nx - qr, ny - qr, nx + qr, ny + qr);
            canvas->drawArc(qRect, -90.0f - (1.0f - qNorm) * 140.0f, (1.0f - qNorm) * 280.0f + 20.0f, false, qp);
        }

        // Outer halo
        SkPaint np; np.setAntiAlias(true);
        if (en) {
            np.setColor(withAlpha(bp.color, isHov ? 115 : (isSel ? 80 : 40)));
            canvas->drawCircle(nx, ny, isHov ? 15.0f : 12.0f, np);
        }

        // Node body
        np.setColor(en ? (isSel ? bp.color : 0xFF141D2E) : 0xFF111622);
        canvas->drawCircle(nx, ny, 9.0f, np);

        SkPaint nb; nb.setAntiAlias(true); nb.setStyle(SkPaint::kStroke_Style);
        nb.setStrokeWidth(isSel ? 2.2f : 1.6f);
        nb.setColor(en ? (isSel ? 0xFFFFFFFF : bp.color) : 0xFF42506A);
        canvas->drawCircle(nx, ny, 9.0f, nb);

        char numStr[4];
        std::snprintf(numStr, sizeof(numStr), "%d", b + 1);
        drawTextCentered(canvas, numStr, nx, ny + 3.5f, fontSmall_,
                         (en && isSel) ? 0xFF060B12 : (en ? bp.color : kColMuted));
    }

    // ── 5. Floating Inspector Tooltip for Active/Hovered Band ─────────────────
    int tipBand = (draggingBand_ >= 0) ? draggingBand_ : (hoveredBand_ >= 0 ? hoveredBand_ : selectedBand_);
    if (tipBand >= 0 && tipBand < clarity::kNumBands) {
        const auto& bp = engine_.band(tipBand);
        auto bType = static_cast<clarity::BandType>(bp.type.load(std::memory_order_relaxed));
        float f = bp.freq.load(std::memory_order_relaxed);
        float g = (bType == clarity::BandType::LowCut || bType == clarity::BandType::HighCut || bType == clarity::BandType::Notch)
                  ? 0.0f : bp.gainDb.load(std::memory_order_relaxed);
        float q = bp.q.load(std::memory_order_relaxed);
        float nx = freqToX(f);
        float ny = dbToY(g);

        float tipW = 144.0f, tipH = 44.0f;
        float tx = std::clamp(nx - tipW * 0.5f, eqPlotRect_.left() + 8.0f, eqPlotRect_.right() - tipW - 8.0f);
        float ty = (ny - tipH - 22.0f > eqPlotRect_.top() + 8.0f) ? (ny - tipH - 22.0f) : (ny + 22.0f);
        SkRect tipR = SkRect::MakeXYWH(tx, ty, tipW, tipH);
        SkRRect tipRR = SkRRect::MakeRectXY(tipR, 6.0f, 6.0f);

        SkPaint tbg; tbg.setAntiAlias(true); tbg.setColor(0xE00C1220);
        canvas->drawRRect(tipRR, tbg);
        SkPaint tbr; tbr.setAntiAlias(true); tbr.setStyle(SkPaint::kStroke_Style);
        tbr.setColor(withAlpha(bp.color, 180));
        canvas->drawRRect(tipRR, tbr);

        char line1[48], line2[48];
        if (f >= 1000.0f) std::snprintf(line1, sizeof(line1), "B%d %s  %.2f kHz", tipBand + 1, clarity::bandTypeShort(bType), f / 1000.0f);
        else std::snprintf(line1, sizeof(line1), "B%d %s  %.0f Hz", tipBand + 1, clarity::bandTypeShort(bType), f);
        std::snprintf(line2, sizeof(line2), "%+.1f dB  Q %.2f  %s", g, q, freqToNoteName(f).c_str());

        drawTextLeft(canvas, line1, tx + 8.0f, ty + 17.0f, fontMono_, bp.color);
        drawTextLeft(canvas, line2, tx + 8.0f, ty + 34.0f, fontSmall_, kColText);
    }

    // Hover cursor crosshair
    if (eqPlotRect_.contains(mouseX_, mouseY_)) {
        SkPaint ch; ch.setColor(0x30FFFFFF);
        canvas->drawLine(mouseX_, eqPlotRect_.top(), mouseX_, eqPlotRect_.bottom(), ch);
        canvas->drawLine(eqPlotRect_.left(), mouseY_, eqPlotRect_.right(), mouseY_, ch);

        float hf = xToFreq(mouseX_);
        float hd = yToDb(mouseY_);
        char hBuf[64];
        if (hf >= 1000.0f) std::snprintf(hBuf, sizeof(hBuf), "%.2f kHz (%s)  %+.1f dB", hf / 1000.0f, freqToNoteName(hf).c_str(), hd);
        else std::snprintf(hBuf, sizeof(hBuf), "%.0f Hz (%s)  %+.1f dB", hf, freqToNoteName(hf).c_str(), hd);
        drawTextLeft(canvas, hBuf, eqPlotRect_.left() + 10.0f, eqPlotRect_.top() + 18.0f, fontMono_, 0xCC9AB2D4);
    }

    canvas->restore();

    // Plot border
    SkPaint plotBr; plotBr.setAntiAlias(true); plotBr.setStyle(SkPaint::kStroke_Style); plotBr.setColor(0xFF23324D);
    canvas->drawRRect(plotRR, plotBr);

    // Left dB axis labels
    for (float db : {12.0f, 6.0f, 0.0f, -6.0f, -12.0f}) {
        char dbStr[12];
        std::snprintf(dbStr, sizeof(dbStr), "%+.0f", db);
        drawTextRight(canvas, dbStr, eqPlotRect_.left() - 6.0f, dbToY(db) + 3.5f, fontSmall_,
                      db == 0.0f ? kColText : kColMuted);
    }

    // ── Musical Piano-Roll Frequency Ruler at Bottom of EQ ────────────────────
    SkRRect rulerRR = SkRRect::MakeRectXY(pianoRulerRect_, 4.0f, 4.0f);
    SkPaint rBg; rBg.setAntiAlias(true); rBg.setColor(0xFF0A0F1A);
    canvas->drawRRect(rulerRR, rBg);

    // Draw logarithmic octave ticks + black-key notches + frequency labels
    const float labelFreqs[] = {30, 50, 100, 200, 500, 1000, 2000, 5000, 10000, 20000};
    const char* labelText[]  = {"30", "50", "100", "200", "500", "1k", "2k", "5k", "10k", "20k"};
    for (int i = 0; i < 10; ++i) {
        float lx = freqToX(labelFreqs[i]);
        drawTextCentered(canvas, labelText[i], lx, pianoRulerRect_.top() + 10.5f, fontSmall_, kColMuted);
    }
    // Musical C octaves (C1=32.7Hz .. C9=8372Hz)
    for (int oct = 1; oct <= 9; ++oct) {
        float cHz = 440.0f * std::pow(2.0f, (static_cast<float>((oct + 1) * 12) - 69.0f) / 12.0f);
        if (cHz < kMinFreq || cHz > kMaxFreq) continue;
        float cx = freqToX(cHz);
        SkPaint tick; tick.setColor(0xFF2B3F63);
        canvas->drawLine(cx, pianoRulerRect_.bottom() - 8.0f, cx, pianoRulerRect_.bottom(), tick);
        char cLbl[8];
        std::snprintf(cLbl, sizeof(cLbl), "C%d", oct);
        drawTextLeft(canvas, cLbl, cx + 2.0f, pianoRulerRect_.bottom() - 2.0f, fontSmall_, 0xFF4F6B96);
    }
}

void ParametricEqDemo::drawBandInspectorBar(SkCanvas* canvas) {
    SkRRect rr = SkRRect::MakeRectXY(inspectorRect_, 8.0f, 8.0f);
    SkPaint bg; bg.setAntiAlias(true); bg.setColor(0xFF0B101C);
    canvas->drawRRect(rr, bg);
    SkPaint br; br.setAntiAlias(true); br.setStyle(SkPaint::kStroke_Style); br.setColor(0xFF1F2D47);
    canvas->drawRRect(rr, br);
}

void ParametricEqDemo::drawGoniometerCard(SkCanvas* canvas) {
    SkRRect rr = SkRRect::MakeRectXY(gonioCardRect_, 10.0f, 10.0f);
    SkPaint bg; bg.setAntiAlias(true); bg.setColor(0xE60F1522);
    canvas->drawRRect(rr, bg);
    SkPaint br; br.setAntiAlias(true); br.setStyle(SkPaint::kStroke_Style); br.setColor(0xFF23324D);
    canvas->drawRRect(rr, br);

    SkPaint dot; dot.setAntiAlias(true); dot.setColor(kColCyan);
    canvas->drawCircle(gonioCardRect_.left() + 16.0f, gonioCardRect_.top() + 17.0f, 3.2f, dot);
    drawTextLeft(canvas, "STEREO FIELD // GONIOMETER", gonioCardRect_.left() + 26.0f, gonioCardRect_.top() + 21.0f,
                 fontCard_, kColText);

    // Goniometer interior
    SkRRect prr = SkRRect::MakeRectXY(gonioPlotRect_, 7.0f, 7.0f);
    SkPaint pbg; pbg.setAntiAlias(true); pbg.setColor(0xFF070B13);
    canvas->drawRRect(prr, pbg);

    canvas->save();
    canvas->clipRRect(prr, true);

    float cx = gonioPlotRect_.centerX();
    float cy = gonioPlotRect_.centerY();
    float rad = std::min(gonioPlotRect_.width(), gonioPlotRect_.height()) * 0.44f;

    // Polar rings & L/R/M/S reticle
    SkPaint ret; ret.setAntiAlias(true); ret.setStyle(SkPaint::kStroke_Style); ret.setColor(0xFF18243A);
    canvas->drawCircle(cx, cy, rad, ret);
    canvas->drawCircle(cx, cy, rad * 0.66f, ret);
    canvas->drawCircle(cx, cy, rad * 0.33f, ret);

    float d45 = rad * 0.7071f;
    canvas->drawLine(cx - d45, cy - d45, cx + d45, cy + d45, ret);
    canvas->drawLine(cx - d45, cy + d45, cx + d45, cy - d45, ret);
    ret.setColor(0xFF243554);
    canvas->drawLine(cx, cy - rad, cx, cy + rad, ret);
    canvas->drawLine(cx - rad, cy, cx + rad, cy, ret);

    drawTextCentered(canvas, "M", cx, cy - rad - 4.0f, fontSmall_, kColMuted);
    drawTextCentered(canvas, "L", cx - d45 - 8.0f, cy - d45 + 3.0f, fontSmall_, kColCyan);
    drawTextCentered(canvas, "R", cx + d45 + 8.0f, cy - d45 + 3.0f, fontSmall_, kColMagenta);
    drawTextCentered(canvas, "S", cx + rad + 8.0f, cy + 3.0f, fontSmall_, kColMuted);

    // Stereo Lissajous cloud + connected trace (auto-leveled for vivid studio visibility)
    const size_t count = 768;
    const size_t start = kFFTSize - count;
    float visualGain = std::clamp(0.55f / std::max(std::max(rmsL_, rmsR_), 0.14f), 1.4f, 3.6f);
    SkPathBuilder pb;
    SkPaint ptGlow; ptGlow.setAntiAlias(true);
    for (size_t i = 0; i < count; ++i) {
        float l = std::tanh(postL_[start + i] * visualGain);
        float r = std::tanh(postR_[start + i] * visualGain);
        // Rotate 45 deg: x = (R - L)/sqrt(2), y = -(L + R)/sqrt(2)
        float sx = cx + (r - l) * 0.7071f * rad * 0.92f;
        float sy = cy - (l + r) * 0.7071f * rad * 0.92f;
        if (i == 0) pb.moveTo(sx, sy); else pb.lineTo(sx, sy);

        if ((i & 1) == 0) {
            float age = static_cast<float>(i) / static_cast<float>(count);
            float sideAmt = std::clamp(std::abs(l - r) * 1.6f, 0.0f, 1.0f);
            uint32_t col = sideAmt > 0.35f ? kColMagenta : kColCyan;
            ptGlow.setColor(withAlpha(col, static_cast<uint8_t>(22 + 78 * age)));
            canvas->drawCircle(sx, sy, 2.4f, ptGlow);
        }
    }
    SkPath gp = pb.detach();
    SkPaint tr; tr.setAntiAlias(true); tr.setStyle(SkPaint::kStroke_Style);
    tr.setColor(withAlpha(kColCyan, 42)); tr.setStrokeWidth(4.0f); canvas->drawPath(gp, tr);
    tr.setColor(withAlpha(kColCyan, 155)); tr.setStrokeWidth(1.2f); canvas->drawPath(gp, tr);

    canvas->restore();

    SkPaint pbr; pbr.setAntiAlias(true); pbr.setStyle(SkPaint::kStroke_Style); pbr.setColor(0xFF23324D);
    canvas->drawRRect(prr, pbr);

    // Phase Correlation Meter (-1 .. +1)
    drawTextLeft(canvas, "CORRELATION", corrBarRect_.left(), corrBarRect_.top() - 4.0f, fontSmall_, kColMuted);
    char cBuf[20];
    std::snprintf(cBuf, sizeof(cBuf), "%+.2f", corrSmooth_);
    drawTextRight(canvas, cBuf, corrBarRect_.right(), corrBarRect_.top() - 4.0f, fontMono_,
                  corrSmooth_ >= 0.0f ? kColGreen : kColRed);

    SkRRect crr = SkRRect::MakeRectXY(corrBarRect_, 4.0f, 4.0f);
    SkPaint cbg; cbg.setAntiAlias(true);
    SkPoint cPts[2] = {{corrBarRect_.left(), corrBarRect_.top()}, {corrBarRect_.right(), corrBarRect_.top()}};
    SkColor4f cCols[3] = {toC4f(0x55FF5252), toC4f(0x40FFB300), toC4f(0x5500E676)};
    cbg.setShader(SkShaders::LinearGradient(cPts, SkGradient({cCols, SkTileMode::kClamp}, {})));
    canvas->drawRRect(crr, cbg);

    // Center 0 tick
    SkPaint zt; zt.setColor(0x80FFFFFF);
    canvas->drawLine(corrBarRect_.centerX(), corrBarRect_.top(), corrBarRect_.centerX(), corrBarRect_.bottom(), zt);

    // Active correlation fill & glowing needle
    float cNorm = (std::clamp(corrSmooth_, -1.0f, 1.0f) + 1.0f) * 0.5f;
    float cxPos = corrBarRect_.left() + cNorm * corrBarRect_.width();
    SkPaint needle; needle.setAntiAlias(true);
    needle.setColor(0xFFFFFFFF);
    canvas->drawRoundRect(SkRect::MakeXYWH(cxPos - 2.5f, corrBarRect_.top() - 1.5f, 5.0f, corrBarRect_.height() + 3.0f),
                          2.0f, 2.0f, needle);
}

void ParametricEqDemo::drawLoudnessCard(SkCanvas* canvas) {
    SkRRect rr = SkRRect::MakeRectXY(loudCardRect_, 10.0f, 10.0f);
    SkPaint bg; bg.setAntiAlias(true); bg.setColor(0xE60F1522);
    canvas->drawRRect(rr, bg);
    SkPaint br; br.setAntiAlias(true); br.setStyle(SkPaint::kStroke_Style); br.setColor(0xFF23324D);
    canvas->drawRRect(rr, br);

    SkPaint dot; dot.setAntiAlias(true); dot.setColor(kColGreen);
    canvas->drawCircle(loudCardRect_.left() + 16.0f, loudCardRect_.top() + 17.0f, 3.2f, dot);
    drawTextLeft(canvas, "LOUDNESS // OUTPUT", loudCardRect_.left() + 26.0f, loudCardRect_.top() + 21.0f,
                 fontCard_, kColText);

    // Left column: Numeric LUFS, True Peak, M/S Balance
    float leftX = loudCardRect_.left() + 16.0f;
    float colW = loudCardRect_.width() - 110.0f;

    // LUFS readout box
    SkRect lufsBox = SkRect::MakeXYWH(leftX, loudCardRect_.top() + 36.0f, colW, 64.0f);
    SkRRect lrr = SkRRect::MakeRectXY(lufsBox, 7.0f, 7.0f);
    SkPaint lbg; lbg.setAntiAlias(true); lbg.setColor(0xFF070B13);
    canvas->drawRRect(lrr, lbg);
    SkPaint lbr; lbr.setAntiAlias(true); lbr.setStyle(SkPaint::kStroke_Style); lbr.setColor(0xFF1E2B44);
    canvas->drawRRect(lrr, lbr);

    drawTextLeft(canvas, "SHORT-TERM LOUDNESS", lufsBox.left() + 10.0f, lufsBox.top() + 16.0f, fontSmall_, kColMuted);
    char lufsStr[24];
    std::snprintf(lufsStr, sizeof(lufsStr), "%.1f", std::clamp(lufsSmooth_, -60.0f, 0.0f));
    drawTextLeft(canvas, lufsStr, lufsBox.left() + 10.0f, lufsBox.bottom() - 14.0f, fontBigNum_, kColCyan);
    drawTextRight(canvas, "LUFS", lufsBox.right() - 10.0f, lufsBox.bottom() - 16.0f, fontMono_, kColMuted);

    // Peak + Width stats box
    SkRect statBox = SkRect::MakeXYWH(leftX, lufsBox.bottom() + 10.0f, colW, 56.0f);
    SkRRect srr = SkRRect::MakeRectXY(statBox, 7.0f, 7.0f);
    canvas->drawRRect(srr, lbg);
    canvas->drawRRect(srr, lbr);

    float maxPkDb = 20.0f * std::log10(std::max({holdL_, holdR_, 1e-4f}));
    char pkStr[24];
    std::snprintf(pkStr, sizeof(pkStr), "%.1f dB", maxPkDb);
    drawTextLeft(canvas, "TRUE PEAK", statBox.left() + 10.0f, statBox.top() + 20.0f, fontSmall_, kColMuted);
    drawTextRight(canvas, pkStr, statBox.right() - 10.0f, statBox.top() + 20.0f, fontMono_,
                  maxPkDb > -1.0f ? kColRed : kColGold);

    float msRatio = sideSmooth_ / std::max(midSmooth_ + sideSmooth_, 1e-4f);
    char msStr[24];
    std::snprintf(msStr, sizeof(msStr), "%.0f%% SIDE", msRatio * 100.0f);
    drawTextLeft(canvas, "M/S BALANCE", statBox.left() + 10.0f, statBox.top() + 42.0f, fontSmall_, kColMuted);
    drawTextRight(canvas, msStr, statBox.right() - 10.0f, statBox.top() + 42.0f, fontMono_, kColMagenta);

    // FPS & Audio file status at bottom left
    char footStr[64];
    std::snprintf(footStr, sizeof(footStr), "44.1kHz  |  64-BIT EQ  |  %.0f FPS", fpsSmooth_);
    drawTextLeft(canvas, footStr, leftX, loudCardRect_.bottom() - 14.0f, fontSmall_, kColMuted);

    // Right column: Dual Stereo Peak + RMS dB Meters
    float mTop = loudCardRect_.top() + 36.0f;
    float mBot = loudCardRect_.bottom() - 28.0f;
    float mH = std::max(40.0f, mBot - mTop);
    float mX0 = loudCardRect_.right() - 78.0f;
    float barW = 24.0f;

    auto drawMeter = [&](float mx, float pk, float rms, float hold, const char* lbl) {
        SkRect mr = SkRect::MakeXYWH(mx, mTop, barW, mH);
        SkRRect mrr = SkRRect::MakeRectXY(mr, 4.0f, 4.0f);
        canvas->drawRRect(mrr, lbg);

        auto toNorm = [](float lin) {
            float db = 20.0f * std::log10(std::max(lin, 1e-4f));
            return std::clamp((db + 48.0f) / 51.0f, 0.0f, 1.0f);
        };
        float pN = toNorm(pk), rN = toNorm(rms), hN = toNorm(hold);

        canvas->save();
        canvas->clipRRect(mrr, true);
        SkPoint pts[2] = {{mx, mr.bottom()}, {mx, mr.top()}};
        SkColor4f cols[3] = {toC4f(kColGreen), toC4f(kColGold), toC4f(kColRed)};
        float pos[3] = {0.0f, 0.72f, 0.94f};
        SkPaint bp; bp.setAntiAlias(true);
        bp.setShader(SkShaders::LinearGradient(pts, SkGradient({cols, pos, SkTileMode::kClamp}, {})));

        bp.setAlpha(140);
        canvas->drawRect(SkRect::MakeLTRB(mx + 2.0f, mr.bottom() - pN * mH, mx + barW - 2.0f, mr.bottom()), bp);
        bp.setAlpha(245);
        canvas->drawRect(SkRect::MakeLTRB(mx + 2.0f, mr.bottom() - rN * mH, mx + barW - 2.0f, mr.bottom()), bp);

        SkPaint seg; seg.setColor(0x90070B13);
        for (float sy = mr.top() + 5.0f; sy < mr.bottom(); sy += 5.0f) {
            canvas->drawLine(mx, sy, mx + barW, sy, seg);
        }
        if (hN > 0.02f) {
            SkPaint hp; hp.setColor(0xFFFFFFFF);
            canvas->drawRect(SkRect::MakeXYWH(mx + 1.0f, mr.bottom() - hN * mH - 1.5f, barW - 2.0f, 2.5f), hp);
        }
        canvas->restore();
        canvas->drawRRect(mrr, lbr);
        drawTextCentered(canvas, lbl, mx + barW * 0.5f, mBot + 14.0f, fontSmall_, kColMuted);
    };

    drawMeter(mX0, peakL_, rmsL_, holdL_, "L");
    drawMeter(mX0 + barW + 8.0f, peakR_, rmsR_, holdR_, "R");
}

void ParametricEqDemo::drawPill(SkCanvas* canvas, const Pill& p, bool hovered) {
    SkRRect rr = SkRRect::MakeRectXY(p.bounds, 5.0f, 5.0f);
    SkPaint bg; bg.setAntiAlias(true);
    bg.setColor(p.active ? withAlpha(p.accent, 46) : (hovered ? 0xFF1D2940 : 0xFF121A2A));
    canvas->drawRRect(rr, bg);

    SkPaint br; br.setAntiAlias(true); br.setStyle(SkPaint::kStroke_Style);
    br.setColor(p.active ? p.accent : (hovered ? 0xFF425882 : 0xFF23324D));
    canvas->drawRRect(rr, br);

    drawTextCentered(canvas, p.label.c_str(), p.bounds.centerX(), p.bounds.centerY() + 3.5f,
                     fontSmall_, p.active ? 0xFFFFFFFF : kColMuted);
}

void ParametricEqDemo::drawMiniKnob(SkCanvas* canvas, const MiniKnob& k, bool hovered, bool dragging) {
    float cx = k.bounds.centerX();
    float cy = k.bounds.centerY();
    float r = k.bounds.width() * 0.44f;
    SkRect arcR = SkRect::MakeLTRB(cx - r, cy - r, cx + r, cy + r);

    SkPaint tr; tr.setAntiAlias(true); tr.setStyle(SkPaint::kStroke_Style);
    tr.setStrokeCap(SkPaint::kRound_Cap); tr.setStrokeWidth(3.0f);
    tr.setColor(0xFF1C273D);
    canvas->drawArc(arcR, 135.0f, 270.0f, false, tr);

    float sweep = std::clamp(k.normValue, 0.0f, 1.0f) * 270.0f;
    if (sweep > 0.5f) {
        tr.setColor(withAlpha(k.accent, 65)); tr.setStrokeWidth(6.0f);
        canvas->drawArc(arcR, 135.0f, sweep, false, tr);
        tr.setColor(k.accent); tr.setStrokeWidth(3.0f);
        canvas->drawArc(arcR, 135.0f, sweep, false, tr);
    }

    float capR = r * 0.65f;
    SkPaint cap; cap.setAntiAlias(true);
    cap.setColor(hovered || dragging ? 0xFF273652 : 0xFF172034);
    canvas->drawCircle(cx, cy, capR, cap);

    float ang = (135.0f + sweep) * static_cast<float>(M_PI / 180.0);
    SkPaint ptr; ptr.setAntiAlias(true); ptr.setStrokeWidth(2.0f); ptr.setColor(0xFFFFFFFF);
    canvas->drawLine(cx + std::cos(ang) * capR * 0.25f, cy + std::sin(ang) * capR * 0.25f,
                     cx + std::cos(ang) * capR * 0.85f, cy + std::sin(ang) * capR * 0.85f, ptr);

    drawTextCentered(canvas, k.label.c_str(), cx, k.bounds.bottom() + 9.0f, fontSmall_, kColMuted);
    drawTextCentered(canvas, k.valueText.c_str(), cx, k.bounds.bottom() + 20.0f, fontMono_,
                     dragging ? k.accent : kColText);
}

void ParametricEqDemo::onRender(SkCanvas* canvas) {
    auto now = std::chrono::high_resolution_clock::now();
    float dt = std::clamp(std::chrono::duration<float>(now - lastFrameTime_).count(), 0.001f, 0.05f);
    lastFrameTime_ = now;
    elapsedTime_ += dt;
    fpsSmooth_ = fpsSmooth_ * 0.92f + (1.0f / dt) * 0.08f;

    updateAnalysis(dt);

    const float scale = window_->effectiveScale();
    const float lw = static_cast<float>(canvas->imageInfo().width()) / scale;
    const float lh = static_cast<float>(canvas->imageInfo().height()) / scale;

    canvas->save();
    canvas->scale(scale, scale);

    computeLayout(lw, lh);
    drawBackground(canvas, lw, lh);
    drawHeader(canvas);
    drawEqStage(canvas);
    drawBandInspectorBar(canvas);
    drawGoniometerCard(canvas);
    drawLoudnessCard(canvas);

    for (const auto& p : pills_) {
        drawPill(canvas, p, p.bounds.contains(mouseX_, mouseY_));
    }
    for (const auto& k : knobs_) {
        drawMiniKnob(canvas, k, k.bounds.contains(mouseX_, mouseY_), draggingKnobId_ == k.id);
    }

    canvas->restore();
}

void ParametricEqDemo::onEvent(const mgfx::Event& event) {
    auto hitTestBand = [&](float x, float y) -> int {
        int best = -1;
        float bestD2 = 18.0f * 18.0f;
        for (int b = 0; b < clarity::kNumBands; ++b) {
            const auto& bp = engine_.band(b);
            auto bType = static_cast<clarity::BandType>(bp.type.load(std::memory_order_relaxed));
            float f = bp.freq.load(std::memory_order_relaxed);
            float g = (bType == clarity::BandType::LowCut || bType == clarity::BandType::HighCut || bType == clarity::BandType::Notch)
                      ? 0.0f : bp.gainDb.load(std::memory_order_relaxed);
            float dx = x - freqToX(f);
            float dy = y - dbToY(g);
            float d2 = dx * dx + dy * dy;
            if (d2 < bestD2) { bestD2 = d2; best = b; }
        }
        return best;
    };

    switch (event.type) {
        case mgfx::Event::Type::DropFile:
            if (event.drop.data && event.drop.data[0]) {
                engine_.loadAudioFile(event.drop.data);
            }
            break;

        case mgfx::Event::Type::MouseMotion: {
            mouseX_ = event.motion.x;
            mouseY_ = event.motion.y;
            hoveredBand_ = hitTestBand(mouseX_, mouseY_);

            if (draggingBand_ >= 0) {
                auto& bp = engine_.band(draggingBand_);
                bp.freq.store(xToFreq(mouseX_), std::memory_order_relaxed);
                auto bt = static_cast<clarity::BandType>(bp.type.load(std::memory_order_relaxed));
                if (bt != clarity::BandType::LowCut && bt != clarity::BandType::HighCut && bt != clarity::BandType::Notch) {
                    bp.gainDb.store(yToDb(mouseY_), std::memory_order_relaxed);
                }
            } else if (!draggingKnobId_.empty()) {
                float nv = std::clamp(knobStartVal_ + (knobStartY_ - mouseY_) / 120.0f, 0.0f, 1.0f);
                auto& sb = engine_.band(selectedBand_);
                if (draggingKnobId_ == "band_freq") {
                    sb.freq.store(kMinFreq * std::pow(kMaxFreq / kMinFreq, nv), std::memory_order_relaxed);
                } else if (draggingKnobId_ == "band_gain") {
                    sb.gainDb.store(kMinDb + nv * (kMaxDb - kMinDb), std::memory_order_relaxed);
                } else if (draggingKnobId_ == "band_q") {
                    sb.q.store(0.3f * std::pow(12.0f / 0.3f, nv), std::memory_order_relaxed);
                } else if (draggingKnobId_ == "width") {
                    engine_.stereoWidth.store(nv * 2.0f, std::memory_order_relaxed);
                } else if (draggingKnobId_ == "out_gain") {
                    engine_.outputGainDb.store(-12.0f + nv * 24.0f, std::memory_order_relaxed);
                }
            }
            break;
        }

        case mgfx::Event::Type::MouseButtonDown: {
            float x = event.button.x;
            float y = event.button.y;
            mouseX_ = x; mouseY_ = y;

            // Right click on band node cycles filter type
            if (event.button.button == 3) {
                int b = hitTestBand(x, y);
                if (b >= 0) {
                    selectedBand_ = b;
                    auto& bp = engine_.band(b);
                    int nextT = (bp.type.load(std::memory_order_relaxed) + 1) % 6;
                    bp.type.store(nextT, std::memory_order_relaxed);
                }
                break;
            }
            if (event.button.button != 1) break;

            // 1. Check pills
            for (const auto& p : pills_) {
                if (p.bounds.contains(x, y)) {
                    if (p.group == "preset") {
                        engine_.applyPreset(p.index);
                    } else if (p.group == "source") {
                        if (p.index == 3) openAudioFileDialog();
                        else engine_.source.store(p.index, std::memory_order_relaxed);
                    } else if (p.group == "bypass") {
                        engine_.bypass.store(!engine_.bypass.load(std::memory_order_relaxed), std::memory_order_relaxed);
                    } else if (p.group == "mute") {
                        engine_.muted.store(!engine_.muted.load(std::memory_order_relaxed), std::memory_order_relaxed);
                    } else if (p.group == "band") {
                        selectedBand_ = p.index;
                    } else if (p.group == "band_en") {
                        auto& bp = engine_.band(selectedBand_);
                        bp.enabled.store(!bp.enabled.load(std::memory_order_relaxed), std::memory_order_relaxed);
                    } else if (p.group == "band_type") {
                        engine_.band(selectedBand_).type.store(p.index, std::memory_order_relaxed);
                    }
                    return;
                }
            }

            // 2. Check mini knobs
            for (const auto& k : knobs_) {
                if (k.bounds.contains(x, y)) {
                    draggingKnobId_ = k.id;
                    knobStartY_ = y;
                    knobStartVal_ = k.normValue;
                    return;
                }
            }

            // 3. Check EQ band nodes (with double-click to reset gain)
            int hitB = hitTestBand(x, y);
            if (hitB >= 0) {
                auto now = std::chrono::high_resolution_clock::now();
                float sinceLast = std::chrono::duration<float>(now - lastClickTime_).count();
                if (hitB == lastClickedBand_ && sinceLast < 0.32f) {
                    engine_.band(hitB).gainDb.store(0.0f, std::memory_order_relaxed);
                    lastClickedBand_ = -1;
                } else {
                    selectedBand_ = hitB;
                    draggingBand_ = hitB;
                    lastClickedBand_ = hitB;
                    lastClickTime_ = now;
                }
                return;
            }
            break;
        }

        case mgfx::Event::Type::MouseButtonUp:
            if (event.button.button == 1) {
                draggingBand_ = -1;
                draggingKnobId_.clear();
            }
            break;

        case mgfx::Event::Type::MouseWheel: {
            if (eqPlotRect_.contains(mouseX_, mouseY_)) {
                int targetB = (hoveredBand_ >= 0) ? hoveredBand_ : selectedBand_;
                auto& bp = engine_.band(targetB);
                float q = bp.q.load(std::memory_order_relaxed);
                q = std::clamp(q * std::pow(1.14f, event.wheel.y), 0.3f, 12.0f);
                bp.q.store(q, std::memory_order_relaxed);
            }
            break;
        }

        case mgfx::Event::Type::KeyDown: {
            if (event.key.repeat) break;
            auto uk = static_cast<uint32_t>(event.key.keycode);
            if (uk == SDLK_B || uk == SDLK_SPACE) {
                engine_.bypass.store(!engine_.bypass.load(std::memory_order_relaxed), std::memory_order_relaxed);
            } else if (uk >= SDLK_1 && uk <= SDLK_5) {
                engine_.applyPreset(static_cast<int>(uk - SDLK_1));
            }
            break;
        }

        default:
            break;
    }
}
