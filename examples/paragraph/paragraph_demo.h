#pragma once

#include "mgfx.h"

class SkCanvas;

class ParagraphDemo {
public:
    explicit ParagraphDemo(mgfx::Context& ctx);
    ~ParagraphDemo();

    ParagraphDemo(const ParagraphDemo&) = delete;
    ParagraphDemo& operator=(const ParagraphDemo&) = delete;

    void onRender(SkCanvas* canvas);
    void onEvent(const mgfx::Event& event);
    bool shouldClose() const { return shouldClose_; }

private:
    mgfx::Window* window_;
    bool shouldClose_ = false;
    float animationTime_ = 0.0f;
    float displayScale_ = 1.0f;
    bool scaleInitialized_ = false;
};
