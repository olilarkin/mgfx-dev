#pragma once

// MGFX Layout Rectangle
//
// A rectangle type with chainable subdivision methods, inspired by iPlug2's IRECT.
// Uses left/top/right/bottom (LTRB) internally for efficient subdivision,
// with convenience accessors for x/y/width/height.
//
// Example usage:
//   Rect bounds(0, 0, 800, 600);
//
//   // Subdivision (iPlug2 pattern)
//   auto left = bounds.fracHorizontal(0.3);           // Left 30%
//   auto right = bounds.fracHorizontal(0.7, true);    // Right 70%
//
//   auto top = bounds.fracVertical(0.2, true);        // Top 20%
//   auto bottom = bounds.fracVertical(0.8);           // Bottom 80%
//
//   auto row1 = bounds.subVertical(3, 0);             // First of 3 rows
//   auto cell = bounds.gridCell(4, 3, 1, 2);          // Grid cell at row 1, col 2
//
//   // Transforms
//   auto padded = bounds.padded(10);                  // Shrink by 10px
//   auto centered = inner.centeredIn(outer);          // Center inner in outer

#include "mgfx_types.h"

#include <algorithm>
#include <cmath>

namespace mgfx {

/// Layout direction for subdivision and layout operations
enum class Direction {
    Horizontal,
    Vertical
};

/// Rectangle with LTRB storage and chainable layout methods.
struct MGFX_API Rect {
    float left = 0.f;
    float top = 0.f;
    float right = 0.f;
    float bottom = 0.f;

    // ─────────────────────────────────────────────────────────────────────────
    // Constructors
    // ─────────────────────────────────────────────────────────────────────────

    constexpr Rect() = default;

    /// LTRB constructor (internal representation)
    constexpr Rect(float l, float t, float r, float b)
        : left(l), top(t), right(r), bottom(b) {}

    /// XYWH constructor (common for UI code)
    static constexpr Rect xywh(float x, float y, float w, float h) {
        return Rect(x, y, x + w, y + h);
    }

    /// Create from origin and size
    static constexpr Rect fromOriginSize(float x, float y, float w, float h) {
        return Rect(x, y, x + w, y + h);
    }

    /// Create from center and size
    static constexpr Rect fromCenter(float cx, float cy, float w, float h) {
        return Rect(cx - w * 0.5f, cy - h * 0.5f, cx + w * 0.5f, cy + h * 0.5f);
    }

    // ─────────────────────────────────────────────────────────────────────────
    // Basic Queries
    // ─────────────────────────────────────────────────────────────────────────

    constexpr float width() const { return right - left; }
    constexpr float height() const { return bottom - top; }
    constexpr float x() const { return left; }
    constexpr float y() const { return top; }
    constexpr float midX() const { return (left + right) * 0.5f; }
    constexpr float midY() const { return (top + bottom) * 0.5f; }
    constexpr float area() const { return width() * height(); }
    constexpr bool isEmpty() const { return width() <= 0 || height() <= 0; }

    /// Check if point is inside (exclusive of right/bottom edges)
    constexpr bool contains(float px, float py) const {
        return px >= left && px < right && py >= top && py < bottom;
    }

    /// Check if point is inside (inclusive of all edges)
    constexpr bool containsInclusive(float px, float py) const {
        return px >= left && px <= right && py >= top && py <= bottom;
    }

    /// Check if this rect intersects with another
    constexpr bool intersects(const Rect& other) const {
        return left < other.right && right > other.left &&
               top < other.bottom && bottom > other.top;
    }

    // ─────────────────────────────────────────────────────────────────────────
    // Subdivision - Fractional (iPlug2's FracRect pattern)
    // ─────────────────────────────────────────────────────────────────────────

    /// Get a horizontal fraction of this rect
    /// @param frac Fraction of width (0.0 to 1.0)
    /// @param fromRight If true, take from right side; if false, take from left
    [[nodiscard]] constexpr Rect fracHorizontal(float frac, bool fromRight = false) const {
        float w = width() * frac;
        if (fromRight) {
            return Rect(right - w, top, right, bottom);
        }
        return Rect(left, top, left + w, bottom);
    }

