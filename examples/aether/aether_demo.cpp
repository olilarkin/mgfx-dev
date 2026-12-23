#include "aether_demo.h"

#include "aether_score.h"
#include "aether_timeline.h"

#include "mgfx_fonts.h"
#include "mgfx_graphite.h"

#include "include/core/SkCanvas.h"
#include "include/core/SkColorSpace.h"
#include "include/core/SkFont.h"
#include "include/core/SkFontMetrics.h"
#include "include/core/SkFontMgr.h"
#include "include/core/SkFontStyle.h"
#include "include/core/SkImage.h"
#include "include/core/SkPaint.h"
#include "include/core/SkPath.h"
#include "include/core/SkPathBuilder.h"
#include "include/core/SkRRect.h"
#include "include/effects/SkGradient.h"
#include "include/gpu/graphite/BackendTexture.h"
#include "include/gpu/graphite/Image.h"
#include "include/gpu/graphite/Recorder.h"
#include "include/gpu/graphite/dawn/DawnGraphiteTypes.h"

#include <SDL3/SDL_keyboard.h>
#include <SDL3/SDL_keycode.h>
#include <SDL3/SDL_log.h>
#include <SDL3/SDL_mouse.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <thread>

namespace aether {

// ----------------------------------------------------------------------------
// Transport

struct ScoreJob {
    std::atomic<bool> done{false};
    mgfx::AudioData audio;
#ifdef __EMSCRIPTEN__
    ScoreSynthesis synthesis;
#endif
};

namespace {
constexpr float kVolume = 0.62f;
}

Transport::Transport(bool muted) : muted_(muted) {
    if (muted) return;  // nothing to hear: skip the synthesis and run on the clock
    player_ = std::make_unique<mgfx::AudioPlayer>();
    if (!player_->isValid()) {
        player_.reset();
        muted_ = true;
        return;
    }
    job_ = std::make_shared<ScoreJob>();
#ifndef __EMSCRIPTEN__
    std::thread([job = job_]() {
        job->audio = synthesizeScore();
        job->done.store(true, std::memory_order_release);
    }).detach();
#endif
}

Transport::~Transport() = default;

double Transport::time(double now) const {
    if (!running_) return position_;
    return Cycle::wrap(position_ + now - anchor_);
}

void Transport::seek(double seconds, double now) {
    position_ = Cycle::wrap(seconds);
    anchor_ = now;
    if (loaded_) player_->seek(float(position_));
}

void Transport::play(double now) {
    if (running_) return;
    anchor_ = now;
    running_ = true;
    if (loaded_) {
        player_->seek(float(position_));
        player_->play();
    }
}

void Transport::pause(double now) {
    if (!running_) return;
    position_ = time(now);
    running_ = false;
    if (loaded_) player_->pause();
}

void Transport::toggleMute() {
    if (!player_) return;
    muted_ = !muted_;
    player_->setVolume(muted_ ? 0.f : kVolume);
}

void Transport::update(double now) {
#ifdef __EMSCRIPTEN__
    // The web build has no threads: synthesize for a few milliseconds per frame.
    if (job_ && !job_->done) {
        using Clock = std::chrono::steady_clock;
        const auto deadline = Clock::now() + std::chrono::milliseconds(11);
        bool more = true;
        while (more && Clock::now() < deadline) more = job_->synthesis.step();
        if (!more) {
            job_->audio = job_->synthesis.take();
            job_->done = true;
        }
    }
#endif
    if (job_ && job_->done.load(std::memory_order_acquire)) {
        if (player_->loadFromAudioData(job_->audio)) {
            loaded_ = true;
            player_->setLooping(true);
            player_->setVolume(muted_ ? 0.f : kVolume);
            player_->seek(float(time(now)));
            if (running_) player_->play();
        } else {
            SDL_Log("Aether: could not load the score: %s", player_->lastError().c_str());
        }
        job_.reset();
    }
    if (!loaded_ || !running_ || !player_->isPlaying()) return;
    // Follow the audio position. Small differences are slewed out, large ones
    // (a stalled device, a loop) are taken at once.
    const double t = time(now);
    double d = std::remainder(double(player_->position()) - t, Cycle::duration);
    if (std::abs(d) > 0.25) {
        position_ = Cycle::wrap(player_->position());
        anchor_ = now;
    } else {
        anchor_ -= d * 0.05;
    }
}

// ----------------------------------------------------------------------------
// Fonts

namespace {

sk_sp<SkTypeface> typeface(int weight, bool mono) {
    static sk_sp<SkTypeface> cache[2][4];
    const int slot = weight >= 600 ? 3 : weight >= 500 ? 2 : weight >= 400 ? 1 : 0;
    auto& tf = cache[mono ? 1 : 0][slot];
    if (!tf) {
        auto mgr = mgfx::getFontManager();
        SkFontStyle style(weight, SkFontStyle::kNormal_Width, SkFontStyle::kUpright_Slant);
        if (mono) {
            for (const char* family : {"Menlo", "SF Mono", "Consolas", "DejaVu Sans Mono", "monospace"}) {
                tf = mgr->matchFamilyStyle(family, style);
                if (tf) break;
            }
        }
        if (!tf) tf = mgr->matchFamilyStyle(nullptr, style);
        if (!tf) tf = mgr->legacyMakeTypeface(nullptr, style);
    }
    return tf;
}

constexpr uint32_t kWhite = 0xFFFFFFFF;
constexpr uint32_t kWarm = 0xFFFFCA87;  // 1, .793, .531
constexpr uint32_t kDim = 0x9EFFFFFF;    // white at .62

uint32_t withAlpha(uint32_t color, float a) {
    return (uint32_t(std::clamp(a, 0.f, 1.f) * 255.f + .5f) << 24) | (color & 0x00FFFFFF);
}

std::string clock(double t) {
    char buf[16];
    std::snprintf(buf, sizeof(buf), "%02d:%02d", int(t) / 60, int(t) % 60);
    return buf;
}

const char* kNumerals[] = {"I", "II", "III", "IV", "V", "VI", "VII", "VIII", "IX", "X"};

} // namespace

// ----------------------------------------------------------------------------
// Demo

AetherDemo::AetherDemo(mgfx::Context& ctx, mgfx::Window* window, const Options& options)
    : ctx_(ctx), window_(window), options_(options), transport_(options.muted) {
    mgfx::ResourceManager resources(".");
    std::string wgsl = resources.loadString("res://aether.wgsl");
    if (wgsl.empty()) {
        SDL_Log("Aether: shader resource res://aether.wgsl is missing");
        return;
    }
    renderer_ = std::make_unique<Renderer>(ctx.device(), ctx.queue());
    if (!renderer_->init(wgsl)) {
        SDL_Log("Aether: renderer initialisation failed");
        renderer_.reset();
        return;
    }

    WGPUAdapterInfo info = {};
    if (ctx.adapter() && wgpuAdapterGetInfo(ctx.adapter(), &info) == WGPUStatus_Success) {
        if (info.device.data && info.device.length) deviceName_.assign(info.device.data, info.device.length);
        wgpuAdapterInfoFreeMembers(info);
    }
    if (deviceName_.empty()) deviceName_ = "WebGPU";

    immersive_ = options.immersive;
    transport_.seek(options.start, now());
}

AetherDemo::~AetherDemo() {
    if (cursorHidden_) SDL_ShowCursor();
}

double AetherDemo::now() const {
    if (options_.fixedStep) return double(frame_) / 60.0;
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - epoch_).count();
}

