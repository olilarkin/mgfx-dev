# MGFX Control Reference

Comprehensive reference for all built-in widget controls. For a quickstart guide, see [widgets.md](widgets.md).

## Overview

MGFX provides 36+ ready-to-use controls organized into categories:

| Category | Controls | Header |
|----------|----------|--------|
| [Parameter Controls](#parameter-controls) | Knobs, Sliders, Range Sliders, XY Pads | `mgfx_controls.h`, `mgfx_controls_vector.h` |
| [Buttons & Switches](#buttons--switches) | Buttons, Toggles, Tabs, Radio Buttons | `mgfx_controls_vector.h` |
| [Meters & Visualization](#meters--visualization) | Peak Meters, LED Meters, Scopes, Spectrum | `mgfx_controls_meters.h` |
| [Text & Labels](#text--labels) | Labels, Captions, Number Boxes, Text Entry | `mgfx_controls_text.h` |
| [Specialty Controls](#specialty-controls) | Keyboard, Color Swatch, LED | `mgfx_controls_specialty.h` |
| [Containers](#containers) | Panels, Groups | `mgfx_controls_vector.h` |

## Class Hierarchy

```
Widget
├── Container
│   ├── VectorPanel
│   └── VectorGroup
├── ParameterWidget
│   ├── KnobBase → VectorKnob, BitmapKnob, SVGKnob
│   ├── SliderBase → VectorSlider, BitmapSlider, SVGSlider
│   ├── SwitchBase → VectorSwitch, VectorToggle, VectorTabSwitch, VectorRadioButton
│   ├── RangeSliderBase → VectorRangeSlider
│   └── XYPadBase → VectorXYPad
├── ButtonBase → VectorButton, BitmapButton, SVGButton
├── MeterBase → VectorMeter, VectorPeakAvgMeter, VectorLEDMeter
├── VectorScope, VectorSpectrum, VectorDisplay, VectorPlot
├── VectorLabel, VectorCaption, VectorNumberBox
├── TextEntry, MultiLineText
├── VectorKeyboard, VectorColorSwatch, VectorLED
└── BitmapSwitch, SVGSwitch
```

---

## Parameter Controls

### KnobBase / VectorKnob

Rotary or linear knob control for continuous parameters.

```cpp
#include <mgfx/mgfx_controls_vector.h>

auto* knob = root->createChild<mgfx::VectorKnob>(bounds, paramIndex);
knob->setDirection(mgfx::KnobBase::Direction::Vertical);  // Vertical, Horizontal, or Rotary
knob->setSensitivity(200.f);  // Pixels for full value range
knob->setHideCursorOnDrag(true);
```

**Direction modes:**
- `Vertical` - Drag up/down to change value (default)
- `Horizontal` - Drag left/right
- `Rotary` - Drag in circular motion

**Variants:**
- `BitmapKnob` - Filmstrip image rendering
- `SVGKnob` - Rotatable SVG graphic

### SliderBase / VectorSlider

Linear slider with track and handle.

```cpp
auto* slider = root->createChild<mgfx::VectorSlider>(bounds, paramIndex);
slider->setDirection(mgfx::SliderBase::Direction::Vertical);
slider->setHandleSize(20.f);
```

**Geometry helpers:**
- `trackBounds()` - Area where handle slides
- `handleBounds()` - Current handle position

**Variants:**
- `BitmapSlider` - Separate track and handle bitmaps
- `SVGSlider` - Separate track and handle SVGs

### RangeSliderBase / VectorRangeSlider

Dual-handle slider for selecting a range (e.g., frequency band).

```cpp
auto* range = root->createChild<mgfx::VectorRangeSlider>(bounds, paramIdxLow, paramIdxHigh);
range->setDirection(mgfx::RangeSliderBase::Direction::Horizontal);
range->setHandleSize(16.f);

// Access values
double low = range->lowValue();   // 0-1
double high = range->highValue(); // 0-1

// Set values (automatically clamped: low <= high)
range->setLowValue(0.2);
range->setHighValue(0.8);
```

**Geometry helpers:**
- `trackBounds()`, `lowHandleBounds()`, `highHandleBounds()`

### XYPadBase / VectorXYPad

2D parameter control for X/Y values.

```cpp
auto* xy = root->createChild<mgfx::VectorXYPad>(bounds, paramIdxX, paramIdxY);
xy->setHandleRadius(12.f);
xy->setShowCrosshairs(true);  // Draw crosshairs at handle position

// Access values
double x = xy->valueX();  // 0-1
double y = xy->valueY();  // 0-1
```

---

## Buttons & Switches

### ButtonBase / VectorButton

Momentary (non-latching) button. Fires action on mouse release.

```cpp
auto* btn = root->createChild<mgfx::VectorButton>(bounds);
btn->setLabel("Click Me");
btn->setActionFunc([](mgfx::Widget*) {
    printf("Button clicked!\n");
});

// Check state
if (btn->isPressed()) { /* currently held down */ }
```

**Variants:**
- `BitmapButton` - 3-frame filmstrip (normal, hover, pressed)
- `SVGButton` - SVG with optional pressed state

### SwitchBase / VectorSwitch

Toggle or multi-state switch bound to a parameter.

```cpp
// Toggle switch (2 states)
auto* toggle = root->createChild<mgfx::VectorSwitch>(bounds, paramIndex, 2);

// Multi-state switch
auto* multi = root->createChild<mgfx::VectorSwitch>(bounds, paramIndex, 4);

// State access
int state = sw->selectedState();  // 0 to numStates-1
bool on = sw->isOn();             // For toggles: state != 0
sw->setSelectedState(2);
```

### VectorToggle

Styled on/off toggle with custom labels.

```cpp
auto* toggle = root->createChild<mgfx::VectorToggle>(bounds, paramIndex);
toggle->setOnLabel("ON");
toggle->setOffLabel("OFF");
```

### VectorTabSwitch

Tab-style selector for multiple options.

```cpp
auto* tabs = root->createChild<mgfx::VectorTabSwitch>(bounds, paramIndex);
tabs->setLabels({"Tab 1", "Tab 2", "Tab 3"});
tabs->setOrientation(mgfx::VectorTabSwitch::Orientation::Horizontal);
```

### VectorRadioButton

Radio button group for exclusive selection.

```cpp
auto* radio = root->createChild<mgfx::VectorRadioButton>(bounds, paramIndex);
radio->setLabels({"Option A", "Option B", "Option C"});
radio->setOrientation(mgfx::VectorRadioButton::Orientation::Vertical);
radio->setButtonSize(16.f);  // Radio button circle size
```

---

## Meters & Visualization

All meter controls support thread-safe updates from audio threads via `setValueFromAudio()`.

### MeterBase

Base class for meters. Not parameter-bound (display-only).

```cpp
// Common configuration
meter->setDirection(mgfx::MeterBase::Direction::Vertical);
meter->setRange(-60.0, 6.0);  // dB range

// Thread-safe update from audio
meter->setValueFromAudio(peakDB);
```

### VectorMeter

Linear peak meter with clip indicator.

```cpp
auto* meter = root->createChild<mgfx::VectorMeter>(bounds);
meter->setRange(-60.0, 6.0);
meter->setClipThreshold(0.0);  // dB level for clip indicator

// Check and clear clip
if (meter->isClipping()) {
    meter->clearClip();
}
```

### VectorPeakAvgMeter

Peak and average display with peak hold.

```cpp
auto* meter = root->createChild<mgfx::VectorPeakAvgMeter>(bounds);
meter->setPeakHoldTimeMs(2000.0);  // How long peak holds

// Set both values (thread-safe version available)
meter->setValues(peakDB, avgDB);
meter->setValuesFromAudio(peakDB, avgDB);
```

### VectorLEDMeter

Segmented LED-style meter.

```cpp
auto* led = root->createChild<mgfx::VectorLEDMeter>(bounds, 12);  // 12 segments
led->setSegmentColors(0xFF2ECC71, 0xFFF1C40F, 0xFFE74C3C);  // Low, mid, high
led->setThresholds(-12.0, -3.0);  // dB thresholds for color changes
```

### VectorScope

Oscilloscope for waveform visualization.

```cpp
auto* scope = root->createChild<mgfx::VectorScope>(bounds, 1024);  // Buffer size

// Display modes
scope->setMode(mgfx::VectorScope::Mode::Waveform);   // Time-domain
scope->setMode(mgfx::VectorScope::Mode::XY);         // X-Y plot
scope->setMode(mgfx::VectorScope::Mode::Lissajous); // Phase correlation

scope->setShowGrid(true);
scope->setLineColor(0xFF3498DB);

// Push samples (thread-safe)
scope->pushSamples(monoBuffer, numSamples);
scope->pushSamplesStereo(leftBuffer, rightBuffer, numSamples);
```

### VectorSpectrum

FFT spectrum analyzer.

```cpp
auto* spectrum = root->createChild<mgfx::VectorSpectrum>(bounds, 256);  // Num bins

// Frequency scale
spectrum->setFrequencyScale(mgfx::VectorSpectrum::Scale::Logarithmic);

// Display range
spectrum->setRangeDB(-96.f, 0.f);

// Display style
spectrum->setDisplayStyle(mgfx::VectorSpectrum::DisplayStyle::Bars);
spectrum->setDisplayStyle(mgfx::VectorSpectrum::DisplayStyle::Line);
spectrum->setDisplayStyle(mgfx::VectorSpectrum::DisplayStyle::FilledLine);

// Peak hold
spectrum->setPeakHoldEnabled(true);
spectrum->setPeakHoldDecayRate(12.f);  // dB per second

// Color gradient
spectrum->setGradient(0xFF2ECC71, 0xFFE74C3C);  // Low to high frequency

// Update from audio (thread-safe)
spectrum->setSpectrum(magnitudesDB, numBins);
```

### VectorDisplay

Rolling time-series plot (like a stock ticker).

```cpp
auto* display = root->createChild<mgfx::VectorDisplay>(bounds, 256);  // History size
display->setRange(0.0, 1.0);
display->setFilled(true);
display->setShowGrid(true);

// Push values (thread-safe)
display->pushValue(currentValue);
```

### VectorPlot

Function or data point plotter.

```cpp
auto* plot = root->createChild<mgfx::VectorPlot>(bounds);
plot->setRangeY(-1.f, 1.f);
plot->setShowGrid(true);
plot->setFillColor(0x803498DB);  // Semi-transparent fill

// Plot data points
plot->setPoints({0.0f, 0.5f, 1.0f, 0.5f, 0.0f});

// Or plot a function
plot->setFunction([](float x) { return std::sin(x * 6.28f); }, 256);
```

---

## Text & Labels

### VectorLabel

Static text display.

```cpp
auto* label = root->createChild<mgfx::VectorLabel>(bounds);
label->setText("Hello World");
label->setAlignment(mgfx::VectorLabel::Alignment::Center);  // Left, Center, Right
label->setFont("16px sans-serif");
```

### VectorCaption

Parameter value display with label.

```cpp
auto* caption = root->createChild<mgfx::VectorCaption>(bounds, paramIndex);
caption->setShowLabel(true);
caption->setShowValue(true);
caption->setPrecision(2);  // Decimal places

// Custom formatter
caption->setFormatter([](double v) {
    return std::to_string(int(v * 100)) + "%";
});
```

### VectorNumberBox

Numeric entry with drag-to-adjust and text input.

```cpp
auto* numbox = root->createChild<mgfx::VectorNumberBox>(bounds, paramIndex);
numbox->setPrecision(2);
numbox->setUnit("Hz");
numbox->setDragEnabled(true);   // Drag to adjust value
numbox->setEditOnClick(false);  // Double-click to edit text
```

### TextEntry

Single-line text input field.

```cpp
auto* entry = root->createChild<mgfx::TextEntry>(bounds);
entry->setText("Initial text");
entry->setPlaceholder("Enter name...");
entry->setMaxLength(64);

entry->setOnChange([](const std::string& text) {
    printf("Text changed: %s\n", text.c_str());
});
entry->setOnSubmit([](const std::string& text) {
    printf("Submitted: %s\n", text.c_str());
});
```

### MultiLineText

Multi-line text display with scrolling.

```cpp
auto* text = root->createChild<mgfx::MultiLineText>(bounds);
text->setText("Line 1\nLine 2\nLine 3");
text->setScrollable(true);
text->setFont("14px monospace");
text->setLineHeight(18.f);
```

---

## Specialty Controls

### VectorKeyboard

Musical keyboard with note callbacks.

```cpp
auto* kbd = root->createChild<mgfx::VectorKeyboard>(bounds, 36, 25);  // C2, 25 keys

// Colors
kbd->setWhiteKeyColor(0xFFFFFFFF);
kbd->setBlackKeyColor(0xFF202020);
kbd->setPressedKeyColor(0xFF3498DB);

// Black key dimensions (relative to white)
kbd->setBlackKeyWidthRatio(0.6f);
kbd->setBlackKeyHeightRatio(0.6f);

// Callbacks
kbd->setOnNoteOn([](int note, float velocity) {
    printf("Note On: %d vel=%.2f\n", note, velocity);
});
kbd->setOnNoteOff([](int note, float velocity) {
    printf("Note Off: %d\n", note);
});

// External control (e.g., from MIDI input)
kbd->setNoteOn(60, 0.8f);  // Middle C
kbd->setNoteOff(60);
kbd->allNotesOff();
```

### VectorColorSwatch

Color palette picker.

```cpp
auto* swatch = root->createChild<mgfx::VectorColorSwatch>(bounds);
swatch->setColors({
    0xFFFF0000, 0xFF00FF00, 0xFF0000FF,
    0xFFFFFF00, 0xFFFF00FF, 0xFF00FFFF,
    0xFFFFFFFF, 0xFF808080, 0xFF000000
});
swatch->setColumns(3);
swatch->setCellSpacing(2.f);
swatch->setShowSelection(true);

swatch->setOnColorSelected([](int index, uint32_t color) {
    printf("Selected color %d: 0x%08X\n", index, color);
});

// Access selection
int idx = swatch->selectedIndex();
uint32_t color = swatch->selectedColor();
```

### VectorLED

Glowing indicator light.

```cpp
auto* led = root->createChild<mgfx::VectorLED>(bounds);
led->setOnColor(0xFF2ECC71);   // Green when on
led->setOffColor(0xFF404040);  // Gray when off
led->setShowGlow(true);
led->setGlowRadius(8.f);
led->setShape(mgfx::VectorLED::Shape::Circle);  // Circle, Square, RoundedSquare

// Control state
led->setOn(true);
led->toggle();
led->setBrightness(0.5f);  // For dimming/animation
```

---

## Containers

### VectorPanel

Container with styled title bar.

```cpp
auto* panel = root->createChild<mgfx::VectorPanel>(bounds);
panel->setTitle("Settings");
panel->setTitleHeight(24.f);

// Add children to content area
Rect content = panel->contentBounds();
auto* knob = panel->createChild<mgfx::VectorKnob>(content.subHorizontal(2, 0), paramIdx);
```

### VectorGroup

Invisible grouping container.

```cpp
auto* group = root->createChild<mgfx::VectorGroup>(bounds);
// Children are grouped but group itself doesn't draw
```

---

## Rendering Mixins

### VectorMixin

Template that adds vector rendering to any control base. Provides `VectorStyle` and drawing helpers.

```cpp
// All Vector* controls inherit from VectorMixin<Base>
class VectorKnob : public VectorMixin<KnobBase> { };
```

### VectorStyle

Style configuration for vector controls:

```cpp
mgfx::VectorStyle style;

// Colors (ARGB)
style.bgColor = 0xFF1A1A1A;        // Background
style.fgColor = 0xFF3498DB;        // Foreground/active
style.frameColor = 0xFF888888;     // Border
style.textColor = 0xFFFFFFFF;      // Text
style.highlightColor = 0x33FFFFFF; // Hover highlight
style.shadowColor = 0x80000000;    // Drop shadow

// Geometry
style.frameThickness = 1.f;
style.roundness = 0.1f;    // 0-1, corner rounding
style.shadowOffset = 2.f;
style.shadowBlur = 4.f;

// Features
style.drawFrame = true;
style.drawShadow = false;
style.showValueOnDrag = true;

// Knob-specific
style.knobAngleStart = 225.f;      // Start angle (degrees from top)
style.knobAngleEnd = 495.f;        // End angle (270° sweep)
style.knobIndicatorLength = 0.3f;  // As fraction of radius
style.knobTrackWidth = 4.f;

// Slider-specific
style.sliderTrackWidth = 4.f;
style.sliderHandleRadius = 8.f;

// Apply to control
knob->setStyle(style);
// Or modify in place:
knob->style().fgColor = 0xFF2ECC71;
```

### BitmapMixin

Template for filmstrip image rendering. See [widgets.md](widgets.md#bitmap-controls).

### SVGMixin

Template for SVG rendering with rotation support. See `mgfx_controls_svg.h`.

---

## Audio Thread Safety

Meter controls use `std::atomic<double>` for lock-free value updates:

```cpp
// Audio thread - no locks
meter->setValueFromAudio(peakDB);

// UI thread
double v = meter->value();
```

Buffer-based controls (VectorScope, VectorSpectrum, VectorDisplay) use mutex internally
and must be called from the **UI thread only**:

```cpp
// UI thread only - NOT safe from audio thread (uses mutex)
scope->pushSamples(buffer, count);
spectrum->setSpectrum(mags, n);
display->pushValue(dbLevel);

// Use a Sender to transfer data from the audio thread first:
// Audio thread: sender.processBlockInterleaved(samples, frames, channels);
// UI thread:    sender.process([&](auto& data) { scope->pushSamples(...); });
```

---

## Files Reference

| File | Contents |
|------|----------|
| `mgfx_controls.h` | ParameterWidget, KnobBase, SliderBase, ButtonBase, SwitchBase, RangeSliderBase, XYPadBase |
| `mgfx_controls_vector.h` | VectorStyle, VectorMixin, Vector* controls |
| `mgfx_controls_bitmap.h` | BitmapMixin, Bitmap* controls |
| `mgfx_controls_svg.h` | SVGMixin, SVG* controls |
| `mgfx_controls_meters.h` | MeterBase, meter and visualization controls |
| `mgfx_controls_text.h` | Text display and input controls |
| `mgfx_controls_specialty.h` | VectorKeyboard, VectorColorSwatch, VectorLED |
