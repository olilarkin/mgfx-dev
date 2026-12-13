#pragma once

// MGFX Specialty Controls
//
// Specialized controls: musical keyboard, color picker, LED indicator.

#include "mgfx_controls_vector.h"

#include <functional>
#include <vector>

namespace mgfx {

// ─────────────────────────────────────────────────────────────────────────────
// VectorKeyboard - Musical Keyboard
// ─────────────────────────────────────────────────────────────────────────────

/// Vector-rendered musical keyboard with note on/off callbacks.
class MGFX_API VectorKeyboard : public VectorMixin<Widget> {
public:
    explicit VectorKeyboard(const Rect& bounds, int startNote = 36, int numKeys = 25);

    // ─────────────────────────────────────────────────────────────────────────
    // Configuration
    // ─────────────────────────────────────────────────────────────────────────

    /// Note range
    int startNote() const { return mStartNote; }
    int numKeys() const { return mNumKeys; }
    void setNoteRange(int startNote, int numKeys);

    /// Colors
    uint32_t whiteKeyColor() const { return mWhiteKeyColor; }
    void setWhiteKeyColor(uint32_t color) { mWhiteKeyColor = color; setDirty(); }

    uint32_t blackKeyColor() const { return mBlackKeyColor; }
    void setBlackKeyColor(uint32_t color) { mBlackKeyColor = color; setDirty(); }

    uint32_t pressedKeyColor() const { return mPressedKeyColor; }
    void setPressedKeyColor(uint32_t color) { mPressedKeyColor = color; setDirty(); }

    /// Black key dimensions (relative to white key)
    float blackKeyWidthRatio() const { return mBlackKeyWidthRatio; }
    void setBlackKeyWidthRatio(float ratio) { mBlackKeyWidthRatio = ratio; setDirty(); }

    float blackKeyHeightRatio() const { return mBlackKeyHeightRatio; }
    void setBlackKeyHeightRatio(float ratio) { mBlackKeyHeightRatio = ratio; setDirty(); }

    // ─────────────────────────────────────────────────────────────────────────
    // External Note Control
    // ─────────────────────────────────────────────────────────────────────────

    /// Set note state externally (e.g., from MIDI input)
    void setNoteOn(int note, float velocity = 1.f);
    void setNoteOff(int note);
    void allNotesOff();

    /// Check if a note is currently on
    bool isNoteOn(int note) const;

    // ─────────────────────────────────────────────────────────────────────────
    // Callbacks
    // ─────────────────────────────────────────────────────────────────────────

    using NoteCallback = std::function<void(int note, float velocity)>;
    void setOnNoteOn(NoteCallback callback) { mOnNoteOn = std::move(callback); }
    void setOnNoteOff(NoteCallback callback) { mOnNoteOff = std::move(callback); }

    // ─────────────────────────────────────────────────────────────────────────
    // Widget Interface
    // ─────────────────────────────────────────────────────────────────────────

    void draw(Canvas2D& canvas) override;
    bool onMouseDown(float x, float y, MouseButton btn, Modifiers mods) override;
    bool onMouseUp(float x, float y, MouseButton btn, Modifiers mods) override;
    void onMouseDrag(float x, float y, float dx, float dy, Modifiers mods) override;
    void onMouseLeave() override;

private:
    /// Returns true if note is a black key
    static bool isBlackKey(int note);

    /// Count white keys in range
    int countWhiteKeys() const;

    /// Get note at screen position (-1 if none)
    int noteAtPosition(float x, float y) const;

    /// Get the rectangle for a specific note
    Rect keyRect(int note) const;

    int mStartNote = 36;  // C2
    int mNumKeys = 25;    // 2 octaves + 1

    uint32_t mWhiteKeyColor = 0xFFFFFFFF;
    uint32_t mBlackKeyColor = 0xFF202020;
    uint32_t mPressedKeyColor = 0xFF3498DB;

    float mBlackKeyWidthRatio = 0.6f;
    float mBlackKeyHeightRatio = 0.6f;

    std::vector<float> mNoteVelocities;  // 0 = off, >0 = velocity
    int mCurrentNote = -1;  // Note being pressed by mouse

    NoteCallback mOnNoteOn;
    NoteCallback mOnNoteOff;
};

// ─────────────────────────────────────────────────────────────────────────────
// VectorColorSwatch - Color Palette Picker
// ─────────────────────────────────────────────────────────────────────────────

/// Vector-rendered color palette picker with grid layout.
class MGFX_API VectorColorSwatch : public VectorMixin<Widget> {
public:
    explicit VectorColorSwatch(const Rect& bounds);

