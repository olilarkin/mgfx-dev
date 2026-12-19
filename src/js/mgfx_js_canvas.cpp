#include "mgfx_js_internal.h"

#ifdef MGFX_HAS_JS

#include "mgfx_fonts.h"
#include "mgfx_widget.h"
#include "mgfx_widget_context.h"
#include "mgfx_controls.h"
#include "mgfx_controls_vector.h"
#include "mgfx_knob_design.h"
#include "mgfx_controls_meters.h"
#include "mgfx_controls_svg.h"
#include <SDL3/SDL.h>
#include <cstring>

#include "include/core/SkCanvas.h"
#include "include/core/SkImage.h"
#include "include/core/SkPaint.h"
#include "include/core/SkPath.h"
#include "include/core/SkRect.h"
#include "include/core/SkShader.h"
#include "include/core/SkSurface.h"
#ifdef MGFX_HAS_GRAPHITE
#include "mgfx_postprocess_effects.h"
#include "mgfx_graphite.h"
#include "include/gpu/graphite/BackendTexture.h"
#include "include/gpu/graphite/Image.h"
#include "include/gpu/graphite/Recorder.h"
#include "include/gpu/graphite/dawn/DawnGraphiteTypes.h"
#include "include/core/SkColorSpace.h"
#endif
#ifdef MGFX_HAS_IMGUI
#include <imgui.h>
#endif

namespace mgfx {
using namespace js_detail;

void JsContext::Impl::registerCanvasBindings()
{
    auto& ctx = *jsContext;

    // State
    registerFunc(ctx, "_canvas_save", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
        if (currentCanvas) currentCanvas->save();
        return c.undefined();
    });

    registerFunc(ctx, "_canvas_restore", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
        if (currentCanvas) currentCanvas->restore();
        return c.undefined();
    });

    // Transform
    registerFunc(ctx, "_canvas_scale", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (currentCanvas) {
            currentCanvas->scale(getArg<float>(args, 0, 1.0f), getArg<float>(args, 1, 1.0f));
        }
        return c.undefined();
    });

    registerFunc(ctx, "_canvas_rotate", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (currentCanvas) {
            currentCanvas->rotate(getArg<float>(args, 0, 0.0f));
        }
        return c.undefined();
    });

    registerFunc(ctx, "_canvas_translate", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (currentCanvas) {
            currentCanvas->translate(getArg<float>(args, 0, 0.0f), getArg<float>(args, 1, 0.0f));
        }
        return c.undefined();
    });

    registerFunc(ctx, "_canvas_transform", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (currentCanvas) {
            currentCanvas->transform(
                getArg<float>(args, 0, 1.0f), getArg<float>(args, 1, 0.0f),
                getArg<float>(args, 2, 0.0f), getArg<float>(args, 3, 1.0f),
                getArg<float>(args, 4, 0.0f), getArg<float>(args, 5, 0.0f));
        }
        return c.undefined();
    });

    registerFunc(ctx, "_canvas_setTransform", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (currentCanvas) {
            currentCanvas->setTransform(
                getArg<float>(args, 0, 1.0f), getArg<float>(args, 1, 0.0f),
                getArg<float>(args, 2, 0.0f), getArg<float>(args, 3, 1.0f),
                getArg<float>(args, 4, 0.0f), getArg<float>(args, 5, 0.0f));
        }
        return c.undefined();
    });

    registerFunc(ctx, "_canvas_getTransform", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
        if (!currentCanvas) return c.undefined();
        const auto m = currentCanvas->getTransform();
        auto result = c.object();
        result.setProperty("a", c.number(m.a));
        result.setProperty("b", c.number(m.b));
        result.setProperty("c", c.number(m.c));
        result.setProperty("d", c.number(m.d));
        result.setProperty("e", c.number(m.e));
        result.setProperty("f", c.number(m.f));
        return result;
    });

    registerFunc(ctx, "_canvas_resetTransform", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
        if (currentCanvas) currentCanvas->resetTransform();
        return c.undefined();
    });

    // Drawing rectangles
    registerFunc(ctx, "_canvas_clearRect", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (currentCanvas) {
            currentCanvas->clearRect(
                getArg<float>(args, 0, 0.0f), getArg<float>(args, 1, 0.0f),
                getArg<float>(args, 2, 0.0f), getArg<float>(args, 3, 0.0f));
        }
        return c.undefined();
    });

    registerFunc(ctx, "_canvas_fillRect", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (currentCanvas) {
            currentCanvas->fillRect(
                getArg<float>(args, 0, 0.0f), getArg<float>(args, 1, 0.0f),
                getArg<float>(args, 2, 0.0f), getArg<float>(args, 3, 0.0f));
        }
        return c.undefined();
    });

    registerFunc(ctx, "_canvas_strokeRect", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (currentCanvas) {
            currentCanvas->strokeRect(
                getArg<float>(args, 0, 0.0f), getArg<float>(args, 1, 0.0f),
                getArg<float>(args, 2, 0.0f), getArg<float>(args, 3, 0.0f));
        }
        return c.undefined();
    });

    // Path operations
    registerFunc(ctx, "_canvas_beginPath", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
        if (currentCanvas) currentCanvas->beginPath();
        return c.undefined();
    });

    registerFunc(ctx, "_canvas_closePath", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
        if (currentCanvas) currentCanvas->closePath();
        return c.undefined();
    });

    registerFunc(ctx, "_canvas_moveTo", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (currentCanvas) {
            currentCanvas->moveTo(getArg<float>(args, 0, 0.0f), getArg<float>(args, 1, 0.0f));
        }
        return c.undefined();
    });

    registerFunc(ctx, "_canvas_lineTo", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (currentCanvas) {
            currentCanvas->lineTo(getArg<float>(args, 0, 0.0f), getArg<float>(args, 1, 0.0f));
        }
        return c.undefined();
    });

    registerFunc(ctx, "_canvas_arc", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (currentCanvas) {
            currentCanvas->arc(
                getArg<float>(args, 0, 0.0f), getArg<float>(args, 1, 0.0f),
                getArg<float>(args, 2, 0.0f),
                getArg<float>(args, 3, 0.0f), getArg<float>(args, 4, 0.0f),
                getArg<bool>(args, 5, false));
        }
        return c.undefined();
    });

    registerFunc(ctx, "_canvas_arcTo", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (currentCanvas) {
            currentCanvas->arcTo(
                getArg<float>(args, 0, 0.0f), getArg<float>(args, 1, 0.0f),
                getArg<float>(args, 2, 0.0f), getArg<float>(args, 3, 0.0f),
                getArg<float>(args, 4, 0.0f));
        }
        return c.undefined();
    });

    registerFunc(ctx, "_canvas_bezierCurveTo", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (currentCanvas) {
            currentCanvas->bezierCurveTo(
                getArg<float>(args, 0, 0.0f), getArg<float>(args, 1, 0.0f),
                getArg<float>(args, 2, 0.0f), getArg<float>(args, 3, 0.0f),
                getArg<float>(args, 4, 0.0f), getArg<float>(args, 5, 0.0f));
        }
        return c.undefined();
    });

    registerFunc(ctx, "_canvas_quadraticCurveTo", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (currentCanvas) {
            currentCanvas->quadraticCurveTo(
                getArg<float>(args, 0, 0.0f), getArg<float>(args, 1, 0.0f),
                getArg<float>(args, 2, 0.0f), getArg<float>(args, 3, 0.0f));
        }
        return c.undefined();
    });

    registerFunc(ctx, "_canvas_rect", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (currentCanvas) {
            currentCanvas->rect(
                getArg<float>(args, 0, 0.0f), getArg<float>(args, 1, 0.0f),
                getArg<float>(args, 2, 0.0f), getArg<float>(args, 3, 0.0f));
        }
        return c.undefined();
    });

    registerFunc(ctx, "_canvas_roundRect", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (currentCanvas) {
            currentCanvas->roundRect(
                getArg<float>(args, 0, 0.0f), getArg<float>(args, 1, 0.0f),
                getArg<float>(args, 2, 0.0f), getArg<float>(args, 3, 0.0f),
                getArg<float>(args, 4, 0.0f));
        }
        return c.undefined();
    });

    registerFunc(ctx, "_canvas_ellipse", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (currentCanvas) {
            currentCanvas->ellipse(
                getArg<float>(args, 0, 0.0f), getArg<float>(args, 1, 0.0f),
                getArg<float>(args, 2, 0.0f), getArg<float>(args, 3, 0.0f),
                getArg<float>(args, 4, 0.0f),
                getArg<float>(args, 5, 0.0f), getArg<float>(args, 6, 0.0f),
                getArg<bool>(args, 7, false));
        }
        return c.undefined();
    });

    // Fill and stroke
    registerFunc(ctx, "_canvas_fill", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (currentCanvas) {
            if (auto* path = args.empty() ? nullptr : args[0].getPrivateData<Path2D>()) {
                currentCanvas->fill(*path);
            } else {
                currentCanvas->fill();
            }
        }
        return c.undefined();
    });

    registerFunc(ctx, "_canvas_stroke", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (currentCanvas) {
            if (auto* path = args.empty() ? nullptr : args[0].getPrivateData<Path2D>()) {
                currentCanvas->stroke(*path);
            } else {
                currentCanvas->stroke();
            }
        }
        return c.undefined();
    });

    registerFunc(ctx, "_canvas_clip", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (currentCanvas) {
            if (auto* path = args.empty() ? nullptr : args[0].getPrivateData<Path2D>()) {
                currentCanvas->clip(*path);
            } else {
                currentCanvas->clip();
            }
        }
        return c.undefined();
    });

    // Text
    registerFunc(ctx, "_canvas_fillText", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (currentCanvas) {
            auto text = getArgStr(args, 0);
            currentCanvas->fillText(
                text.c_str(),
                getArg<float>(args, 1, 0.0f), getArg<float>(args, 2, 0.0f));
        }
        return c.undefined();
    });

    registerFunc(ctx, "_canvas_strokeText", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (currentCanvas) {
            auto text = getArgStr(args, 0);
            currentCanvas->strokeText(
                text.c_str(),
                getArg<float>(args, 1, 0.0f), getArg<float>(args, 2, 0.0f));
        }
        return c.undefined();
    });

    registerFunc(ctx, "_canvas_measureText", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (currentCanvas) {
            auto text = getArgStr(args, 0);
            auto metrics = currentCanvas->measureText(text.c_str());
            auto result = c.object();
            result.setProperty("width", c.number(metrics.width));
            return result;
        }
        return c.undefined();
    });

    // Style setters
    registerFunc(ctx, "_canvas_setFillStyle", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (currentCanvas) {
            auto styleType = getArgStr(args, 0, "color");
            if (styleType == "color") {
                auto color = getArgStr(args, 1, "#000000");
                currentCanvas->setFillStyle(color.c_str());
            } else if (styleType == "gradient") {
                if (auto* g = args.size() > 1 ? args[1].getPrivateData<GradientInfo>() : nullptr) {
                    CanvasGradient grad = g->isLinear
                        ? currentCanvas->createLinearGradient(g->x0, g->y0, g->x1, g->y1)
                        : currentCanvas->createRadialGradient(g->x0, g->y0, g->r0, g->x1, g->y1, g->r1);
                    for (auto& stop : g->stops) {
                        grad.addColorStop(stop.first, stop.second.c_str());
                    }
                    currentCanvas->setFillStyle(grad);
                }
            }
        }
        return c.undefined();
    });

    registerFunc(ctx, "_canvas_setStrokeStyle", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (currentCanvas) {
            auto styleType = getArgStr(args, 0, "color");
            if (styleType == "color") {
                auto color = getArgStr(args, 1, "#000000");
                currentCanvas->setStrokeStyle(color.c_str());
            } else if (styleType == "gradient") {
                if (auto* g = args.size() > 1 ? args[1].getPrivateData<GradientInfo>() : nullptr) {
                    CanvasGradient grad = g->isLinear
                        ? currentCanvas->createLinearGradient(g->x0, g->y0, g->x1, g->y1)
                        : currentCanvas->createRadialGradient(g->x0, g->y0, g->r0, g->x1, g->y1, g->r1);
                    for (auto& stop : g->stops) {
                        grad.addColorStop(stop.first, stop.second.c_str());
                    }
                    currentCanvas->setStrokeStyle(grad);
                }
            }
        }
        return c.undefined();
    });

    // Fill/stroke current path with a shader
    registerFunc(ctx, "_canvas_fillWithShader", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        auto* info = args.empty() ? nullptr : args[0].getPrivateData<ShaderInfo>();
        auto* path = args.size() > 1 ? args[1].getPrivateData<Path2D>() : nullptr;

        if (currentCanvas && info && info->shader.isValid() && path) {
            auto skShader = info->shader.makeShader(info->uniforms);
            if (skShader) {
                SkPaint paint;
                paint.setShader(skShader);
                paint.setAntiAlias(true);
                currentCanvas->skCanvas()->drawPath(*path->skPath(), paint);
            }
        }
        return c.undefined();
    });

    registerFunc(ctx, "_canvas_strokeWithShader", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        auto* info = args.empty() ? nullptr : args[0].getPrivateData<ShaderInfo>();
        auto* path = args.size() > 1 ? args[1].getPrivateData<Path2D>() : nullptr;
        float lineWidth = getArg<float>(args, 2, 1.0f);

        if (currentCanvas && info && info->shader.isValid() && path) {
            auto skShader = info->shader.makeShader(info->uniforms);
            if (skShader) {
                SkPaint paint;
                paint.setShader(skShader);
                paint.setStyle(SkPaint::kStroke_Style);
                paint.setStrokeWidth(lineWidth);
                paint.setAntiAlias(true);
                currentCanvas->skCanvas()->drawPath(*path->skPath(), paint);
            }
        }
        return c.undefined();
    });

    // Fill rect with shader (convenience method)
    registerFunc(ctx, "_canvas_fillRectWithShader", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        auto* info = args.empty() ? nullptr : args[0].getPrivateData<ShaderInfo>();
        float x = getArg<float>(args, 1, 0.0f);
        float y = getArg<float>(args, 2, 0.0f);
        float width = getArg<float>(args, 3, 0.0f);
        float height = getArg<float>(args, 4, 0.0f);

        if (currentCanvas && info && info->shader.isValid()) {
            auto skShader = info->shader.makeShader(info->uniforms);
            if (skShader) {
                SkPaint paint;
                paint.setShader(skShader);
                currentCanvas->skCanvas()->drawRect(
                    SkRect::MakeXYWH(x, y, width, height), paint);
            }
        }
        return c.undefined();
    });

    registerFunc(ctx, "_canvas_setLineWidth", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (currentCanvas) {
            currentCanvas->setLineWidth(getArg<float>(args, 0, 1.0f));
        }
        return c.undefined();
    });

    registerFunc(ctx, "_canvas_setLineCap", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (currentCanvas) {
            auto cap = getArgStr(args, 0, "butt");
            LineCap lineCap = LineCap::Butt;
            if (cap == "round") lineCap = LineCap::Round;
            else if (cap == "square") lineCap = LineCap::Square;
            currentCanvas->setLineCap(lineCap);
        }
        return c.undefined();
    });

    registerFunc(ctx, "_canvas_setLineJoin", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (currentCanvas) {
            auto join = getArgStr(args, 0, "miter");
            LineJoin lineJoin = LineJoin::Miter;
            if (join == "round") lineJoin = LineJoin::Round;
            else if (join == "bevel") lineJoin = LineJoin::Bevel;
            currentCanvas->setLineJoin(lineJoin);
        }
        return c.undefined();
    });

    registerFunc(ctx, "_canvas_setMiterLimit", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (currentCanvas) {
            currentCanvas->setMiterLimit(getArg<float>(args, 0, 10.0f));
        }
        return c.undefined();
    });

    registerFunc(ctx, "_canvas_setLineDash", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (currentCanvas) {
            std::vector<float> dashes;
            if (!args.empty() && args[0].isArray()) {
                auto arr = args[0];
                uint32_t len = arr.length();
                for (uint32_t i = 0; i < len; ++i) {
                    dashes.push_back(static_cast<float>(arr.getProperty(i).toNumber()));
                }
            }
            currentCanvas->setLineDash(dashes);
        }
        return c.undefined();
    });

    registerFunc(ctx, "_canvas_setLineDashOffset", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (currentCanvas) {
            currentCanvas->setLineDashOffset(getArg<float>(args, 0, 0.0f));
        }
        return c.undefined();
    });

    registerFunc(ctx, "_canvas_setFont", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (currentCanvas) {
            auto font = getArgStr(args, 0, "10px sans-serif");
            currentCanvas->setFont(font.c_str());
        }
        return c.undefined();
    });

    registerFunc(ctx, "_canvas_setTextAlign", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (currentCanvas) {
            auto align = getArgStr(args, 0, "start");
            TextAlign textAlign = TextAlign::Start;
            if (align == "left") textAlign = TextAlign::Left;
            else if (align == "right") textAlign = TextAlign::Right;
            else if (align == "center") textAlign = TextAlign::Center;
            else if (align == "end") textAlign = TextAlign::End;
            currentCanvas->setTextAlign(textAlign);
        }
        return c.undefined();
    });

    registerFunc(ctx, "_canvas_setTextBaseline", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (currentCanvas) {
            auto baseline = getArgStr(args, 0, "alphabetic");
            TextBaseline textBaseline = TextBaseline::Alphabetic;
            if (baseline == "top") textBaseline = TextBaseline::Top;
            else if (baseline == "hanging") textBaseline = TextBaseline::Hanging;
            else if (baseline == "middle") textBaseline = TextBaseline::Middle;
            else if (baseline == "ideographic") textBaseline = TextBaseline::Ideographic;
            else if (baseline == "bottom") textBaseline = TextBaseline::Bottom;
            currentCanvas->setTextBaseline(textBaseline);
        }
        return c.undefined();
    });

    registerFunc(ctx, "_canvas_setGlobalAlpha", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (currentCanvas) {
            currentCanvas->setGlobalAlpha(getArg<float>(args, 0, 1.0f));
        }
        return c.undefined();
    });

    registerFunc(ctx, "_canvas_setGlobalCompositeOperation", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (currentCanvas) {
            auto op = getArgStr(args, 0, "source-over");
            CompositeOperation compOp = CompositeOperation::SourceOver;
            if (op == "source-in") compOp = CompositeOperation::SourceIn;
            else if (op == "source-out") compOp = CompositeOperation::SourceOut;
            else if (op == "source-atop") compOp = CompositeOperation::SourceAtop;
            else if (op == "destination-over") compOp = CompositeOperation::DestinationOver;
            else if (op == "destination-in") compOp = CompositeOperation::DestinationIn;
            else if (op == "destination-out") compOp = CompositeOperation::DestinationOut;
            else if (op == "destination-atop") compOp = CompositeOperation::DestinationAtop;
            else if (op == "lighter") compOp = CompositeOperation::Lighter;
            else if (op == "copy") compOp = CompositeOperation::Copy;
            else if (op == "xor") compOp = CompositeOperation::Xor;
            else if (op == "multiply") compOp = CompositeOperation::Multiply;
            else if (op == "screen") compOp = CompositeOperation::Screen;
            else if (op == "overlay") compOp = CompositeOperation::Overlay;
            else if (op == "darken") compOp = CompositeOperation::Darken;
            else if (op == "lighten") compOp = CompositeOperation::Lighten;
            else if (op == "color-dodge") compOp = CompositeOperation::ColorDodge;
            else if (op == "color-burn") compOp = CompositeOperation::ColorBurn;
            else if (op == "hard-light") compOp = CompositeOperation::HardLight;
            else if (op == "soft-light") compOp = CompositeOperation::SoftLight;
            else if (op == "difference") compOp = CompositeOperation::Difference;
            else if (op == "exclusion") compOp = CompositeOperation::Exclusion;
            else if (op == "hue") compOp = CompositeOperation::Hue;
            else if (op == "saturation") compOp = CompositeOperation::Saturation;
            else if (op == "color") compOp = CompositeOperation::Color;
            else if (op == "luminosity") compOp = CompositeOperation::Luminosity;
            currentCanvas->setGlobalCompositeOperation(compOp);
        }
        return c.undefined();
    });

    registerFunc(ctx, "_canvas_setShadowColor", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (currentCanvas) {
            auto color = getArgStr(args, 0, "transparent");
            currentCanvas->setShadowColor(color.c_str());
        }
        return c.undefined();
    });

    registerFunc(ctx, "_canvas_setShadowBlur", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (currentCanvas) {
            currentCanvas->setShadowBlur(getArg<float>(args, 0, 0.0f));
        }
        return c.undefined();
    });

    registerFunc(ctx, "_canvas_setShadowOffsetX", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (currentCanvas) {
            currentCanvas->setShadowOffsetX(getArg<float>(args, 0, 0.0f));
        }
        return c.undefined();
    });

    registerFunc(ctx, "_canvas_setShadowOffsetY", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (currentCanvas) {
            currentCanvas->setShadowOffsetY(getArg<float>(args, 0, 0.0f));
        }
        return c.undefined();
    });

    // Canvas info - return logical (CSS-like) dimensions
    // JS draws in logical coordinates, host applies HiDPI scaling
    registerFunc(ctx, "_canvas_getWidth", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
#ifdef __EMSCRIPTEN__
        // Web: use SkCanvas dimensions (always current) divided by DPR
        if (currentCanvas && window) {
            float scale = window->displayScale();
            return c.number(currentCanvas->width() / scale);
        }
#endif
        if (window) {
            return c.number(window->width());
        }
        if (currentCanvas) {
            return c.number(currentCanvas->width());
        }
        return c.number(0);
    });

    registerFunc(ctx, "_canvas_getHeight", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
#ifdef __EMSCRIPTEN__
        // Web: use SkCanvas dimensions (always current) divided by DPR
        if (currentCanvas && window) {
            float scale = window->displayScale();
            return c.number(currentCanvas->height() / scale);
        }
#endif
        if (window) {
            return c.number(window->height());
        }
        if (currentCanvas) {
            return c.number(currentCanvas->height());
        }
        return c.number(0);
    });
}

// Helper to create a new Path2D JS object with private data
jsengine::Value JsContext::Impl::createPath2DObject(jsengine::Context& c, Path2D* path) {
    auto obj = c.newInstance(path2dClass);
    obj.setPrivateData(path);
    return obj;
}

// Helper to create a new Gradient JS object with private data
jsengine::Value JsContext::Impl::createGradientObject(jsengine::Context& c, GradientInfo* gradient) {
    auto obj = c.newInstance(gradientClass);
    obj.setPrivateData(gradient);
    return obj;
}

// Helper to create a new Pattern JS object with private data
jsengine::Value JsContext::Impl::createPatternObject(jsengine::Context& c, PatternInfo* pattern) {
    auto obj = c.newInstance(patternClass);
    obj.setPrivateData(pattern);
    return obj;
}

// Helper to create a new Shader JS object with private data
jsengine::Value JsContext::Impl::createShaderObject(jsengine::Context& c, ShaderInfo* shader) {
    auto obj = c.newInstance(shaderClass);
    obj.setPrivateData(shader);
    return obj;
}

// Helper to create a new RawShader JS object with private data
jsengine::Value JsContext::Impl::createRawShaderObject(jsengine::Context& c, RawShaderInfo* rawShader) {
    auto obj = c.newInstance(rawShaderClass);
    obj.setPrivateData(rawShader);
    return obj;
}

// Helper to get Path2D* from first argument
Path2D* JsContext::Impl::getPath2D(std::span<const jsengine::Value> args) {
    if (args.empty()) return nullptr;
    return args[0].getPrivateData<Path2D>();
}

