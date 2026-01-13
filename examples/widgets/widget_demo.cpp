#include "widget_demo.h"
#include "mgfx_canvas.h"
#include "mgfx_theme.h"

#include "include/core/SkCanvas.h"
#include <SDL3/SDL_keycode.h>
#include <iostream>

WidgetDemo::WidgetDemo(mgfx::Context& ctx)
    : window_(ctx.windows()[0]) {

#ifdef MGFX_HAS_GRAPHITE
    // Create widget context
    widgetContext_ = std::make_unique<mgfx::WidgetContext>(window_);

    // Create the widget tree
    createWidgets();

    // Set up Skia render callback and store it for external wrapping
    skiaCallback_ = [this](SkCanvas* canvas) {
        onRender(canvas);
    };
    window_->setSkiaRenderCallback(skiaCallback_);
#endif

    // Set up event callback
    window_->setEventCallback([this](const mgfx::Event& event) {
        onEvent(event);
    });
}

WidgetDemo::~WidgetDemo() = default;

void WidgetDemo::createWidgets() {
    auto* root = widgetContext_->root();

    // Get window bounds
    float w = static_cast<float>(window_->width());
    float h = static_cast<float>(window_->height());

    // Layout constants
    const float margin = 40.0f;
    const float titleHeight = 60.0f;
    const float knobSize = 90.0f;
    const float sliderWidth = 28.0f;
    const float sliderHeight = 160.0f;
    const float buttonWidth = 100.0f;
    const float buttonHeight = 38.0f;
    const float spacing = 50.0f;
    const float labelSpace = 28.0f;  // Space for labels above/below controls
    const float scrollKnobSize = 60.0f;  // Size of knobs in scroll container

    // Calculate vertical layout zones
    float controlsTopY = titleHeight + labelSpace;  // Top of controls (after title + label space)
    float controlsHeight = sliderHeight;  // Sliders are tallest
    float controlsBottomY = controlsTopY + controlsHeight + labelSpace;  // Bottom including value labels

    float buttonRowY = h - margin - buttonHeight - labelSpace;  // Button row (with space for labels)

    // Scroll panel sized to fit knobs plus scrollbar
    float scrollHeight = scrollKnobSize + 24.0f;  // Knob size + padding + scrollbar
    float scrollY = controlsBottomY + 15.0f;  // Position below controls

    // Knobs: left side, vertically centered in controls area
    float knobRowCenterX = w * 0.3f;
    float knobY = controlsTopY + (controlsHeight - knobSize) / 2.0f;

    mgfx::Rect knob1Bounds(knobRowCenterX - knobSize - spacing/2, knobY,
                           knobRowCenterX - spacing/2, knobY + knobSize);
    mgfx::Rect knob2Bounds(knobRowCenterX + spacing/2, knobY,
                           knobRowCenterX + spacing/2 + knobSize, knobY + knobSize);

    // Sliders: right side, full height of controls area
    float sliderRowCenterX = w * 0.75f;
    mgfx::Rect slider1Bounds(sliderRowCenterX - sliderWidth - spacing, controlsTopY,
                             sliderRowCenterX - spacing, controlsTopY + sliderHeight);
    mgfx::Rect slider2Bounds(sliderRowCenterX + spacing, controlsTopY,
                             sliderRowCenterX + spacing + sliderWidth, controlsTopY + sliderHeight);

    // Buttons: bottom row, evenly spaced
    float buttonSpacing = (w - 2*margin) / 3.0f;

    mgfx::Rect btn1Bounds(margin + buttonSpacing*0.5f - buttonWidth/2, buttonRowY,
                          margin + buttonSpacing*0.5f + buttonWidth/2, buttonRowY + buttonHeight);
    mgfx::Rect btn2Bounds(margin + buttonSpacing*1.5f - buttonWidth/2, buttonRowY,
                          margin + buttonSpacing*1.5f + buttonWidth/2, buttonRowY + buttonHeight);
    mgfx::Rect switchBounds(margin + buttonSpacing*2.5f - buttonWidth/2, buttonRowY,
                            margin + buttonSpacing*2.5f + buttonWidth/2, buttonRowY + buttonHeight);

    // Create VectorKnobs with custom styles
    mgfx::VectorStyle knobStyle;
    knobStyle.fgColor = 0xFF2ECC71;  // Green
    knobStyle.bgColor = 0xFF2C3E50;
    knobStyle.roundness = 1.0f;

    gainKnob_ = root->createChild<mgfx::VectorKnob>(knob1Bounds);
    gainKnob_->setStyle(knobStyle);
    gainKnob_->setValue(gainValue_);
    gainKnob_->setName("gain-knob");
    gainKnob_->setTag(1);
    gainKnob_->setActionFunc([this](mgfx::Widget* w) {
        gainValue_ = static_cast<mgfx::VectorKnob*>(w)->value();
        std::cout << "Gain: " << gainValue_ << "\n";
    });

    knobStyle.fgColor = 0xFF3498DB;  // Blue
    panKnob_ = root->createChild<mgfx::VectorKnob>(knob2Bounds);
    panKnob_->setStyle(knobStyle);
    panKnob_->setValue(panValue_);
    panKnob_->setName("pan-knob");
    panKnob_->setTag(2);
    panKnob_->setActionFunc([this](mgfx::Widget* w) {
        panValue_ = static_cast<mgfx::VectorKnob*>(w)->value();
        std::cout << "Pan: " << panValue_ << "\n";
    });

    // Create VectorSliders
    mgfx::VectorStyle sliderStyle;
    sliderStyle.fgColor = 0xFFE74C3C;  // Red
    sliderStyle.bgColor = 0xFF2C3E50;
    sliderStyle.roundness = 0.5f;

    reverbSlider_ = root->createChild<mgfx::VectorSlider>(slider1Bounds);
    reverbSlider_->setStyle(sliderStyle);
    reverbSlider_->setValue(reverbValue_);
    reverbSlider_->setName("reverb-slider");
    reverbSlider_->setTag(3);
    reverbSlider_->setActionFunc([this](mgfx::Widget* w) {
        reverbValue_ = static_cast<mgfx::VectorSlider*>(w)->value();
        std::cout << "Reverb: " << reverbValue_ << "\n";
    });

    sliderStyle.fgColor = 0xFF9B59B6;  // Purple
    delaySlider_ = root->createChild<mgfx::VectorSlider>(slider2Bounds);
    delaySlider_->setStyle(sliderStyle);
    delaySlider_->setValue(delayValue_);
    delaySlider_->setName("delay-slider");
    delaySlider_->setTag(4);
    delaySlider_->setActionFunc([this](mgfx::Widget* w) {
        delayValue_ = static_cast<mgfx::VectorSlider*>(w)->value();
        std::cout << "Delay: " << delayValue_ << "\n";
    });

    // Create VectorButtons
    mgfx::VectorStyle buttonStyle;
    buttonStyle.fgColor = 0xFFE74C3C;  // Red for mute
    buttonStyle.bgColor = 0xFF34495E;
    buttonStyle.roundness = 0.2f;

    muteButton_ = root->createChild<mgfx::VectorButton>(btn1Bounds);
    muteButton_->setStyle(buttonStyle);
    muteButton_->setName("mute-button");
    muteButton_->setTag(5);
    muteButton_->setActionFunc([this](mgfx::Widget*) {
        muteEnabled_ = !muteEnabled_;
        std::cout << "Mute: " << (muteEnabled_ ? "ON" : "OFF") << "\n";
    });

    buttonStyle.fgColor = 0xFFF1C40F;  // Yellow for solo
    soloButton_ = root->createChild<mgfx::VectorButton>(btn2Bounds);
    soloButton_->setStyle(buttonStyle);
    soloButton_->setName("solo-button");
    soloButton_->setTag(6);
    soloButton_->setActionFunc([this](mgfx::Widget*) {
        soloEnabled_ = !soloEnabled_;
        std::cout << "Solo: " << (soloEnabled_ ? "ON" : "OFF") << "\n";
    });

    // Create VectorSwitch (3-state for channel mode)
    mgfx::VectorStyle switchStyle;
    switchStyle.fgColor = 0xFF1ABC9C;  // Teal
    switchStyle.bgColor = 0xFF34495E;
    switchStyle.roundness = 0.3f;

    channelSwitch_ = root->createChild<mgfx::VectorSwitch>(switchBounds, mgfx::ParameterWidget::kNoParameter, 3);
    channelSwitch_->setStyle(switchStyle);
    channelSwitch_->setName("channel-switch");
    channelSwitch_->setTag(7);
    channelSwitch_->setActionFunc([this](mgfx::Widget* w) {
        channelMode_ = static_cast<mgfx::VectorSwitch*>(w)->selectedState();
        const char* modes[] = {"Stereo", "Mono", "Mid-Side"};
        std::cout << "Channel Mode: " << modes[channelMode_] << "\n";
    });

    // ─────────────────────────────────────────────────────────────────────────
    // ScrollContainer Demo - a scrollable panel with multiple knobs
    // ─────────────────────────────────────────────────────────────────────────

    // Scroll container positioned in the calculated zone between controls and buttons
    float scrollX = margin;
    float scrollWidth = w - 2 * margin;

    mgfx::Rect scrollBounds(scrollX, scrollY, scrollX + scrollWidth, scrollY + scrollHeight);
    scrollContainer_ = root->createChild<mgfx::ScrollContainer>(scrollBounds);
    scrollContainer_->setName("scroll-container");
    scrollContainer_->setTag(100);

    // Create a row of knobs inside the scroll container (more than fit in viewport)
    const int numScrollKnobs = 12;
    const float scrollKnobSpacing = 15.0f;
    float contentWidth = numScrollKnobs * (scrollKnobSize + scrollKnobSpacing) + scrollKnobSpacing;

    // Set content size for scroll bounds
    scrollContainer_->setContentSize(contentWidth, scrollHeight);

    // Color palette for the knobs
    uint32_t colors[] = {
        0xFFE74C3C,  // Red
        0xFFE67E22,  // Orange
        0xFFF1C40F,  // Yellow
        0xFF2ECC71,  // Green
        0xFF1ABC9C,  // Teal
        0xFF3498DB,  // Blue
        0xFF9B59B6,  // Purple
        0xFFE91E63,  // Pink
        0xFF00BCD4,  // Cyan
        0xFF8BC34A,  // Light Green
        0xFFFF5722,  // Deep Orange
        0xFF673AB7,  // Deep Purple
    };

    mgfx::VectorStyle scrollKnobStyle;
    scrollKnobStyle.bgColor = 0xFF2C3E50;
    scrollKnobStyle.roundness = 1.0f;

    for (int i = 0; i < numScrollKnobs; ++i) {
        float kx = scrollKnobSpacing + i * (scrollKnobSize + scrollKnobSpacing);
        float ky = (scrollHeight - scrollKnobSize) / 2.0f;  // Center vertically

        mgfx::Rect knobBounds(kx, ky, kx + scrollKnobSize, ky + scrollKnobSize);
        auto* knob = scrollContainer_->createChild<mgfx::VectorKnob>(knobBounds);

        scrollKnobStyle.fgColor = colors[i % 12];
        knob->setStyle(scrollKnobStyle);
        knob->setValue(static_cast<double>(i) / (numScrollKnobs - 1));  // Spread values
        knob->setTag(200 + i);

        int knobIndex = i;
        knob->setActionFunc([knobIndex](mgfx::Widget* w) {
            auto* k = static_cast<mgfx::VectorKnob*>(w);
            std::cout << "Scroll Knob " << (knobIndex + 1) << ": " << k->value() << "\n";
        });

        scrollKnobs_.push_back(knob);
    }

#ifndef NDEBUG
    std::cout << "Widget demo initialized!\n";
    std::cout << "  - Use mouse to drag knobs/sliders\n";
    std::cout << "  - Click buttons to toggle\n";
    std::cout << "  - Click switch to cycle modes\n";
    std::cout << "  - Tab to change focus\n";
    std::cout << "  - Arrow keys to adjust focused control\n";
    std::cout << "  - Scroll wheel over scroll panel to scroll\n";

    // Debug: Print widget bounds
    auto printBounds = [](const char* name, mgfx::Widget* w) {
        auto b = w->bounds();
        std::cout << name << " bounds: " << b.left << "," << b.top << " - " << b.right << "," << b.bottom << "\n";
    };
    printBounds("Gain knob", gainKnob_);
    printBounds("Pan knob", panKnob_);
    printBounds("Mute button", muteButton_);
#endif
}

