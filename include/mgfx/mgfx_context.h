#pragma once

#include "mgfx_types.h"
#include "mgfx_window.h"
#include <memory>
#include <vector>

namespace mgfx::theme { struct Colors; }

/**
 * @ingroup Core
 * @file mgfx_context.h
 * @brief Context class for managing WebGPU resources and windows
 */

namespace mgfx {

class MGFX_API Context {
public:
    // Factory functions (recommended) - return nullptr on failure
    // Error messages are logged automatically
    static std::unique_ptr<Context> Create();
    static std::unique_ptr<Context> Create(const ContextOptions& options);
    static std::unique_ptr<Context> Create(const Config& config);

    ~Context();

    // Non-copyable
    Context(const Context&) = delete;
    Context& operator=(const Context&) = delete;

    // Move only while stopped and outside callbacks.
    Context(Context&&) noexcept;
    Context& operator=(Context&&) noexcept;

    // Window management. Create on the platform UI thread. Pointers are borrowed
    // until the next destruction pass after close(). Keep a WindowRef or ID
    // across frames. A windows() snapshot owns its list, not the windows.
    Window* createWindow(const Config& config);
    void destroyWindow(Window* window);
    // Thread-safe request by ID. Unknown and already closing IDs are ignored.
    void requestWindowClose(WindowID id);
    // Drain queued closes on the UI thread after stop(). Defers if called
    // inside callbacks. Threaded hosts pump teardown via pollEvents().
    void flushPendingWindowDestruction();
    Window* windowById(WindowID id);
    // Copy the registry under lock. Iterate a single snapshot on the UI
    // thread. Destruction still invalidates pointers in existing snapshots.
    std::vector<Window*> windows() const;
    size_t windowCount() const;

    // Global event callback (Quit, device changes, etc.)
    void setGlobalEventCallback(GlobalEventCallback callback);

    // Run loop
    void run(const RunOptions& options = {});  // Blocks until conditions met or quit()
    void quit();            // Signal to stop run loop
    // One iteration of the run loop (updates, events, render), for hosts that
    // own the loop themselves, e.g. a browser's requestAnimationFrame.
    void runFrame();

    // Plugin mode: vsync-driven render thread
    void start();           // Spawns render thread, returns immediately
    void stop();            // Joins on the host. A render callback only requests stop.
    bool isRunning() const;

    // Call regularly on the host UI thread for each embedded context.
    // Dispatches this context's events. Other editors wait for their own poll.
    void pollEvents();

    // Wakes an idle render thread, even with no windows. Callbacks run before
    // rendering, outside the queue lock. Nested posts run in the next batch.
    void postUpdate(std::function<void()> fn);

    // On-demand rendering (power efficiency)
    void invalidateAll();   // Mark all windows as needing redraw
    bool anyWindowDirty() const;  // Check if any window needs redrawing

    // Game controllers (see mgfx_gamepad.h). Background input: deliver
    // controller input while no window of this app has the keyboard focus
    // (process-wide; on by default in plugin mode and for contexts created
    // with a hidden window, e.g. --headless).
    void setGamepadBackgroundInput(bool enabled);

    // System theme (light/dark mode)
    SystemTheme systemTheme() const;

    // Per-context theme override (isolates theme from other plugin instances)
    void setTheme(const theme::Colors& colors);
    const theme::Colors& theme() const;

    // Check if GPU resources are properly initialized
    bool isValid() const;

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

    // Private constructors - use Create() factory functions instead
    Context();
    explicit Context(const ContextOptions& options);
    explicit Context(const Config& config);

    // Called by Window::invalidate() to wake render thread
    void notifyDirty();

    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace mgfx
