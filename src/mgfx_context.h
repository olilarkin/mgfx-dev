#pragma once

#include "mgfx_types.h"
#include "mgfx_window.h"
#include <memory>
#include <vector>

namespace mgfx {

class MGFX_API Context {
public:
    // Create context without initial window
    Context();

    // Create context with initial window (legacy/convenience API)
    explicit Context(const Config& config);

    ~Context();

    // Non-copyable
    Context(const Context&) = delete;
    Context& operator=(const Context&) = delete;

    // Movable
    Context(Context&&) noexcept;
    Context& operator=(Context&&) noexcept;

    // Window management
    Window* createWindow(const Config& config);
    Window* windowById(WindowID id);
    const std::vector<Window*>& windows() const;
    Window* primaryWindow();              // First window created, for legacy API
    const Window* primaryWindow() const;  // Const version
    size_t windowCount() const;

    // Global event callback (Quit, device changes, etc.)
    void setGlobalEventCallback(GlobalEventCallback callback);

    // Run loop
    void run(const RunOptions& options = {});  // Blocks until conditions met or quit()
    void quit();            // Signal to stop run loop

    // Plugin mode: vsync-driven render thread
    void start();           // Spawns render thread, returns immediately
    void stop();            // Stops render thread, blocks until finished
    bool isRunning() const;

    // Thread-safe update queue (call from any thread, executed on render thread)
    void postUpdate(std::function<void()> fn);

    // Shared resources
    WGPUInstance instance() const;
    WGPUAdapter adapter() const;
    WGPUDevice device() const;
    WGPUQueue queue() const;

    // Legacy API - operates on primaryWindow()
    void setRenderCallback(RenderCallback callback);
    void setEventCallback(EventCallback callback);
    WGPUTextureFormat surfaceFormat() const;
    int width() const;
    int height() const;

#ifdef MGFX_HAS_IMGUI
    // Legacy ImGui API - operates on primaryWindow()
    void setImGuiCallback(ImGuiCallback callback);
    bool imguiEnabled() const;
    ImGuiContext* imguiContext() const;
    bool imguiWantCaptureMouse() const;
    bool imguiWantCaptureKeyboard() const;
#endif

#ifdef MGFX_HAS_GRAPHITE
    // Skia Graphite API
    class GraphiteContext* graphiteContext() const;

    // Legacy API - operates on primaryWindow()
    void setSkiaRenderCallback(SkiaRenderCallback callback);
#endif

private:
    friend class Window;
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace mgfx
