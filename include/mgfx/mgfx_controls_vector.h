#pragma once

// MGFX Vector Control Rendering
//
// Template mixin that adds vector graphics rendering to control base classes.
// Similar to iPlug2's IVectorBase but with Canvas2D (HTML5-style) rendering.
//
// Usage:
//   class MyKnob : public VectorMixin<KnobBase> {
//       void draw(Canvas2D& canvas) override {
//           drawBackground(canvas);
//           drawArc(canvas, value());
//           drawFrame(canvas);
//       }
//   };
//
//   // Or use pre-built controls:
//   auto* knob = container->createChild<VectorKnob>(bounds, paramIdx);
//   knob->style().fgColor = 0xFF3498DB;

#include "mgfx_canvas.h"
#include "mgfx_controls.h"

#include <cmath>

namespace mgfx {

// ─────────────────────────────────────────────────────────────────────────────
// VectorStyle - Configurable Appearance
// ─────────────────────────────────────────────────────────────────────────────

/// Style configuration for vector-rendered controls.
/// Colors are ARGB uint32_t values.
struct VectorStyle {
    // Colors (ARGB format)
    uint32_t bgColor = 0xFF1A1A1A;        // Background
    uint32_t fgColor = 0xFF3498DB;        // Foreground/active
    uint32_t frameColor = 0xFF888888;     // Border
    uint32_t textColor = 0xFFFFFFFF;      // Text
    uint32_t highlightColor = 0x33FFFFFF; // Hover highlight
    uint32_t shadowColor = 0x80000000;    // Drop shadow

    // Geometry
    float frameThickness = 1.f;
    float roundness = 0.1f;        // 0-1, corner rounding as fraction of min dimension
    float shadowOffset = 2.f;
    float shadowBlur = 4.f;

    // Features
    bool drawFrame = true;
    bool drawShadow = false;
    bool showValueOnDrag = true;

    // Knob-specific
    float knobAngleStart = 225.f;  // Degrees from top, clockwise (7 o'clock)
    float knobAngleEnd = 495.f;    // Full sweep to 5 o'clock (270° range)
    float knobIndicatorLength = 0.3f; // As fraction of radius
    float knobTrackWidth = 4.f;

    // Slider-specific
    float sliderTrackWidth = 4.f;
    float sliderHandleRadius = 8.f;

    /// Create a copy with modified foreground color.
    VectorStyle withFgColor(uint32_t c) const {
        VectorStyle s = *this;
        s.fgColor = c;
        return s;
    }

    /// Create a copy with modified roundness.
    VectorStyle withRoundness(float r) const {
        VectorStyle s = *this;
        s.roundness = r;
        return s;
    }
};

// ─────────────────────────────────────────────────────────────────────────────
// VectorMixin - Template Mixin for Vector Rendering
// ─────────────────────────────────────────────────────────────────────────────

/// Template mixin that adds vector rendering capabilities to a control base.
///
/// Provides style configuration and helper drawing methods.
/// Subclasses implement draw() using these helpers.
template<typename Base>
class VectorMixin : public Base {
public:
    using Base::Base;

    // ─────────────────────────────────────────────────────────────────────────
    // Style Access
    // ─────────────────────────────────────────────────────────────────────────

    const VectorStyle& style() const { return mStyle; }
    VectorStyle& style() { return mStyle; }
    void setStyle(const VectorStyle& s) { mStyle = s; this->setDirty(); }

    // ─────────────────────────────────────────────────────────────────────────
    // Drawing Helpers
    // ─────────────────────────────────────────────────────────────────────────

    /// Calculate corner radius based on bounds and roundness.
    float cornerRadius() const {
        float minDim = std::min(this->bounds().width(), this->bounds().height());
        return minDim * mStyle.roundness * 0.5f;
    }

    /// Calculate corner radius for a specific rect.
    float cornerRadius(const Rect& r) const {
        float minDim = std::min(r.width(), r.height());
        return minDim * mStyle.roundness * 0.5f;
    }

