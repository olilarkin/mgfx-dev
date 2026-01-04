// MGFX Clay UI Integration - Implementation

#include "mgfx_clay.h"
#include "mgfx_canvas.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <iostream>
#include <vector>

#define CLAY_IMPLEMENTATION
#include <clay.h>

namespace mgfx {

namespace {

static ClayMeasureTextCallback g_measureTextCallback;
static std::vector<std::string> g_fonts;

Clay_Dimensions clayMeasureText(Clay_StringSlice text, Clay_TextElementConfig* config, void* /*userData*/)
{
    if (!g_measureTextCallback || !config) {
        return {static_cast<float>(text.length) * config->fontSize * 0.6f,
                static_cast<float>(config->fontSize)};
    }
    auto [width, height] = g_measureTextCallback(text.chars, text.length, config->fontId, config->fontSize);
    return {width, height};
}

uint32_t clayColorToARGB(Clay_Color c)
{
    uint8_t a = static_cast<uint8_t>(std::clamp(c.a, 0.0f, 255.0f));
    uint8_t r = static_cast<uint8_t>(std::clamp(c.r, 0.0f, 255.0f));
    uint8_t g = static_cast<uint8_t>(std::clamp(c.g, 0.0f, 255.0f));
    uint8_t b = static_cast<uint8_t>(std::clamp(c.b, 0.0f, 255.0f));
    return (static_cast<uint32_t>(a) << 24) | (static_cast<uint32_t>(r) << 16) |
           (static_cast<uint32_t>(g) << 8) | static_cast<uint32_t>(b);
}

Clay_Color toClayColor(const ClayColor& c) { return {c.r, c.g, c.b, c.a}; }
Clay_CornerRadius toClayCornerRadius(const ClayCornerRadius& r) { return {r.topLeft, r.topRight, r.bottomLeft, r.bottomRight}; }

} // anonymous namespace

// ============================================================================
// ClayContext Implementation
// ============================================================================

struct ClayContext::Impl {
    Clay_Arena arena{};
    Clay_Context* clayContext = nullptr;
    Clay_RenderCommandArray lastCommands{};
    float width = 0, height = 0;
    bool initialized = false;
    std::vector<std::unique_ptr<std::string>> frameStrings;  // Strings kept alive during frame

