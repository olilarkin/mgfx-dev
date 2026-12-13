#include "chladni_demo.h"
#include <mgfx/mgfx_fonts.h>
#ifdef MGFX_HAS_IMGUI
#include <imgui.h>
#endif
#include <SDL3/SDL_keycode.h>
#include <SDL3/SDL_log.h>
#include "include/core/SkBlurTypes.h"
#include "include/core/SkCanvas.h"
#include "include/core/SkFont.h"
#include "include/core/SkFontMgr.h"
#include "include/core/SkFontStyle.h"
#include "include/core/SkMaskFilter.h"
#include "include/core/SkPaint.h"
#include "include/core/SkPath.h"
#include "include/core/SkPathBuilder.h"
#include "include/core/SkRRect.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>

namespace mgfx {

namespace {

// Layout constants in logical pixels
constexpr float kMargin = 16.0f;
constexpr float kTitleHeight = 54.0f;
constexpr float kStripHeight = 136.0f;
constexpr float kPanelWidth = 330.0f;
constexpr float kScopeWidth = 230.0f;

constexpr SkColor kBackground = SkColorSetRGB(11, 12, 16);
constexpr SkColor kPanel = SkColorSetRGB(20, 22, 28);
constexpr SkColor kPanelEdge = SkColorSetRGB(38, 41, 50);
constexpr SkColor kText = SkColorSetRGB(214, 218, 228);
constexpr SkColor kTextDim = SkColorSetRGB(120, 127, 142);
constexpr SkColor kAmber = SkColorSetRGB(255, 178, 64);
constexpr SkColor kSticks = SkColorSetRGB(92, 104, 128);
constexpr SkColor kScope = SkColorSetRGB(110, 205, 225);

SkFont makeFont(float size, bool bold = false) {
    auto fontMgr = getFontManager();
    SkFont font(fontMgr->matchFamilyStyle(nullptr, bold ? SkFontStyle::Bold() : SkFontStyle::Normal()), size);
    font.setSubpixel(true);
    return font;
}

void formatFrequency(char* out, size_t size, float hz) {
    if (hz >= 1000.0f) {
        std::snprintf(out, size, "%.3f kHz", static_cast<double>(hz) / 1000.0);
    } else {
        std::snprintf(out, size, "%.1f Hz", static_cast<double>(hz));
    }
}

bool writeWav(const std::string& path, const std::vector<int16_t>& stereo, int sampleRate) {
    std::ofstream file(path, std::ios::binary);
    if (!file) return false;

    auto put = [&file](const void* data, size_t bytes) { file.write(static_cast<const char*>(data), static_cast<std::streamsize>(bytes)); };
    auto put32 = [&put](uint32_t v) { put(&v, 4); };
    auto put16 = [&put](uint16_t v) { put(&v, 2); };
    const uint32_t dataBytes = static_cast<uint32_t>(stereo.size() * sizeof(int16_t));

    put("RIFF", 4);
    put32(36 + dataBytes);
    put("WAVEfmt ", 8);
    put32(16);                                        // fmt chunk size
    put16(1);                                         // PCM
    put16(2);                                         // Channels
    put32(static_cast<uint32_t>(sampleRate));
    put32(static_cast<uint32_t>(sampleRate) * 4);     // Byte rate
    put16(4);                                         // Block align
    put16(16);                                        // Bits per sample
    put("data", 4);
    put32(dataBytes);
    put(stereo.data(), dataBytes);
    return static_cast<bool>(file);
}

} // namespace

const std::array<ChladniDemo::Preset, 5> ChladniDemo::kPresets = {{
    //  name            fundamental  stiffness  edges                       damping  HF    hardness
    {"Steel plate",     18.0f,       1.0f,      ModalPlate::Edges::Free,    0.6f,    1.2f, 6000.0f},
    {"Brass gong",       9.0f,       1.0f,      ModalPlate::Edges::Free,    0.35f,   0.5f, 2500.0f},
    {"Glass pane",      55.0f,       1.0f,      ModalPlate::Edges::Free,    1.5f,    0.8f, 9000.0f},
    {"Wooden panel",    30.0f,       1.0f,      ModalPlate::Edges::Pinned,  12.0f,  14.0f, 3000.0f},
    {"Drum skin",       95.0f,       0.5f,      ModalPlate::Edges::Pinned,  5.0f,    3.0f, 1800.0f},
}};

ChladniDemo::ChladniDemo(Context& ctx, Window* window)
    : window_(window)
    , audio_(std::make_unique<AudioGenerator>())
    , plate_(std::make_unique<ModalPlate>(ctx))
    , visualizer_(std::make_unique<PlateVisualizer>(ctx, window, *plate_))
{
    applyPreset(0);
    // Start with the driver on so the plate sounds (and forms a figure)
    // straight away; Space turns it off.
    plate_->setDriveEnabled(true);
    audio_->setVolume(volume_);
}

ChladniDemo::~ChladniDemo() = default;

void ChladniDemo::applyPreset(int index) {
    preset_ = std::clamp(index, 0, static_cast<int>(kPresets.size()) - 1);
    const Preset& p = kPresets[static_cast<size_t>(preset_)];
    auto& s = plate_->settings;
    s.fundamental = p.fundamental;
    s.stiffness = p.stiffness;
    s.edges = p.edges;
    s.damping = p.damping;
    s.dampingHF = p.dampingHF;
    s.hardness = p.hardness;

    // Every preset has different resonances, and a driver left between two of
    // them is close to silent, so retune it to the same mode of the new plate.
    plate_->setDriveFrequency(plate_->modeFrequency(4, 2));
}

void ChladniDemo::setTour(bool enabled) {
    tour_ = enabled;
    if (enabled) {
        tourTimer_ = 0.0f;
        plate_->setDriveEnabled(true);
    }
}

void ChladniDemo::startDrive(float frequency) {
    plate_->setDriveFrequency(frequency);
    plate_->setDriveEnabled(true);
}

void ChladniDemo::applySettings(const MGFXChladniSettings& v) {
    auto& s = plate_->settings;
    s.fundamental = std::clamp(v.fundamental, 5.f, 150.f);
    s.stiffness = std::clamp(v.stiffness, 0.5f, 1.f);
    s.aspect = std::clamp(v.aspect, 1.f, 2.f);
    s.edges = v.edges == 1 ? ModalPlate::Edges::Pinned : ModalPlate::Edges::Free;
    s.damping = std::clamp(v.damping, 0.1f, 40.f);
    s.dampingHF = std::clamp(v.dampingHF, 0.f, 20.f);
    s.hardness = std::clamp(v.hardness, 200.f, 16000.f);
    s.gridSize = std::clamp(v.gridSize, 8, ModalPlate::kGrid);
    s.masterGain = std::clamp(v.gain, 0.1f, 4.f);
    plate_->setDriveFrequency(v.frequency);
    plate_->setDriveLevel(std::clamp(v.driveLevel, 0.f, 1.f));
    plate_->setDriveEnabled(v.drive);
    if (tour_ != v.tour) setTour(v.tour);
    auto& sand = visualizer_->settings;
    sand.particleCount = std::clamp(v.grains, 0, PlateVisualizer::kMaxParticles);
    sand.sandSpeed = std::clamp(v.sandSpeed, 0.f, 0.02f);
    sand.sandSettle = std::clamp(v.settle, 0.f, 1.f);
    sand.sandSpread = std::clamp(v.spread, 0.f, 0.5f);
    sand.pointSize = std::clamp(v.grainSize, 0.5f, 3.f);
    sand.sandBrightness = std::clamp(v.brightness, 0.02f, 1.f);
    sand.fieldOpacity = std::clamp(v.fieldTint, 0.f, 1.f);
    volume_ = std::clamp(v.volume, 0.f, 1.f);
    audio_->setVolume(suspended_ ? 0.f : volume_);
}

void ChladniDemo::setSuspended(bool suspended) {
    suspended_ = suspended;
    audio_->setVolume(suspended ? 0.f : volume_);
    if (suspended) drag_ = Drag::None;
}

void ChladniDemo::nativeAction(int action) {
    switch (action) {
        case 0: strikeAt(0.37f, 0.29f, 0.8f); break;
        case 1: plate_->damp(); break;
        case 2: visualizer_->scatter(); break;
        case 3: stepResonance(-1); tour_ = false; break;
        case 4: stepResonance(1); tour_ = false; break;
        default: break;
    }
}

void ChladniDemo::finish() {
    if (wavPath_.empty() || wavData_.empty()) return;
    if (writeWav(wavPath_, wavData_, ModalPlate::kSampleRate)) {
        SDL_Log("Chladni: wrote %.2f s of audio to %s",
                static_cast<double>(wavData_.size() / 2) / ModalPlate::kSampleRate, wavPath_.c_str());
    } else {
        SDL_Log("Chladni: could not write %s", wavPath_.c_str());
    }
    wavData_.clear();
}

// ----------------------------------------------------------------------------
// Update
// ----------------------------------------------------------------------------

void ChladniDemo::update(float deltaTime) {
    if (suspended_) return;
    updateTour(deltaTime);
    generateAudio(deltaTime);
    visualizer_->update(deltaTime);
}

void ChladniDemo::generateAudio(float deltaTime) {
    if (!plate_->isValid()) return;

    // A slow GPU must not stall the frame: cap the buffers rendered per frame
    int budget = 4;

    if (audio_->isValid()) {
        // Keep roughly 50 ms queued for the audio callback
        constexpr size_t kTargetBufferedFrames = 2205;
        while (budget-- > 0 &&
               audio_->bufferFreeSpace() >= static_cast<size_t>(ModalPlate::kBufferSize) &&
               audio_->bufferedFrames() < kTargetBufferedFrames) {
            const float* samples = plate_->synthesize();
            audio_->pushSamples(samples, ModalPlate::kBufferSize);
            consume(samples);
        }
    } else {
        // No audio device (e.g. CI): still run the plate in real time so the
        // visuals and --wav work.
        unplayedSamples_ += static_cast<double>(deltaTime) * ModalPlate::kSampleRate;
        unplayedSamples_ = std::min(unplayedSamples_, 4.0 * ModalPlate::kBufferSize);
        while (budget-- > 0 && unplayedSamples_ >= ModalPlate::kBufferSize) {
            consume(plate_->synthesize());
            unplayedSamples_ -= ModalPlate::kBufferSize;
        }
    }
}

void ChladniDemo::consume(const float* stereo) {
    float peak = 0.0f;
    for (int i = 0; i < ModalPlate::kBufferSize; ++i) {
        scope_[static_cast<size_t>(i)] = stereo[i * 2];
        peak = std::max(peak, std::max(std::abs(stereo[i * 2]), std::abs(stereo[i * 2 + 1])));
    }
    level_ = std::max(peak, level_ * 0.85f);

    if (!wavPath_.empty()) {
        for (int i = 0; i < ModalPlate::kBufferSize * 2; ++i) {
            float v = std::clamp(stereo[i] * volume_, -1.0f, 1.0f);
            wavData_.push_back(static_cast<int16_t>(std::lrint(v * 32767.0f)));
        }
    }
}

void ChladniDemo::updateTour(float deltaTime) {
    if (!tour_) return;
    tourTimer_ -= deltaTime;
    if (tourTimer_ > 0.0f) return;
    tourTimer_ = 3.5f;

    // Start low, climb, and wrap around before the figures get too fine to read
    const float current = plate_->driveFrequency();
    const float fundamental = plate_->settings.fundamental;
    if (tourStep_ == 0 || current > fundamental * 400.0f) {
        plate_->setDriveFrequency(fundamental * 4.0f);
    }
    stepResonance(+1);

    // Every few stops, hit the plate as well
    if (tourStep_ % 3 == 2) {
        float u = 0.2f + 0.6f * static_cast<float>(std::rand()) / static_cast<float>(RAND_MAX);
        float v = 0.2f + 0.6f * static_cast<float>(std::rand()) / static_cast<float>(RAND_MAX);
        strikeAt(u, v, 0.5f);
    }
    ++tourStep_;
}

void ChladniDemo::strikeAt(float u, float v, float velocity) {
    plate_->strike(u, v, velocity);
    visualizer_->addRipple(u, v, std::clamp(velocity * 1.4f, 0.2f, 1.0f));
}

void ChladniDemo::stepResonance(int direction) {
    // Move to the next mode frequency that the driver can actually excite from
    // where it sits (a driver on a mode's nodal line cannot move that mode).
    const auto& modes = plate_->modes();
    if (modes.empty()) return;

    const float current = plate_->driveFrequency();
    const float* pos = plate_->drivePosition();
    const float tolerance = current * 1e-4f;

    auto excitable = [&](const ModalPlate::ModeInfo& mode) {
        return std::abs(plate_->modeShape(mode.m, mode.n, pos[0], pos[1])) > 0.3f;
    };

    if (direction > 0) {
        for (const auto& mode : modes) {
            if (mode.frequency > current + tolerance && excitable(mode)) {
                plate_->setDriveFrequency(mode.frequency);
                return;
            }
        }
    } else {
        for (auto it = modes.rbegin(); it != modes.rend(); ++it) {
            if (it->frequency < current - tolerance && excitable(*it)) {
                plate_->setDriveFrequency(it->frequency);
                return;
            }
        }
    }
}

// ----------------------------------------------------------------------------
// Layout and input
// ----------------------------------------------------------------------------

void ChladniDemo::updateLayout(int width, int height) {
    scale_ = window_ ? (nativeHost_ ? static_cast<float>(width) / std::max(1, window_->width())
                                   : window_->effectiveScale()) : 1.0f;
    targetWidth_ = width;
    targetHeight_ = height;

    const float s = scale_;
    const float w = static_cast<float>(width);
    const float h = static_cast<float>(height);
    const float margin = kMargin * s;

    // Native controls float over the canvas. Reserve a sidebar only while it is
    // visible and there is room for both it and a useful plate viewport.
    const bool reservePanel = controlPanelVisible_ &&
        (!nativeHost_ || w >= (kPanelWidth + 3.f * kMargin + 360.f) * s);
    const float panelSpace = reservePanel ? (kPanelWidth + kMargin) * s : 0.f;
    const float availW = std::max(w - 2.f * margin - panelSpace, 32.f);
    const float contentW = nativeHost_ ? availW : w - 2.f * margin;
    const float stripHeight = nativeHost_ ? std::clamp(h * 0.25f, 84.f * s, kStripHeight * s)
                                          : kStripHeight * s;
    stripRect_ = {margin, h - stripHeight - margin, contentW, stripHeight};
    const float scopeWidth = std::min(kScopeWidth * s, contentW * 0.3f);
    scopeRect_ = {stripRect_.x + stripRect_.w - scopeWidth - 12.f * s, stripRect_.y + 12.0f * s,
                  scopeWidth, stripRect_.h - 24.0f * s};
    spectrumRect_ = {stripRect_.x + 14.0f * s, stripRect_.y + 34.0f * s,
                     scopeRect_.x - stripRect_.x - 30.0f * s, stripRect_.h - 62.0f * s};

    // Largest rectangle with the plate's aspect ratio in the available canvas.
    const float availX = margin;
    const float availY = kTitleHeight * s;
    const float availH = std::max(stripRect_.y - margin - availY, 32.0f);
    const float aspect = plate_->settings.aspect;
    float pw = std::min(availW, availH * aspect);
    float ph = pw / aspect;
    plateRect_ = {std::floor(availX + (availW - pw) * 0.5f), std::floor(availY + (availH - ph) * 0.5f),
                  std::floor(pw), std::floor(ph)};
}

float ChladniDemo::freqToX(float frequency) const {
    float t = std::log(std::max(frequency, kMinFreq) / kMinFreq) / std::log(kMaxFreq / kMinFreq);
    return spectrumRect_.x + std::clamp(t, 0.0f, 1.0f) * spectrumRect_.w;
}

float ChladniDemo::xToFreq(float px) const {
    float t = std::clamp((px - spectrumRect_.x) / std::max(spectrumRect_.w, 1.0f), 0.0f, 1.0f);
    return kMinFreq * std::pow(kMaxFreq / kMinFreq, t);
}

void ChladniDemo::setDriveFromSpectrum(float px) {
    plate_->setDriveFrequency(xToFreq(px));
    plate_->setDriveEnabled(true);
    tour_ = false;
}

void ChladniDemo::onEvent(const Event& event) {
    if (suspended_) return;
    using Type = Event::Type;

    if (event.type == Type::KeyDown && !event.key.repeat) {
#ifdef MGFX_HAS_IMGUI
        if (window_ && window_->imguiWantCaptureKeyboard()) return;
#endif
        switch (event.key.keycode) {
            case SDLK_SPACE:
                plate_->setDriveEnabled(!plate_->driveEnabled());
                tour_ = false;
                break;
            case SDLK_RIGHT: stepResonance(+1); tour_ = false; break;
            case SDLK_LEFT: stepResonance(-1); tour_ = false; break;
            case SDLK_R: visualizer_->scatter(); break;
            case SDLK_T: setTour(!tour_); break;
            case SDLK_D: plate_->damp(); break;
            case SDLK_S: {
                float u = static_cast<float>(std::rand()) / static_cast<float>(RAND_MAX);
                float v = static_cast<float>(std::rand()) / static_cast<float>(RAND_MAX);
                strikeAt(u, v, 0.8f);
                break;
            }
            default: break;
        }
        return;
    }

    const bool isDown = event.type == Type::MouseButtonDown;
    const bool isMove = event.type == Type::MouseMotion;
    const bool isUp = event.type == Type::MouseButtonUp;
    if (!isDown && !isMove && !isUp) return;

    if (isUp) {
        drag_ = Drag::None;
        return;
    }

    // Events arrive in logical coordinates; the layout is in pixels
    const float px = (isDown ? event.button.x : event.motion.x) * scale_;
    const float py = (isDown ? event.button.y : event.motion.y) * scale_;
    const float u = (px - plateRect_.x) / std::max(plateRect_.w, 1.0f);
    const float v = (py - plateRect_.y) / std::max(plateRect_.h, 1.0f);

    if (isDown) {
#ifdef MGFX_HAS_IMGUI
        if (window_ && window_->imguiWantCaptureMouse()) return;
#endif
        if (plateRect_.contains(px, py)) {
            if (event.button.button == 1) {
                drag_ = Drag::Strike;
                strikeAt(u, v, 0.8f);
                lastTap_[0] = u;
                lastTap_[1] = v;
            } else {
                drag_ = Drag::Driver;
                plate_->setDrivePosition(u, v);
            }
        } else if (spectrumRect_.contains(px, py) && event.button.button == 1) {
            drag_ = Drag::Frequency;
            setDriveFromSpectrum(px);
        }
        return;
    }

    switch (drag_) {
        case Drag::Strike: {
            // Dragging scrapes the plate: a tap every few percent of its width
            float du = u - lastTap_[0];
            float dv = v - lastTap_[1];
            float dist = std::sqrt(du * du + dv * dv);
            if (dist > 0.03f && plateRect_.contains(px, py)) {
                strikeAt(u, v, std::clamp(dist * 3.0f, 0.15f, 0.5f));
                lastTap_[0] = u;
                lastTap_[1] = v;
            }
            break;
        }
        case Drag::Driver:
            plate_->setDrivePosition(u, v);
            break;
        case Drag::Frequency:
            setDriveFromSpectrum(px);
            break;
        case Drag::None:
            break;
    }
}

// ----------------------------------------------------------------------------
// Rendering
// ----------------------------------------------------------------------------

void ChladniDemo::renderGpu(WGPURenderPassEncoder pass) {
    visualizer_->render(pass, plateRect_.x, plateRect_.y, plateRect_.w, plateRect_.h,
                        static_cast<float>(targetWidth_), static_cast<float>(targetHeight_), scale_);
}

void ChladniDemo::renderSkia(SkCanvas* canvas, int width, int height) {
    updateLayout(width, height);
    const float s = scale_;

    canvas->clear(kBackground);

    // Title
    SkPaint textPaint;
    textPaint.setAntiAlias(true);
    textPaint.setColor(kText);
    SkFont titleFont = makeFont(22.0f * s, true);
    canvas->drawString("Chladni Plate", kMargin * s, 34.0f * s, titleFont, textPaint);

    char info[160];
    std::snprintf(info, sizeof(info), nativeHost_ ? "%zu vibration modes" : "%zu vibration modes summed per audio sample in a WebGPU compute shader",
                  plate_->modes().size());
    textPaint.setColor(kTextDim);
    SkFont infoFont = makeFont(13.0f * s);
    canvas->drawString(info, kMargin * s + titleFont.measureText("Chladni Plate", 13, SkTextEncoding::kUTF8) + 16.0f * s,
                       34.0f * s, infoFont, textPaint);

    // Soft shadow under the plate (the plate itself is drawn by WebGPU on top)
    SkPaint shadow;
    shadow.setAntiAlias(true);
    shadow.setColor(SkColorSetARGB(170, 0, 0, 0));
    shadow.setMaskFilter(SkMaskFilter::MakeBlur(kNormal_SkBlurStyle, 14.0f * s));
    canvas->drawRect(SkRect::MakeXYWH(plateRect_.x, plateRect_.y + 8.0f * s, plateRect_.w, plateRect_.h), shadow);

    drawStrip(canvas);
}

void ChladniDemo::drawStrip(SkCanvas* canvas) {
    const float s = scale_;
    const SkRect strip = SkRect::MakeXYWH(stripRect_.x, stripRect_.y, stripRect_.w, stripRect_.h);

    SkPaint fill;
    fill.setAntiAlias(true);
    fill.setColor(kPanel);
    canvas->drawRRect(SkRRect::MakeRectXY(strip, 8.0f * s, 8.0f * s), fill);
    SkPaint edge;
    edge.setAntiAlias(true);
    edge.setStyle(SkPaint::kStroke_Style);
    edge.setStrokeWidth(1.0f);
    edge.setColor(kPanelEdge);
    canvas->drawRRect(SkRRect::MakeRectXY(strip, 8.0f * s, 8.0f * s), edge);

    const Rect& spec = spectrumRect_;
    const float baseline = spec.y + spec.h;
    SkFont font = makeFont(12.0f * s);
    SkFont smallFont = makeFont(10.5f * s);
    SkPaint textPaint;
    textPaint.setAntiAlias(true);

    // --- Mode spectrum: one stick per mode, as tall as the driver's grip on it
    const auto& modes = plate_->modes();
    const float* drivePos = plate_->drivePosition();
    const float driveFreq = plate_->driveFrequency();

    const int columns = std::max(static_cast<int>(spec.w), 1);
    std::vector<float> heights(static_cast<size_t>(columns), 0.0f);
    const ModalPlate::ModeInfo* nearest = nullptr;
    float nearestDist = 1e30f;
    for (const auto& mode : modes) {
        if (mode.frequency < kMinFreq || mode.frequency > kMaxFreq) continue;
        float coupling = std::abs(plate_->modeShape(mode.m, mode.n, drivePos[0], drivePos[1]));
        int column = std::clamp(static_cast<int>(freqToX(mode.frequency) - spec.x), 0, columns - 1);
        heights[static_cast<size_t>(column)] = std::max(heights[static_cast<size_t>(column)], 0.08f + 0.92f * coupling);

        // Prefer modes the driver can excite when naming the nearest one
        float dist = std::abs(mode.frequency - driveFreq) / std::max(coupling, 0.05f);
        if (dist < nearestDist) {
            nearestDist = dist;
            nearest = &mode;
        }
    }

    SkPathBuilder sticks;
    for (int c = 0; c < columns; ++c) {
        float hgt = heights[static_cast<size_t>(c)];
        if (hgt <= 0.0f) continue;
        float x = spec.x + static_cast<float>(c) + 0.5f;
        sticks.moveTo(x, baseline);
        sticks.lineTo(x, baseline - hgt * spec.h);
    }
    SkPaint stickPaint;
    stickPaint.setStyle(SkPaint::kStroke_Style);
    stickPaint.setStrokeWidth(1.0f);
    stickPaint.setColor(kSticks);
    canvas->drawPath(sticks.detach(), stickPaint);

    // Frequency axis
    SkPaint axisPaint;
    axisPaint.setColor(kPanelEdge);
    axisPaint.setStrokeWidth(1.0f);
    canvas->drawLine(spec.x, baseline + 0.5f, spec.x + spec.w, baseline + 0.5f, axisPaint);
    textPaint.setColor(kTextDim);
    static const struct { float hz; const char* label; } kTicks[] = {
        {50, "50"}, {100, "100"}, {200, "200"}, {500, "500"}, {1000, "1k"},
        {2000, "2k"}, {5000, "5k"}, {10000, "10k"}};
    for (const auto& tick : kTicks) {
        float x = std::floor(freqToX(tick.hz)) + 0.5f;
        canvas->drawLine(x, baseline, x, baseline + 4.0f * s, axisPaint);
        float tw = smallFont.measureText(tick.label, std::strlen(tick.label), SkTextEncoding::kUTF8);
        canvas->drawString(tick.label, x - tw * 0.5f, baseline + 16.0f * s, smallFont, textPaint);
    }

    // Driver cursor
    const bool driving = plate_->driveEnabled();
    SkPaint cursor;
    cursor.setAntiAlias(true);
    cursor.setColor(driving ? kAmber : kTextDim);
    cursor.setStrokeWidth(1.5f * s);
    const float cx = freqToX(driveFreq);
    canvas->drawLine(cx, spec.y - 4.0f * s, cx, baseline, cursor);
    canvas->drawCircle(cx, spec.y - 4.0f * s, 3.0f * s, cursor);

    // Readout
    char freqText[32];
    formatFrequency(freqText, sizeof(freqText), driveFreq);
    char line[160];
    if (nearest) {
        char modeText[32];
        formatFrequency(modeText, sizeof(modeText), nearest->frequency);
        std::snprintf(line, sizeof(line), "Driver %s %s   nearest mode (%d, %d) at %s",
                      driving ? "on" : "off", freqText, nearest->m, nearest->n, modeText);
    } else {
        std::snprintf(line, sizeof(line), "Driver %s %s", driving ? "on" : "off", freqText);
    }
    textPaint.setColor(driving ? kAmber : kText);
    canvas->drawString(line, spec.x, stripRect_.y + 22.0f * s, font, textPaint);

    // --- Oscilloscope: the last buffer that came back from the GPU
    const SkRect scopeBox = SkRect::MakeXYWH(scopeRect_.x, scopeRect_.y, scopeRect_.w, scopeRect_.h);
    SkPaint scopeFill;
    scopeFill.setAntiAlias(true);
    scopeFill.setColor(kBackground);
    canvas->drawRRect(SkRRect::MakeRectXY(scopeBox, 5.0f * s, 5.0f * s), scopeFill);

    const float midY = scopeRect_.y + scopeRect_.h * 0.5f;
    const float amp = scopeRect_.h * 0.45f;
    SkPathBuilder wave;
    for (int i = 0; i < ModalPlate::kBufferSize; ++i) {
        float x = scopeRect_.x + scopeRect_.w * static_cast<float>(i) / (ModalPlate::kBufferSize - 1);
        float y = midY - std::clamp(scope_[static_cast<size_t>(i)], -1.0f, 1.0f) * amp;
        if (i == 0) {
            wave.moveTo(x, y);
        } else {
            wave.lineTo(x, y);
        }
    }
    SkPaint wavePaint;
    wavePaint.setAntiAlias(true);
    wavePaint.setStyle(SkPaint::kStroke_Style);
    wavePaint.setStrokeWidth(1.2f * s);
    wavePaint.setColor(kScope);
    canvas->save();
    canvas->clipRect(scopeBox);
    canvas->drawPath(wave.detach(), wavePaint);
    canvas->restore();

    // Peak meter along the bottom of the scope
    SkPaint meter;
    meter.setColor(level_ > 0.95f ? SkColorSetRGB(240, 90, 80) : kScope);
    meter.setAlphaf(0.6f);
    canvas->drawRect(SkRect::MakeXYWH(scopeRect_.x, scopeRect_.y + scopeRect_.h - 3.0f * s,
                                      scopeRect_.w * std::clamp(level_, 0.0f, 1.0f), 3.0f * s), meter);
}

// ----------------------------------------------------------------------------
// Controls
// ----------------------------------------------------------------------------

void ChladniDemo::renderImGui() {
#ifdef MGFX_HAS_IMGUI
    ImGuiIO& io = ImGui::GetIO();
    // ImGui may run in logical or pixel units depending on the platform
    const float unit = (window_ && window_->width() > 0)
                           ? io.DisplaySize.x / static_cast<float>(window_->width()) : 1.0f;
    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x - (kPanelWidth + kMargin) * unit, kMargin * unit),
                            ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(kPanelWidth * unit,
                                    io.DisplaySize.y - (kStripHeight + 3.0f * kMargin) * unit),
                             ImGuiCond_FirstUseEver);

    ImGui::Begin("Chladni Plate");
    ImGui::PushItemWidth(-110.0f * unit);

    auto& s = plate_->settings;
    auto& v = visualizer_->settings;

    if (ImGui::BeginCombo("Preset", kPresets[static_cast<size_t>(preset_)].name)) {
        for (int i = 0; i < static_cast<int>(kPresets.size()); ++i) {
            if (ImGui::Selectable(kPresets[static_cast<size_t>(i)].name, i == preset_)) {
                applyPreset(i);
            }
        }
        ImGui::EndCombo();
    }

    if (ImGui::CollapsingHeader("Help")) {
        ImGui::TextWrapped("Click the plate to strike it; drag to scrape.\n"
                           "Right-drag moves the driver.\n"
                           "Click the spectrum to tune the driver.\n"
                           "Left/Right: previous/next resonance\n"
                           "Space: driver on/off    T: tour\n"
                           "S: random strike    D: damp    R: scatter sand");
    }

    if (ImGui::CollapsingHeader("Driver", ImGuiTreeNodeFlags_DefaultOpen)) {
        bool enabled = plate_->driveEnabled();
        if (ImGui::Checkbox("Drive the plate", &enabled)) {
            plate_->setDriveEnabled(enabled);
            if (!enabled) tour_ = false;
        }
        ImGui::SameLine();
        bool tour = tour_;
        if (ImGui::Checkbox("Tour", &tour)) setTour(tour);

        float freq = plate_->driveFrequency();
        if (ImGui::SliderFloat("Frequency", &freq, kMinFreq, 8000.0f, "%.1f Hz", ImGuiSliderFlags_Logarithmic)) {
            plate_->setDriveFrequency(freq);
            tour_ = false;
        }
        if (ImGui::Button("< Resonance")) { stepResonance(-1); tour_ = false; }
        ImGui::SameLine();
        if (ImGui::Button("Resonance >")) { stepResonance(+1); tour_ = false; }

        float level = plate_->driveLevel();
        if (ImGui::SliderFloat("Level", &level, 0.0f, 1.0f)) plate_->setDriveLevel(level);
    }

    if (ImGui::CollapsingHeader("Plate", ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::SliderFloat("Fundamental", &s.fundamental, 5.0f, 150.0f, "%.1f Hz", ImGuiSliderFlags_Logarithmic);
        ImGui::SliderFloat("Stiffness", &s.stiffness, 0.5f, 1.0f, "%.2f");
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("1.0 = stiff plate, 0.5 = stretched membrane");
        ImGui::SliderFloat("Aspect", &s.aspect, 1.0f, 2.0f, "%.3f");
        int edges = static_cast<int>(s.edges);
        if (ImGui::Combo("Edges", &edges, "Free\0Pinned\0")) s.edges = static_cast<ModalPlate::Edges>(edges);
        ImGui::SliderFloat("Damping", &s.damping, 0.1f, 40.0f, "%.2f /s", ImGuiSliderFlags_Logarithmic);
        ImGui::SliderFloat("HF damping", &s.dampingHF, 0.0f, 20.0f, "%.2f /s/kHz");
        ImGui::SliderInt("Mode grid", &s.gridSize, 8, ModalPlate::kGrid);
        ImGui::SliderFloat("Mallet", &s.hardness, 200.0f, 16000.0f, "%.0f Hz", ImGuiSliderFlags_Logarithmic);
        if (ImGui::Button("Strike")) strikeAt(0.37f, 0.29f, 0.8f);
        ImGui::SameLine();
        if (ImGui::Button("Damp")) plate_->damp();
    }

    if (ImGui::CollapsingHeader("Sand")) {
        ImGui::SliderInt("Grains", &v.particleCount, 0, PlateVisualizer::kMaxParticles);
        ImGui::SliderFloat("Speed", &v.sandSpeed, 0.0f, 0.02f, "%.4f");
        ImGui::SliderFloat("Settle", &v.sandSettle, 0.0f, 1.0f);
        ImGui::SliderFloat("Line width", &v.sandSpread, 0.0f, 0.5f);
        ImGui::SliderFloat("Grain size", &v.pointSize, 0.5f, 3.0f);
        ImGui::SliderFloat("Brightness", &v.sandBrightness, 0.02f, 1.0f);
        ImGui::SliderFloat("Field tint", &v.fieldOpacity, 0.0f, 1.0f);
        if (ImGui::Button("Scatter")) visualizer_->scatter();
    }

    if (ImGui::CollapsingHeader("Output", ImGuiTreeNodeFlags_DefaultOpen)) {
        if (ImGui::SliderFloat("Volume", &volume_, 0.0f, 1.0f)) audio_->setVolume(volume_);
        ImGui::SliderFloat("Gain", &s.masterGain, 0.1f, 4.0f, "%.2f", ImGuiSliderFlags_Logarithmic);
        ImGui::Text("Modes: %zu", plate_->modes().size());
        ImGui::Text("GPU: %.2f ms per %d samples", static_cast<double>(plate_->lastComputeTimeMs()),
                    ModalPlate::kBufferSize);
        if (audio_->isValid()) {
            ImGui::Text("Buffered: %.0f ms   underruns: %llu",
                        1000.0 * static_cast<double>(audio_->bufferedFrames()) / ModalPlate::kSampleRate,
                        static_cast<unsigned long long>(audio_->underruns()));
        } else {
            ImGui::TextUnformatted("No audio device");
        }
        ImGui::Text("%.0f fps", static_cast<double>(io.Framerate));
    }

    ImGui::PopItemWidth();
    ImGui::End();
#endif
}

} // namespace mgfx