    /// Get a vertical fraction of this rect
    /// @param frac Fraction of height (0.0 to 1.0)
    /// @param fromTop If true, take from top; if false, take from bottom
    [[nodiscard]] constexpr Rect fracVertical(float frac, bool fromTop = false) const {
        float h = height() * frac;
        if (fromTop) {
            return Rect(left, top, right, top + h);
        }
        return Rect(left, bottom - h, right, bottom);
    }

    /// Get a fraction in the specified direction
    [[nodiscard]] constexpr Rect frac(Direction dir, float frac, bool fromEnd = false) const {
        if (dir == Direction::Horizontal) {
            return fracHorizontal(frac, fromEnd);
        }
        return fracVertical(frac, fromEnd);
    }

    // ─────────────────────────────────────────────────────────────────────────
    // Subdivision - Equal Slices (iPlug2's SubRect pattern)
    // ─────────────────────────────────────────────────────────────────────────

    /// Divide horizontally into N equal slices and get slice at index
    /// @param numSlices Total number of slices
    /// @param sliceIdx Zero-based slice index (0 = leftmost)
    [[nodiscard]] constexpr Rect subHorizontal(int numSlices, int sliceIdx) const {
        float sliceWidth = width() / static_cast<float>(numSlices);
        float l = left + sliceWidth * static_cast<float>(sliceIdx);
        return Rect(l, top, l + sliceWidth, bottom);
    }

    /// Divide vertically into N equal slices and get slice at index
    /// @param numSlices Total number of slices
    /// @param sliceIdx Zero-based slice index (0 = topmost)
    [[nodiscard]] constexpr Rect subVertical(int numSlices, int sliceIdx) const {
        float sliceHeight = height() / static_cast<float>(numSlices);
        float t = top + sliceHeight * static_cast<float>(sliceIdx);
        return Rect(left, t, right, t + sliceHeight);
    }

    /// Divide in the specified direction into N equal slices
    [[nodiscard]] constexpr Rect sub(Direction dir, int numSlices, int sliceIdx) const {
        if (dir == Direction::Horizontal) {
            return subHorizontal(numSlices, sliceIdx);
        }
        return subVertical(numSlices, sliceIdx);
    }

    /// Get a cell from a grid layout
    /// @param rows Total rows
    /// @param cols Total columns
    /// @param row Zero-based row index (0 = top)
    /// @param col Zero-based column index (0 = left)
    [[nodiscard]] constexpr Rect gridCell(int rows, int cols, int row, int col) const {
        return subVertical(rows, row).subHorizontal(cols, col);
    }

    // ─────────────────────────────────────────────────────────────────────────
    // Transforms - Padding and Insets
    // ─────────────────────────────────────────────────────────────────────────

    /// Expand or shrink by a uniform amount (positive = shrink, negative = expand)
    [[nodiscard]] constexpr Rect padded(float padding) const {
        return Rect(left + padding, top + padding, right - padding, bottom - padding);
    }

    /// Expand or shrink with different amounts per side
    [[nodiscard]] constexpr Rect padded(float padLeft, float padTop, float padRight, float padBottom) const {
        return Rect(left + padLeft, top + padTop, right - padRight, bottom - padBottom);
    }

    /// Expand or shrink with horizontal and vertical amounts
    [[nodiscard]] constexpr Rect paddedHV(float horizontal, float vertical) const {
        return Rect(left + horizontal, top + vertical, right - horizontal, bottom - vertical);
    }

    // ─────────────────────────────────────────────────────────────────────────
    // Transforms - Translation and Scaling
    // ─────────────────────────────────────────────────────────────────────────

    /// Translate by offset
    [[nodiscard]] constexpr Rect translated(float dx, float dy) const {
        return Rect(left + dx, top + dy, right + dx, bottom + dy);
    }

    /// Move to a new position (preserving size)
    [[nodiscard]] constexpr Rect movedTo(float newX, float newY) const {
        float w = width();
        float h = height();
        return Rect(newX, newY, newX + w, newY + h);
    }

    /// Scale from top-left corner
    [[nodiscard]] constexpr Rect scaled(float sx, float sy) const {
        return Rect(left, top, left + width() * sx, top + height() * sy);
    }

    /// Scale from center
    [[nodiscard]] constexpr Rect scaledFromCenter(float sx, float sy) const {
        float cx = midX();
        float cy = midY();
        float hw = width() * 0.5f * sx;
        float hh = height() * 0.5f * sy;
        return Rect(cx - hw, cy - hh, cx + hw, cy + hh);
    }

