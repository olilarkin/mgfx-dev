#pragma once

/**
 * @file showcase_player.h
 * @brief Main orchestrator for JSON-driven showcases
 */

#include "showcase_config.h"
#include "showcase_slide.h"

#include "mgfx.h"
#include "mgfx_resources.h"

#include <memory>
#include <string>
#include <vector>

namespace mgfx {

/**
 * @brief Plays a showcase presentation loaded from JSON
 *
 * Features:
 * - Automatic slide transitions with crossfade
 * - Navigation controls (next, previous, pause)
 * - Hot reload support
 * - Multiple slide types (shader, JS, markdown, image)
 */
class ShowcasePlayer {
public:
    /**
     * @brief Create a showcase player
     * @param ctx MGFX context
     * @param window Target window for rendering
     */
    ShowcasePlayer(Context& ctx, Window* window);
    ~ShowcasePlayer();

    // Non-copyable
    ShowcasePlayer(const ShowcasePlayer&) = delete;
    ShowcasePlayer& operator=(const ShowcasePlayer&) = delete;

    /**
     * @brief Load a showcase from JSON file
     * @param configPath Path to JSON config (supports res:// paths)
     * @return true if loaded successfully
     */
    bool load(const std::string& configPath);

    /**
     * @brief Reload the current config file
     * @return true if reloaded successfully
     */
    bool reload();

    /**
     * @brief Render the current slide(s)
     * @param canvas Skia canvas to render to
     *
     * Handles timing, transitions, and multi-slide rendering during crossfades.
     */
    void render(SkCanvas* canvas);

    /**
     * @brief Handle input events
     * @param event The event to process
     * @return true if event was consumed
     */
    bool onEvent(const Event& event);

    // Navigation controls
    void nextSlide();
    void previousSlide();
    void goToSlide(size_t index);

    // Playback controls
    void pause();
    void resume();
    void togglePause();
    bool isPaused() const { return paused_; }

    // Timing
    void setTime(float time);
    float currentTime() const { return globalTime_; }
    float totalDuration() const { return config_.totalDuration(); }

    // State queries
    bool isLoaded() const { return !slides_.empty(); }
    size_t currentSlideIndex() const { return currentSlideIndex_; }
    size_t slideCount() const { return slides_.size(); }
    const ShowcaseConfig& config() const { return config_; }
    const std::string& configPath() const { return configPath_; }

private:
    // Calculate alpha for a slide at the given time (for crossfade)
    float calculateSlideAlpha(size_t slideIndex, float time) const;

    // Find which slides should be rendered at the given time
    std::vector<size_t> getActiveSlidesAtTime(float time) const;

    // Update current slide index based on time
    void updateCurrentSlide();

    // Transition management
    void enterSlide(size_t index);
    void exitSlide(size_t index);

    Context& ctx_;
    Window* window_;
    std::unique_ptr<ResourceManager> resources_;

    ShowcaseConfig config_;
    std::string configPath_;
    std::vector<std::unique_ptr<Slide>> slides_;

    // Playback state
    float globalTime_ = 0.0f;
    float lastFrameTime_ = 0.0f;
    size_t currentSlideIndex_ = 0;
    bool paused_ = false;

    // Track which slides are currently active (for enter/exit callbacks)
    std::vector<bool> activeSlides_;
};

}  // namespace mgfx
