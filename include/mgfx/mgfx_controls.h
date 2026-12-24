#pragma once

/**
 * @ingroup Widgets
 * @file mgfx_controls.h
 * @brief Base classes for parameter-bound UI controls
 *
 * Base classes for parameter-bound UI controls, modeled after iPlug2's control system
 * but with a cleaner C++17 API.
 *
 * Class hierarchy:
 * - Widget
 *   - ParameterWidget - Base for parameter-bound controls
 *     - KnobBase - Rotary/linear knob input
 *     - SliderBase - Linear slider input
 *     - SwitchBase - Toggle/multi-state switch
 *   - ButtonBase - Momentary button (not parameter-bound)
 */

#include "mgfx_param.h"
#include "mgfx_widget.h"
#include "mgfx_window.h"

#include <vector>

namespace mgfx {

// ─────────────────────────────────────────────────────────────────────────────
// ParameterWidget - Base for Parameter-Bound Controls
// ─────────────────────────────────────────────────────────────────────────────

/// Base class for widgets bound to audio plugin parameters.
///
/// Supports single or multi-parameter bindings, value synchronization with host,
/// fine control modifier, and value display.
class MGFX_API ParameterWidget : public Widget {
public:
    static constexpr int kNoParameter = -1;

    explicit ParameterWidget(const Rect& bounds, int paramIdx = kNoParameter);
    ~ParameterWidget() override;

    // ─────────────────────────────────────────────────────────────────────────
    // Parameter Binding
    // ─────────────────────────────────────────────────────────────────────────

    /// Get the primary parameter index.
    int paramIndex() const { return mValues.empty() ? kNoParameter : mValues[0].paramIdx; }

    /// Set the primary parameter index.
    void setParamIndex(int idx);

    /// Check if this widget has a parameter binding.
    bool hasParameter() const { return paramIndex() != kNoParameter; }

    /// Get the bound parameter (may be nullptr if not bound or no context).
    IParameter* parameter() const;

    /// Get parameter for a specific value index.
    IParameter* parameter(int valIdx) const;

    // ─────────────────────────────────────────────────────────────────────────
    // Multi-Parameter Support
    // ─────────────────────────────────────────────────────────────────────────

    /// Number of parameter values this widget controls.
    int numValues() const { return static_cast<int>(mValues.size()); }

    /// Add an additional parameter binding.
    void addParamIndex(int idx);

    /// Get parameter index for value at valIdx.
    int paramIndex(int valIdx) const;

    // ─────────────────────────────────────────────────────────────────────────
    // Value Access (Normalized 0-1)
    // ─────────────────────────────────────────────────────────────────────────

    /// Get the normalized value (0.0 to 1.0).
    double value(int valIdx = 0) const;

    /// Set the normalized value and notify host.
    void setValue(double v, int valIdx = 0);

    /// Set value without triggering host notification (for UI updates from host).
    void setValueFromHost(double v, int valIdx = 0);

    // ─────────────────────────────────────────────────────────────────────────
    // Fine Control
    // ─────────────────────────────────────────────────────────────────────────

    /// Default gearing multiplier for fine control.
    static constexpr double kDefaultGearing = 4.0;

    /// Get the gearing multiplier (higher = finer control).
    double gearing() const { return mGearing; }

    /// Set the gearing multiplier.
    void setGearing(double g) { mGearing = g; }

    /// Check if fine control modifier is active (Shift or Cmd/Ctrl).
    bool isFineControl(Modifiers mods) const;

    // ─────────────────────────────────────────────────────────────────────────
    // Gesture Tracking (for Automation)
    // ─────────────────────────────────────────────────────────────────────────

    /// Begin a parameter editing gesture.
    /// Call at start of interaction (e.g., mouse down).
    void beginEdit(int valIdx = 0);

    /// End a parameter editing gesture.
    /// Call at end of interaction (e.g., mouse up).
    void endEdit(int valIdx = 0);

    /// Check if currently editing a parameter.
    bool isEditing() const { return mIsEditing; }

    // ─────────────────────────────────────────────────────────────────────────
    // Display
    // ─────────────────────────────────────────────────────────────────────────

    /// Get formatted display string for current value.
    std::string displayString(int valIdx = 0) const;

