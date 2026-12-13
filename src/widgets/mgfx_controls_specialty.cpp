// MGFX Specialty Controls Implementation

#include "mgfx_controls_specialty.h"

#include <algorithm>
#include <cmath>

namespace mgfx {

// ─────────────────────────────────────────────────────────────────────────────
// VectorKeyboard
// ─────────────────────────────────────────────────────────────────────────────

VectorKeyboard::VectorKeyboard(const Rect& bounds, int startNote, int numKeys)
    : VectorMixin<Widget>(bounds)
    , mStartNote(startNote)
    , mNumKeys(numKeys)
{
    mNoteVelocities.resize(128, 0.f);
    mStyle.roundness = 0.05f;
}

void VectorKeyboard::setNoteRange(int startNote, int numKeys)
{
    mStartNote = std::clamp(startNote, 0, 127);
    mNumKeys = std::clamp(numKeys, 1, 128 - mStartNote);
    setDirty();
}

void VectorKeyboard::setNoteOn(int note, float velocity)
{
    if (note >= 0 && note < 128) {
        mNoteVelocities[note] = std::clamp(velocity, 0.f, 1.f);
        setDirty();
    }
}

void VectorKeyboard::setNoteOff(int note)
{
    if (note >= 0 && note < 128) {
        mNoteVelocities[note] = 0.f;
        setDirty();
    }
}

void VectorKeyboard::allNotesOff()
{
    std::fill(mNoteVelocities.begin(), mNoteVelocities.end(), 0.f);
    mCurrentNote = -1;
    setDirty();
}

bool VectorKeyboard::isNoteOn(int note) const
{
    return note >= 0 && note < 128 && mNoteVelocities[note] > 0.f;
}

bool VectorKeyboard::isBlackKey(int note)
{
    int n = note % 12;
    return n == 1 || n == 3 || n == 6 || n == 8 || n == 10;
}

int VectorKeyboard::countWhiteKeys() const
{
    int count = 0;
    for (int i = 0; i < mNumKeys; ++i) {
        if (!isBlackKey(mStartNote + i)) {
            count++;
        }
    }
    return count;
}

Rect VectorKeyboard::keyRect(int note) const
{
    Rect r = bounds();
    int whiteKeys = countWhiteKeys();
    float whiteKeyWidth = r.width() / static_cast<float>(whiteKeys);

    // Count white keys before this note
    int whiteKeyIndex = 0;
    for (int i = mStartNote; i < note; ++i) {
        if (!isBlackKey(i)) {
            whiteKeyIndex++;
        }
    }

    if (isBlackKey(note)) {
        // Black key is positioned relative to the white key before it
        float blackWidth = whiteKeyWidth * mBlackKeyWidthRatio;
        float blackHeight = r.height() * mBlackKeyHeightRatio;
        float x = r.left + (whiteKeyIndex * whiteKeyWidth) - (blackWidth * 0.5f);
        return {x, r.top, x + blackWidth, r.top + blackHeight};
    } else {
        // White key
        float x = r.left + whiteKeyIndex * whiteKeyWidth;
        return {x, r.top, x + whiteKeyWidth, r.bottom};
    }
}

int VectorKeyboard::noteAtPosition(float x, float y) const
{
    Rect r = bounds();
    if (!r.contains(x, y)) return -1;

    // Check black keys first (they're on top)
    for (int i = 0; i < mNumKeys; ++i) {
        int note = mStartNote + i;
        if (isBlackKey(note)) {
            Rect keyR = keyRect(note);
            if (keyR.contains(x, y)) {
                return note;
            }
        }
    }

    // Then check white keys
    for (int i = 0; i < mNumKeys; ++i) {
        int note = mStartNote + i;
        if (!isBlackKey(note)) {
            Rect keyR = keyRect(note);
            if (keyR.contains(x, y)) {
                return note;
            }
        }
    }

    return -1;
}

void VectorKeyboard::draw(Canvas2D& canvas)
{
    Rect r = bounds();
    float cr = cornerRadius();

    // Draw background
    drawBackground(canvas, r);

    // Draw white keys first
    for (int i = 0; i < mNumKeys; ++i) {
        int note = mStartNote + i;
        if (!isBlackKey(note)) {
            Rect keyR = keyRect(note);

            // Key color (pressed or normal)
            uint32_t color = mNoteVelocities[note] > 0.f ? mPressedKeyColor : mWhiteKeyColor;
            canvas.setFillStyle(color);
            canvas.beginPath();
            canvas.roundRect(keyR.left + 1.f, keyR.top + 1.f,
                           keyR.width() - 2.f, keyR.height() - 2.f, cr);
            canvas.fill();

            // Key outline
            canvas.setStrokeStyle(mStyle.frameColor);
            canvas.setLineWidth(1.f);
            canvas.stroke();
        }
    }

    // Draw black keys on top
    for (int i = 0; i < mNumKeys; ++i) {
        int note = mStartNote + i;
        if (isBlackKey(note)) {
            Rect keyR = keyRect(note);

            // Key color (pressed or normal)
            uint32_t color = mNoteVelocities[note] > 0.f ? mPressedKeyColor : mBlackKeyColor;
            canvas.setFillStyle(color);
            canvas.beginPath();
            canvas.roundRect(keyR.left, keyR.top, keyR.width(), keyR.height(), cr);
            canvas.fill();
        }
    }

    // Draw frame around entire keyboard
    drawFrame(canvas, r);
}

bool VectorKeyboard::onMouseDown(float x, float y, MouseButton btn, Modifiers /*mods*/)
{
    if (btn != MouseButton::Left) return false;

    int note = noteAtPosition(x, y);
    if (note >= 0) {
        mCurrentNote = note;
        mNoteVelocities[note] = 1.f;
        setDirty();

        if (mOnNoteOn) {
            mOnNoteOn(note, 1.f);
        }
        return true;
    }
    return false;
}

bool VectorKeyboard::onMouseUp(float /*x*/, float /*y*/, MouseButton btn, Modifiers /*mods*/)
{
    if (btn != MouseButton::Left) return false;

    if (mCurrentNote >= 0) {
        int note = mCurrentNote;
        mNoteVelocities[note] = 0.f;
        mCurrentNote = -1;
        setDirty();

        if (mOnNoteOff) {
            mOnNoteOff(note, 0.f);
        }
        return true;
    }
    return false;
}

void VectorKeyboard::onMouseDrag(float x, float y, float /*dx*/, float /*dy*/, Modifiers /*mods*/)
{
    int note = noteAtPosition(x, y);

    if (note != mCurrentNote) {
        // Release old note
        if (mCurrentNote >= 0) {
            mNoteVelocities[mCurrentNote] = 0.f;
            if (mOnNoteOff) {
                mOnNoteOff(mCurrentNote, 0.f);
            }
        }

        // Press new note
        if (note >= 0) {
            mNoteVelocities[note] = 1.f;
            if (mOnNoteOn) {
                mOnNoteOn(note, 1.f);
            }
        }

        mCurrentNote = note;
        setDirty();
    }
}

void VectorKeyboard::onMouseLeave()
{
    if (mCurrentNote >= 0) {
        mNoteVelocities[mCurrentNote] = 0.f;
        if (mOnNoteOff) {
            mOnNoteOff(mCurrentNote, 0.f);
        }
        mCurrentNote = -1;
        setDirty();
    }
}

// ─────────────────────────────────────────────────────────────────────────────
// VectorColorSwatch
// ─────────────────────────────────────────────────────────────────────────────

VectorColorSwatch::VectorColorSwatch(const Rect& bounds)
    : VectorMixin<Widget>(bounds)
{
    mStyle.roundness = 0.1f;

    // Default palette (basic colors)
    mColors = {
        0xFFFF0000, 0xFFFF8000, 0xFFFFFF00, 0xFF80FF00,
        0xFF00FF00, 0xFF00FF80, 0xFF00FFFF, 0xFF0080FF,
        0xFF0000FF, 0xFF8000FF, 0xFFFF00FF, 0xFFFF0080,
        0xFFFFFFFF, 0xFFC0C0C0, 0xFF808080, 0xFF404040,
        0xFF000000, 0xFF800000, 0xFF008000, 0xFF000080,
        0xFF808000, 0xFF800080, 0xFF008080, 0xFF804000
    };
}

void VectorColorSwatch::setColors(const std::vector<uint32_t>& colors)
{
    mColors = colors;
    if (mSelectedIndex >= static_cast<int>(mColors.size())) {
        mSelectedIndex = -1;
    }
    setDirty();
}

void VectorColorSwatch::setSelectedIndex(int index)
{
    if (index < 0 || index >= static_cast<int>(mColors.size())) {
        mSelectedIndex = -1;
    } else {
        mSelectedIndex = index;
    }
    setDirty();
}

uint32_t VectorColorSwatch::selectedColor() const
{
    if (mSelectedIndex >= 0 && mSelectedIndex < static_cast<int>(mColors.size())) {
        return mColors[mSelectedIndex];
    }
    return 0;
}

Rect VectorColorSwatch::cellRect(int index) const
{
    if (index < 0 || index >= static_cast<int>(mColors.size())) {
        return {};
    }

    Rect r = bounds();
    int rows = (static_cast<int>(mColors.size()) + mColumns - 1) / mColumns;

    float cellWidth = (r.width() - (mColumns - 1) * mCellSpacing) / static_cast<float>(mColumns);
    float cellHeight = (r.height() - (rows - 1) * mCellSpacing) / static_cast<float>(rows);

    int row = index / mColumns;
    int col = index % mColumns;

    float x = r.left + col * (cellWidth + mCellSpacing);
    float y = r.top + row * (cellHeight + mCellSpacing);

    return {x, y, x + cellWidth, y + cellHeight};
}

int VectorColorSwatch::colorAtPosition(float x, float y) const
{
    for (int i = 0; i < static_cast<int>(mColors.size()); ++i) {
        if (cellRect(i).contains(x, y)) {
            return i;
        }
    }
    return -1;
}

void VectorColorSwatch::draw(Canvas2D& canvas)
{
    Rect r = bounds();
    float cr = cornerRadius();

    // Draw background
    drawBackground(canvas, r);

    // Draw color cells
    for (int i = 0; i < static_cast<int>(mColors.size()); ++i) {
        Rect cellR = cellRect(i);

        // Draw color
        canvas.setFillStyle(mColors[i]);
        canvas.beginPath();
        canvas.roundRect(cellR.left, cellR.top, cellR.width(), cellR.height(), cr * 0.5f);
        canvas.fill();

        // Draw selection indicator
        if (mShowSelection && i == mSelectedIndex) {
            canvas.setStrokeStyle(mStyle.fgColor);
            canvas.setLineWidth(2.f);
            canvas.stroke();

            // Inner highlight
            canvas.setStrokeStyle(0xFFFFFFFF);
            canvas.setLineWidth(1.f);
            canvas.beginPath();
            canvas.roundRect(cellR.left + 2.f, cellR.top + 2.f,
                           cellR.width() - 4.f, cellR.height() - 4.f, cr * 0.5f);
            canvas.stroke();
        }
    }

    // Draw frame
    drawFrame(canvas, r);
}

bool VectorColorSwatch::onMouseDown(float x, float y, MouseButton btn, Modifiers /*mods*/)
{
    if (btn != MouseButton::Left) return false;

    int index = colorAtPosition(x, y);
    if (index >= 0) {
        mSelectedIndex = index;
        setDirty();

        if (mOnColorSelected) {
            mOnColorSelected(index, mColors[index]);
        }
        return true;
    }
    return false;
}

// ─────────────────────────────────────────────────────────────────────────────
// VectorLED
// ─────────────────────────────────────────────────────────────────────────────

VectorLED::VectorLED(const Rect& bounds)
    : VectorMixin<Widget>(bounds)
{
    mStyle.roundness = 1.f;  // Fully rounded for circle
}

void VectorLED::setBrightness(float brightness)
{
    mBrightness = std::clamp(brightness, 0.f, 1.f);
    setDirty();
}

void VectorLED::draw(Canvas2D& canvas)
{
    Rect r = bounds();
    float size = std::min(r.width(), r.height());
    float cx = r.midX();
    float cy = r.midY();

    // Determine current color based on state and brightness
    uint32_t baseColor = mIsOn ? mOnColor : mOffColor;

    // Apply brightness to the color
    auto applyBrightness = [](uint32_t color, float brightness) -> uint32_t {
        uint8_t a = (color >> 24) & 0xFF;
        uint8_t r = static_cast<uint8_t>(((color >> 16) & 0xFF) * brightness);
        uint8_t g = static_cast<uint8_t>(((color >> 8) & 0xFF) * brightness);
        uint8_t b = static_cast<uint8_t>((color & 0xFF) * brightness);
        return (a << 24) | (r << 16) | (g << 8) | b;
    };

    uint32_t color = applyBrightness(baseColor, mIsOn ? mBrightness : 0.3f);

    // Draw glow effect if enabled and LED is on
    if (mShowGlow && mIsOn && mBrightness > 0.f) {
        // Outer glow (multiple layers for smooth falloff)
        for (int i = 3; i >= 0; --i) {
            float glowSize = size * 0.5f + mGlowRadius * (i + 1) / 4.f;
            uint8_t glowAlpha = static_cast<uint8_t>(40 * mBrightness * (4 - i) / 4);

            uint32_t glowColor = (glowAlpha << 24) |
                                (((baseColor >> 16) & 0xFF) << 16) |
                                (((baseColor >> 8) & 0xFF) << 8) |
                                (baseColor & 0xFF);

            canvas.setFillStyle(glowColor);
            canvas.beginPath();

            switch (mShape) {
                case Shape::Circle:
                    canvas.arc(cx, cy, glowSize, 0, 2 * 3.14159265f);
                    break;
                case Shape::Square:
                    canvas.rect(cx - glowSize, cy - glowSize, glowSize * 2, glowSize * 2);
                    break;
                case Shape::RoundedSquare:
                    canvas.roundRect(cx - glowSize, cy - glowSize,
                                   glowSize * 2, glowSize * 2, glowSize * 0.3f);
                    break;
            }
            canvas.fill();
        }
    }

    // Draw the LED body
    float ledSize = size * 0.4f;
    canvas.setFillStyle(color);
    canvas.beginPath();

    switch (mShape) {
        case Shape::Circle:
            canvas.arc(cx, cy, ledSize, 0, 2 * 3.14159265f);
            break;
        case Shape::Square:
            canvas.rect(cx - ledSize, cy - ledSize, ledSize * 2, ledSize * 2);
            break;
        case Shape::RoundedSquare:
            canvas.roundRect(cx - ledSize, cy - ledSize,
                           ledSize * 2, ledSize * 2, ledSize * 0.3f);
            break;
    }
    canvas.fill();

    // Draw highlight (reflection effect)
    if (mIsOn && mBrightness > 0.5f) {
        float highlightSize = ledSize * 0.3f;
        float highlightX = cx - ledSize * 0.3f;
        float highlightY = cy - ledSize * 0.3f;

        uint8_t highlightAlpha = static_cast<uint8_t>(180 * (mBrightness - 0.5f) * 2);
        canvas.setFillStyle((highlightAlpha << 24) | 0xFFFFFF);
        canvas.beginPath();
        canvas.arc(highlightX, highlightY, highlightSize, 0, 2 * 3.14159265f);
        canvas.fill();
    }

    // Draw bezel/rim
    canvas.setStrokeStyle(mStyle.frameColor);
    canvas.setLineWidth(1.f);
    canvas.beginPath();

    switch (mShape) {
        case Shape::Circle:
            canvas.arc(cx, cy, ledSize, 0, 2 * 3.14159265f);
            break;
        case Shape::Square:
            canvas.rect(cx - ledSize, cy - ledSize, ledSize * 2, ledSize * 2);
            break;
        case Shape::RoundedSquare:
            canvas.roundRect(cx - ledSize, cy - ledSize,
                           ledSize * 2, ledSize * 2, ledSize * 0.3f);
            break;
    }
    canvas.stroke();
}

} // namespace mgfx
