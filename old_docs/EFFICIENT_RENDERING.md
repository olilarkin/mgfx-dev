# Efficient Plugin UI Rendering

## Goal
Document strategies for rendering plugin UIs efficiently—avoiding battery drain and CPU spikes—while maintaining vsync for smooth visuals.

## The Problem

Audio plugin UIs are often **mostly static**. A typical plugin:
- Displays knobs, sliders, meters at fixed positions
- Only redraws when user interacts or parameter changes from host
- May have occasional animations (meters, visualizers)

Yet current MGFX behavior:
- Runs a continuous vsync-locked render loop (60fps)
- Calls render callback every frame, even when nothing changed
- GPU presents every frame, consuming power even when idle

**Result**: 10-30% CPU usage for a static UI that could use <1%.

---

## Vsync: Why We Need It

Vsync synchronizes frame presentation with display refresh to prevent:
- **Tearing**: Partial frame visible during buffer swap
- **Judder**: Inconsistent frame timing

For audio plugins, vsync matters because:
- Smooth knob/fader animations feel professional
- Meters and visualizers need consistent timing
- Users notice janky UIs in their DAW

**We want vsync when rendering, but don't want to render when nothing changed.**

---

## Strategy: On-Demand Rendering with Vsync

### Core Principle

```
Idle:      [no rendering, thread sleeps]
                │
                ▼ (event/parameter change)
Dirty:     [request frame]
                │
                ▼ (next vsync)
Render:    [draw content, present, mark clean]
                │
                ▼
Idle:      [back to sleep]
```

### Key Components

1. **Dirty Flag**: Track when content needs redrawing
2. **Invalidation API**: Mark content as dirty from any thread
3. **Conditional Rendering**: Only render when dirty
4. **Vsync-Aware Sleeping**: Wait for vsync signal, not busy-loop

---

## Implementation Approaches

### Approach 1: Skip Rendering When Clean (Simplest)

Modify render callback to check dirty flag before drawing:

```cpp
window->setSkiaRenderCallback([&](SkCanvas* canvas) {
    if (!isDirty) {
        return;  // Skip this frame
    }

    // Actual drawing...
    drawUI(canvas);
    isDirty = false;
});
```

**Problem**: The render loop still runs at vsync rate, calling the callback every frame. CPU overhead from:
- SDL event polling
- WebGPU surface acquisition
- Callback invocation overhead
- Frame presentation (even empty)

**Savings**: ~50% (skip drawing, but loop still spins)

### Approach 2: Pause Render Thread When Idle

Add ability to pause/resume the render thread:

```cpp
// In render loop:
while (!shouldStop) {
    waitForDirtyOrStop();  // Blocks until invalidate() or stop()

    if (shouldStop) break;

    processUpdates();
    if (!isEmbedded) processEvents();
    renderAllWindows();
}

// Invalidation wakes the thread:
void invalidate() {
    isDirty = true;
    wakeRenderThread();
}
```

**Problem**: How to wait efficiently?
- Can't just sleep (would miss events)
- Need to wake on: parameter change, mouse event, timer, resize

**Savings**: ~90% when idle (thread sleeps instead of spinning)

### Approach 3: CVDisplayLink + On-Demand (macOS) — NOT RECOMMENDED

CVDisplayLink fires a callback at each vsync, even when idle:

```cpp
CVReturn displayCallback(..., void* ctx) {
    auto* self = static_cast<Context*>(ctx);

    if (self->isDirty) {
        self->renderAndPresent();
        self->isDirty = false;
    }
    // Callback still fires every 16ms even when nothing to render

    return kCVReturnSuccess;
}
```

**Why NOT recommended for plugins**:
- Callback fires 60x/second even when idle (thread wakeups = power)
- Only helps latency (know vsync ahead of time), not power
- macOS-only, need different solutions for Windows/Linux
- Adds complexity without solving the core problem

**When CVDisplayLink IS useful**:
- Games/visualizers that render every frame
- Apps needing predictive frame scheduling for input latency
- Not for mostly-static plugin UIs

### Approach 4: Event-Driven with Coalesced Rendering

Instead of continuous loop, render in response to events:

```cpp
// Main thread event loop (or host event forwarding):
while (running) {
    Event e = waitForEvent();  // Blocks until event

    handleEvent(e);

    if (isDirty && !frameScheduled) {
        scheduleFrame();  // Request single frame at next vsync
        frameScheduled = true;
    }
}

void onVsync() {
    renderAndPresent();
    frameScheduled = false;
    isDirty = false;
}
```

**Advantage**: True event-driven, minimal CPU when idle
**Complexity**: Need platform-specific vsync scheduling

---

## What Triggers Invalidation

The dirty flag should be set by:

| Source | Example | Thread |
|--------|---------|--------|
| User input | Mouse click on knob | Main/UI |
| Host parameter | Automation, preset load | Audio (via postUpdate) |
| Timer | Blinking cursor, meter decay | Timer thread |
| Animation | Spring/ease animation tick | Render |
| Resize | Window size change | Main |
| Expose | Window uncovered | Main |

### Thread Safety