void WidgetDemo::onRender(SkCanvas* skCanvas) {
    // Apply display scale for HiDPI support
    float scale = window_->displayScale();
    skCanvas->save();
    skCanvas->scale(scale, scale);

    mgfx::Canvas2D ctx(skCanvas);

    // Use logical dimensions (matching widget layout)
    float w = static_cast<float>(window_->width());
    float h = static_cast<float>(window_->height());

    // Clear with dark background
    ctx.setFillStyle(mgfx::theme::background());
    ctx.fillRect(0, 0, w, h);

    // Draw title
    ctx.setFillStyle(mgfx::theme::text());
    ctx.setFont("bold 20px sans-serif");
    ctx.setTextAlign(mgfx::TextAlign::Left);
    ctx.fillText("MGFX Widget Demo", 30, 38);

    // Helper to get center X of widget bounds
    auto centerX = [](mgfx::Widget* widget) {
        auto b = widget->bounds();
        return (b.left + b.right) / 2.0f;
    };

    ctx.setTextAlign(mgfx::TextAlign::Center);

    // Knob labels (above) and values (below)
    ctx.setFont("12px sans-serif");
    ctx.setFillStyle(mgfx::theme::textDim());
    float knobLabelY = gainKnob_->bounds().top - 8;
    ctx.fillText("GAIN", centerX(gainKnob_), knobLabelY);
    ctx.fillText("PAN", centerX(panKnob_), knobLabelY);

    ctx.setFont("13px monospace");
    ctx.setFillStyle(0xFFCCCCCC);
    char buf[64];
    float knobValueY = gainKnob_->bounds().bottom + 16;
    snprintf(buf, sizeof(buf), "%.0f%%", gainValue_ * 100);
    ctx.fillText(buf, centerX(gainKnob_), knobValueY);
    snprintf(buf, sizeof(buf), "%.0f%%", panValue_ * 100);
    ctx.fillText(buf, centerX(panKnob_), knobValueY);

    // Slider labels and values
    ctx.setFont("12px sans-serif");
    ctx.setFillStyle(0xFF666666);
    float sliderLabelY = reverbSlider_->bounds().top - 8;
    ctx.fillText("REVERB", centerX(reverbSlider_), sliderLabelY);
    ctx.fillText("DELAY", centerX(delaySlider_), sliderLabelY);

    ctx.setFont("13px monospace");
    ctx.setFillStyle(0xFFCCCCCC);
    float sliderValueY = reverbSlider_->bounds().bottom + 16;
    snprintf(buf, sizeof(buf), "%.0f%%", reverbValue_ * 100);
    ctx.fillText(buf, centerX(reverbSlider_), sliderValueY);
    snprintf(buf, sizeof(buf), "%.0f%%", delayValue_ * 100);
    ctx.fillText(buf, centerX(delaySlider_), sliderValueY);

    // Button/switch labels and state
    ctx.setFont("12px sans-serif");
    ctx.setFillStyle(0xFF666666);
    float buttonLabelY = muteButton_->bounds().top - 8;
    ctx.fillText("MUTE", centerX(muteButton_), buttonLabelY);
    ctx.fillText("SOLO", centerX(soloButton_), buttonLabelY);
    ctx.fillText("MODE", centerX(channelSwitch_), buttonLabelY);

    // State indicators below buttons
    ctx.setFont("11px monospace");
    float stateY = muteButton_->bounds().bottom + 14;
    if (muteEnabled_) {
        ctx.setFillStyle(0xFFE74C3C);
        ctx.fillText("ON", centerX(muteButton_), stateY);
    } else {
        ctx.setFillStyle(0xFF444444);
        ctx.fillText("OFF", centerX(muteButton_), stateY);
    }
    if (soloEnabled_) {
        ctx.setFillStyle(0xFFF1C40F);
        ctx.fillText("ON", centerX(soloButton_), stateY);
    } else {
        ctx.setFillStyle(0xFF444444);
        ctx.fillText("OFF", centerX(soloButton_), stateY);
    }
    const char* modes[] = {"Stereo", "Mono", "M/S"};
    ctx.setFillStyle(0xFFCCCCCC);
    ctx.fillText(modes[channelMode_], centerX(channelSwitch_), stateY);

    // Scroll container label
    if (scrollContainer_) {
        ctx.setFont("12px sans-serif");
        ctx.setFillStyle(0xFF666666);
        ctx.setTextAlign(mgfx::TextAlign::Left);
        ctx.fillText("SCROLL PANEL (use mouse wheel)", scrollContainer_->bounds().left, scrollContainer_->bounds().top - 8);
    }

    // Draw all widgets
    if (widgetContext_) {
        widgetContext_->drawAll(ctx);
    }

    // Restore canvas state (undo scale)
    skCanvas->restore();
}

