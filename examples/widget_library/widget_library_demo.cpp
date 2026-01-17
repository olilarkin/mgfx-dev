#include "widget_library_demo.h"
#include "mgfx_canvas.h"
#include "mgfx_resources.h"
#include "mgfx_svg.h"
#include "mgfx_theme.h"

#include "include/core/SkCanvas.h"
#include <SDL3/SDL_keycode.h>
#include <cmath>
#include <iostream>

#ifdef MGFX_HAS_IMGUI
#include <imgui.h>
#endif

WidgetLibraryDemo::WidgetLibraryDemo(mgfx::Context& ctx)
    : window_(ctx.windows()[0])
    , startTime_(std::chrono::steady_clock::now())
    , rng_(42)
{
    resources_ = std::make_unique<mgfx::ResourceManager>("examples/widget_library/resources");

#ifdef MGFX_HAS_GRAPHITE
    widgetContext_ = std::make_unique<mgfx::WidgetContext>(window_);
    loadResources();
    createWidgets();

    skiaCallback_ = [this](SkCanvas* canvas) {
        onRender(canvas);
    };
    window_->setSkiaRenderCallback(skiaCallback_);
#endif

    window_->setEventCallback([this](const mgfx::Event& event) {
        onEvent(event);
    });
}

WidgetLibraryDemo::~WidgetLibraryDemo() = default;

void WidgetLibraryDemo::loadResources() {
    if (!resources_) return;

    // Load bitmap resources using ResourceManager
    knobBitmap_ = resources_->loadImage("res://img/knob@2x.png");
    knobRotateBitmap_ = resources_->loadImage("res://img/knob-rotate@2x.png");
    sliderTrackBitmap_ = resources_->loadImage("res://img/slider-track@2x.png");
    sliderHandleBitmap_ = resources_->loadImage("res://img/slider-handle@2x.png");
    buttonBitmap_ = resources_->loadImage("res://img/button@2x.png");
    switchBitmap_ = resources_->loadImage("res://img/switch@2x.png");

#ifdef MGFX_HAS_SVG
    // Load SVG resources using ResourceManager
    auto knobSvg = resources_->loadSVG("res://svg/vector-knob.svg");
    if (knobSvg) knobSVG_ = std::make_shared<mgfx::SVGDocument>(std::move(knobSvg));

    auto trackSvg = resources_->loadSVG("res://svg/slider-track.svg");
    if (trackSvg) sliderTrackSVG_ = std::make_shared<mgfx::SVGDocument>(std::move(trackSvg));

    auto handleSvg = resources_->loadSVG("res://svg/slider-handle.svg");
    if (handleSvg) sliderHandleSVG_ = std::make_shared<mgfx::SVGDocument>(std::move(handleSvg));

    auto htrackSvg = resources_->loadSVG("res://svg/hslider-track.svg");
    if (htrackSvg) hsliderTrackSVG_ = std::make_shared<mgfx::SVGDocument>(std::move(htrackSvg));

    auto hhandleSvg = resources_->loadSVG("res://svg/hslider-handle.svg");
    if (hhandleSvg) hsliderHandleSVG_ = std::make_shared<mgfx::SVGDocument>(std::move(hhandleSvg));
#endif

#ifndef NDEBUG
    std::cout << "Resources loaded from: " << resources_->basePath() << "\n";
    std::cout << "  Knob bitmap: " << (knobBitmap_ ? "OK" : "MISSING") << "\n";
    std::cout << "  Knob SVG: " << (knobSVG_ ? "OK" : "MISSING") << "\n";
#endif
}

void WidgetLibraryDemo::switchToPage(int page) {
    if (page == currentPage_) return;
    currentPage_ = page;

    if (page0Container_) page0Container_->setHidden(page != 0);
    if (page1Container_) page1Container_->setHidden(page != 1);
}

mgfx::Rect WidgetLibraryDemo::cellBounds(int col, int row, int colspan, int rowspan) const {
    float w = static_cast<float>(window_->width());
    float h = static_cast<float>(window_->height());
    float rowHeight = (h - 2*kMargin - (kRows-1)*kSpacing) / kRows;
    float colWidth = (w - 2*kMargin - (kCols-1)*kSpacing) / kCols;

    float x = kMargin + col * (colWidth + kSpacing);
    float y = kMargin + row * (rowHeight + kSpacing);
    float cw = colspan * colWidth + (colspan - 1) * kSpacing;
    float ch = rowspan * rowHeight + (rowspan - 1) * kSpacing;
    return {x, y, x + cw, y + ch};
}

void WidgetLibraryDemo::updateLayout() {
    float w = static_cast<float>(window_->width());
    float h = static_cast<float>(window_->height());

    // Update page container bounds
    mgfx::Rect fullBounds(0, 0, w, h);
    if (page0Container_) page0Container_->setBounds(fullBounds);
    if (page1Container_) page1Container_->setBounds(fullBounds);

    updatePage0Layout();
    updatePage1Layout();
}