    /// Draw background with optional rounded corners.
    void drawBackground(Canvas2D& canvas, const Rect& r) {
        canvas.setFillStyle(mStyle.bgColor);
        float cr = cornerRadius(r);
        canvas.beginPath();
        if (cr > 0) {
            canvas.roundRect(r.left, r.top, r.width(), r.height(), cr);
        } else {
            canvas.rect(r.left, r.top, r.width(), r.height());
        }
        canvas.fill();
    }

    void drawBackground(Canvas2D& canvas) {
        drawBackground(canvas, this->bounds());
    }

    /// Draw frame/border.
    void drawFrame(Canvas2D& canvas, const Rect& r) {
        if (!mStyle.drawFrame) return;

        canvas.setStrokeStyle(mStyle.frameColor);
        canvas.setLineWidth(mStyle.frameThickness);
        float cr = cornerRadius(r);
        canvas.beginPath();
        if (cr > 0) {
            canvas.roundRect(r.left, r.top, r.width(), r.height(), cr);
        } else {
            canvas.rect(r.left, r.top, r.width(), r.height());
        }
        canvas.stroke();
    }

    void drawFrame(Canvas2D& canvas) {
        drawFrame(canvas, this->bounds());
    }

    /// Push a clip region with rounded corners (call popClip after drawing content).
    void pushClip(Canvas2D& canvas, const Rect& r) {
        canvas.save();
        float cr = cornerRadius(r);
        canvas.beginPath();
        if (cr > 0) {
            canvas.roundRect(r.left, r.top, r.width(), r.height(), cr);
        } else {
            canvas.rect(r.left, r.top, r.width(), r.height());
        }
        canvas.clip();
    }

    void pushClip(Canvas2D& canvas) {
        pushClip(canvas, this->bounds());
    }

    /// Pop the clip region (restores canvas state).
    void popClip(Canvas2D& canvas) {
        canvas.restore();
    }

    /// Draw highlight overlay (for hover/focus states).
    void drawHighlight(Canvas2D& canvas, const Rect& r) {
        canvas.setFillStyle(mStyle.highlightColor);
        float cr = cornerRadius(r);
        canvas.beginPath();
        if (cr > 0) {
            canvas.roundRect(r.left, r.top, r.width(), r.height(), cr);
        } else {
            canvas.rect(r.left, r.top, r.width(), r.height());
        }
        canvas.fill();
    }

    void drawHighlight(Canvas2D& canvas) {
        drawHighlight(canvas, this->bounds());
    }

    /// Draw an arc (for knobs).
    /// @param startAngle Start angle in degrees (0 = right, counterclockwise)
    /// @param endAngle End angle in degrees
    /// @param thickness Arc line thickness
    void drawArc(Canvas2D& canvas, float startAngle, float endAngle,
                 float thickness, uint32_t color) {
        Rect r = this->bounds();
        float cx = r.midX();
        float cy = r.midY();
        float radius = std::min(r.width(), r.height()) * 0.5f - thickness * 0.5f - 2.f;

        canvas.setStrokeStyle(color);
        canvas.setLineWidth(thickness);
        canvas.setLineCap(LineCap::Round);

        // Convert to radians
        float startRad = (startAngle - 90.f) * 3.14159f / 180.f;
        float endRad = (endAngle - 90.f) * 3.14159f / 180.f;

        canvas.beginPath();
        canvas.arc(cx, cy, radius, startRad, endRad, false);
        canvas.stroke();
    }