void JsContext::Impl::registerPath2DBindings()
{
    auto& ctx = *jsContext;

    // Create a new Path2D - returns JS object with private data
    registerFunc(ctx, "_path2d_create", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        auto svgPath = getArgStr(args, 0, "");
        Path2D* path = svgPath.empty() ? new Path2D() : new Path2D(svgPath.c_str());
        return createPath2DObject(c, path);
    });

    // Destroy is now a no-op - GC handles cleanup via finalizer
    registerFunc(ctx, "_path2d_destroy", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
        return c.undefined();
    });

    registerFunc(ctx, "_path2d_moveTo", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (auto* path = args.empty() ? nullptr : args[0].getPrivateData<Path2D>()) {
            path->moveTo(getArg<float>(args, 1, 0.0f), getArg<float>(args, 2, 0.0f));
        }
        return c.undefined();
    });

    registerFunc(ctx, "_path2d_lineTo", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (auto* path = args.empty() ? nullptr : args[0].getPrivateData<Path2D>()) {
            path->lineTo(getArg<float>(args, 1, 0.0f), getArg<float>(args, 2, 0.0f));
        }
        return c.undefined();
    });

    registerFunc(ctx, "_path2d_arc", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (auto* path = args.empty() ? nullptr : args[0].getPrivateData<Path2D>()) {
            path->arc(
                getArg<float>(args, 1, 0.0f), getArg<float>(args, 2, 0.0f),
                getArg<float>(args, 3, 0.0f),
                getArg<float>(args, 4, 0.0f), getArg<float>(args, 5, 0.0f),
                getArg<bool>(args, 6, false));
        }
        return c.undefined();
    });

    registerFunc(ctx, "_path2d_arcTo", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (auto* path = args.empty() ? nullptr : args[0].getPrivateData<Path2D>()) {
            path->arcTo(
                getArg<float>(args, 1, 0.0f), getArg<float>(args, 2, 0.0f),
                getArg<float>(args, 3, 0.0f), getArg<float>(args, 4, 0.0f),
                getArg<float>(args, 5, 0.0f));
        }
        return c.undefined();
    });

    registerFunc(ctx, "_path2d_bezierCurveTo", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (auto* path = args.empty() ? nullptr : args[0].getPrivateData<Path2D>()) {
            path->bezierCurveTo(
                getArg<float>(args, 1, 0.0f), getArg<float>(args, 2, 0.0f),
                getArg<float>(args, 3, 0.0f), getArg<float>(args, 4, 0.0f),
                getArg<float>(args, 5, 0.0f), getArg<float>(args, 6, 0.0f));
        }
        return c.undefined();
    });

    registerFunc(ctx, "_path2d_quadraticCurveTo", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (auto* path = args.empty() ? nullptr : args[0].getPrivateData<Path2D>()) {
            path->quadraticCurveTo(
                getArg<float>(args, 1, 0.0f), getArg<float>(args, 2, 0.0f),
                getArg<float>(args, 3, 0.0f), getArg<float>(args, 4, 0.0f));
        }
        return c.undefined();
    });

    registerFunc(ctx, "_path2d_rect", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (auto* path = args.empty() ? nullptr : args[0].getPrivateData<Path2D>()) {
            path->rect(
                getArg<float>(args, 1, 0.0f), getArg<float>(args, 2, 0.0f),
                getArg<float>(args, 3, 0.0f), getArg<float>(args, 4, 0.0f));
        }
        return c.undefined();
    });

    registerFunc(ctx, "_path2d_roundRect", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (auto* path = args.empty() ? nullptr : args[0].getPrivateData<Path2D>()) {
            path->roundRect(
                getArg<float>(args, 1, 0.0f), getArg<float>(args, 2, 0.0f),
                getArg<float>(args, 3, 0.0f), getArg<float>(args, 4, 0.0f),
                getArg<float>(args, 5, 0.0f));
        }
        return c.undefined();
    });

    registerFunc(ctx, "_path2d_ellipse", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (auto* path = args.empty() ? nullptr : args[0].getPrivateData<Path2D>()) {
            path->ellipse(
                getArg<float>(args, 1, 0.0f), getArg<float>(args, 2, 0.0f),
                getArg<float>(args, 3, 0.0f), getArg<float>(args, 4, 0.0f),
                getArg<float>(args, 5, 0.0f),
                getArg<float>(args, 6, 0.0f), getArg<float>(args, 7, 0.0f),
                getArg<bool>(args, 8, false));
        }
        return c.undefined();
    });

    registerFunc(ctx, "_path2d_closePath", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (auto* path = args.empty() ? nullptr : args[0].getPrivateData<Path2D>()) {
            path->closePath();
        }
        return c.undefined();
    });

    registerFunc(ctx, "_path2d_addPath", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        auto* path = args.empty() ? nullptr : args[0].getPrivateData<Path2D>();
        auto* other = args.size() < 2 ? nullptr : args[1].getPrivateData<Path2D>();
        if (path && other) {
            path->addPath(*other);
        }
        return c.undefined();
    });

    // === Conic curves ===
    registerFunc(ctx, "_path2d_conicTo", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (auto* path = args.empty() ? nullptr : args[0].getPrivateData<Path2D>()) {
            path->conicTo(
                getArg<float>(args, 1, 0.0f), getArg<float>(args, 2, 0.0f),
                getArg<float>(args, 3, 0.0f), getArg<float>(args, 4, 0.0f),
                getArg<float>(args, 5, 1.0f));
        }
        return c.undefined();
    });

    // === Relative path commands ===
    registerFunc(ctx, "_path2d_rMoveTo", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (auto* path = args.empty() ? nullptr : args[0].getPrivateData<Path2D>()) {
            path->rMoveTo(getArg<float>(args, 1, 0.0f), getArg<float>(args, 2, 0.0f));
        }
        return c.undefined();
    });

    registerFunc(ctx, "_path2d_rLineTo", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (auto* path = args.empty() ? nullptr : args[0].getPrivateData<Path2D>()) {
            path->rLineTo(getArg<float>(args, 1, 0.0f), getArg<float>(args, 2, 0.0f));
        }
        return c.undefined();
    });

    registerFunc(ctx, "_path2d_rQuadraticCurveTo", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (auto* path = args.empty() ? nullptr : args[0].getPrivateData<Path2D>()) {
            path->rQuadraticCurveTo(
                getArg<float>(args, 1, 0.0f), getArg<float>(args, 2, 0.0f),
                getArg<float>(args, 3, 0.0f), getArg<float>(args, 4, 0.0f));
        }
        return c.undefined();
    });

    registerFunc(ctx, "_path2d_rBezierCurveTo", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (auto* path = args.empty() ? nullptr : args[0].getPrivateData<Path2D>()) {
            path->rBezierCurveTo(
                getArg<float>(args, 1, 0.0f), getArg<float>(args, 2, 0.0f),
                getArg<float>(args, 3, 0.0f), getArg<float>(args, 4, 0.0f),
                getArg<float>(args, 5, 0.0f), getArg<float>(args, 6, 0.0f));
        }
        return c.undefined();
    });

    registerFunc(ctx, "_path2d_rConicTo", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (auto* path = args.empty() ? nullptr : args[0].getPrivateData<Path2D>()) {
            path->rConicTo(
                getArg<float>(args, 1, 0.0f), getArg<float>(args, 2, 0.0f),
                getArg<float>(args, 3, 0.0f), getArg<float>(args, 4, 0.0f),
                getArg<float>(args, 5, 1.0f));
        }
        return c.undefined();
    });

    // === Add primitives ===
    registerFunc(ctx, "_path2d_addCircle", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (auto* path = args.empty() ? nullptr : args[0].getPrivateData<Path2D>()) {
            path->addCircle(
                getArg<float>(args, 1, 0.0f), getArg<float>(args, 2, 0.0f),
                getArg<float>(args, 3, 0.0f));
        }
        return c.undefined();
    });

    registerFunc(ctx, "_path2d_addOval", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (auto* path = args.empty() ? nullptr : args[0].getPrivateData<Path2D>()) {
            path->addOval(
                getArg<float>(args, 1, 0.0f), getArg<float>(args, 2, 0.0f),
                getArg<float>(args, 3, 0.0f), getArg<float>(args, 4, 0.0f));
        }
        return c.undefined();
    });

    registerFunc(ctx, "_path2d_addArc", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (auto* path = args.empty() ? nullptr : args[0].getPrivateData<Path2D>()) {
            path->addArc(
                getArg<float>(args, 1, 0.0f), getArg<float>(args, 2, 0.0f),
                getArg<float>(args, 3, 0.0f), getArg<float>(args, 4, 0.0f),
                getArg<float>(args, 5, 0.0f), getArg<float>(args, 6, 0.0f));
        }
        return c.undefined();
    });

    registerFunc(ctx, "_path2d_addPolygon", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (auto* path = args.empty() ? nullptr : args[0].getPrivateData<Path2D>()) {
            std::vector<float> points;
            if (args.size() > 1 && args[1].isArray()) {
                auto arr = args[1];
                uint32_t len = arr.length();
                for (uint32_t i = 0; i < len; ++i) {
                    points.push_back(static_cast<float>(arr.getProperty(i).toNumber()));
                }
            }
            bool close = getArg<bool>(args, 2, true);
            if (points.size() >= 4) {
                path->addPolygon(points, close);
            }
        }
        return c.undefined();
    });

    // === Path queries ===
    registerFunc(ctx, "_path2d_isEmpty", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (auto* path = args.empty() ? nullptr : args[0].getPrivateData<Path2D>()) {
            return c.boolean(path->isEmpty());
        }
        return c.boolean(true);
    });

    registerFunc(ctx, "_path2d_getBounds", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (auto* path = args.empty() ? nullptr : args[0].getPrivateData<Path2D>()) {
            auto bounds = path->getBounds();
            auto result = c.object();
            result.setProperty("left", c.number(bounds.left));
            result.setProperty("top", c.number(bounds.top));
            result.setProperty("right", c.number(bounds.right));
            result.setProperty("bottom", c.number(bounds.bottom));
            result.setProperty("width", c.number(bounds.width()));
            result.setProperty("height", c.number(bounds.height()));
            return result;
        }
        return c.undefined();
    });

    registerFunc(ctx, "_path2d_getTightBounds", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (auto* path = args.empty() ? nullptr : args[0].getPrivateData<Path2D>()) {
            auto bounds = path->getTightBounds();
            auto result = c.object();
            result.setProperty("left", c.number(bounds.left));
            result.setProperty("top", c.number(bounds.top));
            result.setProperty("right", c.number(bounds.right));
            result.setProperty("bottom", c.number(bounds.bottom));
            result.setProperty("width", c.number(bounds.width()));
            result.setProperty("height", c.number(bounds.height()));
            return result;
        }
        return c.undefined();
    });

    registerFunc(ctx, "_path2d_getLastPoint", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (auto* path = args.empty() ? nullptr : args[0].getPrivateData<Path2D>()) {
            float x, y;
            if (path->getLastPoint(x, y)) {
                auto result = c.object();
                result.setProperty("x", c.number(x));
                result.setProperty("y", c.number(y));
                return result;
            }
        }
        return c.undefined();
    });

    registerFunc(ctx, "_path2d_countPoints", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (auto* path = args.empty() ? nullptr : args[0].getPrivateData<Path2D>()) {
            return c.number(path->countPoints());
        }
        return c.number(0);
    });

    registerFunc(ctx, "_path2d_countVerbs", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (auto* path = args.empty() ? nullptr : args[0].getPrivateData<Path2D>()) {
            return c.number(path->countVerbs());
        }
        return c.number(0);
    });

    registerFunc(ctx, "_path2d_contains", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (auto* path = args.empty() ? nullptr : args[0].getPrivateData<Path2D>()) {
            return c.boolean(path->contains(
                getArg<float>(args, 1, 0.0f), getArg<float>(args, 2, 0.0f)));
        }
        return c.boolean(false);
    });

    // === Fill type ===
    registerFunc(ctx, "_path2d_getFillType", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (auto* path = args.empty() ? nullptr : args[0].getPrivateData<Path2D>()) {
            auto fillType = path->getFillType();
            switch (fillType) {
                case PathFillType::Winding: return c.string("nonzero");
                case PathFillType::EvenOdd: return c.string("evenodd");
                case PathFillType::InverseWinding: return c.string("inverse-nonzero");
                case PathFillType::InverseEvenOdd: return c.string("inverse-evenodd");
            }
        }
        return c.string("nonzero");
    });

    registerFunc(ctx, "_path2d_setFillType", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (auto* path = args.empty() ? nullptr : args[0].getPrivateData<Path2D>()) {
            auto fillType = getArgStr(args, 1, "nonzero");
            PathFillType ft = PathFillType::Winding;
            if (fillType == "evenodd") ft = PathFillType::EvenOdd;
            else if (fillType == "inverse-nonzero") ft = PathFillType::InverseWinding;
            else if (fillType == "inverse-evenodd") ft = PathFillType::InverseEvenOdd;
            path->setFillType(ft);
        }
        return c.undefined();
    });

    // === Path modifications ===
    registerFunc(ctx, "_path2d_reset", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (auto* path = args.empty() ? nullptr : args[0].getPrivateData<Path2D>()) {
            path->reset();
        }
        return c.undefined();
    });

    registerFunc(ctx, "_path2d_transform", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (auto* path = args.empty() ? nullptr : args[0].getPrivateData<Path2D>()) {
            TransformMatrix matrix;
            matrix.a = getArg<float>(args, 1, 1.0f);
            matrix.b = getArg<float>(args, 2, 0.0f);
            matrix.c = getArg<float>(args, 3, 0.0f);
            matrix.d = getArg<float>(args, 4, 1.0f);
            matrix.e = getArg<float>(args, 5, 0.0f);
            matrix.f = getArg<float>(args, 6, 0.0f);
            path->transform(matrix);
        }
        return c.undefined();
    });

    registerFunc(ctx, "_path2d_offset", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (auto* path = args.empty() ? nullptr : args[0].getPrivateData<Path2D>()) {
            path->offset(getArg<float>(args, 1, 0.0f), getArg<float>(args, 2, 0.0f));
        }
        return c.undefined();
    });

    registerFunc(ctx, "_path2d_reverse", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (auto* path = args.empty() ? nullptr : args[0].getPrivateData<Path2D>()) {
            path->reverse();
        }
        return c.undefined();
    });

    // === Boolean operations ===
    registerFunc(ctx, "_path2d_op", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        auto* path = args.empty() ? nullptr : args[0].getPrivateData<Path2D>();
        auto* other = args.size() < 2 ? nullptr : args[1].getPrivateData<Path2D>();
        auto opName = getArgStr(args, 2, "union");
        if (path && other) {
            PathOp op = PathOp::Union;
            if (opName == "difference") op = PathOp::Difference;
            else if (opName == "intersect") op = PathOp::Intersect;
            else if (opName == "xor") op = PathOp::XOR;
            else if (opName == "reverseDifference") op = PathOp::ReverseDifference;
            return c.boolean(path->op(*other, op));
        }
        return c.boolean(false);
    });

    registerFunc(ctx, "_path2d_unite", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        auto* path1 = args.empty() ? nullptr : args[0].getPrivateData<Path2D>();
        auto* path2 = args.size() < 2 ? nullptr : args[1].getPrivateData<Path2D>();
        if (path1 && path2) {
            return createPath2DObject(c, new Path2D(Path2D::unite(*path1, *path2)));
        }
        return c.undefined();
    });

    registerFunc(ctx, "_path2d_intersect", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        auto* path1 = args.empty() ? nullptr : args[0].getPrivateData<Path2D>();
        auto* path2 = args.size() < 2 ? nullptr : args[1].getPrivateData<Path2D>();
        if (path1 && path2) {
            return createPath2DObject(c, new Path2D(Path2D::intersect(*path1, *path2)));
        }
        return c.undefined();
    });

    registerFunc(ctx, "_path2d_subtract", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        auto* path1 = args.empty() ? nullptr : args[0].getPrivateData<Path2D>();
        auto* path2 = args.size() < 2 ? nullptr : args[1].getPrivateData<Path2D>();
        if (path1 && path2) {
            return createPath2DObject(c, new Path2D(Path2D::subtract(*path1, *path2)));
        }
        return c.undefined();
    });

    registerFunc(ctx, "_path2d_exclude", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        auto* path1 = args.empty() ? nullptr : args[0].getPrivateData<Path2D>();
        auto* path2 = args.size() < 2 ? nullptr : args[1].getPrivateData<Path2D>();
        if (path1 && path2) {
            return createPath2DObject(c, new Path2D(Path2D::exclude(*path1, *path2)));
        }
        return c.undefined();
    });

    // === Path simplification ===
    registerFunc(ctx, "_path2d_simplify", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (auto* path = args.empty() ? nullptr : args[0].getPrivateData<Path2D>()) {
            return c.boolean(path->simplify());
        }
        return c.boolean(false);
    });

    // === Stroke to fill ===
    registerFunc(ctx, "_path2d_strokeToFill", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (auto* path = args.empty() ? nullptr : args[0].getPrivateData<Path2D>()) {
            float strokeWidth = getArg<float>(args, 1, 1.0f);
            auto capStr = getArgStr(args, 2, "butt");
            auto joinStr = getArgStr(args, 3, "miter");
            float miterLimit = getArg<float>(args, 4, 4.0f);

            LineCap cap = LineCap::Butt;
            if (capStr == "round") cap = LineCap::Round;
            else if (capStr == "square") cap = LineCap::Square;

            LineJoin join = LineJoin::Miter;
            if (joinStr == "round") join = LineJoin::Round;
            else if (joinStr == "bevel") join = LineJoin::Bevel;

            return createPath2DObject(c, new Path2D(path->strokeToFill(strokeWidth, cap, join, miterLimit)));
        }
        return c.undefined();
    });

    // === Export ===
    registerFunc(ctx, "_path2d_toSVGString", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (auto* path = args.empty() ? nullptr : args[0].getPrivateData<Path2D>()) {
            return c.string(path->toSVGString());
        }
        return c.string("");
    });

    // === Raw data access ===
    registerFunc(ctx, "_path2d_getPoints", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (auto* path = args.empty() ? nullptr : args[0].getPrivateData<Path2D>()) {
            auto points = path->getPoints();
            auto result = c.array();
            uint32_t idx = 0;
            for (const auto& [x, y] : points) {
                auto pt = c.object();
                pt.setProperty("x", c.number(x));
                pt.setProperty("y", c.number(y));
                result.setProperty(idx++, pt);
            }
            return result;
        }
        return c.array();
    });
}

void JsContext::Impl::registerGradientBindings()
{
    auto& ctx = *jsContext;
    registerFunc(ctx, "_gradient_createLinear", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        auto* info = new GradientInfo();
        info->isLinear = true;
        info->x0 = getArg<float>(args, 0, 0.0f);
        info->y0 = getArg<float>(args, 1, 0.0f);
        info->x1 = getArg<float>(args, 2, 0.0f);
        info->y1 = getArg<float>(args, 3, 0.0f);
        info->r0 = 0;
        info->r1 = 0;
        return createGradientObject(c, info);
    });

    registerFunc(ctx, "_gradient_createRadial", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        auto* info = new GradientInfo();
        info->isLinear = false;
        info->x0 = getArg<float>(args, 0, 0.0f);
        info->y0 = getArg<float>(args, 1, 0.0f);
        info->r0 = getArg<float>(args, 2, 0.0f);
        info->x1 = getArg<float>(args, 3, 0.0f);
        info->y1 = getArg<float>(args, 4, 0.0f);
        info->r1 = getArg<float>(args, 5, 0.0f);
        return createGradientObject(c, info);
    });

    registerFunc(ctx, "_gradient_addColorStop", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (auto* g = args.empty() ? nullptr : args[0].getPrivateData<GradientInfo>()) {
            auto color = getArgStr(args, 2, "#000000");
            g->stops.push_back({
                getArg<float>(args, 1, 0.0f),
                color
            });
        }
        return c.undefined();
    });

    // Destroy is now a no-op - GC handles cleanup via finalizer
    registerFunc(ctx, "_gradient_destroy", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
        return c.undefined();
    });
}

void JsContext::Impl::registerShaderBindings()
{
    auto& ctx = *jsContext;
    // Compile shader from SkSL source - returns shader object
    registerFunc(ctx, "_shader_compile", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        auto skslSource = getArgStr(args, 0, "");
        auto shaderType = getArgStr(args, 1, "shader");

        Result<RuntimeShader> result;
        if (shaderType == "colorFilter") {
            result = RuntimeShader::MakeColorFilter(skslSource);
        } else if (shaderType == "blender") {
            result = RuntimeShader::MakeBlender(skslSource);
        } else {
            result = RuntimeShader::MakeShader(skslSource);
        }

        if (result.ok()) {
            auto* info = new ShaderInfo();
            info->shader = std::move(*result);
            return createShaderObject(c, info);
        } else {
            lastShaderError = result.error;
            return c.undefined();
        }
    });

    // Load and compile shader from file
    registerFunc(ctx, "_shader_compileFromFile", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        auto path = getArgStr(args, 0, "");
        auto shaderType = getArgStr(args, 1, "shader");

        // Resolve path relative to base path
        std::filesystem::path fullPath;
        std::filesystem::path filePath(path);
        if (filePath.is_absolute()) {
            fullPath = filePath;
        } else {
            fullPath = basePath_ / filePath;
        }

        Result<RuntimeShader> result;
        if (shaderType == "colorFilter") {
            result = RuntimeShader::MakeColorFilterFromFile(fullPath.string());
        } else if (shaderType == "blender") {
            result = RuntimeShader::MakeBlenderFromFile(fullPath.string());
        } else {
            result = RuntimeShader::MakeShaderFromFile(fullPath.string());
        }

        if (result.ok()) {
            auto* info = new ShaderInfo();
            info->shader = std::move(*result);
            return createShaderObject(c, info);
        } else {
            lastShaderError = result.error;
            return c.undefined();
        }
    });

    // Load and compile shader from ResourceManager (supports res:// paths)
    registerFunc(ctx, "_shader_compileFromResource", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        auto path = getArgStr(args, 0, "");
        auto shaderType = getArgStr(args, 1, "shader");

        if (!resourceManager) {
            lastShaderError = "No ResourceManager available";
            return c.undefined();
        }

        // Convert shader type string to enum
        ShaderType type = ShaderType::Shader;
        if (shaderType == "colorFilter") {
            type = ShaderType::ColorFilter;
        } else if (shaderType == "blender") {
            type = ShaderType::Blender;
        }

        auto result = resourceManager->loadShader(path, type);
        if (result.ok()) {
            auto* info = new ShaderInfo();
            info->shader = std::move(*result);
            return createShaderObject(c, info);
        } else {
            lastShaderError = result.error;
            return c.undefined();
        }
    });

    // Get last shader compilation error
    registerFunc(ctx, "_shader_getError", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
        return c.string(lastShaderError);
    });

    // Get shader uniforms metadata
    registerFunc(ctx, "_shader_getUniforms", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (auto* info = args.empty() ? nullptr : args[0].getPrivateData<ShaderInfo>()) {
            auto uniforms = info->shader.uniforms();

            auto result = c.array();
            for (uint32_t i = 0; i < static_cast<uint32_t>(uniforms.size()); ++i) {
                const auto& u = uniforms[i];
                auto uniformObj = c.object();
                uniformObj.setProperty("name", c.string(u.name));
                uniformObj.setProperty("type", c.number(static_cast<int>(u.type)));
                uniformObj.setProperty("count", c.number(u.count));
                uniformObj.setProperty("isColor", c.boolean(u.isColor));
                result.setProperty(i, uniformObj);
            }
            return result;
        }
        return c.array();
    });

    // Set float uniform (1-4 components)
    registerFunc(ctx, "_shader_setUniformFloat", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        auto* info = args.empty() ? nullptr : args[0].getPrivateData<ShaderInfo>();
        auto name = getArgStr(args, 1, "");
        if (info && !name.empty()) {
            auto& uniforms = info->uniforms;
            size_t numValues = args.size() - 2;
            if (numValues == 1) {
                uniforms.set(name, getArg<float>(args, 2, 0.0f));
            } else if (numValues == 2) {
                uniforms.set(name, getArg<float>(args, 2, 0.0f), getArg<float>(args, 3, 0.0f));
            } else if (numValues == 3) {
                uniforms.set(name, getArg<float>(args, 2, 0.0f), getArg<float>(args, 3, 0.0f),
                            getArg<float>(args, 4, 0.0f));
            } else if (numValues >= 4) {
                uniforms.set(name, getArg<float>(args, 2, 0.0f), getArg<float>(args, 3, 0.0f),
                            getArg<float>(args, 4, 0.0f), getArg<float>(args, 5, 0.0f));
            }
        }
        return c.undefined();
    });

    // Set int uniform (1-4 components)
    registerFunc(ctx, "_shader_setUniformInt", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        auto* info = args.empty() ? nullptr : args[0].getPrivateData<ShaderInfo>();
        auto name = getArgStr(args, 1, "");
        if (info && !name.empty()) {
            auto& uniforms = info->uniforms;
            size_t numValues = args.size() - 2;
            if (numValues == 1) {
                uniforms.set(name, getArg<int>(args, 2, 0));
            } else if (numValues == 2) {
                uniforms.setInt(name, getArg<int>(args, 2, 0), getArg<int>(args, 3, 0));
            } else if (numValues == 3) {
                uniforms.setInt(name, getArg<int>(args, 2, 0), getArg<int>(args, 3, 0),
                               getArg<int>(args, 4, 0));
            } else if (numValues >= 4) {
                uniforms.setInt(name, getArg<int>(args, 2, 0), getArg<int>(args, 3, 0),
                               getArg<int>(args, 4, 0), getArg<int>(args, 5, 0));
            }
        }
        return c.undefined();
    });

    // Set color uniform (RGBA 0-1 range)
    registerFunc(ctx, "_shader_setUniformColor", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        auto* info = args.empty() ? nullptr : args[0].getPrivateData<ShaderInfo>();
        auto name = getArgStr(args, 1, "");
        if (info && !name.empty()) {
            info->uniforms.setColor(name,
                getArg<float>(args, 2, 0.0f),
                getArg<float>(args, 3, 0.0f),
                getArg<float>(args, 4, 0.0f),
                getArg<float>(args, 5, 1.0f));
        }
        return c.undefined();
    });

    // Clear all uniforms for a shader
    registerFunc(ctx, "_shader_clearUniforms", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (auto* info = args.empty() ? nullptr : args[0].getPrivateData<ShaderInfo>()) {
            info->uniforms.clear();
        }
        return c.undefined();
    });

    // Set child shader (for shaders with 'uniform shader' declarations)
    // Child shaders come from RawShader objects (camera/image shaders)
    registerFunc(ctx, "_shader_setChildShader", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        auto* info = args.empty() ? nullptr : args[0].getPrivateData<ShaderInfo>();
        auto childName = getArgStr(args, 1, "");
        auto* rawInfo = args.size() > 2 ? args[2].getPrivateData<RawShaderInfo>() : nullptr;

        if (!info || childName.empty()) {
            return c.boolean(false);
        }

        // Extract shader from RawShader object
        if (rawInfo && rawInfo->shader) {
            info->childShaders[childName] = rawInfo->shader;
            return c.boolean(true);
        }

        return c.boolean(false);
    });

    // Convert RuntimeShader to RawShader (for use as child of another shader)
    registerFunc(ctx, "_shader_makeRawShader", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        auto* info = args.empty() ? nullptr : args[0].getPrivateData<ShaderInfo>();
        if (!info || !info->shader.isValid()) {
            return c.null();
        }

        sk_sp<SkShader> skShader;
        if (!info->childShaders.empty()) {
            skShader = info->shader.makeShader(info->uniforms, info->childShaders);
        } else {
            skShader = info->shader.makeShader(info->uniforms);
        }

        if (!skShader) {
            return c.null();
        }

        auto* raw = new RawShaderInfo();
        raw->shader = skShader;
        return createRawShaderObject(c, raw);
    });

    // Clear child shaders
    registerFunc(ctx, "_shader_clearChildShaders", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (auto* info = args.empty() ? nullptr : args[0].getPrivateData<ShaderInfo>()) {
            info->childShaders.clear();
        }
        return c.undefined();
    });

    // Destroy shader - no-op, GC handles cleanup via finalizer
    registerFunc(ctx, "_shader_destroy", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
        return c.undefined();
    });

    // Check if shader is valid
    registerFunc(ctx, "_shader_isValid", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (auto* info = args.empty() ? nullptr : args[0].getPrivateData<ShaderInfo>()) {
            return c.boolean(info->shader.isValid());
        }
        return c.boolean(false);
    });

    // Get shader source
    registerFunc(ctx, "_shader_getSource", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (auto* info = args.empty() ? nullptr : args[0].getPrivateData<ShaderInfo>()) {
            return c.string(info->shader.source());
        }
        return c.string("");
    });

    // Draw shader to full canvas rect
    registerFunc(ctx, "_shader_draw", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        auto* info = args.empty() ? nullptr : args[0].getPrivateData<ShaderInfo>();
        float x = getArg<float>(args, 1, 0.0f);
        float y = getArg<float>(args, 2, 0.0f);
        float width = getArg<float>(args, 3, -1.0f);
        float height = getArg<float>(args, 4, -1.0f);

        if (currentCanvas && info && info->shader.isValid()) {
            // Use child shaders if any are set
            sk_sp<SkShader> skShader;
            if (!info->childShaders.empty()) {
                skShader = info->shader.makeShader(info->uniforms, info->childShaders);
            } else {
                skShader = info->shader.makeShader(info->uniforms);
            }

            if (skShader) {
                // Use actual canvas dimensions if not specified
                if (width < 0) width = static_cast<float>(currentCanvas->width());
                if (height < 0) height = static_cast<float>(currentCanvas->height());

                SkPaint paint;
                paint.setShader(skShader);
                currentCanvas->skCanvas()->drawRect(
                    SkRect::MakeXYWH(x, y, width, height), paint);
            }
        }
        return c.undefined();
    });
}