    /// Whether to show value on hover.
    bool showsValueOnHover() const { return mShowValueOnHover; }
    void setShowValueOnHover(bool show) { mShowValueOnHover = show; }

protected:
    /// Called when value changes (for subclass notification).
    virtual void onValueChanged(int valIdx) { (void)valIdx; }

    /// Hide the pointer for a drag that starts at (x, y), and lock it in place
    /// where the platform supports that.
    void beginHiddenDrag(float x, float y);

    /// Show the pointer again, where the drag started. Harmless if not hidden.
    void endHiddenDrag();

    /// Send current value to host.
    void sendValueToHost(int valIdx = 0);

    struct ValueBinding {
        int paramIdx = kNoParameter;
        double value = 0.0;
    };
    std::vector<ValueBinding> mValues;

    double mGearing = kDefaultGearing;
    bool mIsEditing = false;
    bool mShowValueOnHover = true;

private:
    WindowRef mHiddenDragWindow;
    float mHiddenDragX = 0.f;  // in window coordinates
    float mHiddenDragY = 0.f;
};

// ─────────────────────────────────────────────────────────────────────────────
// KnobBase - Rotary/Linear Knob Input
// ─────────────────────────────────────────────────────────────────────────────

/// Base class for rotary and linear knob controls.
///
/// Supports vertical, horizontal, or rotary drag directions.
/// Subclasses implement draw() to render the knob.
class MGFX_API KnobBase : public ParameterWidget {
public:
    enum class Direction { Vertical, Horizontal, Rotary };

    explicit KnobBase(const Rect& bounds, int paramIdx = kNoParameter);
    ~KnobBase() override;

    // ─────────────────────────────────────────────────────────────────────────
    // Configuration
    // ─────────────────────────────────────────────────────────────────────────

    Direction direction() const { return mDirection; }
    void setDirection(Direction dir) { mDirection = dir; }

    /// Whether to hide the cursor and hold it in place during drag (true by
    /// default). Where it can't be held, it is moved back after the drag.
    bool hideCursorOnDrag() const { return mHideCursor; }
    void setHideCursorOnDrag(bool hide) { mHideCursor = hide; }

    /// Sensitivity for drag (pixels per full range).
    float sensitivity() const { return mSensitivity; }
    void setSensitivity(float sens) { mSensitivity = sens; }

    // ─────────────────────────────────────────────────────────────────────────
    // Events
    // ─────────────────────────────────────────────────────────────────────────

    bool onMouseDown(float x, float y, MouseButton btn, Modifiers mods) override;
    bool onMouseUp(float x, float y, MouseButton btn, Modifiers mods) override;
    void onMouseDrag(float x, float y, float dx, float dy, Modifiers mods) override;
    bool onMouseWheel(float x, float y, float dx, float dy, Modifiers mods) override;
    bool onKeyDown(WidgetKey key, Modifiers mods) override;

protected:
    Direction mDirection = Direction::Vertical;
    bool mHideCursor = true;
    float mSensitivity = 200.f;  // pixels for full value range
    double mDragStartValue = 0.0;
    float mDragStartX = 0.f;
    float mDragStartY = 0.f;
};

// ─────────────────────────────────────────────────────────────────────────────
// SliderBase - Linear Slider Input
// ─────────────────────────────────────────────────────────────────────────────

/// Base class for linear slider controls.
///
/// Provides track and handle positioning with configurable handle size.
/// Subclasses implement draw() to render the slider.
class MGFX_API SliderBase : public ParameterWidget {
public:
    enum class Direction { Vertical, Horizontal };

    explicit SliderBase(const Rect& bounds, int paramIdx = kNoParameter);
    ~SliderBase() override;

    // ─────────────────────────────────────────────────────────────────────────
    // Configuration
    // ─────────────────────────────────────────────────────────────────────────

    Direction direction() const { return mDirection; }
    void setDirection(Direction dir) { mDirection = dir; }

    float handleSize() const { return mHandleSize; }
    void setHandleSize(float size) { mHandleSize = size; }

    /// Whether to hide the cursor and hold it in place during drag (true by
    /// default). Where it can't be held, it is moved back after the drag.
    bool hideCursorOnDrag() const { return mHideCursor; }
    void setHideCursorOnDrag(bool hide) { mHideCursor = hide; }

    // ─────────────────────────────────────────────────────────────────────────
    // Geometry Helpers
    // ─────────────────────────────────────────────────────────────────────────