    /// Draw a knob indicator line.
    void drawKnobIndicator(Canvas2D& canvas, double value, float thickness, uint32_t color) {
        Rect r = this->bounds();
        float cx = r.midX();
        float cy = r.midY();
        float radius = std::min(r.width(), r.height()) * 0.5f - 4.f;

        float angle = mStyle.knobAngleStart +
                      static_cast<float>(value) * (mStyle.knobAngleEnd - mStyle.knobAngleStart);
        float rad = (angle - 90.f) * 3.14159f / 180.f;

        float innerRadius = radius * (1.f - mStyle.knobIndicatorLength);
        float x1 = cx + std::cos(rad) * innerRadius;
        float y1 = cy + std::sin(rad) * innerRadius;
        float x2 = cx + std::cos(rad) * radius;
        float y2 = cy + std::sin(rad) * radius;

        canvas.setStrokeStyle(color);
        canvas.setLineWidth(thickness);
        canvas.setLineCap(LineCap::Round);
        canvas.beginPath();
        canvas.moveTo(x1, y1);
        canvas.lineTo(x2, y2);
        canvas.stroke();
    }

protected:
    VectorStyle mStyle;
};

// ─────────────────────────────────────────────────────────────────────────────
// Ready-to-Use Vector Controls
// ─────────────────────────────────────────────────────────────────────────────

/// Vector-rendered rotary knob control.
class MGFX_API VectorKnob : public VectorMixin<KnobBase> {
public:
    explicit VectorKnob(const Rect& bounds, int paramIdx = kNoParameter);

    void draw(Canvas2D& canvas) override;
};

/// Vector-rendered linear slider control.
class MGFX_API VectorSlider : public VectorMixin<SliderBase> {
public:
    explicit VectorSlider(const Rect& bounds, int paramIdx = kNoParameter);

    void draw(Canvas2D& canvas) override;
};

/// Vector-rendered momentary button.
class MGFX_API VectorButton : public VectorMixin<ButtonBase> {
public:
    explicit VectorButton(const Rect& bounds, const std::string& label = "");

    const std::string& label() const { return mLabel; }
    void setLabel(const std::string& label) { mLabel = label; setDirty(); }

    void draw(Canvas2D& canvas) override;

private:
    std::string mLabel;
};

/// Vector-rendered toggle switch.
class MGFX_API VectorSwitch : public VectorMixin<SwitchBase> {
public:
    explicit VectorSwitch(const Rect& bounds, int paramIdx = kNoParameter,
                          int numStates = 2);

    void draw(Canvas2D& canvas) override;
};

// ─────────────────────────────────────────────────────────────────────────────
// VectorLabel - Static Text Display
// ─────────────────────────────────────────────────────────────────────────────

/// Vector-rendered text label.
class MGFX_API VectorLabel : public VectorMixin<Widget> {
public:
    explicit VectorLabel(const Rect& bounds, const std::string& text = "");

    const std::string& text() const { return mText; }
    void setText(const std::string& text) { mText = text; setDirty(); }

    const std::string& font() const { return mFont; }
    void setFont(const std::string& font) { mFont = font; setDirty(); }

    TextAlign textAlign() const { return mTextAlign; }
    void setTextAlign(TextAlign align) { mTextAlign = align; setDirty(); }

    void draw(Canvas2D& canvas) override;

private:
    std::string mText;
    std::string mFont = "14px sans-serif";
    TextAlign mTextAlign = TextAlign::Left;
};

// ─────────────────────────────────────────────────────────────────────────────
// VectorToggle - On/Off Toggle with Labels
// ─────────────────────────────────────────────────────────────────────────────

/// Vector-rendered toggle switch with customizable labels.
class MGFX_API VectorToggle : public VectorMixin<SwitchBase> {
public:
    explicit VectorToggle(const Rect& bounds, int paramIdx = kNoParameter,
                          const std::string& offText = "OFF",
                          const std::string& onText = "ON");

    const std::string& offText() const { return mOffText; }
    const std::string& onText() const { return mOnText; }
    void setLabels(const std::string& offText, const std::string& onText);

    void draw(Canvas2D& canvas) override;

private:
    std::string mOffText;
    std::string mOnText;
};

// ─────────────────────────────────────────────────────────────────────────────
// VectorTabSwitch - Tab Button Selector
// ─────────────────────────────────────────────────────────────────────────────

/// Vector-rendered tab selector with multiple options.
class MGFX_API VectorTabSwitch : public VectorMixin<SwitchBase> {
public:
    enum class Layout { Horizontal, Vertical };

    explicit VectorTabSwitch(const Rect& bounds, int paramIdx = kNoParameter,
                             const std::vector<std::string>& labels = {});