// Helper to convert SDL keycodes to WidgetKey
namespace {
mgfx::WidgetKey sdlToWidgetKey(int32_t keycode) {
    switch (keycode) {
        case SDLK_TAB: return mgfx::WidgetKey::Tab;
        case SDLK_RETURN: return mgfx::WidgetKey::Enter;
        case SDLK_SPACE: return mgfx::WidgetKey::Space;
        case SDLK_ESCAPE: return mgfx::WidgetKey::Escape;
        case SDLK_UP: return mgfx::WidgetKey::Up;
        case SDLK_DOWN: return mgfx::WidgetKey::Down;
        case SDLK_LEFT: return mgfx::WidgetKey::Left;
        case SDLK_RIGHT: return mgfx::WidgetKey::Right;
        case SDLK_HOME: return mgfx::WidgetKey::Home;
        case SDLK_END: return mgfx::WidgetKey::End;
        case SDLK_PAGEUP: return mgfx::WidgetKey::PageUp;
        case SDLK_PAGEDOWN: return mgfx::WidgetKey::PageDown;
        default: return mgfx::WidgetKey::Unknown;
    }
}
} // namespace

void WidgetDemo::onEvent(const mgfx::Event& event) {
    if (!widgetContext_) return;

    // Convert MGFX events to widget events
    switch (event.type) {
        case mgfx::Event::Type::MouseMotion: {
            mgfx::Modifiers mods;  // Empty - motion event lacks mod field
            widgetContext_->dispatchMouseMove(event.motion.x, event.motion.y, mods);
            break;
        }
        case mgfx::Event::Type::MouseButtonDown: {
            mgfx::Modifiers mods;
            mods.shift = (event.key.mod & mgfx::KeyMod::Shift) != mgfx::KeyMod::None;
            mods.ctrl = (event.key.mod & mgfx::KeyMod::Ctrl) != mgfx::KeyMod::None;
            mods.alt = (event.key.mod & mgfx::KeyMod::Alt) != mgfx::KeyMod::None;
            mods.gui = (event.key.mod & mgfx::KeyMod::Gui) != mgfx::KeyMod::None;
            widgetContext_->dispatchMouseDown(
                event.button.x, event.button.y,
                static_cast<mgfx::MouseButton>(1 << (event.button.button - 1)), mods
            );
            break;
        }
        case mgfx::Event::Type::MouseButtonUp: {
            mgfx::Modifiers mods;
            mods.shift = (event.key.mod & mgfx::KeyMod::Shift) != mgfx::KeyMod::None;
            mods.ctrl = (event.key.mod & mgfx::KeyMod::Ctrl) != mgfx::KeyMod::None;
            mods.alt = (event.key.mod & mgfx::KeyMod::Alt) != mgfx::KeyMod::None;
            mods.gui = (event.key.mod & mgfx::KeyMod::Gui) != mgfx::KeyMod::None;
            widgetContext_->dispatchMouseUp(
                event.button.x, event.button.y,
                static_cast<mgfx::MouseButton>(1 << (event.button.button - 1)), mods
            );
            break;
        }
        case mgfx::Event::Type::KeyDown: {
            mgfx::Modifiers mods;
            mods.shift = (event.key.mod & mgfx::KeyMod::Shift) != mgfx::KeyMod::None;
            mods.ctrl = (event.key.mod & mgfx::KeyMod::Ctrl) != mgfx::KeyMod::None;
            mods.alt = (event.key.mod & mgfx::KeyMod::Alt) != mgfx::KeyMod::None;
            mods.gui = (event.key.mod & mgfx::KeyMod::Gui) != mgfx::KeyMod::None;
            widgetContext_->dispatchKeyDown(sdlToWidgetKey(event.key.keycode), mods);
            break;
        }
        case mgfx::Event::Type::KeyUp: {
            mgfx::Modifiers mods;
            mods.shift = (event.key.mod & mgfx::KeyMod::Shift) != mgfx::KeyMod::None;
            mods.ctrl = (event.key.mod & mgfx::KeyMod::Ctrl) != mgfx::KeyMod::None;
            mods.alt = (event.key.mod & mgfx::KeyMod::Alt) != mgfx::KeyMod::None;
            mods.gui = (event.key.mod & mgfx::KeyMod::Gui) != mgfx::KeyMod::None;
            widgetContext_->dispatchKeyUp(sdlToWidgetKey(event.key.keycode), mods);
            break;
        }
        case mgfx::Event::Type::MouseWheel: {
            mgfx::Modifiers mods;
            widgetContext_->dispatchMouseWheel(
                event.wheel.mouseX, event.wheel.mouseY,
                event.wheel.x, event.wheel.y,
                mods
            );
            break;
        }
        default:
            break;
    }
}
