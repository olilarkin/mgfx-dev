# MGFX Resource Management

The MGFX ResourceManager provides a unified API for loading images across different deployment scenarios: development (file system), distribution (embedded binaries), and macOS app bundles.

## Quick Start

```cpp
#include <mgfx/mgfx.h>
#include "include/core/SkImage.h"

// Create resource manager with base path
mgfx::ResourceManager resources("assets");

// Load an image
auto image = resources.loadImage("res://images/logo.png");

// Draw with Canvas2D
mgfx::Canvas2D ctx(skCanvas);
if (image) ctx.drawImage(image.get(), 100, 100);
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
float scale = window->effectiveScale();

// Load with automatic @2x selection
mgfx::ScaledImage img = resources.loadScaledImage("res://images/knob.png", scale);
// On Retina: loads knob@2x.png if available

// ScaledImage provides logical dimensions
img.width();   // 48 (logical)
img.height();  // 48 (logical)
img.scale();   // 2.0 for the @2x variant
img.skImage(); // Reference to the sk_sp<SkImage> (96x96 pixels at @2x)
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
mgfx::ScaledImage img = resources.loadScaledImage("res://images/knob.png", scale);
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

    // === Image Loading ===
    sk_sp<SkImage> loadImage(std::string_view path);
    ScaledImage loadScaledImage(std::string_view path, float displayScale);

    // === Font Loading ===
    sk_sp<SkTypeface> loadTypeface(std::string_view path);

    // === SVG Loading (requires MGFX_HAS_SVG) ===
    SVGDocument loadSVG(std::string_view path);

    // === Shader Loading (with caching) ===
    Result<RuntimeShader> loadShader(std::string_view path,
                                      ShaderType type = ShaderType::Shader);
    bool isShaderCached(std::string_view path) const;
    void evictShader(std::string_view path);

    // === Audio Loading ===
    AudioData loadAudio(std::string_view path);

    // === Raw Data Loading (not cached) ===
    sk_sp<SkData> loadData(std::string_view path);
    std::string loadString(std::string_view path);

    // === Existence Check ===
    bool exists(std::string_view path) const;

    // === Image Cache Management ===
    bool isImageCached(std::string_view path) const;
    void evict(std::string_view path);

    // === SVG Cache Management (requires MGFX_HAS_SVG) ===
    bool isSVGCached(std::string_view path) const;
    void evictSVG(std::string_view path);

    // === Global Cache Management ===
    void clearCache();      // Clears all caches (images, fonts, shaders, SVGs)
    size_t cacheCount() const;

    // === Configuration ===
    void setBasePath(const std::string& basePath);
    std::string basePath() const;

    // === Debugging ===
    std::string resolvePath(std::string_view virtualPath) const;
    // Returns: file path, "[embedded]", or "" if not found

    // === Embedding System (called by generated code) ===
    static void registerEmbedded(const char* virtualPath, std::span<const std::byte> data);
};

// Shader types for loadShader()
enum class ShaderType {
    Shader,      // vec4 main(vec2 fragCoord)
    ColorFilter, // vec4 main(vec4 inColor)
    Blender      // vec4 main(vec4 src, vec4 dst)
};
```

### ScaledImage

```cpp
class ScaledImage {
public:
    explicit operator bool() const;
    SkImage* get() const;                 // Borrowed pointer
    const sk_sp<SkImage>& skImage() const;
    sk_sp<SkImage>& skImage();
    float scale() const;
    void setScale(float s);
    int width() const;                    // Logical dimensions
    int height() const;
};
```

### AudioData

```cpp
struct AudioData {
    std::vector<float> samples;  // Interleaved float32 PCM
    int channels = 0;            // 1 (mono) or 2 (stereo)
    int sampleRate = 0;          // e.g., 44100, 48000
    float duration = 0.0f;       // Duration in seconds

    bool isValid() const;
    explicit operator bool() const;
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

The cache keeps the source bytes. Each `loadSVG()` call parses them into an
independent `SVGDocument`, so `setContainerSize()` affects only that document.
Copies of one `SVGDocument` still share a DOM.

## Raw Data Loading

Load arbitrary binary data for custom asset types:

```cpp
mgfx::ResourceManager resources("assets");

// Load raw bytes (not cached - loads fresh each time)
sk_sp<SkData> data = resources.loadData("res://config/settings.bin");
if (data) {
    const void* bytes = data->data();
    size_t size = data->size();
    // Parse custom format...
}

// Load as text string (also not cached)
std::string json = resources.loadString("res://config/settings.json");
```

This is the escape hatch for any custom resource type not directly supported by ResourceManager.

## Shader Loading

Load and compile SkSL shaders with automatic caching:

```cpp
mgfx::ResourceManager resources("shaders");

// Load and compile shader (cached after first compile)
auto result = resources.loadShader("res://plasma.sksl");
if (result.ok()) {
    auto& shader = *result;
    // Use shader...
}

// Specify shader type for color filters and blenders
auto colorFilter = resources.loadShader("res://grayscale.sksl",
                                         mgfx::ShaderType::ColorFilter);
auto blender = resources.loadShader("res://softlight.sksl",
                                     mgfx::ShaderType::Blender);
```

### Shader Types

| Type | Entry Point | Use Case |
|------|-------------|----------|
| `ShaderType::Shader` | `vec4 main(vec2 fragCoord)` | Full-screen effects, procedural graphics |
| `ShaderType::ColorFilter` | `vec4 main(vec4 inColor)` | Post-processing, color adjustments |
| `ShaderType::Blender` | `vec4 main(vec4 src, vec4 dst)` | Custom blend modes |

### Shader Cache Management

Compiled shaders are cached by path. This avoids recompilation when cycling through shaders:

```cpp
// Check if shader is already compiled
if (resources.isShaderCached("res://plasma.sksl")) {
    // Subsequent loads return cached effect instantly
}

