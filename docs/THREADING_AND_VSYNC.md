# MGFX Threading Model and VSync

This document explains the threading architecture of MGFX and the implications of VSync for different use cases.

## Overview

MGFX supports two distinct run modes with fundamentally different threading behaviors:

| Mode | Method | Threads | Use Case |
|------|--------|---------|----------|
| **Blocking** | `run()` | 1 (main) | Standalone applications |
| **Non-Blocking** | `start()/stop()` | 2 (main + render) | Plugin embedding |

---

## 1. Blocking Mode: `run()`

### How It Works

When you call `ctx.run()`, the calling thread enters a blocking event loop that does not return until `quit()` is called or all windows are closed.

```cpp
mgfx::Context ctx;
auto* win = ctx.createWindow({.title = "Demo"});
win->setRenderCallback([](WGPURenderPassEncoder e) { /* render */ });

ctx.run();  // Blocks here until quit
// Code here runs after quit
```

**Source:** `mgfx_context.cpp:1528-1840`

### Frame Loop Structure

Each frame in blocking mode follows this sequence:

```
Main Thread Loop
    │
    ├── processUpdates()           // Execute queued cross-thread callbacks
    │
    ├── processEvents()            // Poll SDL3 events via SDL_PollEvent()
    │
    ├── renderAllWindows()         // For each window:
    │       │
    │       ├── Acquire swapchain texture
    │       ├── Skia rendering
    │       ├── WebGPU rendering
    │       ├── ImGui rendering
    │       └── wgpuSurfacePresent()  ← BLOCKS ON VSYNC
    │
    └── processPendingDestructions()
```

### VSync Behavior in Blocking Mode

The frame rate is naturally capped at the monitor's refresh rate (typically 60Hz) because `wgpuSurfacePresent()` blocks until the next vertical blank interval.

**Implications:**
- No busy-waiting; the thread sleeps during the vsync wait
- Smooth, tear-free rendering
- Input latency is bounded by refresh rate
- CPU usage is naturally throttled

### macOS Modal Loop Handling

On macOS, the event loop is blocked during modal operations (menu tracking, window dragging). MGFX handles this with a `ModalTimer`:

```cpp
// Fires at ~60fps during modal loops
impl_->modalTimer->start([this]() {
    if (impl_->isRendering.exchange(true)) return;  // Guard concurrent access
    impl_->renderAllWindows();
    impl_->isRendering = false;
});
```

**Source:** `mgfx_context.cpp:1738-1746`

This ensures animations continue smoothly even when the system has taken control of the event loop.

---

## 2. Non-Blocking Mode: `start()/stop()`

### How It Works

Calling `start()` spawns a dedicated render thread and returns immediately. The render thread handles rendering while the main thread remains free for the host application.

```cpp
mgfx::Context ctx;
auto* win = ctx.createWindow({.title = "Plugin"});

ctx.start();  // Returns immediately, spawns render thread

// Host application continues...
// Call ctx.pollEvents() periodically from main thread
// Call ctx.stop() when done
```

**Source:** `mgfx_context.cpp:1851-1878`

### Thread Responsibilities

| Thread | Responsibilities |
|--------|------------------|
| **Main Thread** | Event polling via `pollEvents()`, host application logic |
| **Render Thread** | Rendering, vsync waiting, processing queued updates |

### Render Thread Main Loop

The render thread uses a condition variable to sleep when there's no work:

```cpp
void threadMain() {
    running = true;
    while (!shouldStop) {
        // SLEEP: Wait until a window needs redrawing
        {
            std::unique_lock<std::mutex> lock(dirtyMutex);
            dirtyCV.wait(lock, [this] {
                return shouldStop || anyWindowDirty();
            });
        }

        if (shouldStop) break;

        // WORK: Process and render
        processUpdates();
        if (!isEmbedded) processEvents();
        renderAllWindows();
        processPendingDestructions();

        // Clear dirty flags
        for (auto* w : windowPtrs) {
            w->clearDirty();
        }
    }
    running = false;
}
```

**Source:** `mgfx_context.cpp:1397-1425`

### VSync Behavior in Non-Blocking Mode

VSync still occurs in the render thread via `wgpuSurfacePresent()`. However, the behavior differs:

1. **On-Demand Rendering**: The thread sleeps on the condition variable when no windows are dirty
2. **Wake-on-Invalidate**: Calling `window->invalidate()` wakes the render thread
3. **VSync Throttling**: Even when continuously dirty, frame rate is capped by vsync