void WidgetLibraryDemo::updatePage0Layout() {
    // Row 0: Basic Controls
    if (titleLabel_) titleLabel_->setBounds(cellBounds(0, 0, 2, 1));
    if (button_) button_->setBounds(cellBounds(2, 0));
    if (toggle_) toggle_->setBounds(cellBounds(3, 0));
    if (led_) led_->setBounds(cellBounds(4, 0));

    // Row 1: Knobs
    if (knob1_) knob1_->setBounds(cellBounds(0, 1));
    if (knob2_) knob2_->setBounds(cellBounds(1, 1));
    if (knob3_) knob3_->setBounds(cellBounds(2, 1));
    if (knob4_) knob4_->setBounds(cellBounds(3, 1));
    if (knob5_) knob5_->setBounds(cellBounds(4, 1));

    // Row 2: Sliders
    if (vSlider1_) vSlider1_->setBounds(cellBounds(0, 2));
    if (hSlider1_) hSlider1_->setBounds(cellBounds(1, 2));
    if (rangeSlider_) rangeSlider_->setBounds(cellBounds(2, 2));
    if (vSlider2_) vSlider2_->setBounds(cellBounds(3, 2));
    if (vSlider3_) vSlider3_->setBounds(cellBounds(4, 2));

    // Row 3: Switches
    if (switch1_) switch1_->setBounds(cellBounds(0, 3));
    if (tabSwitchH_) tabSwitchH_->setBounds(cellBounds(1, 3));
    if (radioButtons_) radioButtons_->setBounds(cellBounds(2, 3));
    if (tabSwitchV_) tabSwitchV_->setBounds(cellBounds(3, 3));
    if (switch2_) switch2_->setBounds(cellBounds(4, 3));

    // Row 4: 2D Controls & Input
    if (xyPad_) xyPad_->setBounds(cellBounds(0, 4, 2, 1));
    if (colorSwatch_) colorSwatch_->setBounds(cellBounds(2, 4));
    if (numberBox_) numberBox_->setBounds(cellBounds(3, 4));
    if (caption_) caption_->setBounds(cellBounds(4, 4));

    // Row 5: Meters
    if (meter1_) meter1_->setBounds(cellBounds(0, 5));
    if (ledMeter_) ledMeter_->setBounds(cellBounds(1, 5));
    if (peakAvgMeter_) peakAvgMeter_->setBounds(cellBounds(2, 5));
    if (meter2_) meter2_->setBounds(cellBounds(3, 5));
    if (meter3_) meter3_->setBounds(cellBounds(4, 5));

    // Row 6: Visualization
    if (scope_) scope_->setBounds(cellBounds(0, 6, 2, 1));
    if (spectrum_) spectrum_->setBounds(cellBounds(2, 6, 2, 1));
    if (display_) display_->setBounds(cellBounds(4, 6));

    // Row 7: Keyboard
    if (keyboard_) keyboard_->setBounds(cellBounds(0, 7, 5, 1));
}

void WidgetLibraryDemo::updatePage1Layout() {
    // Row 0: Title
    if (page1TitleLabel_) page1TitleLabel_->setBounds(cellBounds(0, 0, 3, 1));

    // Row 1: Bitmap Knobs
    if (bitmapKnob1_) bitmapKnob1_->setBounds(cellBounds(0, 1));
    if (bitmapKnob2_) bitmapKnob2_->setBounds(cellBounds(1, 1));

    // Row 2: Bitmap Sliders
    if (bitmapVSlider_) bitmapVSlider_->setBounds(cellBounds(0, 2));
    if (bitmapHSlider_) bitmapHSlider_->setBounds(cellBounds(1, 2, 2, 1));

    // Row 3: Bitmap Button & Switch
    if (bitmapButton_) bitmapButton_->setBounds(cellBounds(0, 3));
    if (bitmapSwitch_) bitmapSwitch_->setBounds(cellBounds(1, 3));

    // Row 4: SVG Knobs
    if (svgKnob1_) svgKnob1_->setBounds(cellBounds(0, 4));
    if (svgKnob2_) svgKnob2_->setBounds(cellBounds(1, 4));

    // Row 5: SVG Sliders
    if (svgVSlider_) svgVSlider_->setBounds(cellBounds(0, 5));
    if (svgHSlider_) svgHSlider_->setBounds(cellBounds(1, 5, 2, 1));
}

