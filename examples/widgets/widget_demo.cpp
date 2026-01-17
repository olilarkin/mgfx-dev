#include "widget_demo.h"
#include "mgfx_canvas.h"
#include "mgfx_theme.h"
#include "mgfx_paragraph.h"

#include "include/core/SkCanvas.h"
#include "include/core/SkSurface.h"
#include <SDL3/SDL_keycode.h>
#include <iostream>
#include <cmath>

// ─────────────────────────────────────────────────────────────────────────────
// ImageWidget - Simple widget to display an SkImage
// ─────────────────────────────────────────────────────────────────────────────

class ImageWidget : public mgfx::Widget {
public:
    explicit ImageWidget(const mgfx::Rect& bounds) : Widget(bounds) {}

    void setImage(sk_sp<SkImage> image) {
        image_ = std::move(image);
        setDirty(false);
    }

    void draw(mgfx::Canvas2D& canvas) override {
        if (!image_) return;
        canvas.drawImage(image_.get(), bounds().left, bounds().top);
    }

    // Forward scroll events to parent (ScrollContainer)
    bool onMouseWheel(float x, float y, float dx, float dy, mgfx::Modifiers mods) override {
        if (parent()) {
            return parent()->onMouseWheel(x, y, dx, dy, mods);
        }
        return false;
    }

private:
    sk_sp<SkImage> image_;
};

// ─────────────────────────────────────────────────────────────────────────────
// Test Pattern Generator - Creates a colorful grid with emojis
// ─────────────────────────────────────────────────────────────────────────────

static sk_sp<SkImage> createTestPattern(int width, int height) {
    auto surface = SkSurfaces::Raster(SkImageInfo::MakeN32Premul(width, height));
    if (!surface) return nullptr;

    SkCanvas* canvas = surface->getCanvas();

    // Grid configuration
    const int cols = 8;
    const int rows = 6;
    const float cellW = static_cast<float>(width) / cols;
    const float cellH = static_cast<float>(height) / rows;

    // Emoji array for tiles
    const char* emojis[] = {
        "🎨", "🎵", "🎸", "🎹", "🎺", "🎻", "🥁", "🎤",
        "🌟", "⭐", "✨", "💫", "🌙", "☀️", "🌈", "🔥",
        "🎯", "🎲", "🎮", "🕹️", "🎰", "🎳", "🎾", "⚽",
        "🍎", "🍊", "🍋", "🍇", "🍓", "🍑", "🥝", "🍒",
        "💎", "💠", "🔷", "🔶", "❤️", "💜", "💙", "💚",
        "🚀", "✈️", "🛸", "🎈", "🎁", "🎀", "🎉", "🎊"
    };
    const int numEmojis = sizeof(emojis) / sizeof(emojis[0]);

    // Color palette - HSV to RGB conversion
    auto hsvToRgb = [](float h, float s, float v) -> SkColor {
        float c = v * s;
        float x = c * (1 - std::abs(std::fmod(h / 60.0f, 2.0f) - 1));
        float m = v - c;
        float r, g, b;
        if (h < 60) { r = c; g = x; b = 0; }
        else if (h < 120) { r = x; g = c; b = 0; }
        else if (h < 180) { r = 0; g = c; b = x; }
        else if (h < 240) { r = 0; g = x; b = c; }
        else if (h < 300) { r = x; g = 0; b = c; }
        else { r = c; g = 0; b = x; }
        return SkColorSetARGB(255,
            static_cast<int>((r + m) * 255),
            static_cast<int>((g + m) * 255),
            static_cast<int>((b + m) * 255));
    };

    SkPaint paint;
    SkPaint gridPaint;
    gridPaint.setColor(SkColorSetARGB(100, 255, 255, 255));
    gridPaint.setStyle(SkPaint::kStroke_Style);
    gridPaint.setStrokeWidth(2.0f);

    // Draw cells with gradient colors and emojis
    for (int row = 0; row < rows; ++row) {
        for (int col = 0; col < cols; ++col) {
            float x = col * cellW;
            float y = row * cellH;
            int idx = row * cols + col;

            // Calculate hue based on position for rainbow effect
            float hue = std::fmod((col * 45.0f + row * 30.0f), 360.0f);
            float saturation = 0.6f + (row % 2) * 0.15f;
            float value = 0.5f + (col % 2) * 0.1f;

            paint.setColor(hsvToRgb(hue, saturation, value));
            canvas->drawRect(SkRect::MakeXYWH(x, y, cellW, cellH), paint);

            // Draw emoji centered in cell using ParagraphBuilder
#ifdef MGFX_HAS_SKPARAGRAPH
            mgfx::ParagraphStyleConfig paraStyle;
            paraStyle.textAlign = mgfx::ParagraphAlign::Center;

            mgfx::ParagraphBuilder builder(paraStyle);
            mgfx::TextStyleSpan style;
            style.fontSize = std::min(cellW, cellH) * 0.5f;
            style.fontFamily = "Apple Color Emoji";  // macOS emoji font
            builder.pushStyle(style);
            builder.addText(emojis[idx % numEmojis]);

            auto paragraph = builder.build();
            paragraph->layout(cellW);

            // Center vertically
            float textHeight = paragraph->height();
            float textY = y + (cellH - textHeight) / 2.0f;
            paragraph->paint(canvas, x, textY);
#endif
        }
    }

    // Draw grid lines
    for (int col = 0; col <= cols; ++col) {
        float gx = col * cellW;
        canvas->drawLine(gx, 0, gx, static_cast<float>(height), gridPaint);
    }
    for (int row = 0; row <= rows; ++row) {
        float gy = row * cellH;
        canvas->drawLine(0, gy, static_cast<float>(width), gy, gridPaint);
    }

    return surface->makeImageSnapshot();
}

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