#ifdef MGFX_HAS_SKPARAGRAPH
// Helper to create a new ParagraphBuilder JS object with private data
jsengine::Value JsContext::Impl::createParagraphBuilderObject(jsengine::Context& c, ParagraphBuilder* builder) {
    auto obj = c.newInstance(paragraphBuilderClass);
    obj.setPrivateData(builder);
    return obj;
}

// Helper to create a new Paragraph JS object with private data
jsengine::Value JsContext::Impl::createParagraphObject(jsengine::Context& c, Paragraph* paragraph) {
    auto obj = c.newInstance(paragraphClass);
    obj.setPrivateData(paragraph);
    return obj;
}

// Helper to parse color from JS (supports "#RRGGBB", "#AARRGGBB", or number)
static uint32_t parseColor(const std::string& colorStr, uint32_t defaultColor = 0xFFFFFFFF)
{
    if (colorStr.empty())
        return defaultColor;

    if (colorStr[0] == '#') {
        std::string hex = colorStr.substr(1);
        if (hex.length() == 6) {
            // #RRGGBB -> add full alpha
            return 0xFF000000 | static_cast<uint32_t>(std::stoul(hex, nullptr, 16));
        } else if (hex.length() == 8) {
            // #AARRGGBB
            return static_cast<uint32_t>(std::stoul(hex, nullptr, 16));
        }
    }

    // Try as number
    try {
        return static_cast<uint32_t>(std::stoul(colorStr));
    } catch (...) {
        return defaultColor;
    }
}

void JsContext::Impl::registerParagraphBindings()
{
    auto& ctx = *jsContext;
    // === ParagraphBuilder ===

    // Create a new ParagraphBuilder with optional style config
    // Args: textAlign, textDirection, maxLines, ellipsis, lineHeightMultiplier
    registerFunc(ctx, "_paragraphBuilder_create", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        ParagraphStyleConfig config;

        // Parse textAlign
        auto align = getArgStr(args, 0, "left");
        if (align == "left") config.textAlign = ParagraphAlign::Left;
        else if (align == "right") config.textAlign = ParagraphAlign::Right;
        else if (align == "center") config.textAlign = ParagraphAlign::Center;
        else if (align == "justify") config.textAlign = ParagraphAlign::Justify;
        else if (align == "start") config.textAlign = ParagraphAlign::Start;
        else if (align == "end") config.textAlign = ParagraphAlign::End;

        // Parse textDirection
        auto dir = getArgStr(args, 1, "ltr");
        config.textDirection = (dir == "rtl") ? TextDirection::RightToLeft : TextDirection::LeftToRight;

        // maxLines (0 or negative = unlimited)
        auto maxLines = getArg<int>(args, 2, 0);
        config.maxLines = (maxLines > 0) ? static_cast<size_t>(maxLines) : SIZE_MAX;

        // ellipsis
        config.ellipsis = getArgStr(args, 3, "");

        // lineHeightMultiplier
        config.lineHeightMultiplier = getArg<float>(args, 4, 1.0f);

        return createParagraphBuilderObject(c, new ParagraphBuilder(config));
    });

    // Destroy a ParagraphBuilder - now a no-op, GC handles cleanup
    registerFunc(ctx, "_paragraphBuilder_destroy", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
        return c.undefined();
    });

    // Push a text style onto the style stack
    // Args: native, fontFamily, fontSize, color, bold, italic, decoration, decorationColor,
    //       letterSpacing, wordSpacing, backgroundColor
    registerFunc(ctx, "_paragraphBuilder_pushStyle", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        auto* builder = args.empty() ? nullptr : args[0].getPrivateData<ParagraphBuilder>();
        if (!builder)
            return c.undefined();

        TextStyleSpan style;
        style.fontFamily = getArgStr(args, 1, "sans-serif");
        style.fontSize = getArg<float>(args, 2, 14.0f);
        style.color = parseColor(getArgStr(args, 3, "#FFFFFFFF"));
        style.bold = getArg<bool>(args, 4, false);
        style.italic = getArg<bool>(args, 5, false);

        // Parse decoration flags
        auto decStr = getArgStr(args, 6, "none");
        style.decoration = TextDecoration::None;
        if (decStr.find("underline") != std::string::npos)
            style.decoration = style.decoration | TextDecoration::Underline;
        if (decStr.find("overline") != std::string::npos)
            style.decoration = style.decoration | TextDecoration::Overline;
        if (decStr.find("line-through") != std::string::npos)
            style.decoration = style.decoration | TextDecoration::LineThrough;

        style.decorationColor = parseColor(getArgStr(args, 7, "#FFFFFFFF"));
        style.letterSpacing = getArg<float>(args, 8, 0.0f);
        style.wordSpacing = getArg<float>(args, 9, 0.0f);
        style.backgroundColor = parseColor(getArgStr(args, 10, "#00000000"), 0x00000000);

        builder->pushStyle(style);
        return c.undefined();
    });

    // Pop the top style from the stack
    registerFunc(ctx, "_paragraphBuilder_pop", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (auto* builder = args.empty() ? nullptr : args[0].getPrivateData<ParagraphBuilder>()) {
            builder->pop();
        }
        return c.undefined();
    });

    // Add text to the paragraph
    registerFunc(ctx, "_paragraphBuilder_addText", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (auto* builder = args.empty() ? nullptr : args[0].getPrivateData<ParagraphBuilder>()) {
            auto text = getArgStr(args, 1, "");
            builder->addText(text);
        }
        return c.undefined();
    });

    // Build the paragraph (returns Paragraph object with private data)
    registerFunc(ctx, "_paragraphBuilder_build", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        auto* builder = args.empty() ? nullptr : args[0].getPrivateData<ParagraphBuilder>();
        if (!builder)
            return c.null();

        auto paragraph = builder->build();
        if (!paragraph)
            return c.null();

        return createParagraphObject(c, paragraph.release());
    });

    // Reset the builder for reuse
    registerFunc(ctx, "_paragraphBuilder_reset", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (auto* builder = args.empty() ? nullptr : args[0].getPrivateData<ParagraphBuilder>()) {
            builder->reset();
        }
        return c.undefined();
    });

    // === Paragraph ===

    // Destroy a Paragraph - now a no-op, GC handles cleanup
    registerFunc(ctx, "_paragraph_destroy", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
        return c.undefined();
    });

    // Layout the paragraph for a given width
    registerFunc(ctx, "_paragraph_layout", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (auto* paragraph = args.empty() ? nullptr : args[0].getPrivateData<Paragraph>()) {
            auto width = getArg<float>(args, 1, 0.0f);
            paragraph->layout(width);
        }
        return c.undefined();
    });

    // Paint the paragraph at position (x, y)
    registerFunc(ctx, "_paragraph_paint", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        auto* paragraph = args.empty() ? nullptr : args[0].getPrivateData<Paragraph>();
        if (paragraph && currentCanvas) {
            auto x = getArg<float>(args, 1, 0.0f);
            auto y = getArg<float>(args, 2, 0.0f);
            paragraph->paint(*currentCanvas, x, y);
        }
        return c.undefined();
    });

    // Get paragraph height (after layout)
    registerFunc(ctx, "_paragraph_getHeight", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (auto* paragraph = args.empty() ? nullptr : args[0].getPrivateData<Paragraph>()) {
            return c.number(paragraph->height());
        }
        return c.number(0);
    });

    // Get paragraph width (after layout)
    registerFunc(ctx, "_paragraph_getWidth", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (auto* paragraph = args.empty() ? nullptr : args[0].getPrivateData<Paragraph>()) {
            return c.number(paragraph->width());
        }
        return c.number(0);
    });

    // Get min intrinsic width
    registerFunc(ctx, "_paragraph_getMinIntrinsicWidth", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (auto* paragraph = args.empty() ? nullptr : args[0].getPrivateData<Paragraph>()) {
            return c.number(paragraph->minIntrinsicWidth());
        }
        return c.number(0);
    });

    // Get max intrinsic width
    registerFunc(ctx, "_paragraph_getMaxIntrinsicWidth", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (auto* paragraph = args.empty() ? nullptr : args[0].getPrivateData<Paragraph>()) {
            return c.number(paragraph->maxIntrinsicWidth());
        }
        return c.number(0);
    });

    // Get longest line width
    registerFunc(ctx, "_paragraph_getLongestLine", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (auto* paragraph = args.empty() ? nullptr : args[0].getPrivateData<Paragraph>()) {
            return c.number(paragraph->longestLine());
        }
        return c.number(0);
    });

    // Get alphabetic baseline
    registerFunc(ctx, "_paragraph_getAlphabeticBaseline", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (auto* paragraph = args.empty() ? nullptr : args[0].getPrivateData<Paragraph>()) {
            return c.number(paragraph->alphabeticBaseline());
        }
        return c.number(0);
    });

    // Get line count
    registerFunc(ctx, "_paragraph_getLineCount", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (auto* paragraph = args.empty() ? nullptr : args[0].getPrivateData<Paragraph>()) {
            return c.number(static_cast<int>(paragraph->lineCount()));
        }
        return c.number(0);
    });

    // Get line metrics (returns array of objects)
    registerFunc(ctx, "_paragraph_getLineMetrics", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        auto* paragraph = args.empty() ? nullptr : args[0].getPrivateData<Paragraph>();
        if (!paragraph) {
            return c.array();
        }

        auto metrics = paragraph->getLineMetrics();
        auto result = c.array();
        uint32_t idx = 0;

        for (const auto& m : metrics) {
            auto lineObj = c.object();
            lineObj.setProperty("ascent", c.number(m.ascent));
            lineObj.setProperty("descent", c.number(m.descent));
            lineObj.setProperty("height", c.number(m.height));
            lineObj.setProperty("width", c.number(m.width));
            lineObj.setProperty("left", c.number(m.left));
            lineObj.setProperty("startIndex", c.number(static_cast<int>(m.startIndex)));
            lineObj.setProperty("endIndex", c.number(static_cast<int>(m.endIndex)));
            result.setProperty(idx++, lineObj);
        }
        return result;
    });

    // Hit test - get character index at coordinate
    registerFunc(ctx, "_paragraph_getGlyphPositionAtCoordinate", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        auto* paragraph = args.empty() ? nullptr : args[0].getPrivateData<Paragraph>();
        if (paragraph) {
            auto x = getArg<float>(args, 1, 0.0f);
            auto y = getArg<float>(args, 2, 0.0f);
            return c.number(static_cast<int>(paragraph->getGlyphPositionAtCoordinate(x, y)));
        }
        return c.number(0);
    });

    // Register a custom font file for use with ParagraphBuilder
    // Args: path (relative to script), familyName
    // Returns: true on success, false on failure
    registerFunc(ctx, "_font_register", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        auto path = getArgStr(args, 0, "");
        auto familyName = getArgStr(args, 1, "");

        if (path.empty() || familyName.empty()) {
            return c.boolean(false);
        }

        if (!resourceManager) {
            mgfx::log::warn("[JS] Font registration failed: no ResourceManager available");
            return c.boolean(false);
        }

        // Resolve path relative to basePath
        std::filesystem::path fullPath;
        std::filesystem::path filePath(path);
        if (filePath.is_absolute()) {
            fullPath = filePath;
        } else {
            fullPath = basePath_ / filePath;
        }

        bool success = mgfx::ParagraphBuilder::registerFont(
            *resourceManager, fullPath.string(), familyName);

        if (!success) {
            mgfx::log::error("[JS] Failed to register font: {} as '{}'", fullPath.string(), familyName);
        }

        return c.boolean(success);
    });
}
#endif

#ifdef MGFX_HAS_CLAY
void JsContext::Impl::registerClayBindings()
{
    auto& ctx = *jsContext;
    // Initialize Clay
    registerFunc(ctx, "_clay_init", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        float width = getArg<float>(args, 0, 800.0f);
        float height = getArg<float>(args, 1, 600.0f);

        clayContext = std::make_unique<ClayContext>();
        clayRenderer = std::make_unique<ClayRenderer>();

        clayContext->setMeasureTextCallback([this](const char* text, int length, uint16_t /*fontId*/, uint16_t fontSize) {
            // Use same default as render code for consistency
            if (fontSize == 0) fontSize = 16;
            if (!currentCanvas) {
                return std::make_pair(static_cast<float>(length) * fontSize * 0.6f, static_cast<float>(fontSize));
            }
            char fontBuf[64];
            snprintf(fontBuf, sizeof(fontBuf), "%dpx sans-serif", fontSize);
            currentCanvas->setFont(fontBuf);
            std::string str(text, length);
            auto metrics = currentCanvas->measureText(str.c_str());
            return std::make_pair(metrics.width, static_cast<float>(fontSize));
        });

        clayContext->initialize(width, height);
        return c.undefined();
    });

    registerFunc(ctx, "_clay_setDimensions", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (clayContext) clayContext->setDimensions(getArg<float>(args, 0, 800.0f), getArg<float>(args, 1, 600.0f));
        return c.undefined();
    });

    registerFunc(ctx, "_clay_setPointerState", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (clayContext) clayContext->setPointerState(getArg<float>(args, 0, 0.0f), getArg<float>(args, 1, 0.0f), getArg<bool>(args, 2, false));
        return c.undefined();
    });

    registerFunc(ctx, "_clay_beginLayout", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
        if (clayContext) clayContext->beginLayout();
        return c.undefined();
    });

    registerFunc(ctx, "_clay_endLayoutAndRender", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
        if (clayContext && clayRenderer && currentCanvas) {
            clayContext->endLayout();
            clayContext->render(*currentCanvas, *clayRenderer);
        }
        return c.undefined();
    });

    registerFunc(ctx, "_clay_openElement", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (!clayContext) return c.number(0);

        auto id = getArgStr(args, 0, "element");
        int index = getArg<int>(args, 1, 0);

        ClayLayout layout;
        if (auto* layoutObj = args[2]) {
            if (layoutObj->isObject()) {
                if (layoutObj->hasObjectMember("width")) {
                    auto w = (*layoutObj)["width"];
                    if (w.isString()) {
                        std::string ws = w.toString();
                        if (ws == "grow") layout.width.type = ClaySizingType::Grow;
                        else if (ws == "fit") layout.width.type = ClaySizingType::Fit;
                    } else if (w.isFloat() || w.isInt()) {
                        layout.width.type = ClaySizingType::Fixed;
                        layout.width.value = static_cast<float>(w.getFloat64());
                    }
                }
                if (layoutObj->hasObjectMember("height")) {
                    auto h = (*layoutObj)["height"];
                    if (h.isString()) {
                        std::string hs = h.toString();
                        if (hs == "grow") layout.height.type = ClaySizingType::Grow;
                        else if (hs == "fit") layout.height.type = ClaySizingType::Fit;
                    } else if (h.isFloat() || h.isInt()) {
                        layout.height.type = ClaySizingType::Fixed;
                        layout.height.value = static_cast<float>(h.getFloat64());
                    }
                }
                if (layoutObj->hasObjectMember("padding")) {
                    auto p = static_cast<uint16_t>((*layoutObj)["padding"].getFloat64());
                    layout.padding = ClayPadding(p);
                }
                if (layoutObj->hasObjectMember("childGap")) {
                    layout.childGap = static_cast<uint16_t>((*layoutObj)["childGap"].getFloat64());
                }
                if (layoutObj->hasObjectMember("direction")) {
                    std::string dir = (*layoutObj)["direction"].toString();
                    if (dir == "column" || dir == "topToBottom") layout.direction = ClayLayoutDirection::TopToBottom;
                }
                if (layoutObj->hasObjectMember("alignX")) {
                    std::string ax = (*layoutObj)["alignX"].toString();
                    if (ax == "center") layout.alignX = ClayAlignX::Center;
                    else if (ax == "right") layout.alignX = ClayAlignX::Right;
                }
                if (layoutObj->hasObjectMember("alignY")) {
                    std::string ay = (*layoutObj)["alignY"].toString();
                    if (ay == "center") layout.alignY = ClayAlignY::Center;
                    else if (ay == "bottom") layout.alignY = ClayAlignY::Bottom;
                }
            }
        }

        ClayRectConfig rect;
        bool hasRect = false;
        if (auto* rectObj = args[3]) {
            if (rectObj->isObject()) {
                hasRect = true;
                if (rectObj->hasObjectMember("color")) {
                    auto c = (*rectObj)["color"];
                    if (c.isArray() && c.size() >= 3) {
                        rect.color.r = static_cast<float>(c[0].getFloat64());
                        rect.color.g = static_cast<float>(c[1].getFloat64());
                        rect.color.b = static_cast<float>(c[2].getFloat64());
                        rect.color.a = c.size() >= 4 ? static_cast<float>(c[3].getFloat64()) : 255.0f;
                    }
                }
                if (rectObj->hasObjectMember("cornerRadius")) {
                    float r = static_cast<float>((*rectObj)["cornerRadius"].getFloat64());
                    rect.cornerRadius = ClayCornerRadius(r);
                }
            }
        }

        uint32_t elemId = clayContext->openElement(id.c_str(), index, layout, hasRect ? &rect : nullptr);
        return c.number(static_cast<int32_t>(elemId));
    });

    registerFunc(ctx, "_clay_closeElement", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
        if (clayContext) clayContext->closeElement();
        return c.undefined();
    });

    registerFunc(ctx, "_clay_text", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (!clayContext) return c.undefined();

        auto text = getArgStr(args, 0, "");
        ClayTextConfig config;

        if (auto* configObj = args[1]) {
            if (configObj->isObject()) {
                if (configObj->hasObjectMember("color")) {
                    auto c = (*configObj)["color"];
                    if (c.isArray() && c.size() >= 3) {
                        config.color.r = static_cast<float>(c[0].getFloat64());
                        config.color.g = static_cast<float>(c[1].getFloat64());
                        config.color.b = static_cast<float>(c[2].getFloat64());
                        config.color.a = c.size() >= 4 ? static_cast<float>(c[3].getFloat64()) : 255.0f;
                    }
                }
                if (configObj->hasObjectMember("fontSize")) {
                    config.fontSize = static_cast<uint16_t>((*configObj)["fontSize"].getFloat64());
                }
            }
        }

        clayContext->text(text.c_str(), config);
        return c.undefined();
    });

    registerFunc(ctx, "_clay_isHovered", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
        return c.boolean(clayContext ? clayContext->isHovered() : false);
    });

    registerFunc(ctx, "_clay_setDebugEnabled", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (clayContext) clayContext->setDebugEnabled(getArg<bool>(args, 0, false));
        return c.undefined();
    });
}
#endif

#ifdef MGFX_HAS_GRAPHITE
// Helper to create a new FrameCapture JS object with private data
jsengine::Value JsContext::Impl::createFrameCaptureObject(jsengine::Context& c, FrameCaptureInfo* info) {
    auto obj = c.newInstance(frameCaptureClass);
    obj.setPrivateData(info);
    return obj;
}

// Helper to create a new Offscreen3D JS object with private data
jsengine::Value JsContext::Impl::createOffscreen3DObject(jsengine::Context& c, Offscreen3DInfo* info) {
    auto obj = c.newInstance(offscreen3DClass);
    obj.setPrivateData(info);
    return obj;
}

void JsContext::Impl::registerPostProcessBindings()
{
    auto& ctx = *jsContext;
    // Initialize/get post-processing pipeline
    // This creates the pipeline lazily on first use
    registerFunc(ctx, "_postprocess_init", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
        if (!window) return c.boolean(false);

        if (!postProcessPipeline) {
            postProcessPipeline = PostProcessPipeline::Create(
                window->device(),
                window->queue(),
                window->pixelWidth(),
                window->pixelHeight(),
                window->surfaceFormat()
            );
            if (postProcessPipeline) {
                window->setPostProcessPipeline(postProcessPipeline.get());
            }
        }
        return c.boolean(postProcessPipeline != nullptr);
    });

    // Check if post-processing is available
    registerFunc(ctx, "_postprocess_isAvailable", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
        return c.boolean(postProcessPipeline != nullptr);
    });

    // Enable/disable the entire pipeline
    registerFunc(ctx, "_postprocess_setEnabled", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        auto enabled = getArg<bool>(args, 0, true);
        if (postProcessPipeline) {
            postProcessPipeline->setEnabled(enabled);
        }
        return c.undefined();
    });

    // Get enabled state
    registerFunc(ctx, "_postprocess_isEnabled", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
        if (postProcessPipeline) {
            return c.boolean(postProcessPipeline->isEnabled());
        }
        return c.boolean(false);
    });

    // Add effect by name with optional parameters
    registerFunc(ctx, "_postprocess_addEffect", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        auto name = getArgStr(args, 0, "");
        if (name.empty()) return c.boolean(false);

        // Auto-initialize pipeline if needed
        if (!postProcessPipeline && window) {
            postProcessPipeline = PostProcessPipeline::Create(
                window->device(),
                window->queue(),
                window->pixelWidth(),
                window->pixelHeight(),
                window->surfaceFormat()
            );
            if (postProcessPipeline) {
                window->setPostProcessPipeline(postProcessPipeline.get());
            }
        }

        if (!postProcessPipeline) return c.boolean(false);

        // Check if effect already exists
        if (postProcessPipeline->getEffect(name)) {
            return c.boolean(true); // Already exists
        }

        auto effect = createEffect(name);
        if (!effect) return c.boolean(false);

        // Apply initial parameters if provided
        // Note: jsengine doesn't support object iteration, so params must be set individually
        // via _postprocess_setParam after adding the effect
        (void)args; // Suppress unused warning

        postProcessPipeline->addEffect(std::move(effect));
        return c.boolean(true);
    });

    // Remove effect by name
    registerFunc(ctx, "_postprocess_removeEffect", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        auto name = getArgStr(args, 0, "");
        if (!name.empty() && postProcessPipeline) {
            postProcessPipeline->removeEffect(name);
        }
        return c.undefined();
    });

    // Clear all effects
    registerFunc(ctx, "_postprocess_clearEffects", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
        if (postProcessPipeline) {
            postProcessPipeline->clearEffects();
        }
        return c.undefined();
    });

    // Set effect parameter (float)
    registerFunc(ctx, "_postprocess_setEffectParam", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        auto effectName = getArgStr(args, 0, "");
        auto paramName = getArgStr(args, 1, "");
        auto value = getArg<double>(args, 2, 0.0);

        if (!effectName.empty() && !paramName.empty() && postProcessPipeline) {
            auto* effect = postProcessPipeline->getEffect(effectName);
            if (effect) {
                effect->setFloat(paramName, static_cast<float>(value));
            }
        }
        return c.undefined();
    });

    // Enable/disable specific effect
    registerFunc(ctx, "_postprocess_setEffectEnabled", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        auto effectName = getArgStr(args, 0, "");
        auto enabled = getArg<bool>(args, 1, true);

        if (!effectName.empty() && postProcessPipeline) {
            auto* effect = postProcessPipeline->getEffect(effectName);
            if (effect) {
                effect->setEnabled(enabled);
            }
        }
        return c.undefined();
    });

    // Check if effect is enabled
    registerFunc(ctx, "_postprocess_isEffectEnabled", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        auto effectName = getArgStr(args, 0, "");

        if (!effectName.empty() && postProcessPipeline) {
            auto* effect = postProcessPipeline->getEffect(effectName);
            if (effect) {
                return c.boolean(effect->isEnabled());
            }
        }
        return c.boolean(false);
    });

    // Set animation time (for animated effects like CRT flicker, film grain)
    registerFunc(ctx, "_postprocess_setTime", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        auto time = getArg<double>(args, 0, 0.0);
        if (window) {
            window->setPostProcessTime(static_cast<float>(time));
        }
        return c.undefined();
    });

    // Get list of available effect names
    registerFunc(ctx, "_postprocess_getAvailableEffects", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
        auto result = c.array();
        result.setProperty(0u, c.string("vignette"));
        result.setProperty(1u, c.string("pixelate"));
        result.setProperty(2u, c.string("chromatic"));
        result.setProperty(3u, c.string("colorgrade"));
        result.setProperty(4u, c.string("crt"));
        result.setProperty(5u, c.string("filmgrain"));
        result.setProperty(6u, c.string("bloom"));
        return result;
    });

    // Get list of active effects
    registerFunc(ctx, "_postprocess_getActiveEffects", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
        auto result = c.array();
        if (postProcessPipeline) {
            uint32_t idx = 0;
            for (const auto& effect : postProcessPipeline->effects()) {
                result.setProperty(idx++, c.string(effect->name()));
            }
        }
        return result;
    });

    // Set the effective resolution for effects (for when canvas is smaller than window)
    registerFunc(ctx, "_postprocess_setResolution", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        auto width = getArg<int>(args, 0, 0);
        auto height = getArg<int>(args, 1, 0);
        if (postProcessPipeline && width > 0 && height > 0) {
            postProcessPipeline->setEffectResolution(width, height);
        }
        return c.undefined();
    });
}

