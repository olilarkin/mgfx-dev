#pragma once

#include <mgfx/mgfx.h>

class SkCanvas;

class SkiaDemo {
public:
    explicit SkiaDemo(mgfx::Context& ctx);
    ~SkiaDemo();

    // Non-copyable
    SkiaDemo(const SkiaDemo&) = delete;
    SkiaDemo& operator=(const SkiaDemo&) = delete;

    void onRender(SkCanvas* canvas);
    void onEvent(const mgfx::Event& event);
    bool shouldClose() const { return shouldClose_; }

private:
    mgfx::Window* window_;
    bool shouldClose_ = false;
    float animationTime_ = 0.0f;
};
