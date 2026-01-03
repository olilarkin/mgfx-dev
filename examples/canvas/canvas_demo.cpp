#include "canvas_demo.h"
#include "mgfx_canvas.h"

#include "include/core/SkImage.h"

#include <cmath>
#include <iostream>

CanvasDemo::CanvasDemo(mgfx::Context& ctx)
    : ctx_(ctx), resources_("examples/canvas/resources") {
#ifdef MGFX_HAS_GRAPHITE
    ctx_.setSkiaRenderCallback([this](SkCanvas* canvas) {
        onRender(canvas);
    });
#endif

    ctx_.setEventCallback([this](const mgfx::Event& event) {
        onEvent(event);
    });

    // Resources will be loaded on first render when window is available
}

CanvasDemo::~CanvasDemo() = default;

void CanvasDemo::loadResources() {
    if (resourcesLoaded_) return;

    // Get display scale from the primary window
    auto* window = ctx_.primaryWindow();
    if (!window) return;

    displayScale_ = window->displayScale();
    std::cout << "Display scale: " << displayScale_ << "x\n";

    // Load UI assets with HiDPI support
    knobFilmstrip_ = resources_.loadScaledImage("res://img/knob.png", displayScale_);
    knobRotate_ = resources_.loadScaledImage("res://img/knob-rotate.png", displayScale_);
    buttonFilmstrip_ = resources_.loadScaledImage("res://img/button.png", displayScale_);
    sliderTrack_ = resources_.loadScaledImage("res://img/slider-track.png", displayScale_);
    sliderHandle_ = resources_.loadScaledImage("res://img/slider-handle.png", displayScale_);
    switchImg_ = resources_.loadScaledImage("res://img/switch.png", displayScale_);

    // Log loaded resources
    std::cout << "Loaded resources:\n";
    if (knobFilmstrip_)
        std::cout << "  knob: " << knobFilmstrip_.width() << "x" << knobFilmstrip_.height()
                  << " (scale " << knobFilmstrip_.scale << "x)\n";
    if (knobRotate_)
        std::cout << "  knob-rotate: " << knobRotate_.width() << "x" << knobRotate_.height()
                  << " (scale " << knobRotate_.scale << "x)\n";
    if (buttonFilmstrip_)
        std::cout << "  button: " << buttonFilmstrip_.width() << "x" << buttonFilmstrip_.height()
                  << " (scale " << buttonFilmstrip_.scale << "x)\n";
    if (sliderTrack_)
        std::cout << "  slider-track: " << sliderTrack_.width() << "x" << sliderTrack_.height()
                  << " (scale " << sliderTrack_.scale << "x)\n";
    if (sliderHandle_)
        std::cout << "  slider-handle: " << sliderHandle_.width() << "x" << sliderHandle_.height()
                  << " (scale " << sliderHandle_.scale << "x)\n";
    if (switchImg_)
        std::cout << "  switch: " << switchImg_.width() << "x" << switchImg_.height()
                  << " (scale " << switchImg_.scale << "x)\n";

#ifdef MGFX_HAS_SVG
    // Load SVG assets (resolution-independent)
    svgKnob_ = resources_.loadSVG("res://svg/vector-knob.svg");
    svgSliderTrack_ = resources_.loadSVG("res://svg/slider-track.svg");
    svgSliderHandle_ = resources_.loadSVG("res://svg/slider-handle.svg");

    std::cout << "SVG resources:\n";
    if (svgKnob_)
        std::cout << "  vector-knob: " << svgKnob_.intrinsicWidth() << "x" << svgKnob_.intrinsicHeight() << "\n";
    if (svgSliderTrack_)
        std::cout << "  slider-track: " << svgSliderTrack_.intrinsicWidth() << "x" << svgSliderTrack_.intrinsicHeight() << "\n";
    if (svgSliderHandle_)
        std::cout << "  slider-handle: " << svgSliderHandle_.intrinsicWidth() << "x" << svgSliderHandle_.intrinsicHeight() << "\n";
#endif

    resourcesLoaded_ = true;
}