// Overlay canvas bindings - mirrors Canvas2D API but renders after post-processing
void JsContext::Impl::registerOverlayCanvasBindings()
{
    auto& ctx = *jsContext;
    // State
    registerFunc(ctx, "_overlay_save", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
        if (overlayCanvas) overlayCanvas->save();
        return c.undefined();
    });

    registerFunc(ctx, "_overlay_restore", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
        if (overlayCanvas) overlayCanvas->restore();
        return c.undefined();
    });

    // Transform
    registerFunc(ctx, "_overlay_scale", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (overlayCanvas) {
            overlayCanvas->scale(getArg<float>(args, 0, 1.0f), getArg<float>(args, 1, 1.0f));
        }
        return c.undefined();
    });

    registerFunc(ctx, "_overlay_rotate", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (overlayCanvas) {
            overlayCanvas->rotate(getArg<float>(args, 0, 0.0f));
        }
        return c.undefined();
    });

    registerFunc(ctx, "_overlay_translate", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (overlayCanvas) {
            overlayCanvas->translate(getArg<float>(args, 0, 0.0f), getArg<float>(args, 1, 0.0f));
        }
        return c.undefined();
    });

    registerFunc(ctx, "_overlay_resetTransform", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
        if (overlayCanvas) overlayCanvas->resetTransform();
        return c.undefined();
    });

    // Drawing rectangles
    registerFunc(ctx, "_overlay_clearRect", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (overlayCanvas) {
            overlayCanvas->clearRect(
                getArg<float>(args, 0, 0.0f), getArg<float>(args, 1, 0.0f),
                getArg<float>(args, 2, 0.0f), getArg<float>(args, 3, 0.0f));
        }
        return c.undefined();
    });

    registerFunc(ctx, "_overlay_fillRect", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (overlayCanvas) {
            overlayCanvas->fillRect(
                getArg<float>(args, 0, 0.0f), getArg<float>(args, 1, 0.0f),
                getArg<float>(args, 2, 0.0f), getArg<float>(args, 3, 0.0f));
        }
        return c.undefined();
    });

    registerFunc(ctx, "_overlay_strokeRect", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (overlayCanvas) {
            overlayCanvas->strokeRect(
                getArg<float>(args, 0, 0.0f), getArg<float>(args, 1, 0.0f),
                getArg<float>(args, 2, 0.0f), getArg<float>(args, 3, 0.0f));
        }
        return c.undefined();
    });

    // Path operations
    registerFunc(ctx, "_overlay_beginPath", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
        if (overlayCanvas) overlayCanvas->beginPath();
        return c.undefined();
    });

    registerFunc(ctx, "_overlay_closePath", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
        if (overlayCanvas) overlayCanvas->closePath();
        return c.undefined();
    });

    registerFunc(ctx, "_overlay_moveTo", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (overlayCanvas) {
            overlayCanvas->moveTo(getArg<float>(args, 0, 0.0f), getArg<float>(args, 1, 0.0f));
        }
        return c.undefined();
    });

    registerFunc(ctx, "_overlay_lineTo", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (overlayCanvas) {
            overlayCanvas->lineTo(getArg<float>(args, 0, 0.0f), getArg<float>(args, 1, 0.0f));
        }
        return c.undefined();
    });

    registerFunc(ctx, "_overlay_arc", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (overlayCanvas) {
            overlayCanvas->arc(
                getArg<float>(args, 0, 0.0f), getArg<float>(args, 1, 0.0f),
                getArg<float>(args, 2, 0.0f),
                getArg<float>(args, 3, 0.0f), getArg<float>(args, 4, 0.0f),
                getArg<bool>(args, 5, false));
        }
        return c.undefined();
    });

    registerFunc(ctx, "_overlay_rect", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (overlayCanvas) {
            overlayCanvas->rect(
                getArg<float>(args, 0, 0.0f), getArg<float>(args, 1, 0.0f),
                getArg<float>(args, 2, 0.0f), getArg<float>(args, 3, 0.0f));
        }
        return c.undefined();
    });

    registerFunc(ctx, "_overlay_roundRect", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (overlayCanvas) {
            overlayCanvas->roundRect(
                getArg<float>(args, 0, 0.0f), getArg<float>(args, 1, 0.0f),
                getArg<float>(args, 2, 0.0f), getArg<float>(args, 3, 0.0f),
                getArg<float>(args, 4, 0.0f));
        }
        return c.undefined();
    });

    // Fill and stroke
    registerFunc(ctx, "_overlay_fill", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
        if (overlayCanvas) overlayCanvas->fill();
        return c.undefined();
    });

    registerFunc(ctx, "_overlay_stroke", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
        if (overlayCanvas) overlayCanvas->stroke();
        return c.undefined();
    });

    // Text
    registerFunc(ctx, "_overlay_fillText", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (overlayCanvas) {
            auto text = getArgStr(args, 0, "");
            overlayCanvas->fillText(
                text.c_str(),
                getArg<float>(args, 1, 0.0f), getArg<float>(args, 2, 0.0f));
        }
        return c.undefined();
    });

    registerFunc(ctx, "_overlay_strokeText", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (overlayCanvas) {
            auto text = getArgStr(args, 0, "");
            overlayCanvas->strokeText(
                text.c_str(),
                getArg<float>(args, 1, 0.0f), getArg<float>(args, 2, 0.0f));
        }
        return c.undefined();
    });

    registerFunc(ctx, "_overlay_measureText", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (overlayCanvas) {
            auto text = getArgStr(args, 0, "");
            auto metrics = overlayCanvas->measureText(text.c_str());
            auto result = c.object();
            result.setProperty("width", c.number(metrics.width));
            return result;
        }
        return c.undefined();
    });

    // Style setters
    registerFunc(ctx, "_overlay_setFillStyle", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (overlayCanvas) {
            auto color = getArgStr(args, 0, "#000000");
            overlayCanvas->setFillStyle(color.c_str());
        }
        return c.undefined();
    });

    registerFunc(ctx, "_overlay_setStrokeStyle", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (overlayCanvas) {
            auto color = getArgStr(args, 0, "#000000");
            overlayCanvas->setStrokeStyle(color.c_str());
        }
        return c.undefined();
    });

    registerFunc(ctx, "_overlay_setLineWidth", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (overlayCanvas) {
            overlayCanvas->setLineWidth(getArg<float>(args, 0, 1.0f));
        }
        return c.undefined();
    });

    registerFunc(ctx, "_overlay_setLineCap", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (overlayCanvas) {
            auto cap = getArgStr(args, 0, "butt");
            LineCap lineCap = LineCap::Butt;
            if (cap == "round") lineCap = LineCap::Round;
            else if (cap == "square") lineCap = LineCap::Square;
            overlayCanvas->setLineCap(lineCap);
        }
        return c.undefined();
    });

    registerFunc(ctx, "_overlay_setLineJoin", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (overlayCanvas) {
            auto join = getArgStr(args, 0, "miter");
            LineJoin lineJoin = LineJoin::Miter;
            if (join == "round") lineJoin = LineJoin::Round;
            else if (join == "bevel") lineJoin = LineJoin::Bevel;
            overlayCanvas->setLineJoin(lineJoin);
        }
        return c.undefined();
    });

    registerFunc(ctx, "_overlay_setFont", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (overlayCanvas) {
            auto font = getArgStr(args, 0, "10px sans-serif");
            overlayCanvas->setFont(font.c_str());
        }
        return c.undefined();
    });

    registerFunc(ctx, "_overlay_setTextAlign", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (overlayCanvas) {
            auto align = getArgStr(args, 0, "start");
            TextAlign textAlign = TextAlign::Start;
            if (align == "left") textAlign = TextAlign::Left;
            else if (align == "right") textAlign = TextAlign::Right;
            else if (align == "center") textAlign = TextAlign::Center;
            else if (align == "end") textAlign = TextAlign::End;
            overlayCanvas->setTextAlign(textAlign);
        }
        return c.undefined();
    });

    registerFunc(ctx, "_overlay_setTextBaseline", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (overlayCanvas) {
            auto baseline = getArgStr(args, 0, "alphabetic");
            TextBaseline textBaseline = TextBaseline::Alphabetic;
            if (baseline == "top") textBaseline = TextBaseline::Top;
            else if (baseline == "hanging") textBaseline = TextBaseline::Hanging;
            else if (baseline == "middle") textBaseline = TextBaseline::Middle;
            else if (baseline == "ideographic") textBaseline = TextBaseline::Ideographic;
            else if (baseline == "bottom") textBaseline = TextBaseline::Bottom;
            overlayCanvas->setTextBaseline(textBaseline);
        }
        return c.undefined();
    });

    registerFunc(ctx, "_overlay_setGlobalAlpha", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (overlayCanvas) {
            overlayCanvas->setGlobalAlpha(getArg<float>(args, 0, 1.0f));
        }
        return c.undefined();
    });

    registerFunc(ctx, "_overlay_setGlobalCompositeOperation", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (overlayCanvas) {
            auto op = getArgStr(args, 0, "source-over");
            CompositeOperation compOp = CompositeOperation::SourceOver;
            if (op == "source-atop") compOp = CompositeOperation::SourceAtop;
            else if (op == "source-in") compOp = CompositeOperation::SourceIn;
            else if (op == "source-out") compOp = CompositeOperation::SourceOut;
            else if (op == "destination-over") compOp = CompositeOperation::DestinationOver;
            else if (op == "destination-atop") compOp = CompositeOperation::DestinationAtop;
            else if (op == "destination-in") compOp = CompositeOperation::DestinationIn;
            else if (op == "destination-out") compOp = CompositeOperation::DestinationOut;
            else if (op == "lighter") compOp = CompositeOperation::Lighter;
            else if (op == "copy") compOp = CompositeOperation::Copy;
            else if (op == "xor") compOp = CompositeOperation::Xor;
            else if (op == "multiply") compOp = CompositeOperation::Multiply;
            else if (op == "screen") compOp = CompositeOperation::Screen;
            else if (op == "overlay") compOp = CompositeOperation::Overlay;
            else if (op == "darken") compOp = CompositeOperation::Darken;
            else if (op == "lighten") compOp = CompositeOperation::Lighten;
            else if (op == "color-dodge") compOp = CompositeOperation::ColorDodge;
            else if (op == "color-burn") compOp = CompositeOperation::ColorBurn;
            else if (op == "hard-light") compOp = CompositeOperation::HardLight;
            else if (op == "soft-light") compOp = CompositeOperation::SoftLight;
            else if (op == "difference") compOp = CompositeOperation::Difference;
            else if (op == "exclusion") compOp = CompositeOperation::Exclusion;
            else if (op == "hue") compOp = CompositeOperation::Hue;
            else if (op == "saturation") compOp = CompositeOperation::Saturation;
            else if (op == "color") compOp = CompositeOperation::Color;
            else if (op == "luminosity") compOp = CompositeOperation::Luminosity;
            overlayCanvas->setGlobalCompositeOperation(compOp);
        }
        return c.undefined();
    });

    registerFunc(ctx, "_overlay_setShadowColor", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (overlayCanvas) {
            auto color = getArgStr(args, 0, "transparent");
            overlayCanvas->setShadowColor(color.c_str());
        }
        return c.undefined();
    });

    registerFunc(ctx, "_overlay_setShadowBlur", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (overlayCanvas) {
            overlayCanvas->setShadowBlur(getArg<float>(args, 0, 0.0f));
        }
        return c.undefined();
    });

    registerFunc(ctx, "_overlay_setShadowOffsetX", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (overlayCanvas) {
            overlayCanvas->setShadowOffsetX(getArg<float>(args, 0, 0.0f));
        }
        return c.undefined();
    });

    registerFunc(ctx, "_overlay_setShadowOffsetY", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (overlayCanvas) {
            overlayCanvas->setShadowOffsetY(getArg<float>(args, 0, 0.0f));
        }
        return c.undefined();
    });
}

// Offscreen 3D texture bindings - enables rendering WebGPU 3D content
// and drawing it to Canvas 2D using Skia Graphite
void JsContext::Impl::registerOffscreen3DBindings()
{
    auto& ctx = *jsContext;

    // Create an offscreen 3D texture - returns JS object with private data
    // Args: width, height, format, sampleCount, withDepth
    registerFunc(ctx, "_offscreen3d_create",
        [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (!window) return c.null();

            int width = getArg<int>(args, 0, 256);
            int height = getArg<int>(args, 1, 256);
            auto formatStr = getArgStr(args, 2, "bgra8unorm");
            int sampleCount = getArg<int>(args, 3, 1);
            bool withDepth = getArg<bool>(args, 4, true);

            // Validate sample count (must be 1 or 4)
            if (sampleCount != 1 && sampleCount != 4) {
                sampleCount = 1;
            }

            // Convert format string to WGPUTextureFormat
            WGPUTextureFormat format = WGPUTextureFormat_BGRA8Unorm;
            if (formatStr == "rgba8unorm") {
                format = WGPUTextureFormat_RGBA8Unorm;
            }

            // Create the offscreen texture
            auto texture = Offscreen3DTexture::Create(
                window->device(),
                window->queue(),
                width, height,
                format,
                withDepth,
                sampleCount
            );

            if (!texture) {
                log::error("[JS] Failed to create Offscreen3DTexture");
                return c.null();
            }

            auto* info = new Offscreen3DInfo();
            info->texture = std::move(texture);
            // Note: Texture views are now accessed directly via getColorView() etc.
            // No need to register in WebGPU registry

            return createOffscreen3DObject(c, info);
        });

    // Destroy an offscreen 3D texture
    // Note: GC handles cleanup, but explicit destroy() allows early cleanup
    registerFunc(ctx, "_offscreen3d_destroy",
        [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto* info = args.empty() ? nullptr : args[0].getPrivateData<Offscreen3DInfo>();
            if (info) {
                info->texture.reset();  // Releases the underlying texture
            }
            return c.undefined();
        });

    // Resize an offscreen 3D texture
    registerFunc(ctx, "_offscreen3d_resize",
        [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto* info = args.empty() ? nullptr : args[0].getPrivateData<Offscreen3DInfo>();
            int width = getArg<int>(args, 1, 0);
            int height = getArg<int>(args, 2, 0);

            if (!info || !info->texture) {
                return c.boolean(false);
            }

            // Clear cached image
            info->currentImage = nullptr;

            // Resize (texture handles view recreation internally)
            bool success = info->texture->resize(width, height);

            return c.boolean(success);
        });

    // Get dimensions
    registerFunc(ctx, "_offscreen3d_getWidth",
        [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto* info = args.empty() ? nullptr : args[0].getPrivateData<Offscreen3DInfo>();
            if (info && info->texture) {
                return c.number(info->texture->width());
            }
            return c.number(0);
        });

    registerFunc(ctx, "_offscreen3d_getHeight",
        [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto* info = args.empty() ? nullptr : args[0].getPrivateData<Offscreen3DInfo>();
            if (info && info->texture) {
                return c.number(info->texture->height());
            }
            return c.number(0);
        });

    registerFunc(ctx, "_offscreen3d_getSampleCount",
        [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto* info = args.empty() ? nullptr : args[0].getPrivateData<Offscreen3DInfo>();
            if (info && info->texture) {
                return c.number(info->texture->sampleCount());
            }
            return c.number(1);
        });

    // Get texture view objects for WebGPU rendering
    // Returns a GPUTextureView object (not an ID)
    // The view is borrowed from Offscreen3DTexture (ownsView=false)
    registerFunc(ctx, "_offscreen3d_getColorView",
        [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto* info = args.empty() ? nullptr : args[0].getPrivateData<Offscreen3DInfo>();
            if (info && info->texture && info->texture->textureView()) {
                // Don't own the view - Offscreen3DTexture owns it
                return createGPUTextureViewObject(c, info->texture->textureView(), false);
            }
            return c.null();
        });

    // Begin a render pass targeting the offscreen texture
    // This is a convenience method that sets up the render pass correctly
    // Args: native, encoderNative, clearR, clearG, clearB, clearA, loadOp, storeOp
    // Returns: GPURenderPassEncoder object with private data
    registerFunc(ctx, "_offscreen3d_beginRenderPass",
        [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto* info = args.empty() ? nullptr : args[0].getPrivateData<Offscreen3DInfo>();
            auto* encInfo = args.size() > 1 ? args[1].getPrivateData<GPUCommandEncoderInfo>() : nullptr;
            double clearR = getArg<double>(args, 2, 0.0);
            double clearG = getArg<double>(args, 3, 0.0);
            double clearB = getArg<double>(args, 4, 0.0);
            double clearA = getArg<double>(args, 5, 1.0);
            auto loadOpStr = getArgStr(args, 6, "clear");
            auto storeOpStr = getArgStr(args, 7, "store");

            if (!info || !info->texture) {
                log::error("[JS] offscreen3d_beginRenderPass: invalid offscreen");
                return c.null();
            }

            if (!encInfo || !encInfo->encoder) {
                log::error("[JS] offscreen3d_beginRenderPass: encoder not found");
                return c.null();
            }

            auto* tex = info->texture.get();

            // Convert string to enums
            WGPULoadOp loadOp = (loadOpStr == "load") ? WGPULoadOp_Load : WGPULoadOp_Clear;
            WGPUStoreOp storeOp = (storeOpStr == "discard") ? WGPUStoreOp_Discard : WGPUStoreOp_Store;

            // Create render pass descriptor
            WGPURenderPassColorAttachment colorAttachment{};
            colorAttachment.view = tex->textureView();
            colorAttachment.loadOp = loadOp;
            colorAttachment.storeOp = storeOp;
            colorAttachment.clearValue = {clearR, clearG, clearB, clearA};
            colorAttachment.depthSlice = WGPU_DEPTH_SLICE_UNDEFINED;

            WGPURenderPassDescriptor passDesc{};
            passDesc.colorAttachmentCount = 1;
            passDesc.colorAttachments = &colorAttachment;

            WGPURenderPassEncoder pass = wgpuCommandEncoderBeginRenderPass(
                encInfo->encoder, &passDesc);
            if (!pass) {
                return c.null();
            }

            // Set viewport to match texture size
            wgpuRenderPassEncoderSetViewport(pass, 0, 0,
                static_cast<float>(tex->width()),
                static_cast<float>(tex->height()),
                0.0f, 1.0f);
            wgpuRenderPassEncoderSetScissorRect(pass, 0, 0,
                static_cast<uint32_t>(tex->width()),
                static_cast<uint32_t>(tex->height()));

            return createGPURenderPassEncoderObject(c, pass);
        });

    // Update the cached SkImage from the texture
    // Must be called before drawing to canvas
    registerFunc(ctx, "_offscreen3d_updateImage",
        [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto* info = args.empty() ? nullptr : args[0].getPrivateData<Offscreen3DInfo>();
            if (!info || !info->texture) {
                return c.boolean(false);
            }

            if (!window) return c.boolean(false);
            auto* recorder = window->graphiteRecorder();
            if (!recorder) {
                return c.boolean(false);
            }

            info->currentImage = info->texture->makeImage(recorder);
            return c.boolean(info->currentImage != nullptr);
        });

    // Draw the offscreen texture to the current canvas
    // Args: native, dx, dy, [dw, dh] or [sx, sy, sw, sh, dx, dy, dw, dh]
    registerFunc(ctx, "_offscreen3d_drawImage",
        [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (!currentCanvas) return c.undefined();

            auto* info = args.empty() ? nullptr : args[0].getPrivateData<Offscreen3DInfo>();
            if (!info || !info->currentImage) {
                return c.undefined();
            }

            auto* img = info->currentImage.get();
            auto numArgs = args.size();

            if (numArgs == 3) {
                // drawImage(id, dx, dy)
                auto dx = getArg<float>(args, 1, 0.0f);
                auto dy = getArg<float>(args, 2, 0.0f);
                currentCanvas->drawImage(img, dx, dy);
            } else if (numArgs == 5) {
                // drawImage(id, dx, dy, dWidth, dHeight)
                auto dx = getArg<float>(args, 1, 0.0f);
                auto dy = getArg<float>(args, 2, 0.0f);
                auto dw = getArg<float>(args, 3, 0.0f);
                auto dh = getArg<float>(args, 4, 0.0f);
                currentCanvas->drawImage(img, dx, dy, dw, dh);
            } else if (numArgs == 9) {
                // drawImage(id, sx, sy, sWidth, sHeight, dx, dy, dWidth, dHeight)
                auto sx = getArg<float>(args, 1, 0.0f);
                auto sy = getArg<float>(args, 2, 0.0f);
                auto sw = getArg<float>(args, 3, 0.0f);
                auto sh = getArg<float>(args, 4, 0.0f);
                auto dx = getArg<float>(args, 5, 0.0f);
                auto dy = getArg<float>(args, 6, 0.0f);
                auto dw = getArg<float>(args, 7, 0.0f);
                auto dh = getArg<float>(args, 8, 0.0f);
                currentCanvas->drawImage(img, sx, sy, sw, sh, dx, dy, dw, dh);
            }

            return c.undefined();
        });
}
#endif