    ~Impl() { if (arena.memory) free(arena.memory); }
};

ClayContext::ClayContext() : impl_(std::make_unique<Impl>()) {}
ClayContext::~ClayContext() = default;
ClayContext::ClayContext(ClayContext&&) noexcept = default;
ClayContext& ClayContext::operator=(ClayContext&&) noexcept = default;

void ClayContext::initialize(float width, float height)
{
    impl_->width = width;
    impl_->height = height;

    uint32_t memSize = Clay_MinMemorySize();
    impl_->arena = Clay_CreateArenaWithCapacityAndMemory(memSize, malloc(memSize));

    auto errorHandler = [](Clay_ErrorData error) {
        std::cerr << "[Clay Error] " << std::string(error.errorText.chars, error.errorText.length) << std::endl;
    };

    impl_->clayContext = Clay_Initialize(impl_->arena, Clay_Dimensions{width, height}, Clay_ErrorHandler{errorHandler, nullptr});
    Clay_SetMeasureTextFunction(clayMeasureText, nullptr);
    impl_->initialized = true;
}

void ClayContext::setDimensions(float width, float height)
{
    impl_->width = width;
    impl_->height = height;
    if (impl_->initialized) Clay_SetLayoutDimensions(Clay_Dimensions{width, height});
}

void ClayContext::setPointerState(float x, float y, bool pressed)
{
    Clay_SetPointerState(Clay_Vector2{x, y}, pressed);
}

void ClayContext::updateScroll(float deltaX, float deltaY, float deltaTime)
{
    Clay_UpdateScrollContainers(true, Clay_Vector2{deltaX, deltaY}, deltaTime);
}

void ClayContext::setMeasureTextCallback(ClayMeasureTextCallback callback)
{
    g_measureTextCallback = std::move(callback);
}

void ClayContext::beginLayout()
{
    if (!impl_->initialized) initialize(impl_->width > 0 ? impl_->width : 800, impl_->height > 0 ? impl_->height : 600);
    impl_->frameStrings.clear();  // Clear strings from previous frame
    Clay_BeginLayout();
}

void ClayContext::endLayout() { impl_->lastCommands = Clay_EndLayout(); }

void ClayContext::render(Canvas2D& canvas, ClayRenderer& renderer) {
    Clay_RenderCommandArray commands = impl_->lastCommands;

    for (int32_t i = 0; i < commands.length; i++) {
        Clay_RenderCommand* cmd = Clay_RenderCommandArray_Get(&commands, i);
        Clay_BoundingBox box = cmd->boundingBox;

        switch (cmd->commandType) {
            case CLAY_RENDER_COMMAND_TYPE_RECTANGLE: {
                auto& rect = cmd->renderData.rectangle;
                canvas.setFillStyle(clayColorToARGB(rect.backgroundColor));

                if (rect.cornerRadius.topLeft > 0 || rect.cornerRadius.topRight > 0 ||
                    rect.cornerRadius.bottomLeft > 0 || rect.cornerRadius.bottomRight > 0) {
                    float avgRadius = (rect.cornerRadius.topLeft + rect.cornerRadius.topRight +
                                       rect.cornerRadius.bottomLeft + rect.cornerRadius.bottomRight) / 4.0f;
                    canvas.beginPath();
                    canvas.roundRect(box.x, box.y, box.width, box.height, avgRadius);
                    canvas.fill();
                } else {
                    canvas.fillRect(box.x, box.y, box.width, box.height);
                }
                break;
            }

            case CLAY_RENDER_COMMAND_TYPE_TEXT: {
                auto& text = cmd->renderData.text;
                canvas.setFillStyle(clayColorToARGB(text.textColor));

                // Use the text element's fontSize, with the registered font family
                char fontBuf[128];
                snprintf(fontBuf, sizeof(fontBuf), "%dpx sans-serif", text.fontSize > 0 ? text.fontSize : 16);
                canvas.setFont(fontBuf);

                std::string textStr(text.stringContents.chars, text.stringContents.length);
                float baseline = box.y + box.height * 0.8f;
                canvas.fillText(textStr.c_str(), box.x, baseline);
                break;
            }

            case CLAY_RENDER_COMMAND_TYPE_BORDER: {
                auto& border = cmd->renderData.border;
                canvas.setStrokeStyle(clayColorToARGB(border.color));

                if (border.width.top > 0) {
                    canvas.setLineWidth(static_cast<float>(border.width.top));
                    canvas.beginPath();
                    canvas.moveTo(box.x, box.y + border.width.top / 2.0f);
                    canvas.lineTo(box.x + box.width, box.y + border.width.top / 2.0f);
                    canvas.stroke();
                }
                if (border.width.bottom > 0) {
                    canvas.setLineWidth(static_cast<float>(border.width.bottom));
                    canvas.beginPath();
                    canvas.moveTo(box.x, box.y + box.height - border.width.bottom / 2.0f);
                    canvas.lineTo(box.x + box.width, box.y + box.height - border.width.bottom / 2.0f);
                    canvas.stroke();
                }
                if (border.width.left > 0) {
                    canvas.setLineWidth(static_cast<float>(border.width.left));
                    canvas.beginPath();
                    canvas.moveTo(box.x + border.width.left / 2.0f, box.y);
                    canvas.lineTo(box.x + border.width.left / 2.0f, box.y + box.height);
                    canvas.stroke();
                }
                if (border.width.right > 0) {
                    canvas.setLineWidth(static_cast<float>(border.width.right));
                    canvas.beginPath();
                    canvas.moveTo(box.x + box.width - border.width.right / 2.0f, box.y);
                    canvas.lineTo(box.x + box.width - border.width.right / 2.0f, box.y + box.height);
                    canvas.stroke();
                }
                break;
            }

            case CLAY_RENDER_COMMAND_TYPE_SCISSOR_START:
                canvas.save();
                canvas.beginPath();
                canvas.rect(box.x, box.y, box.width, box.height);
                canvas.clip();
                break;

            case CLAY_RENDER_COMMAND_TYPE_SCISSOR_END:
                canvas.restore();
                break;

            case CLAY_RENDER_COMMAND_TYPE_IMAGE:
                canvas.setFillStyle(0x80808080);
                canvas.fillRect(box.x, box.y, box.width, box.height);
                break;

            case CLAY_RENDER_COMMAND_TYPE_CUSTOM:
            case CLAY_RENDER_COMMAND_TYPE_NONE:
            default:
                break;
        }
    }
}
bool ClayContext::isHovered() const { return Clay_Hovered(); }
bool ClayContext::pointerOver(uint32_t elementId) const { return Clay_PointerOver(Clay_ElementId{elementId, 0, 0, {}}); }

ClayElementData ClayContext::getElementData(uint32_t elementId) const
{
    Clay_ElementData data = Clay_GetElementData(Clay_ElementId{elementId, 0, 0, {}});
    return {data.boundingBox.x, data.boundingBox.y, data.boundingBox.width, data.boundingBox.height, data.found};
}

uint32_t ClayContext::openElement(const char* id, const ClayLayout& layout, const ClayRectConfig* rect, const ClayBorderConfig* border)
{
    return openElement(id, 0, layout, rect, border);
}

uint32_t ClayContext::openElement(const char* id, int index, const ClayLayout& layout, const ClayRectConfig* rect, const ClayBorderConfig* border)
{
    Clay_ElementId elementId = index > 0
        ? Clay__HashStringWithOffset(Clay_String{true, static_cast<int32_t>(strlen(id)), id}, index, 0)
        : Clay__HashString(Clay_String{true, static_cast<int32_t>(strlen(id)), id}, 0);

    Clay__OpenElementWithId(elementId);

    Clay_LayoutConfig layoutConfig{};

    auto setSizing = [](Clay_SizingAxis& axis, const ClaySizing& s) {
        switch (s.type) {
            case ClaySizingType::Fit: axis = {{{s.min, s.max}}, CLAY__SIZING_TYPE_FIT}; break;
            case ClaySizingType::Grow: axis = {{{s.min, s.max}}, CLAY__SIZING_TYPE_GROW}; break;
            case ClaySizingType::Fixed: axis = {{{s.value, s.value}}, CLAY__SIZING_TYPE_FIXED}; break;
            case ClaySizingType::Percent: axis = {{.percent = s.value}, CLAY__SIZING_TYPE_PERCENT}; break;
        }
    };

    setSizing(layoutConfig.sizing.width, layout.width);
    setSizing(layoutConfig.sizing.height, layout.height);
    layoutConfig.padding = {layout.padding.left, layout.padding.right, layout.padding.top, layout.padding.bottom};
    layoutConfig.childGap = layout.childGap;
    layoutConfig.layoutDirection = layout.direction == ClayLayoutDirection::TopToBottom ? CLAY_TOP_TO_BOTTOM : CLAY_LEFT_TO_RIGHT;

    switch (layout.alignX) {
        case ClayAlignX::Left: layoutConfig.childAlignment.x = CLAY_ALIGN_X_LEFT; break;
        case ClayAlignX::Center: layoutConfig.childAlignment.x = CLAY_ALIGN_X_CENTER; break;
        case ClayAlignX::Right: layoutConfig.childAlignment.x = CLAY_ALIGN_X_RIGHT; break;
    }
    switch (layout.alignY) {
        case ClayAlignY::Top: layoutConfig.childAlignment.y = CLAY_ALIGN_Y_TOP; break;
        case ClayAlignY::Center: layoutConfig.childAlignment.y = CLAY_ALIGN_Y_CENTER; break;
        case ClayAlignY::Bottom: layoutConfig.childAlignment.y = CLAY_ALIGN_Y_BOTTOM; break;
    }

    Clay_ElementDeclaration decl{};
    decl.layout = layoutConfig;

    if (rect && (rect->color.a > 0 || rect->cornerRadius.topLeft > 0)) {
        decl.backgroundColor = toClayColor(rect->color);
        decl.cornerRadius = toClayCornerRadius(rect->cornerRadius);
    }

    if (border && (border->width.left > 0 || border->width.right > 0 || border->width.top > 0 || border->width.bottom > 0)) {
        decl.border.color = toClayColor(border->color);
        decl.border.width = {border->width.left, border->width.right, border->width.top, border->width.bottom, border->width.betweenChildren};
    }

    Clay__ConfigureOpenElement(decl);
    return elementId.id;
}

void ClayContext::closeElement() { Clay__CloseElement(); }

void ClayContext::text(const char* textStr, const ClayTextConfig& config)
{
    Clay_TextElementConfig textConfig{};
    textConfig.textColor = toClayColor(config.color);
    textConfig.fontId = config.fontId;
    textConfig.fontSize = config.fontSize;
    textConfig.letterSpacing = config.letterSpacing;
    textConfig.lineHeight = config.lineHeight;

    switch (config.wrapMode) {
        case ClayTextWrap::Words: textConfig.wrapMode = CLAY_TEXT_WRAP_WORDS; break;
        case ClayTextWrap::Newlines: textConfig.wrapMode = CLAY_TEXT_WRAP_NEWLINES; break;
        case ClayTextWrap::None: textConfig.wrapMode = CLAY_TEXT_WRAP_NONE; break;
    }
    switch (config.alignment) {
        case ClayTextAlign::Left: textConfig.textAlignment = CLAY_TEXT_ALIGN_LEFT; break;
        case ClayTextAlign::Center: textConfig.textAlignment = CLAY_TEXT_ALIGN_CENTER; break;
        case ClayTextAlign::Right: textConfig.textAlignment = CLAY_TEXT_ALIGN_RIGHT; break;
    }

    // Store the string to keep it alive during the frame
    impl_->frameStrings.push_back(std::make_unique<std::string>(textStr));
    const std::string& stored = *impl_->frameStrings.back();
    Clay__OpenTextElement(Clay_String{true, static_cast<int32_t>(stored.length()), stored.c_str()}, Clay__StoreTextElementConfig(textConfig));
}

void ClayContext::setDebugEnabled(bool enabled) { Clay_SetDebugModeEnabled(enabled); }
bool ClayContext::isDebugEnabled() const { return Clay_IsDebugModeEnabled(); }

// ============================================================================
// ClayRenderer Implementation
// ============================================================================

struct ClayRenderer::Impl {
    std::vector<std::string> fonts;
};

ClayRenderer::ClayRenderer() : impl_(std::make_unique<Impl>()) { registerFont("16px sans-serif"); }
ClayRenderer::~ClayRenderer() = default;

uint16_t ClayRenderer::registerFont(const char* fontSpec)
{
    impl_->fonts.push_back(fontSpec);
    g_fonts.push_back(fontSpec);
    return static_cast<uint16_t>(impl_->fonts.size() - 1);
}

const char* ClayRenderer::getFontSpec(uint16_t fontId) const
{
    return fontId < impl_->fonts.size() ? impl_->fonts[fontId].c_str() : "16px sans-serif";
}

} // namespace mgfx
