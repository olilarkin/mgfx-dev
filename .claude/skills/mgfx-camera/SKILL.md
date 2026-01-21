# mgfx-camera Skill

Use this skill when the user asks about camera capture, webcam, video input, or camera permissions.

## Camera Capture

MGFX provides camera capture via SDL3, outputting frames to WebGPU textures for rendering with Skia or raw WebGPU.

**Requirements:**
- `MGFX_ENABLE_CAMERA=ON` (default)
- macOS: App must be bundled with `NSCameraUsageDescription` in Info.plist
- Not available on Emscripten

## C++ API

```cpp
#include "mgfx_camera.h"

// Enumerate available cameras
auto cameras = mgfx::Camera::enumerate();
for (const auto& cam : cameras) {
    printf("Camera: %s (id: %llu)\n", cam.name.c_str(), cam.id);
}

// Create and open camera
mgfx::Camera camera;
camera.open();  // Opens first available camera
// Or: camera.open(cameras[0].id);  // Open specific camera

// Check permission state
switch (camera.permissionState()) {
    case mgfx::Camera::PermissionState::Pending:
        // Waiting for user to grant permission
        break;
    case mgfx::Camera::PermissionState::Approved:
        // Camera access granted
        break;
    case mgfx::Camera::PermissionState::Denied:
        // Camera access denied
        break;
}

// In render loop: update texture and use it
if (camera.updateTexture(ctx.device(), ctx.queue())) {
    // Frame available - camera.texture() returns WGPUTexture
    // camera.textureView() returns WGPUTextureView
    // camera.width(), camera.height() return frame dimensions
}

// Cleanup
camera.close();
```

## Camera to Skia Integration

Convert camera texture to SkImage for Skia rendering:

```cpp
#include "include/gpu/graphite/BackendTexture.h"
#include "include/gpu/graphite/Image.h"
#include "include/gpu/graphite/dawn/DawnGraphiteTypes.h"

// After camera.updateTexture() succeeds:
auto backendTex = skgpu::graphite::BackendTextures::MakeDawn(camera.texture());
auto image = SkImages::WrapTexture(
    recorder->recorder(),
    backendTex,
    kBGRA_8888_SkColorType,
    kPremul_SkAlphaType,
    SkColorSpace::MakeSRGB()
);

// Draw to canvas
canvas->drawImage(image, x, y);
```

## JavaScript API

For JavaScript camera API, see the **mgfx-js** skill in `.claude/skills/mgfx-js/SKILL.md`.

Quick example:
```javascript
const camera = new Camera();
camera.open();

function draw() {
    if (camera.hasFrame()) {
        const img = camera.getImage();
        ctx.drawImage(img, 0, 0);
    }
}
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

3. **First Launch**: Launch from Finder to trigger permission dialog

The `camera_demo` and `js_canvas_demo` examples are automatically built as app bundles with camera permissions on macOS when `MGFX_ENABLE_CAMERA=ON`.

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
| `updateTexture(device, queue)` | Update WebGPU texture from latest frame |
| `texture()` | Get WGPUTexture |
| `textureView()` | Get WGPUTextureView |
| `width()` | Frame width in pixels |
| `height()` | Frame height in pixels |

## Example: camera_demo

Run the camera demo to test camera capture:

```bash
# macOS: Must run as app bundle for camera permissions
open ./build/release/camera_demo.app
```

The demo shows camera output with real-time rendering and displays permission state.
