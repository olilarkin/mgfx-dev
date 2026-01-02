#pragma once

#include "mgfx_events.h"

#include <functional>
#include <memory>
#include <webgpu/webgpu.h>

#ifdef MGFX_HAS_IMGUI
struct ImGuiContext;
#endif

namespace mgfx {

// Configuration for creating a context
struct Config {
    const char* title = "MGFX Window";
    int width = 640;
    int height = 480;

    // Native view attachment (optional - nullptr creates standalone window)
    void* nativeView = nullptr;     // NSView* on macOS, HWND on Windows
    void* nativeWindow = nullptr;   // NSWindow* on macOS (optional)

#ifdef MGFX_HAS_IMGUI
    bool enableImGui = false;
#endif
};

class Context {
public:
    using RenderCallback = std::function<void(WGPURenderPassEncoder encoder)>;
    using EventCallback = std::function<void(const Event& event)>;

    explicit Context(const Config& config);
    ~Context();

    // Non-copyable
    Context(const Context&) = delete;
    Context& operator=(const Context&) = delete;

    // Movable
    Context(Context&&) noexcept;
    Context& operator=(Context&&) noexcept;

    // Set callbacks (call before start())
    void setRenderCallback(RenderCallback callback);
    void setEventCallback(EventCallback callback);

    // Standalone mode: blocking run on main thread (required for macOS)
    void run();             // Blocks until window closed

    // Plugin mode: vsync-driven render thread
    void start();           // Spawns render thread, returns immediately
    void stop();            // Stops render thread, blocks until finished
    bool isRunning() const;

    // Thread-safe update queue (call from any thread, executed on render thread)
    void postUpdate(std::function<void()> fn);

    // Accessors for advanced usage (safe to call from any thread)
    WGPUDevice device() const;
    WGPUQueue queue() const;
    WGPUTextureFormat surfaceFormat() const;
    int width() const;
    int height() const;

#ifdef MGFX_HAS_IMGUI
    // ImGui integration
    using ImGuiCallback = std::function<void()>;
    void setImGuiCallback(ImGuiCallback callback);
    bool imguiEnabled() const;
    ImGuiContext* imguiContext() const;
    bool imguiWantCaptureMouse() const;
    bool imguiWantCaptureKeyboard() const;
#endif

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace mgfx