#ifdef MGFX_HAS_IMGUI
void JsContext::Impl::registerImGuiBindings()
{
    auto& ctx = *jsContext;
    // Window management
    registerFunc(ctx, "_imgui_begin", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        auto name = getArgStr(args, 0, "Window");
        auto flags = getArg<int>(args, 1, 0);
        bool open = ImGui::Begin(name.c_str(), nullptr, flags);
        return c.boolean(open);
    });

    registerFunc(ctx, "_imgui_end", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
        ImGui::End();
        return c.undefined();
    });

    // Text
    registerFunc(ctx, "_imgui_text", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        auto text = getArgStr(args, 0, "");
        ImGui::TextUnformatted(text.c_str());
        return c.undefined();
    });

    registerFunc(ctx, "_imgui_textColored", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        float r = getArg<float>(args, 0, 1.0f);
        float g = getArg<float>(args, 1, 1.0f);
        float b = getArg<float>(args, 2, 1.0f);
        float a = getArg<float>(args, 3, 1.0f);
        auto text = getArgStr(args, 4, "");
        ImGui::TextColored(ImVec4(r, g, b, a), "%s", text.c_str());
        return c.undefined();
    });

    registerFunc(ctx, "_imgui_textDisabled", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        auto text = getArgStr(args, 0, "");
        ImGui::TextDisabled("%s", text.c_str());
        return c.undefined();
    });

    // Buttons
    registerFunc(ctx, "_imgui_button", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        auto label = getArgStr(args, 0, "Button");
        float w = getArg<float>(args, 1, 0.0f);
        float h = getArg<float>(args, 2, 0.0f);
        bool clicked = ImGui::Button(label.c_str(), ImVec2(w, h));
        return c.boolean(clicked);
    });

    registerFunc(ctx, "_imgui_smallButton", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        auto label = getArgStr(args, 0, "Button");
        bool clicked = ImGui::SmallButton(label.c_str());
        return c.boolean(clicked);
    });

    // Checkbox
    registerFunc(ctx, "_imgui_checkbox", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        auto label = getArgStr(args, 0, "");
        bool value = getArg<bool>(args, 1, false);
        ImGui::Checkbox(label.c_str(), &value);
        return c.boolean(value);
    });

    // Sliders
    registerFunc(ctx, "_imgui_sliderFloat", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        auto label = getArgStr(args, 0, "");
        float value = getArg<float>(args, 1, 0.0f);
        float min = getArg<float>(args, 2, 0.0f);
        float max = getArg<float>(args, 3, 1.0f);
        ImGui::SliderFloat(label.c_str(), &value, min, max);
        return c.number(value);
    });

    registerFunc(ctx, "_imgui_sliderInt", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        auto label = getArgStr(args, 0, "");
        int value = getArg<int>(args, 1, 0);
        int min = getArg<int>(args, 2, 0);
        int max = getArg<int>(args, 3, 100);
        ImGui::SliderInt(label.c_str(), &value, min, max);
        return c.number(value);
    });

    // Input text
    registerFunc(ctx, "_imgui_inputText", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        auto label = getArgStr(args, 0, "");
        auto value = getArgStr(args, 1, "");
        int maxLen = getArg<int>(args, 2, 256);

        // Create buffer for editing
        std::vector<char> buffer(maxLen + 1);
        std::strncpy(buffer.data(), value.c_str(), maxLen);
        buffer[maxLen] = '\0';

        ImGui::InputText(label.c_str(), buffer.data(), maxLen);
        return c.string(buffer.data());
    });

    // Combo box
    registerFunc(ctx, "_imgui_combo", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        auto label = getArgStr(args, 0, "");
        int currentIndex = getArg<int>(args, 1, 0);

        // Get items array
        std::vector<std::string> items;
        if (args.size() > 2 && args[2].isArray()) {
            uint32_t len = args[2].length();
            for (uint32_t i = 0; i < len; ++i) {
                items.push_back(args[2].getProperty(i).toString());
            }
        }

        // Create preview string
        std::string preview = currentIndex >= 0 && currentIndex < static_cast<int>(items.size())
            ? items[currentIndex] : "";

        if (ImGui::BeginCombo(label.c_str(), preview.c_str())) {
            for (int i = 0; i < static_cast<int>(items.size()); ++i) {
                bool isSelected = (i == currentIndex);
                if (ImGui::Selectable(items[i].c_str(), isSelected)) {
                    currentIndex = i;
                }
                if (isSelected) {
                    ImGui::SetItemDefaultFocus();
                }
            }
            ImGui::EndCombo();
        }

        return c.number(currentIndex);
    });

    // Color picker
    registerFunc(ctx, "_imgui_colorEdit3", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        auto label = getArgStr(args, 0, "");
        float r = getArg<float>(args, 1, 0.0f);
        float g = getArg<float>(args, 2, 0.0f);
        float b = getArg<float>(args, 3, 0.0f);

        float color[3] = {r, g, b};
        ImGui::ColorEdit3(label.c_str(), color);

        auto result = c.array();
        result.setProperty(0u, c.number(color[0]));
        result.setProperty(1u, c.number(color[1]));
        result.setProperty(2u, c.number(color[2]));
        return result;
    });

    registerFunc(ctx, "_imgui_colorEdit4", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        auto label = getArgStr(args, 0, "");
        float r = getArg<float>(args, 1, 0.0f);
        float g = getArg<float>(args, 2, 0.0f);
        float b = getArg<float>(args, 3, 0.0f);
        float a = getArg<float>(args, 4, 1.0f);

        float color[4] = {r, g, b, a};
        ImGui::ColorEdit4(label.c_str(), color);

        auto result = c.array();
        result.setProperty(0u, c.number(color[0]));
        result.setProperty(1u, c.number(color[1]));
        result.setProperty(2u, c.number(color[2]));
        result.setProperty(3u, c.number(color[3]));
        return result;
    });

    // Progress bar
    registerFunc(ctx, "_imgui_progressBar", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        float fraction = getArg<float>(args, 0, 0.0f);
        float w = getArg<float>(args, 1, -1.0f);
        float h = getArg<float>(args, 2, 0.0f);
        auto overlay = getArgStr(args, 3, "");
        ImGui::ProgressBar(fraction, ImVec2(w, h), overlay.empty() ? nullptr : overlay.c_str());
        return c.undefined();
    });

    // Layout
    registerFunc(ctx, "_imgui_separator", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
        ImGui::Separator();
        return c.undefined();
    });

    registerFunc(ctx, "_imgui_sameLine", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        float offset = getArg<float>(args, 0, 0.0f);
        float spacing = getArg<float>(args, 1, -1.0f);
        ImGui::SameLine(offset, spacing);
        return c.undefined();
    });

    registerFunc(ctx, "_imgui_spacing", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
        ImGui::Spacing();
        return c.undefined();
    });

    registerFunc(ctx, "_imgui_newLine", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
        ImGui::NewLine();
        return c.undefined();
    });

    registerFunc(ctx, "_imgui_indent", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        float width = getArg<float>(args, 0, 0.0f);
        ImGui::Indent(width);
        return c.undefined();
    });

    registerFunc(ctx, "_imgui_unindent", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        float width = getArg<float>(args, 0, 0.0f);
        ImGui::Unindent(width);
        return c.undefined();
    });

    // Tree nodes
    registerFunc(ctx, "_imgui_treeNode", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        auto label = getArgStr(args, 0, "");
        bool open = ImGui::TreeNode(label.c_str());
        return c.boolean(open);
    });

    registerFunc(ctx, "_imgui_treePop", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
        ImGui::TreePop();
        return c.undefined();
    });

    registerFunc(ctx, "_imgui_collapsingHeader", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        auto label = getArgStr(args, 0, "");
        auto flags = getArg<int>(args, 1, 0);
        bool open = ImGui::CollapsingHeader(label.c_str(), flags);
        return c.boolean(open);
    });

    // Window utilities
    registerFunc(ctx, "_imgui_setNextWindowPos", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        float x = getArg<float>(args, 0, 0.0f);
        float y = getArg<float>(args, 1, 0.0f);
        auto cond = getArg<int>(args, 2, 0);
        ImGui::SetNextWindowPos(ImVec2(x, y), cond);
        return c.undefined();
    });

    registerFunc(ctx, "_imgui_setNextWindowSize", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        float w = getArg<float>(args, 0, 0.0f);
        float h = getArg<float>(args, 1, 0.0f);
        auto cond = getArg<int>(args, 2, 0);
        ImGui::SetNextWindowSize(ImVec2(w, h), cond);
        return c.undefined();
    });

    // State queries
    registerFunc(ctx, "_imgui_isItemHovered", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
        return c.boolean(ImGui::IsItemHovered());
    });

    registerFunc(ctx, "_imgui_isItemClicked", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        int button = getArg<int>(args, 0, 0);
        return c.boolean(ImGui::IsItemClicked(button));
    });

    registerFunc(ctx, "_imgui_isItemActive", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
        return c.boolean(ImGui::IsItemActive());
    });

    // Tooltip
    registerFunc(ctx, "_imgui_beginTooltip", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
        return c.boolean(ImGui::BeginTooltip());
    });

    registerFunc(ctx, "_imgui_endTooltip", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
        ImGui::EndTooltip();
        return c.undefined();
    });

    registerFunc(ctx, "_imgui_setTooltip", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        auto text = getArgStr(args, 0, "");
        ImGui::SetTooltip("%s", text.c_str());
        return c.undefined();
    });
}
#endif

// Helper to create a new TextInput JS object with private data
jsengine::Value JsContext::Impl::createTextInputObject(jsengine::Context& c, TextInput* input) {
    auto obj = c.newInstance(textInputClass);
    obj.setPrivateData(input);
    return obj;
}

void JsContext::Impl::setupTextInputBindings()
{
    auto& ctx = *jsContext;

    // Create a TextInput - returns JS object with private data
    registerFunc(ctx, "_textInput_create", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        TextInput::Options opts;
        if (!args.empty() && args[0].isObject()) {
            auto options = args[0];
            if (options.hasProperty("multiline"))
                opts.multiline = options.getProperty("multiline").toBoolean();
            if (options.hasProperty("fontFamily"))
                opts.fontFamily = options.getProperty("fontFamily").toString();
            if (options.hasProperty("fontSize"))
                opts.fontSize = static_cast<float>(options.getProperty("fontSize").toNumber());
            if (options.hasProperty("width"))
                opts.width = static_cast<float>(options.getProperty("width").toNumber());
            if (options.hasProperty("placeholder"))
                opts.placeholder = options.getProperty("placeholder").toString();
        }

        return createTextInputObject(c, new TextInput(opts));
    });

    // Destroy is now a no-op - GC handles cleanup via finalizer
    registerFunc(ctx, "_textInput_destroy", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
        return c.undefined();
    });

    // Get/set text
    registerFunc(ctx, "_textInput_getText", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        auto* input = args.empty() ? nullptr : args[0].getPrivateData<TextInput>();
        if (input)
            return c.string(input->text());
        return c.string("");
    });

    registerFunc(ctx, "_textInput_setText", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        auto* input = args.empty() ? nullptr : args[0].getPrivateData<TextInput>();
        auto text = getArgStr(args, 1, "");
        if (input)
            input->setText(text);
        return c.undefined();
    });

    // Focus - also controls SDL text input mode
    registerFunc(ctx, "_textInput_setFocused", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        auto* input = args.empty() ? nullptr : args[0].getPrivateData<TextInput>();
        auto focused = getArg<bool>(args, 1, false);
        if (input) {
            input->setFocused(focused);
            if (!window) return c.undefined();
            // Enable/disable SDL text input for proper character handling
            if (focused) {
                SDL_StartTextInput(window->sdlWindow());
            } else {
                SDL_StopTextInput(window->sdlWindow());
            }
        }
        return c.undefined();
    });

    registerFunc(ctx, "_textInput_isFocused", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        auto* input = args.empty() ? nullptr : args[0].getPrivateData<TextInput>();
        if (input)
            return c.boolean(input->isFocused());
        return c.boolean(false);
    });

    // Dimensions
    registerFunc(ctx, "_textInput_getWidth", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        auto* input = args.empty() ? nullptr : args[0].getPrivateData<TextInput>();
        if (input)
            return c.number(input->width());
        return c.number(0);
    });

    registerFunc(ctx, "_textInput_getHeight", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        auto* input = args.empty() ? nullptr : args[0].getPrivateData<TextInput>();
        if (input)
            return c.number(input->height());
        return c.number(0);
    });

    // Selection
    registerFunc(ctx, "_textInput_hasSelection", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        auto* input = args.empty() ? nullptr : args[0].getPrivateData<TextInput>();
        if (input)
            return c.boolean(input->hasSelection());
        return c.boolean(false);
    });

    registerFunc(ctx, "_textInput_selectAll", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        auto* input = args.empty() ? nullptr : args[0].getPrivateData<TextInput>();
        if (input)
            input->selectAll();
        return c.undefined();
    });

    // Mouse events
    registerFunc(ctx, "_textInput_onMouseDown", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        auto* input = args.empty() ? nullptr : args[0].getPrivateData<TextInput>();
        auto x = static_cast<float>(getArg<double>(args, 1, 0.0));
        auto y = static_cast<float>(getArg<double>(args, 2, 0.0));
        if (input)
            return c.boolean(input->onMouseDown(x, y));
        return c.boolean(false);
    });

    registerFunc(ctx, "_textInput_onMouseDrag", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        auto* input = args.empty() ? nullptr : args[0].getPrivateData<TextInput>();
        auto x = static_cast<float>(getArg<double>(args, 1, 0.0));
        auto y = static_cast<float>(getArg<double>(args, 2, 0.0));
        if (input)
            return c.boolean(input->onMouseDrag(x, y));
        return c.boolean(false);
    });

    registerFunc(ctx, "_textInput_onMouseUp", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        auto* input = args.empty() ? nullptr : args[0].getPrivateData<TextInput>();
        auto x = static_cast<float>(getArg<double>(args, 1, 0.0));
        auto y = static_cast<float>(getArg<double>(args, 2, 0.0));
        if (input)
            return c.boolean(input->onMouseUp(x, y));
        return c.boolean(false);
    });

    // Key events - map JS key names to KeyCode
    registerFunc(ctx, "_textInput_onKeyDown", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        auto* input = args.empty() ? nullptr : args[0].getPrivateData<TextInput>();
        auto key = getArgStr(args, 1, "");
        auto shift = getArg<bool>(args, 2, false);
        auto ctrl = getArg<bool>(args, 3, false);
        auto alt = getArg<bool>(args, 4, false);
        auto meta = getArg<bool>(args, 5, false);

        if (!input)
            return c.boolean(false);

        KeyCode keyCode = KeyCode::Unknown;
        if (key == "Backspace") keyCode = KeyCode::Backspace;
        else if (key == "Delete") keyCode = KeyCode::Delete;
        else if (key == "Tab") keyCode = KeyCode::Tab;
        else if (key == "Enter") keyCode = KeyCode::Return;
        else if (key == "Escape") keyCode = KeyCode::Escape;
        else if (key == "ArrowLeft") keyCode = KeyCode::Left;
        else if (key == "ArrowRight") keyCode = KeyCode::Right;
        else if (key == "ArrowUp") keyCode = KeyCode::Up;
        else if (key == "ArrowDown") keyCode = KeyCode::Down;
        else if (key == "Home") keyCode = KeyCode::Home;
        else if (key == "End") keyCode = KeyCode::End;
        else if (key == "PageUp") keyCode = KeyCode::PageUp;
        else if (key == "PageDown") keyCode = KeyCode::PageDown;
        else if (key == "a" || key == "A") keyCode = KeyCode::A;
        else if (key == "c" || key == "C") keyCode = KeyCode::C;
        else if (key == "v" || key == "V") keyCode = KeyCode::V;
        else if (key == "x" || key == "X") keyCode = KeyCode::X;
        else if (key == "z" || key == "Z") keyCode = KeyCode::Z;

        KeyModifiers mods = KeyModifiers::None;
        if (shift) mods = mods | KeyModifiers::Shift;
        if (ctrl) mods = mods | KeyModifiers::Ctrl;
        if (alt) mods = mods | KeyModifiers::Alt;
        if (meta) mods = mods | KeyModifiers::Meta;

        return c.boolean(input->onKeyDown(keyCode, mods));
    });

    // Text input event
    registerFunc(ctx, "_textInput_onTextInput", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        auto* input = args.empty() ? nullptr : args[0].getPrivateData<TextInput>();
        auto text = getArgStr(args, 1, "");
        if (input)
            return c.boolean(input->onTextInput(text));
        return c.boolean(false);
    });

    // Paint - uses current canvas context
    registerFunc(ctx, "_textInput_paint", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        auto* input = args.empty() ? nullptr : args[0].getPrivateData<TextInput>();
        auto x = static_cast<float>(getArg<double>(args, 1, 0.0));
        auto y = static_cast<float>(getArg<double>(args, 2, 0.0));

        if (!currentCanvas || !input)
            return c.undefined();

        SkCanvas* sk = currentCanvas->skCanvas();
        if (sk) {
            sk->save();
            sk->translate(x, y);
            input->paint(sk);
            sk->restore();
        }
        return c.undefined();
    });
}

const char js_detail::stylesScript[] = R"JS(// CanvasGradient class
class CanvasGradient {
    constructor(native) {
        this._native = native;
    }
    addColorStop(offset, color) {
        _gradient_addColorStop(this._native, offset, color);
    }
}

// CanvasPattern class
class CanvasPattern {
    constructor(native) {
        this._native = native;
    }
    setTransform(transform) {
        // TODO: implement pattern transform
    }
}

)JS";

const char js_detail::pathsScript[] = R"JS(// Path2D class - Extended with Skia PathBuilder features
class Path2D {
    constructor(pathOrSvg) {
        if (typeof pathOrSvg === 'object' && pathOrSvg !== null && !(pathOrSvg instanceof Path2D)) {
            // Internal: create from existing native object
            this._native = pathOrSvg;
        } else if (typeof pathOrSvg === 'string') {
            this._native = _path2d_create(pathOrSvg);
        } else if (pathOrSvg instanceof Path2D) {
            this._native = _path2d_create('');
            _path2d_addPath(this._native, pathOrSvg._native);
        } else {
            this._native = _path2d_create('');
        }
    }

    // === Basic path operations ===
    moveTo(x, y) { _path2d_moveTo(this._native, x, y); }
    lineTo(x, y) { _path2d_lineTo(this._native, x, y); }
    arc(x, y, radius, startAngle, endAngle, ccw = false) {
        _path2d_arc(this._native, x, y, radius, startAngle, endAngle, ccw);
    }
    arcTo(x1, y1, x2, y2, radius) { _path2d_arcTo(this._native, x1, y1, x2, y2, radius); }
    bezierCurveTo(cp1x, cp1y, cp2x, cp2y, x, y) {
        _path2d_bezierCurveTo(this._native, cp1x, cp1y, cp2x, cp2y, x, y);
    }
    quadraticCurveTo(cpx, cpy, x, y) { _path2d_quadraticCurveTo(this._native, cpx, cpy, x, y); }
    rect(x, y, w, h) { _path2d_rect(this._native, x, y, w, h); }
    roundRect(x, y, w, h, radii) { _path2d_roundRect(this._native, x, y, w, h, radii); }
    ellipse(x, y, rx, ry, rotation, startAngle, endAngle, ccw = false) {
        _path2d_ellipse(this._native, x, y, rx, ry, rotation, startAngle, endAngle, ccw);
    }
    closePath() { _path2d_closePath(this._native); }
    addPath(path) { _path2d_addPath(this._native, path._native); }

    // === Conic curves (weighted quadratic - precise circles/ellipses) ===
    // Weight of 1.0 is equivalent to quadraticCurveTo
    // Weight < 1.0 creates elliptical curves, weight > 1.0 creates hyperbolic curves
    conicTo(cpx, cpy, x, y, weight = 1.0) {
        _path2d_conicTo(this._native, cpx, cpy, x, y, weight);
    }

    // === Relative path commands (relative to current point) ===
    rMoveTo(dx, dy) { _path2d_rMoveTo(this._native, dx, dy); }
    rLineTo(dx, dy) { _path2d_rLineTo(this._native, dx, dy); }
    rQuadraticCurveTo(dcpx, dcpy, dx, dy) {
        _path2d_rQuadraticCurveTo(this._native, dcpx, dcpy, dx, dy);
    }
    rBezierCurveTo(dcp1x, dcp1y, dcp2x, dcp2y, dx, dy) {
        _path2d_rBezierCurveTo(this._native, dcp1x, dcp1y, dcp2x, dcp2y, dx, dy);
    }
    rConicTo(dcpx, dcpy, dx, dy, weight = 1.0) {
        _path2d_rConicTo(this._native, dcpx, dcpy, dx, dy, weight);
    }

    // === Add primitives directly ===
    addCircle(cx, cy, radius) { _path2d_addCircle(this._native, cx, cy, radius); }
    addOval(x, y, width, height) { _path2d_addOval(this._native, x, y, width, height); }
    addArc(x, y, width, height, startAngle, sweepAngle) {
        _path2d_addArc(this._native, x, y, width, height, startAngle, sweepAngle);
    }
    addPolygon(points, close = true) {
        // points can be [[x,y], [x,y], ...] or [x,y,x,y,...]
        let flat = points;
        if (points.length > 0 && Array.isArray(points[0])) {
            flat = points.flat();
        }
        _path2d_addPolygon(this._native, flat, close);
    }

    // === Path queries ===
    isEmpty() { return _path2d_isEmpty(this._native); }
    getBounds() { return _path2d_getBounds(this._native); }
    getTightBounds() { return _path2d_getTightBounds(this._native); }
    getLastPoint() { return _path2d_getLastPoint(this._native); }
    countPoints() { return _path2d_countPoints(this._native); }
    countVerbs() { return _path2d_countVerbs(this._native); }
    contains(x, y) { return _path2d_contains(this._native, x, y); }

    // === Fill type ===
    get fillType() { return _path2d_getFillType(this._native); }
    set fillType(value) { _path2d_setFillType(this._native, value); }

    // === Path modifications ===
    reset() { _path2d_reset(this._native); }
    transform(a, b, c, d, e, f) {
        _path2d_transform(this._native, a, b, c, d, e, f);
    }
    offset(dx, dy) { _path2d_offset(this._native, dx, dy); }
    reverse() { _path2d_reverse(this._native); }

    // === Boolean operations (modifies this path in place) ===
    op(otherPath, operation) {
        return _path2d_op(this._native, otherPath._native, operation);
    }

    // === Static boolean operations (return new paths) ===
    static unite(path1, path2) {
        const native = _path2d_unite(path1._native, path2._native);
        if (!native) return null;
        return new Path2D(native);
    }
    static intersect(path1, path2) {
        const native = _path2d_intersect(path1._native, path2._native);
        if (!native) return null;
        return new Path2D(native);
    }
    static subtract(path1, path2) {
        const native = _path2d_subtract(path1._native, path2._native);
        if (!native) return null;
        return new Path2D(native);
    }
    static exclude(path1, path2) {
        const native = _path2d_exclude(path1._native, path2._native);
        if (!native) return null;
        return new Path2D(native);
    }

    // === Path simplification ===
    simplify() { return _path2d_simplify(this._native); }

    // === Stroke to fill conversion ===
    strokeToFill(strokeWidth = 1, lineCap = 'butt', lineJoin = 'miter', miterLimit = 4) {
        const native = _path2d_strokeToFill(this._native, strokeWidth, lineCap, lineJoin, miterLimit);
        if (!native) return null;
        return new Path2D(native);
    }

    // === Export ===
    toSVGString() { return _path2d_toSVGString(this._native); }

    // === Raw data access ===
    getPoints() { return _path2d_getPoints(this._native); }
}

// RuntimeShader - SkSL runtime shader support
// Uniform types (matches mgfx::UniformType enum)
const UniformType = {
    Float: 0,
    Float2: 1,
    Float3: 2,
    Float4: 3,
    Float2x2: 4,
    Float3x3: 5,
    Float4x4: 6,
    Int: 7,
    Int2: 8,
    Int3: 9,
    Int4: 10
};

class RuntimeShader {
    // Create from SkSL source code
    // type: 'shader' (default), 'colorFilter', or 'blender'
    constructor(skslSource, type = 'shader') {
        if (typeof skslSource === 'object' && skslSource !== null) {
            // Internal: create from existing native object
            this._native = skslSource;
        } else {
            this._native = _shader_compile(skslSource, type);
            if (!this._native) {
                this._error = _shader_getError();
                throw new Error('Shader compilation failed: ' + this._error);
            }
        }
        this._type = type;
        this._uniforms = null;
    }

    // Load shader from file
    static fromFile(path, type = 'shader') {
        const native = _shader_compileFromFile(path, type);
        if (!native) {
            const error = _shader_getError();
            throw new Error('Shader compilation failed: ' + error);
        }
        const shader = new RuntimeShader(native);
        shader._type = type;
        return shader;
    }

    // Load shader from ResourceManager (supports res:// paths and embedded resources)
    static fromResource(path, type = 'shader') {
        const native = _shader_compileFromResource(path, type);
        if (!native) {
            const error = _shader_getError();
            throw new Error('Shader compilation failed: ' + error);
        }
        const shader = new RuntimeShader(native);
        shader._type = type;
        return shader;
    }

    // Check if shader is valid
    get isValid() {
        return _shader_isValid(this._native);
    }

    // Get shader source code
    get source() {
        return _shader_getSource(this._native);
    }

    // Get uniform metadata
    getUniforms() {
        if (!this._uniforms) {
            this._uniforms = _shader_getUniforms(this._native);
        }
        return this._uniforms;
    }

    // Set uniform value(s)
    // Usage:
    //   shader.setUniform('iTime', 1.5);
    //   shader.setUniform('iResolution', width, height);
    //   shader.setUniform('color', r, g, b, a);
    setUniform(name, ...values) {
        if (values.length === 0) return this;
        // Always use float uniforms (most common in shaders)
        // Use setUniformInt() explicitly for integer uniforms
        _shader_setUniformFloat(this._native, name, ...values);
        return this;
    }

    // Set integer uniform (for int/int2/int3/int4 uniforms)
    setUniformInt(name, ...values) {
        if (values.length === 0) return this;
        _shader_setUniformInt(this._native, name, ...values);
        return this;
    }

    // Set color uniform (RGBA, 0-1 range)
    setColor(name, r, g, b, a = 1.0) {
        _shader_setUniformColor(this._native, name, r, g, b, a);
        return this;
    }

    // Clear all uniform values
    clearUniforms() {
        _shader_clearUniforms(this._native);
        this._uniforms = null;
        return this;
    }

    // Set child shader (for shaders with 'uniform shader' declarations)
    // child can be a RawShader (from camera.makeShader()/image.makeShader())
    // or a RuntimeShader (auto-converted via makeChildShader())
    setChildShader(name, child) {
        if (child instanceof RuntimeShader) {
            child = child.makeChildShader();
        }
        _shader_setChildShader(this._native, name, child);
        return this;
    }

    // Convert this RuntimeShader to a RawShader for use as a child of another shader
    makeChildShader() {
        return _shader_makeRawShader(this._native);
    }

    // Clear all child shaders
    clearChildShaders() {
        _shader_clearChildShaders(this._native);
        return this;
    }

    // Draw shader to a rectangle
    // If no dimensions specified, fills the entire canvas
    draw(x = 0, y = 0, width = -1, height = -1) {
        _shader_draw(this._native, x, y, width, height);
        return this;
    }

    // Draw shader to full canvas
    drawFullscreen() {
        _shader_draw(this._native, 0, 0, -1, -1);
        return this;
    }

    // Get internal native object (for advanced use)
    get _nativeShader() {
        return this._native;
    }

    // Destroy shader - no-op, GC handles cleanup
    destroy() {
        // GC handles cleanup via finalizer
        this._native = null;
    }
}

)JS";

const char js_detail::canvasScript[] = R"JS(// CanvasRenderingContext2D class
class CanvasRenderingContext2D {
    constructor() {
        this._fillStyle = '#000000';
        this._strokeStyle = '#000000';
        this._lineWidth = 1;
        this._lineCap = 'butt';
        this._lineJoin = 'miter';
        this._miterLimit = 10;
        this._lineDashOffset = 0;
        this._font = '10px sans-serif';
        this._textAlign = 'start';
        this._textBaseline = 'alphabetic';
        this._globalAlpha = 1;
        this._globalCompositeOperation = 'source-over';
        this._shadowColor = 'transparent';
        this._shadowBlur = 0;
        this._shadowOffsetX = 0;
        this._shadowOffsetY = 0;
        this._lineDash = [];
    }

    get canvas() {
        return { width: _canvas_getWidth(), height: _canvas_getHeight() };
    }

    // State
    save() { _canvas_save(); }
    restore() { _canvas_restore(); }

    // Transform
    scale(x, y) { _canvas_scale(x, y); }
    rotate(angle) { _canvas_rotate(angle); }
    translate(x, y) { _canvas_translate(x, y); }
    transform(a, b, c, d, e, f) { _canvas_transform(a, b, c, d, e, f); }
    setTransform(a, b, c, d, e, f) { _canvas_setTransform(a, b, c, d, e, f); }
    resetTransform() { _canvas_resetTransform(); }

    // Rectangles
    clearRect(x, y, w, h) { _canvas_clearRect(x, y, w, h); }
    fillRect(x, y, w, h) { _canvas_fillRect(x, y, w, h); }
    strokeRect(x, y, w, h) { _canvas_strokeRect(x, y, w, h); }

    // Path
    beginPath() { _canvas_beginPath(); }
    closePath() { _canvas_closePath(); }
    moveTo(x, y) { _canvas_moveTo(x, y); }
    lineTo(x, y) { _canvas_lineTo(x, y); }
    arc(x, y, radius, startAngle, endAngle, ccw = false) {
        _canvas_arc(x, y, radius, startAngle, endAngle, ccw);
    }
    arcTo(x1, y1, x2, y2, radius) { _canvas_arcTo(x1, y1, x2, y2, radius); }
    bezierCurveTo(cp1x, cp1y, cp2x, cp2y, x, y) {
        _canvas_bezierCurveTo(cp1x, cp1y, cp2x, cp2y, x, y);
    }
    quadraticCurveTo(cpx, cpy, x, y) { _canvas_quadraticCurveTo(cpx, cpy, x, y); }
    rect(x, y, w, h) { _canvas_rect(x, y, w, h); }
    roundRect(x, y, w, h, radii) { _canvas_roundRect(x, y, w, h, radii); }
    ellipse(x, y, rx, ry, rotation, startAngle, endAngle, ccw = false) {
        _canvas_ellipse(x, y, rx, ry, rotation, startAngle, endAngle, ccw);
    }

