#include "preset_interpolator.h"

// Skia headers
#include "include/core/SkCanvas.h"
#include "include/core/SkColor.h"
#include "include/core/SkFont.h"
#include "include/core/SkPaint.h"

#include <SDL3/SDL.h>
#include <cmath>

PresetInterpolator::PresetInterpolator(mgfx::Context& ctx) : window_(ctx.windows()[0]) {
    initSamplePresets();

    // Set up the Skia render callback
#ifdef MGFX_HAS_GRAPHITE
    window_->setSkiaRenderCallback([this](SkCanvas* canvas) { onRender(canvas); });
#endif

    // Set up event callback
    window_->setEventCallback([this](const mgfx::Event& event) { onEvent(event); });

    // Calculate initial interpolation
    calculateAllDistances();
    calculateAllInterpolation();
}

PresetInterpolator::~PresetInterpolator() = default;

void PresetInterpolator::initSamplePresets() {
    // Create three layers with distinct colors (matching original examples)
    layers_.resize(3);

    // Layer 1: Orange - 5 presets in a circle
    layers_[0].name = "Layer 1";
    layers_[0].r = 0.914f;
    layers_[0].g = 0.251f;
    layers_[0].b = 0.216f;  // #E94037 (Skia red)
    layers_[0].iposX = -0.5f;
    layers_[0].iposY = 0.3f;
    layers_[0].txtposX = -1.0f;
    layers_[0].txtposY = 0.85f;
    arrangePresetsInCircle(0, -0.5f, 0.0f, 0.5f, 5);

    // Layer 2: Gray - 4 presets in a circle
    layers_[1].name = "Layer 2";
    layers_[1].r = 0.439f;
    layers_[1].g = 0.749f;
    layers_[1].b = 0.310f;  // #70BF4F (Skia green)
    layers_[1].iposX = 0.5f;
    layers_[1].iposY = -0.2f;
    layers_[1].txtposX = 0.3f;
    layers_[1].txtposY = 0.85f;
    arrangePresetsInCircle(1, 0.5f, 0.0f, 0.4f, 4);

    // Layer 3: Blue - 6 presets in a circle
    layers_[2].name = "Layer 3";
    layers_[2].r = 0.275f;
    layers_[2].g = 0.357f;
    layers_[2].b = 0.651f;  // #465BA6 (Skia blue)
    layers_[2].iposX = 0.0f;
    layers_[2].iposY = -0.5f;
    layers_[2].txtposX = -0.2f;
    layers_[2].txtposY = -0.85f;
    arrangePresetsInCircle(2, 0.0f, -0.3f, 0.55f, 6);
}

void PresetInterpolator::arrangePresetsInCircle(int layerIdx, float centerX, float centerY,
                                                 float radius, int count) {
    auto& layer = layers_[layerIdx];
    layer.presets.resize(count);

    for (int i = 0; i < count; ++i) {
        float angle = static_cast<float>(i) * 2.0f * 3.14159265f / static_cast<float>(count);
        layer.presets[i].x = centerX + radius * std::sin(angle);
        layer.presets[i].y = centerY + radius * std::cos(angle);
        layer.presets[i].radius = 0.08f + 0.04f * std::sin(angle * 2.0f);  // Vary radius
        layer.presets[i].name = "P" + std::to_string(i + 1);
    }
}

