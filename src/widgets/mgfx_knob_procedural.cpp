#include "mgfx_knob_procedural.h"

#include <cmath>
#include <vector>

namespace mgfx {

static constexpr float kPi = 3.14159265f;
static constexpr float kTwoPi = 2.f * kPi;

static Path2D makeCircle(float radius)
{
    Path2D p;
    p.addCircle(0, 0, radius);
    return p;
}

static Path2D makeTeethMask(int n, float outerR, float depth, float duty,
                             EdgeFeatureShape shape)
{
    float innerR = outerR * (1.f - depth);
    Path2D mask;

    for (int i = 0; i < n; ++i) {
        float centerAngle = kTwoPi * i / n;
        float halfGap = kPi / n * (1.f - duty);

        float a0 = centerAngle - kPi / n + halfGap;
        float a1 = centerAngle + kPi / n - halfGap;

        switch (shape) {
            case EdgeFeatureShape::Rectangular: {
                float cos0 = std::cos(a0), sin0 = std::sin(a0);
                float cos1 = std::cos(a1), sin1 = std::sin(a1);
                Path2D tooth;
                tooth.moveTo(cos0 * innerR, sin0 * innerR);
                tooth.lineTo(cos0 * (outerR + 0.01f), sin0 * (outerR + 0.01f));
                tooth.lineTo(cos1 * (outerR + 0.01f), sin1 * (outerR + 0.01f));
                tooth.lineTo(cos1 * innerR, sin1 * innerR);
                tooth.closePath();
                mask.addPath(tooth);
                break;
            }
            case EdgeFeatureShape::Rounded: {
                int steps = 12;
                Path2D tooth;
                float cos0 = std::cos(a0), sin0 = std::sin(a0);
                tooth.moveTo(cos0 * innerR, sin0 * innerR);
                for (int s = 0; s <= steps; ++s) {
                    float t = static_cast<float>(s) / steps;
                    float a = a0 + t * (a1 - a0);
                    float blend = 0.5f - 0.5f * std::cos(t * kPi);
                    float r = innerR + (outerR + 0.01f - innerR) * blend;
                    tooth.lineTo(std::cos(a) * r, std::sin(a) * r);
                }
                float cos1 = std::cos(a1), sin1 = std::sin(a1);
                tooth.lineTo(cos1 * innerR, sin1 * innerR);
                tooth.closePath();
                mask.addPath(tooth);
                break;
            }
            case EdgeFeatureShape::Triangular: {
                float midAngle = (a0 + a1) * 0.5f;
                float cos0 = std::cos(a0), sin0 = std::sin(a0);
                float cos1 = std::cos(a1), sin1 = std::sin(a1);
                float cosM = std::cos(midAngle), sinM = std::sin(midAngle);
                Path2D tooth;
                tooth.moveTo(cos0 * innerR, sin0 * innerR);
                tooth.lineTo(cosM * (outerR + 0.01f), sinM * (outerR + 0.01f));
                tooth.lineTo(cos1 * innerR, sin1 * innerR);
                tooth.closePath();
                mask.addPath(tooth);
                break;
            }
            case EdgeFeatureShape::Sinusoidal: {
                int steps = 16;
                Path2D tooth;
                float cos0 = std::cos(a0), sin0 = std::sin(a0);
                tooth.moveTo(cos0 * innerR, sin0 * innerR);
                for (int s = 1; s <= steps; ++s) {
                    float t = static_cast<float>(s) / steps;
                    float a = a0 + t * (a1 - a0);
                    float blend = std::sin(t * kPi);
                    float r = innerR + (outerR + 0.01f - innerR) * blend;
                    tooth.lineTo(std::cos(a) * r, std::sin(a) * r);
                }
                float cos1 = std::cos(a1), sin1 = std::sin(a1);
                tooth.lineTo(cos1 * innerR, sin1 * innerR);
                tooth.closePath();
                mask.addPath(tooth);
                break;
            }
        }
    }
    return mask;
}

static Path2D makePointerNotch(float outerR, float size, float width, float cr)
{
    float halfW = width * outerR;
    float depth = size * outerR;
    float top = -(outerR + 0.02f);
    float bottom = -(outerR - depth);
    float w = halfW * 2.f;
    float h = bottom - top;
    float r = cr * outerR;
    Path2D notch;
    float radii[4] = {0.f, 0.f, r, r};
    notch.roundRect(-halfW, top, w, h, radii);
    return notch;
}

static Path2D makePointerLine(float innerR, float outerR, float width, float cr)
{
    float halfW = width * outerR * 0.5f;
    float top = -(outerR * 0.92f);
    float bottom = -innerR * 0.3f;
    float w = halfW * 2.f;
    float h = bottom - top;
    Path2D line;
    line.roundRect(-halfW, top, w, h, cr * outerR);
    return line;
}

static Path2D makePointerDot(float outerR, float size)
{
    float dotR = size * outerR * 0.4f;
    float dotY = -(outerR * 0.75f);
    Path2D dot;
    dot.addCircle(0, dotY, dotR);
    return dot;
}

static Path2D makePointerArrow(float outerR, float size, float width)
{
    float halfW = width * outerR;
    float tipY = -(outerR * 0.92f);
    float baseY = tipY + size * outerR;
    Path2D arrow;
    arrow.moveTo(0, tipY);
    arrow.lineTo(halfW, baseY);
    arrow.lineTo(-halfW, baseY);
    arrow.closePath();
    return arrow;
}

KnobMorphology buildProceduralKnob(const ProceduralKnobParams& params)
{
    float bodyR = 1.f;

    Path2D body = makeCircle(bodyR);

    if (params.numTeeth > 0 && params.toothDepth > 0.001f) {
        Path2D teeth = makeTeethMask(params.numTeeth, bodyR, params.toothDepth,
                                      params.toothDuty, params.toothShape);
        body = Path2D::subtract(body, teeth);
    }

    Path2D detail;
    bool hasDetail = false;

    if (params.pointer != PointerStyle::None) {
        switch (params.pointer) {
            case PointerStyle::Notch:
                if (!params.hasSkirt) {
                    Path2D notch = makePointerNotch(bodyR, params.pointerSize, params.pointerWidth, params.cornerRadius);
                    body = Path2D::subtract(body, notch);
                }
                break;
            case PointerStyle::Line:
                detail = makePointerLine(bodyR * params.innerRadiusRatio, bodyR,
                                         params.pointerWidth, params.cornerRadius);
                hasDetail = true;
                break;
            case PointerStyle::Dot:
                detail = makePointerDot(bodyR, params.pointerSize);
                hasDetail = true;
                break;
            case PointerStyle::Arrow:
                detail = makePointerArrow(bodyR, params.pointerSize, params.pointerWidth);
                hasDetail = true;
                break;
            default:
                break;
        }
    }

    KnobMorphology morph;

    if (params.hasSkirt) {
        float innerBodyR = bodyR * (1.f - params.skirtWidth);
        Path2D innerCutout = makeCircle(innerBodyR);
        Path2D skirt = Path2D::subtract(body, innerCutout);

        Path2D cap = makeCircle(innerBodyR);
        if (params.pointer == PointerStyle::Notch) {
            Path2D notch = makePointerNotch(innerBodyR, params.pointerSize, params.pointerWidth, params.cornerRadius);
            cap = Path2D::subtract(cap, notch);
        }

        morph.addLayer(std::move(skirt), MorphologyLayerRole::Body);
        morph.addLayer(std::move(cap), MorphologyLayerRole::Body);
    } else {
        morph.addLayer(std::move(body), MorphologyLayerRole::Body);
    }

    if (hasDetail) {
        morph.addLayer(std::move(detail), MorphologyLayerRole::Detail);
    }

    morph.setInnerRadiusRatio(params.innerRadiusRatio);
    morph.setName("Procedural");
    return morph;
}

} // namespace mgfx