    /// Get the track area (where handle slides).
    Rect trackBounds() const;

    /// Get the current handle position.
    Rect handleBounds() const;

    // ─────────────────────────────────────────────────────────────────────────
    // Events
    // ─────────────────────────────────────────────────────────────────────────

    bool onMouseDown(float x, float y, MouseButton btn, Modifiers mods) override;
    bool onMouseUp(float x, float y, MouseButton btn, Modifiers mods) override;
    void onMouseDrag(float x, float y, float dx, float dy, Modifiers mods) override;
    bool onMouseWheel(float x, float y, float dx, float dy, Modifiers mods) override;
    bool onKeyDown(WidgetKey key, Modifiers mods) override;

protected:
    /// Convert point to normalized value.
    double pointToValue(float x, float y) const;

    Direction mDirection = Direction::Vertical;
    float mHandleSize = 20.f;
    bool mDraggingHandle = false;
    bool mHideCursor = true;
    float mDragStartX = 0.f;
    float mDragStartY = 0.f;
};

// ─────────────────────────────────────────────────────────────────────────────
// ButtonBase - Momentary Button
// ─────────────────────────────────────────────────────────────────────────────

/// Base class for momentary (non-latching) buttons.
///
/// Fires action on release while still over the button.
/// Not bound to a parameter by default.
class MGFX_API ButtonBase : public Widget {
public:
    explicit ButtonBase(const Rect& bounds);
    ~ButtonBase() override;

    /// Whether the button is currently pressed.
    bool isPressed() const { return mPressed; }

    /// Buttons are focusable for keyboard activation.
    bool isFocusable() const override { return !isDisabled() && !isHidden(); }

    // ─────────────────────────────────────────────────────────────────────────
    // Events
    // ─────────────────────────────────────────────────────────────────────────

    bool onMouseDown(float x, float y, MouseButton btn, Modifiers mods) override;
    bool onMouseUp(float x, float y, MouseButton btn, Modifiers mods) override;
    void onMouseEnter() override;
    void onMouseLeave() override;
    bool onKeyDown(WidgetKey key, Modifiers mods) override;
    bool onKeyUp(WidgetKey key, Modifiers mods) override;

protected:
    bool mPressed = false;
};

// ─────────────────────────────────────────────────────────────────────────────
// SwitchBase - Toggle/Multi-State Switch
// ─────────────────────────────────────────────────────────────────────────────

/// Base class for toggle and multi-state switches.
///
/// Supports 2-state (on/off) or n-state (enumerated) operation.
/// Bound to parameter for state persistence.
class MGFX_API SwitchBase : public ParameterWidget {
public:
    explicit SwitchBase(const Rect& bounds, int paramIdx = kNoParameter, int numStates = 2);
    ~SwitchBase() override;

    // ─────────────────────────────────────────────────────────────────────────
    // State
    // ─────────────────────────────────────────────────────────────────────────

    /// Number of states (2 for toggle, more for enum).
    int numStates() const { return mNumStates; }
    void setNumStates(int n) { mNumStates = std::max(2, n); }

    /// Current state index (0 to numStates-1).
    int selectedState() const;

    /// Set state index.
    void setSelectedState(int state);

    /// Whether this is a simple on/off toggle.
    bool isToggle() const { return mNumStates == 2; }

    /// Whether currently in "on" state (for toggles).
    bool isOn() const { return selectedState() != 0; }

    /// Switches are focusable for keyboard activation.
    bool isFocusable() const override { return !isDisabled() && !isHidden(); }

    // ─────────────────────────────────────────────────────────────────────────
    // Events
    // ─────────────────────────────────────────────────────────────────────────

    bool onMouseDown(float x, float y, MouseButton btn, Modifiers mods) override;
    void onMouseEnter() override;
    void onMouseLeave() override;
    bool onKeyDown(WidgetKey key, Modifiers mods) override;

protected:
    int mNumStates = 2;
};

// ─────────────────────────────────────────────────────────────────────────────
// RangeSliderBase - Dual-Handle Range Slider
// ─────────────────────────────────────────────────────────────────────────────

/// Base class for dual-handle range slider controls.
///
/// Controls two parameters: a low value and a high value.
/// Subclasses implement draw() to render the slider.
class MGFX_API RangeSliderBase : public ParameterWidget {
public:
    enum class Direction { Vertical, Horizontal };

