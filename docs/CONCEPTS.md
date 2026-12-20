# C++20 Concepts for MGFX

This document describes C++ concepts that could be used in MGFX for stronger type safety at compile time. These concepts are documented here for reference but are **not currently used in the public API** to maintain ABI stability with `std::function` callbacks.

## Why Not Use Concepts in the API?

MGFX uses `std::function` for callback types in the public API for several reasons:

1. **ABI Stability**: `std::function` provides stable binary interfaces across compilation units
2. **Flexibility**: Users can pass lambdas, function pointers, or callable objects
3. **Compatibility**: Works with existing code patterns

Concepts could be used internally or in template-heavy code paths where ABI stability isn't a concern.

## Callback Concepts

These concepts describe the requirements for various callback types used throughout MGFX:

```cpp
#include <concepts>
#include <type_traits>

// Forward declarations
struct WGPURenderPassEncoderImpl;
typedef WGPURenderPassEncoderImpl* WGPURenderPassEncoder;

class SkCanvas;

namespace mgfx {

struct Event;

// Concept for WebGPU render callbacks
template<typename F>
concept RenderCallable = std::invocable<F, WGPURenderPassEncoder>;

// Concept for Skia render callbacks (used with Graphite backend)
template<typename F>
concept SkiaRenderCallable = std::invocable<F, ::SkCanvas*>;

// Concept for event handler callbacks
template<typename F>
concept EventCallable = std::invocable<F, const Event&>;

// Concept for animation frame callbacks (time-based updates)
template<typename F>
concept FrameCallable = std::invocable<F, double>;

// Concept for resize callbacks
template<typename F>
concept ResizeCallable = std::invocable<F, int, int>;

// Concept for close callbacks (return bool to allow/deny close)
template<typename F>
concept CloseCallable = std::invocable<F> &&
    std::same_as<std::invoke_result_t<F>, bool>;

// Concept for update callbacks (cross-thread updates)
template<typename F>
concept UpdateCallable = std::invocable<F>;

} // namespace mgfx
```

## Usage Example (Internal Code)

If you were to use concepts internally:

```cpp
// Instead of:
void setRenderCallback(std::function<void(WGPURenderPassEncoder)> callback);

// You could use (for internal/template code):
template<mgfx::RenderCallable F>
void setRenderCallbackImpl(F&& callback) {
    // Implementation
}
```

## Shader Uniform Concepts

Concepts for shader uniform types:

```cpp
namespace mgfx {

// Concept for types that can be used as shader uniforms
template<typename T>
concept UniformValue =
    std::same_as<T, float> ||
    std::same_as<T, int> ||
    std::same_as<T, int32_t>;

// Concept for vector uniform types
template<typename T, size_t N>
concept UniformVector =
    (std::same_as<T, float> || std::same_as<T, int>) &&
    (N >= 2 && N <= 4);

// Concept for matrix uniform types
template<typename T, size_t Rows, size_t Cols>
concept UniformMatrix =
    std::same_as<T, float> &&
    ((Rows == 2 && Cols == 2) ||
     (Rows == 3 && Cols == 3) ||
     (Rows == 4 && Cols == 4));

} // namespace mgfx
```

## Range Concepts for Buffer APIs

With C++20, we could use range concepts for buffer APIs:

```cpp
#include <ranges>
#include <span>

namespace mgfx {

// Concept for contiguous float ranges (points, vertices, etc.)
template<typename R>
concept FloatRange = std::ranges::contiguous_range<R> &&
    std::same_as<std::ranges::range_value_t<R>, float>;

// Example usage in Path2D::addPolygon
// Current: void addPolygon(std::span<const float> points, bool close);
// Could be: template<FloatRange R>
//           void addPolygon(R&& points, bool close);

} // namespace mgfx
```

## Canvas Drawing Concepts

Concepts for objects that can be drawn on a canvas:

```cpp
namespace mgfx {

class Canvas2D;

// Concept for drawable objects
template<typename T>
concept Drawable = requires(const T& obj, Canvas2D& canvas, float x, float y) {
    { obj.draw(canvas, x, y) } -> std::same_as<void>;
};

// Concept for objects with intrinsic size
template<typename T>
concept Sized = requires(const T& obj) {
    { obj.width() } -> std::convertible_to<float>;
    { obj.height() } -> std::convertible_to<float>;
};

// Concept for scalable drawable objects (SVG, images)
template<typename T>
concept ScalableDrawable = Drawable<T> && Sized<T> && requires(T& obj, float w, float h) {
    { obj.setSize(w, h) } -> std::same_as<void>;
};

} // namespace mgfx
```

## Future Considerations

When C++23 becomes widely available, additional features could be considered:

- **`std::expected`**: For error handling in shader compilation and resource loading
- **`std::mdspan`**: For 2D buffer access (pixel data, image manipulation)
- **Deducing this**: For CRTP-free mixin patterns

## References

- [C++20 Concepts](https://en.cppreference.com/w/cpp/language/constraints)
- [C++20 Ranges](https://en.cppreference.com/w/cpp/ranges)
- [Skia Documentation](https://skia.org/docs/)
- [WebGPU Specification](https://www.w3.org/TR/webgpu/)
