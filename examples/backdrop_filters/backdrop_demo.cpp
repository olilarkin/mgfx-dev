#include "backdrop_demo.h"

#ifdef MGFX_HAS_SKPARAGRAPH
#include "mgfx_paragraph.h"
#endif

// Skia headers
#include "include/core/SkCanvas.h"
#include "include/core/SkColor.h"
#include "include/core/SkColorFilter.h"
#include "include/effects/SkColorMatrix.h"
#include "include/core/SkImage.h"
#include "include/core/SkPaint.h"
#include "include/core/SkPath.h"
#include "include/core/SkRRect.h"
#include "include/core/SkSamplingOptions.h"
#include "include/core/SkShader.h"
#include "include/core/SkSurface.h"
#include "include/effects/SkGradientShader.h"
#include "include/effects/SkImageFilters.h"
#include "include/core/SkMaskFilter.h"
#include "include/core/SkBlurTypes.h"

#include <SDL3/SDL_keycode.h>
#include <cmath>
#include <cstdio>

namespace {

// Filter names for the demo
const char* kFilterNames[] = {
    "Blur (Gaussian)",
    "Drop Shadow",
    "Color Matrix (Grayscale)",
    "Color Matrix (Brightness)",
    "Color Matrix (Contrast)",
    "Color Matrix (Sepia)",
    "Color Matrix (Invert)",
    "Color Matrix (Hue Rotate)",
    "Morphology (Dilate)",
    "Morphology (Erode)",
    "Displacement Map",
    "Point Light (Diffuse)",
    "Point Light (Specular)",
    "Spot Light (Diffuse)",
    "Compose (Blur + Shadow)",
    "Blend (Multiply)",
    "Blend (Screen)",
    "Matrix Transform",
    "Tile",
    "Magnifier",
    "Offset",
};
constexpr int kNumFilters = sizeof(kFilterNames) / sizeof(kFilterNames[0]);

// Create a colorful animated background pattern
void drawColorfulShapes(SkCanvas* canvas, float width, float height, float time) {
    canvas->save();

    // Gradient background
    SkPoint pts[] = {{0, 0}, {width, height}};
    SkColor colors[] = {
        SkColorSetRGB(30, 30, 50),
        SkColorSetRGB(50, 30, 60),
        SkColorSetRGB(30, 50, 70),
    };
    float positions[] = {0.0f, 0.5f, 1.0f};
    SkPaint bgPaint;
    bgPaint.setShader(SkGradientShader::MakeLinear(
        pts, colors, positions, 3, SkTileMode::kClamp));
    canvas->drawRect(SkRect::MakeWH(width, height), bgPaint);

    SkPaint paint;
    paint.setAntiAlias(true);

    // Draw animated circles
    for (int i = 0; i < 12; ++i) {
        float angle = time * 0.5f + i * 0.523f;
        float radius = 40.0f + 20.0f * std::sin(time + i);
        float cx = width * 0.5f + (width * 0.3f) * std::cos(angle + i * 0.5f);
        float cy = height * 0.5f + (height * 0.25f) * std::sin(angle * 0.7f + i * 0.3f);

        // Colorful gradient for each circle
        SkColor c1 = SkColorSetARGB(200,
            static_cast<uint8_t>(128 + 127 * std::sin(i * 0.5f)),
            static_cast<uint8_t>(128 + 127 * std::sin(i * 0.7f + 2.0f)),
            static_cast<uint8_t>(128 + 127 * std::sin(i * 0.9f + 4.0f)));
        SkColor c2 = SkColorSetARGB(150,
            static_cast<uint8_t>(128 + 127 * std::cos(i * 0.6f)),
            static_cast<uint8_t>(128 + 127 * std::cos(i * 0.8f + 1.0f)),
            static_cast<uint8_t>(128 + 127 * std::cos(i * 1.0f + 3.0f)));

        SkPoint gradPts[] = {{cx - radius, cy - radius}, {cx + radius, cy + radius}};
        SkColor gradColors[] = {c1, c2};
        paint.setShader(SkGradientShader::MakeLinear(
            gradPts, gradColors, nullptr, 2, SkTileMode::kClamp));
        canvas->drawCircle(cx, cy, radius, paint);
    }

    // Draw some rectangles
    for (int i = 0; i < 8; ++i) {
        float x = (width * 0.1f) + (i * width * 0.1f);
        float y = height * 0.3f + 50.0f * std::sin(time * 1.5f + i);
        float w = 60.0f + 20.0f * std::cos(time + i);
        float h = 80.0f;

        SkColor rectColor = SkColorSetARGB(180,
            static_cast<uint8_t>(100 + 100 * std::sin(i * 0.8f + time)),
            static_cast<uint8_t>(150 + 100 * std::cos(i * 0.6f)),
            static_cast<uint8_t>(200));
        paint.setShader(nullptr);
        paint.setColor(rectColor);

        SkRRect rrect = SkRRect::MakeRectXY(SkRect::MakeXYWH(x, y, w, h), 8, 8);
        canvas->drawRRect(rrect, paint);
    }

    // Draw some lines
    paint.setStrokeWidth(3.0f);
    paint.setStyle(SkPaint::kStroke_Style);
    for (int i = 0; i < 6; ++i) {
        float startX = width * 0.1f + i * width * 0.15f;
        float startY = height * 0.7f;
        float endX = startX + 80.0f * std::cos(time + i);
        float endY = startY + 80.0f * std::sin(time * 1.3f + i);

        paint.setColor(SkColorSetARGB(200,
            static_cast<uint8_t>(255 * std::abs(std::sin(i + time))),
            static_cast<uint8_t>(200),
            static_cast<uint8_t>(255 * std::abs(std::cos(i + time)))));
        canvas->drawLine(startX, startY, endX, endY, paint);
    }
    paint.setStyle(SkPaint::kFill_Style);

    canvas->restore();
}

// Create a simple noise texture for displacement
sk_sp<SkImage> createNoiseImage(int size) {
    auto surface = SkSurfaces::Raster(SkImageInfo::MakeN32Premul(size, size));
    if (!surface) return nullptr;

    auto* canvas = surface->getCanvas();
    SkPaint paint;
    paint.setAntiAlias(false);

    // Simple procedural noise pattern
    for (int y = 0; y < size; y += 4) {
        for (int x = 0; x < size; x += 4) {
            // Simple hash-based noise
            int hash = ((x * 374761393 + y * 668265263) ^ (x * y)) & 0xFF;
            uint8_t val = static_cast<uint8_t>(hash);
            paint.setColor(SkColorSetARGB(255, val, val, val));
            canvas->drawRect(SkRect::MakeXYWH(static_cast<float>(x),
                static_cast<float>(y), 4, 4), paint);
        }
    }

    return surface->makeImageSnapshot();
}

// Create color matrix for saturation adjustment
// saturation: 0 = grayscale, 1 = normal
SkColorMatrix makeSaturationMatrix(float saturation) {
    const float lumR = 0.2126f;
    const float lumG = 0.7152f;
    const float lumB = 0.0722f;

    float invSat = 1.0f - saturation;
    float R = lumR * invSat;
    float G = lumG * invSat;
    float B = lumB * invSat;

    float mat[20] = {
        R + saturation, G, B, 0, 0,
        R, G + saturation, B, 0, 0,
        R, G, B + saturation, 0, 0,
        0, 0, 0, 1, 0
    };
    SkColorMatrix matrix;
    matrix.setRowMajor(mat);
    return matrix;
}

// Create brightness adjustment matrix
SkColorMatrix makeBrightnessMatrix(float brightness) {
    float mat[20] = {
        1, 0, 0, 0, brightness,
        0, 1, 0, 0, brightness,
        0, 0, 1, 0, brightness,
        0, 0, 0, 1, 0
    };
    SkColorMatrix matrix;
    matrix.setRowMajor(mat);
    return matrix;
}

// Create contrast adjustment matrix
SkColorMatrix makeContrastMatrix(float contrast) {
    float t = (1.0f - contrast) * 0.5f;
    float mat[20] = {
        contrast, 0, 0, 0, t,
        0, contrast, 0, 0, t,
        0, 0, contrast, 0, t,
        0, 0, 0, 1, 0
    };
    SkColorMatrix matrix;
    matrix.setRowMajor(mat);
    return matrix;
}

// Sepia tone matrix
SkColorMatrix makeSepiaMatrix() {
    float mat[20] = {
        0.393f, 0.769f, 0.189f, 0, 0,
        0.349f, 0.686f, 0.168f, 0, 0,
        0.272f, 0.534f, 0.131f, 0, 0,
        0, 0, 0, 1, 0
    };
    SkColorMatrix matrix;
    matrix.setRowMajor(mat);
    return matrix;
}

// Invert colors matrix
SkColorMatrix makeInvertMatrix() {
    float mat[20] = {
        -1, 0, 0, 0, 1,
        0, -1, 0, 0, 1,
        0, 0, -1, 0, 1,
        0, 0, 0, 1, 0
    };
    SkColorMatrix matrix;
    matrix.setRowMajor(mat);
    return matrix;
}

// Hue rotation matrix (angle in radians)
SkColorMatrix makeHueRotateMatrix(float angle) {
    float c = std::cos(angle);
    float s = std::sin(angle);

    const float lumR = 0.213f;
    const float lumG = 0.715f;
    const float lumB = 0.072f;

    float mat[20] = {
        lumR + c * (1 - lumR) + s * (-lumR),
        lumG + c * (-lumG) + s * (-lumG),
        lumB + c * (-lumB) + s * (1 - lumB),
        0, 0,

        lumR + c * (-lumR) + s * 0.143f,
        lumG + c * (1 - lumG) + s * 0.140f,
        lumB + c * (-lumB) + s * (-0.283f),
        0, 0,

        lumR + c * (-lumR) + s * (-(1 - lumR)),
        lumG + c * (-lumG) + s * lumG,
        lumB + c * (1 - lumB) + s * lumB,
        0, 0,

        0, 0, 0, 1, 0
    };
    SkColorMatrix matrix;
    matrix.setRowMajor(mat);
    return matrix;
}

}  // anonymous namespace

