---
name: mgfx-examples
description: Scaffold new MGFX example applications. Use when asked to "create a new example", "add a demo", "scaffold an app", "start a new MGFX sample", or "new example".
---

# Creating MGFX Examples

## Checklist

1. Create `examples/{name}/` directory with `main.cpp`, `{name}_demo.h`, `{name}_demo.cpp`
2. Add CMake target in `examples/CMakeLists.txt` (next to similar targets, before the web index block at the end; paths are relative to `examples/`)
3. Update `AGENTS.md` examples list (add entry to the `# Run examples` section)
4. Build and test with `make release && ./build/release/{name}_demo`

## Naming Conventions

| Element | Convention | Example |
|---------|-----------|---------|
| Directory | `snake_case` | `examples/my_thing/` |
| CMake target | `{name}_demo` | `my_thing_demo` |
| Class name | `PascalCase` + `Demo` | `MyThingDemo` |
| Header | `{name}_demo.h` | `my_thing_demo.h` |
| Source | `{name}_demo.cpp` | `my_thing_demo.cpp` |

## Category Selection

Choose the right render callback and includes based on what the example does:

| Category | Render Callback | Key Includes | CMake Guard |
|----------|----------------|--------------|-------------|
| Skia 2D | `setSkiaRenderCallback([](SkCanvas*)` | `SkCanvas.h`, `SkPaint.h` | `SKIA_USE_GRAPHITE` (optional) |
| WebGPU | `setRenderCallback([](WGPURenderPassEncoder)` | `<webgpu/webgpu.h>` | None |
| Canvas API | `setSkiaRenderCallback` + `mgfx::Canvas` | `mgfx_canvas.h` | None |
| JavaScript | Single `main.cpp` only | `mgfx_js.h` | `MGFX_ENABLE_JS` |
| Audio | Skia or WebGPU + audio bridge | `mgfx_audio.h` | `MGFX_ENABLE_SFX` |
| Camera | Skia + camera capture | `mgfx_camera.h` | `MGFX_ENABLE_CAMERA` |
| WebView | WebView embedding | `mgfx_webview.h` | `MGFX_ENABLE_WEBVIEW` |
| Post-process | WebGPU + effect chain | `mgfx_postprocess.h` | None |

## File Templates

### Skia 2D Example (most common)

**`main.cpp`:**

```cpp
#include "{name}_demo.h"
#include "example_app.h"

#ifdef MGFX_HAS_IMGUI
#include <imgui.h>
#endif

int main(int argc, char* argv[]) {
    mgfx::ArgParser args("{name}_demo", "{description}");
    if (!args.parse(argc, argv)) return args.help() ? 0 : 1;

    mgfx::Config config;
    config.title = "MGFX {Title}";
    config.width = 800;
    config.height = 600;
    config.resizable = true;
#ifdef MGFX_HAS_IMGUI
    config.enableImGui = true;
#endif
    args.applyToConfig(config);

    auto ctx = mgfx::Context::Create(config);
    if (!ctx) return 1;

    {ClassName} demo(*ctx);

#ifdef MGFX_HAS_IMGUI
    auto* window = ctx->windows()[0];
    window->setImGuiCallback([&]() {
        ImGui::Begin("{Title}");
        ImGui::Text("FPS: %.1f", ImGui::GetIO().Framerate);
        ImGui::End();
    });
#endif

    ctx->run(args.toRunOptions());
    return 0;
}
```

**`{name}_demo.h`:**

```cpp
#pragma once

#include "mgfx.h"

class SkCanvas;

class {ClassName} {
public:
    explicit {ClassName}(mgfx::Context& ctx);
    ~{ClassName}();

    // Non-copyable
    {ClassName}(const {ClassName}&) = delete;
    {ClassName}& operator=(const {ClassName}&) = delete;

    void onRender(SkCanvas* canvas);
    void onEvent(const mgfx::Event& event);

private:
    mgfx::Window* window_;
};
```

**`{name}_demo.cpp`:**

```cpp
#include "{name}_demo.h"

#include "include/core/SkCanvas.h"
#include "include/core/SkColor.h"
#include "include/core/SkPaint.h"

{ClassName}::{ClassName}(mgfx::Context& ctx) : window_(ctx.windows()[0]) {
#ifdef MGFX_HAS_GRAPHITE
    window_->setSkiaRenderCallback([this](SkCanvas* canvas) { onRender(canvas); });
#endif
    window_->setEventCallback([this](const mgfx::Event& event) { onEvent(event); });
}

{ClassName}::~{ClassName}() = default;

void {ClassName}::onRender(SkCanvas* canvas) {
    canvas->clear(SkColorSetRGB(13, 13, 13));

    // TODO: Add rendering here
}

void {ClassName}::onEvent(const mgfx::Event& event) {
    switch (event.type) {
        case mgfx::Event::Type::Quit:
        case mgfx::Event::Type::WindowCloseRequested:
            break;
        default:
            break;
    }
}
```