void PresetInterpolator::onRender(SkCanvas* canvas) {
    // Get window dimensions and apply HiDPI scaling
    float displayScale = window_->displayScale();
    float actualRatio = static_cast<float>(window_->pixelWidth()) / window_->width();
    float effectiveScale = (actualRatio > 1.01f) ? displayScale : 1.0f;

    canvasWidth_ = static_cast<float>(window_->width());
    canvasHeight_ = static_cast<float>(window_->height());

    canvas->save();
    canvas->scale(effectiveScale, effectiveScale);

    // Clear with white background
    canvas->clear(SK_ColorWHITE);

    // Apply zoom transformation (zoom around the active layer's interpolation point)
    if (zoom_ > 1.0f) {
        // Update zoom center to follow active layer's interpolation point
        zoomCenterX_ = layers_[activeLayer_].iposX;
        zoomCenterY_ = layers_[activeLayer_].iposY;

        float screenCenterX, screenCenterY;
        normalizedToScreen(zoomCenterX_, zoomCenterY_, screenCenterX, screenCenterY);

        canvas->translate(screenCenterX, screenCenterY);
        canvas->scale(zoom_, zoom_);
        canvas->translate(-screenCenterX, -screenCenterY);
    }

    // Draw lines from interpolation points to balls (if enabled)
    if (showLines_) {
        for (size_t i = 0; i < layers_.size(); ++i) {
            drawLines(canvas, layers_[i]);
        }
    }

    // Draw preset balls
    for (size_t i = 0; i < layers_.size(); ++i) {
        for (const auto& preset : layers_[i].presets) {
            if (!preset.hidden) {
                drawBall(canvas, preset, layers_[i]);
            }
        }
    }

    // Draw crosshairs
    for (size_t i = 0; i < layers_.size(); ++i) {
        drawCrosshair(canvas, layers_[i], static_cast<int>(i) == activeLayer_);
    }

    // Draw labels
    drawLabels(canvas);

    canvas->restore();
}

void PresetInterpolator::drawBall(SkCanvas* canvas, const Preset& preset, const Layer& layer) {
    float screenX, screenY;
    normalizedToScreen(preset.x, preset.y, screenX, screenY);

    // Scale radius to screen coordinates
    float scale = std::min(canvasWidth_ / (kSpaceMaxX - kSpaceMinX),
                           canvasHeight_ / (kSpaceMaxY - kSpaceMinY));
    float screenRadius = preset.radius * scale;
    float innerRadius = kInnerDotRadius * scale;

    SkPaint paint;
    paint.setAntiAlias(true);

    // Draw main ball with alpha based on interpolation coefficient
    paint.setStyle(SkPaint::kFill_Style);
    paint.setColor(SkColorSetARGB(
        static_cast<U8CPU>(255 * preset.coefficient),
        static_cast<U8CPU>(255 * layer.r),
        static_cast<U8CPU>(255 * layer.g),
        static_cast<U8CPU>(255 * layer.b)));
    canvas->drawCircle(screenX, screenY, screenRadius, paint);

    // Draw inner dot (solid color)
    paint.setColor(SkColorSetARGB(
        255,
        static_cast<U8CPU>(255 * layer.r),
        static_cast<U8CPU>(255 * layer.g),
        static_cast<U8CPU>(255 * layer.b)));
    canvas->drawCircle(screenX, screenY, innerRadius, paint);

    // Draw inner dot frame (black)
    paint.setStyle(SkPaint::kStroke_Style);
    paint.setStrokeWidth(1.0f);
    paint.setColor(SK_ColorBLACK);
    canvas->drawCircle(screenX, screenY, innerRadius, paint);

    // Draw ball frame if in drag mode for this layer
    if (showFrames_ && dragLayer_ >= 0 &&
        static_cast<size_t>(dragLayer_) < layers_.size() &&
        &layer == &layers_[dragLayer_]) {
        canvas->drawCircle(screenX, screenY, screenRadius, paint);
    }
}

