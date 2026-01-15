#include "bevel_emboss_demo.h"
#include "skia_utils.h"

// Skia headers
#include "include/core/SkCanvas.h"
#include "include/core/SkColor.h"
#include "include/core/SkFont.h"
#include "include/core/SkFontMgr.h"
#include "include/core/SkFontStyle.h"
#include "include/core/SkImage.h"
#include "include/core/SkMatrix.h"
#include "include/core/SkPaint.h"
#include "include/core/SkPath.h"
#include "include/core/SkPathBuilder.h"
#include "include/core/SkRRect.h"
#include "include/core/SkSamplingOptions.h"
#include "include/core/SkSurface.h"
#include "include/core/SkTypeface.h"
#include "include/effects/SkGradientShader.h"
#include "include/gpu/graphite/Image.h"
#include "include/gpu/graphite/Surface.h"

// Platform-specific font manager includes
#ifdef __APPLE__
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wimport-preprocessor-directive-pedantic"
#include "include/ports/SkFontMgr_mac_ct.h"
#pragma clang diagnostic pop
#elif defined(_WIN32)
#include "include/ports/SkTypeface_win.h"
#elif defined(__linux__)
#include "include/ports/SkFontMgr_fontconfig.h"
#endif

// SDL for key codes
#include <SDL3/SDL_keycode.h>

#include <cmath>
#include <cstdio>

using mgfx::drawText;

namespace {

sk_sp<SkFontMgr> getFontMgr() {
#ifdef __APPLE__
    return SkFontMgr_New_CoreText(nullptr);
#elif defined(_WIN32)
    return SkFontMgr_New_DirectWrite();
#elif defined(__linux__)
    return SkFontMgr_New_FontConfig(nullptr, nullptr);
#else
    return SkFontMgr::RefEmpty();
#endif
}

}  // namespace

// SkSL shader for bevel and emboss effect
// Uses Sobel operator to estimate surface normal from luminance,
// then applies directional lighting for highlight/shadow
static const char* kBevelEmbossShader = R"(
uniform shader content;
uniform float2 iResolution;
uniform float angle;          // light angle in radians
uniform float altitude;       // light altitude (elevation) in radians
uniform float depth;          // bevel depth multiplier
uniform float sampleSize;     // sample offset radius in pixels
uniform float soften;         // softness factor (0-1)
uniform float3 highlightColor;
uniform float3 shadowColor;
uniform float highlightOpacity;
uniform float shadowOpacity;
uniform int style;            // 0=outer, 1=inner, 2=emboss, 3=pillow

// Convert RGB to luminance
float getLuma(vec4 c) {
    return dot(c.rgb, vec3(0.299, 0.587, 0.114));
}

vec4 main(vec2 fragCoord) {
    vec4 original = content.eval(fragCoord);
    float alpha = original.a;

    // Skip fully transparent pixels for outer bevel
    if (alpha < 0.01 && style == 0) {
        return original;
    }

    // Light vector from angle and altitude
    vec3 lightVec = normalize(vec3(
        cos(angle) * cos(altitude),
        sin(angle) * cos(altitude),
        sin(altitude)
    ));

    // Sample offset in pixels
    float r = max(1.0, sampleSize);

    // Sample neighboring pixels to estimate surface gradient (Sobel kernel)
    // content.eval() uses pixel coordinates directly in SkSL
    float tl = getLuma(content.eval(fragCoord + vec2(-r, -r)));
    float t  = getLuma(content.eval(fragCoord + vec2(0, -r)));
    float tr = getLuma(content.eval(fragCoord + vec2(r, -r)));
    float l  = getLuma(content.eval(fragCoord + vec2(-r, 0)));
    float rc = getLuma(content.eval(fragCoord + vec2(r, 0)));
    float bl = getLuma(content.eval(fragCoord + vec2(-r, r)));
    float b  = getLuma(content.eval(fragCoord + vec2(0, r)));
    float br = getLuma(content.eval(fragCoord + vec2(r, r)));

    // For alpha-based bevel (shape edges), use alpha instead of luminance
    if (style == 0 || style == 1) {
        tl = content.eval(fragCoord + vec2(-r, -r)).a;
        t  = content.eval(fragCoord + vec2(0, -r)).a;
        tr = content.eval(fragCoord + vec2(r, -r)).a;
        l  = content.eval(fragCoord + vec2(-r, 0)).a;
        rc = content.eval(fragCoord + vec2(r, 0)).a;
        bl = content.eval(fragCoord + vec2(-r, r)).a;
        b  = content.eval(fragCoord + vec2(0, r)).a;
        br = content.eval(fragCoord + vec2(r, r)).a;
    }

    // Sobel operator for gradient estimation
    float dX = (tr + 2.0*rc + br) - (tl + 2.0*l + bl);
    float dY = (bl + 2.0*b + br) - (tl + 2.0*t + tr);

    // Compute surface normal from height differences
    vec3 normal = normalize(vec3(dX * depth, dY * depth, 1.0));

    // Diffuse lighting calculation
    float diffuse = dot(normal, lightVec);

    // Apply softening - blend toward neutral gray
    diffuse = mix(diffuse, diffuse * 0.5 + 0.5, soften);

    // Separate into highlight and shadow components
    float highlight = max(0.0, diffuse - 0.5) * 2.0;
    float shadow = max(0.0, 0.5 - diffuse) * 2.0;

    // Pillow emboss - invert effect at edges
    if (style == 3) {
        float edge = 1.0 - smoothstep(0.0, 0.3, alpha) * smoothstep(0.0, 0.3, 1.0 - alpha);
        float temp = highlight;
        highlight = mix(highlight, shadow, edge);
        shadow = mix(shadow, temp, edge);
    }

    // Inner bevel - invert the effect
    if (style == 1) {
        float temp = highlight;
        highlight = shadow;
        shadow = temp;
    }

    // Blend highlight and shadow onto original color
    vec3 result = original.rgb;
    result = mix(result, highlightColor, highlight * highlightOpacity);
    result = mix(result, shadowColor, shadow * shadowOpacity);

    return vec4(result, alpha);
}
)";

