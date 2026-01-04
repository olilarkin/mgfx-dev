#pragma once

#include "mgfx.h"
#include <webgpu/webgpu.h>
#include <string>
#include <vector>

class EventViewer {
public:
    explicit EventViewer(mgfx::Context& ctx);
    ~EventViewer();

    EventViewer(const EventViewer&) = delete;
    EventViewer& operator=(const EventViewer&) = delete;

    void onRender(WGPURenderPassEncoder encoder);
    void onEvent(const mgfx::Event& event);
    void onImGui();
    bool shouldClose() const { return shouldClose_; }

private:
    bool shouldClose_ = false;
#ifdef MGFX_HAS_IMGUI
    bool showDemoWindow_ = false;
#endif
    std::vector<std::string> eventLog_;
    static constexpr size_t kMaxLogEntries = 100;

    void logEvent(const mgfx::Event& event);
    std::string formatEvent(const mgfx::Event& event);
    const char* eventTypeName(mgfx::Event::Type type);
};
