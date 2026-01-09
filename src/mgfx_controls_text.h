#pragma once

// MGFX Text Display and Input Controls
//
// Controls for displaying and editing text values.

#include "mgfx_controls_vector.h"

#include <functional>

namespace mgfx {

// ─────────────────────────────────────────────────────────────────────────────
// VectorCaption - Parameter Value Display
// ─────────────────────────────────────────────────────────────────────────────

/// Vector-rendered parameter value display with label.
class MGFX_API VectorCaption : public VectorMixin<ParameterWidget> {
public:
    explicit VectorCaption(const Rect& bounds, int paramIdx = kNoParameter);

    /// Display configuration
    bool showLabel() const { return mShowLabel; }
    void setShowLabel(bool show) { mShowLabel = show; setDirty(); }

    bool showValue() const { return mShowValue; }
    void setShowValue(bool show) { mShowValue = show; setDirty(); }

    int precision() const { return mPrecision; }
    void setPrecision(int digits) { mPrecision = digits; setDirty(); }

    /// Custom format function (overrides default display)
    using FormatFunc = std::function<std::string(double)>;
    void setFormatter(FormatFunc formatter) { mFormatter = std::move(formatter); setDirty(); }

    void draw(Canvas2D& canvas) override;

private:
    bool mShowLabel = true;
    bool mShowValue = true;
    int mPrecision = 2;
    FormatFunc mFormatter;
};

// ─────────────────────────────────────────────────────────────────────────────
// VectorNumberBox - Numeric Entry with Drag
// ─────────────────────────────────────────────────────────────────────────────

/// Vector-rendered numeric entry with drag-to-adjust and text input.
class MGFX_API VectorNumberBox : public VectorMixin<ParameterWidget> {
public:
    explicit VectorNumberBox(const Rect& bounds, int paramIdx = kNoParameter);

    /// Display configuration
    int precision() const { return mPrecision; }
    void setPrecision(int digits) { mPrecision = digits; setDirty(); }

    const std::string& unit() const { return mUnit; }
    void setUnit(const std::string& unit) { mUnit = unit; setDirty(); }

    /// Interaction modes
    bool editOnClick() const { return mEditOnClick; }
    void setEditOnClick(bool enable) { mEditOnClick = enable; }

    bool dragEnabled() const { return mDragEnabled; }
    void setDragEnabled(bool enable) { mDragEnabled = enable; }

    /// Focus management
    bool isFocusable() const override { return !isDisabled() && !isHidden(); }

    void draw(Canvas2D& canvas) override;
    bool onMouseDown(float x, float y, MouseButton btn, Modifiers mods) override;
    bool onMouseUp(float x, float y, MouseButton btn, Modifiers mods) override;
    void onMouseDrag(float x, float y, float dx, float dy, Modifiers mods) override;
    bool onDoubleClick(float x, float y, MouseButton btn, Modifiers mods) override;
    bool onKeyDown(WidgetKey key, Modifiers mods) override;
    void onTextInput(std::string_view text) override;
    void onFocusLost() override;

private:
    void startEditing();
    void commitEdit();
    void cancelEdit();

    int mPrecision = 2;
    std::string mUnit;
    bool mEditOnClick = false;
    bool mDragEnabled = true;
    bool mEditing = false;
    std::string mEditBuffer;
    float mDragStartY = 0.f;
    double mDragStartValue = 0.0;
};

// ─────────────────────────────────────────────────────────────────────────────
// TextEntry - Single-Line Text Input
// ─────────────────────────────────────────────────────────────────────────────

/// Vector-rendered single-line text input field.
class MGFX_API TextEntry : public VectorMixin<Widget> {
public:
    explicit TextEntry(const Rect& bounds);

    /// Text access
    const std::string& text() const { return mText; }
    void setText(const std::string& text);

    /// Placeholder text
    const std::string& placeholder() const { return mPlaceholder; }
    void setPlaceholder(const std::string& placeholder) { mPlaceholder = placeholder; setDirty(); }

    /// Input constraints
    size_t maxLength() const { return mMaxLength; }
    void setMaxLength(size_t maxLen) { mMaxLength = maxLen; }

    /// Callbacks
    using TextChangeFunc = std::function<void(const std::string&)>;
    void setOnChange(TextChangeFunc func) { mOnChange = std::move(func); }
    void setOnSubmit(TextChangeFunc func) { mOnSubmit = std::move(func); }

    /// Focus management
    bool isFocusable() const override { return !isDisabled() && !isHidden(); }

    void draw(Canvas2D& canvas) override;
    bool onMouseDown(float x, float y, MouseButton btn, Modifiers mods) override;
    bool onKeyDown(WidgetKey key, Modifiers mods) override;
    void onTextInput(std::string_view text) override;
    void onFocusGained() override;
    void onFocusLost() override;

private:
    size_t charAtPosition(float x) const;
    float positionOfChar(size_t index) const;

    std::string mText;
    std::string mPlaceholder;
    size_t mMaxLength = 256;
    size_t mCursorPos = 0;
    size_t mSelectionStart = 0;
    bool mHasSelection = false;
    TextChangeFunc mOnChange;
    TextChangeFunc mOnSubmit;
};

// ─────────────────────────────────────────────────────────────────────────────
// MultiLineText - Multi-Line Text Display
// ─────────────────────────────────────────────────────────────────────────────

/// Vector-rendered multi-line text display with optional scrolling.
class MGFX_API MultiLineText : public VectorMixin<Widget> {
public:
    explicit MultiLineText(const Rect& bounds);

    /// Text access
    const std::string& text() const { return mText; }
    void setText(const std::string& text);

    /// Scrolling
    bool isScrollable() const { return mScrollable; }
    void setScrollable(bool scrollable) { mScrollable = scrollable; setDirty(); }

    float scrollOffset() const { return mScrollOffset; }
    void setScrollOffset(float offset);

    /// Font configuration
    const std::string& font() const { return mFont; }
    void setFont(const std::string& font) { mFont = font; setDirty(); }

    float lineHeight() const { return mLineHeight; }
    void setLineHeight(float height) { mLineHeight = height; setDirty(); }

    void draw(Canvas2D& canvas) override;
    bool onMouseWheel(float x, float y, float dx, float dy, Modifiers mods) override;

private:
    std::vector<std::string> wrapText() const;

    std::string mText;
    std::string mFont = "14px monospace";
    float mLineHeight = 18.f;
    float mScrollOffset = 0.f;
    bool mScrollable = true;
};

} // namespace mgfx
