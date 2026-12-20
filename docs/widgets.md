# MGFX Widget System

A retained-mode C++20 widget library for plugin UIs, inspired by iPlug2's IGraphics.

> **See also:** [widget_controls.md](widget_controls.md) for a comprehensive reference of all 36+ built-in controls including meters, text input, keyboards, and more.

## Quick Start

This fixed-layout standalone example forwards left-button dragging and
tracks keyboard modifiers. For a resizable editor, update the root bounds
and layout when the logical window size changes.

```cpp
#include <mgfx/mgfx.h>
#include <mgfx/mgfx_widget.h>
#include <mgfx/mgfx_widget_context.h>
#include <mgfx/mgfx_controls_vector.h>

int main() {
    auto ctx = mgfx::Context::Create(mgfx::Config{
        .title = "My Plugin", .width = 800, .height = 600});
    if (!ctx) return 1;
    auto* window = ctx->windows().front();
    mgfx::WidgetContext widgets(window);
    auto* root = widgets.root();
    root->setBounds(mgfx::Rect::xywh(0, 0, 800, 600));
    auto* knob = root->createChild<mgfx::VectorKnob>(
        mgfx::Rect::xywh(100, 100, 80, 80));
    knob->setValue(0.75);

    mgfx::Modifiers mods{};
    window->setEventCallback([&](const mgfx::Event& event) {
        using Type = mgfx::Event::Type;
        using Button = mgfx::MouseButton;
        switch (event.type) {
            case Type::KeyDown:
            case Type::KeyUp:
                mods = mgfx::Modifiers::fromSDL(static_cast<uint16_t>(event.key.mod));
                break;
            case Type::WindowFocusLost:
                mods = {};
                break;
            case Type::MouseButtonDown:
                if (event.button.button == 1)
                    widgets.dispatchMouseDown(event.button.x, event.button.y, Button::Left, mods);
                break;
            case Type::MouseButtonUp:
                if (event.button.button == 1)
                    widgets.dispatchMouseUp(event.button.x, event.button.y, Button::Left, mods);
                break;
            case Type::MouseMotion:
                widgets.dispatchMouseMove(event.motion.x, event.motion.y, mods);
                break;
            default:
                break;
        }
    });
    window->setSkiaRenderCallback([&](SkCanvas* canvas) {
        mgfx::Canvas2D painter(canvas);
        float scale = window->effectiveScale();
        painter.scale(scale, scale);
        painter.setFillStyle(0xFF1A1A2E);
        painter.fillRect(0, 0, 800, 600);
        widgets.drawAll(painter);
    });
    ctx->run();
}
```

## Layout with Rect

`Rect(left, top, right, bottom)` takes edge coordinates. Use `Rect::xywh(x, y, width, height)` when you have dimensions.

```cpp
mgfx::Rect window(0, 0, 800, 600);

// Padding
mgfx::Rect content = window.padded(20);           // All sides
mgfx::Rect inset = window.padded(10, 20, 10, 20); // L, T, R, B

// Proportional splits
mgfx::Rect left = content.fracHorizontal(0.3f);        // Left 30%
mgfx::Rect right = content.fracHorizontal(0.7f, true); // Right 70%
mgfx::Rect top = content.fracVertical(0.5f, true);     // Top 50%

// Grid subdivision
mgfx::Rect column = content.subHorizontal(4, 2); // Column 2 of 4
mgfx::Rect row = content.subVertical(3, 0);      // Row 0 of 3
mgfx::Rect cell = content.gridCell(3, 4, 1, 2); // 3x4 grid, row 1, col 2

// Edge extraction
mgfx::Rect header = content.fromTop(60);        // Top 60px
mgfx::Rect footer = content.fromBottom(40);     // Bottom 40px
mgfx::Rect sidebar = content.fromLeft(200);     // Left 200px

// Transforms
mgfx::Rect moved = content.translated(10, 20);
mgfx::Rect scaled = content.scaled(0.5f, 0.5f);
mgfx::Rect centered = scaled.centeredIn(content);
```

## Widget Hierarchy

### Widget Base Class

All controls inherit from `Widget`:

```cpp
class Widget {
public:
    // Identification
    using Tag = int;
    static constexpr Tag kNoTag = -1;
    Tag tag() const;
    void setTag(Tag tag);

    // Bounds
    const Rect& bounds() const;
    void setBounds(const Rect& r);

    // State
    bool isDirty() const;
    void setDirty();
    bool isHidden() const;
    void setHidden(bool hidden);
    bool isDisabled() const;
    void setDisabled(bool disabled);
    bool isFocused() const;

    // Rendering (override in subclasses)
    virtual void draw(Canvas2D& canvas) = 0;

    // Events (override to handle)
    virtual bool onMouseDown(float x, float y, MouseButton btn, Modifiers mods);
    virtual bool onMouseUp(float x, float y, MouseButton btn, Modifiers mods);
    virtual void onMouseDrag(float x, float y, float dx, float dy, Modifiers mods);
    virtual bool onKeyDown(WidgetKey key, Modifiers mods);
    virtual void onFocusGained();
    virtual void onFocusLost();

    // Actions
    using ActionFunc = std::function<void(Widget*)>;
    void setActionFunc(ActionFunc func);
};
```

