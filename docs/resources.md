# MGFX Resource Management

The MGFX ResourceManager provides a unified API for loading images across different deployment scenarios: development (file system), distribution (embedded binaries), and macOS app bundles.

## Quick Start

```cpp
#include "mgfx.h"

// Create resource manager with base path
mgfx::ResourceManager resources("assets");

// Load an image
auto image = resources.loadImage("res://images/logo.png");

// Draw with Canvas2D
mgfx::Canvas2D ctx(skCanvas);
ctx.drawImage(image.get(), 100, 100);
```

## Virtual Path Scheme

All resource paths use the `res://` prefix, which provides a uniform interface regardless of where resources are actually stored:

```
res://images/logo.png     -> assets/images/logo.png (file system)
res://images/logo.png     -> [embedded data]        (when embedded)
res://images/logo.png     -> App.app/Contents/Resources/images/logo.png (bundle)
```

## Loading Strategies

ResourceManager tries providers in this order:

1. **Embedded resources** - Binary data compiled into the executable
2. **macOS/iOS bundle** - Resources in `.app/Contents/Resources/`
3. **File system** - Relative to the base path
4. **Current directory** - Fallback for development

### File System (Development)

```cpp
// Resources loaded from: ./assets/images/logo.png
mgfx::ResourceManager resources("assets");
auto image = resources.loadImage("res://images/logo.png");
```

### Embedded Resources (Distribution)

Use CMake to embed resources into the binary:

```cmake
mgfx_embed_resources(TARGET my_app
    BASE_DIR assets
    RESOURCES
        images/logo.png
        images/icon.png
)
```

At build time, this generates C++ source files containing the binary data as arrays. Resources are automatically registered at static initialization.

### macOS Bundle

When running from a `.app` bundle, ResourceManager automatically checks `Contents/Resources/`. No code changes needed - just include resources in your bundle:

```cmake
# Copy resources to bundle
set_target_properties(my_app PROPERTIES
    MACOSX_BUNDLE TRUE
    RESOURCE "assets/images/logo.png;assets/images/icon.png"
)
```

## HiDPI / Retina Support

ResourceManager supports automatic `@2x` image selection for high-DPI displays:

```cpp
// Get display scale from window
float scale = window->displayScale();  // 2.0 on Retina

// Load with automatic @2x selection
mgfx::ScaledImage img = resources.loadScaledImage("res://img/knob.png", scale);
// On Retina: loads knob@2x.png if available

// ScaledImage provides logical dimensions
img.width();   // 48 (logical)
img.height();  // 48 (logical)
img.scale;     // 2.0
img.image;     // sk_sp<SkImage> with 96x96 pixels
```

### @2x Naming Convention

Place high-resolution variants alongside standard images:

```
assets/
  images/
    knob.png          # 48x48 pixels (1x)
    knob@2x.png       # 96x96 pixels (2x)
    button.png        # 50x50 pixels (1x)
    button@2x.png     # 100x100 pixels (2x)
```

### Embedding Both Variants

```cmake
mgfx_embed_resources(TARGET my_app
    BASE_DIR assets
    RESOURCES
        images/knob.png
        images/knob@2x.png
        images/button.png
        images/button@2x.png
)
```

## Canvas2D Integration

Canvas2D provides convenience methods for drawing resources:

```cpp
mgfx::Canvas2D ctx(skCanvas);
mgfx::ResourceManager resources("assets");

// Draw from path (loads and caches automatically)
ctx.drawImage(resources, "res://images/logo.png", x, y);
ctx.drawImage(resources, "res://images/logo.png", x, y, width, height);

// Draw ScaledImage (HiDPI-aware)
mgfx::ScaledImage img = resources.loadScaledImage("res://img/knob.png", scale);
ctx.drawImage(img, x, y);              // Uses logical dimensions
ctx.drawImage(img, x, y, w, h);        // Custom size
```

## API Reference

### ResourceManager

```cpp
class ResourceManager {
public:
    // Create with base path for file loading
    explicit ResourceManager(const std::string& basePath = "");

    // Load image from virtual path
    sk_sp<SkImage> loadImage(std::string_view path);

    // Load with HiDPI support
    ScaledImage loadScaledImage(std::string_view path, float displayScale);

    // Load SVG document (requires MGFX_HAS_SVG)
    SVGDocument loadSVG(std::string_view path);

    // Load typeface/font
    sk_sp<SkTypeface> loadTypeface(std::string_view path);

    // Load raw text content (shaders, config files, etc.)
    std::string loadString(std::string_view path);

    // Check if a resource exists
    bool exists(std::string_view path) const;

    // Image cache management
    bool isImageCached(std::string_view path) const;
    void evict(std::string_view path);

    // SVG cache management (requires MGFX_HAS_SVG)
    bool isSVGCached(std::string_view path) const;
    void evictSVG(std::string_view path);

    // Clear all caches
    void clearCache();
    size_t cacheCount() const;

    // Configuration
    void setBasePath(const std::string& basePath);
    std::string basePath() const;

    // Debug: resolve path to actual location
    std::string resolvePath(std::string_view virtualPath) const;
    // Returns: file path, "[embedded]", or "" if not found

    // For embedding system (called by generated code)
    static void registerEmbedded(const char* path, const void* data, size_t size);
};
```

