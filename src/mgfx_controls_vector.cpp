// MGFX Vector Control Rendering Implementation

#include "mgfx_controls_vector.h"

#include <cmath>

namespace mgfx {

// Helper to scale color brightness
static uint32_t scaleColor(uint32_t argb, float scale) {
    uint8_t a = (argb >> 24) & 0xFF;
    uint8_t r = static_cast<uint8_t>(std::min(255.f, ((argb >> 16) & 0xFF) * scale));
    uint8_t g = static_cast<uint8_t>(std::min(255.f, ((argb >> 8) & 0xFF) * scale));
    uint8_t b = static_cast<uint8_t>(std::min(255.f, (argb & 0xFF) * scale));
    return (a << 24) | (r << 16) | (g << 8) | b;
}

// ─────────────────────────────────────────────────────────────────────────────
// VectorKnob
// ─────────────────────────────────────────────────────────────────────────────

VectorKnob::VectorKnob(const Rect& bounds, int paramIdx)
    : VectorMixin<KnobBase>(bounds, paramIdx)
{
    // Default style adjustments for knobs
    mStyle.roundness = 1.0f; // Fully round
}

void VectorKnob::draw(Canvas2D& canvas)
{
    Rect r = bounds();
    float cx = r.midX();
    float cy = r.midY();
    float radius = std::min(r.width(), r.height()) * 0.5f;

    // Draw background circle
    canvas.setFillStyle(mStyle.bgColor);
    canvas.beginPath();
    canvas.arc(cx, cy, radius - 2.f, 0, 2.f * 3.14159f, false);
    canvas.fill();

    // Draw track arc (background arc showing full range)
    float trackThickness = mStyle.knobTrackWidth;
    drawArc(canvas, mStyle.knobAngleStart, mStyle.knobAngleEnd,
            trackThickness, mStyle.frameColor);

    // Draw value arc
    float valueAngle = mStyle.knobAngleStart +
                       static_cast<float>(value()) * (mStyle.knobAngleEnd - mStyle.knobAngleStart);
    if (value() > 0.001) {
        drawArc(canvas, mStyle.knobAngleStart, valueAngle,
                trackThickness, mStyle.fgColor);
    }

    // Draw indicator line
    drawKnobIndicator(canvas, value(), 3.f, mStyle.textColor);

    // Draw frame
    if (mStyle.drawFrame) {
        canvas.setStrokeStyle(mStyle.frameColor);
        canvas.setLineWidth(mStyle.frameThickness);
        canvas.beginPath();
        canvas.arc(cx, cy, radius - 2.f, 0, 2.f * 3.14159f, false);
        canvas.stroke();
    }

    // Draw highlight on hover
    if (isMouseOver()) {
        canvas.setFillStyle(mStyle.highlightColor);
        canvas.beginPath();
        canvas.arc(cx, cy, radius - 2.f, 0, 2.f * 3.14159f, false);
        canvas.fill();
    }

    // Draw focus ring
    if (isFocused()) {
        canvas.setStrokeStyle(mStyle.fgColor);
        canvas.setLineWidth(2.f);
        canvas.beginPath();
        canvas.arc(cx, cy, radius, 0, 2.f * 3.14159f, false);
        canvas.stroke();
    }
}

// ─────────────────────────────────────────────────────────────────────────────
// VectorSlider
// ─────────────────────────────────────────────────────────────────────────────

VectorSlider::VectorSlider(const Rect& bounds, int paramIdx)
    : VectorMixin<SliderBase>(bounds, paramIdx)
{
    mStyle.roundness = 0.5f;
}

void VectorSlider::draw(Canvas2D& canvas)
{
    Rect track = trackBounds();
    Rect handle = handleBounds();
    bool vertical = (direction() == Direction::Vertical);

    // Draw track background
    float trackWidth = mStyle.sliderTrackWidth;
    Rect trackRect;
    if (vertical) {
        float cx = bounds().midX();
        trackRect = Rect(cx - trackWidth * 0.5f, track.top,
                         cx + trackWidth * 0.5f, track.bottom);
    } else {
        float cy = bounds().midY();
        trackRect = Rect(track.left, cy - trackWidth * 0.5f,
                         track.right, cy + trackWidth * 0.5f);
    }

    canvas.setFillStyle(mStyle.frameColor);
    float trackCR = trackWidth * 0.5f;
    canvas.beginPath();
    canvas.roundRect(trackRect.left, trackRect.top,
                     trackRect.width(), trackRect.height(), trackCR);
    canvas.fill();

    // Draw filled portion of track
    Rect filledRect;
    if (vertical) {
        float fillTop = track.bottom - static_cast<float>(value()) * track.height();
        filledRect = Rect(trackRect.left, fillTop, trackRect.right, track.bottom);
    } else {
        float fillRight = track.left + static_cast<float>(value()) * track.width();
        filledRect = Rect(track.left, trackRect.top, fillRight, trackRect.bottom);
    }

    if (!filledRect.isEmpty()) {
        canvas.setFillStyle(mStyle.fgColor);
        canvas.beginPath();
        canvas.roundRect(filledRect.left, filledRect.top,
                         filledRect.width(), filledRect.height(), trackCR);
        canvas.fill();
    }

    // Draw handle
    float handleRadius = mStyle.sliderHandleRadius;
    float hx, hy;
    if (vertical) {
        hx = bounds().midX();
        hy = handle.midY();
    } else {
        hx = handle.midX();
        hy = bounds().midY();
    }

    // Handle shadow
    if (mStyle.drawShadow) {
        canvas.setFillStyle(mStyle.shadowColor);
        canvas.beginPath();
        canvas.arc(hx + mStyle.shadowOffset, hy + mStyle.shadowOffset,
                   handleRadius, 0, 2.f * 3.14159f, false);
        canvas.fill();
    }

    // Handle body
    canvas.setFillStyle(mStyle.bgColor);
    canvas.beginPath();
    canvas.arc(hx, hy, handleRadius, 0, 2.f * 3.14159f, false);
    canvas.fill();

    // Handle border
    canvas.setStrokeStyle(isMouseOver() ? mStyle.fgColor : mStyle.frameColor);
    canvas.setLineWidth(2.f);
    canvas.stroke();

    // Focus ring
    if (isFocused()) {
        canvas.setStrokeStyle(mStyle.fgColor);
        canvas.setLineWidth(2.f);
        canvas.beginPath();
        canvas.arc(hx, hy, handleRadius + 3.f, 0, 2.f * 3.14159f, false);
        canvas.stroke();
    }
}

// ─────────────────────────────────────────────────────────────────────────────
// VectorButton
// ─────────────────────────────────────────────────────────────────────────────

VectorButton::VectorButton(const Rect& bounds, const std::string& label)
    : VectorMixin<ButtonBase>(bounds)
    , mLabel(label)
{
    mStyle.roundness = 0.2f;
}

void VectorButton::draw(Canvas2D& canvas)
{
    Rect r = bounds();

    // Pressed state: offset and darker
    uint32_t bgColor = mStyle.bgColor;
    float offsetY = 0.f;
    if (isPressed()) {
        bgColor = scaleColor(bgColor, 0.7f);
        offsetY = 1.f;
    }

    // Draw background
    Rect drawRect = r.translated(0, offsetY);
    canvas.setFillStyle(bgColor);
    float cr = cornerRadius();
    canvas.beginPath();
    canvas.roundRect(drawRect.left, drawRect.top,
                     drawRect.width(), drawRect.height(), cr);
    canvas.fill();

    // Draw frame
    if (mStyle.drawFrame) {
        canvas.setStrokeStyle(isMouseOver() ? mStyle.fgColor : mStyle.frameColor);
        canvas.setLineWidth(mStyle.frameThickness);
        canvas.stroke();
    }

    // Draw highlight on hover (not when pressed)
    if (isMouseOver() && !isPressed()) {
        drawHighlight(canvas, drawRect);
    }

    // Draw label
    if (!mLabel.empty()) {
        canvas.setFillStyle(mStyle.textColor);
        canvas.setFont("14px sans-serif");
        canvas.setTextAlign(TextAlign::Center);
        canvas.setTextBaseline(TextBaseline::Middle);
        canvas.fillText(mLabel.c_str(), drawRect.midX(), drawRect.midY() + offsetY);
    }

    // Focus ring
    if (isFocused()) {
        canvas.setStrokeStyle(mStyle.fgColor);
        canvas.setLineWidth(2.f);
        Rect focusRect = r.padded(-2.f);
        canvas.beginPath();
        canvas.roundRect(focusRect.left, focusRect.top,
                         focusRect.width(), focusRect.height(), cr + 2.f);
        canvas.stroke();
    }
}

// ─────────────────────────────────────────────────────────────────────────────
// VectorSwitch
// ─────────────────────────────────────────────────────────────────────────────

VectorSwitch::VectorSwitch(const Rect& bounds, int paramIdx, int numStates)
    : VectorMixin<SwitchBase>(bounds, paramIdx, numStates)
{
    mStyle.roundness = 1.0f; // Pill shape
}

void VectorSwitch::draw(Canvas2D& canvas)
{
    Rect r = bounds();
    float cr = std::min(r.width(), r.height()) * 0.5f;

    // Draw track
    uint32_t trackColor = isOn() ? mStyle.fgColor : mStyle.bgColor;
    canvas.setFillStyle(trackColor);
    canvas.beginPath();
    canvas.roundRect(r.left, r.top, r.width(), r.height(), cr);
    canvas.fill();

    // Draw frame
    if (mStyle.drawFrame) {
        canvas.setStrokeStyle(mStyle.frameColor);
        canvas.setLineWidth(mStyle.frameThickness);
        canvas.stroke();
    }

    // Draw toggle handle - scale based on smaller dimension to fit widget
    float minDim = std::min(r.width(), r.height());
    float handleRadius = minDim * 0.4f;
    float handlePadding = minDim * 0.1f;
    float handleTravel = r.width() - 2.f * handlePadding - 2.f * handleRadius;

    float handleX;
    if (numStates() == 2) {
        handleX = r.left + handlePadding + handleRadius +
                  (isOn() ? handleTravel : 0.f);
    } else {
        float t = static_cast<float>(selectedState()) / (numStates() - 1);
        handleX = r.left + handlePadding + handleRadius + t * handleTravel;
    }
    float handleY = r.midY();

    // Handle shadow
    canvas.setFillStyle(mStyle.shadowColor);
    canvas.beginPath();
    canvas.arc(handleX + 1.f, handleY + 1.f, handleRadius, 0, 2.f * 3.14159f, false);
    canvas.fill();

    // Handle body
    canvas.setFillStyle(mStyle.textColor);
    canvas.beginPath();
    canvas.arc(handleX, handleY, handleRadius, 0, 2.f * 3.14159f, false);
    canvas.fill();

    // Highlight on hover
    if (isMouseOver()) {
        canvas.setFillStyle(mStyle.highlightColor);
        canvas.beginPath();
        canvas.roundRect(r.left, r.top, r.width(), r.height(), cr);
        canvas.fill();
    }

    // Focus ring
    if (isFocused()) {
        canvas.setStrokeStyle(mStyle.fgColor);
        canvas.setLineWidth(2.f);
        Rect focusRect = r.padded(-2.f);
        float focusCR = cr + 2.f;
        canvas.beginPath();
        canvas.roundRect(focusRect.left, focusRect.top,
                         focusRect.width(), focusRect.height(), focusCR);
        canvas.stroke();
    }
}

// ─────────────────────────────────────────────────────────────────────────────
// VectorLabel
// ─────────────────────────────────────────────────────────────────────────────

VectorLabel::VectorLabel(const Rect& bounds, const std::string& text)
    : VectorMixin<Widget>(bounds)
    , mText(text)
{
    mStyle.roundness = 0.f;
}

void VectorLabel::draw(Canvas2D& canvas)
{
    canvas.setFillStyle(mStyle.textColor);
    canvas.setFont(mFont.c_str());
    canvas.setTextAlign(mTextAlign);
    canvas.setTextBaseline(TextBaseline::Middle);

    float x;
    switch (mTextAlign) {
        case TextAlign::Left:
            x = bounds().left;
            break;
        case TextAlign::Center:
            x = bounds().midX();
            break;
        case TextAlign::Right:
            x = bounds().right;
            break;
        default:
            x = bounds().left;
            break;
    }

    canvas.fillText(mText.c_str(), x, bounds().midY());
}

// ─────────────────────────────────────────────────────────────────────────────
// VectorToggle
// ─────────────────────────────────────────────────────────────────────────────

VectorToggle::VectorToggle(const Rect& bounds, int paramIdx,
                           const std::string& offText, const std::string& onText)
    : VectorMixin<SwitchBase>(bounds, paramIdx, 2)
    , mOffText(offText)
    , mOnText(onText)
{
    mStyle.roundness = 0.2f;
}

void VectorToggle::setLabels(const std::string& offText, const std::string& onText)
{
    mOffText = offText;
    mOnText = onText;
    setDirty();
}

void VectorToggle::draw(Canvas2D& canvas)
{
    Rect r = bounds();
    bool on = isOn();

    // Draw background
    uint32_t bgColor = on ? mStyle.fgColor : mStyle.bgColor;
    canvas.setFillStyle(bgColor);
    float cr = cornerRadius();
    canvas.beginPath();
    canvas.roundRect(r.left, r.top, r.width(), r.height(), cr);
    canvas.fill();

    // Draw frame
    if (mStyle.drawFrame) {
        canvas.setStrokeStyle(mStyle.frameColor);
        canvas.setLineWidth(mStyle.frameThickness);
        canvas.stroke();
    }

    // Draw text
    canvas.setFillStyle(mStyle.textColor);
    canvas.setFont("12px sans-serif");
    canvas.setTextAlign(TextAlign::Center);
    canvas.setTextBaseline(TextBaseline::Middle);
    canvas.fillText(on ? mOnText.c_str() : mOffText.c_str(), r.midX(), r.midY());

    // Highlight on hover
    if (isMouseOver()) {
        drawHighlight(canvas);
    }

    // Focus ring
    if (isFocused()) {
        canvas.setStrokeStyle(mStyle.fgColor);
        canvas.setLineWidth(2.f);
        Rect focusRect = r.padded(-2.f);
        canvas.beginPath();
        canvas.roundRect(focusRect.left, focusRect.top,
                         focusRect.width(), focusRect.height(), cr + 2.f);
        canvas.stroke();
    }
}

// ─────────────────────────────────────────────────────────────────────────────
// VectorTabSwitch
// ─────────────────────────────────────────────────────────────────────────────

VectorTabSwitch::VectorTabSwitch(const Rect& bounds, int paramIdx,
                                 const std::vector<std::string>& labels)
    : VectorMixin<SwitchBase>(bounds, paramIdx, std::max(2, static_cast<int>(labels.size())))
    , mLabels(labels)
{
    mStyle.roundness = 0.1f;
    if (mLabels.empty()) {
        mLabels = {"Option 1", "Option 2"};
    }
}

void VectorTabSwitch::setLabels(const std::vector<std::string>& labels)
{
    mLabels = labels;
    setNumStates(std::max(2, static_cast<int>(labels.size())));
    setDirty();
}

Rect VectorTabSwitch::tabBounds(int index) const
{
    int n = static_cast<int>(mLabels.size());
    if (n == 0) return Rect();

    Rect r = bounds();
    if (mLayout == Layout::Horizontal) {
        float tabWidth = r.width() / n;
        return Rect::xywh(r.left + index * tabWidth, r.top, tabWidth, r.height());
    } else {
        float tabHeight = r.height() / n;
        return Rect::xywh(r.left, r.top + index * tabHeight, r.width(), tabHeight);
    }
}

void VectorTabSwitch::draw(Canvas2D& canvas)
{
    Rect r = bounds();
    float cr = cornerRadius();

    // Draw overall background
    canvas.setFillStyle(mStyle.bgColor);
    canvas.beginPath();
    canvas.roundRect(r.left, r.top, r.width(), r.height(), cr);
    canvas.fill();

    // Clip to rounded bounds before drawing tabs
    pushClip(canvas, r);

    // Draw tabs
    int selected = selectedState();
    for (size_t i = 0; i < mLabels.size(); ++i) {
        Rect tabRect = tabBounds(static_cast<int>(i));
        bool isSelected = (static_cast<int>(i) == selected);

        // Selected tab background
        if (isSelected) {
            canvas.setFillStyle(mStyle.fgColor);
            canvas.beginPath();
            float tabCR = std::min(cr, std::min(tabRect.width(), tabRect.height()) * 0.3f);
            canvas.roundRect(tabRect.left + 2.f, tabRect.top + 2.f,
                             tabRect.width() - 4.f, tabRect.height() - 4.f, tabCR);
            canvas.fill();
        }

        // Tab text
        canvas.setFillStyle(isSelected ? mStyle.textColor : mStyle.frameColor);
        canvas.setFont("12px sans-serif");
        canvas.setTextAlign(TextAlign::Center);
        canvas.setTextBaseline(TextBaseline::Middle);
        canvas.fillText(mLabels[i].c_str(), tabRect.midX(), tabRect.midY());
    }

    // End clipping
    popClip(canvas);

    // Draw frame
    if (mStyle.drawFrame) {
        canvas.setStrokeStyle(mStyle.frameColor);
        canvas.setLineWidth(mStyle.frameThickness);
        canvas.beginPath();
        canvas.roundRect(r.left, r.top, r.width(), r.height(), cr);
        canvas.stroke();
    }

    // Focus ring
    if (isFocused()) {
        canvas.setStrokeStyle(mStyle.fgColor);
        canvas.setLineWidth(2.f);
        Rect focusRect = r.padded(-2.f);
        canvas.beginPath();
        canvas.roundRect(focusRect.left, focusRect.top,
                         focusRect.width(), focusRect.height(), cr + 2.f);
        canvas.stroke();
    }
}

bool VectorTabSwitch::onMouseDown(float x, float y, MouseButton btn, Modifiers /*mods*/)
{
    if (btn != MouseButton::Left)
        return false;

    // Find which tab was clicked
    for (size_t i = 0; i < mLabels.size(); ++i) {
        if (tabBounds(static_cast<int>(i)).contains(x, y)) {
            beginEdit();
            setSelectedState(static_cast<int>(i));
            endEdit();
            return true;
        }
    }

    return true;
}

// ─────────────────────────────────────────────────────────────────────────────
// VectorRadioButton
// ─────────────────────────────────────────────────────────────────────────────

VectorRadioButton::VectorRadioButton(const Rect& bounds, int paramIdx,
                                     const std::vector<std::string>& labels)
    : VectorMixin<SwitchBase>(bounds, paramIdx, std::max(2, static_cast<int>(labels.size())))
    , mLabels(labels)
{
    mStyle.roundness = 1.0f;
    if (mLabels.empty()) {
        mLabels = {"Option 1", "Option 2"};
    }
}

void VectorRadioButton::setLabels(const std::vector<std::string>& labels)
{
    mLabels = labels;
    setNumStates(std::max(2, static_cast<int>(labels.size())));
    setDirty();
}

Rect VectorRadioButton::optionBounds(int index) const
{
    int n = static_cast<int>(mLabels.size());
    if (n == 0) return Rect();

    Rect r = bounds();
    if (mLayout == Layout::Horizontal) {
        float optWidth = r.width() / n;
        return Rect::xywh(r.left + index * optWidth, r.top, optWidth, r.height());
    } else {
        float optHeight = r.height() / n;
        return Rect::xywh(r.left, r.top + index * optHeight, r.width(), optHeight);
    }
}

void VectorRadioButton::draw(Canvas2D& canvas)
{
    int selected = selectedState();

    // Calculate radio size based on option height for proper scaling
    Rect firstOpt = optionBounds(0);
    float radioSize = std::min(mRadioSize, firstOpt.height() * 0.6f);
    float padding = radioSize * 0.25f;
    float innerInset = radioSize * 0.25f;

    for (size_t i = 0; i < mLabels.size(); ++i) {
        Rect optRect = optionBounds(static_cast<int>(i));
        bool isSelected = (static_cast<int>(i) == selected);

        // Radio button circle position
        float radioX = optRect.left + radioSize / 2.f + padding;
        float radioY = optRect.midY();

        // Draw outer circle
        canvas.setStrokeStyle(isSelected ? mStyle.fgColor : mStyle.frameColor);
        canvas.setLineWidth(2.f);
        canvas.beginPath();
        canvas.arc(radioX, radioY, radioSize / 2.f, 0, 2.f * 3.14159f, false);
        canvas.stroke();

        // Draw inner filled circle if selected
        if (isSelected) {
            canvas.setFillStyle(mStyle.fgColor);
            canvas.beginPath();
            canvas.arc(radioX, radioY, radioSize / 2.f - innerInset, 0, 2.f * 3.14159f, false);
            canvas.fill();
        }

        // Draw label
        canvas.setFillStyle(mStyle.textColor);
        canvas.setFont("12px sans-serif");
        canvas.setTextAlign(TextAlign::Left);
        canvas.setTextBaseline(TextBaseline::Middle);
        canvas.fillText(mLabels[i].c_str(), radioX + radioSize / 2.f + padding * 2.f, radioY);
    }

    // Focus ring around selected option
    if (isFocused() && selected >= 0 && selected < static_cast<int>(mLabels.size())) {
        Rect optRect = optionBounds(selected);
        float radioX = optRect.left + radioSize / 2.f + padding;
        float radioY = optRect.midY();

        canvas.setStrokeStyle(mStyle.fgColor);
        canvas.setLineWidth(2.f);
        canvas.beginPath();
        canvas.arc(radioX, radioY, radioSize / 2.f + padding, 0, 2.f * 3.14159f, false);
        canvas.stroke();
    }
}

bool VectorRadioButton::onMouseDown(float x, float y, MouseButton btn, Modifiers /*mods*/)
{
    if (btn != MouseButton::Left)
        return false;

    // Find which option was clicked
    for (size_t i = 0; i < mLabels.size(); ++i) {
        if (optionBounds(static_cast<int>(i)).contains(x, y)) {
            beginEdit();
            setSelectedState(static_cast<int>(i));
            endEdit();
            return true;
        }
    }

    return true;
}

// ─────────────────────────────────────────────────────────────────────────────
// VectorRangeSlider
// ─────────────────────────────────────────────────────────────────────────────

VectorRangeSlider::VectorRangeSlider(const Rect& bounds, int paramIdxLow, int paramIdxHigh)
    : VectorMixin<RangeSliderBase>(bounds, paramIdxLow, paramIdxHigh)
{
    mStyle.roundness = 0.5f;
}

void VectorRangeSlider::draw(Canvas2D& canvas)
{
    Rect track = trackBounds();
    Rect lowHandle = lowHandleBounds();
    Rect highHandle = highHandleBounds();
    bool horizontal = (direction() == Direction::Horizontal);

    // Draw track background
    float trackWidth = mStyle.sliderTrackWidth;
    Rect trackRect;
    if (horizontal) {
        float cy = bounds().midY();
        trackRect = Rect(track.left, cy - trackWidth * 0.5f,
                         track.right, cy + trackWidth * 0.5f);
    } else {
        float cx = bounds().midX();
        trackRect = Rect(cx - trackWidth * 0.5f, track.top,
                         cx + trackWidth * 0.5f, track.bottom);
    }

    canvas.setFillStyle(mStyle.frameColor);
    float trackCR = trackWidth * 0.5f;
    canvas.beginPath();
    canvas.roundRect(trackRect.left, trackRect.top,
                     trackRect.width(), trackRect.height(), trackCR);
    canvas.fill();

    // Draw filled range between handles
    Rect filledRect;
    if (horizontal) {
        filledRect = Rect(lowHandle.midX(), trackRect.top,
                          highHandle.midX(), trackRect.bottom);
    } else {
        filledRect = Rect(trackRect.left, highHandle.midY(),
                          trackRect.right, lowHandle.midY());
    }

    if (!filledRect.isEmpty()) {
        canvas.setFillStyle(mStyle.fgColor);
        canvas.beginPath();
        canvas.roundRect(filledRect.left, filledRect.top,
                         filledRect.width(), filledRect.height(), trackCR);
        canvas.fill();
    }

    // Draw handles
    float handleRadius = handleSize() / 2.f;

    // Low handle
    float lx = lowHandle.midX();
    float ly = lowHandle.midY();
    canvas.setFillStyle(mStyle.bgColor);
    canvas.beginPath();
    canvas.arc(lx, ly, handleRadius, 0, 2.f * 3.14159f, false);
    canvas.fill();
    canvas.setStrokeStyle(mStyle.fgColor);
    canvas.setLineWidth(2.f);
    canvas.stroke();

    // High handle
    float hx = highHandle.midX();
    float hy = highHandle.midY();
    canvas.setFillStyle(mStyle.bgColor);
    canvas.beginPath();
    canvas.arc(hx, hy, handleRadius, 0, 2.f * 3.14159f, false);
    canvas.fill();
    canvas.setStrokeStyle(mStyle.fgColor);
    canvas.setLineWidth(2.f);
    canvas.stroke();

    // Focus ring
    if (isFocused()) {
        canvas.setStrokeStyle(mStyle.fgColor);
        canvas.setLineWidth(2.f);
        Rect focusRect = bounds().padded(-2.f);
        canvas.beginPath();
        canvas.roundRect(focusRect.left, focusRect.top,
                         focusRect.width(), focusRect.height(), 4.f);
        canvas.stroke();
    }
}

// ─────────────────────────────────────────────────────────────────────────────
// VectorXYPad
// ─────────────────────────────────────────────────────────────────────────────

VectorXYPad::VectorXYPad(const Rect& bounds, int paramIdxX, int paramIdxY)
    : VectorMixin<XYPadBase>(bounds, paramIdxX, paramIdxY)
{
    mStyle.roundness = 0.05f;
}

void VectorXYPad::draw(Canvas2D& canvas)
{
    Rect r = bounds();
    float cr = cornerRadius();

    // Draw background
    drawBackground(canvas, r);

    // Clip to rounded bounds before drawing content
    pushClip(canvas, r);

    // Get handle position
    auto [hx, hy] = handleCenter();

    // Draw crosshairs if enabled
    if (showCrosshairs()) {
        canvas.setStrokeStyle(mStyle.frameColor);
        canvas.setLineWidth(1.f);

        // Vertical line
        canvas.beginPath();
        canvas.moveTo(hx, r.top);
        canvas.lineTo(hx, r.bottom);
        canvas.stroke();

        // Horizontal line
        canvas.beginPath();
        canvas.moveTo(r.left, hy);
        canvas.lineTo(r.right, hy);
        canvas.stroke();
    }

    // Draw handle - scale based on smaller dimension, capped at configured max
    float radius = std::min(handleRadius(), std::min(r.width(), r.height()) * 0.15f);

    // Handle shadow
    if (mStyle.drawShadow) {
        canvas.setFillStyle(mStyle.shadowColor);
        canvas.beginPath();
        canvas.arc(hx + mStyle.shadowOffset, hy + mStyle.shadowOffset,
                   radius, 0, 2.f * 3.14159f, false);
        canvas.fill();
    }

    // Handle body
    canvas.setFillStyle(mStyle.fgColor);
    canvas.beginPath();
    canvas.arc(hx, hy, radius, 0, 2.f * 3.14159f, false);
    canvas.fill();

    // Handle border
    canvas.setStrokeStyle(mStyle.textColor);
    canvas.setLineWidth(2.f);
    canvas.stroke();

    // End clipping
    popClip(canvas);

    // Draw frame
    drawFrame(canvas, r);

    // Highlight on hover
    if (isMouseOver()) {
        drawHighlight(canvas);
    }

    // Focus ring
    if (isFocused()) {
        canvas.setStrokeStyle(mStyle.fgColor);
        canvas.setLineWidth(2.f);
        Rect focusRect = r.padded(-2.f);
        canvas.beginPath();
        canvas.roundRect(focusRect.left, focusRect.top,
                         focusRect.width(), focusRect.height(), cr + 2.f);
        canvas.stroke();
    }
}

// ─────────────────────────────────────────────────────────────────────────────
// VectorPanel
// ─────────────────────────────────────────────────────────────────────────────

VectorPanel::VectorPanel(const Rect& bounds, const std::string& title)
    : VectorMixin<Container>(bounds)
    , mTitle(title)
{
    mStyle.roundness = 0.05f;
}

Rect VectorPanel::contentBounds() const
{
    Rect r = bounds();
    if (!mTitle.empty()) {
        return Rect(r.left, r.top + mTitleHeight, r.right, r.bottom);
    }
    return r;
}

void VectorPanel::drawBackground(Canvas2D& canvas)
{
    Rect r = bounds();
    float cr = cornerRadius();

    // Draw panel background
    canvas.setFillStyle(mStyle.bgColor);
    canvas.beginPath();
    canvas.roundRect(r.left, r.top, r.width(), r.height(), cr);
    canvas.fill();

    // Draw frame
    if (mStyle.drawFrame) {
        canvas.setStrokeStyle(mStyle.frameColor);
        canvas.setLineWidth(mStyle.frameThickness);
        canvas.stroke();
    }

    // Draw title bar
    if (!mTitle.empty()) {
        // Title bar separator
        canvas.setStrokeStyle(mStyle.frameColor);
        canvas.setLineWidth(1.f);
        canvas.beginPath();
        canvas.moveTo(r.left, r.top + mTitleHeight);
        canvas.lineTo(r.right, r.top + mTitleHeight);
        canvas.stroke();

        // Title text
        canvas.setFillStyle(mStyle.textColor);
        canvas.setFont("12px sans-serif");
        canvas.setTextAlign(TextAlign::Center);
        canvas.setTextBaseline(TextBaseline::Middle);
        canvas.fillText(mTitle.c_str(), r.midX(), r.top + mTitleHeight / 2.f);
    }
}

void VectorPanel::drawForeground(Canvas2D& /*canvas*/)
{
    // Optional: draw overlay effects after children
}

} // namespace mgfx