// Layout constants
namespace {
    constexpr float kMargin = 30.0f;
    constexpr float kTitleHeight = 50.0f;
    constexpr float kKnobSize = 80.0f;
    constexpr float kSliderWidth = 26.0f;
    constexpr float kSliderHeight = 120.0f;
    constexpr float kButtonWidth = 100.0f;
    constexpr float kButtonHeight = 36.0f;
    constexpr float kControlSpacing = 20.0f;
    constexpr float kLabelSpace = 24.0f;
    constexpr float kLeftColumnWidth = 220.0f;
}

void WidgetDemo::relayout() {
    float w = static_cast<float>(window_->width());
    float h = static_cast<float>(window_->height());

    float controlsTop = kTitleHeight + kLabelSpace;
    float knobRowY = controlsTop;
    float sliderRowY = knobRowY + kKnobSize + kLabelSpace + 10.0f;

    // Knobs: side by side in left column
    float knobCenterX = kMargin + kLeftColumnWidth / 2.0f;
    gainKnob_->setBounds(mgfx::Rect(knobCenterX - kKnobSize - kControlSpacing/2, knobRowY,
                                    knobCenterX - kControlSpacing/2, knobRowY + kKnobSize));
    panKnob_->setBounds(mgfx::Rect(knobCenterX + kControlSpacing/2, knobRowY,
                                   knobCenterX + kControlSpacing/2 + kKnobSize, knobRowY + kKnobSize));

    // Sliders: side by side below knobs
    float sliderCenterX = kMargin + kLeftColumnWidth / 2.0f;
    reverbSlider_->setBounds(mgfx::Rect(sliderCenterX - kSliderWidth - kControlSpacing, sliderRowY,
                                        sliderCenterX - kControlSpacing, sliderRowY + kSliderHeight));
    delaySlider_->setBounds(mgfx::Rect(sliderCenterX + kControlSpacing, sliderRowY,
                                       sliderCenterX + kControlSpacing + kSliderWidth, sliderRowY + kSliderHeight));

    // Button row at bottom
    float buttonRowY = h - kMargin - kButtonHeight - kLabelSpace;
    float buttonTotalWidth = 3 * kButtonWidth + 2 * kControlSpacing;
    float buttonStartX = (w - buttonTotalWidth) / 2.0f;

    muteButton_->setBounds(mgfx::Rect(buttonStartX, buttonRowY,
                                      buttonStartX + kButtonWidth, buttonRowY + kButtonHeight));
    soloButton_->setBounds(mgfx::Rect(buttonStartX + kButtonWidth + kControlSpacing, buttonRowY,
                                      buttonStartX + 2*kButtonWidth + kControlSpacing, buttonRowY + kButtonHeight));
    channelSwitch_->setBounds(mgfx::Rect(buttonStartX + 2*kButtonWidth + 2*kControlSpacing, buttonRowY,
                                         buttonStartX + 3*kButtonWidth + 2*kControlSpacing, buttonRowY + kButtonHeight));

    // Scroll panel: right side, large
    float scrollX = kMargin + kLeftColumnWidth + kMargin;
    float scrollY = controlsTop;
    float scrollWidth = w - scrollX - kMargin;
    float scrollHeight = buttonRowY - kLabelSpace - scrollY - 20.0f;
    scrollContainer_->setBounds(mgfx::Rect(scrollX, scrollY, scrollX + scrollWidth, scrollY + scrollHeight));
}