void WidgetLibraryDemo::createWidgets() {
    auto* root = widgetContext_->root();

    // Create page containers
    float w = static_cast<float>(window_->width());
    float h = static_cast<float>(window_->height());
    mgfx::Rect fullBounds(0, 0, w, h);

    page0Container_ = root->createChild<mgfx::Container>(fullBounds);
    page1Container_ = root->createChild<mgfx::Container>(fullBounds);
    page1Container_->setHidden(true);  // Start on page 0 (Vector controls)
    currentPage_ = 0;

    createPage0Widgets();
    createPage1Widgets();

#ifndef NDEBUG
    std::cout << "Widget Library Demo initialized!\n";
    std::cout << "  - Page 0: Vector controls\n";
    std::cout << "  - Page 1: Bitmap & SVG controls\n";
    std::cout << "  - Use Style Panel to switch pages\n";
#endif
}

void WidgetLibraryDemo::createPage0Widgets() {
    // Common styles using theme colors
    const auto& colors = mgfx::theme::current();

    mgfx::VectorStyle greenStyle;
    greenStyle.fgColor = colors.green;
    greenStyle.bgColor = colors.surface;
    greenStyle.roundness = 1.0f;

    mgfx::VectorStyle blueStyle;
    blueStyle.fgColor = colors.blue;
    blueStyle.bgColor = colors.surface;
    blueStyle.roundness = 1.0f;

    mgfx::VectorStyle redStyle;
    redStyle.fgColor = colors.red;
    redStyle.bgColor = colors.surface;
    redStyle.roundness = 0.5f;

    mgfx::VectorStyle purpleStyle;
    purpleStyle.fgColor = colors.purple;
    purpleStyle.bgColor = colors.surface;
    purpleStyle.roundness = 0.5f;

    mgfx::VectorStyle yellowStyle;
    yellowStyle.fgColor = colors.yellow;
    yellowStyle.bgColor = colors.surfaceAlt;
    yellowStyle.roundness = 0.3f;

    mgfx::VectorStyle tealStyle;
    tealStyle.fgColor = colors.cyan;
    tealStyle.bgColor = colors.surfaceAlt;
    tealStyle.roundness = 0.3f;

    // ─────────────────────────────────────────────────────────────────────────
    // Row 0: Basic Controls - Label, Button, Toggle, LED
    // ─────────────────────────────────────────────────────────────────────────
    titleLabel_ = page0Container_->createChild<mgfx::VectorLabel>(cellBounds(0, 0, 2, 1), "MGFX Widget Library");
    titleLabel_->setFont("bold 18px sans-serif");
    titleLabel_->setName("title-label");
    greenStyle.textColor = colors.text;
    titleLabel_->setStyle(greenStyle);

    button_ = page0Container_->createChild<mgfx::VectorButton>(cellBounds(2, 0));
    button_->setStyle(blueStyle);
    button_->setName("button");
    button_->setActionFunc([this](mgfx::Widget*) {
        if (led_) led_->toggle();
        std::cout << "Button pressed!\n";
    });

    toggle_ = page0Container_->createChild<mgfx::VectorToggle>(cellBounds(3, 0), mgfx::ParameterWidget::kNoParameter, "OFF", "ON");
    toggle_->setStyle(greenStyle);
    toggle_->setName("toggle");

    led_ = page0Container_->createChild<mgfx::VectorLED>(cellBounds(4, 0));
    led_->setOnColor(colors.green);
    led_->setOn(true);
    led_->setName("led");

    // ─────────────────────────────────────────────────────────────────────────
    // Row 1: Knobs (5 different styles)
    // ─────────────────────────────────────────────────────────────────────────
    knob1_ = page0Container_->createChild<mgfx::VectorKnob>(cellBounds(0, 1));
    knob1_->setStyle(greenStyle);
    knob1_->setValue(0.75);
    knob1_->setName("knob-green");

    knob2_ = page0Container_->createChild<mgfx::VectorKnob>(cellBounds(1, 1));
    knob2_->setStyle(blueStyle);
    knob2_->setValue(0.5);
    knob2_->setName("knob-blue");

    knob3_ = page0Container_->createChild<mgfx::VectorKnob>(cellBounds(2, 1));
    knob3_->setStyle(redStyle);
    knob3_->setValue(0.25);
    knob3_->setName("knob-red");

    knob4_ = page0Container_->createChild<mgfx::VectorKnob>(cellBounds(3, 1));
    knob4_->setStyle(purpleStyle);
    knob4_->setValue(0.6);
    knob4_->setName("knob-purple");

    knob5_ = page0Container_->createChild<mgfx::VectorKnob>(cellBounds(4, 1));
    knob5_->setStyle(yellowStyle);
    knob5_->setValue(0.9);
    knob5_->setName("knob-yellow");

    // ─────────────────────────────────────────────────────────────────────────
    // Row 2: Sliders (vertical, horizontal, range)
    // ─────────────────────────────────────────────────────────────────────────
    vSlider1_ = page0Container_->createChild<mgfx::VectorSlider>(cellBounds(0, 2));
    vSlider1_->setStyle(greenStyle);
    vSlider1_->setValue(0.7);
    vSlider1_->setName("slider-vertical-1");

    hSlider1_ = page0Container_->createChild<mgfx::VectorSlider>(cellBounds(1, 2));
    hSlider1_->setStyle(blueStyle);
    hSlider1_->setDirection(mgfx::SliderBase::Direction::Horizontal);
    hSlider1_->setValue(0.5);
    hSlider1_->setName("slider-horizontal");

    rangeSlider_ = page0Container_->createChild<mgfx::VectorRangeSlider>(cellBounds(2, 2));
    rangeSlider_->setStyle(redStyle);
    rangeSlider_->setLowValue(0.2);
    rangeSlider_->setHighValue(0.8);
    rangeSlider_->setName("slider-range");

    vSlider2_ = page0Container_->createChild<mgfx::VectorSlider>(cellBounds(3, 2));
    vSlider2_->setStyle(purpleStyle);
    vSlider2_->setValue(0.4);
    vSlider2_->setName("slider-vertical-2");

    vSlider3_ = page0Container_->createChild<mgfx::VectorSlider>(cellBounds(4, 2));
    vSlider3_->setStyle(tealStyle);
    vSlider3_->setValue(0.6);
    vSlider3_->setName("slider-vertical-3");

    // ─────────────────────────────────────────────────────────────────────────
    // Row 3: Switches (basic, tabs, radio)
    // ─────────────────────────────────────────────────────────────────────────
    switch1_ = page0Container_->createChild<mgfx::VectorSwitch>(cellBounds(0, 3), mgfx::ParameterWidget::kNoParameter, 3);
    switch1_->setStyle(greenStyle);
    switch1_->setName("switch-3way");

    tabSwitchH_ = page0Container_->createChild<mgfx::VectorTabSwitch>(cellBounds(1, 3));
    tabSwitchH_->setStyle(blueStyle);
    tabSwitchH_->setLabels({"A", "B", "C"});
    tabSwitchH_->setName("tab-switch-h");

    radioButtons_ = page0Container_->createChild<mgfx::VectorRadioButton>(cellBounds(2, 3));
    radioButtons_->setStyle(redStyle);
    radioButtons_->setLabels({"1", "2", "3"});
    radioButtons_->setName("radio-buttons");

    tabSwitchV_ = page0Container_->createChild<mgfx::VectorTabSwitch>(cellBounds(3, 3));
    tabSwitchV_->setStyle(purpleStyle);
    tabSwitchV_->setLabels({"X", "Y"});
    tabSwitchV_->setLayout(mgfx::VectorTabSwitch::Layout::Vertical);
    tabSwitchV_->setName("tab-switch-v");

    switch2_ = page0Container_->createChild<mgfx::VectorSwitch>(cellBounds(4, 3), mgfx::ParameterWidget::kNoParameter, 2);
    switch2_->setStyle(yellowStyle);
    switch2_->setName("switch-2way");

    // ─────────────────────────────────────────────────────────────────────────
    // Row 4: 2D Controls & Input (XY Pad, Color Swatch, Number Box, Caption)
    // ─────────────────────────────────────────────────────────────────────────
    xyPad_ = page0Container_->createChild<mgfx::VectorXYPad>(cellBounds(0, 4, 2, 1));
    xyPad_->setStyle(blueStyle);
    xyPad_->setValueX(0.5);
    xyPad_->setValueY(0.5);
    xyPad_->setName("xy-pad");

    colorSwatch_ = page0Container_->createChild<mgfx::VectorColorSwatch>(cellBounds(2, 4));
    colorSwatch_->setColumns(4);
    colorSwatch_->setName("color-swatch");

    numberBox_ = page0Container_->createChild<mgfx::VectorNumberBox>(cellBounds(3, 4));
    numberBox_->setStyle(greenStyle);
    numberBox_->setValue(0.5);
    numberBox_->setUnit("%");
    numberBox_->setName("number-box");

    caption_ = page0Container_->createChild<mgfx::VectorCaption>(cellBounds(4, 4));
    caption_->setStyle(tealStyle);
    caption_->setValue(0.75);
    caption_->setName("caption");

    // ─────────────────────────────────────────────────────────────────────────
    // Row 5: Meters
    // ─────────────────────────────────────────────────────────────────────────
    meter1_ = page0Container_->createChild<mgfx::VectorMeter>(cellBounds(0, 5));
    meter1_->setStyle(greenStyle);
    meter1_->setName("meter-1");

    ledMeter_ = page0Container_->createChild<mgfx::VectorLEDMeter>(cellBounds(1, 5), 10);
    ledMeter_->setStyle(blueStyle);
    ledMeter_->setName("led-meter");

    peakAvgMeter_ = page0Container_->createChild<mgfx::VectorPeakAvgMeter>(cellBounds(2, 5));
    peakAvgMeter_->setStyle(redStyle);
    peakAvgMeter_->setName("peak-avg-meter");

    meter2_ = page0Container_->createChild<mgfx::VectorMeter>(cellBounds(3, 5));
    meter2_->setStyle(purpleStyle);
    meter2_->setName("meter-2");

    meter3_ = page0Container_->createChild<mgfx::VectorMeter>(cellBounds(4, 5));
    meter3_->setStyle(yellowStyle);
    meter3_->setName("meter-3");

    // ─────────────────────────────────────────────────────────────────────────
    // Row 6: Visualization (Scope, Spectrum, Display)
    // ─────────────────────────────────────────────────────────────────────────
    scope_ = page0Container_->createChild<mgfx::VectorScope>(cellBounds(0, 6, 2, 1), 256);
    scope_->setStyle(greenStyle);
    scope_->setName("scope");

    spectrum_ = page0Container_->createChild<mgfx::VectorSpectrum>(cellBounds(2, 6, 2, 1), 64);
    spectrum_->setStyle(blueStyle);
    spectrum_->setName("spectrum");

    display_ = page0Container_->createChild<mgfx::VectorDisplay>(cellBounds(4, 6));
    display_->setStyle(tealStyle);
    display_->setName("display");

    // ─────────────────────────────────────────────────────────────────────────
    // Row 7: Keyboard (full width)
    // ─────────────────────────────────────────────────────────────────────────
    keyboard_ = page0Container_->createChild<mgfx::VectorKeyboard>(cellBounds(0, 7, 5, 1), 48, 25);
    keyboard_->setName("keyboard");
    keyboard_->setOnNoteOn([](int note, float vel) {
        std::cout << "Note On: " << note << " vel=" << vel << "\n";
    });
    keyboard_->setOnNoteOff([](int note, float /*vel*/) {
        std::cout << "Note Off: " << note << "\n";
    });
}

