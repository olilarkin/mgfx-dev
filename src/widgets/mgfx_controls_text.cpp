// MGFX Text Display and Input Controls Implementation

#include "mgfx_controls_text.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <sstream>

namespace mgfx {

// ─────────────────────────────────────────────────────────────────────────────
// VectorCaption
// ─────────────────────────────────────────────────────────────────────────────

VectorCaption::VectorCaption(const Rect& bounds, int paramIdx)
    : VectorMixin<ParameterWidget>(bounds, paramIdx)
{
    mStyle.roundness = 0.f;
}

void VectorCaption::draw(Canvas2D& canvas)
{
    Rect r = bounds();

    // Get display text
    std::string text;
    if (mFormatter) {
        text = mFormatter(value());
    } else {
        char buf[64];
        std::snprintf(buf, sizeof(buf), "%.*f", mPrecision, value() * 100.0);
        text = buf;
        text += "%";
    }

    // Draw label if enabled
    float yOffset = 0.f;
    if (mShowLabel && hasParameter()) {
        canvas.setFillStyle(mStyle.frameColor);
        canvas.setFont("10px sans-serif");
        canvas.setTextAlign(TextAlign::Center);
        canvas.setTextBaseline(TextBaseline::Top);

        if (auto* param = parameter()) {
            canvas.fillText(std::string(param->name()).c_str(), r.midX(), r.top);
        }
        yOffset = 14.f;
    }

    // Draw value
    if (mShowValue) {
        canvas.setFillStyle(mStyle.textColor);
        canvas.setFont("16px sans-serif");
        canvas.setTextAlign(TextAlign::Center);
        canvas.setTextBaseline(TextBaseline::Middle);
        canvas.fillText(text.c_str(), r.midX(), r.top + yOffset + (r.height() - yOffset) / 2.f);
    }
}

// ─────────────────────────────────────────────────────────────────────────────
// VectorNumberBox
// ─────────────────────────────────────────────────────────────────────────────

VectorNumberBox::VectorNumberBox(const Rect& bounds, int paramIdx)
    : VectorMixin<ParameterWidget>(bounds, paramIdx)
{
    mStyle.roundness = 0.1f;
}

void VectorNumberBox::draw(Canvas2D& canvas)
{
    Rect r = bounds();
    float cr = cornerRadius();

    // Draw background
    drawBackground(canvas, r);

    // Draw frame (highlight when focused or editing)
    if (mEditing || isFocused()) {
        canvas.setStrokeStyle(mStyle.fgColor);
    } else {
        canvas.setStrokeStyle(mStyle.frameColor);
    }
    canvas.setLineWidth(mStyle.frameThickness);
    canvas.beginPath();
    canvas.roundRect(r.left, r.top, r.width(), r.height(), cr);
    canvas.stroke();

    // Draw text
    std::string displayText;
    if (mEditing) {
        displayText = mEditBuffer;
        // Add cursor
        displayText += "_";
    } else {
        char buf[64];
        std::snprintf(buf, sizeof(buf), "%.*f", mPrecision, value() * 100.0);
        displayText = buf;
        if (!mUnit.empty()) {
            displayText += " " + mUnit;
        }
    }

    canvas.setFillStyle(mStyle.textColor);
    canvas.setFont("14px sans-serif");
    canvas.setTextAlign(TextAlign::Center);
    canvas.setTextBaseline(TextBaseline::Middle);
    canvas.fillText(displayText.c_str(), r.midX(), r.midY());

    // Highlight on hover
    if (isMouseOver() && !mEditing) {
        drawHighlight(canvas);
    }
}

bool VectorNumberBox::onMouseDown(float x, float y, MouseButton btn, Modifiers mods)
{
    if (btn != MouseButton::Left)
        return false;

    if (mEditOnClick) {
        startEditing();
    } else if (mDragEnabled) {
        mDragStartY = y;
        mDragStartValue = value();
        beginEdit();
    }

    return true;
}

bool VectorNumberBox::onMouseUp(float /*x*/, float /*y*/, MouseButton btn, Modifiers /*mods*/)
{
    if (btn != MouseButton::Left)
        return false;

    if (mDragEnabled && !mEditing) {
        endEdit();
    }

    return true;
}

void VectorNumberBox::onMouseDrag(float /*x*/, float y, float /*dx*/, float /*dy*/, Modifiers mods)
{
    if (!mEditing && mDragEnabled) {
        float delta = (mDragStartY - y) / 200.f;
        if (isFineControl(mods)) {
            delta /= static_cast<float>(gearing());
        }
        setValue(std::clamp(mDragStartValue + delta, 0.0, 1.0));
    }
}

bool VectorNumberBox::onDoubleClick(float /*x*/, float /*y*/, MouseButton btn, Modifiers /*mods*/)
{
    if (btn != MouseButton::Left)
        return false;

    startEditing();
    return true;
}

bool VectorNumberBox::onKeyDown(WidgetKey key, Modifiers /*mods*/)
{
    if (!mEditing)
        return false;

    switch (key) {
        case WidgetKey::Enter:
            commitEdit();
            return true;
        case WidgetKey::Escape:
            cancelEdit();
            return true;
        case WidgetKey::Backspace:
            if (!mEditBuffer.empty()) {
                mEditBuffer.pop_back();
                setDirty();
            }
            return true;
        default:
            break;
    }
    return false;
}

void VectorNumberBox::onTextInput(std::string_view text)
{
    if (!mEditing)
        return;

    // Only allow numeric characters
    for (char c : text) {
        if ((c >= '0' && c <= '9') || c == '.' || c == '-') {
            mEditBuffer += c;
        }
    }
    setDirty();
}

void VectorNumberBox::onFocusLost()
{
    if (mEditing) {
        commitEdit();
    }
}

void VectorNumberBox::startEditing()
{
    mEditing = true;
    char buf[64];
    std::snprintf(buf, sizeof(buf), "%.*f", mPrecision, value() * 100.0);
    mEditBuffer = buf;
    requestFocus();
    setDirty();
}

void VectorNumberBox::commitEdit()
{
    if (!mEditing)
        return;

    // Parse the value
    double parsed = 0.0;
    try {
        parsed = std::stod(mEditBuffer);
    } catch (...) {
        parsed = value() * 100.0;
    }

    // Convert from display value (percentage) to normalized
    setValue(std::clamp(parsed / 100.0, 0.0, 1.0));

    mEditing = false;
    mEditBuffer.clear();
    setDirty();
}

void VectorNumberBox::cancelEdit()
{
    mEditing = false;
    mEditBuffer.clear();
    setDirty();
}

// ─────────────────────────────────────────────────────────────────────────────
// TextEntry
// ─────────────────────────────────────────────────────────────────────────────

TextEntry::TextEntry(const Rect& bounds)
    : VectorMixin<Widget>(bounds)
{
    mStyle.roundness = 0.1f;
}

void TextEntry::setText(const std::string& text)
{
    mText = text;
    mCursorPos = text.size();
    setDirty();
    if (mOnChange) {
        mOnChange(mText);
    }
}

void TextEntry::draw(Canvas2D& canvas)
{
    Rect r = bounds();
    float cr = cornerRadius();
    float padding = 8.f;

    // Draw background
    drawBackground(canvas, r);

    // Draw frame
    canvas.setStrokeStyle(isFocused() ? mStyle.fgColor : mStyle.frameColor);
    canvas.setLineWidth(mStyle.frameThickness);
    canvas.beginPath();
    canvas.roundRect(r.left, r.top, r.width(), r.height(), cr);
    canvas.stroke();

    // Set clipping for text
    canvas.save();
    canvas.beginPath();
    canvas.rect(r.left + padding, r.top, r.width() - padding * 2.f, r.height());
    canvas.clip();

    // Draw text or placeholder
    canvas.setFont("14px sans-serif");
    canvas.setTextAlign(TextAlign::Left);
    canvas.setTextBaseline(TextBaseline::Middle);

    if (mText.empty() && !mPlaceholder.empty() && !isFocused()) {
        canvas.setFillStyle(mStyle.frameColor);
        canvas.fillText(mPlaceholder.c_str(), r.left + padding, r.midY());
    } else {
        canvas.setFillStyle(mStyle.textColor);
        canvas.fillText(mText.c_str(), r.left + padding, r.midY());
    }

    // Draw cursor when focused
    if (isFocused()) {
        float cursorX = r.left + padding + positionOfChar(mCursorPos);
        canvas.setStrokeStyle(mStyle.textColor);
        canvas.setLineWidth(1.f);
        canvas.beginPath();
        canvas.moveTo(cursorX, r.top + 4.f);
        canvas.lineTo(cursorX, r.bottom - 4.f);
        canvas.stroke();
    }

    canvas.restore();
}

bool TextEntry::onMouseDown(float x, float /*y*/, MouseButton btn, Modifiers /*mods*/)
{
    if (btn != MouseButton::Left)
        return false;

    requestFocus();
    mCursorPos = charAtPosition(x);
    setDirty();
    return true;
}

bool TextEntry::onKeyDown(WidgetKey key, Modifiers mods)
{
    switch (key) {
        case WidgetKey::Enter:
            if (mOnSubmit) {
                mOnSubmit(mText);
            }
            return true;

        case WidgetKey::Backspace:
            if (mCursorPos > 0) {
                mText.erase(mCursorPos - 1, 1);
                mCursorPos--;
                setDirty();
                if (mOnChange) {
                    mOnChange(mText);
                }
            }
            return true;

        case WidgetKey::Delete:
            if (mCursorPos < mText.size()) {
                mText.erase(mCursorPos, 1);
                setDirty();
                if (mOnChange) {
                    mOnChange(mText);
                }
            }
            return true;

        case WidgetKey::Left:
            if (mCursorPos > 0) {
                mCursorPos--;
                setDirty();
            }
            return true;

        case WidgetKey::Right:
            if (mCursorPos < mText.size()) {
                mCursorPos++;
                setDirty();
            }
            return true;

        case WidgetKey::Home:
            mCursorPos = 0;
            setDirty();
            return true;

        case WidgetKey::End:
            mCursorPos = mText.size();
            setDirty();
            return true;

        case WidgetKey::A:
            if (mods.gui || mods.ctrl) {
                // Select all
                mSelectionStart = 0;
                mCursorPos = mText.size();
                mHasSelection = true;
                setDirty();
                return true;
            }
            break;

        default:
            break;
    }
    return false;
}

void TextEntry::onTextInput(std::string_view text)
{
    if (mText.size() + text.size() <= mMaxLength) {
        mText.insert(mCursorPos, text);
        mCursorPos += text.size();
        setDirty();
        if (mOnChange) {
            mOnChange(mText);
        }
    }
}

void TextEntry::onFocusGained()
{
    setDirty();
}

void TextEntry::onFocusLost()
{
    mHasSelection = false;
    setDirty();
}

size_t TextEntry::charAtPosition(float x) const
{
    float padding = 8.f;
    float relX = x - bounds().left - padding;
    if (relX <= 0) return 0;

    // Approximate character width (ideally would use text measurement)
    float charWidth = 8.f;
    size_t pos = static_cast<size_t>(relX / charWidth);
    return std::min(pos, mText.size());
}

float TextEntry::positionOfChar(size_t index) const
{
    // Approximate character width
    float charWidth = 8.f;
    return static_cast<float>(index) * charWidth;
}

// ─────────────────────────────────────────────────────────────────────────────
// MultiLineText
// ─────────────────────────────────────────────────────────────────────────────

MultiLineText::MultiLineText(const Rect& bounds)
    : VectorMixin<Widget>(bounds)
{
    mStyle.roundness = 0.05f;
}

void MultiLineText::setText(const std::string& text)
{
    mText = text;
    mScrollOffset = 0.f;
    setDirty();
}

void MultiLineText::setScrollOffset(float offset)
{
    mScrollOffset = std::max(0.f, offset);
    setDirty();
}

std::vector<std::string> MultiLineText::wrapText() const
{
    std::vector<std::string> lines;
    std::istringstream stream(mText);
    std::string line;

    while (std::getline(stream, line)) {
        // Simple line breaking - in production would use text measurement
        const size_t maxChars = static_cast<size_t>(bounds().width() / 8.f);
        while (line.length() > maxChars) {
            // Find last space before limit
            size_t breakPos = line.rfind(' ', maxChars);
            if (breakPos == std::string::npos || breakPos == 0) {
                breakPos = maxChars;
            }
            lines.push_back(line.substr(0, breakPos));
            line = line.substr(breakPos + (line[breakPos] == ' ' ? 1 : 0));
        }
        lines.push_back(line);
    }

    return lines;
}

void MultiLineText::draw(Canvas2D& canvas)
{
    Rect r = bounds();
    float padding = 8.f;

    // Draw background
    drawBackground(canvas, r);
    drawFrame(canvas, r);

    // Wrap text
    auto lines = wrapText();

    // Calculate total height
    float totalHeight = lines.size() * mLineHeight;
    float maxScroll = std::max(0.f, totalHeight - r.height() + padding * 2.f);
    mScrollOffset = std::min(mScrollOffset, maxScroll);

    // Set clipping
    canvas.save();
    canvas.beginPath();
    canvas.rect(r.left + padding, r.top + padding,
                r.width() - padding * 2.f, r.height() - padding * 2.f);
    canvas.clip();

    // Draw lines
    canvas.setFillStyle(mStyle.textColor);
    canvas.setFont(mFont.c_str());
    canvas.setTextAlign(TextAlign::Left);
    canvas.setTextBaseline(TextBaseline::Top);

    float y = r.top + padding - mScrollOffset;
    for (const auto& line : lines) {
        if (y + mLineHeight >= r.top && y < r.bottom) {
            canvas.fillText(line.c_str(), r.left + padding, y);
        }
        y += mLineHeight;
    }

    canvas.restore();

    // Draw scroll indicator if scrollable
    if (mScrollable && totalHeight > r.height()) {
        float scrollBarHeight = r.height() * (r.height() / totalHeight);
        float scrollBarY = r.top + (mScrollOffset / totalHeight) * r.height();

        canvas.setFillStyle(mStyle.frameColor);
        canvas.beginPath();
        canvas.roundRect(r.right - 6.f, scrollBarY, 4.f, scrollBarHeight, 2.f);
        canvas.fill();
    }
}

bool MultiLineText::onMouseWheel(float /*x*/, float /*y*/, float /*dx*/, float dy, Modifiers /*mods*/)
{
    if (!mScrollable) return false;

    setScrollOffset(mScrollOffset - dy * mLineHeight * 3.f);
    return true;
}

} // namespace mgfx