void PresetInterpolator::drawCrosshair(SkCanvas* canvas, const Layer& layer, bool isActive) {
    float screenX, screenY;
    normalizedToScreen(layer.iposX, layer.iposY, screenX, screenY);

    float scale = std::min(canvasWidth_ / (kSpaceMaxX - kSpaceMinX),
                           canvasHeight_ / (kSpaceMaxY - kSpaceMinY));
    float crosshairSize = kCrosshairSize * scale;
    float innerRadius = kInnerDotRadius * scale;

    SkPaint paint;
    paint.setAntiAlias(true);
    paint.setStyle(SkPaint::kStroke_Style);
    paint.setStrokeWidth(2.0f);
    paint.setColor(SkColorSetRGB(
        static_cast<U8CPU>(255 * layer.r),
        static_cast<U8CPU>(255 * layer.g),
        static_cast<U8CPU>(255 * layer.b)));

    // Check if crosshair is inside any preset - make it black
    for (const auto& preset : layer.presets) {
        if (preset.distance < preset.radius + kCrosshairSize) {
            paint.setColor(SK_ColorBLACK);
            break;
        }
    }

    // Draw crosshair lines
    canvas->drawLine(screenX - crosshairSize, screenY, screenX + crosshairSize, screenY, paint);
    canvas->drawLine(screenX, screenY - crosshairSize, screenX, screenY + crosshairSize, paint);

    // Draw center dot for active layer
    if (isActive) {
        paint.setStyle(SkPaint::kFill_Style);
        paint.setColor(SkColorSetRGB(
            static_cast<U8CPU>(255 * layer.r),
            static_cast<U8CPU>(255 * layer.g),
            static_cast<U8CPU>(255 * layer.b)));
        canvas->drawCircle(screenX, screenY, innerRadius, paint);

        paint.setStyle(SkPaint::kStroke_Style);
        paint.setStrokeWidth(1.0f);
        paint.setColor(SK_ColorBLACK);
        canvas->drawCircle(screenX, screenY, innerRadius, paint);
    }
}

void PresetInterpolator::drawLines(SkCanvas* canvas, const Layer& layer) {
    float iposScreenX, iposScreenY;
    normalizedToScreen(layer.iposX, layer.iposY, iposScreenX, iposScreenY);

    SkPaint paint;
    paint.setAntiAlias(true);
    paint.setStyle(SkPaint::kStroke_Style);
    paint.setStrokeWidth(3.0f);

    for (const auto& preset : layer.presets) {
        if (preset.hidden || preset.coefficient < 0.01f) continue;

        float presetScreenX, presetScreenY;
        normalizedToScreen(preset.x, preset.y, presetScreenX, presetScreenY);

        // Color with alpha based on interpolation weight
        paint.setColor(SkColorSetARGB(
            static_cast<U8CPU>(255 * preset.coefficient),
            static_cast<U8CPU>(255 * layer.r),
            static_cast<U8CPU>(255 * layer.g),
            static_cast<U8CPU>(255 * layer.b)));

        canvas->drawLine(iposScreenX, iposScreenY, presetScreenX, presetScreenY, paint);
    }
}

void PresetInterpolator::drawLabels(SkCanvas* canvas) {
    SkFont font;
    font.setSize(24.0f);

    SkPaint paint;
    paint.setAntiAlias(true);

    for (const auto& layer : layers_) {
        if (layer.presets.empty()) continue;

        float screenX, screenY;
        normalizedToScreen(layer.txtposX, layer.txtposY, screenX, screenY);

        paint.setColor(SkColorSetRGB(
            static_cast<U8CPU>(255 * layer.r),
            static_cast<U8CPU>(255 * layer.g),
            static_cast<U8CPU>(255 * layer.b)));

        canvas->drawString(layer.name.c_str(), screenX, screenY, font, paint);
    }
}

void PresetInterpolator::calculateDistances(int layerIdx) {
    auto& layer = layers_[layerIdx];

    for (auto& preset : layer.presets) {
        float dx = preset.x - layer.iposX;
        float dy = preset.y - layer.iposY;

        if (dx == 0.0f && dy == 0.0f) {
            preset.distance = 0.0f;
        } else {
            preset.distance = std::sqrt(dx * dx + dy * dy);
        }
    }
}