void AetherDemo::wake() {
    lastInput_ = now();
    if (cursorHidden_) {
        SDL_ShowCursor();
        cursorHidden_ = false;
    }
}

void AetherDemo::resetView() {
    target_[0] = 0;
    target_[1] = 0;
    target_[2] = 1;
    hand_[0] = hand_[1] = hand_[2] = hand_[3] = 0;
    lastForce_ = -100;
}

void AetherDemo::choose(int index) {
    resetView();
    transport_.seek(Cycle::cues[size_t((index + Cycle::count) % Cycle::count)], now());
}

void AetherDemo::push(float x, float y) {
    const float aspect = width_ / height_;
    hand_[0] = (x / width_ * 2 - 1) * aspect;
    hand_[1] = 1 - y / height_ * 2;
    hand_[2] = (SDL_GetModState() & SDL_KMOD_SHIFT) ? -1.f : 1.f;
    if (hand_[3] == 0) hand_[3] = 2;
}

void AetherDemo::orbit(float dx, float dy) {
    target_[0] += dx * 0.007f;
    target_[1] = std::clamp(target_[1] + dy * 0.007f, -1.56f, 1.56f);
}

// One request at a time: a second one while macOS is still animating into or
// out of the full screen Space is ignored until the transition reports back.
void AetherDemo::toggleFullscreen() {
    const double t = now();
    if (t - fullscreenPending_ < 2.0) return;
    fullscreenPending_ = t;
    window_->setFullscreen(!window_->isFullscreen());
}

