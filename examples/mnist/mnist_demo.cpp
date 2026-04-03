#include "mnist_demo.h"
#include "mgfx_canvas.h"
#include "mgfx_events.h"
#include "mgfx_resources.h"

#include "include/core/SkCanvas.h"
#include "include/core/SkData.h"

#include <algorithm>
#include <cmath>
#include <iostream>

MnistDemo::MnistDemo(mgfx::Context& ctx, mgfx::onnx::Provider provider)
    : window_(ctx.windows()[0])
    , resources_()
{
    // Load MNIST model from embedded resource
    mgfx::onnx::SessionOptions opts;
    opts.provider = provider;

    auto modelData = resources_.loadData("res://mnist-12.onnx");
    if (modelData) {
        session_ = mgfx::onnx::Session::Create(
            modelData->data(), modelData->size(), opts);
        std::cout << "MNIST model loaded, provider: " << session_->providerName() << std::endl;
    } else {
        std::cerr << "Failed to load MNIST model from res://mnist-12.onnx" << std::endl;
    }

    window_->setSkiaRenderCallback([this](SkCanvas* canvas) {
        onRender(canvas);
    });

    window_->setEventCallback([this](const mgfx::Event& event) {
        onEvent(event);
    });
}

MnistDemo::~MnistDemo() = default;

void MnistDemo::onRender(SkCanvas* skCanvas)
{
    // Handle Retina/HiDPI scaling
    float displayScale = window_->displayScale();
    float actualRatio = static_cast<float>(window_->pixelWidth()) / static_cast<float>(window_->width());
    float scale = (actualRatio > 1.01f) ? displayScale : 1.0f;

    skCanvas->save();
    skCanvas->scale(scale, scale);

    mgfx::Canvas2D ctx(skCanvas);
    auto w = static_cast<float>(window_->width());
    auto h = static_cast<float>(window_->height());

    // Background
    ctx.setFillStyle(0xFF1A1A2E);
    ctx.fillRect(0, 0, w, h);

    // === Drawing area (left side) ===
    float canvasX = 30.0f;
    float canvasY = 30.0f;

    // Drawing area border
    ctx.setStrokeStyle(0xFF444466);
    ctx.setLineWidth(2.0f);
    ctx.strokeRect(canvasX - 1, canvasY - 1,
                   kCanvasSize + 2.0f, kCanvasSize + 2.0f);

    // Drawing area background (black like MNIST)
    ctx.setFillStyle(0xFF000000);
    ctx.fillRect(canvasX, canvasY,
                 static_cast<float>(kCanvasSize), static_cast<float>(kCanvasSize));

    // Draw all strokes
    ctx.save();
    ctx.translate(canvasX, canvasY);

    ctx.setStrokeStyle(0xFFFFFFFF);
    ctx.setLineWidth(kStrokeWidth);
    ctx.setLineCap(mgfx::LineCap::Round);
    ctx.setLineJoin(mgfx::LineJoin::Round);

    for (const auto& stroke : strokes_) {
        if (stroke.points.size() < 2) continue;
        ctx.beginPath();
        ctx.moveTo(stroke.points[0].first, stroke.points[0].second);
        for (size_t i = 1; i < stroke.points.size(); i++) {
            ctx.lineTo(stroke.points[i].first, stroke.points[i].second);
        }
        ctx.stroke();
    }

    ctx.restore();

    // === Results (right side) ===
    float resultX = canvasX + kCanvasSize + 40.0f;
    float resultY = canvasY;

    // Title
    ctx.setFont("bold 18px sans-serif");
    ctx.setFillStyle(0xFFCCCCDD);
    ctx.setTextAlign(mgfx::TextAlign::Left);
    ctx.fillText("MNIST Digit Recognition", resultX, resultY + 20);

    // Provider info
    ctx.setFont("12px sans-serif");
    ctx.setFillStyle(0xFF888899);
    if (session_) {
        std::string info = "ORT " + mgfx::onnx::version() + " | " + session_->providerName();
        ctx.fillText(info.c_str(), resultX, resultY + 42);
    }

    // Predicted digit
    if (predictedDigit_ >= 0) {
        ctx.setFont("bold 72px sans-serif");
        ctx.setFillStyle(0xFF44FF88);
        ctx.setTextAlign(mgfx::TextAlign::Center);
        ctx.fillText(std::to_string(predictedDigit_).c_str(),
                     resultX + 120, resultY + 130);

        // Confidence bars
        float barX = resultX;
        float barY = resultY + 160;
        float barMaxWidth = 200.0f;
        float barHeight = 18.0f;
        float barSpacing = 4.0f;

        ctx.setFont("12px monospace");
        ctx.setTextAlign(mgfx::TextAlign::Right);

        for (int i = 0; i < 10 && i < static_cast<int>(predictions_.size()); i++) {
            float y = barY + static_cast<float>(i) * (barHeight + barSpacing);

            // Label
            ctx.setFillStyle(0xFFAABBCC);
            ctx.fillText(std::to_string(i).c_str(), barX + 12, y + 14);

            // Bar background
            ctx.setFillStyle(0xFF222244);
            ctx.fillRect(barX + 20, y, barMaxWidth, barHeight);

            // Bar fill
            float confidence = std::max(0.0f, predictions_[static_cast<size_t>(i)]);
            float barWidth = confidence * barMaxWidth;

            uint32_t barColor = (i == predictedDigit_) ? 0xFF44FF88 : 0xFF4466AA;
            ctx.setFillStyle(barColor);
            ctx.fillRect(barX + 20, y, barWidth, barHeight);

            // Percentage
            ctx.setTextAlign(mgfx::TextAlign::Left);
            ctx.setFillStyle(0xFFDDDDEE);
            char pct[16];
            snprintf(pct, sizeof(pct), "%.0f%%", confidence * 100.0f);
            ctx.fillText(pct, barX + 24 + barMaxWidth, y + 14);
            ctx.setTextAlign(mgfx::TextAlign::Right);
        }
    } else {
        ctx.setFont("16px sans-serif");
        ctx.setFillStyle(0xFF666688);
        ctx.setTextAlign(mgfx::TextAlign::Left);
        ctx.fillText("Draw a digit (0-9)", resultX, resultY + 100);
        ctx.fillText("then release to predict", resultX, resultY + 124);
    }

    // Instructions
    ctx.setFont("12px sans-serif");
    ctx.setFillStyle(0xFF555577);
    ctx.setTextAlign(mgfx::TextAlign::Left);
    ctx.fillText("Right-click or press C to clear", canvasX, canvasY + kCanvasSize + 20);

    skCanvas->restore();
}