void PresetInterpolator::calculateInterpolation(int layerIdx) {
    auto& layer = layers_[layerIdx];

    // Sum of weighted functions: weight = radius / distance^2
    float sumWeights = 0.0f;

    for (const auto& preset : layer.presets) {
        if (preset.hidden) continue;
        if (preset.distance == 0.0f) {
            // Exactly on this preset - it gets weight 1.0, others get 0.0
            for (auto& p : layer.presets) {
                p.coefficient = (&p == &preset) ? 1.0f : 0.0f;
            }
            return;
        }
        float distSquared = preset.distance * preset.distance;
        sumWeights += preset.radius / distSquared;
    }

    // Calculate normalized weights
    for (auto& preset : layer.presets) {
        if (preset.hidden) {
            preset.coefficient = 0.0f;
            continue;
        }
        float distSquared = preset.distance * preset.distance;
        preset.coefficient = (preset.radius / distSquared) / sumWeights;
    }
}

void PresetInterpolator::calculateAllDistances() {
    for (size_t i = 0; i < layers_.size(); ++i) {
        calculateDistances(static_cast<int>(i));
    }
}

void PresetInterpolator::calculateAllInterpolation() {
    for (size_t i = 0; i < layers_.size(); ++i) {
        calculateInterpolation(static_cast<int>(i));
    }
}

int PresetInterpolator::hitTestPreset(float normX, float normY, int& outLayer) {
    // Find nearest preset within hit test radius
    for (size_t i = 0; i < layers_.size(); ++i) {
        for (size_t j = 0; j < layers_[i].presets.size(); ++j) {
            const auto& preset = layers_[i].presets[j];
            if (preset.hidden) continue;

            float dx = preset.x - normX;
            float dy = preset.y - normY;
            float dist = std::sqrt(dx * dx + dy * dy);

            if (dist < kHitTestRadius) {
                outLayer = static_cast<int>(i);
                return static_cast<int>(j);
            }
        }
    }
    outLayer = -1;
    return -1;
}

void PresetInterpolator::screenToNormalized(float screenX, float screenY,
                                             float& normX, float& normY) {
    // Map screen coordinates to normalized space
    float scaleX = (kSpaceMaxX - kSpaceMinX) / canvasWidth_;
    float scaleY = (kSpaceMaxY - kSpaceMinY) / canvasHeight_;

    // Center the coordinate system
    normX = (screenX - canvasWidth_ / 2.0f) * scaleX;
    normY = -(screenY - canvasHeight_ / 2.0f) * scaleY;  // Flip Y axis

    // Apply inverse zoom transformation
    if (zoom_ > 1.0f) {
        normX = zoomCenterX_ + (normX - zoomCenterX_) / zoom_;
        normY = zoomCenterY_ + (normY - zoomCenterY_) / zoom_;
    }

    // Clamp to valid range
    normX = std::max(kSpaceMinX, std::min(kSpaceMaxX, normX));
    normY = std::max(kSpaceMinY, std::min(kSpaceMaxY, normY));
}

void PresetInterpolator::normalizedToScreen(float normX, float normY,
                                             float& screenX, float& screenY) {
    // Map normalized space to screen coordinates
    float scaleX = canvasWidth_ / (kSpaceMaxX - kSpaceMinX);
    float scaleY = canvasHeight_ / (kSpaceMaxY - kSpaceMinY);

    screenX = normX * scaleX + canvasWidth_ / 2.0f;
    screenY = -normY * scaleY + canvasHeight_ / 2.0f;  // Flip Y axis
}