    const std::vector<std::string>& labels() const { return mLabels; }
    void setLabels(const std::vector<std::string>& labels);

    Layout layout() const { return mLayout; }
    void setLayout(Layout layout) { mLayout = layout; setDirty(); }

    void draw(Canvas2D& canvas) override;
    bool onMouseDown(float x, float y, MouseButton btn, Modifiers mods) override;

private:
    Rect tabBounds(int index) const;

    std::vector<std::string> mLabels;
    Layout mLayout = Layout::Horizontal;
};

// ─────────────────────────────────────────────────────────────────────────────
// VectorRadioButton - Radio Button Group
// ─────────────────────────────────────────────────────────────────────────────

/// Vector-rendered radio button group.
class MGFX_API VectorRadioButton : public VectorMixin<SwitchBase> {
public:
    enum class Layout { Horizontal, Vertical };

    explicit VectorRadioButton(const Rect& bounds, int paramIdx = kNoParameter,
                               const std::vector<std::string>& labels = {});

    const std::vector<std::string>& labels() const { return mLabels; }
    void setLabels(const std::vector<std::string>& labels);

    Layout layout() const { return mLayout; }
    void setLayout(Layout layout) { mLayout = layout; setDirty(); }

    float radioSize() const { return mRadioSize; }
    void setRadioSize(float size) { mRadioSize = size; setDirty(); }

    void draw(Canvas2D& canvas) override;
    bool onMouseDown(float x, float y, MouseButton btn, Modifiers mods) override;

private:
    Rect optionBounds(int index) const;

    std::vector<std::string> mLabels;
    Layout mLayout = Layout::Vertical;
    float mRadioSize = 16.f;
};

// ─────────────────────────────────────────────────────────────────────────────
// VectorRangeSlider - Dual-Handle Range Slider
// ─────────────────────────────────────────────────────────────────────────────

/// Vector-rendered dual-handle range slider.
class MGFX_API VectorRangeSlider : public VectorMixin<RangeSliderBase> {
public:
    explicit VectorRangeSlider(const Rect& bounds, int paramIdxLow = kNoParameter,
                               int paramIdxHigh = kNoParameter);

    void draw(Canvas2D& canvas) override;
};

// ─────────────────────────────────────────────────────────────────────────────
// VectorXYPad - 2D Parameter Control
// ─────────────────────────────────────────────────────────────────────────────

/// Vector-rendered XY pad for controlling two parameters.
class MGFX_API VectorXYPad : public VectorMixin<XYPadBase> {
public:
    explicit VectorXYPad(const Rect& bounds, int paramIdxX = kNoParameter,
                         int paramIdxY = kNoParameter);

    void draw(Canvas2D& canvas) override;
};

// ─────────────────────────────────────────────────────────────────────────────
// VectorPanel - Visual Container with Title
// ─────────────────────────────────────────────────────────────────────────────

/// Vector-rendered container with optional title and frame.
class MGFX_API VectorPanel : public VectorMixin<Container> {
public:
    explicit VectorPanel(const Rect& bounds, const std::string& title = "");

    const std::string& title() const { return mTitle; }
    void setTitle(const std::string& title) { mTitle = title; setDirty(); }

    float titleHeight() const { return mTitleHeight; }
    void setTitleHeight(float h) { mTitleHeight = h; setDirty(); }

    /// Get the content area (bounds minus title bar)
    Rect contentBounds() const;

    void drawBackground(Canvas2D& canvas) override;
    void drawForeground(Canvas2D& canvas) override;

private:
    std::string mTitle;
    float mTitleHeight = 24.f;
};

// ─────────────────────────────────────────────────────────────────────────────
// VectorGroup - Invisible Grouping Container
// ─────────────────────────────────────────────────────────────────────────────

/// Invisible container for grouping widgets.
class MGFX_API VectorGroup : public Container {
public:
    using Container::Container;

    /// No-op draw - completely invisible
    void draw(Canvas2D& canvas) override { Container::draw(canvas); }
};

} // namespace mgfx
