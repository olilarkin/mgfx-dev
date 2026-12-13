#pragma once

#include <mgfx/mgfx.h>
#include "example.h"
#include <memory>
#include <string>
#include <chrono>

class WgpuDemo {
public:
    explicit WgpuDemo(mgfx::Context& ctx);
    ~WgpuDemo();

    // Non-copyable
    WgpuDemo(const WgpuDemo&) = delete;
    WgpuDemo& operator=(const WgpuDemo&) = delete;

    void onRender(WGPURenderPassEncoder encoder);
    void onImGui();
    void onEvent(const mgfx::Event& event);
    bool shouldClose() const { return shouldClose_; }

    // Select an example by name (searches all categories)
    // Returns true if the example was found and selected
    bool selectExampleByName(const std::string& name);

    // Get the current example (for calling example-specific methods)
    Example* currentExample() { return currentExample_.get(); }

private:
    mgfx::Context& ctx_;
    std::unique_ptr<Example> currentExample_;
    int selectedCategory_ = 0;
    int selectedExample_ = 0;
    bool shouldClose_ = false;
    bool showDescription_ = true;
    bool showFps_ = true;

    // Timing
    std::chrono::high_resolution_clock::time_point lastFrameTime_;
    float deltaTime_ = 0.016f;
    float fps_ = 60.0f;
    float fpsAccumulator_ = 0.0f;
    int fpsFrameCount_ = 0;

    void selectExample(int category, int example);
    void initializeExamples();
};
