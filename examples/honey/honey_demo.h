#pragma once

#include <mgfx/mgfx.h>

#include <webgpu/webgpu.h>

#include <chrono>
#include <cstdint>

class HoneyDemo {
public:
    HoneyDemo(mgfx::Window& window, int captureFPS, int viscosity, bool pouring);
    ~HoneyDemo();
    HoneyDemo(const HoneyDemo&) = delete;
    HoneyDemo& operator=(const HoneyDemo&) = delete;

    bool init();
    void render(WGPUTextureView target, WGPUCommandEncoder encoder);
    void onEvent(const mgfx::Event& event);

private:
    struct Params {
        float nozzle[3];
        float time;
        float screen[2];
        float span;
        float viscosity;
        uint32_t first;
        uint32_t count;
        uint32_t reset;
        uint32_t surface;
        float motion[4];
        float stir[4];
    };

    struct Kernel {
        WGPUComputePipeline pipeline = nullptr;
        WGPUBindGroup group = nullptr;
    };

    Params step(bool surface);
    void updateTitle();
    void movePointer(float x, float y);
    float span() const;

    mgfx::Window& window_;
    WGPUBuffer params_ = nullptr, steps_ = nullptr;
    WGPUBuffer particles_ = nullptr, deposits_ = nullptr, grid_ = nullptr, bounds_ = nullptr;
    WGPUTexture field_ = nullptr, filtered_ = nullptr;
    Kernel scatter_, solve_, advect_, smooth_;
    WGPURenderPipeline renderPipeline_ = nullptr;
    WGPUBindGroup renderGroup_ = nullptr;

    using Clock = std::chrono::steady_clock;
    Clock::time_point lastFrame_{};
    double remainder_ = 0, time_ = 0;
    int captureFPS_, viscosity_;
    bool pouring_, paused_ = false, reset_ = true;
    bool dragging_ = false, stirring_ = false;
    uint32_t first_ = 0;
    float x_ = 0, y_ = 0, z_ = 0, dragX_ = 0, dragY_ = 0;
};