BackdropDemo::BackdropDemo(mgfx::Context& ctx) : window_(ctx.windows()[0]) {
    // Create noise image for displacement
    noiseImage_ = createNoiseImage(256);

    // Set up the Skia render callback
#ifdef MGFX_HAS_GRAPHITE
    window_->setSkiaRenderCallback([this](SkCanvas* canvas) { onRender(canvas); });
#endif

    // Set up event callback
    window_->setEventCallback([this](const mgfx::Event& event) { onEvent(event); });

    printf("Backdrop Demo: %d filters available\n", kNumFilters);
    printf("  Use LEFT/RIGHT arrows to cycle through filters\n");
    printf("  Press SPACE to toggle background animation\n");
}

BackdropDemo::~BackdropDemo() = default;

void BackdropDemo::nextFilter() {
    selectedFilter = (selectedFilter + 1) % kNumFilters;
    printf("Filter %d/%d: %s\n", selectedFilter + 1, kNumFilters, kFilterNames[selectedFilter]);
}

void BackdropDemo::prevFilter() {
    selectedFilter = selectedFilter - 1;
    if (selectedFilter < 0) selectedFilter = kNumFilters - 1;
    printf("Filter %d/%d: %s\n", selectedFilter + 1, kNumFilters, kFilterNames[selectedFilter]);
}

