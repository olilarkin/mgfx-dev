#include "widget_demo.h"
#include "mgfx_canvas.h"

#include <iostream>

WidgetDemo::WidgetDemo(mgfx::Context& ctx)
    : window_(ctx.windows()[0]) {

#ifdef MGFX_HAS_GRAPHITE
    // Create widget context
    widgetContext_ = std::make_unique<mgfx::WidgetContext>(window_);

    // Create the widget tree
    createWidgets();

    // Set up Skia render callback
    window_->setSkiaRenderCallback([this](SkCanvas* canvas) {
        onRender(canvas);
    });
#endif

    // Set up event callback
    window_->setEventCallback([this](const mgfx::Event& event) {
        onEvent(event);
    });
}

WidgetDemo::~WidgetDemo() = default;

void WidgetDemo::createWidgets() {
    auto* root = widgetContext_->root();

    // Get window bounds and create layout
    float w = static_cast<float>(window_->width());
    float h = static_cast<float>(window_->height());
    mgfx::Rect windowRect(0, 0, w, h);

    // Main content area with padding
    mgfx::Rect content = windowRect.padded(40);

    // Create header area (80px from top) - header space reserved for title
    mgfx::Rect controls = content.padded(0, 80, 0, 0);  // Remove header space

    // Divide into left/right sections
    mgfx::Rect leftSection = controls.fracHorizontal(0.5f);
    mgfx::Rect rightSection = controls.fracHorizontal(0.5f, true);

    // Create knob row (2 knobs in left section)
    mgfx::Rect knobRow = leftSection.fromTop(120);
    mgfx::Rect knob1Bounds = knobRow.subHorizontal(2, 0).padded(20);
    mgfx::Rect knob2Bounds = knobRow.subHorizontal(2, 1).padded(20);

    // Create sliders (2 vertical sliders in right section)
    mgfx::Rect sliderRow = rightSection.fromTop(180);
    mgfx::Rect slider1Bounds = sliderRow.subHorizontal(2, 0).padded(30, 10, 30, 10);
    mgfx::Rect slider2Bounds = sliderRow.subHorizontal(2, 1).padded(30, 10, 30, 10);

    // Create button row (at bottom)
    mgfx::Rect buttonRow = controls.padded(0, 200, 0, 0).fromTop(50);
    mgfx::Rect btn1Bounds = buttonRow.subHorizontal(3, 0).padded(20, 5, 20, 5);
    mgfx::Rect btn2Bounds = buttonRow.subHorizontal(3, 1).padded(20, 5, 20, 5);
    mgfx::Rect switchBounds = buttonRow.subHorizontal(3, 2).padded(20, 5, 20, 5);

    // Create VectorKnobs with custom styles
    mgfx::VectorStyle knobStyle;
    knobStyle.fgColor = 0xFF2ECC71;  // Green
    knobStyle.bgColor = 0xFF2C3E50;
    knobStyle.roundness = 1.0f;

    gainKnob_ = root->createChild<mgfx::VectorKnob>(knob1Bounds);
    gainKnob_->setStyle(knobStyle);
    gainKnob_->setValue(gainValue_);
    gainKnob_->setActionFunc([this](mgfx::Widget* w) {
        gainValue_ = static_cast<mgfx::VectorKnob*>(w)->value();
        std::cout << "Gain: " << gainValue_ << "\n";
    });

    knobStyle.fgColor = 0xFF3498DB;  // Blue
    panKnob_ = root->createChild<mgfx::VectorKnob>(knob2Bounds);
    panKnob_->setStyle(knobStyle);
    panKnob_->setValue(panValue_);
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
    reverbSlider_->setActionFunc([this](mgfx::Widget* w) {
        reverbValue_ = static_cast<mgfx::VectorSlider*>(w)->value();
        std::cout << "Reverb: " << reverbValue_ << "\n";
    });

    sliderStyle.fgColor = 0xFF9B59B6;  // Purple
    delaySlider_ = root->createChild<mgfx::VectorSlider>(slider2Bounds);
    delaySlider_->setStyle(sliderStyle);
    delaySlider_->setValue(delayValue_);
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
    muteButton_->setActionFunc([this](mgfx::Widget*) {
        muteEnabled_ = !muteEnabled_;
        std::cout << "Mute: " << (muteEnabled_ ? "ON" : "OFF") << "\n";
    });

    buttonStyle.fgColor = 0xFFF1C40F;  // Yellow for solo
    soloButton_ = root->createChild<mgfx::VectorButton>(btn2Bounds);
    soloButton_->setStyle(buttonStyle);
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
    channelSwitch_->setActionFunc([this](mgfx::Widget* w) {
        channelMode_ = static_cast<mgfx::VectorSwitch*>(w)->selectedState();
        const char* modes[] = {"Stereo", "Mono", "Mid-Side"};
        std::cout << "Channel Mode: " << modes[channelMode_] << "\n";
    });

    std::cout << "Widget demo initialized!\n";
    std::cout << "  - Use mouse to drag knobs/sliders\n";
    std::cout << "  - Click buttons to toggle\n";
    std::cout << "  - Click switch to cycle modes\n";
    std::cout << "  - Tab to change focus\n";
    std::cout << "  - Arrow keys to adjust focused control\n";
}