### ScaledImage

```cpp
struct ScaledImage {
    sk_sp<SkImage> image;   // The actual image data
    float scale = 1.0f;     // 1.0 for @1x, 2.0 for @2x

    // Check if valid
    explicit operator bool() const;

    // Get raw pointer
    SkImage* get() const;

    // Logical dimensions (for layout)
    int width() const;   // image->width() / scale
    int height() const;  // image->height() / scale
};
```

### CMake Functions

```cmake
# Embed resources into binary
mgfx_embed_resources(TARGET <target>
    [BASE_DIR <directory>]
    RESOURCES <file1> [file2 ...]
)

# Preload resources for Emscripten (adds --preload-file flags)
mgfx_preload_resources(TARGET <target>
    [MOUNT_POINT <path>]
    RESOURCES <file1> [file2 ...]
)
```

## SVG Support

Load and cache SVG documents for resolution-independent graphics:

```cpp
// Load SVG (cached after first load)
auto svg = resources.loadSVG("res://icons/logo.svg");

// Check intrinsic dimensions
float width = svg.intrinsicWidth();
float height = svg.intrinsicHeight();

// Set container size for responsive SVGs
svg.setContainerSize(200, 200);

// Render to canvas
svg.render(skCanvas);

// Or use Canvas2D integration
mgfx::Canvas2D ctx(skCanvas);
ctx.drawSVG(svg, x, y);           // Draw at intrinsic size
ctx.drawSVG(svg, x, y, 100, 100); // Draw scaled to size
```

SVG documents share the underlying `SkSVGDOM` when cached, but each returned `SVGDocument` can have its own container size set independently.

## Shader Loading

Load SkSL shader source from embedded or file system resources:

```cpp
mgfx::ResourceManager resources("shaders");

// Check if shader exists
if (resources.exists("res://plasma.sksl")) {
    // Load shader source
    std::string source = resources.loadString("res://plasma.sksl");

    // Compile shader
    auto result = mgfx::RuntimeShader::MakeShader(source);
    if (result.ok()) {
        // Use shader...
    }
}
```

### Embedding Shaders

```cmake
mgfx_embed_resources(TARGET shader_demo
    BASE_DIR shaders
    RESOURCES
        plasma.sksl
        mandelbrot.sksl
        julia.sksl
)
```

The shader demos (`shader_demo`, `lygia_demo`) use this pattern to embed default shaders while also supporting drag-and-drop of external `.sksl` files.

### SVG Cache Management

```cpp
// Check if SVG is cached
bool cached = resources.isSVGCached("res://icons/logo.svg");

// Evict specific SVG
resources.evictSVG("res://icons/logo.svg");

// Clear all caches (images, fonts, and SVGs)
resources.clearCache();
```

## Supported Formats

**Images:**
- PNG
- JPEG
- GIF
- BMP
- ICO

**Fonts:**
- TTF
- OTF
- TTC

**Vector:**
- SVG

**Text (via loadString):**
- SkSL shaders (.sksl)
- Configuration files
- Any text-based format

## Thread Safety

ResourceManager uses `std::shared_mutex` for thread-safe caching:
- Multiple threads can load/read images concurrently
- Cache writes are exclusive
- Safe to use from multiple windows

## Example: Complete HiDPI Setup

```cpp
class MyApp {
    mgfx::Context ctx_;
    mgfx::ResourceManager resources_{"assets"};
    mgfx::ScaledImage knob_;
    mgfx::ScaledImage slider_;

public:
    MyApp() {
        ctx_.setSkiaRenderCallback([this](SkCanvas* canvas) {
            render(canvas);
        });
    }

    void loadResources() {
        float scale = ctx_.primaryWindow()->displayScale();
        knob_ = resources_.loadScaledImage("res://img/knob.png", scale);
        slider_ = resources_.loadScaledImage("res://img/slider.png", scale);
    }

    void render(SkCanvas* skCanvas) {
        mgfx::Canvas2D ctx(skCanvas);

        // Draw at logical size - crisp on all displays
        ctx.drawImage(knob_, 100, 100);
        ctx.drawImage(slider_, 200, 100);
    }
};
```

## Debugging

```cpp
// Check where a resource would be loaded from
std::string location = resources.resolvePath("res://images/logo.png");
// Returns:
//   "/path/to/file.png" - file system
//   "[embedded]"        - embedded in binary
//   ""                  - not found

// Check cache status
std::cout << "Cached: " << resources.cacheCount() << " images\n";
std::cout << "Is cached: " << resources.isImageCached("res://images/logo.png") << "\n";
```
