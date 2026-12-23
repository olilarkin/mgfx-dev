#pragma once

#include <mgfx/mgfx.h>
#include <mgfx/mgfx_widget.h>
#include <mgfx/mgfx_widget_context.h>
#include <mgfx/mgfx_controls.h>
#include <mgfx/mgfx_controls_vector.h>
#include "include/core/SkImage.h"
#include <functional>

namespace mgfx {
class Canvas2D;
}

/// Widget system demo - shows knobs, sliders, buttons, and switches.
class WidgetDemo {
public:
    explicit WidgetDemo(mgfx::Context& ctx);
    ~WidgetDemo();

    // Non-copyable
    WidgetDemo(const WidgetDemo&) = delete;
    WidgetDemo& operator=(const WidgetDemo&) = delete;

    // Access widget context for --list-widgets and widget screenshots
    mgfx::WidgetContext* widgetContext() { return widgetContext_.get(); }

    // Get the Skia render callback (so main can wrap it)
    using SkiaCallback = std::function<void(SkCanvas*)>;
    SkiaCallback getSkiaCallback() { return skiaCallback_; }

private:
    void onRender(SkCanvas* canvas);
    void onEvent(const mgfx::Event& event);
    void createWidgets();
    void relayout();  // Recalculate widget positions on resize

    mgfx::Modifiers modifiers_;
    mgfx::Window* window_;
    std::unique_ptr<mgfx::WidgetContext> widgetContext_;
    SkiaCallback skiaCallback_;  // Stored callback for external wrapping

    // Control values (displayed in UI)
    double gainValue_ = 0.75;
    double panValue_ = 0.5;
    double reverbValue_ = 0.3;
    double delayValue_ = 0.4;
    bool muteEnabled_ = false;
    bool soloEnabled_ = false;
    int channelMode_ = 0;  // 0=Stereo, 1=Mono, 2=Mid-Side

    // Widget pointers for value display
    mgfx::VectorKnob* gainKnob_ = nullptr;
    mgfx::VectorKnob* panKnob_ = nullptr;
    mgfx::VectorSlider* reverbSlider_ = nullptr;
    mgfx::VectorSlider* delaySlider_ = nullptr;
    mgfx::VectorButton* muteButton_ = nullptr;
    mgfx::VectorButton* soloButton_ = nullptr;
    mgfx::VectorSwitch* channelSwitch_ = nullptr;

    // Scroll container demo
    mgfx::ScrollContainer* scrollContainer_ = nullptr;
    sk_sp<SkImage> patternImage_;  // Test pattern for scroll demo
};