### Container

Group widgets with parent/child relationships:

```cpp
class Container : public Widget {
public:
    // Add children
    template<typename T, typename... Args>
    T* createChild(Args&&... args);

    Widget* addChild(std::unique_ptr<Widget> child);
    void removeChild(Widget* child);

    // Access children
    Widget* childAt(size_t index);
    Widget* childWithTag(Tag tag);
    size_t childCount() const;

    // Iterate
    template<typename Func>
    void forEachChild(Func&& func);
};
```

### WidgetContext

Top-level manager for a window's widget tree:

```cpp
class WidgetContext {
public:
    explicit WidgetContext(Window* window);

    // Root container
    Container* root();

    // Focus management
    Widget* focusedWidget() const;
    void setFocus(Widget* widget);
    void focusNext();      // Tab
    void focusPrevious();  // Shift+Tab

    // Mouse capture
    void setCapture(Widget* widget);
    void releaseCapture();

    // Rendering
    void draw(Canvas2D& canvas);     // Dirty regions only
    void drawAll(Canvas2D& canvas);  // Full redraw

    // Event dispatch
    bool dispatchMouseDown(float x, float y, MouseButton btn, Modifiers mods);
    bool dispatchMouseUp(float x, float y, MouseButton btn, Modifiers mods);
    bool dispatchKeyDown(WidgetKey key, Modifiers mods);
};
```

## Built-in Controls

### Vector Controls

Pre-styled controls with customizable appearance:

```cpp
// Knob (rotary or linear drag)
auto* knob = root->createChild<mgfx::VectorKnob>(bounds, paramIndex);
knob->setDirection(KnobBase::Direction::Vertical);  // or Horizontal, Rotary

// Slider
auto* slider = root->createChild<mgfx::VectorSlider>(bounds, paramIndex);
slider->setDirection(SliderBase::Direction::Vertical);

// Button (momentary)
auto* button = root->createChild<mgfx::VectorButton>(bounds);
button->setActionFunc([](Widget*) { printf("Clicked!\n"); });

// Switch (toggle or multi-state)
auto* sw = root->createChild<mgfx::VectorSwitch>(bounds, paramIndex, 3); // 3 states
```

### Styling Vector Controls

```cpp
mgfx::VectorStyle style;
style.bgColor = 0xFF2C3E50;       // Background (ARGB)
style.fgColor = 0xFF3498DB;       // Foreground/active
style.frameColor = 0xFF888888;    // Border
style.textColor = 0xFFFFFFFF;     // Text
style.highlightColor = 0x33FFFFFF; // Hover overlay
style.frameThickness = 1.f;
style.roundness = 0.5f;           // 0-1, corner rounding
style.drawFrame = true;
style.drawShadow = false;

knob->setStyle(style);
// Or modify individual properties:
knob->style().fgColor = 0xFF2ECC71;
```

### Bitmap Controls

Include `<mgfx/mgfx_controls_bitmap.h>` and `"include/core/SkImage.h"` for this 128-frame vertical filmstrip.

```cpp
auto* knob = root->createChild<mgfx::BitmapKnob>(bounds, paramIndex);
auto img = resources.loadScaledImage("res://images/knob.png", displayScale);
if (img) knob->setScaledBitmap(img.skImage(), 128, img.scale());
```

## Parameter Binding

### IParameter Interface

Implement all the following methods from [IParameter](../include/mgfx/mgfx_param.h). The header also provides optional overrides with default implementations.

```cpp
class IParameter {
public:
    virtual ~IParameter() = default;
    virtual int index() const = 0;
    virtual std::string_view name() const = 0;
    virtual std::string_view label() const = 0;

    // Normalized [0,1]
    virtual double normalizedValue() const = 0;
    virtual void setNormalizedValue(double value) = 0;
    virtual double normalizedDefault() const = 0;

    // Display value (with units)
    virtual double displayValue() const = 0;
    virtual void setDisplayValue(double value) = 0;
    virtual std::string displayString() const = 0;
    virtual std::string displayString(double normalizedValue) const = 0;

    // Range
    virtual double minValue() const = 0;
    virtual double maxValue() const = 0;
    virtual double defaultValue() const = 0;
    virtual int numSteps() const = 0;
};
```

### ParameterWidget

Use `setValue` for an edit that should notify the host and `setValueFromHost` for an incoming update. The helper `sendValueToHost` is protected. The public interface includes these methods.

```cpp
class ParameterWidget : public Widget {
public:
    static constexpr int kNoParameter = -1;

    int paramIndex() const;
    double value(int valIdx = 0) const;      // Normalized 0-1
    void setValue(double v, int valIdx = 0);

    // Host communication
    void beginEdit(int valIdx = 0);
    void endEdit(int valIdx = 0);
    void setValueFromHost(double v, int valIdx = 0);
};
```

