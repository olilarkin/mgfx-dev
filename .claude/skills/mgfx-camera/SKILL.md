---
name: mgfx-camera
description: Capture camera or webcam video in MGFX apps with mgfx::Camera, as WebGPU textures for Skia or raw WebGPU rendering. Use for webcam input, live video, camera selection, or camera permission problems.
---

# mgfx-camera Skill

Use this skill when the user asks about camera capture, webcam, video input, or camera permissions.

## Camera Capture

MGFX provides camera capture via SDL3, outputting frames to WebGPU textures for rendering with Skia or raw WebGPU.

**Requirements:**
- A build with `MGFX_ENABLE_CAMERA=ON`. It is **off by default** in framework builds, so set it
  before `add_subdirectory(mgfx)`: `set(MGFX_ENABLE_CAMERA ON CACHE BOOL "")`. In an MGFX
  checkout, use `make release CAMERA=1`. Code can test for it with `#ifdef MGFX_HAS_CAMERA`.
- The `mgfx` CLI is normally built with it: check `features.camera` in `mgfx capabilities --json`
- macOS: `NSCameraUsageDescription` in the app's Info.plist (see below)
- Web: works through the browser's own camera and permission prompt. The web make targets
  turn the option on. There is one device, and each frame is copied before the upload

## C++ API

```cpp
#include <mgfx/mgfx_camera.h>

// Enumerate available cameras
for (const auto& cam : mgfx::Camera::enumerate()) {
    printf("%s (id: %u)\n", cam.name.c_str(), cam.id);  // also cam.position: front or back
}

mgfx::Camera camera;
if (!camera.open()) {   // First available camera, or camera.open(id)
    // No camera, or it could not be opened
}

// Permission is decided after open(), so check it every frame, not once
switch (camera.permissionState()) {
    case mgfx::Camera::PermissionState::Pending:  break;  // waiting for the user
    case mgfx::Camera::PermissionState::Approved: break;
    case mgfx::Camera::PermissionState::Denied:   break;  // also the state when not open
}

camera.close();
```

`updateTexture()` returns true only when a **new** frame was uploaded. Cameras are usually
slower than the display, so don't draw only when it returns true, or the picture flickers.
Call it every frame and draw whenever `texture()` is set: it keeps the last frame.

## Camera to Skia Integration

Wrap the texture as an `SkImage` in each frame that draws it:

```cpp
#include <mgfx/mgfx_graphite.h>
#include "include/core/SkCanvas.h"
#include "include/core/SkColorSpace.h"
#include "include/core/SkImage.h"
#include "include/gpu/graphite/BackendTexture.h"
#include "include/gpu/graphite/Image.h"
#include "include/gpu/graphite/dawn/DawnGraphiteTypes.h"

window->setSkiaRenderCallback([&](SkCanvas* canvas) {
    camera.updateTexture(ctx->device(), ctx->queue());
    if (!camera.texture()) return;  // no frame yet

    auto backendTex = skgpu::graphite::BackendTextures::MakeDawn(camera.texture());
    auto image = SkImages::WrapTexture(
        window->graphiteRecorder()->recorder(), backendTex,
        kBGRA_8888_SkColorType, kPremul_SkAlphaType, SkColorSpace::MakeSRGB());
    if (image) canvas->drawImage(image, 0, 0);
});
```

For raw WebGPU, bind `camera.textureView()`. The texture is replaced if the frame size changes.

## JavaScript API

Scripts use the `CameraCapture` class; the **mgfx-js** skill has more on it.

```javascript
const camera = new CameraCapture();
camera.open();

function draw() {
    // Unlike the C++ call, true whenever there is a frame to draw, new or not
    if (camera.updateFrame()) {
        camera.draw(0, 0, canvas.width, canvas.height);
    }
    requestAnimationFrame(draw);
}
requestAnimationFrame(draw);
```

## macOS Permissions

Camera access on macOS requires:

1. **App Bundle**: The executable must be in a `.app` bundle
2. **Info.plist**: Must contain `NSCameraUsageDescription`:

```xml
<key>NSCameraUsageDescription</key>
<string>This app requires camera access to display video.</string>
<key>NSCameraUseContinuityCameraDeviceType</key>
<true/>
```

3. **First Launch**: Launch from Finder, or with `open MyApp.app`, to trigger the permission dialog

See the **mgfx-macos** skill for the CMake setup. The `mgfx` CLI needs no bundle: it carries
an Info.plist with the camera description inside the executable.

## Supported Pixel Formats

The camera module automatically converts these formats to BGRA for WebGPU:
- BGRA32, BGRX32 (direct copy)
- RGBA32, RGBX32 (channel swap)
- RGB24, BGR24 (add alpha)
- YUY2, UYVY (YUV 4:2:2)
- NV12 (YUV 4:2:0)

## Camera Class Reference

| Method | Description |
|--------|-------------|
| `enumerate()` | Static: list available cameras |
| `open()` | Open first available camera |
| `open(id)` | Open specific camera by ID |
| `close()` | Close camera |
| `isOpen()` | Check if camera is open |
| `permissionState()` | Get permission status |
| `isApproved()` | Shorthand for the approved state |
| `updateTexture(device, queue)` | Upload the latest frame; true if it was new |
| `texture()` | Get WGPUTexture |
| `textureView()` | Get WGPUTextureView |
| `width()` | Frame width in pixels |
| `height()` | Frame height in pixels |

## Checking That It Works

With the `mgfx` CLI, save the JavaScript example above as `camera.js` and run
`mgfx run camera.js`. It tests the camera and permission without a C++ build.