void AetherDemo::render(SkCanvas* canvas) {
    if (!valid()) {
        canvas->clear(SK_ColorBLACK);
        return;
    }
    const double t0 = now();
    const double dt = lastTime_ < 0 ? 1.0 / 60 : std::min(1.0 / 24, t0 - lastTime_);
    lastTime_ = t0;
    ++frame_;
    if (!started_) {
        started_ = true;
        lastInput_ = t0;
        lastMetrics_ = t0;
        if (!options_.paused) transport_.play(t0);
    }
    transport_.update(t0);

    const float k = 1 - std::exp(-float(dt) * 10);
    for (int i = 0; i < 3; ++i) camera_[i] += (target_[i] - camera_[i]) * k;
    if (hand_[2] != 0) lastForce_ = t0;
    if (t0 - lastForce_ > 4.8) hand_[3] = 0;

    const double time = transport_.time(t0);
    clockTime_ = time;
    const float view[4] = {camera_[0], camera_[1], camera_[2], float(dt)};
    const int pw = window_->pixelWidth(), ph = window_->pixelHeight();
    WGPUTexture texture = renderer_->render(time, view, hand_, pw, ph);
    if (hand_[3] == 2) hand_[3] = 1;

    auto* recorder = window_->graphiteRecorder();
    if (texture && recorder) {
        auto backend = skgpu::graphite::BackendTextures::MakeDawn(texture);
        sk_sp<SkImage> image = SkImages::WrapTexture(recorder->recorder(), backend, kRGBA_8888_SkColorType,
                                                     kOpaque_SkAlphaType, SkColorSpace::MakeSRGB());
        if (image) {
            canvas->drawImageRect(image, SkRect::MakeWH(float(pw), float(ph)), SkSamplingOptions());
        }
    }

    // Frame statistics
    ++metricFrames_;
    if (t0 - lastMetrics_ >= 0.5) {
        frameRate_ = metricFrames_ / (t0 - lastMetrics_);
        frameMs_ = 1000.0 / std::max(1e-3, frameRate_);
        lastMetrics_ = t0;
        metricFrames_ = 0;
    }

    // Overlay
    width_ = float(window_->width());
    height_ = float(window_->height());
    const bool hold = help_ || diagnostics_ || !transport_.running();
    float alpha = immersive_ ? 0.f : hold ? 1.f : float(std::clamp((lastInput_ + 3.36 - t0) / 0.46, 0.0, 1.0));
    overlayAlpha_ = alpha;
    if (alpha > 0) {
        canvas->save();
        const float scale = float(pw) / std::max(1.f, width_);
        canvas->scale(scale, scale);
        drawOverlay(canvas, time, alpha);
        canvas->restore();
    } else if (!cursorHidden_ && window_->hasFocus() && !options_.fixedStep) {
        SDL_HideCursor();
        cursorHidden_ = true;
    }
}