    // ─────────────────────────────────────────────────────────────────────────
    // Palette Configuration
    // ─────────────────────────────────────────────────────────────────────────

    /// Set the color palette
    void setColors(const std::vector<uint32_t>& colors);

    /// Get current palette
    const std::vector<uint32_t>& colors() const { return mColors; }

    /// Grid layout
    int columns() const { return mColumns; }
    void setColumns(int cols) { mColumns = std::max(1, cols); setDirty(); }

    /// Cell spacing
    float cellSpacing() const { return mCellSpacing; }
    void setCellSpacing(float spacing) { mCellSpacing = spacing; setDirty(); }

    /// Show selection indicator
    bool showSelection() const { return mShowSelection; }
    void setShowSelection(bool show) { mShowSelection = show; setDirty(); }

    // ─────────────────────────────────────────────────────────────────────────
    // Selection
    // ─────────────────────────────────────────────────────────────────────────

    /// Get/set selected color index (-1 = none)
    int selectedIndex() const { return mSelectedIndex; }
    void setSelectedIndex(int index);

    /// Get selected color (returns 0 if none selected)
    uint32_t selectedColor() const;

    // ─────────────────────────────────────────────────────────────────────────
    // Callback
    // ─────────────────────────────────────────────────────────────────────────

    using ColorCallback = std::function<void(int index, uint32_t color)>;
    void setOnColorSelected(ColorCallback callback) { mOnColorSelected = std::move(callback); }

    // ─────────────────────────────────────────────────────────────────────────
    // Widget Interface
    // ─────────────────────────────────────────────────────────────────────────

    void draw(Canvas2D& canvas) override;
    bool onMouseDown(float x, float y, MouseButton btn, Modifiers mods) override;

private:
    /// Get cell rect for color index
    Rect cellRect(int index) const;

    /// Get color index at position (-1 if none)
    int colorAtPosition(float x, float y) const;

    std::vector<uint32_t> mColors;
    int mColumns = 8;
    float mCellSpacing = 2.f;
    int mSelectedIndex = -1;
    bool mShowSelection = true;

    ColorCallback mOnColorSelected;
};

// ─────────────────────────────────────────────────────────────────────────────
// VectorLED - Glowing Indicator
// ─────────────────────────────────────────────────────────────────────────────

/// Vector-rendered LED indicator with glow effect.
class MGFX_API VectorLED : public VectorMixin<Widget> {
public:
    explicit VectorLED(const Rect& bounds);

    // ─────────────────────────────────────────────────────────────────────────
    // State
    // ─────────────────────────────────────────────────────────────────────────

    bool isOn() const { return mIsOn; }
    void setOn(bool on) { mIsOn = on; setDirty(); }
    void toggle() { setOn(!mIsOn); }

    /// Brightness (0-1) for dimming/animation
    float brightness() const { return mBrightness; }
    void setBrightness(float brightness);

    // ─────────────────────────────────────────────────────────────────────────
    // Appearance
    // ─────────────────────────────────────────────────────────────────────────

    /// LED colors
    uint32_t onColor() const { return mOnColor; }
    void setOnColor(uint32_t color) { mOnColor = color; setDirty(); }

    uint32_t offColor() const { return mOffColor; }
    void setOffColor(uint32_t color) { mOffColor = color; setDirty(); }

    /// Glow effect
    bool showGlow() const { return mShowGlow; }
    void setShowGlow(bool show) { mShowGlow = show; setDirty(); }

    float glowRadius() const { return mGlowRadius; }
    void setGlowRadius(float radius) { mGlowRadius = radius; setDirty(); }

    /// Shape
    enum class Shape { Circle, Square, RoundedSquare };
    Shape shape() const { return mShape; }
    void setShape(Shape shape) { mShape = shape; setDirty(); }

    // ─────────────────────────────────────────────────────────────────────────
    // Widget Interface
    // ─────────────────────────────────────────────────────────────────────────

    void draw(Canvas2D& canvas) override;

private:
    bool mIsOn = false;
    float mBrightness = 1.f;

    uint32_t mOnColor = 0xFF2ECC71;   // Green
    uint32_t mOffColor = 0xFF404040;  // Dark gray

    bool mShowGlow = true;
    float mGlowRadius = 8.f;

    Shape mShape = Shape::Circle;
};

} // namespace mgfx