    // Fill/stroke
    fill(pathOrRule) {
        if (pathOrRule instanceof Path2D) {
            _canvas_fill(pathOrRule._native);
        } else {
            _canvas_fill(-1);
        }
    }
    stroke(path) {
        if (path instanceof Path2D) {
            _canvas_stroke(path._native);
        } else {
            _canvas_stroke(-1);
        }
    }
    clip(path) {
        if (path instanceof Path2D) {
            _canvas_clip(path._native);
        } else {
            _canvas_clip(-1);
        }
    }

    // Text
    fillText(text, x, y, maxWidth) { _canvas_fillText(text, x, y); }
    strokeText(text, x, y, maxWidth) { _canvas_strokeText(text, x, y); }
    measureText(text) { return _canvas_measureText(text); }

    // SVG drawing
    /**
     * Draw an SVG image on the canvas
     * @param {SVGImage} svg - The SVGImage to draw
     * @param {number} dx - X position to draw at
     * @param {number} dy - Y position to draw at
     * @param {number} [dWidth] - Optional width to scale to
     * @param {number} [dHeight] - Optional height to scale to
     */
    drawSVG(svg, dx, dy, dWidth, dHeight) {
        if (!(svg instanceof SVGImage) || !svg.loaded) {
            console.warn('drawSVG: invalid or unloaded SVGImage');
            return;
        }
        if (dWidth !== undefined && dHeight !== undefined) {
            _canvas_drawSVG(svg._native, dx, dy, dWidth, dHeight);
        } else {
            _canvas_drawSVG(svg._native, dx, dy);
        }
    }

    // Gradients
    createLinearGradient(x0, y0, x1, y1) {
        return new CanvasGradient(_gradient_createLinear(x0, y0, x1, y1));
    }
    createRadialGradient(x0, y0, r0, x1, y1, r1) {
        return new CanvasGradient(_gradient_createRadial(x0, y0, r0, x1, y1, r1));
    }

    // Shader drawing methods
    // Fill a Path2D with a RuntimeShader
    fillWithShader(shader, path) {
        if (shader instanceof RuntimeShader && path instanceof Path2D) {
            _canvas_fillWithShader(shader._native, path._native);
        }
    }

    // Stroke a Path2D with a RuntimeShader
    strokeWithShader(shader, path) {
        if (shader instanceof RuntimeShader && path instanceof Path2D) {
            _canvas_strokeWithShader(shader._native, path._native, this._lineWidth);
        }
    }

    // Fill a rectangle with a RuntimeShader
    fillRectWithShader(shader, x, y, w, h) {
        if (shader instanceof RuntimeShader) {
            _canvas_fillRectWithShader(shader._native, x, y, w, h);
        }
    }

    // Images
    drawImage(image, ...args) {
        // Handle Offscreen3DTexture
        if (typeof Offscreen3DTexture !== 'undefined' && image instanceof Offscreen3DTexture) {
            // Update the SkImage wrapper before drawing
            image.updateImage();
            _offscreen3d_drawImage(image._native, ...args);
            return;
        }

        // Handle regular Image
        if (!(image instanceof Image)) {
            console.error('drawImage: first argument must be an Image or Offscreen3DTexture');
            return;
        }
        if (!image.complete) {
            console.warn('drawImage: image not loaded yet');
            return;
        }
        // Pass native image object
        _canvas_drawImage(image._native, ...args);
    }

    // Patterns
    createPattern(image, repetition = 'repeat') {
        if (!(image instanceof Image)) {
            console.error('createPattern: first argument must be an Image');
            return null;
        }
        if (!image.complete) {
            console.warn('createPattern: image not loaded yet');
            return null;
        }
        const native = _canvas_createPattern(image._native, repetition);
        if (!native) return null;
        return new CanvasPattern(native);
    }

    // Style properties
    get fillStyle() { return this._fillStyle; }
    set fillStyle(v) {
        this._fillStyle = v;
        if (v instanceof CanvasGradient) {
            _canvas_setFillStyle('gradient', v._native);
        } else if (v instanceof CanvasPattern) {
            _canvas_setFillStylePattern(v._native);
        } else {
            _canvas_setFillStyle('color', v);
        }
    }

    get strokeStyle() { return this._strokeStyle; }
    set strokeStyle(v) {
        this._strokeStyle = v;
        if (v instanceof CanvasGradient) {
            _canvas_setStrokeStyle('gradient', v._native);
        } else if (v instanceof CanvasPattern) {
            _canvas_setStrokeStylePattern(v._native);
        } else {
            _canvas_setStrokeStyle('color', v);
        }
    }

    get lineWidth() { return this._lineWidth; }
    set lineWidth(v) { this._lineWidth = v; _canvas_setLineWidth(v); }

    get lineCap() { return this._lineCap; }
    set lineCap(v) { this._lineCap = v; _canvas_setLineCap(v); }

    get lineJoin() { return this._lineJoin; }
    set lineJoin(v) { this._lineJoin = v; _canvas_setLineJoin(v); }

    get miterLimit() { return this._miterLimit; }
    set miterLimit(v) { this._miterLimit = v; _canvas_setMiterLimit(v); }

    getLineDash() { return this._lineDash.slice(); }
    setLineDash(segments) { this._lineDash = segments.slice(); _canvas_setLineDash(segments); }

    get lineDashOffset() { return this._lineDashOffset; }
    set lineDashOffset(v) { this._lineDashOffset = v; _canvas_setLineDashOffset(v); }

    get font() { return this._font; }
    set font(v) { this._font = v; _canvas_setFont(v); }

    get textAlign() { return this._textAlign; }
    set textAlign(v) { this._textAlign = v; _canvas_setTextAlign(v); }

    get textBaseline() { return this._textBaseline; }
    set textBaseline(v) { this._textBaseline = v; _canvas_setTextBaseline(v); }

    get globalAlpha() { return this._globalAlpha; }
    set globalAlpha(v) { this._globalAlpha = v; _canvas_setGlobalAlpha(v); }

    get globalCompositeOperation() { return this._globalCompositeOperation; }
    set globalCompositeOperation(v) { this._globalCompositeOperation = v; _canvas_setGlobalCompositeOperation(v); }

    get shadowColor() { return this._shadowColor; }
    set shadowColor(v) { this._shadowColor = v; _canvas_setShadowColor(v); }

    get shadowBlur() { return this._shadowBlur; }
    set shadowBlur(v) { this._shadowBlur = v; _canvas_setShadowBlur(v); }

    get shadowOffsetX() { return this._shadowOffsetX; }
    set shadowOffsetX(v) { this._shadowOffsetX = v; _canvas_setShadowOffsetX(v); }

    get shadowOffsetY() { return this._shadowOffsetY; }
    set shadowOffsetY(v) { this._shadowOffsetY = v; _canvas_setShadowOffsetY(v); }

    // Canvas element reference (for ctx.canvas.width/height)
    get canvas() { return canvas; }
}

// Global canvas context instance (set during requestAnimationFrame callbacks)
let ctx = new CanvasRenderingContext2D();

// Clay UI API (if available)
const Clay = {
    _initialized: false,
    _mouseX: 0,
    _mouseY: 0,
    _mousePressed: false,

    init: function(width, height) {
        if (typeof _clay_init === 'function') {
            _clay_init(width || canvas.width, height || canvas.height);
            this._initialized = true;
        }
        return this;
    },

    setDimensions: function(width, height) {
        if (this._initialized) _clay_setDimensions(width, height);
        return this;
    },

    setPointerState: function(x, y, pressed) {
        this._mouseX = x;
        this._mouseY = y;
        this._mousePressed = pressed;
        if (this._initialized) _clay_setPointerState(x, y, pressed);
        return this;
    },

    beginLayout: function() {
        if (this._initialized) _clay_beginLayout();
        return this;
    },

    endLayout: function() {
        if (this._initialized) _clay_endLayoutAndRender();
        return this;
    },

    element: function(id, layout, rect, callback) {
        if (!this._initialized) return this;
        const index = typeof layout === 'number' ? layout : 0;
        const actualLayout = typeof layout === 'object' ? layout : {};
        const actualRect = typeof rect === 'object' ? rect : null;
        _clay_openElement(id, index, actualLayout, actualRect);
        if (typeof callback === 'function') callback();
        else if (typeof rect === 'function') rect();
        else if (typeof layout === 'function') layout();
        _clay_closeElement();
        return this;
    },

    open: function(id, indexOrLayout, layoutOrRect, rect) {
        if (!this._initialized) return this;
        // Support both: open(id, layout, rect) and open(id, index, layout, rect)
        if (typeof indexOrLayout === 'number') {
            _clay_openElement(id, indexOrLayout, layoutOrRect || {}, rect || null);
        } else {
            _clay_openElement(id, 0, indexOrLayout || {}, layoutOrRect || null);
        }
        return this;
    },

    close: function() {
        if (this._initialized) _clay_closeElement();
        return this;
    },

    text: function(content, config) {
        if (this._initialized) _clay_text(content, config || {});
        return this;
    },

    isHovered: function() {
        return this._initialized && typeof _clay_isHovered === 'function' ? _clay_isHovered() : false;
    },

    setDebugEnabled: function(enabled) {
        if (this._initialized) _clay_setDebugEnabled(enabled);
        return this;
    }
};

)JS";

const char js_detail::paragraphScript[] = R"JS(// TextStyle helper for ParagraphBuilder
class TextStyle {
    constructor(options = {}) {
        this.fontFamily = options.fontFamily ?? 'sans-serif';
        this.fontSize = options.fontSize ?? 14;
        this.color = options.color ?? '#FFFFFF';
        this.bold = options.bold ?? false;
        this.italic = options.italic ?? false;
        this.decoration = options.decoration ?? 'none';
        this.decorationColor = options.decorationColor ?? '#FFFFFF';
        this.letterSpacing = options.letterSpacing ?? 0;
        this.wordSpacing = options.wordSpacing ?? 0;
        this.backgroundColor = options.backgroundColor ?? '#00000000';
    }
}

// Paragraph class - represents a built, immutable paragraph
class Paragraph {
    constructor(native) {
        this._native = native;
    }

    // Layout the paragraph for a given width
    layout(width) {
        if (!this._native) return;
        _paragraph_layout(this._native, width);
    }

    // Paint the paragraph at position (x, y)
    paint(x, y) {
        if (!this._native) return;
        _paragraph_paint(this._native, x, y);
    }

    // Get height after layout
    get height() {
        if (!this._native) return 0;
        return _paragraph_getHeight(this._native);
    }

    // Get width (the constraint width passed to layout)
    get width() {
        if (!this._native) return 0;
        return _paragraph_getWidth(this._native);
    }

    // Get the minimum width that would fit the content
    get minIntrinsicWidth() {
        if (!this._native) return 0;
        return _paragraph_getMinIntrinsicWidth(this._native);
    }

    // Get the maximum width (if content had unlimited space)
    get maxIntrinsicWidth() {
        if (!this._native) return 0;
        return _paragraph_getMaxIntrinsicWidth(this._native);
    }

    // Get the width of the longest line
    get longestLine() {
        if (!this._native) return 0;
        return _paragraph_getLongestLine(this._native);
    }

    // Get alphabetic baseline
    get alphabeticBaseline() {
        if (!this._native) return 0;
        return _paragraph_getAlphabeticBaseline(this._native);
    }

    // Get number of lines
    get lineCount() {
        if (!this._native) return 0;
        return _paragraph_getLineCount(this._native);
    }

    // Get metrics for each line
    getLineMetrics() {
        if (!this._native) return [];
        return _paragraph_getLineMetrics(this._native);
    }

    // Hit test - get character index at coordinate (relative to paragraph origin)
    getGlyphPositionAtCoordinate(x, y) {
        if (!this._native) return 0;
        return _paragraph_getGlyphPositionAtCoordinate(this._native, x, y);
    }

    // Clean up native resources (no-op, GC handles cleanup)
    dispose() {
    }
}

// ParagraphBuilder class - builds styled paragraphs
class ParagraphBuilder {
    /**
     * Create a new ParagraphBuilder
     * @param {Object} options - Paragraph style options
     * @param {string} options.textAlign - 'left', 'right', 'center', 'justify', 'start', 'end'
     * @param {string} options.textDirection - 'ltr' or 'rtl'
     * @param {number} options.maxLines - Maximum number of lines (0 = unlimited)
     * @param {string} options.ellipsis - Ellipsis string (e.g., '...')
     * @param {number} options.lineHeight - Line height multiplier
     */
    constructor(options = {}) {
        const textAlign = options.textAlign ?? 'left';
        const textDirection = options.textDirection ?? 'ltr';
        const maxLines = options.maxLines ?? 0;
        const ellipsis = options.ellipsis ?? '';
        const lineHeight = options.lineHeight ?? 1.0;

        this._native = _paragraphBuilder_create(textAlign, textDirection, maxLines, ellipsis, lineHeight);
    }

    /**
     * Push a text style onto the style stack
     * @param {TextStyle|Object} style - Style to apply to subsequent text
     */
    pushStyle(style) {
        if (!this._native) return;
        const s = style instanceof TextStyle ? style : new TextStyle(style);
        _paragraphBuilder_pushStyle(
            this._native,
            s.fontFamily,
            s.fontSize,
            s.color,
            s.bold,
            s.italic,
            s.decoration,
            s.decorationColor,
            s.letterSpacing,
            s.wordSpacing,
            s.backgroundColor
        );
    }

    /**
     * Pop the top style from the stack
     */
    pop() {
        if (!this._native) return;
        _paragraphBuilder_pop(this._native);
    }

    /**
     * Add text with the current style
     * @param {string} text - Text to add
     */
    addText(text) {
        if (!this._native) return;
        _paragraphBuilder_addText(this._native, text);
    }

    /**
     * Build the paragraph (can be called multiple times)
     * @returns {Paragraph} The built paragraph
     */
    build() {
        if (!this._native) {
            throw new Error('ParagraphBuilder not initialized');
        }
        const native = _paragraphBuilder_build(this._native);
        if (!native) {
            throw new Error('Failed to build paragraph');
        }
        return new Paragraph(native);
    }

    /**
     * Reset the builder for reuse
     */
    reset() {
        if (!this._native) return;
        _paragraphBuilder_reset(this._native);
    }

    /**
     * Clean up native resources (no-op, GC handles cleanup)
     */
    dispose() {
    }

    /**
     * Register a custom font file for use with ParagraphBuilder
     * @param {string} path - Path to font file (relative to script or absolute)
     * @param {string} familyName - Family name to register the font under
     * @returns {boolean} True if font was registered successfully
     * @static
     */
    static registerFont(path, familyName) {
        return _font_register(path, familyName);
    }
}

)JS";

const char js_detail::inputScript[] = R"JS(// TextInput - text editing widget
class TextInput {
    /**
     * Create a new TextInput
     * @param {Object} options - Configuration options
     * @param {boolean} options.multiline - Allow multiple lines (default: false)
     * @param {string} options.fontFamily - Font family name
     * @param {number} options.fontSize - Font size in points (default: 16)
     * @param {number} options.width - Width in pixels (default: 200)
     * @param {string} options.placeholder - Placeholder text when empty
     */
    constructor(options = {}) {
        this._native = _textInput_create(options);
    }

    /** Get the current text content */
    get text() {
        if (!this._native) return '';
        return _textInput_getText(this._native);
    }

    /** Set the text content */
    set text(value) {
        if (!this._native) return;
        _textInput_setText(this._native, value);
    }

    /** Check if input is focused */
    get focused() {
        if (!this._native) return false;
        return _textInput_isFocused(this._native);
    }

    /** Set focus state */
    set focused(value) {
        if (!this._native) return;
        _textInput_setFocused(this._native, value);
    }

    /** Get width in pixels */
    get width() {
        if (!this._native) return 0;
        return _textInput_getWidth(this._native);
    }

    /** Get height in pixels */
    get height() {
        if (!this._native) return 0;
        return _textInput_getHeight(this._native);
    }

    /** Check if there's a text selection */
    hasSelection() {
        if (!this._native) return false;
        return _textInput_hasSelection(this._native);
    }

    /** Select all text */
    selectAll() {
        if (!this._native) return;
        _textInput_selectAll(this._native);
    }

    /**
     * Handle mouse down event
     * @param {number} x - X coordinate relative to input
     * @param {number} y - Y coordinate relative to input
     */
    onMouseDown(x, y) {
        if (!this._native) return false;
        return _textInput_onMouseDown(this._native, x, y);
    }

    /**
     * Handle mouse drag event
     * @param {number} x - X coordinate relative to input
     * @param {number} y - Y coordinate relative to input
     */
    onMouseDrag(x, y) {
        if (!this._native) return false;
        return _textInput_onMouseDrag(this._native, x, y);
    }

    /**
     * Handle mouse up event
     * @param {number} x - X coordinate relative to input
     * @param {number} y - Y coordinate relative to input
     */
    onMouseUp(x, y) {
        if (!this._native) return false;
        return _textInput_onMouseUp(this._native, x, y);
    }

    /**
     * Handle key down event
     * @param {string} key - Key name (e.g., 'Backspace', 'ArrowLeft')
     * @param {boolean} shift - Shift key pressed
     * @param {boolean} ctrl - Ctrl key pressed
     * @param {boolean} alt - Alt key pressed
     * @param {boolean} meta - Meta/Cmd key pressed
     */
    onKeyDown(key, shift = false, ctrl = false, alt = false, meta = false) {
        if (!this._native) return false;
        return _textInput_onKeyDown(this._native, key, shift, ctrl, alt, meta);
    }

    /**
     * Handle text input event (for printable characters)
     * @param {string} text - Text to insert
     */
    onTextInput(text) {
        if (!this._native) return false;
        return _textInput_onTextInput(this._native, text);
    }

    /**
     * Paint the text input at a position
     * @param {number} x - X position
     * @param {number} y - Y position
     */
    paint(x, y) {
        if (!this._native) return;
        _textInput_paint(this._native, x, y);
    }

    /** Clean up native resources - now a no-op, GC handles cleanup */
    dispose() {
        this._native = null;
    }
}

)JS";

const char js_detail::effectsScript[] = R"JS(// ═══════════════════════════════════════════════════════════════════════════════
// Post-Processing API - Apply visual effects to canvas output
// ═══════════════════════════════════════════════════════════════════════════════

/**
 * Post-processing singleton for applying visual effects
 * @example
 * // Add a CRT monitor effect
 * postprocess.addEffect('crt', {
 *     scanlineIntensity: 0.3,
 *     curvature: 0.02,
 *     chromaticAberration: 0.003
 * });
 *
 * // Add vignette
 * postprocess.addEffect('vignette', { intensity: 0.5 });
 *
 * // Toggle effect
 * postprocess.setEffectEnabled('vignette', false);
 *
 * // Disable all effects
 * postprocess.enabled = false;
 */
const postprocess = {
    _initialized: false,

    /**
     * Initialize post-processing pipeline (called automatically on first use)
     */
    _init() {
        if (!this._initialized && typeof _postprocess_init === 'function') {
            this._initialized = _postprocess_init();
        }
        return this._initialized;
    },

    /**
     * Get/set whether post-processing is enabled
     */
    get enabled() {
        if (typeof _postprocess_isEnabled === 'function') {
            return _postprocess_isEnabled();
        }
        return false;
    },
    set enabled(value) {
        this._init();
        if (typeof _postprocess_setEnabled === 'function') {
            _postprocess_setEnabled(value);
        }
    },

    /**
     * Add an effect by name with optional parameters
     * @param {string} name - Effect name: vignette, pixelate, chromatic, colorgrade, crt, filmgrain, bloom
     * @param {Object} [params] - Initial effect parameters
     * @returns {boolean} True if effect was added successfully
     *
     * Effect parameters:
     * - vignette: intensity (0-1), radius (0-1), softness (0-1)
     * - pixelate: pixelSize (e.g., 8)
     * - chromatic: amount (0-0.1), angle (radians)
     * - colorgrade: saturation, contrast, brightness (-1 to 1), gamma, temperature (-1 to 1)
     * - crt: scanlineIntensity, curvature, chromaticAberration, vignetteIntensity, flickerIntensity, noiseIntensity
     * - filmgrain: intensity (0-1), speed, colored (bool)
     * - bloom: threshold (0-1), intensity, blurPasses (int)
     */
    addEffect(name, params = {}) {
        if (typeof _postprocess_addEffect === 'function') {
            return _postprocess_addEffect(name, params);
        }
        return false;
    },

    /**
     * Remove an effect by name
     * @param {string} name - Effect name
     */
    removeEffect(name) {
        if (typeof _postprocess_removeEffect === 'function') {
            _postprocess_removeEffect(name);
        }
    },

    /**
     * Remove all effects
     */
    clearEffects() {
        if (typeof _postprocess_clearEffects === 'function') {
            _postprocess_clearEffects();
        }
    },

    /**
     * Set a parameter on an effect
     * @param {string} effectName - Name of the effect
     * @param {string} paramName - Parameter name
     * @param {number} value - Parameter value
     */
    setEffectParam(effectName, paramName, value) {
        if (typeof _postprocess_setEffectParam === 'function') {
            _postprocess_setEffectParam(effectName, paramName, value);
        }
    },

    /**
     * Enable or disable a specific effect
     * @param {string} effectName - Name of the effect
     * @param {boolean} enabled - Whether to enable or disable
     */
    setEffectEnabled(effectName, enabled) {
        if (typeof _postprocess_setEffectEnabled === 'function') {
            _postprocess_setEffectEnabled(effectName, enabled);
        }
    },

    /**
     * Check if a specific effect is enabled
     * @param {string} effectName - Name of the effect
     * @returns {boolean}
     */
    isEffectEnabled(effectName) {
        if (typeof _postprocess_isEffectEnabled === 'function') {
            return _postprocess_isEffectEnabled(effectName);
        }
        return false;
    },

    /**
     * Set animation time for animated effects (CRT flicker, film grain)
     * Typically called with the frame timestamp
     * @param {number} time - Time in seconds
     */
    setTime(time) {
        if (typeof _postprocess_setTime === 'function') {
            _postprocess_setTime(time);
        }
    },

    /**
     * Get list of available effect names
     * @returns {string[]}
     */
    getAvailableEffects() {
        if (typeof _postprocess_getAvailableEffects === 'function') {
            return _postprocess_getAvailableEffects();
        }
        return [];
    },

    /**
     * Get list of currently active effects
     * @returns {string[]}
     */
    getActiveEffects() {
        if (typeof _postprocess_getActiveEffects === 'function') {
            return _postprocess_getActiveEffects();
        }
        return [];
    },

    /**
     * Set the effective resolution for effects
     * Use this when the canvas area is smaller than the window (e.g., split view)
     * @param {number} width - Effective canvas width
     * @param {number} height - Effective canvas height
     */
    setResolution(width, height) {
        if (typeof _postprocess_setResolution === 'function') {
            _postprocess_setResolution(width, height);
        }
    }
};

)JS" R"JS(// Overlay canvas object - mirrors canvas but uses overlay width/height
const overlay = {
    get width() { return canvas.width; },
    get height() { return canvas.height; }
};

// OverlayRenderingContext2D - same API as ctx but renders after post-processing
class OverlayRenderingContext2D {
    constructor() {
        this._fillStyle = '#000000';
        this._strokeStyle = '#000000';
        this._lineWidth = 1;
        this._lineCap = 'butt';
        this._lineJoin = 'miter';
        this._font = '10px sans-serif';
        this._textAlign = 'start';
        this._textBaseline = 'alphabetic';
        this._globalAlpha = 1;
        this._globalCompositeOperation = 'source-over';
        this._shadowColor = 'transparent';
        this._shadowBlur = 0;
        this._shadowOffsetX = 0;
        this._shadowOffsetY = 0;
    }

    get canvas() { return overlay; }

    // State
    save() { _overlay_save(); }
    restore() { _overlay_restore(); }

    // Transform
    scale(x, y) { _overlay_scale(x, y); }
    rotate(angle) { _overlay_rotate(angle); }
    translate(x, y) { _overlay_translate(x, y); }
    resetTransform() { _overlay_resetTransform(); }

    // Rectangles
    clearRect(x, y, w, h) { _overlay_clearRect(x, y, w, h); }
    fillRect(x, y, w, h) { _overlay_fillRect(x, y, w, h); }
    strokeRect(x, y, w, h) { _overlay_strokeRect(x, y, w, h); }

    // Path
    beginPath() { _overlay_beginPath(); }
    closePath() { _overlay_closePath(); }
    moveTo(x, y) { _overlay_moveTo(x, y); }
    lineTo(x, y) { _overlay_lineTo(x, y); }
    arc(x, y, radius, startAngle, endAngle, ccw = false) {
        _overlay_arc(x, y, radius, startAngle, endAngle, ccw);
    }
    rect(x, y, w, h) { _overlay_rect(x, y, w, h); }
    roundRect(x, y, w, h, radii) { _overlay_roundRect(x, y, w, h, radii); }

    // Fill/stroke
    fill() { _overlay_fill(); }
    stroke() { _overlay_stroke(); }

    // Text
    fillText(text, x, y, maxWidth) { _overlay_fillText(text, x, y); }
    strokeText(text, x, y, maxWidth) { _overlay_strokeText(text, x, y); }
    measureText(text) { return _overlay_measureText(text); }

    // Style properties
    get fillStyle() { return this._fillStyle; }
    set fillStyle(v) { this._fillStyle = v; _overlay_setFillStyle(v); }

    get strokeStyle() { return this._strokeStyle; }
    set strokeStyle(v) { this._strokeStyle = v; _overlay_setStrokeStyle(v); }

    get lineWidth() { return this._lineWidth; }
    set lineWidth(v) { this._lineWidth = v; _overlay_setLineWidth(v); }

    get lineCap() { return this._lineCap; }
    set lineCap(v) { this._lineCap = v; _overlay_setLineCap(v); }

    get lineJoin() { return this._lineJoin; }
    set lineJoin(v) { this._lineJoin = v; _overlay_setLineJoin(v); }

    get font() { return this._font; }
    set font(v) { this._font = v; _overlay_setFont(v); }

    get textAlign() { return this._textAlign; }
    set textAlign(v) { this._textAlign = v; _overlay_setTextAlign(v); }

    get textBaseline() { return this._textBaseline; }
    set textBaseline(v) { this._textBaseline = v; _overlay_setTextBaseline(v); }

    get globalAlpha() { return this._globalAlpha; }
    set globalAlpha(v) { this._globalAlpha = v; _overlay_setGlobalAlpha(v); }

    get globalCompositeOperation() { return this._globalCompositeOperation; }
    set globalCompositeOperation(v) { this._globalCompositeOperation = v; _overlay_setGlobalCompositeOperation(v); }

    get shadowColor() { return this._shadowColor; }
    set shadowColor(v) { this._shadowColor = v; _overlay_setShadowColor(v); }

    get shadowBlur() { return this._shadowBlur; }
    set shadowBlur(v) { this._shadowBlur = v; _overlay_setShadowBlur(v); }

    get shadowOffsetX() { return this._shadowOffsetX; }
    set shadowOffsetX(v) { this._shadowOffsetX = v; _overlay_setShadowOffsetX(v); }

    get shadowOffsetY() { return this._shadowOffsetY; }
    set shadowOffsetY(v) { this._shadowOffsetY = v; _overlay_setShadowOffsetY(v); }
}

// Global overlay context instance
let overlayCtx = new OverlayRenderingContext2D();

// Overlay render callback storage
var _overlayRenderCallback = null;

/**
 * Set a callback function to be called for overlay rendering (after post-processing)
 * Use this for HUD elements that should NOT be affected by CRT/bloom effects
 * @param {Function} callback - Function to call, receives no arguments
 * @example
 * setOverlayRender(function() {
 *     overlayCtx.font = '24px monospace';
 *     overlayCtx.fillStyle = '#fff';
 *     overlayCtx.fillText('SCORE: ' + score, 20, 40);
 * });
 */
function setOverlayRender(callback) {
    _overlayRenderCallback = callback;
}

// Internal function called by C++ to invoke overlay render callback
globalThis._jsOverlayRender = function() {
    if (_overlayRenderCallback) {
        _overlayRenderCallback();
    }
};

// ImGui bindings - expose Dear ImGui widgets to JavaScript
const imgui = {
    // Window management
    begin(name, flags = 0) { return _imgui_begin(name, flags); },
    end() { _imgui_end(); },

    // Text
    text(str) { _imgui_text(String(str)); },
    textColored(rgba, str) { _imgui_textColored(rgba[0], rgba[1], rgba[2], rgba[3] || 1, String(str)); },
    textDisabled(str) { _imgui_textDisabled(String(str)); },

    // Buttons
    button(label, width = 0, height = 0) { return _imgui_button(label, width, height); },
    smallButton(label) { return _imgui_smallButton(label); },

    // Checkbox
    checkbox(label, value) { return _imgui_checkbox(label, value); },

    // Sliders
    sliderFloat(label, value, min, max) { return _imgui_sliderFloat(label, value, min, max); },
    sliderInt(label, value, min, max) { return _imgui_sliderInt(label, value, min, max); },

    // Input
    inputText(label, value, maxLen = 256) { return _imgui_inputText(label, value, maxLen); },

    // Combo box
    combo(label, index, items) { return _imgui_combo(label, index, items); },

    // Color picker
    colorEdit3(label, rgb) { return _imgui_colorEdit3(label, rgb[0], rgb[1], rgb[2]); },
    colorEdit4(label, rgba) { return _imgui_colorEdit4(label, rgba[0], rgba[1], rgba[2], rgba[3] || 1); },

    // Progress bar
    progressBar(fraction, width = -1, height = 0, overlay = '') {
        _imgui_progressBar(fraction, width, height, overlay);
    },

    // Layout
    separator() { _imgui_separator(); },
    sameLine(offset = 0, spacing = -1) { _imgui_sameLine(offset, spacing); },
    spacing() { _imgui_spacing(); },
    newLine() { _imgui_newLine(); },
    indent(width = 0) { _imgui_indent(width); },
    unindent(width = 0) { _imgui_unindent(width); },

    // Tree nodes
    treeNode(label) { return _imgui_treeNode(label); },
    treePop() { _imgui_treePop(); },
    collapsingHeader(label, flags = 0) { return _imgui_collapsingHeader(label, flags); },

    // Window utilities
    setNextWindowPos(x, y, cond = 0) { _imgui_setNextWindowPos(x, y, cond); },
    setNextWindowSize(w, h, cond = 0) { _imgui_setNextWindowSize(w, h, cond); },

    // State queries
    isItemHovered() { return _imgui_isItemHovered(); },
    isItemClicked(button = 0) { return _imgui_isItemClicked(button); },
    isItemActive() { return _imgui_isItemActive(); },

    // Tooltip
    beginTooltip() { return _imgui_beginTooltip(); },
    endTooltip() { _imgui_endTooltip(); },
    setTooltip(text) { _imgui_setTooltip(String(text)); },

    // Condition constants
    Cond: {
        None: 0,
        Always: 1,
        Once: 2,
        FirstUseEver: 4,
        Appearing: 8
    },

    // Window flags
    WindowFlags: {
        None: 0,
        NoTitleBar: 1,
        NoResize: 2,
        NoMove: 4,
        NoScrollbar: 8,
        NoScrollWithMouse: 16,
        NoCollapse: 32,
        AlwaysAutoResize: 64,
        NoBackground: 128,
        NoSavedSettings: 256,
        NoMouseInputs: 512,
        MenuBar: 1024,
        HorizontalScrollbar: 2048,
        NoFocusOnAppearing: 4096,
        NoBringToFrontOnFocus: 8192,
        AlwaysVerticalScrollbar: 16384,
        AlwaysHorizontalScrollbar: 32768,
        NoNavInputs: 65536,
        NoNavFocus: 131072,
        UnsavedDocument: 262144,
        NoNav: 196608,
        NoDecoration: 43,
        NoInputs: 197120
    }
};

// ImGui render callback storage
var _imguiRenderCallback = null;

/**
 * Set a callback function to be called for ImGui rendering
 * @param {Function} callback - Function to call, receives no arguments
 * @example
 * setImGuiRender(function() {
 *     if (imgui.begin('Settings')) {
 *         volume = imgui.sliderFloat('Volume', volume, 0, 1);
 *     }
 *     imgui.end();
 * });
 */
function setImGuiRender(callback) {
    _imguiRenderCallback = callback;
}

// Internal function called by C++ to invoke ImGui render callback
globalThis._jsImGuiRender = function() {
    _mgfxDrawParams();
    if (_imguiRenderCallback) {
        _imguiRenderCallback();
    }
};
)JS";

