#pragma once

/**
 * @file showcase_slide.h
 * @brief Abstract base class for showcase slides
 */

#include "showcase_config.h"

class SkCanvas;

namespace mgfx {

class Context;
class Window;
class ResourceManager;
struct Event;

/**
 * @brief Abstract base class for all slide types
 *
 * Each slide type (shader, JavaScript, markdown, image) implements this interface
 * to provide consistent lifecycle management and rendering.
 */
class Slide {
public:
    explicit Slide(const SlideConfig& config) : config_(config) {}
    virtual ~Slide() = default;

    // Non-copyable
    Slide(const Slide&) = delete;
    Slide& operator=(const Slide&) = delete;

    /**
     * @brief Called when the slide becomes active
     * @param globalTime Current global time in the showcase
     *
     * Use this to initialize resources, start animations, etc.
     */
    virtual void onEnter(float globalTime) { (void)globalTime; }

    /**
     * @brief Called when the slide is no longer active
     *
     * Use this to clean up resources, stop animations, etc.
     */
    virtual void onExit() {}

    /**
     * @brief Render the slide content
     * @param canvas Skia canvas to render to
     * @param localTime Time since slide started (seconds)
     * @param alpha Opacity for crossfade transitions (0.0 - 1.0)
     * @param width Canvas width in pixels
     * @param height Canvas height in pixels
     */
    virtual void render(SkCanvas* canvas, float localTime, float alpha,
                       float width, float height) = 0;

    /**
     * @brief Handle input events
     * @param event The event to handle
     * @return true if the event was consumed
     *
     * Default implementation ignores all events.
     */
    virtual bool onEvent(const Event& event) {
        (void)event;
        return false;
    }

    /**
     * @brief Get the slide configuration
     */
    const SlideConfig& config() const { return config_; }

protected:
    const SlideConfig& config_;
};

/**
 * @brief Factory function to create a slide from configuration
 * @param config Slide configuration
 * @param ctx MGFX context for resource access
 * @param window Window for JS context (may be nullptr)
 * @param resources Resource manager for loading assets
 * @return Unique pointer to the created slide, or nullptr on error
 */
std::unique_ptr<Slide> createSlide(const SlideConfig& config,
                                   Context* ctx,
                                   Window* window,
                                   ResourceManager& resources);

}  // namespace mgfx