void AetherDemo::onEvent(const mgfx::Event& e) {
    using T = mgfx::Event::Type;
    const double t = now();
    switch (e.type) {
        case T::WindowEnterFullscreen:
        case T::WindowLeaveFullscreen:
            fullscreenPending_ = -10;
            break;
        case T::KeyDown: {
            wake();
            if (e.key.repeat) return;
            const uint32_t key = uint32_t(e.key.keycode);
            const bool shift = !!(e.key.mod & mgfx::KeyMod::Shift);
            if (key >= SDLK_0 && key <= SDLK_9) {
                choose(int(key - SDLK_0));
                return;
            }
            switch (key) {
                case SDLK_LEFT:
                case SDLK_RIGHT: {
                    const int direction = key == SDLK_LEFT ? -1 : 1;
                    if (shift) transport_.seek(transport_.time(t) + direction * 5.0, t);
                    else choose(Cycle::index(transport_.time(t)) + direction);
                    break;
                }
                case SDLK_ESCAPE:
                    if (immersive_) immersive_ = false;
                    else if (help_) help_ = false;
                    else if (window_->isFullscreen()) toggleFullscreen();
                    else resetView();
                    break;
                case SDLK_SPACE: transport_.toggle(t); break;
                case SDLK_M: transport_.toggleMute(); break;
                case SDLK_F: toggleFullscreen(); break;
                case SDLK_H:
                case SDLK_SLASH:
                    immersive_ = false;
                    help_ = !help_;
                    break;
                case SDLK_D:
                    immersive_ = false;
                    diagnostics_ = !diagnostics_;
                    break;
                case SDLK_I:
                    immersive_ = !immersive_;
                    help_ = false;
                    if (immersive_) diagnostics_ = false;
                    break;
                case SDLK_R: choose(0); break;
                case SDLK_C: resetView(); break;
                case SDLK_Q: ctx_.quit(); break;
                default: break;
            }
            break;
        }
        case T::MouseMotion: {
            wake();
            hoverX_ = e.motion.x;
            hoverY_ = e.motion.y;
            if (scrubbing_) transport_.seek(timeAt(e.motion.x), t);
            else if (orbiting_) orbit(e.motion.xrel, e.motion.yrel);
            else if (pressed_) push(e.motion.x, e.motion.y);
            break;
        }
        case T::MouseButtonDown: {
            wake();
            const float x = e.button.x, y = e.button.y;
            if (e.button.button == 3) {  // right button orbits
                orbiting_ = true;
                return;
            }
            if (e.button.button != 1) return;
            if (overlayAlpha_ > 0.1f) {
                switch (hit(x, y)) {
                    case Control::Play: transport_.toggle(t); return;
                    case Control::Next: choose(Cycle::index(transport_.time(t)) + 1); return;
                    case Control::Audio: transport_.toggleMute(); return;
                    case Control::Screen: toggleFullscreen(); return;
                    case Control::Guide: help_ = !help_; return;
                    case Control::Scrub:
                        scrubbing_ = true;
                        resume_ = transport_.running();
                        transport_.pause(t);
                        transport_.seek(timeAt(x), t);
                        return;
                    case Control::None: break;
                }
            }
            if (help_) {
                help_ = false;
                return;
            }
            if (e.button.clicks == 2) {
                resetView();
                return;
            }
            orbiting_ = (SDL_GetModState() & SDL_KMOD_ALT) != 0;
            pressed_ = !orbiting_;
            if (pressed_) push(x, y);
            break;
        }
        case T::MouseButtonUp:
            if (scrubbing_ && resume_) transport_.play(t);
            scrubbing_ = false;
            orbiting_ = false;
            pressed_ = false;
            hand_[2] = 0;
            wake();
            break;
        case T::MouseWheel:
            target_[2] = std::clamp(target_[2] * std::exp(e.wheel.y * 0.05f), 0.34f, 5.f);
            break;
        case T::PinchUpdate:
            if (e.pinch.scale > 0) target_[2] = std::clamp(target_[2] * e.pinch.scale, 0.34f, 5.f);
            break;
        default: break;
    }
}

// ----------------------------------------------------------------------------
// Overlay

float AetherDemo::padding() const { return std::clamp(width_ * 0.038f, 26.f, 54.f); }

AetherDemo::Rect AetherDemo::track() const {
    const float p = padding();
    return {p, height_ - 31, width_ - 2 * p, 2};
}

AetherDemo::Rect AetherDemo::controlRect(Control c) const {
    const float p = padding();
    float x = p + 8, y = height_ - 65;
    switch (c) {
        case Control::Next: x += 40; break;
        case Control::Audio: x = width_ - p - 100; y = 57; break;
        case Control::Guide: x = width_ - p - 54; y = 57; break;
        case Control::Screen: x = width_ - p - 8; y = 57; break;
        case Control::Scrub: {
            Rect r = track();
            return {r.x - 7, r.y - 12, r.w + 14, r.h + 24};
        }
        default: break;
    }
    return {x - 18, y - 18, 36, 36};
}