void PresetInterpolator::onEvent(const mgfx::Event& event) {
    switch (event.type) {
        case mgfx::Event::Type::MouseButtonDown: {
            float normX, normY;
            screenToNormalized(event.button.x, event.button.y, normX, normY);

            // First check if we hit a preset
            int hitLayer;
            int hitPreset = hitTestPreset(normX, normY, hitLayer);

            if (hitPreset >= 0) {
                // Hit a preset - check modifiers to determine action
                // Query SDL directly for current modifier state
                auto modState = SDL_GetModState();
                bool cmdDown = (modState & SDL_KMOD_GUI) || (modState & SDL_KMOD_CTRL);
                bool altDown = (modState & SDL_KMOD_ALT);

                if (cmdDown) {
                    // Cmd/Ctrl+click on preset: drag it
                    dragMode_ = DragMode::MovePreset;
                    dragLayer_ = hitLayer;
                    dragPreset_ = hitPreset;
                    showFrames_ = true;
                } else if (altDown) {
                    // Alt/Option+click on preset: resize it
                    dragMode_ = DragMode::ResizePreset;
                    dragLayer_ = hitLayer;
                    dragPreset_ = hitPreset;
                    dragStartDistance_ = layers_[hitLayer].presets[hitPreset].distance;
                    showFrames_ = true;
                } else {
                    // Plain click on preset: still move interpolation point
                    dragMode_ = DragMode::Interpolate;
                    layers_[activeLayer_].iposX = normX;
                    layers_[activeLayer_].iposY = normY;
                    calculateDistances(activeLayer_);
                    calculateInterpolation(activeLayer_);
                }
            } else {
                // Click in open space: move interpolation point
                dragMode_ = DragMode::Interpolate;
                layers_[activeLayer_].iposX = normX;
                layers_[activeLayer_].iposY = normY;
                calculateDistances(activeLayer_);
                calculateInterpolation(activeLayer_);
            }
            break;
        }

        case mgfx::Event::Type::MouseMotion: {
            if (dragMode_ == DragMode::None) break;

            float normX, normY;
            screenToNormalized(event.motion.x, event.motion.y, normX, normY);

            switch (dragMode_) {
                case DragMode::Interpolate:
                    layers_[activeLayer_].iposX = normX;
                    layers_[activeLayer_].iposY = normY;
                    calculateDistances(activeLayer_);
                    calculateInterpolation(activeLayer_);
                    break;

                case DragMode::MovePreset:
                    if (dragLayer_ >= 0 && dragPreset_ >= 0) {
                        layers_[dragLayer_].presets[dragPreset_].x = normX;
                        layers_[dragLayer_].presets[dragPreset_].y = normY;
                        calculateDistances(dragLayer_);
                        calculateInterpolation(dragLayer_);
                    }
                    break;

                case DragMode::ResizePreset:
                    if (dragLayer_ >= 0 && dragPreset_ >= 0) {
                        auto& preset = layers_[dragLayer_].presets[dragPreset_];
                        float dx = normX - preset.x;
                        float dy = normY - preset.y;
                        float newRadius = std::sqrt(dx * dx + dy * dy);
                        preset.radius = std::max(kMinPresetRadius,
                                                 std::min(kMaxPresetRadius, newRadius));
                        calculateInterpolation(dragLayer_);
                    }
                    break;

                default:
                    break;
            }
            break;
        }

        case mgfx::Event::Type::MouseButtonUp:
            dragMode_ = DragMode::None;
            dragLayer_ = -1;
            dragPreset_ = -1;
            showFrames_ = false;
            break;

        case mgfx::Event::Type::MouseWheel: {
            // Zoom with mouse wheel
            float delta = event.wheel.y;
            if (delta > 0) {
                // Zoom in
                zoom_ = std::min(kMaxZoom, zoom_ + kZoomStep);
            } else if (delta < 0) {
                // Zoom out
                zoom_ = std::max(kMinZoom, zoom_ - kZoomStep);
            }
            break;
        }

        case mgfx::Event::Type::KeyDown:
            // Number keys 1-3 to switch active layer
            if (event.key.keycode >= '1' && event.key.keycode <= '9') {
                int layerIdx = event.key.keycode - '1';
                if (layerIdx < static_cast<int>(layers_.size())) {
                    activeLayer_ = layerIdx;
                }
            }
            // 'L' to toggle lines
            if (event.key.keycode == 'l' || event.key.keycode == 'L') {
                showLines_ = !showLines_;
            }
            // 'R' to reset zoom
            if (event.key.keycode == 'r' || event.key.keycode == 'R') {
                zoom_ = 1.0f;
            }
            break;

        default:
            break;
    }
}
