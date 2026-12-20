# MGFX Coding Style Guide

This document describes the coding conventions used in the MGFX codebase.

## C++ Standard

- **C++20**

## Formatting

### Indentation and Spacing

- **4 spaces** for indentation (no tabs)
- **100 character** line width limit
- **1 blank line** maximum between code sections
- **2 spaces** before trailing comments

### Braces

Opening braces on the **same line** (Attach style):

```cpp
if (condition) {
    doSomething();
} else {
    doSomethingElse();
}

class MyClass {
public:
    void method() {
        // ...
    }
};

namespace mgfx {
// ...
} // namespace mgfx
```

### Pointer and Reference Alignment

**Left-aligned** (attached to the type):

```cpp
// Correct
void* nativeWindow;
const std::string& path;
std::unique_ptr<Impl> impl_;
Window* createWindow(const Config& config);

// Incorrect
void *nativeWindow;
const std::string &path;
```

## Naming Conventions

### Files

- **Lowercase with underscores**: `mgfx_context.h`, `mgfx_window.cpp`
- **Header/implementation pairs**: `.h` and `.cpp` (or `.mm` for Objective-C++)
- **Platform-specific suffixes**: `_mac.mm`, `_win.cpp`, `_linux.cpp`, `_ios.mm`, `_web.cpp`

### Namespaces

- **Lowercase**: `mgfx`, `mgfx::dialogs`
- Always close with comment: `} // namespace mgfx`

### Classes and Structs

- **PascalCase**: `Context`, `Window`, `SVGDocument`, `RuntimeShader`
- Prefix with `MGFX_API` for exported classes

```cpp
class MGFX_API Context {
    // ...
};
```

### Functions and Methods

- **camelCase**: `createWindow()`, `setRenderCallback()`, `enumerateFontFamilies()`
- Factory methods use `Make` or `Create` prefix: `MakeFromString()`, `Create()`

### Variables

#### Local Variables
- **camelCase**: `windowId`, `renderCallback`, `shaderPath`

#### Member Variables
- **camelCase with trailing underscore**: `impl_`, `window_`, `width_`, `height_`

```cpp
class Window {
private:
    std::unique_ptr<Impl> impl_;
    int width_;
    int height_;
    bool shouldClose_;
};
```

#### Global/Static Variables
- **Prefix with `g_`** for globals: `g_requestedAdapter`, `g_requestedDevice`
- Prefer avoiding globals when possible

### Constants and Enums

- **PascalCase** for both enum type and values:

```cpp
enum class LineCap {
    Butt,
    Round,
    Square
};

enum class MessageBoxType {
    OK,
    OKCancel,
    YesNo,
    YesNoCancel
};
```

### Macros

- **SCREAMING_SNAKE_CASE**: `MGFX_API`, `MGFX_HAS_GRAPHITE`, `MGFX_ENABLE_IMGUI`

### Template Parameters

- **Single uppercase letter** or **PascalCase**: `T`, `Container`, `Callback`

```cpp
template <typename T>
struct Result { ... };
```

## Type Aliases

Use `using` declarations (not `typedef`):

```cpp
using WindowID = uint32_t;
using RenderCallback = std::function<void(WGPURenderPassEncoder)>;
using SkiaRenderCallback = std::function<void(SkCanvas*)>;
```

## Header Files

### Include Guards

Use `#pragma once` (not traditional include guards):

```cpp
#pragma once

#include <mgfx/mgfx_types.h>
// ...
```

### Include Order

1. Corresponding header (for `.cpp` files)
2. Public project headers (`<mgfx/mgfx_*.h>`) and local private headers (`"header.h"`)
3. Skia headers (`"include/core/..."`, `"modules/..."`)
4. Third-party headers (`<SDL3/...>`, `<webgpu/...>`, `<imgui...>`)
5. Standard library headers (`<memory>`, `<string>`, `<vector>`)

```cpp
#include <mgfx/mgfx_context.h>      // 1. Corresponding header

#include <mgfx/mgfx_graphite.h>     // 2. Project headers
#include <mgfx/mgfx_window.h>

#include "include/core/SkCanvas.h"  // 3. Skia headers

#include <SDL3/SDL.h>          // 4. Third-party
#include <webgpu/webgpu.h>

#include <memory>              // 5. Standard library
#include <string>
#include <vector>
```