void WidgetDemo::createWidgets() {
    auto* root = widgetContext_->root();

    // Get window bounds for initial layout
    float w = static_cast<float>(window_->width());
    float h = static_cast<float>(window_->height());

    float controlsTop = kTitleHeight + kLabelSpace;
    float knobRowY = controlsTop;
    float sliderRowY = knobRowY + kKnobSize + kLabelSpace + 10.0f;

    // Knobs: side by side in left column
    float knobCenterX = kMargin + kLeftColumnWidth / 2.0f;
    mgfx::Rect knob1Bounds(knobCenterX - kKnobSize - kControlSpacing/2, knobRowY,
                           knobCenterX - kControlSpacing/2, knobRowY + kKnobSize);
    mgfx::Rect knob2Bounds(knobCenterX + kControlSpacing/2, knobRowY,
                           knobCenterX + kControlSpacing/2 + kKnobSize, knobRowY + kKnobSize);

    // Sliders: side by side below knobs
    float sliderCenterX = kMargin + kLeftColumnWidth / 2.0f;
    mgfx::Rect slider1Bounds(sliderCenterX - kSliderWidth - kControlSpacing, sliderRowY,
                             sliderCenterX - kControlSpacing, sliderRowY + kSliderHeight);
    mgfx::Rect slider2Bounds(sliderCenterX + kControlSpacing, sliderRowY,
                             sliderCenterX + kControlSpacing + kSliderWidth, sliderRowY + kSliderHeight);

    // Button row at bottom
    float buttonRowY = h - kMargin - kButtonHeight - kLabelSpace;
    float buttonTotalWidth = 3 * kButtonWidth + 2 * kControlSpacing;
    float buttonStartX = (w - buttonTotalWidth) / 2.0f;

    mgfx::Rect btn1Bounds(buttonStartX, buttonRowY,
                          buttonStartX + kButtonWidth, buttonRowY + kButtonHeight);
    mgfx::Rect btn2Bounds(buttonStartX + kButtonWidth + kControlSpacing, buttonRowY,
                          buttonStartX + 2*kButtonWidth + kControlSpacing, buttonRowY + kButtonHeight);
    mgfx::Rect switchBounds(buttonStartX + 2*kButtonWidth + 2*kControlSpacing, buttonRowY,
                            buttonStartX + 3*kButtonWidth + 2*kControlSpacing, buttonRowY + kButtonHeight);

    // Scroll panel: right side, large
    float scrollX = kMargin + kLeftColumnWidth + kMargin;
    float scrollY = controlsTop;
    float scrollWidth = w - scrollX - kMargin;
    float scrollHeight = buttonRowY - kLabelSpace - scrollY - 20.0f;

    // ─────────────────────────────────────────────────────────────────────────
    // Create Controls
    // ─────────────────────────────────────────────────────────────────────────

    // VectorKnobs
    mgfx::VectorStyle knobStyle;
    knobStyle.fgColor = mgfx::theme::success();
    knobStyle.bgColor = mgfx::theme::surface();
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

    knobStyle.fgColor = mgfx::theme::info();
    panKnob_ = root->createChild<mgfx::VectorKnob>(knob2Bounds);
    panKnob_->setStyle(knobStyle);
    panKnob_->setValue(panValue_);
    panKnob_->setName("pan-knob");
    panKnob_->setTag(2);
    panKnob_->setActionFunc([this](mgfx::Widget* w) {
        panValue_ = static_cast<mgfx::VectorKnob*>(w)->value();
        std::cout << "Pan: " << panValue_ << "\n";
    });

    // VectorSliders
    mgfx::VectorStyle sliderStyle;
    sliderStyle.fgColor = mgfx::theme::error();
    sliderStyle.bgColor = mgfx::theme::surface();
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

    sliderStyle.fgColor = mgfx::theme::accentAlt();
    delaySlider_ = root->createChild<mgfx::VectorSlider>(slider2Bounds);
    delaySlider_->setStyle(sliderStyle);
    delaySlider_->setValue(delayValue_);
    delaySlider_->setName("delay-slider");
    delaySlider_->setTag(4);
    delaySlider_->setActionFunc([this](mgfx::Widget* w) {
        delayValue_ = static_cast<mgfx::VectorSlider*>(w)->value();
        std::cout << "Delay: " << delayValue_ << "\n";
    });

    // VectorButtons
    mgfx::VectorStyle buttonStyle;
    buttonStyle.fgColor = mgfx::theme::error();
    buttonStyle.bgColor = mgfx::theme::surfaceAlt();
    buttonStyle.roundness = 0.2f;

    muteButton_ = root->createChild<mgfx::VectorButton>(btn1Bounds);
    muteButton_->setStyle(buttonStyle);
    muteButton_->setName("mute-button");
    muteButton_->setTag(5);
    muteButton_->setActionFunc([this](mgfx::Widget*) {
        muteEnabled_ = !muteEnabled_;
        std::cout << "Mute: " << (muteEnabled_ ? "ON" : "OFF") << "\n";
    });

    buttonStyle.fgColor = mgfx::theme::warning();
    soloButton_ = root->createChild<mgfx::VectorButton>(btn2Bounds);
    soloButton_->setStyle(buttonStyle);
    soloButton_->setName("solo-button");
    soloButton_->setTag(6);
    soloButton_->setActionFunc([this](mgfx::Widget*) {
        soloEnabled_ = !soloEnabled_;
        std::cout << "Solo: " << (soloEnabled_ ? "ON" : "OFF") << "\n";
    });

    // VectorSwitch (3-state for channel mode)
    mgfx::VectorStyle switchStyle;
    switchStyle.fgColor = mgfx::theme::accent();
    switchStyle.bgColor = mgfx::theme::surfaceAlt();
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
    // ScrollContainer with Test Pattern
    // ─────────────────────────────────────────────────────────────────────────

    mgfx::Rect scrollBounds(scrollX, scrollY, scrollX + scrollWidth, scrollY + scrollHeight);
    scrollContainer_ = root->createChild<mgfx::ScrollContainer>(scrollBounds);
    scrollContainer_->setName("scroll-container");
    scrollContainer_->setTag(100);

    // Generate test pattern image (larger than viewport for scrolling)
    const int patternWidth = 1200;
    const int patternHeight = 800;
    patternImage_ = createTestPattern(patternWidth, patternHeight);

    // Set content size to image dimensions
    scrollContainer_->setContentSize(static_cast<float>(patternWidth),
                                     static_cast<float>(patternHeight));

    // Create ImageWidget to display the pattern inside the scroll container
    mgfx::Rect imageBounds(0, 0, static_cast<float>(patternWidth),
                           static_cast<float>(patternHeight));
    auto* imageWidget = scrollContainer_->createChild<ImageWidget>(imageBounds);
    imageWidget->setImage(patternImage_);
    imageWidget->setTag(101);

#ifndef NDEBUG
    std::cout << "Widget demo initialized!\n";
    std::cout << "  - Use mouse to drag knobs/sliders\n";
    std::cout << "  - Click buttons to toggle\n";
    std::cout << "  - Click switch to cycle modes\n";
    std::cout << "  - Tab to change focus\n";
    std::cout << "  - Arrow keys to adjust focused control\n";
    std::cout << "  - Mouse wheel or drag to scroll the pattern\n";
#endif
}

