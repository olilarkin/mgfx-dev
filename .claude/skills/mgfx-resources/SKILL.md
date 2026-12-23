---
name: mgfx-resources
description: Load and embed images, fonts, audio, shaders and data in MGFX apps with ResourceManager. Use for res:// paths, resource caching, embedding assets in an executable, or files that are not found at run time.
---

# mgfx-resources Skill

Use this skill when the user asks about loading images, fonts, audio, shaders, resources, embedding assets, or the `res://` path scheme.

## Resource Management

MGFX provides a unified resource loading system via `ResourceManager` that supports multiple backends with a virtual path scheme.

## Virtual Path Scheme

All resource paths use the `res://` prefix, which resolves through multiple backends in order:
1. **Embedded resources** - Compiled into the executable via `mgfx_embed_resources()`
2. **macOS/iOS bundle** - Resources in the app bundle
3. **Filesystem** - Relative to basePath or current directory

```cpp
mgfx::ResourceManager resources("assets");  // basePath = "assets"

// All these work uniformly:
auto image = resources.loadImage("res://images/logo.png");
auto font = resources.loadTypeface("res://fonts/Roboto.ttf");
auto svg = resources.loadSVG("res://icons/menu.svg");
```

## Raw Data Loading

Load arbitrary binary data for custom asset types:

```cpp
// Load raw bytes (not cached)
sk_sp<SkData> data = resources.loadData("res://config/settings.bin");
if (data) {
    const void* bytes = data->data();
    size_t size = data->size();
    // Parse custom format...
}

// Load as text string
std::string json = resources.loadString("res://config/settings.json");
```

## Shader Loading with Caching

Load and compile SkSL shaders with automatic caching:

```cpp
// Load shader from resource path (cached after first compile)
auto result = resources.loadShader("res://shaders/plasma.sksl");
if (result.ok()) {
    auto& shader = *result;
    // Use shader...
}

// Specify shader type
auto colorFilter = resources.loadShader("res://shaders/grayscale.sksl",
                                         mgfx::ShaderType::ColorFilter);

// Check cache status
if (resources.isShaderCached("res://shaders/plasma.sksl")) {
    // Already compiled
}

// Hot-reload: evict and reload
resources.evictShader("res://shaders/plasma.sksl");
auto reloaded = resources.loadShader("res://shaders/plasma.sksl");
```

## Audio Loading

Load and decode audio files for use with `SfxEngine`:

```cpp
// Load and decode audio (WAV, MP3, OGG, FLAC supported)
AudioData audio = resources.loadAudio("res://sounds/click.wav");
if (audio.isValid()) {
    // audio.samples - interleaved float32 PCM
    // audio.channels - 1 (mono) or 2 (stereo)
    // audio.sampleRate - e.g., 44100
    // audio.duration - seconds
}

// Direct SfxEngine integration
mgfx::SfxEngine sfx;
auto effect = sfx.loadAudio(resources, "res://sounds/beep.wav");
sfx.play(effect.get());

// Or from pre-decoded data
auto effect2 = sfx.loadFromAudioData(audio);
```

## JavaScript API

```javascript
// Shaders from resources
const shader = RuntimeShader.fromResource('res://shaders/effect.sksl');
const filter = RuntimeShader.fromResource('res://shaders/color.sksl', 'colorFilter');

// Audio with res:// support
const sound = Audio.load('res://sounds/click.wav');
sound.play();
```

## Embedding Resources

Use CMake to embed resources into the executable:

```cmake
mgfx_embed_resources(TARGET my_app
    BASE_DIR assets
    RESOURCES
        images/logo.png
        images/logo@2x.png
        shaders/effect.sksl
        sounds/click.wav
        fonts/Roboto.ttf
)
```

Embedded resources are looked up first, which makes single-file distribution possible. A file on disk does not
override an embedded one, so rebuild after changing an embedded file, or leave it out of the list during development.

## Available Loading Methods

| Method | Returns | Cached | Description |
|--------|---------|--------|-------------|
| `loadImage(path)` | `sk_sp<SkImage>` | Yes | Load image (PNG, JPEG, WebP) |
| `loadTypeface(path)` | `sk_sp<SkTypeface>` | Yes | Load font (TTF, OTF) |
| `loadSVG(path)` | `SVGDocument` | Yes | Load SVG document |
| `loadShader(path, type)` | `RuntimeShader::Result` | Yes | Load and compile SkSL shader |
| `loadAudio(path)` | `AudioData` | No | Load and decode audio file |
| `loadData(path)` | `sk_sp<SkData>` | No | Load raw binary data |
| `loadString(path)` | `std::string` | No | Load text file |

## Resource Path Resolution

When you request `res://images/logo.png`:

1. Check embedded resources (compiled into executable)
2. Check app bundle `Resources/images/logo.png` (macOS/iOS)
3. Check filesystem `{basePath}/images/logo.png`
4. Return null/empty if not found

This allows development with filesystem resources and production with embedded resources using the same code paths.