namespace {

const char* styleToString(BevelStyle style) {
    switch (style) {
        case BevelStyle::OuterBevel: return "Outer Bevel";
        case BevelStyle::InnerBevel: return "Inner Bevel";
        case BevelStyle::Emboss:     return "Emboss";
        case BevelStyle::Pillow:     return "Pillow Emboss";
    }
    return "Unknown";
}

}  // namespace

BevelEmbossDemo::BevelEmbossDemo(mgfx::Context& ctx) : window_(ctx.windows()[0]) {
    // Initialize mouse position to center
    mouseX_ = static_cast<float>(window_->width()) / 2.0f;
    mouseY_ = static_cast<float>(window_->height()) / 2.0f;

    compileShaders();

    // Set up the Skia render callback
#ifdef MGFX_HAS_GRAPHITE
    window_->setSkiaRenderCallback([this](SkCanvas* canvas) { onRender(canvas); });
#endif

    // Set up event callback
    window_->setEventCallback([this](const mgfx::Event& event) { onEvent(event); });
}

BevelEmbossDemo::~BevelEmbossDemo() = default;

void BevelEmbossDemo::compileShaders() {
    auto result = mgfx::RuntimeShader::MakeShader(kBevelEmbossShader);
    if (result.ok()) {
        bevelShader_ = std::move(*result);
        shaderError_.clear();
        printf("Bevel/emboss shader compiled successfully\n");
        printf("Uniforms:\n");
        for (const auto& u : bevelShader_.uniforms()) {
            printf("  %s (type=%d)\n", u.name.c_str(), static_cast<int>(u.type));
        }
    } else {
        shaderError_ = result.error;
        printf("Shader compilation failed: %s\n", result.error.c_str());
    }
}

