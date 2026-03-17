---
name: mgfx-screenshot
description: Capture screenshots of MGFX example applications using built-in framebuffer capture. Use this instead of OS screenshot APIs (screencapture, AppleScript) for reliable, cross-platform screenshots of shader_demo, lygia_demo, canvas_demo, skia_demo, js_canvas_demo, widget_demo, and other MGFX examples.
---

# MGFX Screenshot Capture

Captures screenshots directly from the GPU framebuffer - more reliable than OS-level screenshot APIs.

## Why Use This Instead of OS Screenshots

- **Reliable**: Captures exact rendered content, no window focus issues
- **Cross-platform**: Works on macOS, Windows, Linux
- **Small files**: JPEG with quality control (default 70)
- **Fast**: Single command, auto-exits after capture
- **Parseable**: Outputs absolute path to stdout

## Basic Screenshot

Run any MGFX example with these CLI options:

```bash
./build/release/EXAMPLE_NAME --screenshot OUTPUT.jpg -q QUALITY --frames N
```

### Parameters

| Option | Description |
|--------|-------------|
| `-h, --help` | Show help message |
| `-s, --screenshot <path>` | Output file (.jpg or .png) |
| `-q, --quality <1-100>` | JPEG quality (default 70, lower = smaller) |
| `-f, --frames <n>` | Exit after N frames (use 2-3 for stable render) |
| `-w, --width <w>` | Window width |
| `--height <h>` | Window height (no short flag to avoid `-h` conflict)

## Widget Screenshots (widget_demo)

Capture individual UI widgets with visual feedback (crosshairs + flash):

```bash
# By widget name
./build/release/widget_demo --widget-name gain-knob --screenshot /tmp/knob.jpg -q 80

# By widget tag
./build/release/widget_demo --widget-tag 1 --screenshot /tmp/widget.jpg -q 80

# List all widgets with names, tags, and bounds
./build/release/widget_demo --list-widgets
```

### Widget Options

| Option | Description |
|--------|-------------|
| `--widget-name <name>` | Screenshot widget by name (e.g., "gain-knob") |
| `--widget-tag <n>` | Screenshot widget by tag number |
| `--region <x,y,w,h>` | Screenshot rectangular region |
| `--list-widgets` | List all widgets and exit |

### Visual Feedback

When capturing widgets, visual feedback shows the AI's screenshot activity:
- **Red crosshairs** mark the widget bounds (1 second)
- **White flash** on the region before capture (300ms)

This helps users see what the AI is doing. The feedback is rendered but not captured in the final screenshot.

### Available Widgets in widget_demo

| Name | Tag | Type |
|------|-----|------|
| `gain-knob` | 1 | VectorKnob |
| `pan-knob` | 2 | VectorKnob |
| `reverb-slider` | 3 | VectorSlider |
| `delay-slider` | 4 | VectorSlider |
| `mute-button` | 5 | VectorButton |
| `solo-button` | 6 | VectorButton |
| `channel-switch` | 7 | VectorSwitch |

## Capture and Get Path

The screenshot path is output with a `SCREENSHOT:` prefix for easy parsing:

```bash
# Run and capture - look for SCREENSHOT: line
./build/release/shader_demo --screenshot /tmp/screenshot.jpg -q 50 --frames 2

# Output includes: SCREENSHOT:/tmp/screenshot.jpg
# Parse with: grep "^SCREENSHOT:" | sed 's/SCREENSHOT://'
```

## Available Examples

| Executable | Description |
|------------|-------------|
| `skia_demo` | 2D graphics with Skia |
| `canvas_demo` | HTML5-like Canvas 2D API |
| `shader_demo` | SkSL runtime shader gallery |
| `lygia_demo` | LYGIA shader library demos |
| `paragraph_demo` | Rich text paragraph layout |
| `js_canvas_demo` | JavaScript canvas scripting |
| `widget_demo` | Widget system demo (supports widget screenshots) |
| `triangle_demo` | Basic WebGPU triangle |
| `offscreen3d_demo` | 3D rendering to texture |

## Quick Examples

```bash
# Full window screenshot
./build/release/shader_demo --screenshot /tmp/shader.jpg -q 50 --frames 2

# Widget screenshot with visual feedback
./build/release/widget_demo --widget-name gain-knob --screenshot /tmp/knob.jpg -q 80

# Region screenshot
./build/release/widget_demo --region 100,100,200,150 --screenshot /tmp/region.jpg -q 80

# Canvas demo at 800x600
./build/release/canvas_demo --width 800 --height 600 --screenshot /tmp/canvas.jpg --frames 2
```

## Viewing the Screenshot

After capture, use the Read tool to view the image:

```bash
# Capture
./build/release/widget_demo --widget-name gain-knob --screenshot /tmp/knob.jpg -q 80
# Then use Read tool on /tmp/knob.jpg to view it
```

On macOS, if the user wants to view the screenshot externally:

```bash
open /tmp/knob.jpg
```

## C++ FrameCapture API

For programmatic screenshot capture in your own applications, use the `FrameCapture` class:

```cpp
#include <mgfx_framecapture.h>

// Create capture for a window
mgfx::FrameCapture capture(window);

// One-shot capture to file
capture.captureToFile("/tmp/screenshot.png", 90);  // quality 1-100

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

## Important

- **ImGui overlays are NOT captured** in screenshots — the framebuffer capture runs before the ImGui render pass, so any ImGui UI (debug panels, FPS counters, etc.) will not appear in the captured image
- For widget screenshots, don't use `--frames` - the app auto-exits after capture
- For full-window screenshots, use `--frames 2` to auto-exit
- Use `-q 50` for small files (~10-20KB), `-q 70` for better quality
- The absolute path is printed to stdout, logs go to stderr
- If build is stale, run `cmake --build --preset release` first
