#include "mgfx_controls_morphology.h"

#include "mgfx_knob_field.h"

#include "include/core/SkCanvas.h"
#include "include/core/SkColor.h"
#include "include/core/SkPaint.h"
#include "include/core/SkShader.h"
#include "include/effects/SkImageFilters.h"

#include <cmath>

namespace mgfx {

static constexpr float kPi = 3.14159265f;

MorphologyKnob::MorphologyKnob(const Rect& bounds, int paramIdx)
    : VectorMixin<KnobBase>(bounds, paramIdx) {
    mStyle.roundness = 1.0f;
}

MorphologyKnob::~MorphologyKnob() = default;

void MorphologyKnob::setMorphology(KnobMorphologyPreset preset) {
    setMorphology(knobMorphology(preset));
}

void MorphologyKnob::setMorphology(const KnobMorphology& morphology) {
    mMorphology = morphology;
    mContours.clear();
    mContours.resize(morphology.numLayers());
    mCachedRadius = 0.f;
    mScaledPaths.clear();
    setDirty(false);
}

void MorphologyKnob::setMaterial(const KnobMaterial& material) {
    mMaterial = material;
    if (!mMaterialShader.isValid()) {
        mMaterialShader = createKnobMaterialShader();
    }
    setDirty(false);
}

const KnobMaterial* MorphologyKnob::material() const {
    return mMaterial.has_value() ? &*mMaterial : nullptr;
}

void MorphologyKnob::clearMaterial() {
    mMaterial.reset();
    setDirty(false);
}

void MorphologyKnob::setLayerMaterial(MorphologyLayerRole role, const KnobMaterial& m) {
    if (role == MorphologyLayerRole::Body)
        return setMaterial(m);
    mLayers.at(static_cast<size_t>(role)) = m;
    setDirty(false);
}

void MorphologyKnob::clearLayerMaterial(MorphologyLayerRole role) {
    if (role == MorphologyLayerRole::Body)
        return clearMaterial();
    mLayers.at(static_cast<size_t>(role)).reset();
    setDirty(false);
}

const KnobMaterial* MorphologyKnob::layerMaterial(MorphologyLayerRole role) const {
    if (role == MorphologyLayerRole::Body)
        return material();
    const auto& m = mLayers.at(static_cast<size_t>(role));
    return m ? &*m : nullptr;
}

void MorphologyKnob::setDetailMaterial(const KnobMaterial& m) {
    setLayerMaterial(MorphologyLayerRole::Detail, m);
}

const KnobMaterial* MorphologyKnob::detailMaterial() const {
    return layerMaterial(MorphologyLayerRole::Detail);
}

void MorphologyKnob::clearDetailMaterial() {
    clearLayerMaterial(MorphologyLayerRole::Detail);
}

void MorphologyKnob::rebuildScaledPaths(float radius) {
    if (std::abs(radius - mCachedRadius) < 0.5f)
        return;
    if (!mMorphology.isValid())
        return;

    int n = mMorphology.numLayers();
    mScaledPaths.resize(n);
    for (int i = 0; i < n; ++i) {
        mScaledPaths[i] = mMorphology.scaledLayerPath(i, radius);
    }
    mCachedRadius = radius;
}

void MorphologyKnob::updateAnimation() {
    const float pressSpeed = 0.18f;
    const float hoverSpeed = 0.12f;

    if (mPressAmount < mPressTarget)
        mPressAmount = std::min(mPressAmount + pressSpeed, mPressTarget);
    else if (mPressAmount > mPressTarget)
        mPressAmount = std::max(mPressAmount - pressSpeed * 0.6f, mPressTarget);

    if (mHoverAmount < mHoverTarget)
        mHoverAmount = std::min(mHoverAmount + hoverSpeed, mHoverTarget);
    else if (mHoverAmount > mHoverTarget)
        mHoverAmount = std::max(mHoverAmount - hoverSpeed * 0.5f, mHoverTarget);
}

bool MorphologyKnob::onMouseDown(float x, float y, MouseButton btn, Modifiers mods) {
    if (hasMaterial()) {
        mPressTarget = 1.0f;
        setDirty(false);
    }
    return KnobBase::onMouseDown(x, y, btn, mods);
}

bool MorphologyKnob::onMouseUp(float x, float y, MouseButton btn, Modifiers mods) {
    if (hasMaterial()) {
        mPressTarget = 0.0f;
        setDirty(false);
    }
    return KnobBase::onMouseUp(x, y, btn, mods);
}

void MorphologyKnob::onMouseEnter() {
    if (hasMaterial()) {
        mHoverTarget = 1.0f;
        setDirty(false);
    }
    KnobBase::onMouseEnter();
}

void MorphologyKnob::onMouseLeave() {
    if (hasMaterial()) {
        mHoverTarget = 0.0f;
        setDirty(false);
    }
    KnobBase::onMouseLeave();
}

static void colorToFloat4(uint32_t argb, float out[4]) {
    out[0] = static_cast<float>((argb >> 16) & 0xFF) / 255.f;
    out[1] = static_cast<float>((argb >> 8) & 0xFF) / 255.f;
    out[2] = static_cast<float>(argb & 0xFF) / 255.f;
    out[3] = static_cast<float>((argb >> 24) & 0xFF) / 255.f;
}

sk_sp<SkShader> MorphologyKnob::makeShaderForMaterial(const KnobMaterial& mat, float radius,
                                                      float bodyRad, int layer) {
    float lightAngleRad = mMaterial->lightAngle * kPi / 180.f;
    float lightElevRad = mMaterial->lightElevation * kPi / 180.f;
    float lx0 = std::sin(lightAngleRad) * std::cos(lightElevRad);
    float ly0 = -std::cos(lightAngleRad) * std::cos(lightElevRad);
    float lz = std::sin(lightElevRad);
    float cosR = std::cos(-bodyRad);
    float sinR = std::sin(-bodyRad);
    float lx = lx0 * cosR - ly0 * sinR;
    float ly = lx0 * sinR + ly0 * cosR;

    float baseCol[4], specCol[4];
    colorToFloat4(mat.baseColor, baseCol);
    colorToFloat4(mat.specularColor, specCol);

    UniformData uniforms;
    uniforms.set("iCenter", 0.f, 0.f);
    uniforms.set("iRadius", radius);
    uniforms.set("iBaseColor", baseCol[0], baseCol[1], baseCol[2], baseCol[3]);
    uniforms.set("iSpecColor", specCol[0], specCol[1], specCol[2], specCol[3]);
    uniforms.set("iMetallic", mat.metallic);
    uniforms.set("iRoughness", mat.roughness);
    uniforms.set("iBevelSize", mat.bevelSize);
    uniforms.set("iBevelDepth", mat.bevelDepth);
    uniforms.set("iBevelProfile", mat.bevelProfile);
    uniforms.set("iTechnique", static_cast<float>(mat.bevelTechnique));
    uniforms.set("iDomeHeight", mat.domeHeight);
    uniforms.set("iCapSize", mat.capSize);
    uniforms.set("iLightDir", lx, ly);
    uniforms.set("iLightZ", lz);
    uniforms.set("iAmbient", mat.ambientStrength);
    uniforms.set("iNoise", mat.noiseAmount);
    uniforms.set("iRimLight", mat.rimLight);
    uniforms.set("iHover", mHoverAmount);
    uniforms.set("iPress", mPressAmount);

    uniforms.set("iFinish", static_cast<float>(mat.finish));
    uniforms.set("iRelief", mat.relief);
    uniforms.set("iGrooves", mat.grooves);
    auto& field = mContours[layer];
    if (!field)
        field = knob_detail::contourMap(mMorphology.layer(layer).path, mContourRecorder);
    if (!field)
        return nullptr;
    return mMaterialShader.makeShader(uniforms, {{"contour", field}});
}

void MorphologyKnob::drawMaterialBody(Canvas2D& canvas, float cx, float cy, float radius,
                                      float bodyRad) {
    SkCanvas* skCanvas = canvas.skCanvas();
    if (!skCanvas)
        return;

    // A knob may move between windows or be drawn into a raster export.
    if (auto* recorder = skCanvas->recorder(); recorder != mContourRecorder) {
        for (auto& field : mContours)
            field.reset();
        mContourRecorder = recorder;
    }

    rebuildScaledPaths(radius);

    skCanvas->save();
    skCanvas->translate(cx, cy);
    skCanvas->rotate(bodyRad * 180.f / kPi);

    int numLayers = mMorphology.numLayers();

    if (mMaterial->shadowOpacity > 0.001f) {
        float shadowAngleRad = (mMaterial->lightAngle + 180.f) * kPi / 180.f;
        float elevFactor = std::cos(mMaterial->lightElevation * kPi / 180.f);
        float dist = mMaterial->shadowDistance * elevFactor * radius * 0.01f;
        float sx0 = std::sin(shadowAngleRad) * dist;
        float sy0 = -std::cos(shadowAngleRad) * dist;
        float cosR = std::cos(-bodyRad);
        float sinR = std::sin(-bodyRad);
        float sx = sx0 * cosR - sy0 * sinR;
        float sy = sx0 * sinR + sy0 * cosR;
        float sigma = mMaterial->shadowBlur * 0.5f * radius * 0.01f;
        auto alpha = static_cast<uint8_t>(mMaterial->shadowOpacity * 255.f);
        SkColor shadowColor = SkColorSetA(SK_ColorBLACK, alpha);

        auto shadowFilter =
            SkImageFilters::DropShadowOnly(sx, sy, sigma, sigma, shadowColor, nullptr);

        SkPaint shadowPaint;
        shadowPaint.setAntiAlias(true);
        shadowPaint.setImageFilter(shadowFilter);
        shadowPaint.setColor(SK_ColorBLACK);

        // A single silhouette avoids dark seams between overlapping components.
        skCanvas->saveLayer(nullptr, &shadowPaint);
        SkPaint solid;
        solid.setAntiAlias(true);
        for (int i = 0; i < numLayers; ++i) {
            if (mMorphology.layer(i).role != MorphologyLayerRole::Detail)
                skCanvas->drawPath(*mScaledPaths[i].skPath(), solid);
        }
        skCanvas->restore();
    }

    for (int i = 0; i < numLayers; ++i) {
        auto role = mMorphology.layer(i).role;
        if (role == MorphologyLayerRole::Detail && !mShowDetail)
            continue;
        const auto* mat = layerMaterial(role);
        if (!mat && role != MorphologyLayerRole::Detail)
            mat = material();
        auto& path = *mScaledPaths[i].skPath();
        SkPaint paint;
        paint.setAntiAlias(true);
        paint.setColor(mDetailColor ? mDetailColor : 0xFFCCCCCC);
        if (mat) {
            if (mat->finish == KnobFinish::Emissive) {
                SkPaint glow;
                glow.setColor(mat->baseColor);
                glow.setImageFilter(SkImageFilters::Blur(radius * .045f, radius * .045f, nullptr));
                skCanvas->drawPath(path, glow);
            }
            if (auto shader = makeShaderForMaterial(*mat, radius, bodyRad, i))
                paint.setShader(std::move(shader));
            else
                paint.setColor(mat->baseColor);
        }
        skCanvas->drawPath(path, paint);
    }
    skCanvas->restore();
}

void MorphologyKnob::drawInnerFace(Canvas2D& canvas, float cx, float cy, float innerRadius) {
    if (hasMaterial()) {
        uint32_t face = mInnerFaceColor ? mInnerFaceColor : mStyle.bgColor;
        float r = static_cast<float>((face >> 16) & 0xFF) / 255.f;
        float g = static_cast<float>((face >> 8) & 0xFF) / 255.f;
        float b = static_cast<float>(face & 0xFF) / 255.f;

        auto gradient =
            canvas.createRadialGradient(cx, cy - innerRadius * 0.15f, 0, cx, cy, innerRadius);
        uint32_t lighter = 0xFF000000u | (std::min(255, static_cast<int>(r * 255.f * 1.3f)) << 16) |
                           (std::min(255, static_cast<int>(g * 255.f * 1.3f)) << 8) |
                           std::min(255, static_cast<int>(b * 255.f * 1.3f));
        uint32_t darker = 0xFF000000u | (static_cast<int>(r * 255.f * 0.6f) << 16) |
                          (static_cast<int>(g * 255.f * 0.6f) << 8) |
                          static_cast<int>(b * 255.f * 0.6f);
        gradient.addColorStop(0.0f, lighter);
        gradient.addColorStop(0.7f, face);
        gradient.addColorStop(1.0f, darker);
        canvas.setFillStyle(gradient);
    } else {
        uint32_t face = mInnerFaceColor ? mInnerFaceColor : mStyle.bgColor;
        canvas.setFillStyle(face);
    }

    canvas.beginPath();
    canvas.arc(cx, cy, innerRadius, 0, 2.f * kPi, false);
    canvas.fill();
}

void MorphologyKnob::draw(Canvas2D& canvas) {
    if (hasMaterial())
        updateAnimation();

    drawAt(canvas, bounds(), true);
}

void MorphologyKnob::drawPreview(Canvas2D& canvas, const Rect& r) {
    drawAt(canvas, r, false);
}

void MorphologyKnob::drawAt(Canvas2D& canvas, const Rect& r, bool interactive) {
    float cx = r.midX();
    float cy = r.midY();
    float fullRadius = std::min(r.width(), r.height()) * 0.5f - 2.f;
    float radius = fullRadius * mBodyScale;
    if (radius <= 0.f)
        return;
    float innerRadius = radius * mMorphology.innerRadiusRatio();

    float angle = mStyle.knobAngleStart +
                  static_cast<float>(value()) * (mStyle.knobAngleEnd - mStyle.knobAngleStart);
    float bodyRad = angle * kPi / 180.f;

    if (mMorphology.isValid()) {
        if (hasMaterial() && mMaterialShader.isValid()) {
            drawMaterialBody(canvas, cx, cy, radius, bodyRad);
        } else {
            rebuildScaledPaths(radius);
            canvas.save();
            canvas.translate(cx, cy);
            canvas.rotate(bodyRad);

            int numLayers = mMorphology.numLayers();
            for (int i = 0; i < numLayers && i < static_cast<int>(mScaledPaths.size()); ++i) {
                if (mMorphology.layer(i).role != MorphologyLayerRole::Detail) {
                    uint32_t body = mBodyColor ? mBodyColor : mStyle.fgColor;
                    canvas.setFillStyle(body);
                } else {
                    if (!mShowDetail)
                        continue;
                    uint32_t detail = mDetailColor ? mDetailColor : 0xFFCCCCCC;
                    canvas.setFillStyle(detail);
                }
                canvas.fill(mScaledPaths[i], mScaledPaths[i].getFillType() == PathFillType::EvenOdd
                                                 ? FillRule::EvenOdd
                                                 : FillRule::NonZero);
            }

            canvas.restore();
        }
    } else {
        canvas.setFillStyle(mStyle.bgColor);
        canvas.beginPath();
        canvas.arc(cx, cy, radius, 0, 2.f * kPi, false);
        canvas.fill();
    }

    if (mShowInnerFace)
        drawInnerFace(canvas, cx, cy, innerRadius);

    if (mShowValueArc) {
        float trackThickness = mStyle.knobTrackWidth * fullRadius * 0.02f;
        float arcRadius;
        if (mTrackRadius > 0.f) {
            arcRadius = fullRadius * mTrackRadius;
        } else {
            arcRadius = innerRadius - trackThickness * 0.5f - 2.f;
        }

        if (arcRadius > 4.f) {
            float startRad = (mStyle.knobAngleStart - 90.f) * kPi / 180.f;
            float endRad = (mStyle.knobAngleEnd - 90.f) * kPi / 180.f;
            float valueRad = (angle - 90.f) * kPi / 180.f;

            canvas.setStrokeStyle(mStyle.frameColor);
            canvas.setLineWidth(trackThickness);
            canvas.setLineCap(LineCap::Round);
            canvas.beginPath();
            canvas.arc(cx, cy, arcRadius, startRad, endRad, false);
            canvas.stroke();

            if (value() > 0.001) {
                canvas.setStrokeStyle(mStyle.fgColor);
                canvas.setLineWidth(trackThickness);
                canvas.setLineCap(LineCap::Round);
                canvas.beginPath();
                canvas.arc(cx, cy, arcRadius, startRad, valueRad, false);
                canvas.stroke();
            }
        }
    }

    if (mShowIndicator) {
        float tip = radius * .78f;
        float base = tip * (1.f - mStyle.knobIndicatorLength);
        float dx = std::sin(bodyRad), dy = -std::cos(bodyRad);
        canvas.setStrokeStyle(mStyle.textColor);
        canvas.setLineWidth(std::max(1.5f, radius * .065f));
        canvas.setLineCap(LineCap::Round);
        canvas.beginPath();
        canvas.moveTo(cx + dx * base, cy + dy * base);
        canvas.lineTo(cx + dx * tip, cy + dy * tip);
        canvas.stroke();
    }

    if (interactive && !hasMaterial() && isMouseOver()) {
        canvas.setFillStyle(mStyle.highlightColor);
        canvas.beginPath();
        canvas.arc(cx, cy, innerRadius, 0, 2.f * kPi, false);
        canvas.fill();
    }

    if (interactive && mShowFocusRing && isFocused()) {
        canvas.setStrokeStyle(mStyle.fgColor);
        canvas.setLineWidth(2.f);
        canvas.beginPath();
        canvas.arc(cx, cy, fullRadius + 2.f, 0, 2.f * kPi, false);
        canvas.stroke();
    }
}

}  // namespace mgfx
