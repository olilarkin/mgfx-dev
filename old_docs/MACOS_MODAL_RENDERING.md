# macOS Modal Loop Rendering

MGFX keeps animations running during macOS modal operations like menu tracking and window dragging.

## The Problem

When you interact with macOS native menus or drag windows by the title bar, the system enters a **modal event loop** that blocks your application's main thread. During this time:
- `SDL_PollEvent()` stops returning events
- Your render loop cannot execute
- Animations freeze

This is standard Cocoa/AppKit behavior - most native apps exhibit this behavior.

## The Solution

MGFX uses `NSTimer` scheduled on `NSRunLoopCommonModes` to continue rendering during modal operations.

Unlike timers scheduled on `NSDefaultRunLoopMode`, timers on `NSRunLoopCommonModes` fire during:
- Menu tracking (`NSEventTrackingRunLoopMode`)
- Window dragging
- Other modal operations

This works because macOS modal operations run their own nested run loop that includes "common modes".

## How It Works

`Context::run()` schedules an `NSTimer` at approximately 60 Hz in
`NSRunLoopCommonModes` and invalidates it when the loop exits. Each
tick checks whether the main loop needs help. It skips rendering when
any of the following conditions holds.

- A frame finished less than 20 ms ago.
- A resize render occurred less than 200 ms ago.
- Rendering or a user callback is already in progress.

Otherwise the timer renders all open windows and records the completion
time. This lets animations continue while a modal loop stalls ordinary
frames. See the [timer callback](../src/core/mgfx_context.cpp).

## Implementation Details

**Files:**
- `src/core/mgfx_modal_timer.h` - Platform-agnostic interface
- `src/core/mgfx_modal_timer_mac.mm` - macOS NSTimer implementation

**Key code pattern:**

```objc
// Create timer
NSTimer* timer = [NSTimer timerWithTimeInterval:1.0/60.0
                                         target:target
                                       selector:@selector(timerFired:)
                                       userInfo:nil
                                        repeats:YES];

// Add to common modes (fires during menu tracking)
[[NSRunLoop currentRunLoop] addTimer:timer forMode:NSRunLoopCommonModes];
```

## Platform Support

| Platform | Modal Rendering |
|----------|-----------------|
| macOS    | Supported via NSTimer |
| Windows  | Not needed (modal loops don't block rendering) |
| Linux    | Not needed (modal loops don't block rendering) |
| Web      | N/A (uses requestAnimationFrame) |

## Comparison with Resize Handling

MGFX also handles smooth rendering during window resize using `SDL_AddEventWatch()`. The difference:

| Operation | Solution | Why |
|-----------|----------|-----|
| Window resize | SDL Event Watcher | Resize generates events during modal loop |
| Menu tracking | NSTimer | Menus generate no events to intercept |

## Related Documentation

- [EFFICIENT_RENDERING.md](EFFICIENT_RENDERING.md) - On-demand rendering and dirty tracking
- [MACOS_APP_BUNDLES.md](MACOS_APP_BUNDLES.md) - macOS app bundle configuration