AetherDemo::Control AetherDemo::hit(float x, float y) const {
    for (Control c : {Control::Play, Control::Next, Control::Audio, Control::Guide, Control::Screen})
        if (controlRect(c).contains(x, y)) return c;
    return controlRect(Control::Scrub).contains(x, y) ? Control::Scrub : Control::None;
}

double AetherDemo::timeAt(float x) const {
    const Rect r = track();
    return std::clamp(double(x - r.x) / r.w * Cycle::duration, 0.0, 149.999);
}

void AetherDemo::label(SkCanvas* canvas, const std::string& text, float x, float y, float size, int weight,
                       uint32_t color, float spacing, bool mono, float align) {
    SkFont font(typeface(weight, mono), size);
    font.setSubpixel(true);
    font.setEdging(SkFont::Edging::kAntiAlias);
    SkPaint paint;
    paint.setAntiAlias(true);
    paint.setColor(color);
    SkFontMetrics metrics;
    font.getMetrics(&metrics);
    const float baseline = y - (metrics.fAscent + metrics.fDescent) / 2;
    if (spacing == 0) {
        const float w = font.measureText(text.data(), text.size(), SkTextEncoding::kUTF8);
        canvas->drawSimpleText(text.data(), text.size(), SkTextEncoding::kUTF8, x - w * align, baseline, font, paint);
        return;
    }
    // Tracked text, one ASCII glyph at a time.
    float w = 0;
    for (char ch : text) w += font.measureText(&ch, 1, SkTextEncoding::kUTF8) + spacing;
    float cx = x - w * align;
    for (char ch : text) {
        canvas->drawSimpleText(&ch, 1, SkTextEncoding::kUTF8, cx, baseline, font, paint);
        cx += font.measureText(&ch, 1, SkTextEncoding::kUTF8) + spacing;
    }
}

void AetherDemo::panel(SkCanvas* canvas, const Rect& r) {
    SkRRect box = SkRRect::MakeRectXY(SkRect::MakeXYWH(r.x, r.y, r.w, r.h), 17, 17);
    SkPaint fill;
    fill.setAntiAlias(true);
    fill.setColor(SkColorSetARGB(224, 4, 6, 11));
    canvas->drawRRect(box, fill);
    SkPaint stroke;
    stroke.setAntiAlias(true);
    stroke.setStyle(SkPaint::kStroke_Style);
    stroke.setStrokeWidth(0.8f);
    stroke.setColor(withAlpha(kWhite, 0.16f));
    canvas->drawRRect(box, stroke);
}