void CanvasDemo::onRender(SkCanvas* skCanvas) {
    // Load resources on first render
    loadResources();

    mgfx::Canvas2D ctx(skCanvas);

    float w = static_cast<float>(ctx.width());
    float h = static_cast<float>(ctx.height());

    // Clear with dark background
    auto bgGradient = ctx.createLinearGradient(0, 0, 0, h);
    bgGradient.addColorStop(0.0f, "#1a1a2e");
    bgGradient.addColorStop(1.0f, "#16213e");
    ctx.setFillStyle(bgGradient);
    ctx.fillRect(0, 0, w, h);

    // Update animation
    animationTime_ += 0.016f;

    // Animate values for demo
    knobValue_ = 0.5f + 0.5f * std::sin(animationTime_ * 0.5f);
    sliderValue_ = 0.5f + 0.5f * std::sin(animationTime_ * 0.7f);
    switchState_ = std::fmod(animationTime_, 2.0f) > 1.0f;

    float margin = 40.0f;

    // Title
    ctx.setFont("24px sans-serif");
    ctx.setFillStyle("#ffffff");
    ctx.setTextAlign(mgfx::TextAlign::Left);
    ctx.fillText("MGFX Resource Manager Demo", margin, margin + 24);

    ctx.setFont("14px sans-serif");
    ctx.setFillStyle("#888888");
    std::string scaleInfo = "HiDPI support - Display scale: " + std::to_string(displayScale_) + "x";
    ctx.fillText(scaleInfo.c_str(), margin, margin + 50);

    float rowY = margin + 90;

    // === Row 1: Knob filmstrip ===
    if (knobFilmstrip_) {
        ctx.setFillStyle("#ffffff");
        ctx.fillText("Knob (filmstrip)", margin, rowY);

        // Use logical dimensions for layout
        float knobSize = static_cast<float>(knobFilmstrip_.width());  // Logical size (48 for both 1x and 2x)
        float frameW = knobSize;
        float frameH = knobSize;
        int totalFrames = knobFilmstrip_.image->height() / knobFilmstrip_.image->width();
        int frame = static_cast<int>(knobValue_ * (totalFrames - 1));

        // Source rect in pixel coordinates (actual image pixels)
        float srcY = frame * frameH * knobFilmstrip_.scale;
        float srcH = frameH * knobFilmstrip_.scale;
        float srcW = frameW * knobFilmstrip_.scale;

        // Draw at 2x logical size for visibility
        float drawSize = knobSize * 2;
        ctx.drawImage(knobFilmstrip_.get(),
                      0, srcY, srcW, srcH,           // source rect (pixel coords)
                      margin, rowY + 20, drawSize, drawSize);  // dest rect (logical coords)

        // Draw value indicator
        ctx.setFillStyle("#00ff88");
        ctx.fillText(("Value: " + std::to_string(static_cast<int>(knobValue_ * 100)) + "%").c_str(),
                     margin + drawSize + 20, rowY + 60);
    }

    // === Row 1: Knob rotate ===
    if (knobRotate_) {
        float knobX = margin + 200;
        ctx.setFillStyle("#ffffff");
        ctx.fillText("Knob (rotation)", knobX, rowY);

        float knobSize = static_cast<float>(knobRotate_.width());  // Logical size
        float centerX = knobX + knobSize / 2;
        float centerY = rowY + 20 + knobSize / 2;

        ctx.save();
        ctx.translate(centerX, centerY);
        float angle = (knobValue_ - 0.5f) * 2.0f * 2.356f;
        ctx.rotate(angle);
        ctx.drawImage(knobRotate_.get(),
                      -knobSize / 2, -knobSize / 2, knobSize, knobSize);
        ctx.restore();
    }

    // === Row 1: Button filmstrip ===
    if (buttonFilmstrip_) {
        float btnX = margin + 380;
        ctx.setFillStyle("#ffffff");
        ctx.fillText("Button (states)", btnX, rowY);

        float btnSize = static_cast<float>(buttonFilmstrip_.width());  // Logical size (50)
        int totalFrames = buttonFilmstrip_.image->height() / buttonFilmstrip_.image->width();

        // Draw a few frames to show the states
        for (int i = 0; i < 4; i++) {
            int frame = i * (totalFrames / 4);
            if (frame >= totalFrames) frame = totalFrames - 1;

            float srcY = frame * btnSize * buttonFilmstrip_.scale;
            float srcH = btnSize * buttonFilmstrip_.scale;
            float srcW = btnSize * buttonFilmstrip_.scale;

            ctx.drawImage(buttonFilmstrip_.get(),
                          0, srcY, srcW, srcH,
                          btnX + i * (btnSize + 10), rowY + 20, btnSize, btnSize);
        }
    }

    rowY += 160;

    // === Row 2: Slider ===
    if (sliderTrack_ && sliderHandle_) {
        ctx.setFillStyle("#ffffff");
        ctx.fillText("Slider", margin, rowY);

        float trackW = static_cast<float>(sliderTrack_.width());
        float trackH = static_cast<float>(sliderTrack_.height());
        float handleW = static_cast<float>(sliderHandle_.width());
        float handleH = static_cast<float>(sliderHandle_.height());

        // Draw track
        float trackX = margin;
        float trackY = rowY + 20;
        ctx.drawImage(sliderTrack_.get(), trackX, trackY, trackW, trackH);

        // Draw handle at current value
        float handleRange = trackH - handleH;
        float handleY = trackY + (1.0f - sliderValue_) * handleRange;
        float handleX = trackX + (trackW - handleW) / 2;
        ctx.drawImage(sliderHandle_.get(), handleX, handleY, handleW, handleH);

        // Value text
        ctx.setFillStyle("#00ff88");
        ctx.fillText(("Value: " + std::to_string(static_cast<int>(sliderValue_ * 100)) + "%").c_str(),
                     margin + trackW + 20, rowY + trackH / 2);
    }

    // === Row 2: Switch ===
    if (switchImg_) {
        float switchX = margin + 150;
        ctx.setFillStyle("#ffffff");
        ctx.fillText("Switch", switchX, rowY);

        float frameW = static_cast<float>(switchImg_.width()) / 2;  // Two states side by side
        float frameH = static_cast<float>(switchImg_.height());
        float srcX = switchState_ ? frameW * switchImg_.scale : 0;

        ctx.drawImage(switchImg_.get(),
                      srcX, 0, frameW * switchImg_.scale, frameH * switchImg_.scale,
                      switchX, rowY + 20, frameW * 2, frameH * 2);  // Draw at 2x

        ctx.setFillStyle(switchState_ ? "#00ff88" : "#ff4444");
        ctx.fillText(switchState_ ? "ON" : "OFF", switchX + 80, rowY + 50);
    }

    rowY += 140;

    // === Row 3: Info panel ===
    ctx.setFillStyle("rgba(255, 255, 255, 0.1)");
    ctx.fillRect(margin, rowY, w - 2 * margin, 100);

    ctx.setFont("16px sans-serif");
    ctx.setFillStyle("#ffffff");
    ctx.fillText("Resource Loading Info", margin + 20, rowY + 30);

    ctx.setFont("13px sans-serif");
    ctx.setFillStyle("#aaaaaa");

    std::string cacheInfo = "Cached images: " + std::to_string(resources_.cacheCount());
    ctx.fillText(cacheInfo.c_str(), margin + 20, rowY + 55);

    ctx.fillText("Base path: examples/canvas/resources", margin + 20, rowY + 75);

#ifdef MGFX_EMBEDDED_RESOURCES
    ctx.setFillStyle("#00ff88");
    ctx.fillText("Mode: Embedded resources", margin + 300, rowY + 55);
#else
    ctx.setFillStyle("#ffaa00");
    ctx.fillText("Mode: File system loading", margin + 300, rowY + 55);
#endif

#ifdef MGFX_HAS_SVG
    rowY += 120;

    // === Row 4: SVG Controls ===
    ctx.setFont("16px sans-serif");
    ctx.setFillStyle("#ffffff");
    ctx.fillText("SVG Controls (Resolution Independent)", margin, rowY);

    rowY += 30;

    // SVG Knob with rotation
    if (svgKnob_) {
        ctx.setFont("14px sans-serif");
        ctx.setFillStyle("#aaaaaa");
        ctx.fillText("SVG Knob", margin, rowY);

        // Draw at multiple sizes to show scalability
        float sizes[] = {32, 48, 64, 96};
        float xOffset = margin;
        for (float size : sizes) {
            float centerX = xOffset + size / 2;
            float centerY = rowY + 20 + size / 2;

            ctx.save();
            ctx.translate(centerX, centerY);
            float angle = (knobValue_ - 0.5f) * 2.0f * 2.356f;
            ctx.rotate(angle);
            ctx.drawSVG(svgKnob_, -size / 2, -size / 2, size, size);
            ctx.restore();

            xOffset += size + 20;
        }
    }

    // SVG Slider
    if (svgSliderTrack_ && svgSliderHandle_) {
        float sliderX = margin + 350;
        ctx.setFont("14px sans-serif");
        ctx.setFillStyle("#aaaaaa");
        ctx.fillText("SVG Slider", sliderX, rowY);

        // Draw track
        float trackW = 30;
        float trackH = 100;
        ctx.drawSVG(svgSliderTrack_, sliderX, rowY + 20, trackW, trackH);

        // Draw handle at current value
        float handleW = 40;
        float handleH = 20;
        float handleRange = trackH - handleH;
        float handleY = rowY + 20 + (1.0f - sliderValue_) * handleRange;
        float handleX = sliderX + (trackW - handleW) / 2;
        ctx.drawSVG(svgSliderHandle_, handleX, handleY, handleW, handleH);

        // Value text
        ctx.setFillStyle("#00ff88");
        ctx.fillText(("Value: " + std::to_string(static_cast<int>(sliderValue_ * 100)) + "%").c_str(),
                     sliderX + trackW + 60, rowY + 70);
    }

    // Info about SVG benefits
    ctx.setFont("12px sans-serif");
    ctx.setFillStyle("#666666");
    ctx.fillText("SVGs render crisp at any size - no @2x variants needed!", margin, rowY + 140);
#endif
}

void CanvasDemo::onEvent(const mgfx::Event& event) {
    switch (event.type) {
        case mgfx::Event::Type::Quit:
        case mgfx::Event::Type::WindowCloseRequested:
            shouldClose_ = true;
            break;
        default:
            break;
    }
}
