#pragma once

#include <mgfx/mgfx.h>
#include <mgfx/mgfx_widget.h>
#include <mgfx/mgfx_widget_context.h>
#include <mgfx/mgfx_controls.h>
#include <mgfx/mgfx_controls_vector.h>
#include <mgfx/mgfx_controls_bitmap.h>
#include <mgfx/mgfx_controls_svg.h>
#include <mgfx/mgfx_controls_meters.h>
#include <mgfx/mgfx_controls_text.h>
#include <mgfx/mgfx_controls_specialty.h>

#include <chrono>
#include <functional>
#include <memory>
#include <random>
#include <string>

namespace mgfx {
class Canvas2D;
}

/// Widget Library Demo - showcases all MGFX control types.
///
/// Layout: 5x8 grid covering knobs, sliders, buttons, switches, meters,
/// text controls, and specialty widgets like keyboard and color picker.
class WidgetLibraryDemo {
public:
    explicit WidgetLibraryDemo(mgfx::Context& ctx);
    ~WidgetLibraryDemo();

    // Non-copyable
    WidgetLibraryDemo(const WidgetLibraryDemo&) = delete;
    WidgetLibraryDemo& operator=(const WidgetLibraryDemo&) = delete;

    // Access widget context
    mgfx::WidgetContext* widgetContext() { return widgetContext_.get(); }

    // Get the Skia render callback
    using SkiaCallback = std::function<void(SkCanvas*)>;
    SkiaCallback getSkiaCallback() { return skiaCallback_; }

    // ImGui style panel
    void drawStylePanel();

private:
    void applyStyleToAllWidgets();
    void onRender(SkCanvas* canvas);
    void onEvent(const mgfx::Event& event);
    void createWidgets();
    void createPage0Widgets();  // Vector controls
    void createPage1Widgets();  // Bitmap & SVG controls
    void loadResources();
    void updateLayout();  // Recalculate all widget bounds for current window size
    void updatePage0Layout();
    void updatePage1Layout();
    void updateMeters();
    void switchToPage(int page);

    // Grid layout constants
    static constexpr int kCols = 5;
    static constexpr int kRows = 8;
    static constexpr float kMargin = 20.f;
    static constexpr float kSpacing = 10.f;

    // Helper to calculate cell bounds
    mgfx::Rect cellBounds(int col, int row, int colspan = 1, int rowspan = 1) const;

    mgfx::Window* window_;
    std::unique_ptr<mgfx::WidgetContext> widgetContext_;
    SkiaCallback skiaCallback_;
    std::unique_ptr<mgfx::ResourceManager> resources_;

    // Page system
    int currentPage_ = 0;
    mgfx::Container* page0Container_ = nullptr;  // Vector controls
    mgfx::Container* page1Container_ = nullptr;  // Bitmap & SVG controls

    // Timing for meter simulation
    std::chrono::steady_clock::time_point startTime_;
    std::mt19937 rng_;

    // Style panel state
    float fgColor_[3] = {0.18f, 0.8f, 0.44f};   // Green (#2ECC71)
    float bgColor_[3] = {0.17f, 0.24f, 0.31f};  // Dark blue (#2C3E50)
    float frameColor_[3] = {0.4f, 0.4f, 0.4f};
    float textColor_[3] = {1.0f, 1.0f, 1.0f};
    float roundness_ = 0.5f;
    float frameThickness_ = 1.5f;
    float shadowOffset_ = 2.0f;
    bool showFrame_ = true;
    bool showShadow_ = true;

    // Loaded resources
    sk_sp<SkImage> knobBitmap_;
    sk_sp<SkImage> knobRotateBitmap_;
    sk_sp<SkImage> sliderTrackBitmap_;
    sk_sp<SkImage> sliderHandleBitmap_;
    sk_sp<SkImage> buttonBitmap_;
    sk_sp<SkImage> switchBitmap_;
    std::shared_ptr<mgfx::SVGDocument> knobSVG_;
    std::shared_ptr<mgfx::SVGDocument> sliderTrackSVG_;
    std::shared_ptr<mgfx::SVGDocument> sliderHandleSVG_;
    std::shared_ptr<mgfx::SVGDocument> hsliderTrackSVG_;
    std::shared_ptr<mgfx::SVGDocument> hsliderHandleSVG_;