void WidgetLibraryDemo::createPage1Widgets() {
    const auto& colors = mgfx::theme::current();

    mgfx::VectorStyle labelStyle;
    labelStyle.fgColor = colors.blue;
    labelStyle.bgColor = colors.surface;
    labelStyle.textColor = colors.text;

    // Title label
    page1TitleLabel_ = page1Container_->createChild<mgfx::VectorLabel>(cellBounds(0, 0, 3, 1), "Bitmap & SVG Controls");
    page1TitleLabel_->setFont("bold 18px sans-serif");
    page1TitleLabel_->setStyle(labelStyle);

    // ─────────────────────────────────────────────────────────────────────────
    // Bitmap Controls
    // ─────────────────────────────────────────────────────────────────────────

    // Bitmap Knobs
    bitmapKnob1_ = page1Container_->createChild<mgfx::BitmapKnob>(cellBounds(0, 1));
    if (knobBitmap_) {
        bitmapKnob1_->setScaledBitmap(knobBitmap_, 60, 2.0f);  // 60 frames (5760/96), @2x scale
    }
    bitmapKnob1_->setValue(0.5);

    bitmapKnob2_ = page1Container_->createChild<mgfx::BitmapKnob>(cellBounds(1, 1));
    if (knobRotateBitmap_) {
        bitmapKnob2_->setScaledBitmap(knobRotateBitmap_, 1, 2.0f);  // Single frame rotation
    }
    bitmapKnob2_->setValue(0.75);

    // Bitmap Sliders
    bitmapVSlider_ = page1Container_->createChild<mgfx::BitmapSlider>(cellBounds(0, 2));
    if (sliderTrackBitmap_ && sliderHandleBitmap_) {
        bitmapVSlider_->setTrackBitmap(sliderTrackBitmap_, 2.0f);
        bitmapVSlider_->setHandleBitmap(sliderHandleBitmap_, 1, 2.0f);
    }
    bitmapVSlider_->setValue(0.6);

    bitmapHSlider_ = page1Container_->createChild<mgfx::BitmapSlider>(cellBounds(1, 2, 2, 1));
    bitmapHSlider_->setDirection(mgfx::SliderBase::Direction::Horizontal);
    if (sliderTrackBitmap_ && sliderHandleBitmap_) {
        bitmapHSlider_->setTrackBitmap(sliderTrackBitmap_, 2.0f);
        bitmapHSlider_->setHandleBitmap(sliderHandleBitmap_, 1, 2.0f);
    }
    bitmapHSlider_->setValue(0.4);

    // Bitmap Button
    bitmapButton_ = page1Container_->createChild<mgfx::BitmapButton>(cellBounds(0, 3));
    if (buttonBitmap_) {
        bitmapButton_->setStates(buttonBitmap_, 2.0f);
    }

    // Bitmap Switch
    bitmapSwitch_ = page1Container_->createChild<mgfx::BitmapSwitch>(cellBounds(1, 3));
    if (switchBitmap_) {
        bitmapSwitch_->setScaledBitmap(switchBitmap_, 2, 2.0f);  // 2 states
    }

    // ─────────────────────────────────────────────────────────────────────────
    // SVG Controls
    // ─────────────────────────────────────────────────────────────────────────

#ifdef MGFX_HAS_SVG
    // SVG Knobs
    svgKnob1_ = page1Container_->createChild<mgfx::SVGKnob>(cellBounds(0, 4));
    if (knobSVG_) {
        svgKnob1_->setSVG(knobSVG_);
    }
    svgKnob1_->setValue(0.5);

    svgKnob2_ = page1Container_->createChild<mgfx::SVGKnob>(cellBounds(1, 4));
    if (knobSVG_) {
        svgKnob2_->setSVG(knobSVG_);
        svgKnob2_->setRotationRange(360.f);  // Full rotation
    }
    svgKnob2_->setValue(0.75);

    // SVG Sliders
    svgVSlider_ = page1Container_->createChild<mgfx::SVGSlider>(cellBounds(0, 5));
    if (sliderTrackSVG_ && sliderHandleSVG_) {
        svgVSlider_->setTrackSVG(sliderTrackSVG_);
        svgVSlider_->setHandleSVG(sliderHandleSVG_);
    }
    svgVSlider_->setValue(0.6);

    svgHSlider_ = page1Container_->createChild<mgfx::SVGSlider>(cellBounds(1, 5, 2, 1));
    svgHSlider_->setDirection(mgfx::SliderBase::Direction::Horizontal);
    if (hsliderTrackSVG_ && hsliderHandleSVG_) {
        svgHSlider_->setTrackSVG(hsliderTrackSVG_);
        svgHSlider_->setHandleSVG(hsliderHandleSVG_);
    }
    svgHSlider_->setValue(0.4);
#endif
}

