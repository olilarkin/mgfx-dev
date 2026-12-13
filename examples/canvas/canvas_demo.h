#pragma once

#include <mgfx/mgfx.h>

class SkCanvas;

class CanvasDemo {
public:
    explicit CanvasDemo(mgfx::Context& ctx);
    ~CanvasDemo();

    CanvasDemo(const CanvasDemo&) = delete;
    CanvasDemo& operator=(const CanvasDemo&) = delete;

    void onRender(SkCanvas* canvas);
    void onEvent(const mgfx::Event& event);
    bool shouldClose() const { return shouldClose_; }

private:
    void loadResources();

    mgfx::Window* window_;
    float displayScale_ = 1.0f;

#ifdef MGFX_HAS_GRAPHITE
    mgfx::ResourceManager resources_;

    // UI assets (with HiDPI support)
    mgfx::ScaledImage knobFilmstrip_;
    mgfx::ScaledImage knobRotate_;
    mgfx::ScaledImage buttonFilmstrip_;
    mgfx::ScaledImage sliderTrack_;
    mgfx::ScaledImage sliderHandle_;
    mgfx::ScaledImage switchImg_;
#endif

#if defined(MGFX_HAS_SVG) && defined(MGFX_HAS_GRAPHITE)
    // SVG assets (resolution-independent)
    mgfx::SVGDocument svgKnob_;
    mgfx::SVGDocument svgSliderTrack_;
    mgfx::SVGDocument svgSliderHandle_;
#endif

    bool shouldClose_ = false;
    bool resourcesLoaded_ = false;
    float animationTime_ = 0.0f;
    float knobValue_ = 0.5f;
    float sliderValue_ = 0.5f;
    bool switchState_ = false;
};