void AetherDemo::icon(SkCanvas* canvas, Control c, uint32_t color) {
    const Rect r = controlRect(c);
    const float cx = r.x + r.w / 2, cy = r.y + r.h / 2;
    SkPaint fill;
    fill.setAntiAlias(true);
    fill.setColor(color);
    SkPaint line = fill;
    line.setStyle(SkPaint::kStroke_Style);
    line.setStrokeWidth(1.6f);
    line.setStrokeCap(SkPaint::kRound_Cap);
    line.setStrokeJoin(SkPaint::kRound_Join);
    switch (c) {
        case Control::Play:
            if (transport_.running()) {
                canvas->drawRoundRect(SkRect::MakeXYWH(cx - 6, cy - 7, 4, 14), 1, 1, fill);
                canvas->drawRoundRect(SkRect::MakeXYWH(cx + 2, cy - 7, 4, 14), 1, 1, fill);
            } else {
                canvas->drawPath(SkPathBuilder().moveTo(cx - 5, cy - 7).lineTo(cx + 7, cy).lineTo(cx - 5, cy + 7).close().detach(), fill);
            }
            break;
        case Control::Next:
            canvas->drawPath(SkPathBuilder().moveTo(cx - 7, cy - 7).lineTo(cx + 4, cy).lineTo(cx - 7, cy + 7).close().detach(), fill);
            canvas->drawRoundRect(SkRect::MakeXYWH(cx + 4, cy - 7, 3, 14), 1, 1, fill);
            break;
        case Control::Audio: {
            canvas->drawPath(SkPathBuilder()
                                 .moveTo(cx - 8, cy - 3).lineTo(cx - 4, cy - 3).lineTo(cx + 1, cy - 7)
                                 .lineTo(cx + 1, cy + 7).lineTo(cx - 4, cy + 3).lineTo(cx - 8, cy + 3).close().detach(),
                             fill);
            if (transport_.muted()) {
                canvas->drawLine(cx + 4, cy - 4, cx + 9, cy + 4, line);
                canvas->drawLine(cx + 9, cy - 4, cx + 4, cy + 4, line);
            } else {
                canvas->drawArc(SkRect::MakeXYWH(cx - 3, cy - 5, 10, 10), -50, 100, false, line);
                canvas->drawArc(SkRect::MakeXYWH(cx - 5, cy - 9, 18, 18), -50, 100, false, line);
            }
            break;
        }
        case Control::Guide: {
            canvas->drawCircle(cx, cy, 8, line);
            label(canvas, "?", cx, cy, 11, 600, color, 0, false, 0.5f);
            break;
        }
        case Control::Screen: {
            const float s = window_->isFullscreen() ? -1.f : 1.f;  // arrows point in when full screen
            const float a = 7, b = 3;
            auto corner = [&](float dx, float dy) {
                const float ox = cx + dx * (s > 0 ? a : b), oy = cy + dy * (s > 0 ? a : b);
                canvas->drawLine(ox, oy, ox - dx * 4 * s, oy, line);
                canvas->drawLine(ox, oy, ox, oy - dy * 4 * s, line);
            };
            corner(-1, -1);
            corner(1, 1);
            canvas->drawLine(cx - 6, cy - 6, cx + 6, cy + 6, line);
            break;
        }
        default: break;
    }
}

