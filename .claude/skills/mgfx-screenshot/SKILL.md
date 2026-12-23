---
name: mgfx-screenshot
description: Capture screenshots of MGFX apps and scripts from the GPU framebuffer, with the mgfx command, RunOptions or the FrameCapture API. Use to see or check what an MGFX app renders, capture a region, or save frames from code. Prefer it to OS screenshot tools (screencapture, AppleScript).
---

# MGFX Screenshot Capture

Captures screenshots directly from the GPU framebuffer - more reliable than OS-level screenshot APIs.

## Why Use This Instead of OS Screenshots

- **Reliable**: Captures exact rendered content, no window focus issues
- **Cross-platform**: Works on macOS, Windows, Linux
- **Small files**: JPEG with quality control
- **Fast**: Single command, auto-exits after capture
- **Parseable**: Outputs absolute path to stdout

## Which One to Use

| You have | Use |
|---|---|
| A JavaScript sketch | `mgfx run sketch.js --screenshot` |
| A C++ app you can edit | `RunOptions::screenshotPath` |
| A moment that the code decides | `FrameCapture` in C++ or JavaScript |

## JavaScript Sketches

```bash
mgfx run sketch.js --headless --frames 10 --screenshot out.png
mgfx run sketch.js --headless --frames 10 --screenshot out.jpg --quality 50
mgfx run sketch.js --headless --frames 10 --screenshot part.png --region 100,100,200,150
```

| Option | Description |
|--------|-------------|
| `--screenshot <path>` | Output file (.jpg or .png) |
| `--quality <1-100>` | JPEG quality (default 90; the 70 in `--help` applies to the example apps). Don't shorten it: in `mgfx run`, `-q` means quiet |
| `--frames <n>` | Exit after N frames |
| `--screenshot-frame <n>` | Frame to capture. With `--frames N`, the default is frame N-1 |
| `--region <x,y,w,h>` | Crop, in image pixels |
| `--width <w>`, `--height <h>` | Window size. Don't shorten: in `mgfx run`, `-w` means watch |
| `--no-hidpi` | One image pixel per logical pixel. Otherwise images are twice as large on a Retina display |
| `--headless` | Hidden window. It still needs a GPU |

Without a display or GPU, `mgfx render sketch.js --time 2 -o out.png` draws Canvas 2D sketches, but
not post-processing, WebGPU or WebGL. In an MGFX checkout, the executable is `build/cli/mgfx`
(`make cli`).

## C++ Apps

`Context::run()` takes the same settings:

```cpp
ctx->run({.maxFrames = 3, .screenshotPath = "out.png", .screenshotFrame = 2});
```

`jpegQuality` and `screenshotRegion` are optional. For a hidden window, set `hidden` in the
`mgfx::Config`. Read the path from your own command line to give an app a `--screenshot` option.

## Finding and Viewing the Image

Every capture prints its absolute path to stdout:

```bash
mgfx run sketch.js --headless --frames 10 --screenshot out.png | sed -n 's/^SCREENSHOT://p'
```

Then open the image with your file or image viewing tool and look at it. To show it to the user
on macOS, run `open out.png`.

## C++ FrameCapture API

For programmatic screenshot capture in your own applications, use the `FrameCapture` class:

```cpp
#include <mgfx/mgfx_framecapture.h>

// Create capture for a window. Keep it alive until the capture is done
mgfx::FrameCapture capture(window);

// One-shot capture to file
capture.captureToFile("/tmp/screenshot.png", 90);  // quality 1-100

// Part of the window, in logical pixels
capture.captureToFile("/tmp/region.png", 90, {.x = 0, .y = 0, .w = 200, .h = 150, .valid = true});

// Callback-based capture
capture.capture([](const mgfx::FrameData& frame, bool success) {
    if (success) {
        // Access frame.pixels, frame.width, frame.height
        // frame.bytesPerRow includes 256-byte alignment padding
    }
});

// Accessor-based capture (for polling in render loop)
capture.requestCapture();
// Later...
if (capture.isReady()) {
    const void* data = capture.getBufferData();
    int w = capture.getWidth();
    int h = capture.getHeight();
    // Use the data...
    capture.clearReady();  // Release buffer mapping
}
```

### FrameData Struct

| Field | Type | Description |
|-------|------|-------------|
| `pixels` | `const uint8_t*` | Pointer to pixel data (BGRA/RGBA) |
| `width` | `int` | Frame width in pixels |
| `height` | `int` | Frame height in pixels |
| `bytesPerRow` | `uint32_t` | Bytes per row (includes 256-byte alignment) |
| `format` | `WGPUTextureFormat` | Pixel format |

### FrameCapture Methods

| Method | Description |
|--------|-------------|
| `capture(callback, region)` | One-shot capture with callback |
| `captureToFile(path, quality, region)` | Save directly to PNG/JPEG |
| `requestCapture(region)` | Start accessor-style capture |
| `isPending()` | True while waiting for frame |
| `isReady()` | True when data available |
| `clearReady()` | Release buffer mapping |
| `getBufferData()` | Get pixel data pointer |
| `getWidth/Height()` | Get captured dimensions |
| `getBytesPerRow()` | Get row stride |
| `getFormat()` | Get pixel format |

The same class exists in scripts, with a slightly different API: see the **mgfx-js** skill.

## Important

- **ImGui is not captured**: panels, sliders and FPS counters never appear in the image, so their
  absence is not a fault
- Give an animation a few frames before the capture (`--frames 10`), and capture two different
  frames to check that it moves
- JPEG at quality 50 is enough to check a layout; use PNG for fine detail
- If the image looks out of date, rebuild first
