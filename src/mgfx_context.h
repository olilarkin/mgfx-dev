#pragma once

#include "mgfx_types.h"
#include "mgfx_window.h"
#include <memory>
#include <vector>

/**
 * @ingroup Core
 * @file mgfx_context.h
 * @brief Context class for managing WebGPU resources and windows
 */

namespace mgfx {

class MGFX_API Context {
public:
    // Create context without initial window
    Context();

    // Create context with initial window (convenience for single-window apps)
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
    void destroyWindow(Window* window);
    Window* windowById(WindowID id);
    const std::vector<Window*>& windows() const;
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

    // Event polling (call from main thread in plugin mode)
    void pollEvents();      // Poll and dispatch SDL events

    // Thread-safe update queue (call from any thread, executed on render thread)
    void postUpdate(std::function<void()> fn);

    // On-demand rendering (power efficiency)
    void invalidateAll();   // Mark all windows as needing redraw
    bool anyWindowDirty() const;  // Check if any window needs redrawing

    // System theme (light/dark mode)
    SystemTheme systemTheme() const;

    // Shared resources
    WGPUInstance instance() const;
    WGPUAdapter adapter() const;
    WGPUDevice device() const;
    WGPUQueue queue() const;

#ifdef MGFX_HAS_GRAPHITE
    // Skia Graphite API
    class GraphiteContext* graphiteContext() const;
#endif

private:
    friend class Window;

    // Called by Window::invalidate() to wake render thread
    void notifyDirty();

    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace mgfx