```cpp
class Window {
    std::atomic<bool> isDirty{false};

    void invalidate() {
        isDirty.store(true, std::memory_order_release);
        wakeRenderThread();  // Platform-specific
    }

    bool checkAndClearDirty() {
        return isDirty.exchange(false, std::memory_order_acquire);
    }
};
```

---

## JavaScript Integration

For JS-based UIs, the pattern maps to:

```javascript
// Only request frame when needed
function invalidate() {
    if (!frameRequested) {
        frameRequested = true;
        requestAnimationFrame(render);
    }
}

function render() {
    frameRequested = false;
    draw();
    // Don't request next frame - wait for invalidate()
}

// Events trigger invalidation
canvas.addEventListener('mousedown', (e) => {
    handleMouse(e);
    invalidate();
});

// Parameter changes trigger invalidation
function onParameterChange(index, value) {
    params[index] = value;
    invalidate();
}
```

---

## Dirty Rectangles (Advanced)

For complex UIs, track which regions need redrawing:

```cpp
class WidgetContext {
    std::vector<Rect> dirtyRects;

    void markDirty(const Rect& area) {
        dirtyRects.push_back(area);
        if (dirtyRects.size() > 10) {
            optimizeDirtyRects();  // Merge into bounding box
        }
        invalidate();
    }

    void draw(Canvas& canvas) {
        for (const auto& rect : dirtyRects) {
            canvas.save();
            canvas.clipRect(rect);
            drawWidgetsInRect(rect);
            canvas.restore();
        }
        dirtyRects.clear();
    }
};
```

**Note**: MGFX already has dirty rect infrastructure in `WidgetContext` but it's not yet used for rendering optimization.

---

## Recommended Approach

**Use Approach 2 (Pause Render Thread) + WebGPU Fifo**:

1. Keep current WebGPU `Fifo` present mode for vsync when rendering
2. Add condition variable to pause render thread when nothing dirty
3. Wake thread on invalidation, then render+present at vsync
4. No CVDisplayLink needed

This gives us:
- **Zero CPU when idle**: Thread sleeps, no callbacks firing
- **Vsync when rendering**: Fifo mode ensures no tearing
- **Cross-platform**: Same approach works on macOS/Windows/Linux
- **Simple implementation**: Just add dirty flag + condition variable

---

## Implementation for MGFX

### Phase 1: JS-Side Optimization (Done)
- Remove continuous `requestAnimationFrame` loop
- Use `invalidate()` pattern
- **Savings**: Reduces JS execution overhead

### Phase 2: Add Window Invalidation API
```cpp
// In mgfx_window.h:
class Window {
    void invalidate();  // Mark window as needing redraw
    bool isDirty() const;
};
```

### Phase 3: Conditional Frame Rendering
```cpp
// In render callback:
void Window::render() {
    if (!isDirty()) {
        // Still need to handle present for swapchain
        // But skip actual drawing
        presentEmptyFrame();
        return;
    }

    actualRender();
    clearDirty();
}
```

### Phase 4: Render Thread Sleeping
Key implementation - this is where the real power savings come from:

```cpp
// In Context::Impl
std::mutex renderMutex;
std::condition_variable renderCV;
std::atomic<bool> isDirty{true};  // Start dirty for initial draw

void threadMain() {
    while (!shouldStop) {
        // Wait until dirty or stopped
        {
            std::unique_lock<std::mutex> lock(renderMutex);
            renderCV.wait(lock, [this] {
                return isDirty.load() || shouldStop;
            });
        }

        if (shouldStop) break;

        // Clear dirty before rendering
        isDirty.store(false);

        // Render and present (blocks on vsync)
        processUpdates();
        if (!isEmbedded) processEvents();
        renderAllWindows();  // wgpuSurfacePresent blocks until vsync
    }
}

void invalidate() {
    isDirty.store(true);
    renderCV.notify_one();  // Wake render thread
}
```

**Wake sources**:
- `invalidate()` from any thread
- `stop()` to terminate
- Events automatically call `invalidate()` after processing

---

## Verification

Test with Activity Monitor / Instruments:

| State | Expected CPU |
|-------|-------------|
| UI idle, no interaction | <1% |
| Dragging knob | 5-15% |
| Continuous animation (meter) | 10-20% |
| Window resize | 15-25% |

---

## Files to Modify

1. `include/mgfx/mgfx_window.h` and `src/core/mgfx_window.cpp` - Add `invalidate()`, `isDirty()` API
2. `src/core/mgfx_context.cpp` - Modify render loop for conditional rendering
3. `src/js/mgfx_js_window.cpp` - Expose `invalidate()` to JavaScript
4. `src/widgets/mgfx_widget_context.cpp` - Connect dirty rect tracking to window invalidation

---

## References

- [WebGPU Present Modes](https://www.w3.org/TR/webgpu/#enumdef-gpupresentmode)
- [Apple: Minimizing Drawing for Performance](https://developer.apple.com/library/archive/documentation/Cocoa/Conceptual/CocoaDrawingGuide/AdvancedDrawing/AdvancedDrawing.html)
- [Metal Best Practices: Frame Rate](https://developer.apple.com/library/archive/documentation/3DDrawing/Conceptual/MTLBestPracticesGuide/FrameRate.html)
- Existing: `/Users/oli/Dev/MyGraphics/docs/MGFX_VSYNC_BEHAVIOR.md`