void BevelEmbossDemo::createSourceImage(SkCanvas* canvas) {
    // Get dimensions
    float width = static_cast<float>(window_->pixelWidth());
    float height = static_cast<float>(window_->pixelHeight());

    // Create an offscreen surface for the source content
    auto* recorder = canvas->recorder();
    if (!recorder) {
        printf("No recorder available for offscreen surface\n");
        return;
    }

    SkImageInfo info = SkImageInfo::MakeN32Premul(
        static_cast<int>(width), static_cast<int>(height));
    auto surface = SkSurfaces::RenderTarget(recorder, info);
    if (!surface) {
        printf("Failed to create offscreen surface\n");
        return;
    }

    SkCanvas* offCanvas = surface->getCanvas();

    // Clear with medium gray background
    offCanvas->clear(SkColorSetRGB(128, 128, 128));

    SkPaint paint;
    paint.setAntiAlias(true);

    // Draw various shapes with different colors to demonstrate the effect

    // Large rounded rectangle
    paint.setColor(SkColorSetRGB(70, 130, 180));  // Steel blue
    SkRRect rrect;
    rrect.setRectXY(SkRect::MakeXYWH(50, 50, 300, 200), 20, 20);
    offCanvas->drawRRect(rrect, paint);

    // Circle
    paint.setColor(SkColorSetRGB(220, 100, 80));  // Coral
    offCanvas->drawCircle(500, 150, 80, paint);

    // Star shape
    paint.setColor(SkColorSetRGB(255, 200, 50));  // Gold
    SkPathBuilder starBuilder;
    float cx = 200, cy = 400;
    float outerR = 80, innerR = 35;
    for (int i = 0; i < 10; i++) {
        float r = (i % 2 == 0) ? outerR : innerR;
        float angle = static_cast<float>(i) * 3.14159f / 5.0f - 3.14159f / 2.0f;
        float x = cx + r * std::cos(angle);
        float y = cy + r * std::sin(angle);
        if (i == 0) {
            starBuilder.moveTo(x, y);
        } else {
            starBuilder.lineTo(x, y);
        }
    }
    starBuilder.close();
    offCanvas->drawPath(starBuilder.detach(), paint);

    // Heart shape
    paint.setColor(SkColorSetRGB(220, 60, 100));  // Pink-red
    SkPathBuilder heartBuilder;
    float hx = 500, hy = 380;
    float scale = 2.5f;
    heartBuilder.moveTo(hx, hy + 30 * scale);
    heartBuilder.cubicTo(hx, hy + 27 * scale, hx - 5 * scale, hy + 20 * scale, hx - 25 * scale, hy + 20 * scale);
    heartBuilder.cubicTo(hx - 55 * scale, hy + 20 * scale, hx - 55 * scale, hy + 47.5f * scale, hx - 55 * scale, hy + 47.5f * scale);
    heartBuilder.cubicTo(hx - 55 * scale, hy + 65 * scale, hx - 35 * scale, hy + 82 * scale, hx, hy + 100 * scale);
    heartBuilder.cubicTo(hx + 35 * scale, hy + 82 * scale, hx + 55 * scale, hy + 65 * scale, hx + 55 * scale, hy + 47.5f * scale);
    heartBuilder.cubicTo(hx + 55 * scale, hy + 47.5f * scale, hx + 55 * scale, hy + 20 * scale, hx + 25 * scale, hy + 20 * scale);
    heartBuilder.cubicTo(hx + 10 * scale, hy + 20 * scale, hx, hy + 27 * scale, hx, hy + 30 * scale);
    heartBuilder.close();
    offCanvas->drawPath(heartBuilder.detach(), paint);

    // Text "MGFX"
    paint.setColor(SkColorSetRGB(60, 60, 80));
    SkFont font;
    auto fontMgr = getFontMgr();
    auto typeface = fontMgr->matchFamilyStyle("Arial", SkFontStyle::Bold());
    if (typeface) {
        font.setTypeface(typeface);
    }
    font.setSize(120);
    offCanvas->drawString("MGFX", 180, height - 80, font, paint);

    // Flush and snapshot
    sourceImage_ = surface->makeImageSnapshot();
    if (sourceImage_) {
        // Create shader from image
        SkSamplingOptions sampling(SkFilterMode::kLinear);
        sourceShader_ = sourceImage_->makeShader(
            SkTileMode::kClamp, SkTileMode::kClamp, sampling);
    }
}

void BevelEmbossDemo::nextStyle() {
    int s = static_cast<int>(style_);
    s = (s + 1) % 4;
    style_ = static_cast<BevelStyle>(s);
    printf("Style: %s\n", styleToString(style_));
}

void BevelEmbossDemo::prevStyle() {
    int s = static_cast<int>(style_);
    s = (s + 3) % 4;  // -1 mod 4
    style_ = static_cast<BevelStyle>(s);
    printf("Style: %s\n", styleToString(style_));
}