void WidgetLibraryDemo::updateMeters() {
    auto now = std::chrono::steady_clock::now();
    float t = std::chrono::duration<float>(now - startTime_).count();

    // Simulate audio meter values with some randomness
    std::uniform_real_distribution<float> dist(-3.f, 3.f);

    float base1 = -20.f + 15.f * std::sin(t * 2.f);
    float base2 = -25.f + 12.f * std::sin(t * 1.5f + 1.f);
    float base3 = -18.f + 18.f * std::sin(t * 2.5f + 2.f);

    if (meter1_) meter1_->setValue(base1 + dist(rng_));
    if (meter2_) meter2_->setValue(base2 + dist(rng_));
    if (meter3_) meter3_->setValue(base3 + dist(rng_));
    if (ledMeter_) ledMeter_->setValue(base1 + dist(rng_));
    if (peakAvgMeter_) peakAvgMeter_->setValues(base2 + dist(rng_), base2 - 6.f);

    // Update scope with simulated waveform
    if (scope_) {
        std::vector<float> samples(256);
        for (size_t i = 0; i < samples.size(); ++i) {
            float phase = t * 4.f + static_cast<float>(i) / samples.size() * 6.28f;
            samples[i] = 0.5f * std::sin(phase) + 0.3f * std::sin(phase * 2.1f);
        }
        scope_->pushSamples(samples.data(), samples.size());
    }

    // Update spectrum with simulated FFT data
    if (spectrum_) {
        std::vector<float> magnitudes(64);
        for (size_t i = 0; i < magnitudes.size(); ++i) {
            float freq = static_cast<float>(i) / magnitudes.size();
            magnitudes[i] = -60.f + 50.f * std::exp(-freq * 3.f) *
                           (1.f + 0.5f * std::sin(t * (1.f + freq * 2.f)));
        }
        spectrum_->setSpectrum(magnitudes.data(), magnitudes.size());
    }

    // Update rolling display
    if (display_) {
        float displayVal = 0.5f + 0.4f * std::sin(t * 0.5f);
        display_->pushValue(displayVal);
    }
}