### WebGPU Example

**`{name}_demo.h`:**

```cpp
#pragma once

#include "mgfx.h"
#include <webgpu/webgpu.h>

class {ClassName} {
public:
    explicit {ClassName}(mgfx::Context& ctx);
    ~{ClassName}();

    // Non-copyable
    {ClassName}(const {ClassName}&) = delete;
    {ClassName}& operator=(const {ClassName}&) = delete;

    void onRender(WGPURenderPassEncoder encoder);
    void onEvent(const mgfx::Event& event);

private:
    mgfx::Context& ctx_;
    mgfx::Window* window_;

    WGPUShaderModule shaderModule_ = nullptr;
    WGPURenderPipeline pipeline_ = nullptr;

    void createPipeline();
};
```

**`main.cpp`** for WebGPU uses `setRenderCallback` instead of `setSkiaRenderCallback`:

```cpp
auto* window = ctx->windows()[0];
{ClassName} demo(*ctx);

window->setRenderCallback([&](WGPURenderPassEncoder encoder) {
    demo.onRender(encoder);
});

window->setEventCallback([&](const mgfx::Event& event) {
    demo.onEvent(event);
});
```

## CMake Registration

### Basic target (add before the `if(EMSCRIPTEN)` index block at the end of examples/CMakeLists.txt)

```cmake
# {Description} example
add_executable({name}_demo
    {name}/main.cpp
    {name}/{name}_demo.cpp
    {name}/{name}_demo.h
)
target_link_libraries({name}_demo PRIVATE mgfx example_common)
set_target_properties({name}_demo PROPERTIES CXX_STANDARD 20)
target_treat_all_warnings_as_errors({name}_demo)
target_copy_webgpu_binaries({name}_demo)
target_copy_sdl3_binaries({name}_demo)
target_copy_mgfx_binaries({name}_demo)
configure_emscripten_target({name}_demo)
```

`configure_emscripten_target()` gives the example a web page. Leave it out for features that only exist on
native platforms (webviews, popup and transparent windows).

### With feature guard

Wrap the entire block when the example depends on an optional feature:

```cmake
# {Description} example (only when {feature} is enabled)
if({GUARD_VARIABLE})
  add_executable({name}_demo
      {name}/main.cpp
      {name}/{name}_demo.cpp
      {name}/{name}_demo.h
  )
  target_link_libraries({name}_demo PRIVATE mgfx example_common)
  set_target_properties({name}_demo PROPERTIES CXX_STANDARD 20)
  target_treat_all_warnings_as_errors({name}_demo)
  target_copy_webgpu_binaries({name}_demo)
  target_copy_sdl3_binaries({name}_demo)
  target_copy_mgfx_binaries({name}_demo)
  configure_emscripten_target({name}_demo)
endif()
```

### Common guards

| Feature | Guard Variable |
|---------|---------------|
| Skia Graphite | `SKIA_USE_GRAPHITE` |
| JavaScript | `MGFX_ENABLE_JS` |
| Camera | `MGFX_ENABLE_CAMERA` |
| Paragraph/rich text | `MGFX_ENABLE_SKPARAGRAPH` |
| WebView | `MGFX_ENABLE_WEBVIEW` |
| Post-processing | None (always available) |

### Embedded resources

If the example needs bundled assets (images, SVGs, shaders, etc.):

```cmake
mgfx_embed_resources(TARGET {name}_demo
    BASE_DIR {name}/resources
    RESOURCES
        img/texture.png
        shaders/effect.sksl
)
```

## Reference Examples

Use these as templates when creating similar examples:

| Category | Reference | Directory |
|----------|-----------|-----------|
| Skia 2D basics | `skia_demo` | `examples/skia/` |
| WebGPU basics | `triangle_demo` | `examples/triangle/` |
| Canvas API | `canvas_demo` | `examples/canvas/` |
| Runtime shaders | `shader_demo` | `examples/shader/` |
| JavaScript | `js_canvas_demo` | `examples/js_canvas/` |
| Audio visualization | `audio_visualizer` | `examples/audio_visualizer/` |
| Camera | `camera_demo` | `examples/camera/` |
| Post-processing | `postprocess_demo` | `examples/postprocess/` |
| WebView | `webview_demo` | `examples/webview/` |
| Multi-window | `multiwindow_demo` | `examples/multiwindow/` |
| Widgets | `widget_demo` | `examples/widgets/` |
| Rich text | `paragraph_demo` | `examples/paragraph/` |

## AGENTS.md Update

After adding the CMake target, add a line to the examples list in `AGENTS.md`:

```
./build/release/{name}_demo       # {Short description}
```

The list is not sorted: put the line next to similar examples.
