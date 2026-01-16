// MGFX Control Base Classes Implementation

#include "mgfx_controls.h"
#include "mgfx_widget_context.h"
#include "mgfx_window.h"

#include <algorithm>
#include <cmath>
#include <SDL3/SDL.h>  // For SDL_WarpMouseInWindow

namespace mgfx {

// ─────────────────────────────────────────────────────────────────────────────
// ParameterWidget
// ─────────────────────────────────────────────────────────────────────────────

ParameterWidget::ParameterWidget(const Rect& bounds, int paramIdx)
    : Widget(bounds)
{
    // Always create at least one value slot for the widget's value
    // Even without a parameter binding, the widget needs storage for its value
    mValues.push_back({paramIdx, 0.0});
}

ParameterWidget::~ParameterWidget() = default;

void ParameterWidget::setParamIndex(int idx)
{
    if (mValues.empty()) {
        mValues.push_back({idx, 0.0});
    } else {
        mValues[0].paramIdx = idx;
    }
}

IParameter* ParameterWidget::parameter() const
{
    return parameter(0);
}

IParameter* ParameterWidget::parameter(int valIdx) const
{
    // TODO: Implement parameter lookup through WidgetContext
    // For now, return nullptr - actual implementation needs parameter registry
    (void)valIdx;
    return nullptr;
}

void ParameterWidget::addParamIndex(int idx)
{
    mValues.push_back({idx, 0.0});
}

int ParameterWidget::paramIndex(int valIdx) const
{
    if (valIdx < 0 || static_cast<size_t>(valIdx) >= mValues.size())
        return kNoParameter;
    return mValues[valIdx].paramIdx;
}

double ParameterWidget::value(int valIdx) const
{
    if (valIdx < 0 || static_cast<size_t>(valIdx) >= mValues.size())
        return 0.0;
    return mValues[valIdx].value;
}

void ParameterWidget::setValue(double v, int valIdx)
{
    if (valIdx < 0 || static_cast<size_t>(valIdx) >= mValues.size())
        return;

    v = std::clamp(v, 0.0, 1.0);
    if (mValues[valIdx].value != v) {
        mValues[valIdx].value = v;
        setDirty();
        onValueChanged(valIdx);
        sendValueToHost(valIdx);
    }
}

void ParameterWidget::setValueFromHost(double v, int valIdx)
{
    if (valIdx < 0 || static_cast<size_t>(valIdx) >= mValues.size())
        return;

    v = std::clamp(v, 0.0, 1.0);
    if (mValues[valIdx].value != v) {
        mValues[valIdx].value = v;
        setDirty();
        onValueChanged(valIdx);
    }
}

bool ParameterWidget::isFineControl(Modifiers mods) const
{
    return mods.shift || mods.alt;
}

void ParameterWidget::beginEdit(int valIdx)
{
    if (valIdx < 0 || static_cast<size_t>(valIdx) >= mValues.size())
        return;

    mIsEditing = true;
    if (auto* param = parameter(valIdx)) {
        param->beginEdit();
    }
}

void ParameterWidget::endEdit(int valIdx)
{
    if (valIdx < 0 || static_cast<size_t>(valIdx) >= mValues.size())
        return;

    mIsEditing = false;
    if (auto* param = parameter(valIdx)) {
        param->endEdit();
    }
}

std::string ParameterWidget::displayString(int valIdx) const
{
    if (auto* param = parameter(valIdx)) {
        return param->displayString();
    }
    // Fallback: just format as percentage
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%.1f%%", value(valIdx) * 100.0);
    return buf;
}

void ParameterWidget::sendValueToHost(int valIdx)
{
    if (auto* param = parameter(valIdx)) {
        param->setNormalizedValue(mValues[valIdx].value);
        param->notifyValueChanged();
    }
}

// ─────────────────────────────────────────────────────────────────────────────
// KnobBase
// ─────────────────────────────────────────────────────────────────────────────

KnobBase::KnobBase(const Rect& bounds, int paramIdx)
    : ParameterWidget(bounds, paramIdx)
{
}

KnobBase::~KnobBase() = default;

bool KnobBase::onMouseDown(float x, float y, MouseButton btn, Modifiers mods)
{
    if (btn != MouseButton::Left)
        return false;

    // Double-click resets to default
    // TODO: Implement double-click detection
    (void)mods;

    mDragStartValue = value();
    mDragStartX = x;
    mDragStartY = y;

    beginEdit();

    // Hide cursor during drag
    if (mHideCursor) {
        setCursor(CursorType::Hidden);
        mCursorWasHidden = true;
    }

    return true;
}

bool KnobBase::onMouseUp(float x, float y, MouseButton btn, Modifiers /*mods*/)
{
    (void)x;
    (void)y;
    if (btn != MouseButton::Left)
        return false;

    endEdit();

    // Restore cursor and warp back to start position
    if (mCursorWasHidden) {
        setCursor(CursorType::Arrow);
        if (mContext && mContext->window()) {
            // Convert local coordinates to window coordinates for SDL
            float windowX = mDragStartX;
            float windowY = mDragStartY;
            localToWindow(windowX, windowY);
            SDL_WarpMouseInWindow(mContext->window()->sdlWindow(),
                                  static_cast<int>(windowX),
                                  static_cast<int>(windowY));
        }
        mCursorWasHidden = false;
    }

    return true;
}

void KnobBase::onMouseDrag(float x, float y, float dx, float dy, Modifiers mods)
{
    float delta = 0.f;
    float sens = mSensitivity;

    // Apply fine control gearing
    if (isFineControl(mods)) {
        sens *= static_cast<float>(mGearing);
    }

    switch (mDirection) {
        case Direction::Vertical:
            // Drag up to increase, down to decrease
            delta = -dy / sens;
            break;
        case Direction::Horizontal:
            delta = dx / sens;
            break;
        case Direction::Rotary:
            // Use distance from center for rotary
            {
                float cx = bounds().midX();
                float cy = bounds().midY();
                float startAngle = std::atan2(mDragStartY - cy, mDragStartX - cx);
                float currentAngle = std::atan2(y - cy, x - cx);
                delta = (currentAngle - startAngle) / (2.0f * 3.14159f);
                // Update start for continuous rotation
                mDragStartX = x;
                mDragStartY = y;
            }
            break;
    }

    double newValue = mDragStartValue + delta;
    if (mDirection != Direction::Rotary) {
        // For linear modes, accumulate from start
        float totalDelta = (mDirection == Direction::Vertical)
            ? -(y - mDragStartY) / sens
            : (x - mDragStartX) / sens;
        newValue = mDragStartValue + totalDelta;
    }

    setValue(std::clamp(newValue, 0.0, 1.0));
}

bool KnobBase::onMouseWheel(float /*x*/, float /*y*/, float /*dx*/, float dy, Modifiers mods)
{
    float step = 0.01f;
    if (isFineControl(mods)) {
        step /= static_cast<float>(mGearing);
    }

    setValue(value() + dy * step);
    return true;
}

bool KnobBase::onKeyDown(WidgetKey key, Modifiers mods)
{
    float step = 0.01f;
    if (isFineControl(mods)) {
        step /= static_cast<float>(mGearing);
    }

    switch (key) {
        case WidgetKey::Up:
        case WidgetKey::Right:
            setValue(value() + step);
            return true;
        case WidgetKey::Down:
        case WidgetKey::Left:
            setValue(value() - step);
            return true;
        case WidgetKey::Home:
            // Reset to default
            if (auto* param = parameter()) {
                setValue(param->normalizedDefault());
            }
            return true;
        default:
            break;
    }
    return false;
}

// ─────────────────────────────────────────────────────────────────────────────
// SliderBase
// ─────────────────────────────────────────────────────────────────────────────

SliderBase::SliderBase(const Rect& bounds, int paramIdx)
    : ParameterWidget(bounds, paramIdx)
{
}

SliderBase::~SliderBase() = default;

Rect SliderBase::trackBounds() const
{
    Rect r = bounds();
    // Inset by half handle size so handle stays within bounds
    float half = mHandleSize / 2.f;
    if (mDirection == Direction::Vertical) {
        return Rect(r.left, r.top + half, r.right, r.bottom - half);
    } else {
        return Rect(r.left + half, r.top, r.right - half, r.bottom);
    }
}

Rect SliderBase::handleBounds() const
{
    Rect track = trackBounds();
    float pos = static_cast<float>(value());

    if (mDirection == Direction::Vertical) {
        // Value 0 at bottom, 1 at top
        float y = track.bottom - pos * track.height();
        return Rect::xywh(
            bounds().left,
            y - mHandleSize / 2.f,
            bounds().width(),
            mHandleSize
        );
    } else {
        // Value 0 at left, 1 at right
        float x = track.left + pos * track.width();
        return Rect::xywh(
            x - mHandleSize / 2.f,
            bounds().top,
            mHandleSize,
            bounds().height()
        );
    }
}

double SliderBase::pointToValue(float x, float y) const
{
    Rect track = trackBounds();

    if (mDirection == Direction::Vertical) {
        if (track.height() <= 0) return 0.0;
        return 1.0 - static_cast<double>((y - track.top) / track.height());
    } else {
        if (track.width() <= 0) return 0.0;
        return static_cast<double>((x - track.left) / track.width());
    }
}

bool SliderBase::onMouseDown(float x, float y, MouseButton btn, Modifiers /*mods*/)
{
    if (btn != MouseButton::Left)
        return false;

    mDragStartX = x;
    mDragStartY = y;

    beginEdit();

    // Check if clicking on handle or track
    // (x, y are in parent-content space, same as bounds()/handleBounds())
    if (handleBounds().contains(x, y)) {
        mDraggingHandle = true;
    } else {
        // Click on track - jump to position
        mDraggingHandle = true;
        setValue(std::clamp(pointToValue(x, y), 0.0, 1.0));
    }

    // Hide cursor during drag
    if (mHideCursor) {
        setCursor(CursorType::Hidden);
        mCursorWasHidden = true;
    }

    return true;
}

bool SliderBase::onMouseUp(float x, float y, MouseButton btn, Modifiers /*mods*/)
{
    (void)x;
    (void)y;
    if (btn != MouseButton::Left)
        return false;

    mDraggingHandle = false;
    endEdit();

    // Restore cursor and position
    if (mCursorWasHidden) {
        setCursor(CursorType::Arrow);
        if (mContext && mContext->window()) {
            SDL_WarpMouseInWindow(mContext->window()->sdlWindow(),
                                  static_cast<int>(mDragStartX),
                                  static_cast<int>(mDragStartY));
        }
        mCursorWasHidden = false;
    }

    return true;
}

void SliderBase::onMouseDrag(float x, float y, float /*dx*/, float /*dy*/, Modifiers /*mods*/)
{
    if (mDraggingHandle) {
        setValue(std::clamp(pointToValue(x, y), 0.0, 1.0));
    }
}

bool SliderBase::onMouseWheel(float /*x*/, float /*y*/, float /*dx*/, float dy, Modifiers mods)
{
    float step = 0.01f;
    if (isFineControl(mods)) {
        step /= static_cast<float>(mGearing);
    }

    setValue(value() + dy * step);
    return true;
}

bool SliderBase::onKeyDown(WidgetKey key, Modifiers mods)
{
    float step = 0.01f;
    if (isFineControl(mods)) {
        step /= static_cast<float>(mGearing);
    }

    switch (key) {
        case WidgetKey::Up:
        case WidgetKey::Right:
            setValue(value() + step);
            return true;
        case WidgetKey::Down:
        case WidgetKey::Left:
            setValue(value() - step);
            return true;
        case WidgetKey::Home:
            // Reset to default
            if (auto* param = parameter()) {
                setValue(param->normalizedDefault());
            }
            return true;
        default:
            break;
    }
    return false;
}

// ─────────────────────────────────────────────────────────────────────────────
// ButtonBase
// ─────────────────────────────────────────────────────────────────────────────

ButtonBase::ButtonBase(const Rect& bounds)
    : Widget(bounds)
{
    // ButtonBase is focusable by default (via isFocusable override in header)
}

ButtonBase::~ButtonBase() = default;

bool ButtonBase::onMouseDown(float /*x*/, float /*y*/, MouseButton btn, Modifiers /*mods*/)
{
    if (btn != MouseButton::Left)
        return false;

    mPressed = true;
    setDirty();
    return true;
}

bool ButtonBase::onMouseUp(float x, float y, MouseButton btn, Modifiers /*mods*/)
{
    if (btn != MouseButton::Left || !mPressed)
        return false;

    mPressed = false;
    setDirty();

    // Fire action if released while still over button
    if (hitTest(x, y)) {
        triggerAction();
    }

    return true;
}

void ButtonBase::onMouseEnter()
{
    setCursor(CursorType::Hand);
}

void ButtonBase::onMouseLeave()
{
    if (mPressed) {
        mPressed = false;
        setDirty();
    }
    setCursor(CursorType::Arrow);
}

bool ButtonBase::onKeyDown(WidgetKey key, Modifiers /*mods*/)
{
    if (key == WidgetKey::Space || key == WidgetKey::Enter) {
        mPressed = true;
        setDirty();
        return true;
    }
    return false;
}

bool ButtonBase::onKeyUp(WidgetKey key, Modifiers /*mods*/)
{
    if ((key == WidgetKey::Space || key == WidgetKey::Enter) && mPressed) {
        mPressed = false;
        setDirty();
        triggerAction();
        return true;
    }
    return false;
}

// ─────────────────────────────────────────────────────────────────────────────
// SwitchBase
// ─────────────────────────────────────────────────────────────────────────────

SwitchBase::SwitchBase(const Rect& bounds, int paramIdx, int numStates)
    : ParameterWidget(bounds, paramIdx)
    , mNumStates(std::max(2, numStates))
{
    // SwitchBase is focusable by default (via isFocusable override in header)
}

SwitchBase::~SwitchBase() = default;

int SwitchBase::selectedState() const
{
    double v = value();
    if (mNumStates <= 2) {
        return v >= 0.5 ? 1 : 0;
    }
    return static_cast<int>(v * (mNumStates - 1) + 0.5);
}

void SwitchBase::setSelectedState(int state)
{
    state = std::clamp(state, 0, mNumStates - 1);
    double v = (mNumStates <= 2) ? (state == 0 ? 0.0 : 1.0)
                                  : static_cast<double>(state) / (mNumStates - 1);
    setValue(v);
}

bool SwitchBase::onMouseDown(float /*x*/, float /*y*/, MouseButton btn, Modifiers /*mods*/)
{
    if (btn != MouseButton::Left)
        return false;

    // Cycle to next state
    int next = (selectedState() + 1) % mNumStates;
    beginEdit();
    setSelectedState(next);
    endEdit();

    return true;
}

void SwitchBase::onMouseEnter()
{
    setCursor(CursorType::Hand);
}

void SwitchBase::onMouseLeave()
{
    setCursor(CursorType::Arrow);
}

bool SwitchBase::onKeyDown(WidgetKey key, Modifiers /*mods*/)
{
    if (key == WidgetKey::Space || key == WidgetKey::Enter) {
        int next = (selectedState() + 1) % mNumStates;
        beginEdit();
        setSelectedState(next);
        endEdit();
        return true;
    }
    return false;
}

// ─────────────────────────────────────────────────────────────────────────────
// RangeSliderBase
// ─────────────────────────────────────────────────────────────────────────────

RangeSliderBase::RangeSliderBase(const Rect& bounds, int paramIdxLow, int paramIdxHigh)
    : ParameterWidget(bounds, paramIdxLow)
{
    // Add second parameter binding for high value
    addParamIndex(paramIdxHigh);
    // Initialize high value to 1.0
    setValueFromHost(1.0, 1);
}

RangeSliderBase::~RangeSliderBase() = default;

void RangeSliderBase::setLowValue(double v)
{
    v = std::clamp(v, 0.0, highValue());
    setValue(v, 0);
}

void RangeSliderBase::setHighValue(double v)
{
    v = std::clamp(v, lowValue(), 1.0);
    setValue(v, 1);
}

Rect RangeSliderBase::trackBounds() const
{
    Rect r = bounds();
    float half = mHandleSize / 2.f;
    if (mDirection == Direction::Vertical) {
        return Rect(r.left, r.top + half, r.right, r.bottom - half);
    } else {
        return Rect(r.left + half, r.top, r.right - half, r.bottom);
    }
}

Rect RangeSliderBase::lowHandleBounds() const
{
    Rect track = trackBounds();
    float pos = static_cast<float>(lowValue());

    if (mDirection == Direction::Vertical) {
        float y = track.bottom - pos * track.height();
        return Rect::xywh(bounds().midX() - mHandleSize / 2.f,
                          y - mHandleSize / 2.f,
                          mHandleSize, mHandleSize);
    } else {
        float x = track.left + pos * track.width();
        return Rect::xywh(x - mHandleSize / 2.f,
                          bounds().midY() - mHandleSize / 2.f,
                          mHandleSize, mHandleSize);
    }
}

Rect RangeSliderBase::highHandleBounds() const
{
    Rect track = trackBounds();
    float pos = static_cast<float>(highValue());

    if (mDirection == Direction::Vertical) {
        float y = track.bottom - pos * track.height();
        return Rect::xywh(bounds().midX() - mHandleSize / 2.f,
                          y - mHandleSize / 2.f,
                          mHandleSize, mHandleSize);
    } else {
        float x = track.left + pos * track.width();
        return Rect::xywh(x - mHandleSize / 2.f,
                          bounds().midY() - mHandleSize / 2.f,
                          mHandleSize, mHandleSize);
    }
}

double RangeSliderBase::pointToValue(float x, float y) const
{
    Rect track = trackBounds();

    if (mDirection == Direction::Vertical) {
        if (track.height() <= 0) return 0.0;
        return 1.0 - static_cast<double>((y - track.top) / track.height());
    } else {
        if (track.width() <= 0) return 0.0;
        return static_cast<double>((x - track.left) / track.width());
    }
}

bool RangeSliderBase::onMouseDown(float x, float y, MouseButton btn, Modifiers /*mods*/)
{
    if (btn != MouseButton::Left)
        return false;

    // Determine which handle to drag
    // (x, y are in parent-content space, same as bounds())
    Rect lowRect = lowHandleBounds();
    Rect highRect = highHandleBounds();

    if (lowRect.contains(x, y)) {
        mDragTarget = DragTarget::Low;
        beginEdit(0);
    } else if (highRect.contains(x, y)) {
        mDragTarget = DragTarget::High;
        beginEdit(1);
    } else {
        // Click in track - move closest handle
        double clickVal = std::clamp(pointToValue(x, y), 0.0, 1.0);
        double distLow = std::abs(clickVal - lowValue());
        double distHigh = std::abs(clickVal - highValue());

        if (distLow <= distHigh) {
            mDragTarget = DragTarget::Low;
            beginEdit(0);
            setLowValue(clickVal);
        } else {
            mDragTarget = DragTarget::High;
            beginEdit(1);
            setHighValue(clickVal);
        }
    }

    return true;
}

bool RangeSliderBase::onMouseUp(float /*x*/, float /*y*/, MouseButton btn, Modifiers /*mods*/)
{
    if (btn != MouseButton::Left)
        return false;

    if (mDragTarget == DragTarget::Low) {
        endEdit(0);
    } else if (mDragTarget == DragTarget::High) {
        endEdit(1);
    }
    mDragTarget = DragTarget::None;

    return true;
}

void RangeSliderBase::onMouseDrag(float x, float y, float /*dx*/, float /*dy*/, Modifiers /*mods*/)
{
    double val = std::clamp(pointToValue(x, y), 0.0, 1.0);

    if (mDragTarget == DragTarget::Low) {
        setLowValue(val);
    } else if (mDragTarget == DragTarget::High) {
        setHighValue(val);
    }
}

bool RangeSliderBase::onMouseWheel(float x, float y, float /*dx*/, float dy, Modifiers mods)
{
    float step = 0.01f;
    if (isFineControl(mods)) {
        step /= static_cast<float>(mGearing);
    }

    // Determine which handle based on mouse position
    Rect lowRect = lowHandleBounds();
    Rect highRect = highHandleBounds();

    float distLow = std::abs(x - lowRect.midX()) + std::abs(y - lowRect.midY());
    float distHigh = std::abs(x - highRect.midX()) + std::abs(y - highRect.midY());

    if (distLow <= distHigh) {
        setLowValue(lowValue() + dy * step);
    } else {
        setHighValue(highValue() + dy * step);
    }

    return true;
}

// ─────────────────────────────────────────────────────────────────────────────
// XYPadBase
// ─────────────────────────────────────────────────────────────────────────────

XYPadBase::XYPadBase(const Rect& bounds, int paramIdxX, int paramIdxY)
    : ParameterWidget(bounds, paramIdxX)
{
    // Add second parameter binding for Y value
    addParamIndex(paramIdxY);
    // Initialize both to center
    setValueFromHost(0.5, 0);
    setValueFromHost(0.5, 1);
}

XYPadBase::~XYPadBase() = default;

void XYPadBase::setValueX(double v)
{
    setValue(std::clamp(v, 0.0, 1.0), 0);
}

void XYPadBase::setValueY(double v)
{
    setValue(std::clamp(v, 0.0, 1.0), 1);
}

std::pair<float, float> XYPadBase::handleCenter() const
{
    Rect r = bounds();
    float x = r.left + static_cast<float>(valueX()) * r.width();
    float y = r.bottom - static_cast<float>(valueY()) * r.height(); // Y inverted
    return {x, y};
}

void XYPadBase::pointToValues(float x, float y, double& outX, double& outY) const
{
    Rect r = bounds();
    outX = (r.width() > 0) ? static_cast<double>((x - r.left) / r.width()) : 0.5;
    outY = (r.height() > 0) ? 1.0 - static_cast<double>((y - r.top) / r.height()) : 0.5;
}

bool XYPadBase::onMouseDown(float x, float y, MouseButton btn, Modifiers /*mods*/)
{
    if (btn != MouseButton::Left)
        return false;

    beginEdit(0);
    beginEdit(1);

    double vx, vy;
    pointToValues(x, y, vx, vy);
    setValueX(vx);
    setValueY(vy);

    return true;
}

bool XYPadBase::onMouseUp(float /*x*/, float /*y*/, MouseButton btn, Modifiers /*mods*/)
{
    if (btn != MouseButton::Left)
        return false;

    endEdit(0);
    endEdit(1);

    return true;
}

void XYPadBase::onMouseDrag(float x, float y, float /*dx*/, float /*dy*/, Modifiers /*mods*/)
{
    double vx, vy;
    pointToValues(x, y, vx, vy);
    setValueX(vx);
    setValueY(vy);
}

} // namespace mgfx
