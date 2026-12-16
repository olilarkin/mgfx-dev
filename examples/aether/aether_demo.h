#pragma once

#include "mgfx.h"
#include "mgfx_player.h"

#include "aether_renderer.h"

#include <array>
#include <chrono>
#include <memory>
#include <string>

class SkCanvas;

namespace aether {

struct ScoreJob;

// Keeps the presentation clock. The synthesized score, once ready, is the
// reference: the clock follows its play position with a gentle slew, so audio
// buffer granularity does not show up as jitter in the choreography.
class Transport {
public:
    explicit Transport(bool muted);
    ~Transport();

    double time(double now) const;
    void seek(double seconds, double now);
    void play(double now);
    void pause(double now);
    void toggle(double now) { running_ ? pause(now) : play(now); }
    void toggleMute();
    void update(double now);  // picks up the score once synthesized, keeps the clock in sync

    bool running() const { return running_; }
    bool muted() const { return muted_; }
    bool audioReady() const { return loaded_; }

private:
    std::unique_ptr<mgfx::AudioPlayer> player_;
    std::shared_ptr<ScoreJob> job_;
    bool loaded_ = false;
    bool muted_ = false;
    bool running_ = false;
    double position_ = 0;
    double anchor_ = 0;
};

class AetherDemo {
public:
    struct Options {
        bool muted = false;
        bool paused = false;
        bool immersive = false;
        bool fixedStep = false;   // advance 1/60 s per frame (video, screenshots)
        double start = 0;
    };

    AetherDemo(mgfx::Context& ctx, mgfx::Window* window, const Options& options);
    ~AetherDemo();
    AetherDemo(const AetherDemo&) = delete;
    AetherDemo& operator=(const AetherDemo&) = delete;

    bool valid() const { return renderer_ && renderer_->valid(); }
    void render(SkCanvas* canvas);
    void onEvent(const mgfx::Event& event);

private:
    enum class Control { None, Play, Next, Audio, Screen, Guide, Scrub };
    struct Rect { float x, y, w, h; bool contains(float px, float py) const { return px >= x && px <= x + w && py >= y && py <= y + h; } };

    double now() const;
    void wake();
    void resetView();
    void choose(int index);
    void push(float x, float y);
    void orbit(float dx, float dy);
    void toggleFullscreen();

    // Overlay (logical coordinates, y down)
    float padding() const;
    Rect track() const;
    Rect controlRect(Control c) const;
    Control hit(float x, float y) const;
    double timeAt(float x) const;
    void drawOverlay(SkCanvas* canvas, double time, float opacity);
    void label(SkCanvas* canvas, const std::string& text, float x, float y, float size, int weight,
               uint32_t color, float spacing = 0, bool mono = false, float align = 0);
    void panel(SkCanvas* canvas, const Rect& r);
    void icon(SkCanvas* canvas, Control c, uint32_t color);

    mgfx::Context& ctx_;
    mgfx::Window* window_;
    Options options_;
    std::unique_ptr<Renderer> renderer_;
    Transport transport_;
    std::string deviceName_;

    std::chrono::steady_clock::time_point epoch_ = std::chrono::steady_clock::now();
    uint64_t frame_ = 0;
    double lastTime_ = -1;
    double lastInput_ = 0;
    double lastForce_ = -100;
    double lastMetrics_ = 0;
    int metricFrames_ = 0;
    double frameRate_ = 0;
    double frameMs_ = 0;

    float target_[3] = {0, 0, 1};
    float camera_[3] = {0, 0, 1};
    float hand_[4] = {0, 0, 0, 0};
    float width_ = 1, height_ = 1;     // logical
    float hoverX_ = -100, hoverY_ = -100;
    bool pressed_ = false, scrubbing_ = false, resume_ = false, orbiting_ = false;
    bool help_ = false, diagnostics_ = false, immersive_ = false;
    bool cursorHidden_ = false;
    double fullscreenPending_ = -10;  // time of the last request still in transition
    bool started_ = false;
    float overlayAlpha_ = 1;
    double clockTime_ = 0;  // time shown by the overlay
};

} // namespace aether
