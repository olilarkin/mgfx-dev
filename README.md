# MGFX

A multi-window WebGPU graphics framework using SDL3 for window management, designed for plugins and standalone apps.

[Run the web examples](https://olilarkin.github.io/mgfx/) in a browser with WebGPU and JSPI.
The [Web examples workflow](.github/workflows/web-examples.yml) publishes the public site
from `main` using GitHub Pages with GitHub Actions as its source. It needs the
`JSENGINE_DEPLOY_KEY` secret, a read-only deploy key for the private jsengine submodule.

Run `make web-serve-examples` to preview locally. To stage the same files as CI, run
`make web-release` followed by
`cmake --install build/web-release --component web-examples --prefix "$PWD/build/site"`.
Each example registered with `configure_emscripten_target` is included automatically.

## Feature Overview

### Core Framework
- **Multi-window support** - Create and manage multiple windows with independent rendering and event handling
- **WebGPU rendering** - Modern GPU API with Dawn (via Skia Graphite)
- **Dual run modes** - Blocking `run()` for standalone apps; non-blocking `start()`/`stop()` for plugins
- **Thread-safe updates** - `postUpdate()` queue for safe cross-thread communication (e.g., audio→UI)
- **HiDPI/Retina support** - Automatic display scale detection and pixel-perfect rendering

### 2D Graphics (Skia Graphite)
- **Canvas2D API** - HTML5 Canvas-compatible 2D rendering context
  - Path drawing (lines, curves, arcs, beziers, rounded rects)
  - Fill and stroke with colors, gradients, and patterns
  - Text rendering with CSS font syntax
  - Image drawing with source/destination rectangles
  - Compositing operations (source-over, multiply, screen, etc.)
  - Clipping and transformations
  - Shadow effects
- **Path2D** - Reusable path objects with SVG path data string support
- **Gradients & Patterns** - Linear/radial gradients and image patterns with transforms
- **Pixel manipulation** - ImageData for direct pixel access (getImageData/putImageData)

### Runtime Shaders (SkSL)
- **GPU shaders** - Custom effects via SkSL (Skia Shading Language)
- **Three shader types**:
  - Shader: `vec4 main(vec2 fragCoord)` - Full-screen procedural effects
  - ColorFilter: `vec4 main(vec4 inColor)` - Color adjustments and post-processing
  - Blender: `vec4 main(vec4 src, vec4 dst)` - Custom blend modes
- **Uniform support** - Float, int, vectors (2/3/4), matrices, and arrays
- **File loading** - Load `.sksl` files at runtime

### SVG Support
- **SVGDocument** - Load and render vector graphics
- **Responsive sizing** - Container size for relative dimensions
- **Canvas2D integration** - Draw SVGs directly via `drawSVG()`

### Rich Text (Skia skparagraph)
- **ParagraphBuilder** - Styled multi-line text layout
- **Text styles** - Font family, size, color, bold, italic, decorations
- **Paragraph styles** - Alignment (left/right/center/justify), line height, max lines, ellipsis
- **BiDi support** - Left-to-right and right-to-left text
- **Hit testing** - Character position from coordinates
- **Custom fonts** - Register fonts from files or resources

### Text Input Widget
- **TextInput** - Native-feel text editing
- **Selection** - Click, drag, double-click word selection
- **Keyboard shortcuts** - Ctrl+A/C/V/X/Z, arrow keys, Home/End
- **Multi-line option** - Single-line or multi-line modes
- **Styling** - Configurable colors for text, selection, cursor, placeholder

### Event System
- **Unified Event type** - Consistent handling across all input types
- **Input devices**:
  - Mouse (motion, buttons, wheel)
  - Keyboard (key up/down, text input, modifiers)
  - Touch (multi-touch with finger tracking)
  - Pen/tablet (pressure, tilt, rotation, eraser)
  - Joystick and Gamepad (axes, buttons, touchpad, sensors)
- **Window events** - Resize, move, focus, close, display scale changes
- **Application events** - Quit, background/foreground transitions, theme changes
- **Drag & drop** - File and text drop events with position

### Native Dialogs
- **File dialogs** - Open/save single file, open multiple files, select directory
- **Message boxes** - OK, OK/Cancel, Yes/No, Yes/No/Cancel, Retry/Cancel
- **Color picker** - System color chooser with live updates
- **Popup menus** - Native context menus with submenus, checkmarks, separators
- **Clipboard** - Get/set text, copy file paths
- **URL opening** - Launch URLs in system browser
- **File dragging** - Initiate drag operations from your app

### Resource Management
- **Virtual paths** - Uniform `res://` scheme across platforms
- **Image loading** - PNG, JPEG, GIF, BMP, ICO with automatic caching
- **HiDPI variants** - Auto-selection of @2x images based on display scale
- **Font loading** - TTF, OTF, TTC typeface loading
- **SVG loading** - Vector graphics from resources
- **Embedded resources** - CMake integration for bundling assets

### ImGui Integration
- **Optional Dear ImGui** - Enable with `MGFX_ENABLE_IMGUI=ON`
- **Per-window contexts** - Independent ImGui state per window
- **Event routing** - Automatic input capture detection
- **HiDPI fonts** - Automatic font rebuilding on scale changes

### JavaScript Scripting (Optional)
- **[p5.js on native MGFX](examples/p5_js/README.md)** - Run global and instance-mode 2D sketches with `js_canvas_demo --p5 sketch.js`
- **[Three.js on native WebGPU](examples/three_js/README.md)** - Run ES modules with the npm build of Three.js, including an animated example with OrbitControls
- **[TypeGPU on native WebGPU](examples/typegpu/README.md)** - Compile TypeScript shaders and run eight upstream examples, including boids, confetti and ray marching
- **QuickJS integration** - Enable with `MGFX_ENABLE_JS=ON`
- **ES modules** - Modern JavaScript module loading
- **Canvas2D bindings** - Full Canvas API accessible from JavaScript
- **Timer support** - setTimeout, setInterval, requestAnimationFrame
- **Hot reload** - Reload scripts without restarting
- **Event dispatch** - Handle input events in JavaScript

### System Fonts
- **Font enumeration** - List all available font families
- **Style querying** - Get available weights, widths, italic variants

### Plugin Embedding
- **Native view attachment** - Embed in NSView (macOS) or HWND (Windows)
- **Non-blocking mode** - Vsync-driven render thread via `start()`/`stop()`
- **Static linking** - `MGFX_STATIC` option for self-contained plugins

## Requirements

- C++17 compiler
- CMake 3.11+
- Ninja (optional, recommended)
- ccache (optional, for faster rebuilds)

## Building

```bash
# Basic build
cmake -B build
cmake --build build

# With Ninja (faster)
cmake -B build -G Ninja
cmake --build build

# With Ninja + ccache (fastest rebuilds)
cmake -B build -G Ninja -DCMAKE_C_COMPILER_LAUNCHER=ccache -DCMAKE_CXX_COMPILER_LAUNCHER=ccache
cmake --build build
```

On macOS, install dependencies with:
```bash
brew install ninja ccache
```

## Build Options

| Option | Default | Description |
|--------|---------|-------------|
| `MGFX_STATIC` | OFF | Static linking: self-contained apps and plugins. On Windows this gives a single `.exe`; see [Distributing a Windows App](Documentation/README.md#distributing-a-windows-app) |
| `MGFX_ENABLE_IMGUI` | ON | Enable Dear ImGui integration |
| `SKIA_USE_GRAPHITE` | ON | Use Skia Graphite GPU backend with Dawn |
| `MGFX_ENABLE_VIDEO` | OFF | [Movie playback](Documentation/video.md) on macOS, iOS, Windows and Linux: AVFoundation on Apple, libmpv elsewhere (`make release VIDEO=1`). |
| `MGFX_ENABLE_CAMERA` | OFF | Enable SDL3 camera capture. Web Make targets enable this automatically. |

## Examples

```bash
./build/triangle_demo      # WebGPU triangle with drag-to-move, scroll-to-zoom
./build/skia_demo          # Skia 2D graphics demo
./build/event_viewer       # Event testing/debugging
./build/dialogs_test       # Native dialog testing
./build/multiwindow_demo   # Multi-window support demo
```

## Usage

### CMake integration

When embedding the checkout in a host project, link the `mgfx` target.

```cmake
set(MGFX_BUILD_EXAMPLES OFF CACHE BOOL "")
add_subdirectory(mgfx)
target_link_libraries(my_app PRIVATE mgfx)
```

Use `#include <mgfx/mgfx.h>` or a specific header such as
`#include <mgfx/mgfx_canvas.h>`. The target also supports existing short
includes such as `#include "mgfx_canvas.h"`.

For manual builds, replace the old `src/` include path with `include/`.
Add `include/mgfx/` as well if your code uses short includes. Installed
headers have the same layout under the configured install include directory.
Optional headers depend on the enabled features.

### Standalone App

```cpp
#include <mgfx/mgfx.h>

int main() {
    auto ctx = mgfx::Context::Create();
    if (!ctx) return 1;

    auto* win = ctx->createWindow({.title = "My App", .width = 800, .height = 600});
    if (!win) return 1;
    win->setRenderCallback([](WGPURenderPassEncoder) { /* render */ });
    win->setEventCallback([](const mgfx::Event&) { /* handle events */ });

    ctx->run();  // Blocking event loop
    return 0;
}
```

### Plugin Integration

```cpp
#include <mgfx/mgfx.h>

// Pass an NSView on macOS or an HWND on Windows.
std::unique_ptr<mgfx::Context> attachEditor(void* parentView) {
    mgfx::Config config;
    config.nativeView = parentView;
    config.width = 800;
    config.height = 600;

    auto ctx = mgfx::Context::Create(config);
    if (!ctx) return nullptr;
    auto* window = ctx->windows().front();
    window->setRenderCallback([](WGPURenderPassEncoder) { /* render */ });
    ctx->start();
    return ctx;
}
```

Keep the returned context alive for the lifetime of the editor. Call
`ctx->pollEvents()` from the host UI thread and `ctx->stop()` before
destroying the parent view.

## License

TBC - GPLv3 for now