## Animation

### Easing Functions

```cpp
namespace mgfx::anim {
    double linear(double t);
    double easeInQuad(double t);
    double easeOutQuad(double t);
    double easeInOutQuad(double t);
    double easeInCubic(double t);
    double easeOutCubic(double t);
    double easeInOutCubic(double t);
    double easeOutBack(double t);
    double easeOutElastic(double t);
    double easeOutBounce(double t);
}
```

### Tween Builder

```cpp
widget->startAnimation(
    mgfx::anim::Tween()
        .from(0.0).to(1.0)
        .duration(300)  // ms
        .easing(mgfx::anim::easeOutQuad)
        .onUpdate([widget](double v) {
            auto shade = mgfx::anim::lerp<uint32_t>(0, 255, v);
            widget->style().fgColor = 0xFF000000u | (shade * 0x010101u);
            widget->setDirty();
        })
        .onComplete([]() { printf("Done!\n"); })
        .build(),
    300  // duration
);
```

## Audio Thread Communication

Include `<mgfx/mgfx_sender.h>`. Create each sender once before playback and use it with one producer and one consumer. The following fragments show the calls for stereo, deinterleaved input.

### PeakSender

```cpp
mgfx::PeakSender<2> peakSender;  // Stereo

// Audio callback
peakSender.processBlock(inputs, nFrames, kMeterTag, 2);

// Widget owner thread, with a meter tagged kMeterTag
peakSender.transmit(*widgetContext, [](mgfx::Widget* widget, const auto& data) {
    // Convert data.peaks[0] to dB and update the tagged meter here.
});
```

### SpectrumSender

```cpp
mgfx::SpectrumSender<1024, 2> spectrumSender;
spectrumSender.setWindowType(mgfx::WindowType::BlackmanHarris);

// Audio callback
spectrumSender.processBlock(inputs, nFrames, kSpectrumTag, 2);

// Widget owner thread, consuming each frame directly
spectrumSender.process([&](const auto& data) {
    // Convert data.magnitudes[0] to dB before calling setSpectrum().
});
```

## Custom Widgets

### Subclassing Widget

```cpp
class MyMeter : public mgfx::Widget {
public:
    MyMeter(const mgfx::Rect& bounds) : Widget(bounds) {}

    void draw(mgfx::Canvas2D& canvas) override {
        auto r = bounds();
        canvas.setFillStyle(0xFF333333);
        canvas.fillRect(r.left, r.top, r.width(), r.height());

        float fillHeight = r.height() * level_;
        canvas.setFillStyle(0xFF00FF00);
        canvas.fillRect(r.left, r.bottom - fillHeight, r.width(), fillHeight);
    }

    void setLevel(float level) {
        level_ = std::clamp(level, 0.f, 1.f);
        setDirty();
    }

private:
    float level_ = 0.f;
};
```

### Using VectorMixin

```cpp
class MyKnob : public mgfx::VectorMixin<mgfx::KnobBase> {
public:
    using VectorMixin::VectorMixin;

    void draw(mgfx::Canvas2D& canvas) override {
        drawBackground(canvas);

        // Custom knob rendering
        auto r = bounds();
        float angle = -135.f + value() * 270.f;
        // ... draw indicator

        if (isMouseOver()) {
            drawHighlight(canvas);
        }
        drawFrame(canvas);
    }
};
```

## Event Handling

### Modifiers

```cpp
struct Modifiers {
    bool shift = false;
    bool ctrl = false;
    bool alt = false;   // Option on macOS
    bool gui = false;   // Cmd on macOS, Win on Windows

    bool isFineControl() const { return alt; }
};
```

### Converting MGFX Events

See the [quick start](#quick-start) for left-button dragging. `Event`
stores its payload in a union. Read `event.key.mod` only on key events,
save the modifiers for later mouse events and reset them on focus loss.
Read button coordinates from `event.button` and movement coordinates
from `event.motion`. For controls that accept text or wheel input, forward
those event types separately.

## Files Reference

| File | Description |
|------|-------------|
| `mgfx_rect.h` | Rect layout primitive |
| `mgfx_widget.h/cpp` | Widget, Container base classes |
| `mgfx_widget_context.h/cpp` | WidgetContext manager |
| `mgfx_param.h` | IParameter interface |
| `mgfx_controls.h/cpp` | KnobBase, SliderBase, etc. |
| `mgfx_controls_vector.h/cpp` | VectorMixin, VectorKnob, etc. |
| `mgfx_controls_bitmap.h/cpp` | BitmapMixin, BitmapKnob, etc. |
| `mgfx_anim.h` | Animation and easing |
| `mgfx_sender.h` | Audio thread senders |

## Example

See `examples/widgets/` for a complete demo showing:
- VectorKnob with custom colors
- VectorSlider with vertical orientation
- VectorButton and VectorSwitch
- Rect-based layout subdivision
- Event handling and value display