**Power Efficiency**: When nothing changes, the render thread sleeps indefinitely, consuming no CPU.

---

## 3. Synchronization Mechanisms

### Atomic Variables

```cpp
std::atomic<bool> running{false};      // Thread running state
std::atomic<bool> shouldStop{false};   // Signal to stop thread
std::atomic<bool> isRendering{false};  // Guard concurrent rendering (macOS)
```

### Condition Variable for Dirty State

```cpp
std::mutex dirtyMutex;
std::condition_variable dirtyCV;
```

Used to wake the render thread when a window needs redrawing.

### Window Dirty State

Each window tracks its dirty state with atomics:

```cpp
std::atomic<bool> isDirty_{true};          // Needs redraw
std::atomic<bool> redrawRequested_{false}; // Set during render
```

**Invalidate (thread-safe):**
```cpp
void Window::invalidate() {
    impl_->redrawRequested_.store(true, std::memory_order_release);
    bool wasClean = !impl_->isDirty_.exchange(true, std::memory_order_acq_rel);
    if (wasClean) {
        impl_->context.notifyDirty();  // Wake render thread
    }
}
```

**Source:** `mgfx_window.cpp:1020-1027`

**Race Handling in clearDirty():**
```cpp
void Window::clearDirty() {
    bool wasRequested = impl_->redrawRequested_.exchange(false, std::memory_order_acq_rel);
    if (wasRequested) {
        // invalidate() was called during render - keep dirty
        impl_->context.notifyDirty();
    } else {
        impl_->isDirty_.store(false, std::memory_order_release);
    }
}
```

**Source:** `mgfx_window.cpp:1033-1042`

This handles the race condition where `invalidate()` is called while a frame is being rendered.

---

## 4. Cross-Thread Communication: `postUpdate()`

The `postUpdate()` method queues a function to execute on the render thread:

```cpp
// From any thread:
ctx.postUpdate([win]() {
    win->invalidate();  // Safe: runs on render thread
});
```

**Implementation:**
```cpp
void Context::postUpdate(std::function<void()> fn) {
    std::lock_guard<std::mutex> lock(impl_->updateMutex);
    impl_->updateQueue.push(std::move(fn));
}

void processUpdates() {
    std::queue<std::function<void()>> pending;
    {
        std::lock_guard<std::mutex> lock(updateMutex);
        std::swap(pending, updateQueue);  // Atomic swap
    }
    while (!pending.empty()) {
        pending.front()();
        pending.pop();
    }
}
```

**Source:** `mgfx_context.cpp:674-687, 1880-1883`

**Use Cases:**
- Audio thread → UI thread communication
- Network callback → UI update
- Timer callback → animation trigger

---

## 5. VSync Configuration

### Present Mode

MGFX uses `WGPUPresentMode_Fifo` (VSync enabled) by default:

```cpp
surfaceConfig.presentMode = WGPUPresentMode_Fifo;
wgpuSurfaceConfigure(surface, &surfaceConfig);
```

**Source:** `mgfx_window.cpp:330`

### Available Present Modes

| Mode | Behavior | Latency | Tearing |
|------|----------|---------|---------|
| `Fifo` | Wait for vsync | ~1 frame | No |
| `Mailbox` | Replace pending frame | Lower | No |
| `Immediate` | Present immediately | Lowest | Yes |

MGFX currently uses `Fifo` for all surfaces.

### Skipping VSync for Offline Rendering

For video recording, vsync can be disabled to render faster than real-time:

```cpp
window->setSkipPresent(true);  // Skip wgpuSurfacePresent()
```

**Source:** `mgfx_window.cpp:766-774`

---

## 6. Practical Implications

### For Standalone Applications

Use `run()` for the simplest approach:
- Single-threaded, easy to reason about
- VSync naturally caps frame rate
- No synchronization concerns

```cpp
mgfx::Context ctx;
ctx.createWindow({.title = "Game"});
ctx.run();
```

### For Plugin Development

Use `start()/stop()` when embedding in a host application:
- Host controls the main event loop
- Call `pollEvents()` from host's main thread
- Render thread sleeps when idle (power efficient)

```cpp
mgfx::Context ctx(config);
ctx.start();

// In host's main loop:
while (running) {
    ctx.pollEvents();
    hostApp.update();
}

ctx.stop();
```

### For Continuous Animation

When running continuous animations, mark windows dirty each frame:

```cpp
win->setRenderCallback([win](WGPURenderPassEncoder e) {
    // ... render animated content ...
    win->invalidate();  // Request next frame
});
```

In non-blocking mode, this keeps the render thread awake and rendering at vsync rate.

### For Event-Driven Updates

When only updating on user interaction:

```cpp
win->setEventCallback([win](const mgfx::Event& e) {
    if (e.type == mgfx::EventType::MouseMove) {
        updateState(e);
        win->invalidate();  // Trigger redraw
    }
});
```

In non-blocking mode, the render thread sleeps between interactions, saving power.

### For Cross-Thread Updates

When updating UI from another thread (e.g., audio, network):

```cpp
// From audio thread:
audioProcessor->onBufferProcessed = [&ctx, win](const AudioData& data) {
    ctx.postUpdate([win, data]() {
        win->updateVisualization(data);
        win->invalidate();
    });
};
```

---

## 7. VSync Implications Summary

| Scenario | Implication |
|----------|-------------|
| **Frame Rate** | Capped at display refresh rate (typically 60Hz) |
| **Input Latency** | ~16.7ms at 60Hz (one frame of delay) |
| **CPU Usage** | Thread sleeps during vsync wait |
| **Power Consumption** | Efficient; no busy-waiting |
| **Tearing** | Eliminated with Fifo mode |
| **Animation Smoothness** | Consistent frame timing |
| **Multiple Monitors** | Each window vsyncs to its display |

### When VSync May Be Problematic

1. **High-Refresh Displays**: 120Hz+ monitors have lower latency naturally
2. **Competitive Gaming**: Some prefer immediate mode for lowest latency
3. **Offline Rendering**: Use `setSkipPresent(true)` to render faster than real-time
4. **Variable Refresh Rate**: G-Sync/FreeSync monitors benefit from mailbox mode

---

## 8. Architecture Diagram

```
┌─────────────────────────────────────────────────────────────────────┐
│                        BLOCKING MODE (run)                          │
├─────────────────────────────────────────────────────────────────────┤
│                                                                     │
│  Main Thread                                                        │
│  ┌──────────────────────────────────────────────────────────────┐  │
│  │  while (!shouldStop) {                                        │  │
│  │      processUpdates();      ← Execute queued callbacks        │  │
│  │      processEvents();       ← SDL_PollEvent()                 │  │
│  │      renderAllWindows();    ← Render + VSync block            │  │
│  │      cleanup();                                               │  │
│  │  }                                                            │  │
│  └──────────────────────────────────────────────────────────────┘  │
│                                                                     │
└─────────────────────────────────────────────────────────────────────┘

┌─────────────────────────────────────────────────────────────────────┐
│                      NON-BLOCKING MODE (start/stop)                 │
├─────────────────────────────────────────────────────────────────────┤
│                                                                     │
│  Main Thread                       Render Thread                    │
│  ┌─────────────────────┐          ┌─────────────────────────────┐  │
│  │  Host App Loop      │          │  while (!shouldStop) {      │  │
│  │  ┌───────────────┐  │          │      wait(dirtyCV);  ← SLEEP│  │
│  │  │ pollEvents()  │──┼──events──│      processUpdates();      │  │
│  │  │ postUpdate()  │──┼──queue───│      renderAllWindows();    │  │
│  │  │ invalidate()  │──┼──notify──│      clearDirty();          │  │
│  │  └───────────────┘  │          │  }                          │  │
│  └─────────────────────┘          └─────────────────────────────┘  │
│                                                                     │
└─────────────────────────────────────────────────────────────────────┘
```

---

## 9. Key Source Files

| File | Purpose |
|------|---------|
| `mgfx_context.h` | Public API for Context |
| `mgfx_context.cpp:399-1435` | Impl struct with threading primitives |
| `mgfx_context.cpp:1397-1425` | Render thread main loop |
| `mgfx_context.cpp:1528-1840` | Blocking `run()` implementation |
| `mgfx_context.cpp:1851-1878` | `start()`/`stop()` implementation |
| `mgfx_context.cpp:674-687` | `postUpdate()` queue processing |
| `mgfx_window.cpp:294-333` | Surface configuration with VSync |
| `mgfx_window.cpp:766-774` | Present call (VSync blocking point) |
| `mgfx_window.cpp:1020-1042` | `invalidate()`/`clearDirty()` atomics |
| `mgfx_modal_timer.h` | macOS modal loop timer |