sk_sp<SkImageFilter> BackdropDemo::createFilter(int filterIndex, float x, float y, float w, float h) {
    sk_sp<SkImageFilter> filter;

    switch (filterIndex) {
        case 0:  // Blur
            filter = SkImageFilters::Blur(blurSigma, blurSigma, nullptr);
            break;

        case 1:  // Drop Shadow
            filter = SkImageFilters::DropShadow(
                shadowOffsetX, shadowOffsetY,
                shadowBlur, shadowBlur,
                SkColorSetARGB(180, 0, 0, 0), nullptr);
            break;

        case 2:  // Grayscale
            filter = SkImageFilters::ColorFilter(
                SkColorFilters::Matrix(makeSaturationMatrix(saturation)), nullptr);
            break;

        case 3:  // Brightness
            filter = SkImageFilters::ColorFilter(
                SkColorFilters::Matrix(makeBrightnessMatrix(brightness)), nullptr);
            break;

        case 4:  // Contrast
            filter = SkImageFilters::ColorFilter(
                SkColorFilters::Matrix(makeContrastMatrix(contrast)), nullptr);
            break;

        case 5:  // Sepia
            filter = SkImageFilters::ColorFilter(
                SkColorFilters::Matrix(makeSepiaMatrix()), nullptr);
            break;

        case 6:  // Invert
            filter = SkImageFilters::ColorFilter(
                SkColorFilters::Matrix(makeInvertMatrix()), nullptr);
            break;

        case 7:  // Hue Rotate
            filter = SkImageFilters::ColorFilter(
                SkColorFilters::Matrix(makeHueRotateMatrix(animationTime_)), nullptr);
            break;

        case 8:  // Dilate
            filter = SkImageFilters::Dilate(
                static_cast<int>(dilateRadius),
                static_cast<int>(dilateRadius), nullptr);
            break;

        case 9:  // Erode
            filter = SkImageFilters::Erode(
                static_cast<int>(erodeRadius),
                static_cast<int>(erodeRadius), nullptr);
            break;

        case 10:  // Displacement Map
            if (noiseImage_) {
                filter = SkImageFilters::DisplacementMap(
                    SkColorChannel::kR, SkColorChannel::kG,
                    displaceScale,
                    SkImageFilters::Image(noiseImage_, SkFilterMode::kLinear),
                    nullptr);
            }
            break;

        case 11:  // Point Light Diffuse
            {
                SkPoint3 location = SkPoint3::Make(x + w / 2, y + h / 2, lightZ);
                filter = SkImageFilters::PointLitDiffuse(
                    location, SK_ColorWHITE, 1.0f, lightIntensity, nullptr);
            }
            break;

        case 12:  // Point Light Specular
            {
                SkPoint3 location = SkPoint3::Make(x + w / 2, y + h / 2, lightZ);
                filter = SkImageFilters::PointLitSpecular(
                    location, SK_ColorWHITE, 1.0f, lightIntensity, 8.0f, nullptr);
            }
            break;

        case 13:  // Spot Light Diffuse
            {
                SkPoint3 location = SkPoint3::Make(x + w / 2, y, lightZ);
                SkPoint3 target = SkPoint3::Make(x + w / 2, y + h, 0);
                filter = SkImageFilters::SpotLitDiffuse(
                    location, target, 2.0f, 30.0f,
                    SK_ColorWHITE, 1.0f, lightIntensity, nullptr);
            }
            break;

        case 14:  // Compose (Blur + Shadow)
            {
                auto blur = SkImageFilters::Blur(4.0f, 4.0f, nullptr);
                filter = SkImageFilters::DropShadow(
                    4, 4, 6, 6, SkColorSetARGB(150, 0, 0, 0), blur);
            }
            break;

        case 15:  // Blend Multiply
            {
                auto colorShader = SkShaders::Color(SkColorSetARGB(180, 255, 200, 100));
                auto colorFilter = SkImageFilters::Shader(colorShader);
                filter = SkImageFilters::Blend(SkBlendMode::kMultiply, colorFilter, nullptr);
            }
            break;

        case 16:  // Blend Screen
            {
                auto colorShader = SkShaders::Color(SkColorSetARGB(100, 100, 150, 255));
                auto colorFilter = SkImageFilters::Shader(colorShader);
                filter = SkImageFilters::Blend(SkBlendMode::kScreen, colorFilter, nullptr);
            }
            break;

        case 17:  // Matrix Transform
            {
                SkMatrix matrix;
                matrix.setRotate(15.0f * std::sin(animationTime_), x + w / 2, y + h / 2);
                matrix.postScale(1.1f, 0.9f, x + w / 2, y + h / 2);
                filter = SkImageFilters::MatrixTransform(matrix,
                    SkSamplingOptions(SkFilterMode::kLinear), nullptr);
            }
            break;

        case 18:  // Tile
            {
                SkRect src = SkRect::MakeXYWH(x + 10, y + 10, 80, 80);
                SkRect dst = SkRect::MakeXYWH(x, y, w, h);
                filter = SkImageFilters::Tile(src, dst, nullptr);
            }
            break;

        case 19:  // Magnifier
            {
                SkRect srcRect = SkRect::MakeXYWH(x + w * 0.25f, y + h * 0.25f,
                                                   w * 0.5f, h * 0.5f);
                filter = SkImageFilters::Magnifier(srcRect, 2.0f, w * 0.1f,
                    SkSamplingOptions(SkFilterMode::kLinear), nullptr);
            }
            break;

        case 20:  // Offset
            {
                float offsetX = 30.0f * std::sin(animationTime_ * 2.0f);
                float offsetY = 30.0f * std::cos(animationTime_ * 2.0f);
                filter = SkImageFilters::Offset(offsetX, offsetY, nullptr);
            }
            break;
    }

    return filter;
}