// Hot-reload: evict and reload changed shader
resources.evictShader("res://plasma.sksl");
auto reloaded = resources.loadShader("res://plasma.sksl");

// Clear all shader cache
resources.clearCache();  // Also clears images, fonts, SVGs
```

### Embedding Shaders

```cmake
mgfx_embed_resources(TARGET shader_demo
    BASE_DIR shaders
    RESOURCES
        plasma.sksl
        mandelbrot.sksl
        julia.sksl
        grayscale_filter.sksl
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

## Audio Loading

Load and decode audio files for use with `SfxEngine`:

```cpp
#include <mgfx/mgfx_sfx.h>
#include <mgfx/mgfx_audio_decode.h>
#include <mgfx/mgfx_resources.h>

mgfx::ResourceManager resources("assets");
mgfx::SfxEngine sfx;

// Method 1: Direct loading via SfxEngine (recommended)
auto effect = sfx.loadAudio(resources, "res://sounds/click.wav");
if (effect && effect->isValid()) {
    sfx.play(effect.get());
}

// Method 2: Load audio data separately (for inspection/processing)
mgfx::AudioData audio = resources.loadAudio("res://sounds/beep.wav");
if (audio.isValid()) {
    printf("Channels: %d\n", audio.channels);
    printf("Sample rate: %d Hz\n", audio.sampleRate);
    printf("Duration: %.2f seconds\n", audio.duration);
    printf("Samples: %zu\n", audio.samples.size());

    // Create sound effect from audio data
    auto effect = sfx.loadFromAudioData(audio);
    sfx.play(effect.get());
}
```

### AudioData Structure

```cpp
struct AudioData {
    std::vector<float> samples;  // Interleaved float32 PCM
    int channels = 0;            // 1 (mono) or 2 (stereo)
    int sampleRate = 0;          // e.g., 44100, 48000
    float duration = 0.0f;       // Duration in seconds

    bool isValid() const;
    explicit operator bool() const;
};
```

### Supported Audio Formats

| Format | Extension |
|--------|-----------|
| WAV | `.wav` |
| MP3 | `.mp3` |
| OGG Vorbis | `.ogg` |
| FLAC | `.flac` |

**Note:** Audio data is NOT cached (can be large). Cache at the `SoundEffect` level if needed.

### Embedding Audio

```cmake
mgfx_embed_resources(TARGET my_game
    BASE_DIR assets
    RESOURCES
        sounds/click.wav
        sounds/explosion.wav
        music/theme.ogg
)
```

## Supported Formats

**Images:**
- PNG, JPEG, GIF, BMP, ICO

**Fonts:**
- TTF, OTF, TTC

**Vector:**
- SVG (requires `MGFX_HAS_SVG`)

**Shaders:**
- SkSL (.sksl) - compiled and cached

**Audio:**
- WAV, MP3, OGG, FLAC

**Raw Data (via loadData/loadString):**
- Any binary or text format

## Thread Safety

ResourceManager uses `std::shared_mutex` for thread-safe caching:
- Multiple threads can load/read images concurrently
- Cache writes are exclusive
- Cache locking does not cover subsequent mutations of shared objects such as a copied `SVGDocument`.

## Example: Complete HiDPI Setup

```cpp
#include <mgfx/mgfx.h>

int main() {
    mgfx::ResourceManager resources("assets");
    mgfx::ScaledImage knob;
    float loadedScale = 0;
    auto ctx = mgfx::Context::Create(mgfx::Config{
        .title = "HiDPI", .width = 400, .height = 300});
    if (!ctx) return 1;
    auto* window = ctx->windows().front();
    window->setSkiaRenderCallback([&](SkCanvas* canvas) {
        float scale = window->effectiveScale();
        if (scale != loadedScale) {
            knob = resources.loadScaledImage("res://images/knob.png", scale);
            loadedScale = scale;
        }
        mgfx::Canvas2D painter(canvas);
        painter.scale(scale, scale);
        if (knob) painter.drawImage(knob, 100, 100);
    });
    ctx->run();
}
```

## JavaScript API

When using `js_canvas_demo`, resources can be loaded via the `res://` scheme:

### Shaders

```javascript
// Load shader from ResourceManager (supports res:// and embedded resources)
const shader = RuntimeShader.fromResource('res://shaders/plasma.sksl');
const filter = RuntimeShader.fromResource('res://filters/grayscale.sksl', 'colorFilter');
const blender = RuntimeShader.fromResource('res://blenders/softlight.sksl', 'blender');

// Set uniforms and draw
shader.setUniform('iTime', performance.now() / 1000);
shader.setUniform('iResolution', canvas.width, canvas.height);
shader.drawFullscreen();

// Also available: load from filesystem path
const localShader = RuntimeShader.fromFile('path/to/shader.sksl');
```

### Audio

```javascript
// Load audio with res:// support
const clickSound = Audio.load('res://sounds/click.wav');
const bgMusic = Audio.load('res://music/theme.wav');

// Play sounds
clickSound.play();           // Default volume
bgMusic.play(0.5);          // 50% volume

// Check if loaded successfully
if (clickSound.isValid) {
    console.log('Duration:', clickSound.duration, 'seconds');
}

// Global volume control
Audio.setMasterVolume(0.8);

// Cleanup
clickSound.unload();
```

### Images

```javascript
// Load and draw images
const img = new Image();
img.src = 'res://images/logo.png';
if (img.complete) {
    ctx.drawImage(img, 100, 100);
    // Or specify the destination size.
    ctx.drawImage(img, x, y, width, height);
}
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
std::cout << "Shader cached: " << resources.isShaderCached("res://plasma.sksl") << "\n";
```