void JsContext::setCurrentCanvas(Canvas2D* canvas)
{
    impl_->currentCanvas = canvas;
}

Canvas2D* JsContext::currentCanvas() const
{
    return impl_->currentCanvas;
}

// ─────────────────────────────────────────────────────────────────────────────
// Overlay Canvas
// ─────────────────────────────────────────────────────────────────────────────

void JsContext::setOverlayCanvas(Canvas2D* canvas)
{
    impl_->overlayCanvas = canvas;
}

Canvas2D* JsContext::overlayCanvas() const
{
    return impl_->overlayCanvas;
}

void JsContext::callOverlayRender()
{
    try {
        impl_->evalCallback("_jsOverlayRender()");
    } catch (const std::exception& e) {
        impl_->reportError(e.what());
    }
}

void JsContext::callImGuiRender()
{
    try {
        impl_->evalCallback("_jsImGuiRender()");
    } catch (const std::exception& e) {
        impl_->reportError(e.what());
    }
}

// ─────────────────────────────────────────────────────────────────────────────
// Widget System JS Bindings
// ─────────────────────────────────────────────────────────────────────────────

namespace {
    // Map of widget IDs to widget pointers (for JS access)
    std::map<int, Widget*> gWidgetRegistry;
    int gNextWidgetId = 1;
    WidgetContext* gCurrentWidgetContext = nullptr;

    // For onValueChange callbacks
    std::map<int, std::string> gWidgetCallbacks;  // Widget ID -> JS callback function name
    JsContext* gCurrentJsContext = nullptr;

    int registerWidget(Widget* widget) {
        int id = gNextWidgetId++;
        gWidgetRegistry[id] = widget;
        return id;
    }

    Widget* getWidgetById(int id) {
        auto it = gWidgetRegistry.find(id);
        return (it != gWidgetRegistry.end()) ? it->second : nullptr;
    }
}

void registerWidgetBindings(JsContext& js, WidgetContext& widgetCtx)
{
    gCurrentWidgetContext = &widgetCtx;
    gCurrentJsContext = &js;
    auto& ctx = *js.impl_->jsContext;

    // Helper to get widget ID from JS argument (handles both int and float)
    // JavaScript numbers are always floats, so we need to accept both types
    auto getWidgetIdArg = [](const jsengine::Value& arg) -> int {
        return static_cast<int>(arg.toNumber());
    };

    // Rect creation helper
    registerFunc(ctx, "_mgfx_rect", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (args.size() < 4) return c.undefined();
        float x = static_cast<float>(args[0].toNumber());
        float y = static_cast<float>(args[1].toNumber());
        float w = static_cast<float>(args[2].toNumber());
        float h = static_cast<float>(args[3].toNumber());

        auto result = c.object();
        result.setProperty("left", c.number(x));
        result.setProperty("top", c.number(y));
        result.setProperty("right", c.number(x + w));
        result.setProperty("bottom", c.number(y + h));
        return result;
    });

    // Widget property accessors
    registerFunc(ctx, "_widget_getBounds", [getWidgetIdArg](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (args.empty()) return c.undefined();
        int id = getWidgetIdArg(args[0]);
        Widget* widget = (id >= 0) ? getWidgetById(id) : nullptr;
        if (!widget) return c.undefined();

        const Rect& r = widget->bounds();
        auto result = c.object();
        result.setProperty("left", c.number(r.left));
        result.setProperty("top", c.number(r.top));
        result.setProperty("right", c.number(r.right));
        result.setProperty("bottom", c.number(r.bottom));
        result.setProperty("width", c.number(r.width()));
        result.setProperty("height", c.number(r.height()));
        return result;
    });

    registerFunc(ctx, "_widget_setBounds", [getWidgetIdArg](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (args.size() < 5) return c.undefined();
        int id = getWidgetIdArg(args[0]);
        Widget* widget = (id >= 0) ? getWidgetById(id) : nullptr;
        if (!widget) return c.undefined();

        float x = static_cast<float>(args[1].toNumber());
        float y = static_cast<float>(args[2].toNumber());
        float w = static_cast<float>(args[3].toNumber());
        float h = static_cast<float>(args[4].toNumber());
        widget->setBounds(Rect(x, y, x + w, y + h));
        return c.undefined();
    });

    registerFunc(ctx, "_widget_getTag", [getWidgetIdArg](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (args.empty()) return c.number(-1);
        int id = getWidgetIdArg(args[0]);
        Widget* widget = (id >= 0) ? getWidgetById(id) : nullptr;
        if (!widget) return c.number(-1);
        return c.number(static_cast<int>(widget->tag()));
    });

    registerFunc(ctx, "_widget_setTag", [getWidgetIdArg](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (args.size() < 2) return c.undefined();
        int id = getWidgetIdArg(args[0]);
        int tag = getWidgetIdArg(args[1]);  // Tag is also a number
        Widget* widget = (id >= 0) ? getWidgetById(id) : nullptr;
        if (widget) widget->setTag(tag);
        return c.undefined();
    });

    registerFunc(ctx, "_widget_getName", [getWidgetIdArg](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (args.empty()) return c.string("");
        int id = getWidgetIdArg(args[0]);
        Widget* widget = (id >= 0) ? getWidgetById(id) : nullptr;
        if (!widget) return c.string("");
        return c.string(std::string(widget->name()));
    });

    registerFunc(ctx, "_widget_setName", [getWidgetIdArg](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (args.size() < 2 || !args[1].isString()) return c.undefined();
        int id = getWidgetIdArg(args[0]);
        Widget* widget = (id >= 0) ? getWidgetById(id) : nullptr;
        if (widget) widget->setName(args[1].toString());
        return c.undefined();
    });

    registerFunc(ctx, "_widget_isHidden", [getWidgetIdArg](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (args.empty()) return c.boolean(false);
        int id = getWidgetIdArg(args[0]);
        Widget* widget = (id >= 0) ? getWidgetById(id) : nullptr;
        return c.boolean(widget ? widget->isHidden() : false);
    });

    registerFunc(ctx, "_widget_setHidden", [getWidgetIdArg](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (args.size() < 2) return c.undefined();
        int id = getWidgetIdArg(args[0]);
        Widget* widget = (id >= 0) ? getWidgetById(id) : nullptr;
        if (widget) widget->setHidden(args[1].toBoolean());
        return c.undefined();
    });

    registerFunc(ctx, "_widget_isDisabled", [getWidgetIdArg](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (args.empty()) return c.boolean(false);
        int id = getWidgetIdArg(args[0]);
        Widget* widget = (id >= 0) ? getWidgetById(id) : nullptr;
        return c.boolean(widget ? widget->isDisabled() : false);
    });

    registerFunc(ctx, "_widget_setDisabled", [getWidgetIdArg](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (args.size() < 2) return c.undefined();
        int id = getWidgetIdArg(args[0]);
        Widget* widget = (id >= 0) ? getWidgetById(id) : nullptr;
        if (widget) widget->setDisabled(args[1].toBoolean());
        return c.undefined();
    });

    registerFunc(ctx, "_widget_setDirty", [getWidgetIdArg](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (args.empty()) return c.undefined();
        int id = getWidgetIdArg(args[0]);
        Widget* widget = (id >= 0) ? getWidgetById(id) : nullptr;
        if (widget) widget->setDirty();
        return c.undefined();
    });

    // Parameter widget value access
    registerFunc(ctx, "_widget_getValue", [getWidgetIdArg](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (args.empty()) return c.number(0.0);
        int id = getWidgetIdArg(args[0]);
        if (id < 0) return c.number(0.0);
        Widget* widget = getWidgetById(id);
        auto* paramWidget = dynamic_cast<ParameterWidget*>(widget);
        if (!paramWidget) return c.number(0.0);
        return c.number(paramWidget->value());
    });

    registerFunc(ctx, "_widget_setValue", [getWidgetIdArg](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (args.size() < 2) return c.undefined();
        int id = getWidgetIdArg(args[0]);
        if (id < 0) return c.undefined();
        Widget* widget = getWidgetById(id);
        auto* paramWidget = dynamic_cast<ParameterWidget*>(widget);
        if (paramWidget) paramWidget->setValue(args[1].toNumber());
        return c.undefined();
    });

    registerFunc(ctx, "_widget_getParamIndex", [getWidgetIdArg](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (args.empty()) return c.number(-1);
        int id = getWidgetIdArg(args[0]);
        Widget* widget = (id >= 0) ? getWidgetById(id) : nullptr;
        auto* paramWidget = dynamic_cast<ParameterWidget*>(widget);
        if (!paramWidget) return c.number(-1);
        return c.number(paramWidget->paramIndex());
    });

    // Style getter - returns object with fgColor, bgColor, frameColor, roundness
    registerFunc(ctx, "_widget_getStyle", [getWidgetIdArg](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (args.empty()) return c.undefined();
        int id = getWidgetIdArg(args[0]);
        Widget* widget = (id >= 0) ? getWidgetById(id) : nullptr;
        if (!widget) return c.undefined();

        auto result = c.object();

        if (auto* knob = dynamic_cast<VectorMixin<KnobBase>*>(widget)) {
            const auto& s = knob->style();
            result.setProperty("fgColor", c.number(static_cast<double>(s.fgColor)));
            result.setProperty("bgColor", c.number(static_cast<double>(s.bgColor)));
            result.setProperty("frameColor", c.number(static_cast<double>(s.frameColor)));
            result.setProperty("roundness", c.number(s.roundness));
        } else if (auto* slider = dynamic_cast<VectorSlider*>(widget)) {
            const auto& s = slider->style();
            result.setProperty("fgColor", c.number(static_cast<double>(s.fgColor)));
            result.setProperty("bgColor", c.number(static_cast<double>(s.bgColor)));
            result.setProperty("frameColor", c.number(static_cast<double>(s.frameColor)));
            result.setProperty("roundness", c.number(s.roundness));
        } else if (auto* button = dynamic_cast<VectorButton*>(widget)) {
            const auto& s = button->style();
            result.setProperty("fgColor", c.number(static_cast<double>(s.fgColor)));
            result.setProperty("bgColor", c.number(static_cast<double>(s.bgColor)));
            result.setProperty("frameColor", c.number(static_cast<double>(s.frameColor)));
            result.setProperty("roundness", c.number(s.roundness));
        } else if (auto* sw = dynamic_cast<VectorSwitch*>(widget)) {
            const auto& s = sw->style();
            result.setProperty("fgColor", c.number(static_cast<double>(s.fgColor)));
            result.setProperty("bgColor", c.number(static_cast<double>(s.bgColor)));
            result.setProperty("frameColor", c.number(static_cast<double>(s.frameColor)));
            result.setProperty("roundness", c.number(s.roundness));
        } else if (auto* scope = dynamic_cast<VectorScope*>(widget)) {
            const auto& s = scope->style();
            result.setProperty("fgColor", c.number(static_cast<double>(s.fgColor)));
            result.setProperty("bgColor", c.number(static_cast<double>(s.bgColor)));
            result.setProperty("frameColor", c.number(static_cast<double>(s.frameColor)));
            result.setProperty("roundness", c.number(s.roundness));
        } else if (auto* spectrum = dynamic_cast<VectorSpectrum*>(widget)) {
            const auto& s = spectrum->style();
            result.setProperty("fgColor", c.number(static_cast<double>(s.fgColor)));
            result.setProperty("bgColor", c.number(static_cast<double>(s.bgColor)));
            result.setProperty("frameColor", c.number(static_cast<double>(s.frameColor)));
            result.setProperty("roundness", c.number(s.roundness));
        } else if (auto* ledMeter = dynamic_cast<VectorLEDMeter*>(widget)) {
            const auto& s = ledMeter->style();
            result.setProperty("fgColor", c.number(static_cast<double>(s.fgColor)));
            result.setProperty("bgColor", c.number(static_cast<double>(s.bgColor)));
            result.setProperty("frameColor", c.number(static_cast<double>(s.frameColor)));
            result.setProperty("roundness", c.number(s.roundness));
        } else if (auto* display = dynamic_cast<VectorDisplay*>(widget)) {
            const auto& s = display->style();
            result.setProperty("fgColor", c.number(static_cast<double>(s.fgColor)));
            result.setProperty("bgColor", c.number(static_cast<double>(s.bgColor)));
            result.setProperty("frameColor", c.number(static_cast<double>(s.frameColor)));
            result.setProperty("roundness", c.number(s.roundness));
        }

        return result;
    });

    // Style setter - accepts object with fgColor, bgColor, frameColor, roundness
    registerFunc(ctx, "_widget_setStyle", [getWidgetIdArg](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (args.size() < 2 || !args[1].isObject()) return c.undefined();
        int id = getWidgetIdArg(args[0]);
        Widget* widget = (id >= 0) ? getWidgetById(id) : nullptr;
        if (!widget) return c.undefined();

        auto styleObj = args[1];
        VectorStyle style;

        // Read existing style first to preserve unset properties
        if (auto* knob = dynamic_cast<VectorMixin<KnobBase>*>(widget)) {
            style = knob->style();
        } else if (auto* slider = dynamic_cast<VectorSlider*>(widget)) {
            style = slider->style();
        } else if (auto* button = dynamic_cast<VectorButton*>(widget)) {
            style = button->style();
        } else if (auto* sw = dynamic_cast<VectorSwitch*>(widget)) {
            style = sw->style();
        } else if (auto* scope = dynamic_cast<VectorScope*>(widget)) {
            style = scope->style();
        } else if (auto* spectrum = dynamic_cast<VectorSpectrum*>(widget)) {
            style = spectrum->style();
        } else if (auto* ledMeter = dynamic_cast<VectorLEDMeter*>(widget)) {
            style = ledMeter->style();
        } else if (auto* display = dynamic_cast<VectorDisplay*>(widget)) {
            style = display->style();
        }

        // Helper to get uint32 color from JS value
        auto getColorValue = [](const jsengine::Value& v) -> uint32_t {
            return static_cast<uint32_t>(v.toNumber());
        };

        // Update with provided values
        if (styleObj.hasProperty("fgColor")) {
            style.fgColor = getColorValue(styleObj.getProperty("fgColor"));
        }
        if (styleObj.hasProperty("bgColor")) {
            style.bgColor = getColorValue(styleObj.getProperty("bgColor"));
        }
        if (styleObj.hasProperty("frameColor")) {
            style.frameColor = getColorValue(styleObj.getProperty("frameColor"));
        }
        if (styleObj.hasProperty("roundness")) {
            style.roundness = static_cast<float>(styleObj.getProperty("roundness").toNumber());
        }

        // Apply to widget
        if (auto* knob = dynamic_cast<VectorMixin<KnobBase>*>(widget)) {
            knob->setStyle(style);
        } else if (auto* slider = dynamic_cast<VectorSlider*>(widget)) {
            slider->setStyle(style);
        } else if (auto* button = dynamic_cast<VectorButton*>(widget)) {
            button->setStyle(style);
        } else if (auto* sw = dynamic_cast<VectorSwitch*>(widget)) {
            sw->setStyle(style);
        } else if (auto* scope = dynamic_cast<VectorScope*>(widget)) {
            scope->setStyle(style);
        } else if (auto* spectrum = dynamic_cast<VectorSpectrum*>(widget)) {
            spectrum->setStyle(style);
        } else if (auto* ledMeter = dynamic_cast<VectorLEDMeter*>(widget)) {
            ledMeter->setStyle(style);
        } else if (auto* display = dynamic_cast<VectorDisplay*>(widget)) {
            display->setStyle(style);
        }

        return c.undefined();
    });

    // Callback registration for onValueChange
    registerFunc(ctx, "_widget_setOnValueChange", [getWidgetIdArg](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (args.size() < 2) return c.undefined();
        int widgetId = getWidgetIdArg(args[0]);
        if (widgetId < 0) return c.undefined();

        if (args[1].isString()) {
            gWidgetCallbacks[widgetId] = args[1].toString();
        } else {
            gWidgetCallbacks.erase(widgetId);
        }
        return c.undefined();
    });

    // Widget creation
    registerFunc(ctx, "_widget_createVectorKnob", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (!gCurrentWidgetContext || args.size() < 4) return c.number(-1);

        float x = static_cast<float>(args[0].toNumber());
        float y = static_cast<float>(args[1].toNumber());
        float w = static_cast<float>(args[2].toNumber());
        float h = static_cast<float>(args[3].toNumber());
        int paramIdx = args.size() > 4 ? static_cast<int>(args[4].toNumber()) : ParameterWidget::kNoParameter;

        Container* root = gCurrentWidgetContext->root();
        auto bounds = Rect::xywh(x,y,w,h);
        KnobBase* knob;
        if (args.size() > 5) {
            auto design = KnobDesign::fromJSON(args[5].toString());
            if (!design) return c.string(design.error);
            auto* morphology = root->createChild<MorphologyKnob>(bounds, paramIdx);
            design->apply(*morphology);
            knob = morphology;
        } else {
            knob = root->createChild<VectorKnob>(bounds, paramIdx);
        }
        int widgetId = registerWidget(knob);

        // Set up action callback to invoke JS callback
        knob->setActionFunc([widgetId](Widget* w) {
            auto it = gWidgetCallbacks.find(widgetId);
            if (it != gWidgetCallbacks.end() && gCurrentJsContext) {
                auto* paramWidget = dynamic_cast<ParameterWidget*>(w);
                double value = paramWidget ? paramWidget->value() : 0.0;
                std::string code = it->second + "(" + std::to_string(widgetId) + "," + std::to_string(value) + ")";
                gCurrentJsContext->run(code);
            }
        });

        return c.number(widgetId);
    });

    registerFunc(ctx, "_widget_setKnobDesign", [getWidgetIdArg](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (args.size() < 2) return c.string("Expected a knob and a design");
        auto* knob = dynamic_cast<MorphologyKnob*>(getWidgetById(getWidgetIdArg(args[0])));
        if (!knob) return c.string("Unknown morphology knob");
        auto design = KnobDesign::fromJSON(args[1].toString());
        if (!design) return c.string(design.error);
        design->apply(*knob);
        return c.undefined();
    });

#ifdef MGFX_HAS_SVG
    registerFunc(ctx, "_widget_createSVGKnob", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (!gCurrentWidgetContext || args.size() < 6) return c.number(-1);

        float x = static_cast<float>(args[0].toNumber());
        float y = static_cast<float>(args[1].toNumber());
        float w = static_cast<float>(args[2].toNumber());
        float h = static_cast<float>(args[3].toNumber());
        int paramIdx = static_cast<int>(args[4].toNumber());

        auto* doc = args[5].getPrivateData<SVGDocument>();
        if (!doc) return c.number(-1);

        Container* root = gCurrentWidgetContext->root();
        auto* knob = root->createChild<SVGKnob>(Rect(x, y, x + w, y + h), paramIdx);
        knob->setSVG(std::shared_ptr<SVGDocument>(doc, [](SVGDocument*){}));

        if (args.size() > 6) knob->setRotationRange(static_cast<float>(args[6].toNumber()));
        if (args.size() > 7) knob->setStartAngle(static_cast<float>(args[7].toNumber()));

        int widgetId = registerWidget(knob);

        knob->setActionFunc([widgetId](Widget* w) {
            auto it = gWidgetCallbacks.find(widgetId);
            if (it != gWidgetCallbacks.end() && gCurrentJsContext) {
                auto* paramWidget = dynamic_cast<ParameterWidget*>(w);
                double value = paramWidget ? paramWidget->value() : 0.0;
                std::string code = it->second + "(" + std::to_string(widgetId) + "," + std::to_string(value) + ")";
                gCurrentJsContext->run(code);
            }
        });

        return c.number(widgetId);
    });

    registerFunc(ctx, "_widget_svgKnobSetRotationRange", [getWidgetIdArg](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (args.size() < 2) return c.undefined();
        int widgetId = getWidgetIdArg(args[0]);
        if (widgetId < 0) return c.undefined();
        auto* knob = dynamic_cast<SVGKnob*>(getWidgetById(widgetId));
        if (knob) knob->setRotationRange(static_cast<float>(args[1].toNumber()));
        return c.undefined();
    });

    registerFunc(ctx, "_widget_svgKnobSetStartAngle", [getWidgetIdArg](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (args.size() < 2) return c.undefined();
        int widgetId = getWidgetIdArg(args[0]);
        if (widgetId < 0) return c.undefined();
        auto* knob = dynamic_cast<SVGKnob*>(getWidgetById(widgetId));
        if (knob) knob->setStartAngle(static_cast<float>(args[1].toNumber()));
        return c.undefined();
    });