### Forward Declarations

Prefer forward declarations over includes when possible:

```cpp
class SkCanvas;
class SkPaint;

namespace skgpu::graphite {
class Context;
class Recorder;
}
```

## Classes

### Pimpl Pattern

Use the pimpl idiom with `impl_` naming:

```cpp
// Header
class MGFX_API Context {
public:
    Context();
    ~Context();

    // Non-copyable
    Context(const Context&) = delete;
    Context& operator=(const Context&) = delete;

    // Movable
    Context(Context&&) noexcept;
    Context& operator=(Context&&) noexcept;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

// Implementation
struct Context::Impl {
    // Private members here
};
```

### Member Order

1. Public section first
2. Protected section (if needed)
3. Private section last
4. Within each section: constructors, destructor, operators, methods, members

```cpp
class MGFX_API Window {
public:
    // Constructors/Destructor
    ~Window();

    // Non-copyable
    Window(const Window&) = delete;
    Window& operator=(const Window&) = delete;

    // Movable
    Window(Window&&) noexcept;
    Window& operator=(Window&&) noexcept;

    // Public methods
    void setRenderCallback(RenderCallback callback);
    int width() const;
    int height() const;

private:
    friend class Context;
    Window(Context& ctx, const Config& config);

    struct Impl;
    std::unique_ptr<Impl> impl_;
};
```

## Documentation

### Doxygen Comments

Use `///` for single-line or `/** */` for multi-line:

```cpp
/// Get all font family names available on the system
/// @return Vector of font family names sorted alphabetically
MGFX_API std::vector<std::string> enumerateFontFamilies();

/**
 * Set the container size for responsive SVGs.
 *
 * This is used to resolve the initial viewport when the root SVG
 * width/height are specified in relative units (e.g., percentages).
 *
 * @param width Container width in pixels
 * @param height Container height in pixels
 */
void setContainerSize(float width, float height);
```

### Implementation Comments

Use `//` for implementation comments:

```cpp
// Helper to convert const char* to WGPUStringView
static WGPUStringView toStringView(const char* str) {
    // ...
}
```

## Conditional Compilation

### Feature Macros

- `MGFX_HAS_GRAPHITE` - Skia Graphite backend available
- `MGFX_HAS_IMGUI` - Dear ImGui integration enabled
- `MGFX_HAS_SVG` - SVG support enabled

```cpp
#ifdef MGFX_HAS_GRAPHITE
    void setSkiaRenderCallback(SkiaRenderCallback callback);
#endif
```

### Platform Macros

- `__EMSCRIPTEN__` - WebAssembly/Emscripten build
- `__APPLE__` - macOS or iOS
- `_WIN32` - Windows
- `__linux__` - Linux

## Error Handling

### Return Types

Use `Result<T>` for operations that can fail:

```cpp
template <typename T>
struct Result {
    std::optional<T> value;
    std::string error;

    bool ok() const { return value.has_value(); }
};

// Usage
auto result = RuntimeShader::MakeShader(sksl);
if (!result.ok()) {
    fprintf(stderr, "Error: %s\n", result.error.c_str());
    return;
}
```

### Null Checks

Check for null before use:

```cpp
void SVGDocument::render(SkCanvas* canvas) const {
    if (dom_ && canvas) {
        dom_->render(canvas);
    }
}
```

## Smart Pointers

- `std::unique_ptr<T>` for exclusive ownership
- `sk_sp<T>` for Skia reference-counted types
- Raw pointers (`T*`) for non-owning references

```cpp
std::unique_ptr<Impl> impl_;           // Owns the implementation
sk_sp<SkSVGDOM> dom_;                  // Skia smart pointer
Window* window_;                        // Non-owning reference
```

## Clang-Format

The `.clang-format` file in the repository root enforces most of these conventions automatically. Run:

```bash
find src include/mgfx -type f \( -name '*.cpp' -o -name '*.h' -o -name '*.mm' \) -exec clang-format -i {} +
```

Or configure your IDE to format on save.