void AetherDemo::drawOverlay(SkCanvas* canvas, double time, float opacity) {
    const float w = width_, h = height_, p = padding();
    canvas->saveLayerAlpha(nullptr, U8CPU(opacity * 255));

    // Shades behind the controls
    {
        SkPaint shade;
        const SkColor4f colors[2] = {{0, 0, 0, 0.73f}, {0, 0, 0, 0}};
        const float stops[2] = {0, 1};
        SkGradient grad({{colors, 2}, {stops, 2}, SkTileMode::kClamp}, {});
        SkPoint bottom[2] = {{0, h}, {0, h - 140}};
        shade.setShader(SkShaders::LinearGradient(bottom, grad));
        canvas->drawRect(SkRect::MakeXYWH(0, h - 140, w, 140), shade);
        SkPoint top[2] = {{0, 0}, {0, 120}};
        shade.setShader(SkShaders::LinearGradient(top, grad));
        canvas->drawRect(SkRect::MakeXYWH(0, 0, w, 120), shade);
    }

    // Wordmark: three nested orbits
    {
        canvas->save();
        canvas->translate(p + 14, 57);
        canvas->rotate(-31);
        SkPaint ring;
        ring.setAntiAlias(true);
        ring.setStyle(SkPaint::kStroke_Style);
        ring.setStrokeWidth(0.96f);
        ring.setColor(kWarm);
        for (int i = 0; i < 3; ++i) {
            const float r = i * 2.2f;
            canvas->drawOval(SkRect::MakeXYWH(-17 + r, -5 - r, 34 - 2 * r, 10 + 2 * r), ring);
        }
        canvas->restore();
        label(canvas, "AETHER", p + 44, 57, 15, 500, kWhite, 6);
    }

    // Buttons
    for (Control c : {Control::Play, Control::Next, Control::Audio, Control::Guide, Control::Screen}) {
        const Rect r = controlRect(c);
        const bool high = r.contains(hoverX_, hoverY_) || (c == Control::Guide && help_);
        if (high) {
            SkPaint glow;
            glow.setAntiAlias(true);
            glow.setColor(withAlpha(kWhite, 0.13f));
            canvas->drawOval(SkRect::MakeXYWH(r.x, r.y, r.w, r.h), glow);
        }
        icon(canvas, c, high ? kWarm : kWhite);
    }

    // Chapter, clock and scrubber
    const int idx = Cycle::index(time);
    label(canvas, kNumerals[idx], p + 93, h - 65, 12, 600, kWarm, 1.3f, false, 0.5f);
    std::string name = Cycle::chapters[size_t(idx)];
    std::transform(name.begin(), name.end(), name.begin(), [](unsigned char ch) { return char(std::toupper(ch)); });
    label(canvas, name, p + 121, h - 65, 12, 500, kWhite, 2.4f);
    label(canvas, clock(time), w - p - 68, h - 65, 12, 400, kWhite, 0, true, 1);
    label(canvas, "/  02:30", w - p, h - 65, 12, 400, kDim, 0, true, 1);

    const Rect tr = track();
    SkPaint paint;
    paint.setAntiAlias(true);
    paint.setColor(withAlpha(kWhite, 0.25f));
    canvas->drawRect(SkRect::MakeXYWH(tr.x, tr.y, tr.w, tr.h), paint);
    const float x = tr.x + tr.w * float(time / Cycle::duration);
    paint.setColor(kWarm);
    canvas->drawRect(SkRect::MakeXYWH(tr.x, tr.y, x - tr.x, tr.h), paint);
    for (size_t i = 1; i < Cycle::cues.size(); ++i) {
        const float cx = tr.x + float(Cycle::cues[i] / Cycle::duration) * tr.w;
        paint.setColor(cx <= x ? kWarm : withAlpha(kWhite, 0.71f));
        canvas->drawCircle(cx, tr.y + tr.h / 2, 2, paint);
    }
    paint.setColor(kWarm);
    canvas->drawCircle(x, tr.y + tr.h / 2, 4, paint);

    if (hit(hoverX_, hoverY_) == Control::Scrub) {
        const double at = timeAt(hoverX_);
        const float cx = std::clamp(hoverX_, 102.f, std::max(102.f, w - 102));
        panel(canvas, {cx - 91, h - 124, 182, 35});
        label(canvas, std::string(Cycle::chapters[size_t(Cycle::index(at))]) + "   " + clock(at), cx, h - 106, 12, 500,
              kWhite, 0, false, 0.5f);
    }

    if (diagnostics_ && !help_) {
        panel(canvas, {p, 92, 236, 136});
        label(canvas, deviceName_, p + 18, 115, 13, 600, kWarm);
        char line[96];
        std::snprintf(line, sizeof(line), "%d x %d", window_->pixelWidth(), window_->pixelHeight());
        label(canvas, line, p + 18, 142, 12, 400, kWhite, 0, true);
        label(canvas, "2 097 152 particles", p + 18, 163, 12, 400, kWhite, 0, true);
        label(canvas, transport_.audioReady() || transport_.muted() ? "score ready" : "synthesizing score",
              p + 18, 181, 12, 400, kDim, 0, true);
        std::snprintf(line, sizeof(line), "%.1f FPS   %.2f ms", frameRate_, frameMs_);
        label(canvas, line, p + 18, 199, 12, 400, kWhite, 0, true);
    }

    if (help_) {
        static const std::pair<const char*, const char*> rows[] = {
            {"Drag", "Push the matter"},           {"Shift + drag", "Pull the matter"},
            {"Alt + drag", "Orbit the camera"},     {"Scroll or pinch", "Zoom"},
            {"C", "Reset the camera"},              {"Space", "Pause or resume"},
            {"Left Right  0 ... 9", "Change scene"}, {"Shift + Left Right", "Skip 5 seconds"},
            {"M    F    D", "Sound, full screen, stats"}, {"I", "Show or hide the controls"},
            {"R    H", "Restart, hide this guide"}};
        const Rect box = {w / 2 - 218, h / 2 - 172, 436, 344};
        panel(canvas, box);
        label(canvas, "CONTROLS", box.x + 25, box.y + 31, 12, 600, kWarm, 2.8f);
        for (size_t i = 0; i < std::size(rows); ++i) {
            const float y = box.y + 66 + float(i) * 25;
            label(canvas, rows[i].first, box.x + 25, y, 13, 600, kWhite);
            label(canvas, rows[i].second, box.x + 187, y, 13, 400, withAlpha(kWhite, 0.83f));
        }
    }
    canvas->restore();
}

} // namespace aether
