#pragma once

#include "src/mgfx.h"
#include <webgpu/webgpu.h>

class EventViewer {
public:
    explicit EventViewer(mgfx::Context& ctx);
    ~EventViewer();

    EventViewer(const EventViewer&) = delete;
    EventViewer& operator=(const EventViewer&) = delete;

    void onRender(WGPURenderPassEncoder encoder);
    void onEvent(const mgfx::Event& event);
    bool shouldClose() const { return shouldClose_; }

private:
    bool shouldClose_ = false;

    void logEvent(const mgfx::Event& event);
    const char* eventTypeName(mgfx::Event::Type type);
};