namespace {
// Helper to convert float[3] RGB to uint32_t ARGB
uint32_t rgbToColor(const float* rgb) {
    uint8_t r = static_cast<uint8_t>(rgb[0] * 255.f);
    uint8_t g = static_cast<uint8_t>(rgb[1] * 255.f);
    uint8_t b = static_cast<uint8_t>(rgb[2] * 255.f);
    return 0xFF000000 | (r << 16) | (g << 8) | b;
}
} // namespace

void WidgetLibraryDemo::applyStyleToAllWidgets() {
    mgfx::VectorStyle style;
    style.fgColor = rgbToColor(fgColor_);
    style.bgColor = rgbToColor(bgColor_);
    style.frameColor = rgbToColor(frameColor_);
    style.textColor = rgbToColor(textColor_);
    style.roundness = roundness_;
    style.frameThickness = frameThickness_;
    style.shadowOffset = shadowOffset_;
    style.drawFrame = showFrame_;
    style.drawShadow = showShadow_;

    // Apply to all vector widgets
    // Row 0
    if (titleLabel_) titleLabel_->setStyle(style);
    if (button_) button_->setStyle(style);
    if (toggle_) toggle_->setStyle(style);

    // Row 1: Knobs
    if (knob1_) knob1_->setStyle(style);
    if (knob2_) knob2_->setStyle(style);
    if (knob3_) knob3_->setStyle(style);
    if (knob4_) knob4_->setStyle(style);
    if (knob5_) knob5_->setStyle(style);

    // Row 2: Sliders
    if (vSlider1_) vSlider1_->setStyle(style);
    if (hSlider1_) hSlider1_->setStyle(style);
    if (rangeSlider_) rangeSlider_->setStyle(style);
    if (vSlider2_) vSlider2_->setStyle(style);
    if (vSlider3_) vSlider3_->setStyle(style);

    // Row 3: Switches
    if (switch1_) switch1_->setStyle(style);
    if (tabSwitchH_) tabSwitchH_->setStyle(style);
    if (radioButtons_) radioButtons_->setStyle(style);
    if (tabSwitchV_) tabSwitchV_->setStyle(style);
    if (switch2_) switch2_->setStyle(style);

    // Row 4: 2D & Input
    if (xyPad_) xyPad_->setStyle(style);
    if (colorSwatch_) colorSwatch_->setStyle(style);
    if (numberBox_) numberBox_->setStyle(style);
    if (caption_) caption_->setStyle(style);

    // Row 5: Meters
    if (meter1_) meter1_->setStyle(style);
    if (ledMeter_) ledMeter_->setStyle(style);
    if (peakAvgMeter_) peakAvgMeter_->setStyle(style);
    if (meter2_) meter2_->setStyle(style);
    if (meter3_) meter3_->setStyle(style);

    // Row 6: Visualization
    if (scope_) scope_->setStyle(style);
    if (spectrum_) spectrum_->setStyle(style);
    if (display_) display_->setStyle(style);

    // Row 7: Keyboard - uses its own colors
    // (keyboard has specific white/black key colors)
}

