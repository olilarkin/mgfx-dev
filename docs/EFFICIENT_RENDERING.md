# Efficient Plugin UI Rendering

MGFX can leave a plugin's render thread asleep while its UI is idle.
Choose the loop that matches who owns event processing.

| Entry point | Who drives the next frame? |
| --- | --- |
| `ctx->start()` | The native render worker waits for updates or dirty windows. In an embedded editor, the host calls `ctx->pollEvents()` on its UI thread. |
| `ctx->run()` | A native standalone app owns the main loop and normally renders every iteration. Web builds use the browser's frame loop. |
| `ctx->runFrame()` | An external loop explicitly advances updates, events and rendering by one iteration. Embedded hosts still poll events. |

See the [plugin creation example](../README.md#plugin-integration) and
[window lifetime rules](../Documentation/README.md#window-lifetime).
Threaded mode is unavailable on the web.

## Requesting a frame

Call `window->invalidate()` when visible content changes. To request a
redraw across the context, call `ctx->invalidateAll()`. A dirty flag
requests work. It does not guard the application data a callback reads.

The [render worker](../src/core/mgfx_context.cpp) runs the following cycle.

1. Wait until a window is dirty, an update is queued or a stop is requested.
2. On wake, exit if stopping. Otherwise consume the pending dirty flags.
   Repeated requests before this point coalesce.
3. Run queued updates outside the queue lock. Updates posted from an
   update callback run in the next batch. A queued update can wake the
   worker even when there are no windows.
4. Render all open windows unless stopping. A single dirty window wakes
   the whole context. Invalidation during updates or drawing survives
   for the next iteration.

For animation, request another frame only while there is more to draw.
A callback that invalidates on every invocation keeps the worker active.
Presentation pacing and idle scheduling are separate. Vsync can pace
presented frames while the worker is active.

## Moving data between threads

For ordinary background work, use `ctx->postUpdate()` to transfer a
completed value to the render thread. Ensure captured objects survive
until the update runs. The following example keeps the display state
alive across the queue boundary. Only the render thread reads or mutates
the stored level once rendering starts.

```cpp
#include <mgfx/mgfx.h>
#include <memory>

struct DisplayState {
    float level = 0;
};

void publishLevel(mgfx::Context& context,
                  std::shared_ptr<DisplayState> state, float level) {
    context.postUpdate([state, level] {
        state->level = level;
    });
}
```

An update already wakes the worker. Calling `invalidate()` inside it
can request an additional frame. Keep `postUpdate()` and invalidation
out of real-time audio callbacks. Both can take locks, and queueing a
callable can allocate. Use a [preallocated sender](audio_visualization.md)
in the audio callback. A host UI timer can request frames while meters
are active. Drain the sender on the thread that owns the widgets.

Stop host timers and other producers before teardown. `start()` returns
immediately. A worker callback calling `stop()` only requests a stop.
Call `stop()` from the host to join the worker before destroying the view.

## Widget damage

Window scheduling controls **when** to draw. Widget damage controls
**where** to draw. `Widget::setDirty()` records damage through the
widget context. Arrange a window redraw separately in threaded mode.

- Use `widgets.drawAll(canvas)` on a fresh target or after clearing the
  whole background. It clears the current damage list before drawing the
  root so that newly reported damage survives.
- Use `widgets.draw(canvas)` when the target preserves undamaged pixels.
  It returns immediately for an empty damage list. Otherwise it clips
  to the combined damage path, clears the damaged areas, draws the tree
  once and restores the previous clip. Ensure the tree repaints any
  background erased by that clear.

See [WidgetContext drawing](../src/widgets/mgfx_widget_context.cpp) and
the [interactive widget example](widgets.md#quick-start).

## JavaScript integration

In an MGFX script, keep at most one pending animation callback. The
global `invalidate()` requests a native redraw. `requestAnimationFrame`
queues the script work to run when the host advances the frame.

```javascript
let pending = false;
function requestDraw() {
    if (pending) return;
    pending = true;
    requestAnimationFrame(() => {
        pending = false;
        draw();  // Your drawing function
    });
    invalidate();
}

canvas.addEventListener('mousedown', requestDraw);
requestDraw();  // Initial frame
```

Call `requestDraw()` after changing the displayed state. In a continuous
standalone loop this coalesces script work while the native loop continues.

## Verification

- Count render callbacks with the editor idle, then change one control.
  Check for an initial frame, an idle interval and a redraw.
- Post an update while idle and verify the next render sees the new value.
  Invalidate once during rendering and check that another frame follows.
- Exercise multiple windows and confirm that a request in one can draw
  the others. Profile with your actual window sizes and presentation mode.
- Close an idle editor and one with an active animation. Verify the host
  joins the worker before releasing the parent view.