void WidgetDemo::onRender(SkCanvas* skCanvas) {
    mgfx::Canvas2D ctx(skCanvas);

    float w = static_cast<float>(ctx.width());
    float h = static_cast<float>(ctx.height());

    // Clear with dark background
    ctx.setFillStyle(0xFF1A1A2E);
    ctx.fillRect(0, 0, w, h);

    // Draw title
    ctx.setFillStyle(0xFFFFFFFF);
    ctx.setFont("bold 24px sans-serif");
    ctx.fillText("MGFX Widget Demo", 40, 50);

    // Draw section labels
    ctx.setFont("16px sans-serif");
    ctx.setFillStyle(0xFFAAAAAA);
    ctx.fillText("Gain", 100, 200);
    ctx.fillText("Pan", 250, 200);
    ctx.fillText("Reverb", 450, 260);
    ctx.fillText("Delay", 600, 260);

    // Draw button labels
    ctx.fillText("Mute", 100, 330);
    ctx.fillText("Solo", 270, 330);
    ctx.fillText("Mode", 440, 330);

    // Draw current values
    ctx.setFont("12px monospace");
    ctx.setFillStyle(0xFF888888);

    char buf[64];
    snprintf(buf, sizeof(buf), "%.0f%%", gainValue_ * 100);
    ctx.fillText(buf, 100, 215);
    snprintf(buf, sizeof(buf), "%.0f%%", panValue_ * 100);
    ctx.fillText(buf, 250, 215);
    snprintf(buf, sizeof(buf), "%.0f%%", reverbValue_ * 100);
    ctx.fillText(buf, 450, 275);
    snprintf(buf, sizeof(buf), "%.0f%%", delayValue_ * 100);
    ctx.fillText(buf, 600, 275);

    // Draw mode name
    const char* modes[] = {"Stereo", "Mono", "M/S"};
    ctx.fillText(modes[channelMode_], 440, 345);

    // Draw state indicators
    if (muteEnabled_) {
        ctx.setFillStyle(0xFFE74C3C);
        ctx.fillText("MUTED", 100, 345);
    }
    if (soloEnabled_) {
        ctx.setFillStyle(0xFFF1C40F);
        ctx.fillText("SOLO", 270, 345);
    }

    // Draw all widgets
    if (widgetContext_) {
        widgetContext_->drawAll(ctx);
    }
}

void WidgetDemo::onEvent(const mgfx::Event& event) {
    if (!widgetContext_) return;

    // Convert MGFX events to widget events
    switch (event.type) {
        case mgfx::Event::Type::MouseMotion: {
            // Widget context handles mouse tracking internally via dispatchMouseMove
            // For now just track for highlighting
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
            // TODO: Convert SDL keycode to WidgetKey properly
            widgetContext_->dispatchKeyDown(mgfx::WidgetKey::Unknown, mods);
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
