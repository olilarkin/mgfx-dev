# MGFX

A multi-window WebGPU graphics framework using SDL3 for window management, designed for plugins and standalone apps.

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

## Examples

```bash
./build/triangle_demo      # WebGPU triangle with drag-to-move, scroll-to-zoom
./build/skia_demo          # Skia 2D graphics demo
./build/event_viewer       # Event testing/debugging
./build/dialogs_test       # Native dialog testing
./build/multiwindow_demo   # Multi-window support demo
```

## Usage

### Standalone App

```cpp
#include <mgfx/mgfx.h>

int main() {
    mgfx::Context ctx;

    auto* win = ctx.createWindow({.title = "My App", .width = 800, .height = 600});
    win->setRenderCallback([](WGPURenderPassEncoder e) { /* render */ });
    win->setEventCallback([](const mgfx::Event& e) { /* handle events */ });

    ctx.run();  // Blocking event loop
    return 0;
}
```

### Plugin Integration

```cpp
// Attach to existing NSView (macOS) or HWND (Windows)
mgfx::Config config;
config.nativeView = parentView;
config.width = 800;
config.height = 600;

auto ctx = std::make_unique<mgfx::Context>(config);
ctx->setRenderCallback([](WGPURenderPassEncoder e) { /* render */ });
ctx->start();  // Vsync-driven thread (non-blocking)
```

## License

TBC - GPLv3 for now
