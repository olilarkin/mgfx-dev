#pragma once

#include "mgfx.h"
#include "mgfx_widget.h"
#include "mgfx_widget_context.h"
#include "mgfx_controls.h"
#include "mgfx_controls_vector.h"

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

private:
    void onRender(SkCanvas* canvas);
    void onEvent(const mgfx::Event& event);
    void createWidgets();

    mgfx::Window* window_;
    std::unique_ptr<mgfx::WidgetContext> widgetContext_;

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
};