    // ─────────────────────────────────────────────────────────────────────────
    // Transforms - Centering and Alignment
    // ─────────────────────────────────────────────────────────────────────────

    /// Center this rect inside another (preserving size)
    [[nodiscard]] constexpr Rect centeredIn(const Rect& outer) const {
        float w = width();
        float h = height();
        float cx = outer.midX() - w * 0.5f;
        float cy = outer.midY() - h * 0.5f;
        return Rect(cx, cy, cx + w, cy + h);
    }

    /// Create a rect of given size centered in this rect
    [[nodiscard]] constexpr Rect centeredInside(float w, float h) const {
        float cx = midX() - w * 0.5f;
        float cy = midY() - h * 0.5f;
        return Rect(cx, cy, cx + w, cy + h);
    }

    // ─────────────────────────────────────────────────────────────────────────
    // Corner Extraction (iPlug2's GetFrom*HC pattern)
    // ─────────────────────────────────────────────────────────────────────────

    /// Extract rect from top-left corner
    [[nodiscard]] constexpr Rect fromTopLeft(float w, float h) const {
        return Rect(left, top, left + w, top + h);
    }

    /// Extract rect from top-right corner
    [[nodiscard]] constexpr Rect fromTopRight(float w, float h) const {
        return Rect(right - w, top, right, top + h);
    }

    /// Extract rect from bottom-left corner
    [[nodiscard]] constexpr Rect fromBottomLeft(float w, float h) const {
        return Rect(left, bottom - h, left + w, bottom);
    }

    /// Extract rect from bottom-right corner
    [[nodiscard]] constexpr Rect fromBottomRight(float w, float h) const {
        return Rect(right - w, bottom - h, right, bottom);
    }

    /// Extract rect from left edge (full height)
    [[nodiscard]] constexpr Rect fromLeft(float w) const {
        return Rect(left, top, left + w, bottom);
    }

    /// Extract rect from right edge (full height)
    [[nodiscard]] constexpr Rect fromRight(float w) const {
        return Rect(right - w, top, right, bottom);
    }

    /// Extract rect from top edge (full width)
    [[nodiscard]] constexpr Rect fromTop(float h) const {
        return Rect(left, top, right, top + h);
    }

    /// Extract rect from bottom edge (full width)
    [[nodiscard]] constexpr Rect fromBottom(float h) const {
        return Rect(left, bottom - h, right, bottom);
    }

    // ─────────────────────────────────────────────────────────────────────────
    // Set Operations
    // ─────────────────────────────────────────────────────────────────────────

    /// Compute intersection with another rect
    [[nodiscard]] Rect intersection(const Rect& other) const {
        return Rect(
            std::max(left, other.left),
            std::max(top, other.top),
            std::min(right, other.right),
            std::min(bottom, other.bottom)
        );
    }

    /// Compute union (bounding box) with another rect
    [[nodiscard]] Rect united(const Rect& other) const {
        if (isEmpty()) return other;
        if (other.isEmpty()) return *this;
        return Rect(
            std::min(left, other.left),
            std::min(top, other.top),
            std::max(right, other.right),
            std::max(bottom, other.bottom)
        );
    }

    // ─────────────────────────────────────────────────────────────────────────
    // Pixel Alignment
    // ─────────────────────────────────────────────────────────────────────────

    /// Round to pixel boundaries (useful for crisp rendering)
    [[nodiscard]] Rect pixelAligned() const {
        return Rect(
            std::floor(left),
            std::floor(top),
            std::ceil(right),
            std::ceil(bottom)
        );
    }

    /// Round to scaled pixel boundaries (for HiDPI)
    [[nodiscard]] Rect pixelAligned(float scale) const {
        float invScale = 1.f / scale;
        return Rect(
            std::floor(left * scale) * invScale,
            std::floor(top * scale) * invScale,
            std::ceil(right * scale) * invScale,
            std::ceil(bottom * scale) * invScale
        );
    }

    // ─────────────────────────────────────────────────────────────────────────
    // Comparison
    // ─────────────────────────────────────────────────────────────────────────

    constexpr bool operator==(const Rect& other) const {
        return left == other.left && top == other.top &&
               right == other.right && bottom == other.bottom;
    }

    constexpr bool operator!=(const Rect& other) const {
        return !(*this == other);
    }
};

} // namespace mgfx