void BackdropDemo::onRender(SkCanvas* canvas) {
    // Use pixel dimensions for HiDPI
    float width = static_cast<float>(window_->pixelWidth());
    float height = static_cast<float>(window_->pixelHeight());
    float scale = window_->displayScale();

    // Clear background
    canvas->clear(SkColorSetRGB(20, 20, 30));

    // Calculate filter panel area (with margins for UI text)
    const float topMargin = 70.0f * scale;
    const float bottomMargin = 60.0f * scale;
    const float sideMargin = 30.0f * scale;
    float panelX = sideMargin;
    float panelY = topMargin;
    float panelW = width - sideMargin * 2;
    float panelH = height - topMargin - bottomMargin;

    // Animation time for background
    float time = animateBackground ? animationTime_ : 0.0f;

    // Create and apply the current filter
    SkRect panelRect = SkRect::MakeXYWH(panelX, panelY, panelW, panelH);
    sk_sp<SkImageFilter> filter = createFilter(selectedFilter, panelX, panelY, panelW, panelH);

    // Draw filtered region with rounded rectangle clip
    SkRRect clipRRect = SkRRect::MakeRectXY(panelRect, 16 * scale, 16 * scale);

    // For Drop Shadow (case 1), apply shadow filter to objects inside the panel
    if (selectedFilter == 1) {
        // Draw the colorful background first
        canvas->save();
        canvas->clipRRect(clipRRect, true);
        drawColorfulShapes(canvas, width, height, time);
        canvas->restore();

        // Draw shapes with drop shadows on top
        // Use a dark semi-transparent shadow that's visible on any background
        canvas->save();
        canvas->clipRRect(clipRRect, true);

        SkPaint shapePaint;
        shapePaint.setAntiAlias(true);
        shapePaint.setImageFilter(SkImageFilters::DropShadow(
            shadowOffsetX * scale, shadowOffsetY * scale,
            shadowBlur * scale, shadowBlur * scale,
            SkColorSetARGB(220, 0, 0, 0), nullptr));

        // Draw circles with shadows
        float cx = panelX + panelW * 0.25f;
        float cy = panelY + panelH * 0.4f;
        shapePaint.setColor(SkColorSetRGB(100, 230, 120));
        canvas->drawCircle(cx, cy, 60 * scale, shapePaint);

        cx = panelX + panelW * 0.5f;
        cy = panelY + panelH * 0.35f;
        shapePaint.setColor(SkColorSetRGB(120, 180, 255));
        canvas->drawCircle(cx, cy, 80 * scale, shapePaint);

        cx = panelX + panelW * 0.75f;
        cy = panelY + panelH * 0.45f;
        shapePaint.setColor(SkColorSetRGB(255, 160, 100));
        canvas->drawCircle(cx, cy, 70 * scale, shapePaint);

        // Draw rectangles with shadows
        shapePaint.setColor(SkColorSetRGB(220, 120, 220));
        canvas->drawRoundRect(SkRect::MakeXYWH(
            panelX + panelW * 0.15f, panelY + panelH * 0.6f,
            100 * scale, 80 * scale), 10 * scale, 10 * scale, shapePaint);

        shapePaint.setColor(SkColorSetRGB(255, 220, 100));
        canvas->drawRoundRect(SkRect::MakeXYWH(
            panelX + panelW * 0.55f, panelY + panelH * 0.55f,
            120 * scale, 100 * scale), 10 * scale, 10 * scale, shapePaint);

        canvas->restore();
    } else {
        // All other filters: apply via saveLayer
        canvas->save();
        canvas->clipRRect(clipRRect, true);

        SkPaint layerPaint;
        layerPaint.setImageFilter(filter);
        canvas->saveLayer(&panelRect, &layerPaint);

        // Draw background content that will be filtered
        drawColorfulShapes(canvas, width, height, time);

        canvas->restore();  // restore saveLayer
        canvas->restore();  // restore clip
    }

    // Draw panel border
    SkPaint borderPaint;
    borderPaint.setStyle(SkPaint::kStroke_Style);
    borderPaint.setColor(SkColorSetARGB(200, 255, 255, 255));
    borderPaint.setStrokeWidth(2.0f * scale);
    borderPaint.setAntiAlias(true);
    canvas->drawRRect(clipRRect, borderPaint);

    // Draw text labels using ParagraphBuilder (proper font support)
#ifdef MGFX_HAS_SKPARAGRAPH
    {
        // Title: Filter name
        char info[256];
        snprintf(info, sizeof(info), "Filter %d/%d: %s",
                 selectedFilter + 1, kNumFilters, kFilterNames[selectedFilter]);

        mgfx::TextStyleSpan titleStyle;
        titleStyle.fontSize = 24.0f * scale;
        titleStyle.color = 0xFFFFFFFF;  // White

        mgfx::ParagraphBuilder builder;
        builder.pushStyle(titleStyle);
        builder.addText(info);
        auto para = builder.build();
        para->layout(width);
        para->paint(canvas, 40 * scale, 20 * scale);
    }
    {
        // Instructions at bottom
        mgfx::TextStyleSpan instrStyle;
        instrStyle.fontSize = 16.0f * scale;
        instrStyle.color = 0xFFAAAAAA;  // Gray

        mgfx::ParagraphBuilder builder;
        builder.pushStyle(instrStyle);
        builder.addText("LEFT/RIGHT: Change filter | SPACE: Toggle animation");
        auto para = builder.build();
        para->layout(width);
        para->paint(canvas, 40 * scale, height - 40 * scale);
    }
#endif

    // Update animation
    animationTime_ += 0.016f;
}

void BackdropDemo::onEvent(const mgfx::Event& event) {
    switch (event.type) {
        case mgfx::Event::Type::Quit:
        case mgfx::Event::Type::WindowCloseRequested:
            shouldClose_ = true;
            break;
        case mgfx::Event::Type::KeyDown:
            if (event.key.keycode == SDLK_ESCAPE) {
                shouldClose_ = true;
            } else if (event.key.keycode == SDLK_SPACE) {
                animateBackground = !animateBackground;
            } else if (event.key.keycode == SDLK_LEFT) {
                prevFilter();
            } else if (event.key.keycode == SDLK_RIGHT) {
                nextFilter();
            }
            break;
        default:
            break;
    }
}