void WidgetDemo::onRender(SkCanvas* skCanvas) {
    // Apply display scale for HiDPI support
    // Use actual pixel/logical ratio to handle Windows DPI virtualization
    float displayScale = window_->displayScale();
    float actualRatio = static_cast<float>(window_->pixelWidth()) / window_->width();
    float scale = (actualRatio > 1.01f) ? displayScale : 1.0f;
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
    ctx.setFillStyle(mgfx::theme::text());
    char buf[64];
    float knobValueY = gainKnob_->bounds().bottom + 16;
    snprintf(buf, sizeof(buf), "%.0f%%", gainValue_ * 100);
    ctx.fillText(buf, centerX(gainKnob_), knobValueY);
    snprintf(buf, sizeof(buf), "%.0f%%", panValue_ * 100);
    ctx.fillText(buf, centerX(panKnob_), knobValueY);

    // Slider labels and values
    ctx.setFont("12px sans-serif");
    ctx.setFillStyle(mgfx::theme::textDim());
    float sliderLabelY = reverbSlider_->bounds().top - 8;
    ctx.fillText("REVERB", centerX(reverbSlider_), sliderLabelY);
    ctx.fillText("DELAY", centerX(delaySlider_), sliderLabelY);

    ctx.setFont("13px monospace");
    ctx.setFillStyle(mgfx::theme::text());
    float sliderValueY = reverbSlider_->bounds().bottom + 16;
    snprintf(buf, sizeof(buf), "%.0f%%", reverbValue_ * 100);
    ctx.fillText(buf, centerX(reverbSlider_), sliderValueY);
    snprintf(buf, sizeof(buf), "%.0f%%", delayValue_ * 100);
    ctx.fillText(buf, centerX(delaySlider_), sliderValueY);

    // Button/switch labels and state
    ctx.setFont("12px sans-serif");
    ctx.setFillStyle(mgfx::theme::textDim());
    float buttonLabelY = muteButton_->bounds().top - 8;
    ctx.fillText("MUTE", centerX(muteButton_), buttonLabelY);
    ctx.fillText("SOLO", centerX(soloButton_), buttonLabelY);
    ctx.fillText("MODE", centerX(channelSwitch_), buttonLabelY);

    // State indicators below buttons
    ctx.setFont("11px monospace");
    float stateY = muteButton_->bounds().bottom + 14;
    if (muteEnabled_) {
        ctx.setFillStyle(mgfx::theme::error());
        ctx.fillText("ON", centerX(muteButton_), stateY);
    } else {
        ctx.setFillStyle(mgfx::theme::textDisabled());
        ctx.fillText("OFF", centerX(muteButton_), stateY);
    }
    if (soloEnabled_) {
        ctx.setFillStyle(mgfx::theme::warning());
        ctx.fillText("ON", centerX(soloButton_), stateY);
    } else {
        ctx.setFillStyle(mgfx::theme::textDisabled());
        ctx.fillText("OFF", centerX(soloButton_), stateY);
    }
    const char* modes[] = {"Stereo", "Mono", "M/S"};
    ctx.setFillStyle(mgfx::theme::text());
    ctx.fillText(modes[channelMode_], centerX(channelSwitch_), stateY);

    // Scroll container label
    if (scrollContainer_) {
        ctx.setFont("12px sans-serif");
        ctx.setFillStyle(mgfx::theme::textDim());
        ctx.setTextAlign(mgfx::TextAlign::Left);
        ctx.fillText("SCROLL (drag or wheel)", scrollContainer_->bounds().left, scrollContainer_->bounds().top - 8);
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
        case mgfx::Event::Type::WindowResized:
            relayout();
            break;
        default:
            break;
    }
}