void MnistDemo::onEvent(const mgfx::Event& event)
{
    float canvasX = 30.0f;
    float canvasY = 30.0f;

    switch (event.type) {
    case mgfx::Event::Type::MouseButtonDown: {
        float localX = event.button.x - canvasX;
        float localY = event.button.y - canvasY;
        bool inCanvas = localX >= 0 && localX < kCanvasSize &&
                        localY >= 0 && localY < kCanvasSize;
        if (!inCanvas) break;

        if (event.button.button == 3) {
            // Right-click to clear (SDL button 3 = right)
            clearCanvas();
        } else if (event.button.button == 1) {
            // Left-click to start drawing
            isDrawing_ = true;
            strokes_.push_back({});
            strokes_.back().points.push_back({localX, localY});
        }
        break;
    }
    case mgfx::Event::Type::MouseMotion: {
        if (!isDrawing_) break;
        float localX = event.motion.x - canvasX;
        float localY = event.motion.y - canvasY;
        float clampedX = std::clamp(localX, 0.0f, static_cast<float>(kCanvasSize));
        float clampedY = std::clamp(localY, 0.0f, static_cast<float>(kCanvasSize));
        if (!strokes_.empty()) {
            strokes_.back().points.push_back({clampedX, clampedY});
        }
        break;
    }
    case mgfx::Event::Type::MouseButtonUp: {
        if (isDrawing_) {
            isDrawing_ = false;
            runInference();
        }
        break;
    }
    case mgfx::Event::Type::KeyDown: {
        // 'c' key = SDL_SCANCODE_C = 6, or check keycode 'c' = 99
        if (event.key.keycode == 'c') {
            clearCanvas();
        }
        break;
    }
    default:
        break;
    }
}