void BevelEmbossDemo::onRender(SkCanvas* canvas) {
    float width = static_cast<float>(window_->pixelWidth());
    float height = static_cast<float>(window_->pixelHeight());

    // Clear background
    canvas->clear(SkColorSetRGB(40, 40, 45));

    animationTime_ += 0.016f;

    // Recreate source image if needed (or first frame)
    if (!sourceImage_) {
        createSourceImage(canvas);
    }

    if (!shaderError_.empty()) {
        drawText(canvas, "Shader Error:", 20, 50, 24, SK_ColorRED);
        drawText(canvas, shaderError_.c_str(), 20, 80, 16, SK_ColorWHITE);
        return;
    }

    if (!bevelShader_.isValid() || !sourceShader_) {
        drawText(canvas, "Initializing...", 20, 50, 24, SK_ColorWHITE);
        return;
    }

    // Calculate light angle from mouse position (interactive)
    // Mouse controls light direction when dragging
    if (isDragging_) {
        float centerX = width / 2.0f;
        float centerY = height / 2.0f;
        float dx = mouseX_ * window_->displayScale() - centerX;
        float dy = mouseY_ * window_->displayScale() - centerY;
        lightAngle_ = std::atan2(-dy, dx) * 180.0f / 3.14159f;
    }

    // Set up uniforms
    mgfx::UniformData uniforms;
    uniforms.set("iResolution", width, height);

    // Convert degrees to radians
    float angleRad = lightAngle_ * 3.14159f / 180.0f;
    float altitudeRad = lightAltitude_ * 3.14159f / 180.0f;

    uniforms.set("angle", angleRad);
    uniforms.set("altitude", altitudeRad);
    uniforms.set("depth", depth_);
    uniforms.set("sampleSize", size_);
    uniforms.set("soften", soften_);
    uniforms.set("highlightColor", 1.0f, 1.0f, 1.0f);  // White highlights
    uniforms.set("shadowColor", 0.0f, 0.0f, 0.0f);     // Black shadows
    uniforms.set("highlightOpacity", highlightOpacity_);
    uniforms.set("shadowOpacity", shadowOpacity_);
    uniforms.set("style", static_cast<int>(style_));

    // Create shader with source image as child
    std::unordered_map<std::string, sk_sp<SkShader>> children;
    children["content"] = sourceShader_;

    auto shader = bevelShader_.makeShader(uniforms, children);
    if (shader) {
        SkPaint paint;
        paint.setShader(shader);
        canvas->drawRect(SkRect::MakeWH(width, height), paint);
    }

    // Draw UI overlay
    float scale = window_->displayScale();

    canvas->save();
    canvas->scale(scale, scale);

    char info[256];
    snprintf(info, sizeof(info), "Style: %s | Angle: %.0f | Depth: %.1f | Size: %.1f",
             styleToString(style_), lightAngle_, depth_, size_);
    drawText(canvas, info, 20, 30, 18, SK_ColorWHITE);

    // Draw light direction indicator
    float indicatorX = window_->width() - 80.0f;
    float indicatorY = 60.0f;
    float indicatorR = 40.0f;

    SkPaint indicatorPaint;
    indicatorPaint.setAntiAlias(true);
    indicatorPaint.setStyle(SkPaint::kStroke_Style);
    indicatorPaint.setColor(SkColorSetARGB(128, 255, 255, 255));
    indicatorPaint.setStrokeWidth(2);
    canvas->drawCircle(indicatorX, indicatorY, indicatorR, indicatorPaint);

    // Light direction arrow
    float arrowAngle = lightAngle_ * 3.14159f / 180.0f;
    float arrowX = indicatorX + indicatorR * 0.8f * std::cos(arrowAngle);
    float arrowY = indicatorY - indicatorR * 0.8f * std::sin(arrowAngle);

    indicatorPaint.setStyle(SkPaint::kFill_Style);
    indicatorPaint.setColor(SkColorSetRGB(255, 220, 100));
    canvas->drawCircle(arrowX, arrowY, 8, indicatorPaint);

    // Instructions
    float instructY = window_->height() - 20.0f;
    drawText(canvas, "LEFT/RIGHT: Style | UP/DOWN: Depth | +/-: Size | Drag: Light direction",
             20, instructY, 14, SK_ColorGRAY);

    canvas->restore();
}

void BevelEmbossDemo::onEvent(const mgfx::Event& event) {
    switch (event.type) {
        case mgfx::Event::Type::Quit:
        case mgfx::Event::Type::WindowCloseRequested:
            shouldClose_ = true;
            break;

        case mgfx::Event::Type::KeyDown:
            if (event.key.keycode == SDLK_ESCAPE) {
                shouldClose_ = true;
            } else if (event.key.keycode == SDLK_LEFT) {
                prevStyle();
            } else if (event.key.keycode == SDLK_RIGHT) {
                nextStyle();
            } else if (event.key.keycode == SDLK_UP) {
                depth_ = std::min(10.0f, depth_ + 0.5f);
                printf("Depth: %.1f\n", depth_);
            } else if (event.key.keycode == SDLK_DOWN) {
                depth_ = std::max(0.5f, depth_ - 0.5f);
                printf("Depth: %.1f\n", depth_);
            } else if (event.key.keycode == SDLK_EQUALS || event.key.keycode == SDLK_PLUS) {
                size_ = std::min(20.0f, size_ + 1.0f);
                printf("Size: %.1f\n", size_);
            } else if (event.key.keycode == SDLK_MINUS) {
                size_ = std::max(1.0f, size_ - 1.0f);
                printf("Size: %.1f\n", size_);
            } else if (event.key.keycode == SDLK_S) {
                soften_ = soften_ > 0.5f ? 0.0f : 1.0f;
                printf("Soften: %.1f\n", soften_);
            }
            break;

        case mgfx::Event::Type::MouseMotion:
            mouseX_ = event.motion.x;
            mouseY_ = event.motion.y;
            break;

        case mgfx::Event::Type::MouseButtonDown:
            if (event.button.button == 1) {
                isDragging_ = true;
            }
            break;

        case mgfx::Event::Type::MouseButtonUp:
            if (event.button.button == 1) {
                isDragging_ = false;
            }
            break;

        case mgfx::Event::Type::WindowResized:
            // Clear cached image on resize
            sourceImage_ = nullptr;
            sourceShader_ = nullptr;
            break;

        default:
            break;
    }
}