    explicit RangeSliderBase(const Rect& bounds, int paramIdxLow = kNoParameter,
                             int paramIdxHigh = kNoParameter);
    ~RangeSliderBase() override;

    // ─────────────────────────────────────────────────────────────────────────
    // Configuration
    // ─────────────────────────────────────────────────────────────────────────

    Direction direction() const { return mDirection; }
    void setDirection(Direction dir) { mDirection = dir; }

    float handleSize() const { return mHandleSize; }
    void setHandleSize(float size) { mHandleSize = size; }

    // ─────────────────────────────────────────────────────────────────────────
    // Value Access
    // ─────────────────────────────────────────────────────────────────────────

    /// Get the low value (0-1)
    double lowValue() const { return value(0); }

    /// Get the high value (0-1)
    double highValue() const { return value(1); }

    /// Set the low value (clamped to [0, highValue])
    void setLowValue(double v);

    /// Set the high value (clamped to [lowValue, 1])
    void setHighValue(double v);

    // ─────────────────────────────────────────────────────────────────────────
    // Geometry Helpers
    // ─────────────────────────────────────────────────────────────────────────

    /// Get the track area
    Rect trackBounds() const;

    /// Get the low handle bounds
    Rect lowHandleBounds() const;

    /// Get the high handle bounds
    Rect highHandleBounds() const;

    // ─────────────────────────────────────────────────────────────────────────
    // Events
    // ─────────────────────────────────────────────────────────────────────────

    bool onMouseDown(float x, float y, MouseButton btn, Modifiers mods) override;
    bool onMouseUp(float x, float y, MouseButton btn, Modifiers mods) override;
    void onMouseDrag(float x, float y, float dx, float dy, Modifiers mods) override;
    bool onMouseWheel(float x, float y, float dx, float dy, Modifiers mods) override;

protected:
    /// Convert point to normalized value
    double pointToValue(float x, float y) const;

    Direction mDirection = Direction::Horizontal;
    float mHandleSize = 16.f;

    enum class DragTarget { None, Low, High } mDragTarget = DragTarget::None;
};

// ─────────────────────────────────────────────────────────────────────────────
// XYPadBase - 2D Parameter Control
// ─────────────────────────────────────────────────────────────────────────────

/// Base class for 2D XY pad controls.
///
/// Controls two parameters: X and Y position.
/// Subclasses implement draw() to render the pad.
class MGFX_API XYPadBase : public ParameterWidget {
public:
    explicit XYPadBase(const Rect& bounds, int paramIdxX = kNoParameter,
                       int paramIdxY = kNoParameter);
    ~XYPadBase() override;

    // ─────────────────────────────────────────────────────────────────────────
    // Value Access
    // ─────────────────────────────────────────────────────────────────────────

    /// Get the X value (0-1)
    double valueX() const { return value(0); }

    /// Get the Y value (0-1)
    double valueY() const { return value(1); }

    /// Set the X value
    void setValueX(double v);

    /// Set the Y value
    void setValueY(double v);

    // ─────────────────────────────────────────────────────────────────────────
    // Configuration
    // ─────────────────────────────────────────────────────────────────────────

    float handleRadius() const { return mHandleRadius; }
    void setHandleRadius(float r) { mHandleRadius = r; }

    /// Whether to draw crosshairs at handle position
    bool showCrosshairs() const { return mShowCrosshairs; }
    void setShowCrosshairs(bool show) { mShowCrosshairs = show; }

    // ─────────────────────────────────────────────────────────────────────────
    // Geometry
    // ─────────────────────────────────────────────────────────────────────────

    /// Get the center point of the handle
    std::pair<float, float> handleCenter() const;

    // ─────────────────────────────────────────────────────────────────────────
    // Events
    // ─────────────────────────────────────────────────────────────────────────

    bool onMouseDown(float x, float y, MouseButton btn, Modifiers mods) override;
    bool onMouseUp(float x, float y, MouseButton btn, Modifiers mods) override;
    void onMouseDrag(float x, float y, float dx, float dy, Modifiers mods) override;

protected:
    /// Convert point to X/Y values
    void pointToValues(float x, float y, double& outX, double& outY) const;

    float mHandleRadius = 12.f;
    bool mShowCrosshairs = true;
};

} // namespace mgfx