void MnistDemo::clearCanvas()
{
    strokes_.clear();
    predictions_.clear();
    predictedDigit_ = -1;
}

void MnistDemo::preprocessDrawing(std::vector<float>& tensor)
{
    // Rasterize strokes into a kCanvasSize x kCanvasSize grayscale buffer
    std::vector<float> canvas(kCanvasSize * kCanvasSize, 0.0f);

    for (const auto& stroke : strokes_) {
        for (size_t i = 1; i < stroke.points.size(); i++) {
            float x0 = stroke.points[i - 1].first;
            float y0 = stroke.points[i - 1].second;
            float x1 = stroke.points[i].first;
            float y1 = stroke.points[i].second;

            // Rasterize line segment with thickness
            float dx = x1 - x0;
            float dy = y1 - y0;
            float len = std::sqrt(dx * dx + dy * dy);
            int steps = std::max(1, static_cast<int>(len));

            for (int s = 0; s <= steps; s++) {
                float t = static_cast<float>(s) / static_cast<float>(steps);
                float cx = x0 + dx * t;
                float cy = y0 + dy * t;

                // Draw a filled circle at (cx, cy)
                float radius = kStrokeWidth * 0.5f;
                int minX = std::max(0, static_cast<int>(cx - radius));
                int maxX = std::min(kCanvasSize - 1, static_cast<int>(cx + radius));
                int minY = std::max(0, static_cast<int>(cy - radius));
                int maxY = std::min(kCanvasSize - 1, static_cast<int>(cy + radius));

                for (int py = minY; py <= maxY; py++) {
                    for (int px = minX; px <= maxX; px++) {
                        float dist = std::sqrt(
                            (static_cast<float>(px) - cx) * (static_cast<float>(px) - cx) +
                            (static_cast<float>(py) - cy) * (static_cast<float>(py) - cy));
                        if (dist <= radius) {
                            float alpha = std::clamp(radius - dist, 0.0f, 1.0f);
                            auto idx = static_cast<size_t>(py * kCanvasSize + px);
                            canvas[idx] = std::max(canvas[idx], alpha);
                        }
                    }
                }
            }
        }
    }

    // Downsample kCanvasSize -> kMnistSize (28x28)
    tensor.resize(kMnistSize * kMnistSize);
    int blockSize = kCanvasSize / kMnistSize;  // 10

    for (int my = 0; my < kMnistSize; my++) {
        for (int mx = 0; mx < kMnistSize; mx++) {
            float sum = 0.0f;
            for (int by = 0; by < blockSize; by++) {
                for (int bx = 0; bx < blockSize; bx++) {
                    int px = mx * blockSize + bx;
                    int py = my * blockSize + by;
                    sum += canvas[static_cast<size_t>(py * kCanvasSize + px)];
                }
            }
            tensor[static_cast<size_t>(my * kMnistSize + mx)] =
                sum / static_cast<float>(blockSize * blockSize);
        }
    }
}

void MnistDemo::runInference()
{
    if (!session_ || strokes_.empty()) return;

    // Preprocess drawing into 28x28 tensor
    std::vector<float> inputTensor;
    preprocessDrawing(inputTensor);

    // Run MNIST model: input shape {1, 1, 28, 28}
    std::vector<int64_t> inputShape = {1, 1, kMnistSize, kMnistSize};
    auto output = session_->run(inputTensor, inputShape);

    if (output.size() >= 10) {
        // Apply softmax for display
        float maxVal = *std::max_element(output.begin(), output.begin() + 10);
        float sumExp = 0.0f;
        predictions_.resize(10);
        for (int i = 0; i < 10; i++) {
            predictions_[static_cast<size_t>(i)] = std::exp(output[static_cast<size_t>(i)] - maxVal);
            sumExp += predictions_[static_cast<size_t>(i)];
        }
        for (auto& p : predictions_) {
            p /= sumExp;
        }

        predictedDigit_ = static_cast<int>(
            std::distance(predictions_.begin(),
                          std::max_element(predictions_.begin(), predictions_.end())));

        std::cout << "Predicted: " << predictedDigit_
                  << " (" << static_cast<int>(predictions_[static_cast<size_t>(predictedDigit_)] * 100)
                  << "%)" << std::endl;
    }
}
