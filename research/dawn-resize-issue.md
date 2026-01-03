# Dawn/WebGPU Resize Issue

## Problem

When maximizing the skia_demo window, the app freezes with a black screen. Only the mouse cursor is visible, and the app becomes unresponsive (can't quit).

## Symptoms

- Black screen after maximize
- Mouse cursor still visible
- Can't close window or quit app
- Main thread appears blocked

## Likely Cause

The `wgpuSurfaceGetCurrentTexture` call may block indefinitely during rapid resize events (like maximize). Possible scenarios:

1. **VSync blocking** - With `PresentMode::Fifo`, the compositor may be in a weird state during window state changes, causing vsync to block indefinitely

2. **Surface state mismatch** - Rapid resize events may leave the surface in an invalid state where texture acquisition blocks

3. **Dawn timeout handling** - Even with `TimedWaitAny` enabled, certain operations may still block

## Attempted Fixes

### 1. Proper surface texture status handling

```cpp
if (surfaceTexture.status == WGPUSurfaceGetCurrentTextureStatus_Timeout) {
    return;  // Skip frame
}
if (surfaceTexture.status == WGPUSurfaceGetCurrentTextureStatus_Outdated ||
    surfaceTexture.status == WGPUSurfaceGetCurrentTextureStatus_Lost) {
    configureSurface();  // Reconfigure and skip
    return;
}
```

### 2. Null texture check

```cpp
if (!surfaceTexture.texture) {
    return;
}
```

## Potential Additional Fixes

1. **Use Immediate present mode during resize** - Temporarily switch to `PresentMode::Immediate` when resize events are detected

2. **Add wgpuDeviceTick calls** - Dawn may need periodic ticking to process async operations

3. **Unconfigure before reconfigure** - Call `wgpuSurfaceUnconfigure` before `wgpuSurfaceConfigure` during resize

4. **Debounce resize events** - Batch rapid resize events and only reconfigure once

5. **Async surface configuration** - Move surface reconfiguration off the main thread

## References

- Skia's GraphiteDawnWindowContext uses similar pattern but has `disableVsync` option
- Dawn's surface API: https://dawn.googlesource.com/dawn/+/refs/heads/main/docs/
