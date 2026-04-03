#pragma once

#include "mgfx.h"
#include "mgfx_onnx.h"
#include "mgfx_resources.h"

#include <memory>
#include <vector>

class SkCanvas;

class MnistDemo {
public:
    explicit MnistDemo(mgfx::Context& ctx, mgfx::onnx::Provider provider);
    ~MnistDemo();

    MnistDemo(const MnistDemo&) = delete;
    MnistDemo& operator=(const MnistDemo&) = delete;

private:
    void onRender(SkCanvas* canvas);
    void onEvent(const mgfx::Event& event);

    void clearCanvas();
    void runInference();
    void preprocessDrawing(std::vector<float>& tensor);

    mgfx::Window* window_;
    mgfx::ResourceManager resources_;

    // Drawing state
    static constexpr int kCanvasSize = 280;  // Drawing area size in pixels
    static constexpr int kMnistSize = 28;    // MNIST input size
    static constexpr float kStrokeWidth = 20.0f;

    struct Stroke {
        std::vector<std::pair<float, float>> points;
    };
    std::vector<Stroke> strokes_;
    bool isDrawing_ = false;

    // Inference
    std::unique_ptr<mgfx::onnx::Session> session_;
    std::vector<float> predictions_;  // 10 digit probabilities
    int predictedDigit_ = -1;
};