    // ─────────────────────────────────────────────────────────────────────────
    // Row 0: Basic Controls
    // ─────────────────────────────────────────────────────────────────────────
    mgfx::VectorLabel* titleLabel_ = nullptr;
    mgfx::VectorButton* button_ = nullptr;
    mgfx::VectorToggle* toggle_ = nullptr;
    mgfx::VectorLED* led_ = nullptr;

    // ─────────────────────────────────────────────────────────────────────────
    // Row 1: Knobs
    // ─────────────────────────────────────────────────────────────────────────
    mgfx::VectorKnob* knob1_ = nullptr;
    mgfx::VectorKnob* knob2_ = nullptr;
    mgfx::VectorKnob* knob3_ = nullptr;
    mgfx::VectorKnob* knob4_ = nullptr;
    mgfx::VectorKnob* knob5_ = nullptr;

    // ─────────────────────────────────────────────────────────────────────────
    // Row 2: Sliders
    // ─────────────────────────────────────────────────────────────────────────
    mgfx::VectorSlider* vSlider1_ = nullptr;
    mgfx::VectorSlider* hSlider1_ = nullptr;
    mgfx::VectorRangeSlider* rangeSlider_ = nullptr;
    mgfx::VectorSlider* vSlider2_ = nullptr;
    mgfx::VectorSlider* vSlider3_ = nullptr;

    // ─────────────────────────────────────────────────────────────────────────
    // Row 3: Switches
    // ─────────────────────────────────────────────────────────────────────────
    mgfx::VectorSwitch* switch1_ = nullptr;
    mgfx::VectorTabSwitch* tabSwitchH_ = nullptr;
    mgfx::VectorRadioButton* radioButtons_ = nullptr;
    mgfx::VectorTabSwitch* tabSwitchV_ = nullptr;
    mgfx::VectorSwitch* switch2_ = nullptr;

    // ─────────────────────────────────────────────────────────────────────────
    // Row 4: 2D & Input
    // ─────────────────────────────────────────────────────────────────────────
    mgfx::VectorXYPad* xyPad_ = nullptr;
    mgfx::VectorColorSwatch* colorSwatch_ = nullptr;
    mgfx::VectorNumberBox* numberBox_ = nullptr;
    mgfx::VectorCaption* caption_ = nullptr;

    // ─────────────────────────────────────────────────────────────────────────
    // Row 5: Meters
    // ─────────────────────────────────────────────────────────────────────────
    mgfx::VectorMeter* meter1_ = nullptr;
    mgfx::VectorLEDMeter* ledMeter_ = nullptr;
    mgfx::VectorPeakAvgMeter* peakAvgMeter_ = nullptr;
    mgfx::VectorMeter* meter2_ = nullptr;
    mgfx::VectorMeter* meter3_ = nullptr;

    // ─────────────────────────────────────────────────────────────────────────
    // Row 6: Visualization
    // ─────────────────────────────────────────────────────────────────────────
    mgfx::VectorScope* scope_ = nullptr;
    mgfx::VectorSpectrum* spectrum_ = nullptr;
    mgfx::VectorDisplay* display_ = nullptr;

    // ─────────────────────────────────────────────────────────────────────────
    // Row 7: Keyboard
    // ─────────────────────────────────────────────────────────────────────────
    mgfx::VectorKeyboard* keyboard_ = nullptr;

    // ─────────────────────────────────────────────────────────────────────────
    // Page 1: Bitmap & SVG Controls
    // ─────────────────────────────────────────────────────────────────────────
    mgfx::VectorLabel* page1TitleLabel_ = nullptr;

    // Bitmap controls
    mgfx::BitmapKnob* bitmapKnob1_ = nullptr;
    mgfx::BitmapKnob* bitmapKnob2_ = nullptr;
    mgfx::BitmapSlider* bitmapVSlider_ = nullptr;
    mgfx::BitmapSlider* bitmapHSlider_ = nullptr;
    mgfx::BitmapButton* bitmapButton_ = nullptr;
    mgfx::BitmapSwitch* bitmapSwitch_ = nullptr;

    // SVG controls
    mgfx::SVGKnob* svgKnob1_ = nullptr;
    mgfx::SVGKnob* svgKnob2_ = nullptr;
    mgfx::SVGSlider* svgVSlider_ = nullptr;
    mgfx::SVGSlider* svgHSlider_ = nullptr;
};