void WidgetLibraryDemo::drawStylePanel() {
#ifdef MGFX_HAS_IMGUI
    ImGui::SetNextWindowPos(ImVec2(10, 10), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(280, 450), ImGuiCond_FirstUseEver);

    if (ImGui::Begin("Style Panel")) {
        // Theme switching
        ImGui::Text("Theme");
        ImGui::SameLine();
        if (ImGui::Button("Dark")) {
            mgfx::theme::setTheme("dark");
            // Update color pickers to match theme
            const auto& c = mgfx::theme::current();
            fgColor_[0] = ((c.accent >> 16) & 0xFF) / 255.f;
            fgColor_[1] = ((c.accent >> 8) & 0xFF) / 255.f;
            fgColor_[2] = (c.accent & 0xFF) / 255.f;
            bgColor_[0] = ((c.surface >> 16) & 0xFF) / 255.f;
            bgColor_[1] = ((c.surface >> 8) & 0xFF) / 255.f;
            bgColor_[2] = (c.surface & 0xFF) / 255.f;
            textColor_[0] = ((c.text >> 16) & 0xFF) / 255.f;
            textColor_[1] = ((c.text >> 8) & 0xFF) / 255.f;
            textColor_[2] = (c.text & 0xFF) / 255.f;
            applyStyleToAllWidgets();
        }
        ImGui::SameLine();
        if (ImGui::Button("Light")) {
            mgfx::theme::setTheme("light");
            // Update color pickers to match theme
            const auto& c = mgfx::theme::current();
            fgColor_[0] = ((c.accent >> 16) & 0xFF) / 255.f;
            fgColor_[1] = ((c.accent >> 8) & 0xFF) / 255.f;
            fgColor_[2] = (c.accent & 0xFF) / 255.f;
            bgColor_[0] = ((c.surface >> 16) & 0xFF) / 255.f;
            bgColor_[1] = ((c.surface >> 8) & 0xFF) / 255.f;
            bgColor_[2] = (c.surface & 0xFF) / 255.f;
            textColor_[0] = ((c.text >> 16) & 0xFF) / 255.f;
            textColor_[1] = ((c.text >> 8) & 0xFF) / 255.f;
            textColor_[2] = (c.text & 0xFF) / 255.f;
            applyStyleToAllWidgets();
        }
        ImGui::Separator();

        // Page switching
        ImGui::Text("Page");
        ImGui::SameLine();
        if (ImGui::RadioButton("Vector", currentPage_ == 0)) {
            switchToPage(0);
        }
        ImGui::SameLine();
        if (ImGui::RadioButton("Bitmap/SVG", currentPage_ == 1)) {
            switchToPage(1);
        }
        ImGui::Separator();

        ImGui::Text("Widget Style Controls");
        ImGui::Separator();

        bool changed = false;

        // Colors section (only for page 0)
        if (ImGui::CollapsingHeader("Colors", ImGuiTreeNodeFlags_DefaultOpen)) {
            changed |= ImGui::ColorEdit3("Foreground", fgColor_);
            changed |= ImGui::ColorEdit3("Background", bgColor_);
            changed |= ImGui::ColorEdit3("Frame", frameColor_);
            changed |= ImGui::ColorEdit3("Text", textColor_);
        }

        // Shape section
        if (ImGui::CollapsingHeader("Shape", ImGuiTreeNodeFlags_DefaultOpen)) {
            changed |= ImGui::SliderFloat("Roundness", &roundness_, 0.0f, 1.0f);
            changed |= ImGui::SliderFloat("Frame Width", &frameThickness_, 0.5f, 5.0f);
            changed |= ImGui::SliderFloat("Shadow Offset", &shadowOffset_, 0.0f, 10.0f);
        }

        // Toggles section
        if (ImGui::CollapsingHeader("Options", ImGuiTreeNodeFlags_DefaultOpen)) {
            changed |= ImGui::Checkbox("Show Frame", &showFrame_);
            changed |= ImGui::Checkbox("Show Shadow", &showShadow_);
        }

        // Apply changes
        if (changed) {
            applyStyleToAllWidgets();
        }

        ImGui::Separator();

        // Presets
        if (ImGui::CollapsingHeader("Presets")) {
            if (ImGui::Button("Green Theme")) {
                fgColor_[0] = 0.18f; fgColor_[1] = 0.8f; fgColor_[2] = 0.44f;
                bgColor_[0] = 0.17f; bgColor_[1] = 0.24f; bgColor_[2] = 0.31f;
                roundness_ = 0.5f;
                applyStyleToAllWidgets();
            }
            ImGui::SameLine();
            if (ImGui::Button("Blue Theme")) {
                fgColor_[0] = 0.2f; fgColor_[1] = 0.6f; fgColor_[2] = 0.86f;
                bgColor_[0] = 0.15f; bgColor_[1] = 0.2f; bgColor_[2] = 0.3f;
                roundness_ = 0.3f;
                applyStyleToAllWidgets();
            }
            if (ImGui::Button("Red Theme")) {
                fgColor_[0] = 0.9f; fgColor_[1] = 0.3f; fgColor_[2] = 0.24f;
                bgColor_[0] = 0.2f; bgColor_[1] = 0.15f; bgColor_[2] = 0.15f;
                roundness_ = 0.2f;
                applyStyleToAllWidgets();
            }
            ImGui::SameLine();
            if (ImGui::Button("Purple Theme")) {
                fgColor_[0] = 0.61f; fgColor_[1] = 0.35f; fgColor_[2] = 0.71f;
                bgColor_[0] = 0.18f; bgColor_[1] = 0.15f; bgColor_[2] = 0.25f;
                roundness_ = 0.7f;
                applyStyleToAllWidgets();
            }
            if (ImGui::Button("Flat Theme")) {
                roundness_ = 0.0f;
                frameThickness_ = 1.0f;
                showShadow_ = false;
                applyStyleToAllWidgets();
            }
            ImGui::SameLine();
            if (ImGui::Button("Rounded Theme")) {
                roundness_ = 1.0f;
                frameThickness_ = 2.0f;
                showShadow_ = true;
                shadowOffset_ = 3.0f;
                applyStyleToAllWidgets();
            }
        }

        ImGui::Separator();
        ImGui::Text("FPS: %.1f", ImGui::GetIO().Framerate);
    }
    ImGui::End();
#endif
}

void WidgetLibraryDemo::onRender(SkCanvas* skCanvas) {
    // Update meter simulations
    updateMeters();

    // Apply display scale for HiDPI support
    // Use actual pixel/logical ratio to handle Windows DPI virtualization
    float displayScale = window_->displayScale();
    float actualRatio = static_cast<float>(window_->pixelWidth()) / window_->width();
    float scale = (actualRatio > 1.01f) ? displayScale : 1.0f;
    skCanvas->save();
    skCanvas->scale(scale, scale);

    mgfx::Canvas2D ctx(skCanvas);

    float w = static_cast<float>(window_->width());
    float h = static_cast<float>(window_->height());

    // Clear with theme background
    ctx.setFillStyle(mgfx::theme::background());
    ctx.fillRect(0, 0, w, h);

    // Draw all widgets
    if (widgetContext_) {
        widgetContext_->drawAll(ctx);
    }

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

void WidgetLibraryDemo::onEvent(const mgfx::Event& event) {
    if (!widgetContext_) return;

    switch (event.type) {
        case mgfx::Event::Type::WindowResized:
            updateLayout();
            break;

        case mgfx::Event::Type::MouseMotion: {
            mgfx::Modifiers mods;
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
