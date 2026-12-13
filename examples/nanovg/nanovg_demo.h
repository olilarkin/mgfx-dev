#pragma once

#include <mgfx/mgfx.h>
#include <webgpu/webgpu.h>
#include <chrono>

// Forward declaration
struct NVGcontext;
struct DemoData;

// Performance graph (from original nanovg demo)
#define GRAPH_HISTORY_COUNT 100
enum GraphRenderStyle {
    GRAPH_RENDER_FPS,
    GRAPH_RENDER_MS,
    GRAPH_RENDER_PERCENT,
};

struct PerfGraph {
    int style = GRAPH_RENDER_FPS;
    char name[32] = {};
    float values[GRAPH_HISTORY_COUNT] = {};
    int head = 0;
};

class NanoVGDemo {
public:
    explicit NanoVGDemo(mgfx::Context& ctx);
    ~NanoVGDemo();

    // Non-copyable
    NanoVGDemo(const NanoVGDemo&) = delete;
    NanoVGDemo& operator=(const NanoVGDemo&) = delete;

    void onRawRender(WGPUTextureView colorTarget, WGPUCommandEncoder encoder);
    void onEvent(const mgfx::Event& event);
    void onImGui();
    bool shouldClose() const { return shouldClose_; }

private:
    mgfx::Window* window_;
    NVGcontext* vg_ = nullptr;
    DemoData* demoData_ = nullptr;
    bool shouldClose_ = false;

    // Animation state
    float time_ = 20.0f;  // Start at 20s so images are visible
    float mx_ = 0.0f;
    float my_ = 0.0f;

    // Demo options
    bool blowup_ = false;

    // Performance tracking
    PerfGraph fpsGraph_;
    std::chrono::high_resolution_clock::time_point prevTime_;

    // Load demo assets with correct paths for this project
    int loadAssets();
    void freeAssets();

    // Performance graph helpers
    void initGraph(PerfGraph* graph, int style, const char* name);
    void updateGraph(PerfGraph* graph, float frameTime);
    void renderGraph(float x, float y, PerfGraph* graph);
    float getGraphAverage(PerfGraph* graph);
};
