// MGFX Clay UI Integration
// Provides layout and rendering using the Clay UI library
// https://github.com/nicbarker/clay

#pragma once

#include "mgfx_types.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <string>

namespace mgfx {

class Canvas2D;

// Clay color (RGBA 0-255)
struct ClayColor {
    float r = 0, g = 0, b = 0, a = 255;
};

// Clay sizing types
enum class ClaySizingType { Fit, Grow, Fixed, Percent };

// Clay layout direction
enum class ClayLayoutDirection { LeftToRight, TopToBottom };

// Clay alignment
enum class ClayAlignX { Left, Center, Right };
enum class ClayAlignY { Top, Center, Bottom };

// Text wrap mode
enum class ClayTextWrap { Words, Newlines, None };

// Text alignment
enum class ClayTextAlign { Left, Center, Right };

// Clay sizing axis configuration
struct ClaySizing {
    ClaySizingType type = ClaySizingType::Fit;
    float value = 0;     // For Fixed/Percent
    float min = 0;       // For Fit/Grow
    float max = 100000;  // For Fit/Grow
};

// Clay padding
struct ClayPadding {
    uint16_t left = 0, right = 0, top = 0, bottom = 0;

    ClayPadding() = default;
    explicit ClayPadding(uint16_t all) : left(all), right(all), top(all), bottom(all) {}
    ClayPadding(uint16_t h, uint16_t v) : left(h), right(h), top(v), bottom(v) {}
    ClayPadding(uint16_t l, uint16_t r, uint16_t t, uint16_t b) : left(l), right(r), top(t), bottom(b) {}
};

// Clay corner radius
struct ClayCornerRadius {
    float topLeft = 0, topRight = 0, bottomLeft = 0, bottomRight = 0;

    ClayCornerRadius() = default;
    explicit ClayCornerRadius(float all) : topLeft(all), topRight(all), bottomLeft(all), bottomRight(all) {}
};

// Clay layout configuration
struct ClayLayout {
    ClaySizing width;
    ClaySizing height;
    ClayPadding padding;
    uint16_t childGap = 0;
    ClayLayoutDirection direction = ClayLayoutDirection::LeftToRight;
    ClayAlignX alignX = ClayAlignX::Left;
    ClayAlignY alignY = ClayAlignY::Top;
};

// Clay text configuration
struct ClayTextConfig {
    ClayColor color = {255, 255, 255, 255};
    uint16_t fontId = 0;
    uint16_t fontSize = 16;
    uint16_t letterSpacing = 0;
    uint16_t lineHeight = 0;
    ClayTextWrap wrapMode = ClayTextWrap::Words;
    ClayTextAlign alignment = ClayTextAlign::Left;
};

// Clay rectangle configuration
struct ClayRectConfig {
    ClayColor color = {0, 0, 0, 0};
    ClayCornerRadius cornerRadius;
};

// Clay border width
struct ClayBorderWidth {
    uint16_t left = 0, right = 0, top = 0, bottom = 0, betweenChildren = 0;

    ClayBorderWidth() = default;
    explicit ClayBorderWidth(uint16_t all) : left(all), right(all), top(all), bottom(all) {}
};

// Clay border configuration
struct ClayBorderConfig {
    ClayColor color = {255, 255, 255, 255};
    ClayBorderWidth width;
    ClayCornerRadius cornerRadius;
};

// Callback for measuring text
using ClayMeasureTextCallback = std::function<std::pair<float, float>(const char* text, int length, uint16_t fontId, uint16_t fontSize)>;

// Element data returned by Clay
struct ClayElementData {
    float x = 0, y = 0, width = 0, height = 0;
    bool found = false;
};

// Forward declare
class ClayRenderer;

// Clay context manages the UI layout state
class MGFX_API ClayContext {
public:
    ClayContext();
    ~ClayContext();

    ClayContext(const ClayContext&) = delete;
    ClayContext& operator=(const ClayContext&) = delete;
    ClayContext(ClayContext&&) noexcept;
    ClayContext& operator=(ClayContext&&) noexcept;

    void initialize(float width, float height);
    void setDimensions(float width, float height);
    void setPointerState(float x, float y, bool pressed);
    void updateScroll(float deltaX, float deltaY, float deltaTime);
    void setMeasureTextCallback(ClayMeasureTextCallback callback);

    void beginLayout();
    void endLayout();
    void render(Canvas2D& canvas, ClayRenderer& renderer);

    bool isHovered() const;
    bool pointerOver(uint32_t elementId) const;
    ClayElementData getElementData(uint32_t elementId) const;

    uint32_t openElement(const char* id, const ClayLayout& layout = {}, const ClayRectConfig* rect = nullptr, const ClayBorderConfig* border = nullptr);
    uint32_t openElement(const char* id, int index, const ClayLayout& layout = {}, const ClayRectConfig* rect = nullptr, const ClayBorderConfig* border = nullptr);
    void closeElement();
    void text(const char* text, const ClayTextConfig& config);

    void setDebugEnabled(bool enabled);
    bool isDebugEnabled() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

// Clay renderer - renders Clay commands to Canvas2D
class MGFX_API ClayRenderer {
public:
    ClayRenderer();
    ~ClayRenderer();

    ClayRenderer(const ClayRenderer&) = delete;
    ClayRenderer& operator=(const ClayRenderer&) = delete;

    uint16_t registerFont(const char* fontSpec);
    const char* getFontSpec(uint16_t fontId) const;

private:
    friend class ClayContext;
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace mgfx