#endif // MGFX_HAS_SVG

    registerFunc(ctx, "_widget_createVectorSlider", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (!gCurrentWidgetContext || args.size() < 4) return c.number(-1);

        float x = static_cast<float>(args[0].toNumber());
        float y = static_cast<float>(args[1].toNumber());
        float w = static_cast<float>(args[2].toNumber());
        float h = static_cast<float>(args[3].toNumber());
        int paramIdx = args.size() > 4 ? static_cast<int>(args[4].toNumber()) : ParameterWidget::kNoParameter;

        Container* root = gCurrentWidgetContext->root();
        auto* slider = root->createChild<VectorSlider>(Rect(x, y, x + w, y + h), paramIdx);
        int widgetId = registerWidget(slider);

        slider->setActionFunc([widgetId](Widget* w) {
            auto it = gWidgetCallbacks.find(widgetId);
            if (it != gWidgetCallbacks.end() && gCurrentJsContext) {
                auto* paramWidget = dynamic_cast<ParameterWidget*>(w);
                double value = paramWidget ? paramWidget->value() : 0.0;
                std::string code = it->second + "(" + std::to_string(widgetId) + "," + std::to_string(value) + ")";
                gCurrentJsContext->run(code);
            }
        });

        return c.number(widgetId);
    });

    registerFunc(ctx, "_widget_createVectorButton", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (!gCurrentWidgetContext || args.size() < 4) return c.number(-1);

        float x = static_cast<float>(args[0].toNumber());
        float y = static_cast<float>(args[1].toNumber());
        float w = static_cast<float>(args[2].toNumber());
        float h = static_cast<float>(args[3].toNumber());
        std::string label;
        if (args.size() > 4 && args[4].isString())
            label = args[4].toString();

        Container* root = gCurrentWidgetContext->root();
        auto* button = root->createChild<VectorButton>(Rect(x, y, x + w, y + h), label);
        int widgetId = registerWidget(button);

        button->setActionFunc([widgetId](Widget*) {
            auto it = gWidgetCallbacks.find(widgetId);
            if (it != gWidgetCallbacks.end() && gCurrentJsContext) {
                std::string code = it->second + "(" + std::to_string(widgetId) + ",1)";
                gCurrentJsContext->run(code);
            }
        });

        return c.number(widgetId);
    });

    registerFunc(ctx, "_widget_createVectorSwitch", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (!gCurrentWidgetContext || args.size() < 4) return c.number(-1);

        float x = static_cast<float>(args[0].toNumber());
        float y = static_cast<float>(args[1].toNumber());
        float w = static_cast<float>(args[2].toNumber());
        float h = static_cast<float>(args[3].toNumber());
        int paramIdx = args.size() > 4 ? static_cast<int>(args[4].toNumber()) : ParameterWidget::kNoParameter;
        int numStates = args.size() > 5 ? static_cast<int>(args[5].toNumber()) : 2;

        Container* root = gCurrentWidgetContext->root();
        auto* sw = root->createChild<VectorSwitch>(Rect(x, y, x + w, y + h), paramIdx, numStates);
        int widgetId = registerWidget(sw);

        sw->setActionFunc([widgetId](Widget* w) {
            auto it = gWidgetCallbacks.find(widgetId);
            if (it != gWidgetCallbacks.end() && gCurrentJsContext) {
                auto* paramWidget = dynamic_cast<ParameterWidget*>(w);
                double value = paramWidget ? paramWidget->value() : 0.0;
                std::string code = it->second + "(" + std::to_string(widgetId) + "," + std::to_string(value) + ")";
                gCurrentJsContext->run(code);
            }
        });

        return c.number(widgetId);
    });

    // ─────────────────────────────────────────────────────────────────────────
    // Meter / Visualization Widget Creation
    // ─────────────────────────────────────────────────────────────────────────

    registerFunc(ctx, "_widget_createVectorScope", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (!gCurrentWidgetContext || args.size() < 4) return c.number(-1);
        float x = static_cast<float>(args[0].toNumber());
        float y = static_cast<float>(args[1].toNumber());
        float w = static_cast<float>(args[2].toNumber());
        float h = static_cast<float>(args[3].toNumber());
        size_t bufferSize = args.size() > 4 ? static_cast<size_t>(args[4].toNumber()) : 1024;
        Container* root = gCurrentWidgetContext->root();
        auto* scope = root->createChild<VectorScope>(Rect(x, y, x + w, y + h), bufferSize);
        return c.number(registerWidget(scope));
    });

    registerFunc(ctx, "_widget_createVectorSpectrum", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (!gCurrentWidgetContext || args.size() < 4) return c.number(-1);
        float x = static_cast<float>(args[0].toNumber());
        float y = static_cast<float>(args[1].toNumber());
        float w = static_cast<float>(args[2].toNumber());
        float h = static_cast<float>(args[3].toNumber());
        size_t numBins = args.size() > 4 ? static_cast<size_t>(args[4].toNumber()) : 256;
        Container* root = gCurrentWidgetContext->root();
        auto* spectrum = root->createChild<VectorSpectrum>(Rect(x, y, x + w, y + h), numBins);
        return c.number(registerWidget(spectrum));
    });

    registerFunc(ctx, "_widget_createVectorLEDMeter", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (!gCurrentWidgetContext || args.size() < 4) return c.number(-1);
        float x = static_cast<float>(args[0].toNumber());
        float y = static_cast<float>(args[1].toNumber());
        float w = static_cast<float>(args[2].toNumber());
        float h = static_cast<float>(args[3].toNumber());
        int numSegments = args.size() > 4 ? static_cast<int>(args[4].toNumber()) : 12;
        Container* root = gCurrentWidgetContext->root();
        auto* meter = root->createChild<VectorLEDMeter>(Rect(x, y, x + w, y + h), numSegments);
        return c.number(registerWidget(meter));
    });

    registerFunc(ctx, "_widget_createVectorDisplay", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (!gCurrentWidgetContext || args.size() < 4) return c.number(-1);
        float x = static_cast<float>(args[0].toNumber());
        float y = static_cast<float>(args[1].toNumber());
        float w = static_cast<float>(args[2].toNumber());
        float h = static_cast<float>(args[3].toNumber());
        size_t historySize = args.size() > 4 ? static_cast<size_t>(args[4].toNumber()) : 256;
        Container* root = gCurrentWidgetContext->root();
        auto* display = root->createChild<VectorDisplay>(Rect(x, y, x + w, y + h), historySize);
        return c.number(registerWidget(display));
    });

    // ─────────────────────────────────────────────────────────────────────────
    // Meter / Visualization Data Feeding
    // ─────────────────────────────────────────────────────────────────────────

    registerFunc(ctx, "_widget_scopePushSamples", [getWidgetIdArg](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (args.size() < 2) return c.undefined();
        int id = getWidgetIdArg(args[0]);
        Widget* widget = (id >= 0) ? getWidgetById(id) : nullptr;
        auto* scope = dynamic_cast<VectorScope*>(widget);
        if (!scope) return c.undefined();
        size_t byteSize = 0;
        void* data = args[1].getArrayBufferData(&byteSize);
        if (data && byteSize > 0) {
            scope->pushSamples(static_cast<const float*>(data), byteSize / sizeof(float));
        }
        return c.undefined();
    });

    registerFunc(ctx, "_widget_scopePushSamplesStereo", [getWidgetIdArg](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (args.size() < 3) return c.undefined();
        int id = getWidgetIdArg(args[0]);
        Widget* widget = (id >= 0) ? getWidgetById(id) : nullptr;
        auto* scope = dynamic_cast<VectorScope*>(widget);
        if (!scope) return c.undefined();
        size_t leftSize = 0, rightSize = 0;
        void* leftData = args[1].getArrayBufferData(&leftSize);
        void* rightData = args[2].getArrayBufferData(&rightSize);
        if (leftData && rightData && leftSize > 0 && rightSize > 0) {
            size_t count = std::min(leftSize, rightSize) / sizeof(float);
            scope->pushSamplesStereo(static_cast<const float*>(leftData),
                                     static_cast<const float*>(rightData), count);
        }
        return c.undefined();
    });

    registerFunc(ctx, "_widget_spectrumSetData", [getWidgetIdArg](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (args.size() < 2) return c.undefined();
        int id = getWidgetIdArg(args[0]);
        Widget* widget = (id >= 0) ? getWidgetById(id) : nullptr;
        auto* spectrum = dynamic_cast<VectorSpectrum*>(widget);
        if (!spectrum) return c.undefined();
        size_t byteSize = 0;
        void* data = args[1].getArrayBufferData(&byteSize);
        if (data && byteSize > 0) {
            spectrum->setSpectrum(static_cast<const float*>(data), byteSize / sizeof(float));
        }
        return c.undefined();
    });

    registerFunc(ctx, "_widget_meterSetValue", [getWidgetIdArg](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (args.size() < 2) return c.undefined();
        int id = getWidgetIdArg(args[0]);
        Widget* widget = (id >= 0) ? getWidgetById(id) : nullptr;
        if (auto* meter = dynamic_cast<VectorLEDMeter*>(widget)) {
            meter->setValueFromAudio(args[1].toNumber());
        } else if (auto* vmeter = dynamic_cast<VectorMeter*>(widget)) {
            vmeter->setValueFromAudio(args[1].toNumber());
        }
        return c.undefined();
    });

    registerFunc(ctx, "_widget_displayPushValue", [getWidgetIdArg](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (args.size() < 2) return c.undefined();
        int id = getWidgetIdArg(args[0]);
        Widget* widget = (id >= 0) ? getWidgetById(id) : nullptr;
        auto* display = dynamic_cast<VectorDisplay*>(widget);
        if (display) display->pushValue(args[1].toNumber());
        return c.undefined();
    });

    // ─────────────────────────────────────────────────────────────────────────
    // Meter / Visualization Configuration
    // ─────────────────────────────────────────────────────────────────────────

    // VectorScope configuration
    registerFunc(ctx, "_widget_scopeSetShowGrid", [getWidgetIdArg](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (args.size() < 2) return c.undefined();
        int id = getWidgetIdArg(args[0]);
        Widget* widget = (id >= 0) ? getWidgetById(id) : nullptr;
        if (auto* scope = dynamic_cast<VectorScope*>(widget)) scope->setShowGrid(args[1].toBoolean());
        return c.undefined();
    });

    registerFunc(ctx, "_widget_scopeSetLineColor", [getWidgetIdArg](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (args.size() < 2) return c.undefined();
        int id = getWidgetIdArg(args[0]);
        Widget* widget = (id >= 0) ? getWidgetById(id) : nullptr;
        if (auto* scope = dynamic_cast<VectorScope*>(widget)) scope->setLineColor(static_cast<uint32_t>(args[1].toNumber()));
        return c.undefined();
    });

    registerFunc(ctx, "_widget_scopeSetMode", [getWidgetIdArg](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (args.size() < 2) return c.undefined();
        int id = getWidgetIdArg(args[0]);
        Widget* widget = (id >= 0) ? getWidgetById(id) : nullptr;
        if (auto* scope = dynamic_cast<VectorScope*>(widget)) scope->setMode(static_cast<VectorScope::Mode>(static_cast<int>(args[1].toNumber())));
        return c.undefined();
    });

    // VectorSpectrum configuration
    registerFunc(ctx, "_widget_spectrumSetFreqScale", [getWidgetIdArg](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (args.size() < 2) return c.undefined();
        int id = getWidgetIdArg(args[0]);
        Widget* widget = (id >= 0) ? getWidgetById(id) : nullptr;
        if (auto* spectrum = dynamic_cast<VectorSpectrum*>(widget)) spectrum->setFrequencyScale(static_cast<VectorSpectrum::Scale>(static_cast<int>(args[1].toNumber())));
        return c.undefined();
    });

    registerFunc(ctx, "_widget_spectrumSetRangeDB", [getWidgetIdArg](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (args.size() < 3) return c.undefined();
        int id = getWidgetIdArg(args[0]);
        Widget* widget = (id >= 0) ? getWidgetById(id) : nullptr;
        if (auto* spectrum = dynamic_cast<VectorSpectrum*>(widget)) spectrum->setRangeDB(static_cast<float>(args[1].toNumber()), static_cast<float>(args[2].toNumber()));
        return c.undefined();
    });

    registerFunc(ctx, "_widget_spectrumSetPeakHold", [getWidgetIdArg](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (args.size() < 2) return c.undefined();
        int id = getWidgetIdArg(args[0]);
        Widget* widget = (id >= 0) ? getWidgetById(id) : nullptr;
        if (auto* spectrum = dynamic_cast<VectorSpectrum*>(widget)) spectrum->setPeakHoldEnabled(args[1].toBoolean());
        return c.undefined();
    });

    registerFunc(ctx, "_widget_spectrumSetDisplayStyle", [getWidgetIdArg](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (args.size() < 2) return c.undefined();
        int id = getWidgetIdArg(args[0]);
        Widget* widget = (id >= 0) ? getWidgetById(id) : nullptr;
        if (auto* spectrum = dynamic_cast<VectorSpectrum*>(widget)) spectrum->setDisplayStyle(static_cast<VectorSpectrum::DisplayStyle>(static_cast<int>(args[1].toNumber())));
        return c.undefined();
    });

    registerFunc(ctx, "_widget_spectrumSetGradient", [getWidgetIdArg](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (args.size() < 3) return c.undefined();
        int id = getWidgetIdArg(args[0]);
        Widget* widget = (id >= 0) ? getWidgetById(id) : nullptr;
        if (auto* spectrum = dynamic_cast<VectorSpectrum*>(widget)) spectrum->setGradient(static_cast<uint32_t>(args[1].toNumber()), static_cast<uint32_t>(args[2].toNumber()));
        return c.undefined();
    });

    // MeterBase configuration (shared by VectorMeter, VectorLEDMeter, VectorPeakAvgMeter)
    registerFunc(ctx, "_widget_meterSetRange", [getWidgetIdArg](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (args.size() < 3) return c.undefined();
        int id = getWidgetIdArg(args[0]);
        Widget* widget = (id >= 0) ? getWidgetById(id) : nullptr;
        if (auto* meter = dynamic_cast<MeterBase*>(widget)) meter->setRange(args[1].toNumber(), args[2].toNumber());
        return c.undefined();
    });

    registerFunc(ctx, "_widget_meterSetDirection", [getWidgetIdArg](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (args.size() < 2) return c.undefined();
        int id = getWidgetIdArg(args[0]);
        Widget* widget = (id >= 0) ? getWidgetById(id) : nullptr;
        if (auto* meter = dynamic_cast<MeterBase*>(widget)) meter->setDirection(static_cast<MeterBase::Direction>(static_cast<int>(args[1].toNumber())));
        return c.undefined();
    });

    registerFunc(ctx, "_widget_ledMeterSetThresholds", [getWidgetIdArg](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (args.size() < 3) return c.undefined();
        int id = getWidgetIdArg(args[0]);
        Widget* widget = (id >= 0) ? getWidgetById(id) : nullptr;
        if (auto* meter = dynamic_cast<VectorLEDMeter*>(widget)) meter->setThresholds(args[1].toNumber(), args[2].toNumber());
        return c.undefined();
    });

    // VectorDisplay configuration
    registerFunc(ctx, "_widget_displaySetRange", [getWidgetIdArg](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (args.size() < 3) return c.undefined();
        int id = getWidgetIdArg(args[0]);
        Widget* widget = (id >= 0) ? getWidgetById(id) : nullptr;
        if (auto* display = dynamic_cast<VectorDisplay*>(widget)) display->setRange(args[1].toNumber(), args[2].toNumber());
        return c.undefined();
    });

    registerFunc(ctx, "_widget_displaySetFilled", [getWidgetIdArg](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (args.size() < 2) return c.undefined();
        int id = getWidgetIdArg(args[0]);
        Widget* widget = (id >= 0) ? getWidgetById(id) : nullptr;
        if (auto* display = dynamic_cast<VectorDisplay*>(widget)) display->setFilled(args[1].toBoolean());
        return c.undefined();
    });

    // Context access
    registerFunc(ctx, "_widget_getRootId", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
        if (!gCurrentWidgetContext) return c.number(-1);
        Container* root = gCurrentWidgetContext->root();

        // Check if root is already registered
        for (const auto& [id, widget] : gWidgetRegistry) {
            if (widget == root) return c.number(id);
        }

        return c.number(registerWidget(root));
    });

    registerFunc(ctx, "_widget_getByTag", [getWidgetIdArg](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (!gCurrentWidgetContext || args.empty())
            return c.number(-1);
        int tag = getWidgetIdArg(args[0]);
        if (tag < 0) return c.number(-1);

        Widget* widget = gCurrentWidgetContext->widgetWithTag(tag);
        if (!widget) return c.number(-1);

        // Check if widget is already registered
        for (const auto& [id, w] : gWidgetRegistry) {
            if (w == widget) return c.number(id);
        }

        return c.number(registerWidget(widget));
    });

    // JavaScript wrapper API
    std::string jsCode = R"(
// MGFX Widget System JavaScript API
globalThis.mgfx = globalThis.mgfx || {};

mgfx.rect = function(x, y, w, h) {
    return _mgfx_rect(x, y, w, h);
};

// Widget wrapper class
class MgfxWidget {
    constructor(id) {
        this._id = id;
        this._onValueChangeFn = null;
    }

    get bounds() { return _widget_getBounds(this._id); }
    set bounds(b) { _widget_setBounds(this._id, b.left || b.x || 0, b.top || b.y || 0,
                                      b.width || b.w || 0, b.height || b.h || 0); }

    get tag() { return _widget_getTag(this._id); }
    set tag(t) { _widget_setTag(this._id, t); }

    get name() { return _widget_getName(this._id); }
    set name(n) { _widget_setName(this._id, n); }

    get hidden() { return _widget_isHidden(this._id); }
    set hidden(h) { _widget_setHidden(this._id, h); }

    get disabled() { return _widget_isDisabled(this._id); }
    set disabled(d) { _widget_setDisabled(this._id, d); }

    get value() { return _widget_getValue(this._id); }
    set value(v) { _widget_setValue(this._id, v); }

    get paramIndex() { return _widget_getParamIndex(this._id); }

    setDirty() { _widget_setDirty(this._id); }

    // Style property - get/set style object with fgColor, bgColor, frameColor, roundness
    get style() { return _widget_getStyle(this._id); }
    set style(s) { _widget_setStyle(this._id, s); }

    // onValueChange callback - registers a global callback that C++ can invoke
    set onValueChange(fn) {
        this._onValueChangeFn = fn;
        if (fn) {
            const callbackName = '_widgetCb_' + this._id;
            const self = this;
            globalThis[callbackName] = function(id, value) {
                if (self._onValueChangeFn) {
                    self._onValueChangeFn(value, self);
                }
            };
            _widget_setOnValueChange(this._id, callbackName);
        } else {
            _widget_setOnValueChange(this._id, null);
        }
    }
    get onValueChange() { return this._onValueChangeFn; }
}

// Visualization widget wrappers
class MgfxScope extends MgfxWidget {
    pushSamples(data) { _widget_scopePushSamples(this._id, data); }
    pushSamplesStereo(l, r) { _widget_scopePushSamplesStereo(this._id, l, r); }
    set showGrid(b) { _widget_scopeSetShowGrid(this._id, b); }
    set lineColor(c) { _widget_scopeSetLineColor(this._id, c); }
    set mode(m) { _widget_scopeSetMode(this._id, m); }
}

class MgfxSpectrum extends MgfxWidget {
    setData(data) { _widget_spectrumSetData(this._id, data); }
    set frequencyScale(s) { _widget_spectrumSetFreqScale(this._id, s); }
    setRangeDB(min, max) { _widget_spectrumSetRangeDB(this._id, min, max); }
    set peakHold(b) { _widget_spectrumSetPeakHold(this._id, b); }
    set displayStyle(s) { _widget_spectrumSetDisplayStyle(this._id, s); }
    setGradient(low, high) { _widget_spectrumSetGradient(this._id, low, high); }
}

class MgfxMeter extends MgfxWidget {
    setValue(dB) { _widget_meterSetValue(this._id, dB); }
    setRange(min, max) { _widget_meterSetRange(this._id, min, max); }
    set direction(d) { _widget_meterSetDirection(this._id, d); }
    setThresholds(mid, high) { _widget_ledMeterSetThresholds(this._id, mid, high); }
}

class MgfxDisplay extends MgfxWidget {
    pushValue(v) { _widget_displayPushValue(this._id, v); }
    setRange(min, max) { _widget_displaySetRange(this._id, min, max); }
    set filled(b) { _widget_displaySetFilled(this._id, b); }
}

class MgfxSVGKnob extends MgfxWidget {
    set rotationRange(degrees) { _widget_svgKnobSetRotationRange(this._id, degrees); }
    set startAngle(degrees) { _widget_svgKnobSetStartAngle(this._id, degrees); }
}

// Container wrapper with widget creation methods
class MgfxContainer extends MgfxWidget {
    createSVGKnob(opts = {}) {
        const svg = opts.svg;
        if (!svg || !svg._native) return null;
        const id = _widget_createSVGKnob(
            opts.x || 0, opts.y || 0,
            opts.w || opts.width || 60, opts.h || opts.height || 60,
            opts.paramIndex !== undefined ? opts.paramIndex : -1,
            svg._native,
            opts.rotationRange || 270,
            opts.startAngle !== undefined ? opts.startAngle : -135
        );
        if (id < 0) return null;
        return new MgfxSVGKnob(id);
    }

    createMorphologyKnob(opts = {}) {
        const encode = d => typeof d === 'string' ? d : JSON.stringify(d);
        const id = _widget_createVectorKnob(
            opts.x || 0, opts.y || 0, opts.w || opts.width || 80, opts.h || opts.height || 80,
            opts.paramIndex ?? -1, encode(opts.design ?? {})
        );
        if (typeof id === 'string') throw new TypeError(id);
        const knob = new MgfxWidget(id);
        knob.setDesign = design => {
            const error = _widget_setKnobDesign(id, encode(design));
            if (error) throw new TypeError(error);
        };
        return knob;
    }

    createKnob(opts = {}) {
        const id = _widget_createVectorKnob(
            opts.x || 0, opts.y || 0,
            opts.w || opts.width || 60, opts.h || opts.height || 60,
            opts.paramIndex !== undefined ? opts.paramIndex : -1
        );
        return new MgfxWidget(id);
    }

    createSlider(opts = {}) {
        const id = _widget_createVectorSlider(
            opts.x || 0, opts.y || 0,
            opts.w || opts.width || 30, opts.h || opts.height || 120,
            opts.paramIndex !== undefined ? opts.paramIndex : -1
        );
        return new MgfxWidget(id);
    }

    createButton(opts = {}) {
        const id = _widget_createVectorButton(
            opts.x || 0, opts.y || 0,
            opts.w || opts.width || 80, opts.h || opts.height || 30,
            opts.label || ''
        );
        return new MgfxWidget(id);
    }

    createSwitch(opts = {}) {
        const id = _widget_createVectorSwitch(
            opts.x || 0, opts.y || 0,
            opts.w || opts.width || 50, opts.h || opts.height || 25,
            opts.paramIndex !== undefined ? opts.paramIndex : -1,
            opts.numStates || 2
        );
        return new MgfxWidget(id);
    }

    createScope(opts = {}) {
        const id = _widget_createVectorScope(
            opts.x || 0, opts.y || 0,
            opts.w || opts.width || 200, opts.h || opts.height || 150,
            opts.bufferSize || 1024
        );
        return new MgfxScope(id);
    }

    createSpectrum(opts = {}) {
        const id = _widget_createVectorSpectrum(
            opts.x || 0, opts.y || 0,
            opts.w || opts.width || 200, opts.h || opts.height || 150,
            opts.numBins || 256
        );
        return new MgfxSpectrum(id);
    }

    createLEDMeter(opts = {}) {
        const id = _widget_createVectorLEDMeter(
            opts.x || 0, opts.y || 0,
            opts.w || opts.width || 30, opts.h || opts.height || 200,
            opts.numSegments || 12
        );
        return new MgfxMeter(id);
    }

    createDisplay(opts = {}) {
        const id = _widget_createVectorDisplay(
            opts.x || 0, opts.y || 0,
            opts.w || opts.width || 200, opts.h || opts.height || 100,
            opts.historySize || 256
        );
        return new MgfxDisplay(id);
    }
}

// Root container accessor
Object.defineProperty(mgfx, 'root', {
    get: function() {
        const id = _widget_getRootId();
        return new MgfxContainer(id);
    }
});

// Get widget by tag
mgfx.getWidgetByTag = function(tag) {
    const id = _widget_getByTag(tag);
    if (id < 0) return null;
    return new MgfxWidget(id);
};
)";

    js.run(jsCode);
}

} // namespace mgfx

#endif // MGFX_HAS_JS
