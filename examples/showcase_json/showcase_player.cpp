#include "showcase_player.h"
#include "showcase_slides.h"

#include "include/core/SkCanvas.h"
#include "include/core/SkPaint.h"
#include "include/core/SkRect.h"

#include <SDL3/SDL_keycode.h>

#include <algorithm>
#include <cstdio>
#include <filesystem>

namespace mgfx {

ShowcasePlayer::ShowcasePlayer(Context& ctx, Window* window)
    : ctx_(ctx), window_(window) {
}

ShowcasePlayer::~ShowcasePlayer() {
    // Exit all active slides
    for (size_t i = 0; i < slides_.size(); ++i) {
        if (i < activeSlides_.size() && activeSlides_[i] && slides_[i]) {
            slides_[i]->onExit();
        }
    }
}

bool ShowcasePlayer::load(const std::string& configPath) {
    configPath_ = configPath;

    // Determine base path for resources
    std::string basePath;
    if (configPath.starts_with("res://")) {
        // Embedded resources - use current directory
        basePath = ".";
    } else {
        // File system path - use parent directory
        std::filesystem::path p(configPath);
        basePath = p.parent_path().string();
        if (basePath.empty()) {
            basePath = ".";
        }
    }

    // Create resource manager
    resources_ = std::make_unique<ResourceManager>(basePath);

    // Load configuration
    auto result = ShowcaseConfig::LoadFromFile(configPath, *resources_);
    if (!result.ok()) {
        std::fprintf(stderr, "Failed to load config: %s\n", result.error.c_str());
        return false;
    }

    config_ = std::move(*result);
    std::printf("Loaded showcase: %s (%zu slides)\n",
               config_.title.c_str(), config_.slides.size());

    // Clear existing slides
    for (size_t i = 0; i < slides_.size(); ++i) {
        if (i < activeSlides_.size() && activeSlides_[i] && slides_[i]) {
            slides_[i]->onExit();
        }
    }
    slides_.clear();
    activeSlides_.clear();

    // Create slides
    for (const auto& slideConfig : config_.slides) {
        auto slide = createSlide(slideConfig, &ctx_, window_, *resources_);
        if (slide) {
            slides_.push_back(std::move(slide));
        } else {
            std::fprintf(stderr, "Warning: Failed to create slide '%s'\n",
                        slideConfig.id.c_str());
            // Create a placeholder to maintain indices
            slides_.push_back(nullptr);
        }
    }

    activeSlides_.resize(slides_.size(), false);

    // Reset playback state
    globalTime_ = 0.0f;
    currentSlideIndex_ = 0;
    paused_ = false;

    // Enter first slide
    if (!slides_.empty() && slides_[0]) {
        enterSlide(0);
    }

    return true;
}

bool ShowcasePlayer::reload() {
    if (configPath_.empty()) {
        return false;
    }
    return load(configPath_);
}

void ShowcasePlayer::render(SkCanvas* canvas) {
    if (slides_.empty()) {
        // No slides loaded - draw placeholder
        SkPaint paint;
        paint.setColor(0xFF1a1a2e);
        canvas->drawRect(SkRect::MakeWH(
            static_cast<float>(window_->pixelWidth()),
            static_cast<float>(window_->pixelHeight())), paint);
        return;
    }

    // Advance time
    if (!paused_) {
        globalTime_ += 1.0f / 60.0f;  // Assume 60 FPS

        // Handle looping
        float totalDuration = config_.totalDuration();
        if (config_.loop && globalTime_ >= totalDuration) {
            globalTime_ = std::fmod(globalTime_, totalDuration);
        }
    }

    // Update slide lifecycle
    updateCurrentSlide();

    float width = static_cast<float>(window_->pixelWidth());
    float height = static_cast<float>(window_->pixelHeight());

    // Get active slides for rendering
    auto activeIndices = getActiveSlidesAtTime(globalTime_);

    // Render active slides with their alpha values
    for (size_t idx : activeIndices) {
        if (idx < slides_.size() && slides_[idx]) {
            float localTime = globalTime_ - config_.getSlideStartTime(idx);
            float alpha = calculateSlideAlpha(idx, globalTime_);
            slides_[idx]->render(canvas, localTime, alpha, width, height);
        }
    }
}

bool ShowcasePlayer::onEvent(const Event& event) {
    // Handle keyboard navigation
    if (event.type == Event::Type::KeyDown) {
        switch (event.key.keycode) {
            case SDLK_SPACE:
                togglePause();
                return true;

            case SDLK_RIGHT:
            case SDLK_DOWN:
            case SDLK_PAGEDOWN:
                nextSlide();
                return true;

            case SDLK_LEFT:
            case SDLK_UP:
            case SDLK_PAGEUP:
                previousSlide();
                return true;

            case SDLK_HOME:
                goToSlide(0);
                return true;

            case SDLK_END:
                if (!slides_.empty()) {
                    goToSlide(slides_.size() - 1);
                }
                return true;

            case 'r':
            case 'R':
                // Ctrl+R or Cmd+R to reload
                if (!!(event.key.mod & KeyMod::Ctrl) || !!(event.key.mod & KeyMod::Gui)) {
                    std::printf("Reloading showcase...\n");
                    reload();
                    return true;
                }
                break;

            default:
                break;
        }
    }

    // Forward to current slide
    if (currentSlideIndex_ < slides_.size() && slides_[currentSlideIndex_]) {
        return slides_[currentSlideIndex_]->onEvent(event);
    }

    return false;
}

void ShowcasePlayer::nextSlide() {
    if (slides_.empty()) return;

    size_t nextIndex = currentSlideIndex_ + 1;
    if (nextIndex >= slides_.size()) {
        if (config_.loop) {
            nextIndex = 0;
        } else {
            return;
        }
    }
    goToSlide(nextIndex);
}

void ShowcasePlayer::previousSlide() {
    if (slides_.empty()) return;

    size_t prevIndex;
    if (currentSlideIndex_ == 0) {
        if (config_.loop) {
            prevIndex = slides_.size() - 1;
        } else {
            return;
        }
    } else {
        prevIndex = currentSlideIndex_ - 1;
    }
    goToSlide(prevIndex);
}

void ShowcasePlayer::goToSlide(size_t index) {
    if (index >= slides_.size()) return;

    // Calculate the start time for the target slide
    float startTime = config_.getSlideStartTime(index);
    setTime(startTime);
}

void ShowcasePlayer::pause() {
    paused_ = true;
}

void ShowcasePlayer::resume() {
    paused_ = false;
}

void ShowcasePlayer::togglePause() {
    paused_ = !paused_;
}

void ShowcasePlayer::setTime(float time) {
    globalTime_ = std::max(0.0f, time);
    updateCurrentSlide();
}

float ShowcasePlayer::calculateSlideAlpha(size_t slideIndex, float time) const {
    if (slideIndex >= config_.slides.size()) {
        return 0.0f;
    }

    const auto& slideConfig = config_.slides[slideIndex];
    float startTime = config_.getSlideStartTime(slideIndex);
    float endTime = startTime + slideConfig.duration;
    float fadeTime = slideConfig.transitionDuration;

    // Before slide starts (fade in region)
    if (time < startTime) {
        float fadeStart = startTime - fadeTime;
        if (time < fadeStart) {
            return 0.0f;
        }
        return (time - fadeStart) / fadeTime;
    }

    // After slide ends (fade out region)
    if (time > endTime - fadeTime) {
        if (time >= endTime) {
            return 0.0f;
        }
        return 1.0f - (time - (endTime - fadeTime)) / fadeTime;
    }

    // Fully visible
    return 1.0f;
}

std::vector<size_t> ShowcasePlayer::getActiveSlidesAtTime(float time) const {
    std::vector<size_t> active;

    for (size_t i = 0; i < config_.slides.size(); ++i) {
        const auto& slideConfig = config_.slides[i];
        float startTime = config_.getSlideStartTime(i);
        float endTime = startTime + slideConfig.duration;
        float fadeTime = slideConfig.transitionDuration;

        // Slide is visible if within [startTime - fadeTime, endTime]
        if (time >= startTime - fadeTime && time <= endTime) {
            active.push_back(i);
        }
    }

    return active;
}

void ShowcasePlayer::updateCurrentSlide() {
    // Find which slide should be "current" based on time
    size_t newIndex = 0;
    float accumulated = 0.0f;

    for (size_t i = 0; i < config_.slides.size(); ++i) {
        float duration = config_.slides[i].duration;
        if (globalTime_ < accumulated + duration) {
            newIndex = i;
            break;
        }
        accumulated += duration;
        newIndex = i;
    }

    // Handle enter/exit for active slides
    auto activeIndices = getActiveSlidesAtTime(globalTime_);

    // Enter slides that became active
    for (size_t idx : activeIndices) {
        if (idx < activeSlides_.size() && !activeSlides_[idx]) {
            enterSlide(idx);
        }
    }

    // Exit slides that became inactive
    for (size_t i = 0; i < activeSlides_.size(); ++i) {
        if (activeSlides_[i]) {
            bool stillActive = std::find(activeIndices.begin(), activeIndices.end(), i)
                               != activeIndices.end();
            if (!stillActive) {
                exitSlide(i);
            }
        }
    }

    currentSlideIndex_ = newIndex;
}

void ShowcasePlayer::enterSlide(size_t index) {
    if (index >= slides_.size()) return;

    if (index >= activeSlides_.size()) {
        activeSlides_.resize(index + 1, false);
    }

    if (!activeSlides_[index] && slides_[index]) {
        slides_[index]->onEnter(globalTime_);
        activeSlides_[index] = true;
        std::printf("Entered slide: %s\n", config_.slides[index].id.c_str());
    }
}

void ShowcasePlayer::exitSlide(size_t index) {
    if (index >= activeSlides_.size()) return;

    if (activeSlides_[index] && slides_[index]) {
        slides_[index]->onExit();
        activeSlides_[index] = false;
        std::printf("Exited slide: %s\n", config_.slides[index].id.c_str());
    }
}

}  // namespace mgfx
