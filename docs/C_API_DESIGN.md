# MGFX C API Design Document

## Executive Summary

This document specifies the design of a C API layer for MGFX, enabling bindings from Swift, Rust, Python, and other languages. The architecture uses ANGLE as the GPU abstraction layer (with Dawn as an optional backend), and supports both Skia Ganesh and NanoVG as 2D renderers.

**Goals:**
- Stable C ABI for cross-language bindings
- Runtime GPU backend selection with automatic fallback
- Support for lightweight (NanoVG) and full-featured (Skia) 2D rendering
- Robust operation on RDP, VMs, and older hardware

---

## Table of Contents

1. [Architecture Overview](#1-architecture-overview)
2. [Design Principles](#2-design-principles)
3. [Naming Conventions](#3-naming-conventions)
4. [Error Handling](#4-error-handling)
5. [Memory Management](#5-memory-management)
6. [Callback Patterns](#6-callback-patterns)
7. [GPU Backend Layer](#7-gpu-backend-layer)
8. [2D Renderer Abstraction](#8-2d-renderer-abstraction)
9. [Core C API Specification](#9-core-c-api-specification)
10. [Feature Detection](#10-feature-detection)
11. [C++ Wrapper Layer](#11-c-wrapper-layer)
12. [Build Configuration](#12-build-configuration)
13. [Migration Guide](#13-migration-guide)
14. [Appendix: Full API Reference](#appendix-full-api-reference)

---

## 1. Architecture Overview

### 1.1 Layer Diagram

```
┌─────────────────────────────────────────────────────────────────┐
│                     Application Code                             │
│              (Swift, Rust, Python, C, C++)                       │
├─────────────────────────────────────────────────────────────────┤
│                                                                  │
│  ┌─────────────────┐              ┌─────────────────────────┐   │
│  │   mgfx C API    │              │   mgfx C++ Wrapper      │   │
│  │   (primary)     │              │   (convenience)         │   │
│  └────────┬────────┘              └────────────┬────────────┘   │
│           │                                    │                 │
│           └──────────────┬─────────────────────┘                 │
│                          ▼                                       │
├─────────────────────────────────────────────────────────────────┤
│                  MGFX Core Implementation                        │
├─────────────────────────────────────────────────────────────────┤
│  2D Renderer (compile-time selection)                            │
│  ┌─────────────────────┐    ┌─────────────────────┐             │
│  │    Skia Ganesh      │    │      NanoVG         │             │
│  │  (full featured)    │    │   (lightweight)     │             │
│  └──────────┬──────────┘    └──────────┬──────────┘             │
│             └──────────────┬───────────┘                         │
│                            ▼                                     │
│                    OpenGL ES 3.0 API                             │
├─────────────────────────────────────────────────────────────────┤
│                         ANGLE                                    │
│  ┌─────────┐  ┌─────────┐  ┌─────────┐  ┌─────────┐            │
│  │  Dawn   │  │ D3D11   │  │  Metal  │  │ Vulkan  │            │
│  │(WebGPU) │  │(Windows)│  │ (macOS) │  │ (Linux) │            │
│  └────┬────┘  └─────────┘  └─────────┘  └─────────┘            │
│       ▼                                                          │
│  ┌─────────┐                                                     │
│  │Vulkan/  │                                                     │
│  │Metal    │                                                     │
│  └─────────┘                                                     │
├─────────────────────────────────────────────────────────────────┤
│                    SDL3 (Windowing)                              │
└─────────────────────────────────────────────────────────────────┘
```

### 1.2 Backend Compatibility Matrix

| Environment      | ANGLE→Dawn | ANGLE→D3D11 | ANGLE→Metal | ANGLE→Vulkan |
|------------------|:----------:|:-----------:|:-----------:|:------------:|
| Windows Desktop  | ✓          | ✓           | —           | ✓            |
| Windows RDP      | ✗          | ✓           | —           | ✗            |
| Windows VM       | ⚠️          | ✓           | —           | ⚠️            |
| macOS            | ✓          | —           | ✓           | —            |
| macOS VM         | ⚠️          | —           | ⚠️           | —            |
| Linux X11        | ✓          | —           | —           | ✓            |
| Linux Wayland    | ✓          | —           | —           | ✓            |
| Linux Headless   | ⚠️          | —           | —           | ✓*           |

*With SwiftShader (software Vulkan)

### 1.3 2D Renderer Comparison

| Feature                | Skia Ganesh | NanoVG  |
|------------------------|:-----------:|:-------:|
| Binary size            | ~15 MB      | ~150 KB |
| Path fill/stroke       | ✓           | ✓       |
| Bezier curves          | ✓           | ✓       |
| Gradients              | ✓ (all)     | ✓ (linear, radial, box) |
| Images                 | ✓           | ✓       |
| Basic text             | ✓           | ✓       |
| Complex text shaping   | ✓ (HarfBuzz)| ✗       |
| Rich text (Paragraph)  | ✓           | ✗       |
| SVG rendering          | ✓           | ✗       |
| Runtime shaders (SkSL) | ✓           | ✗       |
| Path boolean ops       | ✓           | ✗       |
| Image filters          | ✓           | ✗       |
| Bidirectional text     | ✓           | ✗       |

---

## 2. Design Principles

### 2.1 Guiding Principles

1. **C89 Compatible Headers**: All public headers compile as C89 for maximum compatibility
2. **Opaque Handles**: All objects exposed as opaque pointers (`MGFXContext*`, etc.)
3. **Explicit Ownership**: Clear create/destroy pairs, no hidden reference counting
4. **No Exceptions**: All errors returned via return codes or out parameters
5. **Thread Safety**: Documented per-function; most require main thread
6. **Zero Global State**: All state contained in explicit context objects
7. **Stable ABI**: Binary compatibility across minor versions

### 2.2 API Tiers

| Tier | Description | Backend Requirement |
|------|-------------|---------------------|
| **Core** | Context, Window, Events, basic Canvas | Any |
| **Standard** | Full Canvas2D, Path2D, Images, Gradients | Any |
| **Extended** | Paragraph, SVG, RuntimeShader, Path booleans | Skia only |

---

## 3. Naming Conventions

### 3.1 General Rules

```c
// Prefix: mgfx_
// Object: lowercase with underscores
// Action: verb_noun or verb

mgfx_<object>_<action>()
mgfx_<object>_<property>_get()
mgfx_<object>_<property>_set()
```

### 3.2 Examples

```c
// Context
MGFXContext* mgfx_context_create(const MGFXConfig* config);
void mgfx_context_destroy(MGFXContext* ctx);
void mgfx_context_run(MGFXContext* ctx);
MGFXBackend mgfx_context_backend_get(MGFXContext* ctx);

// Window
MGFXWindow* mgfx_window_create(MGFXContext* ctx, const MGFXWindowConfig* config);
void mgfx_window_destroy(MGFXWindow* win);
int mgfx_window_width_get(MGFXWindow* win);
void mgfx_window_title_set(MGFXWindow* win, const char* title);

// Canvas
void mgfx_canvas_fill_rect(MGFXCanvas* ctx, float x, float y, float w, float h);
void mgfx_canvas_stroke_style_set(MGFXCanvas* ctx, MGFXColor color);
void mgfx_canvas_stroke_style_set_gradient(MGFXCanvas* ctx, MGFXGradient* grad);

// Path
MGFXPath* mgfx_path_create(void);
void mgfx_path_move_to(MGFXPath* path, float x, float y);
void mgfx_path_line_to(MGFXPath* path, float x, float y);
```

### 3.3 Type Naming

```c
// Opaque handles: MGFX<Name>
typedef struct MGFXContext MGFXContext;
typedef struct MGFXWindow MGFXWindow;
typedef struct MGFXCanvas MGFXCanvas;

// Enums: MGFX<Category>_<VALUE>
typedef enum {
    MGFX_BACKEND_AUTO,
    MGFX_BACKEND_ANGLE_DAWN,
    MGFX_BACKEND_ANGLE_D3D11,
    // ...
} MGFXBackend;

// Structs: MGFX<Name>
typedef struct {
    float x, y, width, height;
} MGFXRect;

// Callbacks: MGFX<Name>Fn
typedef void (*MGFXRenderFn)(void* user_data, MGFXCanvas* canvas);
typedef void (*MGFXEventFn)(void* user_data, const MGFXEvent* event);
```

### 3.4 Constants

```c
#define MGFX_VERSION_MAJOR 1
#define MGFX_VERSION_MINOR 0
#define MGFX_VERSION_PATCH 0

#define MGFX_DEFAULT_WIDTH  640
#define MGFX_DEFAULT_HEIGHT 480
```

---

## 4. Error Handling

### 4.1 Error Codes

```c
typedef enum {
    MGFX_OK = 0,

    // General errors (1-99)
    MGFX_ERROR_UNKNOWN = 1,
    MGFX_ERROR_INVALID_ARGUMENT = 2,
    MGFX_ERROR_NULL_POINTER = 3,
    MGFX_ERROR_OUT_OF_MEMORY = 4,

    // Initialization errors (100-199)
    MGFX_ERROR_INIT_FAILED = 100,
    MGFX_ERROR_NO_BACKEND = 101,
    MGFX_ERROR_BACKEND_FAILED = 102,
    MGFX_ERROR_WINDOW_FAILED = 103,

    // Resource errors (200-299)
    MGFX_ERROR_FILE_NOT_FOUND = 200,
    MGFX_ERROR_INVALID_FORMAT = 201,
    MGFX_ERROR_SHADER_COMPILE = 202,

    // Feature errors (300-399)
    MGFX_ERROR_FEATURE_NOT_AVAILABLE = 300,
    MGFX_ERROR_SKIA_REQUIRED = 301,
} MGFXResult;
```

### 4.2 Error Retrieval

```c
// Get last error message (thread-local)
const char* mgfx_error_message(void);

// Get extended error info
typedef struct {
    MGFXResult code;
    const char* message;
    const char* file;      // Source file (debug builds)
    int line;              // Source line (debug builds)
} MGFXError;

const MGFXError* mgfx_error_last(void);
void mgfx_error_clear(void);
```

### 4.3 Usage Patterns

```c
// Pattern 1: Check return code
MGFXResult result = mgfx_shader_compile(shader, source);
if (result != MGFX_OK) {
    printf("Shader error: %s\n", mgfx_error_message());
    return;
}

// Pattern 2: NULL return indicates error
MGFXContext* ctx = mgfx_context_create(&config);
if (!ctx) {
    printf("Failed to create context: %s\n", mgfx_error_message());
    return;
}

// Pattern 3: Boolean success
if (!mgfx_image_load(image, "photo.png")) {
    printf("Load failed: %s\n", mgfx_error_message());
}
```

---

## 5. Memory Management

### 5.1 Ownership Rules

1. **Create/Destroy Pairs**: Objects created with `_create` must be freed with `_destroy`
2. **No Hidden Copies**: Passing an object to a function does not transfer ownership
3. **Borrowed References**: Functions returning `const` pointers return borrowed refs
4. **String Ownership**: Input strings are copied; output strings are owned by MGFX

### 5.2 Lifetime Diagram

```
mgfx_context_create() ─────────────────────┐
        │                                   │
        ▼                                   │
  MGFXContext* ◄───────── valid ───────────┤
        │                                   │
        ├─► mgfx_window_create() ──────────┤
        │           │                       │
        │           ▼                       │
        │     MGFXWindow* ◄── valid ───────┤
        │           │                       │
        │           ├─► use window...       │
        │           │                       │
        │           ▼                       │
        │   mgfx_window_destroy() ◄────────┤
        │                                   │
        ▼                                   │
  mgfx_context_destroy() ◄─────────────────┘
```

### 5.3 Object Hierarchies

```c
// Parent-child relationships
// Destroying parent implicitly destroys children

MGFXContext
├── MGFXWindow (destroyed with context, or explicitly)
│   └── [per-window resources]
└── [shared resources: device, queue, etc.]

// Independent objects (must destroy explicitly)
MGFXPath      // Standalone, no parent
MGFXGradient  // Standalone
MGFXImage     // Standalone
MGFXShader    // Standalone (Skia-only)
```

### 5.4 Examples

```c
// Correct: explicit cleanup
MGFXContext* ctx = mgfx_context_create(&config);
MGFXWindow* win = mgfx_window_create(ctx, &win_config);
MGFXPath* path = mgfx_path_create();

// ... use objects ...

mgfx_path_destroy(path);
mgfx_window_destroy(win);    // Optional: context destroy would also clean up
mgfx_context_destroy(ctx);

// Correct: let context clean up windows
MGFXContext* ctx = mgfx_context_create(&config);
mgfx_window_create(ctx, &win_config);  // Don't store, context owns it
mgfx_context_destroy(ctx);             // Cleans up all windows
```

---

## 6. Callback Patterns

### 6.1 Callback Signature Convention

All callbacks follow this pattern:
```c
typedef <return_type> (*MGFX<Name>Fn)(void* user_data, <parameters>);
```

The `user_data` pointer is always the **first** parameter after the implicit context.

### 6.2 Core Callbacks

```c
// Render callback - called each frame
typedef void (*MGFXRenderFn)(
    void* user_data,
    MGFXCanvas* canvas,        // Valid only during callback
    int width,
    int height
);

// Event callback - called for input/window events
typedef void (*MGFXEventFn)(
    void* user_data,
    const MGFXEvent* event     // Valid only during callback
);

// Post-render callback - for screenshots/capture
typedef void (*MGFXPostRenderFn)(
    void* user_data,
    const void* pixels,        // BGRA8 pixel data
    int width,
    int height,
    int stride                 // Bytes per row
);
```

### 6.3 Setting Callbacks

```c
// Window callbacks
void mgfx_window_render_callback_set(
    MGFXWindow* win,
    MGFXRenderFn callback,
    void* user_data
);

void mgfx_window_event_callback_set(
    MGFXWindow* win,
    MGFXEventFn callback,
    void* user_data
);

// Removing callbacks
mgfx_window_render_callback_set(win, NULL, NULL);
```

### 6.4 Callback Example (C)

```c
typedef struct {
    float rotation;
    MGFXPath* shape;
} MyAppState;

void on_render(void* user, MGFXCanvas* canvas, int w, int h) {
    MyAppState* state = (MyAppState*)user;

    mgfx_canvas_clear(canvas, MGFX_COLOR_WHITE);
    mgfx_canvas_translate(canvas, w/2.0f, h/2.0f);
    mgfx_canvas_rotate(canvas, state->rotation);
    mgfx_canvas_fill_style_set(canvas, MGFX_COLOR_BLUE);
    mgfx_canvas_fill_path(canvas, state->shape);
}

void on_event(void* user, const MGFXEvent* event) {
    MyAppState* state = (MyAppState*)user;

    if (event->type == MGFX_EVENT_MOUSE_MOVE) {
        state->rotation = event->mouse.x * 0.01f;
    }
}

int main() {
    MyAppState state = { .rotation = 0 };
    state.shape = mgfx_path_create();
    mgfx_path_rect(state.shape, -50, -50, 100, 100);

    MGFXConfig config = mgfx_config_default();
    MGFXContext* ctx = mgfx_context_create(&config);
    MGFXWindow* win = mgfx_window_create(ctx, NULL);

    mgfx_window_render_callback_set(win, on_render, &state);
    mgfx_window_event_callback_set(win, on_event, &state);

    mgfx_context_run(ctx);

    mgfx_path_destroy(state.shape);
    mgfx_context_destroy(ctx);
    return 0;
}
```

### 6.5 Async Callbacks (Dialogs)

```c
// Dialog callbacks - may be called asynchronously
typedef void (*MGFXMessageBoxFn)(
    void* user_data,
    MGFXMessageBoxResult result
);

typedef void (*MGFXFileDialogFn)(
    void* user_data,
    const char* path,          // NULL if cancelled
    MGFXResult status
);

// Usage
void on_file_selected(void* user, const char* path, MGFXResult status) {
    if (status == MGFX_OK && path) {
        printf("Selected: %s\n", path);
    }
}

mgfx_dialog_open_file(dialog, "png;jpg", on_file_selected, my_data);
```

---

## 7. GPU Backend Layer

### 7.1 Backend Enumeration

```c
typedef enum {
    MGFX_BACKEND_AUTO = 0,           // Auto-select best available

    // ANGLE backends
    MGFX_BACKEND_ANGLE_DAWN,         // ANGLE → Dawn → Vulkan/Metal
    MGFX_BACKEND_ANGLE_D3D11,        // ANGLE → DirectX 11 (Windows)
    MGFX_BACKEND_ANGLE_METAL,        // ANGLE → Metal (macOS)
    MGFX_BACKEND_ANGLE_VULKAN,       // ANGLE → Vulkan (Linux)
    MGFX_BACKEND_ANGLE_GL,           // ANGLE → Native OpenGL

    // Software fallback
    MGFX_BACKEND_SOFTWARE,           // CPU rasterization

    MGFX_BACKEND_COUNT
} MGFXBackend;
```

### 7.2 Backend Query

```c
// Query available backends (bitmask)
uint32_t mgfx_backends_available(void);

// Check specific backend
bool mgfx_backend_is_available(MGFXBackend backend);

// Get backend name
const char* mgfx_backend_name(MGFXBackend backend);

// Example
uint32_t available = mgfx_backends_available();
if (available & (1 << MGFX_BACKEND_ANGLE_DAWN)) {
    printf("Dawn backend available\n");
}
```

### 7.3 Backend Selection

```c
typedef struct {
    MGFXBackend preferred;           // First choice
    uint32_t fallback_mask;          // Bitmask of acceptable fallbacks
    bool allow_software;             // Allow software fallback
} MGFXBackendConfig;

// In MGFXConfig
typedef struct {
    const char* title;
    int width;
    int height;

    MGFXBackendConfig backend;       // GPU backend configuration
    MGFXRenderer renderer;           // 2D renderer selection

    // ... other fields
} MGFXConfig;
```

### 7.4 Fallback Chain

```c
// Default fallback chains per platform

// Windows
MGFXBackend windows_chain[] = {
    MGFX_BACKEND_ANGLE_DAWN,      // Try modern first
    MGFX_BACKEND_ANGLE_D3D11,     // Reliable fallback (RDP works!)
    MGFX_BACKEND_SOFTWARE         // Last resort
};

// macOS
MGFXBackend macos_chain[] = {
    MGFX_BACKEND_ANGLE_DAWN,      // Dawn → Metal
    MGFX_BACKEND_ANGLE_METAL,     // Direct Metal
    MGFX_BACKEND_SOFTWARE
};

// Linux
MGFXBackend linux_chain[] = {
    MGFX_BACKEND_ANGLE_DAWN,      // Dawn → Vulkan
    MGFX_BACKEND_ANGLE_VULKAN,    // Direct Vulkan
    MGFX_BACKEND_ANGLE_GL,        // Native OpenGL
    MGFX_BACKEND_SOFTWARE
};
```

### 7.5 Runtime Backend Info

```c
// After context creation, query actual backend
MGFXBackend mgfx_context_backend_get(MGFXContext* ctx);

// Detailed GPU info
typedef struct {
    MGFXBackend backend;
    const char* backend_name;        // "ANGLE (Dawn/Vulkan)"
    const char* device_name;         // "NVIDIA GeForce RTX 3080"
    const char* vendor;              // "NVIDIA"
    uint32_t vendor_id;
    uint32_t device_id;
} MGFXGpuInfo;

const MGFXGpuInfo* mgfx_context_gpu_info(MGFXContext* ctx);
```

---

## 8. 2D Renderer Abstraction

### 8.1 Renderer Selection

```c
typedef enum {
    MGFX_RENDERER_AUTO = 0,          // Use what's compiled in
    MGFX_RENDERER_SKIA,              // Skia Ganesh (full featured)
    MGFX_RENDERER_NANOVG,            // NanoVG (lightweight)
} MGFXRenderer;

// Query at runtime
MGFXRenderer mgfx_renderer_get(MGFXContext* ctx);
const char* mgfx_renderer_name(MGFXRenderer renderer);
```

### 8.2 Feature Detection

```c
typedef enum {
    // Tier 1: Core (all renderers)
    MGFX_FEATURE_PATH_FILL,
    MGFX_FEATURE_PATH_STROKE,
    MGFX_FEATURE_LINEAR_GRADIENT,
    MGFX_FEATURE_RADIAL_GRADIENT,
    MGFX_FEATURE_IMAGES,
    MGFX_FEATURE_BASIC_TEXT,
    MGFX_FEATURE_TRANSFORMS,
    MGFX_FEATURE_CLIPPING,

    // Tier 2: Extended (Skia only)
    MGFX_FEATURE_PARAGRAPH,          // Rich text layout
    MGFX_FEATURE_SVG,                // SVG rendering
    MGFX_FEATURE_RUNTIME_SHADER,     // SkSL shaders
    MGFX_FEATURE_PATH_BOOLEAN,       // Union, intersect, etc.
    MGFX_FEATURE_IMAGE_FILTERS,      // Blur, drop shadow
    MGFX_FEATURE_CONIC_GRADIENT,     // Sweep gradients
    MGFX_FEATURE_TEXT_SHAPING,       // HarfBuzz
    MGFX_FEATURE_BIDI_TEXT,          // Bidirectional text
} MGFXFeature;

// Check feature availability
bool mgfx_has_feature(MGFXContext* ctx, MGFXFeature feature);

// Usage
if (mgfx_has_feature(ctx, MGFX_FEATURE_PARAGRAPH)) {
    MGFXParagraph* para = mgfx_paragraph_create(...);
} else {
    // Fall back to basic text
    mgfx_canvas_fill_text(canvas, "Hello", 10, 10);
}
```

### 8.3 Tier 1 API (All Renderers)

```c
// === Canvas State ===
void mgfx_canvas_save(MGFXCanvas* ctx);
void mgfx_canvas_restore(MGFXCanvas* ctx);
void mgfx_canvas_reset(MGFXCanvas* ctx);

// === Transforms ===
void mgfx_canvas_translate(MGFXCanvas* ctx, float x, float y);
void mgfx_canvas_rotate(MGFXCanvas* ctx, float radians);
void mgfx_canvas_scale(MGFXCanvas* ctx, float x, float y);
void mgfx_canvas_transform(MGFXCanvas* ctx, const MGFXMatrix* m);
void mgfx_canvas_transform_set(MGFXCanvas* ctx, const MGFXMatrix* m);
void mgfx_canvas_transform_reset(MGFXCanvas* ctx);

// === Styles ===
void mgfx_canvas_fill_style_set(MGFXCanvas* ctx, MGFXColor color);
void mgfx_canvas_fill_style_set_gradient(MGFXCanvas* ctx, MGFXGradient* g);
void mgfx_canvas_fill_style_set_pattern(MGFXCanvas* ctx, MGFXPattern* p);

void mgfx_canvas_stroke_style_set(MGFXCanvas* ctx, MGFXColor color);
void mgfx_canvas_stroke_style_set_gradient(MGFXCanvas* ctx, MGFXGradient* g);
void mgfx_canvas_stroke_width_set(MGFXCanvas* ctx, float width);
void mgfx_canvas_line_cap_set(MGFXCanvas* ctx, MGFXLineCap cap);
void mgfx_canvas_line_join_set(MGFXCanvas* ctx, MGFXLineJoin join);
void mgfx_canvas_miter_limit_set(MGFXCanvas* ctx, float limit);

void mgfx_canvas_global_alpha_set(MGFXCanvas* ctx, float alpha);

// === Rectangles ===
void mgfx_canvas_clear_rect(MGFXCanvas* ctx, float x, float y, float w, float h);
void mgfx_canvas_fill_rect(MGFXCanvas* ctx, float x, float y, float w, float h);
void mgfx_canvas_stroke_rect(MGFXCanvas* ctx, float x, float y, float w, float h);

// === Path Building ===
void mgfx_canvas_begin_path(MGFXCanvas* ctx);
void mgfx_canvas_close_path(MGFXCanvas* ctx);
void mgfx_canvas_move_to(MGFXCanvas* ctx, float x, float y);
void mgfx_canvas_line_to(MGFXCanvas* ctx, float x, float y);
void mgfx_canvas_bezier_to(MGFXCanvas* ctx, float c1x, float c1y,
                           float c2x, float c2y, float x, float y);
void mgfx_canvas_quad_to(MGFXCanvas* ctx, float cx, float cy, float x, float y);
void mgfx_canvas_arc_to(MGFXCanvas* ctx, float x1, float y1,
                        float x2, float y2, float radius);
void mgfx_canvas_arc(MGFXCanvas* ctx, float x, float y, float r,
                     float start, float end, bool ccw);
void mgfx_canvas_ellipse(MGFXCanvas* ctx, float x, float y, float rx, float ry,
                         float rotation, float start, float end, bool ccw);
void mgfx_canvas_rect(MGFXCanvas* ctx, float x, float y, float w, float h);
void mgfx_canvas_round_rect(MGFXCanvas* ctx, float x, float y, float w, float h,
                            float radius);

// === Path Drawing ===
void mgfx_canvas_fill(MGFXCanvas* ctx);
void mgfx_canvas_fill_path(MGFXCanvas* ctx, MGFXPath* path);
void mgfx_canvas_stroke(MGFXCanvas* ctx);
void mgfx_canvas_stroke_path(MGFXCanvas* ctx, MGFXPath* path);
void mgfx_canvas_clip(MGFXCanvas* ctx);
void mgfx_canvas_clip_path(MGFXCanvas* ctx, MGFXPath* path);

// === Text (Basic) ===
void mgfx_canvas_font_set(MGFXCanvas* ctx, const char* font, float size);
void mgfx_canvas_fill_text(MGFXCanvas* ctx, const char* text, float x, float y);
void mgfx_canvas_stroke_text(MGFXCanvas* ctx, const char* text, float x, float y);
float mgfx_canvas_measure_text(MGFXCanvas* ctx, const char* text);

// === Images ===
void mgfx_canvas_draw_image(MGFXCanvas* ctx, MGFXImage* img, float x, float y);
void mgfx_canvas_draw_image_scaled(MGFXCanvas* ctx, MGFXImage* img,
                                   float x, float y, float w, float h);
void mgfx_canvas_draw_image_region(MGFXCanvas* ctx, MGFXImage* img,
                                   float sx, float sy, float sw, float sh,
                                   float dx, float dy, float dw, float dh);
```

### 8.4 Tier 2 API (Skia Only)

```c
// === Paragraph (Rich Text) ===
// Returns NULL if Skia not available
MGFXParagraphBuilder* mgfx_paragraph_builder_create(MGFXContext* ctx);
void mgfx_paragraph_builder_destroy(MGFXParagraphBuilder* builder);
void mgfx_paragraph_builder_push_style(MGFXParagraphBuilder* b,
                                       const MGFXTextStyle* style);
void mgfx_paragraph_builder_pop_style(MGFXParagraphBuilder* b);
void mgfx_paragraph_builder_add_text(MGFXParagraphBuilder* b, const char* text);
MGFXParagraph* mgfx_paragraph_builder_build(MGFXParagraphBuilder* b);

void mgfx_paragraph_destroy(MGFXParagraph* para);
void mgfx_paragraph_layout(MGFXParagraph* para, float width);
void mgfx_canvas_draw_paragraph(MGFXCanvas* ctx, MGFXParagraph* para,
                                float x, float y);

// === Runtime Shaders ===
// Returns NULL if Skia not available
MGFXShader* mgfx_shader_compile(MGFXContext* ctx, const char* sksl);
MGFXShader* mgfx_shader_load(MGFXContext* ctx, const char* path);
void mgfx_shader_destroy(MGFXShader* shader);
const char* mgfx_shader_error(MGFXShader* shader);

MGFXUniforms* mgfx_uniforms_create(void);
void mgfx_uniforms_destroy(MGFXUniforms* u);
void mgfx_uniforms_set_float(MGFXUniforms* u, const char* name, float v);
void mgfx_uniforms_set_vec2(MGFXUniforms* u, const char* name, float x, float y);
void mgfx_uniforms_set_vec3(MGFXUniforms* u, const char* name,
                            float x, float y, float z);
void mgfx_uniforms_set_vec4(MGFXUniforms* u, const char* name,
                            float x, float y, float z, float w);

void mgfx_canvas_fill_style_set_shader(MGFXCanvas* ctx, MGFXShader* s,
                                       MGFXUniforms* u);

// === SVG ===
MGFXSvg* mgfx_svg_load(MGFXContext* ctx, const char* path);
MGFXSvg* mgfx_svg_parse(MGFXContext* ctx, const char* data, size_t len);
void mgfx_svg_destroy(MGFXSvg* svg);
void mgfx_canvas_draw_svg(MGFXCanvas* ctx, MGFXSvg* svg, float x, float y);
void mgfx_canvas_draw_svg_scaled(MGFXCanvas* ctx, MGFXSvg* svg,
                                 float x, float y, float w, float h);

// === Path Boolean Operations ===
// Returns NULL if not available
MGFXPath* mgfx_path_union(MGFXPath* a, MGFXPath* b);
MGFXPath* mgfx_path_intersect(MGFXPath* a, MGFXPath* b);
MGFXPath* mgfx_path_subtract(MGFXPath* a, MGFXPath* b);
MGFXPath* mgfx_path_xor(MGFXPath* a, MGFXPath* b);
bool mgfx_path_simplify(MGFXPath* path);
```

---

## 9. Core C API Specification

### 9.1 Initialization

```c
// Version info
typedef struct {
    int major;
    int minor;
    int patch;
    const char* string;          // "1.0.0"
    const char* build_info;      // "Release, Skia, ANGLE"
} MGFXVersion;

const MGFXVersion* mgfx_version(void);

// Global initialization (optional, auto-called)
MGFXResult mgfx_init(void);
void mgfx_shutdown(void);
```

### 9.2 Configuration

```c
typedef struct {
    const char* title;
    int width;
    int height;
    bool resizable;
    bool high_dpi;
    bool transparent;

    // Embedding
    void* native_view;           // NSView*/HWND for embedding
    void* native_window;         // NSWindow* (macOS, optional)

    // Backend selection
    MGFXBackend backend;
    uint32_t backend_fallbacks;  // Bitmask

    // Renderer selection
    MGFXRenderer renderer;

    // ImGui (if compiled in)
    bool enable_imgui;
} MGFXConfig;

// Get default config
MGFXConfig mgfx_config_default(void);
```

### 9.3 Context

```c
// Creation/destruction
MGFXContext* mgfx_context_create(const MGFXConfig* config);
void mgfx_context_destroy(MGFXContext* ctx);

// Run loop
void mgfx_context_run(MGFXContext* ctx);                    // Blocking
void mgfx_context_run_frames(MGFXContext* ctx, int count);  // Run N frames
void mgfx_context_quit(MGFXContext* ctx);                   // Signal quit

// Plugin mode (threaded)
void mgfx_context_start(MGFXContext* ctx);    // Start render thread
void mgfx_context_stop(MGFXContext* ctx);     // Stop render thread
bool mgfx_context_is_running(MGFXContext* ctx);

// Thread-safe update queue
void mgfx_context_post(MGFXContext* ctx, MGFXUpdateFn fn, void* user);

// Backend info
MGFXBackend mgfx_context_backend_get(MGFXContext* ctx);
MGFXRenderer mgfx_context_renderer_get(MGFXContext* ctx);
const MGFXGpuInfo* mgfx_context_gpu_info(MGFXContext* ctx);
```

### 9.4 Window

```c
typedef struct {
    const char* title;
    int width;
    int height;
    int x, y;                    // Position (MGFX_POSITION_CENTERED)
    bool resizable;
    bool borderless;
    void* native_view;           // For embedding
} MGFXWindowConfig;

#define MGFX_POSITION_UNDEFINED (-1)
#define MGFX_POSITION_CENTERED  (-2)

// Window management
MGFXWindow* mgfx_window_create(MGFXContext* ctx, const MGFXWindowConfig* cfg);
void mgfx_window_destroy(MGFXWindow* win);

// Properties
uint32_t mgfx_window_id_get(MGFXWindow* win);
int mgfx_window_width_get(MGFXWindow* win);
int mgfx_window_height_get(MGFXWindow* win);
int mgfx_window_pixel_width_get(MGFXWindow* win);
int mgfx_window_pixel_height_get(MGFXWindow* win);
float mgfx_window_scale_get(MGFXWindow* win);

void mgfx_window_title_set(MGFXWindow* win, const char* title);
void mgfx_window_size_set(MGFXWindow* win, int width, int height);
void mgfx_window_position_set(MGFXWindow* win, int x, int y);

// Callbacks
void mgfx_window_render_callback_set(MGFXWindow* win, MGFXRenderFn fn, void* user);
void mgfx_window_event_callback_set(MGFXWindow* win, MGFXEventFn fn, void* user);

// Cursor
void mgfx_window_cursor_set(MGFXWindow* win, MGFXCursor cursor);
```

### 9.5 Events

```c
typedef enum {
    MGFX_EVENT_NONE = 0,

    // Application
    MGFX_EVENT_QUIT,

    // Window
    MGFX_EVENT_WINDOW_SHOWN,
    MGFX_EVENT_WINDOW_HIDDEN,
    MGFX_EVENT_WINDOW_RESIZED,
    MGFX_EVENT_WINDOW_MOVED,
    MGFX_EVENT_WINDOW_FOCUS_GAINED,
    MGFX_EVENT_WINDOW_FOCUS_LOST,
    MGFX_EVENT_WINDOW_CLOSE,
    MGFX_EVENT_WINDOW_SCALE_CHANGED,

    // Mouse
    MGFX_EVENT_MOUSE_MOVE,
    MGFX_EVENT_MOUSE_DOWN,
    MGFX_EVENT_MOUSE_UP,
    MGFX_EVENT_MOUSE_WHEEL,
    MGFX_EVENT_MOUSE_ENTER,
    MGFX_EVENT_MOUSE_LEAVE,

    // Keyboard
    MGFX_EVENT_KEY_DOWN,
    MGFX_EVENT_KEY_UP,
    MGFX_EVENT_TEXT_INPUT,

    // Touch
    MGFX_EVENT_TOUCH_DOWN,
    MGFX_EVENT_TOUCH_UP,
    MGFX_EVENT_TOUCH_MOVE,

    // Drop
    MGFX_EVENT_DROP_FILE,
    MGFX_EVENT_DROP_TEXT,
} MGFXEventType;

typedef struct {
    MGFXEventType type;
    uint64_t timestamp;
    uint32_t window_id;

    union {
        struct { int width, height; } resize;
        struct { int x, y; } move;
        struct { float x, y, dx, dy; uint32_t buttons; } mouse;
        struct { uint8_t button; uint8_t clicks; float x, y; } button;
        struct { float x, y; int32_t dx, dy; } wheel;
        struct { uint32_t keycode; uint32_t scancode; uint16_t mods; bool repeat; } key;
        struct { const char* text; } text;
        struct { uint64_t touch_id; uint64_t finger_id; float x, y, pressure; } touch;
        struct { const char* path; } drop;
    };
} MGFXEvent;

// Key modifier flags
typedef enum {
    MGFX_MOD_NONE   = 0,
    MGFX_MOD_SHIFT  = 1 << 0,
    MGFX_MOD_CTRL   = 1 << 1,
    MGFX_MOD_ALT    = 1 << 2,
    MGFX_MOD_GUI    = 1 << 3,    // Cmd on macOS, Win on Windows
} MGFXKeyMod;

// Mouse button flags
typedef enum {
    MGFX_BUTTON_LEFT   = 1 << 0,
    MGFX_BUTTON_MIDDLE = 1 << 1,
    MGFX_BUTTON_RIGHT  = 1 << 2,
    MGFX_BUTTON_X1     = 1 << 3,
    MGFX_BUTTON_X2     = 1 << 4,
} MGFXMouseButton;
```

### 9.6 Images

```c
// Creation
MGFXImage* mgfx_image_load(MGFXContext* ctx, const char* path);
MGFXImage* mgfx_image_load_memory(MGFXContext* ctx, const void* data, size_t len);
MGFXImage* mgfx_image_create(MGFXContext* ctx, int w, int h, MGFXPixelFormat fmt);
void mgfx_image_destroy(MGFXImage* img);

// Properties
int mgfx_image_width(MGFXImage* img);
int mgfx_image_height(MGFXImage* img);

// Pixel access
bool mgfx_image_read_pixels(MGFXImage* img, void* buffer, size_t size);
bool mgfx_image_write_pixels(MGFXImage* img, const void* data, size_t size);

typedef enum {
    MGFX_PIXEL_RGBA8,
    MGFX_PIXEL_BGRA8,
    MGFX_PIXEL_RGB8,
    MGFX_PIXEL_GRAY8,
} MGFXPixelFormat;
```

### 9.7 Paths

```c
// Creation
MGFXPath* mgfx_path_create(void);
MGFXPath* mgfx_path_clone(MGFXPath* path);
MGFXPath* mgfx_path_from_svg(const char* svg_path_data);
void mgfx_path_destroy(MGFXPath* path);

// Path building
void mgfx_path_reset(MGFXPath* path);
void mgfx_path_close(MGFXPath* path);
void mgfx_path_move_to(MGFXPath* path, float x, float y);
void mgfx_path_line_to(MGFXPath* path, float x, float y);
void mgfx_path_bezier_to(MGFXPath* path, float c1x, float c1y,
                         float c2x, float c2y, float x, float y);
void mgfx_path_quad_to(MGFXPath* path, float cx, float cy, float x, float y);
void mgfx_path_arc_to(MGFXPath* path, float x1, float y1, float x2, float y2, float r);
void mgfx_path_arc(MGFXPath* path, float x, float y, float r,
                   float start, float end, bool ccw);
void mgfx_path_rect(MGFXPath* path, float x, float y, float w, float h);
void mgfx_path_round_rect(MGFXPath* path, float x, float y, float w, float h, float r);
void mgfx_path_ellipse(MGFXPath* path, float cx, float cy, float rx, float ry);
void mgfx_path_circle(MGFXPath* path, float cx, float cy, float r);

// Relative commands
void mgfx_path_rmove_to(MGFXPath* path, float dx, float dy);
void mgfx_path_rline_to(MGFXPath* path, float dx, float dy);

// Path queries
bool mgfx_path_is_empty(MGFXPath* path);
bool mgfx_path_contains(MGFXPath* path, float x, float y);
MGFXRect mgfx_path_bounds(MGFXPath* path);

// Path operations
void mgfx_path_transform(MGFXPath* path, const MGFXMatrix* m);
void mgfx_path_offset(MGFXPath* path, float dx, float dy);

// Export
char* mgfx_path_to_svg(MGFXPath* path);  // Caller must free() result
```

### 9.8 Gradients and Patterns

```c
// Gradients
MGFXGradient* mgfx_gradient_linear(float x0, float y0, float x1, float y1);
MGFXGradient* mgfx_gradient_radial(float cx, float cy, float r);
MGFXGradient* mgfx_gradient_radial_focal(float cx, float cy, float r,
                                          float fx, float fy, float fr);
void mgfx_gradient_destroy(MGFXGradient* g);

void mgfx_gradient_add_stop(MGFXGradient* g, float offset, MGFXColor color);
void mgfx_gradient_clear_stops(MGFXGradient* g);

// Patterns
MGFXPattern* mgfx_pattern_create(MGFXImage* img, MGFXPatternRepeat repeat);
void mgfx_pattern_destroy(MGFXPattern* p);
void mgfx_pattern_transform_set(MGFXPattern* p, const MGFXMatrix* m);

typedef enum {
    MGFX_PATTERN_REPEAT,
    MGFX_PATTERN_REPEAT_X,
    MGFX_PATTERN_REPEAT_Y,
    MGFX_PATTERN_NO_REPEAT,
} MGFXPatternRepeat;
```

### 9.9 Colors and Matrices

```c
// Color (RGBA, 0-255)
typedef struct {
    uint8_t r, g, b, a;
} MGFXColor;

// Color construction
#define MGFX_RGB(r, g, b)       ((MGFXColor){r, g, b, 255})
#define MGFX_RGBA(r, g, b, a)   ((MGFXColor){r, g, b, a})
#define MGFX_COLOR_WHITE        MGFX_RGB(255, 255, 255)
#define MGFX_COLOR_BLACK        MGFX_RGB(0, 0, 0)
#define MGFX_COLOR_TRANSPARENT  MGFX_RGBA(0, 0, 0, 0)

MGFXColor mgfx_color_parse(const char* css);  // "#ff0000", "rgb(255,0,0)", etc.
MGFXColor mgfx_color_hsla(float h, float s, float l, float a);

// 2D Transform matrix [a b c d e f] (affine)
typedef struct {
    float a, b, c, d, e, f;
} MGFXMatrix;

MGFXMatrix mgfx_matrix_identity(void);
MGFXMatrix mgfx_matrix_translate(float x, float y);
MGFXMatrix mgfx_matrix_scale(float x, float y);
MGFXMatrix mgfx_matrix_rotate(float radians);
MGFXMatrix mgfx_matrix_skew(float x, float y);
MGFXMatrix mgfx_matrix_multiply(MGFXMatrix a, MGFXMatrix b);
MGFXMatrix mgfx_matrix_invert(MGFXMatrix m);
```

---

## 10. Feature Detection

### 10.1 Compile-Time Detection

```c
// Defined in mgfx.h based on build configuration
#define MGFX_HAS_SKIA       1    // or 0
#define MGFX_HAS_NANOVG     1    // or 0
#define MGFX_HAS_PARAGRAPH  1    // Skia paragraph support
#define MGFX_HAS_SVG        1    // SVG rendering
#define MGFX_HAS_SHADER     1    // Runtime shaders
#define MGFX_HAS_IMGUI      1    // ImGui integration
```

### 10.2 Runtime Detection

```c
// Check specific feature
bool mgfx_has_feature(MGFXContext* ctx, MGFXFeature feature);

// Get all features as bitmask
uint64_t mgfx_features(MGFXContext* ctx);

// Example usage
#if MGFX_HAS_PARAGRAPH
    if (mgfx_has_feature(ctx, MGFX_FEATURE_PARAGRAPH)) {
        // Use paragraph API
    }
#endif
```

### 10.3 Graceful Degradation

```c
// Tier 2 functions return NULL/false when unavailable
MGFXParagraph* para = mgfx_paragraph_builder_build(builder);
if (!para) {
    // Fall back to basic text
    mgfx_canvas_fill_text(canvas, text, x, y);
}

// Or check first
if (mgfx_has_feature(ctx, MGFX_FEATURE_PARAGRAPH)) {
    // Use rich text
} else {
    // Use basic text
}
```

---

## 11. C++ Wrapper Layer

### 11.1 Design Goals

- Thin header-only wrapper over C API
- RAII for all resources
- `std::function` support for callbacks
- STL container integration
- Zero overhead when not used

### 11.2 Example Wrapper

```cpp
// mgfx.hpp - C++ convenience wrapper
#pragma once

#include "mgfx.h"
#include <functional>
#include <memory>
#include <string>
#include <stdexcept>

namespace mgfx {

// Custom deleter for MGFX types
struct ContextDeleter {
    void operator()(MGFXContext* p) { if (p) mgfx_context_destroy(p); }
};
struct WindowDeleter {
    void operator()(MGFXWindow* p) { if (p) mgfx_window_destroy(p); }
};
struct PathDeleter {
    void operator()(MGFXPath* p) { if (p) mgfx_path_destroy(p); }
};
struct ImageDeleter {
    void operator()(MGFXImage* p) { if (p) mgfx_image_destroy(p); }
};

// RAII wrappers
using ContextPtr = std::unique_ptr<MGFXContext, ContextDeleter>;
using WindowPtr = std::unique_ptr<MGFXWindow, WindowDeleter>;
using PathPtr = std::unique_ptr<MGFXPath, PathDeleter>;
using ImagePtr = std::unique_ptr<MGFXImage, ImageDeleter>;

// Exception for errors
class Error : public std::runtime_error {
public:
    Error() : std::runtime_error(mgfx_error_message()) {}
};

// Context wrapper
class Context {
public:
    explicit Context(const MGFXConfig& config = mgfx_config_default())
        : handle_(mgfx_context_create(&config)) {
        if (!handle_) throw Error();
    }

    MGFXContext* get() const { return handle_.get(); }
    operator MGFXContext*() const { return handle_.get(); }

    void run() { mgfx_context_run(handle_.get()); }
    void quit() { mgfx_context_quit(handle_.get()); }

    MGFXBackend backend() const {
        return mgfx_context_backend_get(handle_.get());
    }

    Window createWindow(const MGFXWindowConfig* cfg = nullptr);

private:
    ContextPtr handle_;
};

// Window wrapper with std::function callbacks
class Window {
public:
    using RenderFn = std::function<void(MGFXCanvas*, int, int)>;
    using EventFn = std::function<void(const MGFXEvent&)>;

    Window(MGFXContext* ctx, const MGFXWindowConfig* cfg = nullptr)
        : handle_(mgfx_window_create(ctx, cfg)) {
        if (!handle_) throw Error();
    }

    MGFXWindow* get() const { return handle_.get(); }
    operator MGFXWindow*() const { return handle_.get(); }

    int width() const { return mgfx_window_width_get(handle_.get()); }
    int height() const { return mgfx_window_height_get(handle_.get()); }

    void setTitle(const char* title) {
        mgfx_window_title_set(handle_.get(), title);
    }

    void onRender(RenderFn fn) {
        renderFn_ = std::move(fn);
        mgfx_window_render_callback_set(handle_.get(), renderTrampoline, this);
    }

    void onEvent(EventFn fn) {
        eventFn_ = std::move(fn);
        mgfx_window_event_callback_set(handle_.get(), eventTrampoline, this);
    }

private:
    static void renderTrampoline(void* user, MGFXCanvas* c, int w, int h) {
        auto* self = static_cast<Window*>(user);
        if (self->renderFn_) self->renderFn_(c, w, h);
    }

    static void eventTrampoline(void* user, const MGFXEvent* e) {
        auto* self = static_cast<Window*>(user);
        if (self->eventFn_) self->eventFn_(*e);
    }

    WindowPtr handle_;
    RenderFn renderFn_;
    EventFn eventFn_;
};

// Path builder with fluent API
class Path {
public:
    Path() : handle_(mgfx_path_create()) {}

    MGFXPath* get() const { return handle_.get(); }
    operator MGFXPath*() const { return handle_.get(); }

    Path& moveTo(float x, float y) {
        mgfx_path_move_to(handle_.get(), x, y);
        return *this;
    }

    Path& lineTo(float x, float y) {
        mgfx_path_line_to(handle_.get(), x, y);
        return *this;
    }

    Path& close() {
        mgfx_path_close(handle_.get());
        return *this;
    }

    // ... more methods

private:
    PathPtr handle_;
};

// Inline implementation
inline Window Context::createWindow(const MGFXWindowConfig* cfg) {
    return Window(handle_.get(), cfg);
}

} // namespace mgfx
```

### 11.3 Usage Example (C++)

```cpp
#include "mgfx.hpp"

int main() {
    mgfx::Context ctx;
    auto win = ctx.createWindow();

    mgfx::Path star;
    // Build star path...

    float rotation = 0;

    win.onRender([&](MGFXCanvas* c, int w, int h) {
        mgfx_canvas_clear_rect(c, 0, 0, w, h);
        mgfx_canvas_save(c);
        mgfx_canvas_translate(c, w/2.0f, h/2.0f);
        mgfx_canvas_rotate(c, rotation);
        mgfx_canvas_fill_style_set(c, MGFX_RGB(255, 100, 50));
        mgfx_canvas_fill_path(c, star);
        mgfx_canvas_restore(c);
        rotation += 0.01f;
    });

    win.onEvent([&](const MGFXEvent& e) {
        if (e.type == MGFX_EVENT_KEY_DOWN && e.key.keycode == 'Q') {
            ctx.quit();
        }
    });

    ctx.run();
}
```

---

## 12. Build Configuration

### 12.1 CMake Options

```cmake
# GPU Backend options
option(MGFX_ENABLE_ANGLE "Enable ANGLE for OpenGL ES translation" ON)
option(MGFX_ENABLE_DAWN "Enable Dawn as ANGLE backend" ON)
option(MGFX_ANGLE_BACKEND "ANGLE backend: auto, d3d11, metal, vulkan, gl" "auto")

# 2D Renderer options
option(MGFX_RENDERER "2D renderer: skia, nanovg, both" "skia")

# Feature options (Skia only)
option(MGFX_ENABLE_PARAGRAPH "Enable rich text (SkParagraph)" ON)
option(MGFX_ENABLE_SVG "Enable SVG rendering" ON)
option(MGFX_ENABLE_SHADER "Enable runtime shaders (SkSL)" ON)

# Integration options
option(MGFX_ENABLE_IMGUI "Enable Dear ImGui integration" ON)
option(MGFX_ENABLE_CAMERA "Enable camera capture" ON)

# Build options
option(MGFX_SHARED "Build shared library" OFF)
option(MGFX_STATIC "Build static library" ON)
```

### 12.2 Build Profiles

```cmake
# Preset: Full (desktop applications)
cmake -DMGFX_RENDERER=skia -DMGFX_ENABLE_DAWN=ON ...

# Preset: Plugin (VST/AU, lightweight)
cmake -DMGFX_RENDERER=nanovg -DMGFX_ENABLE_DAWN=OFF \
      -DMGFX_ENABLE_PARAGRAPH=OFF -DMGFX_ENABLE_SVG=OFF ...

# Preset: Minimal (embedded)
cmake -DMGFX_RENDERER=nanovg -DMGFX_ANGLE_BACKEND=gl \
      -DMGFX_ENABLE_IMGUI=OFF -DMGFX_ENABLE_CAMERA=OFF ...
```

### 12.3 Output Libraries

```
libmgfx.a / mgfx.lib          # Static library
libmgfx.so / mgfx.dll         # Shared library
mgfx.h                        # C API header
mgfx.hpp                      # C++ wrapper (optional)
```

---

## 13. Migration Guide

### 13.1 From Current C++ API

| Current C++ | New C API |
|-------------|-----------|
| `mgfx::Context ctx(config)` | `MGFXContext* ctx = mgfx_context_create(&config)` |
| `ctx.run()` | `mgfx_context_run(ctx)` |
| `ctx.createWindow(cfg)` | `mgfx_window_create(ctx, &cfg)` |
| `win->setRenderCallback([](auto) {...})` | `mgfx_window_render_callback_set(win, fn, user)` |
| `Canvas2D canvas(skCanvas)` | `MGFXCanvas*` passed to render callback |
| `canvas.fillRect(...)` | `mgfx_canvas_fill_rect(canvas, ...)` |

### 13.2 Callback Migration

```cpp
// Before (C++)
window->setRenderCallback([&](SkCanvas* skCanvas) {
    Canvas2D canvas(skCanvas);
    canvas.fillStyle(0xFF0000FF);
    canvas.fillRect(10, 10, 100, 100);
});

// After (C)
void on_render(void* user, MGFXCanvas* canvas, int w, int h) {
    MyState* state = (MyState*)user;
    mgfx_canvas_fill_style_set(canvas, MGFX_RGBA(255, 0, 0, 255));
    mgfx_canvas_fill_rect(canvas, 10, 10, 100, 100);
}

mgfx_window_render_callback_set(window, on_render, &my_state);
```

---

## Appendix: Full API Reference

### A.1 Header Organization

```
include/
├── mgfx.h              # Main C API header (includes all below)
├── mgfx_types.h        # Basic types, enums, constants
├── mgfx_context.h      # Context and window management
├── mgfx_canvas.h       # 2D drawing API
├── mgfx_path.h         # Path operations
├── mgfx_image.h        # Image loading and manipulation
├── mgfx_gradient.h     # Gradients and patterns
├── mgfx_text.h         # Text rendering
├── mgfx_events.h       # Event types and handling
├── mgfx_paragraph.h    # Rich text (Skia only)
├── mgfx_shader.h       # Runtime shaders (Skia only)
├── mgfx_svg.h          # SVG rendering (Skia only)
├── mgfx_dialog.h       # Native dialogs
└── mgfx.hpp            # C++ wrapper (optional)
```

### A.2 Complete Type Reference

```c
// === Opaque Handles ===
typedef struct MGFXContext MGFXContext;
typedef struct MGFXWindow MGFXWindow;
typedef struct MGFXCanvas MGFXCanvas;
typedef struct MGFXPath MGFXPath;
typedef struct MGFXImage MGFXImage;
typedef struct MGFXGradient MGFXGradient;
typedef struct MGFXPattern MGFXPattern;
typedef struct MGFXShader MGFXShader;
typedef struct MGFXUniforms MGFXUniforms;
typedef struct MGFXParagraph MGFXParagraph;
typedef struct MGFXParagraphBuilder MGFXParagraphBuilder;
typedef struct MGFXSvg MGFXSvg;
typedef struct MGFXDialog MGFXDialog;

// === Value Types ===
typedef struct { uint8_t r, g, b, a; } MGFXColor;
typedef struct { float x, y, width, height; } MGFXRect;
typedef struct { float x, y; } MGFXPoint;
typedef struct { float a, b, c, d, e, f; } MGFXMatrix;
typedef struct { float width; /* ... */ } MGFXTextMetrics;

// === Callbacks ===
typedef void (*MGFXRenderFn)(void* user, MGFXCanvas* canvas, int w, int h);
typedef void (*MGFXEventFn)(void* user, const MGFXEvent* event);
typedef void (*MGFXUpdateFn)(void* user);
typedef void (*MGFXMessageBoxFn)(void* user, MGFXMessageBoxResult result);
typedef void (*MGFXFileDialogFn)(void* user, const char* path, MGFXResult status);
```

---

## Document History

| Version | Date | Changes |
|---------|------|---------|
| 0.1 | 2024-XX-XX | Initial draft |

---

*This document is a living specification. Implementation may reveal necessary adjustments.*
