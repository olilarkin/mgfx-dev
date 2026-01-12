# MGFX Skia Backend Architecture

MGFX supports two Skia GPU backends through a unified abstraction layer:

- **Graphite** - Modern backend using WebGPU/Dawn (native builds)
- **Ganesh** - Legacy backend using OpenGL/WebGL (WASM builds)

## Architecture Overview

```
                    ┌─────────────────┐
                    │   Application   │
                    └────────┬────────┘
                             │
                    ┌────────▼────────┐
                    │   SkiaBackend   │  (Abstract interface)
                    │     mgfx_skia.h │
                    └────────┬────────┘
                             │
           ┌─────────────────┴─────────────────┐
           │                                   │
  ┌────────▼────────┐               ┌──────────▼──────────┐
  │ GraphiteBackend │               │   GaneshBackend     │
  │  (WebGPU/Dawn)  │               │  (OpenGL/WebGL)     │
  └────────┬────────┘               └──────────┬──────────┘
           │                                   │
  ┌────────▼────────┐               ┌──────────▼──────────┐
  │  skgpu::graphite│               │   GrDirectContext   │
  │    Recorder     │               │   GrBackendRT       │
  └─────────────────┘               └─────────────────────┘
```

## Backend Selection

The backend is automatically selected based on build configuration:

| Platform     | Default Backend | Reason                                    |
|--------------|-----------------|-------------------------------------------|
| Native macOS | Graphite        | Dawn provides WebGPU via Metal            |
| Native Linux | Graphite        | Dawn provides WebGPU via Vulkan           |
| Native Win   | Graphite        | Dawn provides WebGPU via D3D12/Vulkan     |
| Emscripten   | Ganesh          | Prebuilt Skia WASM only has Ganesh/WebGL  |

### CMake Configuration

```cmake
# Automatic selection (recommended)
set(MGFX_SKIA_BACKEND "auto" CACHE STRING "Skia backend: auto, graphite, ganesh")

# Force specific backend
set(MGFX_SKIA_BACKEND "graphite")  # Use Graphite
set(MGFX_SKIA_BACKEND "ganesh")    # Use Ganesh
```

### Compile Definitions

The build system sets these definitions:

- `MGFX_HAS_GRAPHITE` - Graphite backend is available
- `MGFX_HAS_GANESH` - Ganesh backend is available
- `SK_GANESH` - Enables Ganesh API in Skia headers
- `SK_GL` - Enables OpenGL support in Skia

## SkiaBackend Interface

```cpp
// mgfx_skia.h
namespace mgfx {

using SkiaRenderCallback = std::function<void(SkCanvas*)>;

class SkiaBackend {
public:
    virtual ~SkiaBackend() = default;

    // Factory method - creates appropriate backend for platform
    static std::unique_ptr<SkiaBackend> Create(Context& context, Window* window);

    // Render a frame using the provided callback
    virtual void renderFrame(const SkiaRenderCallback& callback) = 0;

    // Handle window resize
    virtual void handleResize(int width, int height) = 0;

    // Backend identification
    virtual const char* backendName() const = 0;
    virtual bool isGraphite() const = 0;
};

} // namespace mgfx
```

## Graphite Backend (mgfx_skia_graphite.cpp)

The Graphite backend uses Skia's modern GPU abstraction with WebGPU/Dawn:

### Key Components

- **skgpu::graphite::Context** - Main Graphite context
- **skgpu::graphite::Recorder** - Records drawing commands
- **WGPUSurface** - WebGPU surface from SDL window
- **SkSurface** - Skia drawing surface wrapping GPU texture

### Initialization Flow

1. Get WGPUSurface from SDL window via `SDL_GetWGPUSurface()`
2. Create Dawn WebGPU device and adapter
3. Create `skgpu::graphite::Context` with Dawn backend
4. Configure surface format (BGRA8Unorm)

### Render Loop

```cpp
void GraphiteBackend::renderFrame(const SkiaRenderCallback& callback) {
    // Get next texture from surface
    WGPUTextureView textureView = wgpuSurfaceGetCurrentTextureView(surface);

    // Create SkSurface wrapping the texture
    sk_sp<SkSurface> surface = SkSurfaces::WrapBackendTexture(
        recorder.get(), backendTexture, ...);

    // Execute user's render callback
    callback(surface->getCanvas());

    // Submit recorded commands
    recorder->snap();
    context->submit();

    // Present to screen
    wgpuSurfacePresent(surface);
}
```

## Ganesh Backend (mgfx_skia_ganesh.cpp)

The Ganesh backend uses Skia's OpenGL/WebGL rendering path:

### Key Components

- **GrDirectContext** - Main Ganesh GPU context
- **GrGLInterface** - OpenGL function pointers
- **GrBackendRenderTarget** - Wraps GL framebuffer
- **SDL_GLContext** - OpenGL context from SDL

### Initialization Flow

1. Set GL attributes before window creation:
   ```cpp
   SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
   SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);  // ES 3.0 for WebGL2
   SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE, 8);  // Required for path rendering
   ```

2. Create SDL window with `SDL_WINDOW_OPENGL` flag

3. Create GL context:
   ```cpp
   glContext_ = SDL_GL_CreateContext(sdlWindow);
   ```

4. Create Skia GL interface and Ganesh context:
   ```cpp
   sk_sp<const GrGLInterface> glInterface = GrGLMakeNativeInterface();
   grContext_ = GrDirectContexts::MakeGL(glInterface);
   ```

### Render Loop

```cpp
void GaneshBackend::renderFrame(const SkiaRenderCallback& callback) {
    // Wrap default framebuffer as render target
    GrGLFramebufferInfo fbInfo;
    fbInfo.fFBOID = 0;  // Default framebuffer
    fbInfo.fFormat = GL_RGBA8;

    GrBackendRenderTarget backendRT = GrBackendRenderTargets::MakeGL(
        width, height, 0, 8, fbInfo);

    // Create SkSurface wrapping the framebuffer
    sk_sp<SkSurface> surface = SkSurfaces::WrapBackendRenderTarget(
        grContext_.get(), backendRT,
        kBottomLeft_GrSurfaceOrigin,  // GL uses bottom-left origin
        kRGBA_8888_SkColorType, ...);

    // Execute user's render callback
    callback(surface->getCanvas());

    // Flush and present
    grContext_->flush();
    grContext_->submit(GrSyncCpu::kYes);
    SDL_GL_SwapWindow(sdlWindow);
}
```

## WebGL/Emscripten Considerations

### ABI Compatibility

Prebuilt Skia WASM libraries use `[[clang::trivial_abi]]` on `sk_sp`:

```cmake
# Must match Skia's build settings
target_compile_definitions(mgfx PUBLIC
    "SK_TRIVIAL_ABI=[[clang::trivial_abi]]"
)
```

### Canvas Configuration

SDL needs to know which canvas to use in the browser:

```cpp
SDL_SetHint("SDL_VIDEO_EMSCRIPTEN_CANVAS_SELECTOR", "#canvas");
```

### WebGL2 Context

Emscripten builds use WebGL2 (OpenGL ES 3.0):

```cpp
SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
```

### SDL_GL_MakeCurrent Quirk

In Emscripten, `SDL_GL_MakeCurrent` may return an error even when the context is valid. The Ganesh backend handles this gracefully:

```cpp
if (SDL_GL_MakeCurrent(sdlWindow, glContext_) != 0) {
#ifdef __EMSCRIPTEN__
    // May be harmless in WebGL - continue anyway
    fprintf(stderr, "Warning: SDL_GL_MakeCurrent returned error\n");
#else
    return false;
#endif
}
```

## Surface Origin

- **Graphite/WebGPU**: Uses top-left origin (`kTopLeft_GrSurfaceOrigin`)
- **Ganesh/OpenGL**: Uses bottom-left origin (`kBottomLeft_GrSurfaceOrigin`)

Skia handles the coordinate transformation internally when you specify the correct origin.

## File Structure

```
src/
├── mgfx_skia.h              # Abstract SkiaBackend interface
├── mgfx_skia.cpp            # Factory method implementation
├── mgfx_skia_graphite.h     # Graphite backend header
├── mgfx_skia_graphite.cpp   # Graphite implementation
├── mgfx_skia_ganesh.h       # Ganesh backend header
└── mgfx_skia_ganesh.cpp     # Ganesh implementation
```

## Usage Example

```cpp
#include "mgfx_skia.h"

// Create backend (auto-selects based on platform)
auto skiaBackend = mgfx::SkiaBackend::Create(context, window);

// Render loop
skiaBackend->renderFrame([](SkCanvas* canvas) {
    canvas->clear(SK_ColorBLACK);

    SkPaint paint;
    paint.setColor(SK_ColorBLUE);
    canvas->drawCircle(100, 100, 50, paint);
});
```

## Building

### Native (Graphite)

```bash
mkdir build && cd build
cmake .. -DMGFX_SKIA_BACKEND=auto
make
```

### WASM (Ganesh)

```bash
source ~/emsdk/emsdk_env.sh
mkdir build-wasm && cd build-wasm
emcmake cmake .. -DMGFX_SKIA_BACKEND=auto
make mgfx_web
```

## Graphite on WASM: Current Status

### Why Ganesh is Used for WASM

Skia Graphite with WebGPU would be the ideal backend for WASM builds, providing feature parity with native builds. However, as of January 2025, there are **API incompatibilities** between Skia's Dawn-based Graphite code and Emscripten 4.x's WebGPU headers.

The WebGPU specification stabilized, and Emscripten 4.x updated to the final API names, but Skia's Graphite code still uses older Dawn API names. This causes compilation failures when building Skia Graphite for WASM.

### Technical Details

See `/Users/oli/Dev/skia-builder/skia-graphite-wasm-issues.md` for the full technical analysis. Key issues include:

| Skia/Dawn expects | Emscripten 4.x has |
|-------------------|-------------------|
| `wgpu::ImageCopyBuffer` | `wgpu::TexelCopyBufferInfo` |
| `wgpu::ShaderModuleWGSLDescriptor` | `wgpu::ShaderSourceWGSL` |
| `wgpu::RenderPassTimestampWrites` | `wgpu::PassTimestampWrites` |

Additionally, Skia's `#ifdef __EMSCRIPTEN__` logic is inverted in some files - it uses old API names for Emscripten when it should use new ones.

### Feature Limitations on WASM

When using Ganesh/WebGL instead of Graphite/WebGPU, the following MGFX features are **not available**:

| Feature | Status on WASM |
|---------|---------------|
| `setSkiaRenderCallback()` | Not available |
| `graphiteRecorder()` | Not available |
| `ResourceManager` | Not available |
| `ScaledImage` | Not available |
| `SVGDocument` | Not available |
| `RuntimeShader` | Limited |
| `Offscreen3DTexture` | Not available |
| ImGui font rebuild | Not available |

Examples that are **excluded from WASM build**:
- `shader_demo` - Requires Graphite for SkSL shaders
- `lygia_demo` - Requires Graphite
- `widget_demo` / `widget_library_demo` - Require Graphite
- `paragraph_demo` / `markdown_demo` - Require Graphite
- `offscreen3d_demo` - Requires Graphite

Examples that **work on WASM**:
- `triangle_demo` - Pure WebGPU
- `wgpu_demo` - Pure WebGPU example browser
- `event_viewer` - Event handling demo
- `dialogs_test` - Native dialog testing
- `multiwindow_demo` - Multi-window support
- `nanovg_demo` - Uses NanoVG, not Skia
- `canvas_demo` - Builds but with limited functionality

### Conditional Compilation

Code that uses Graphite-only features should be guarded:

```cpp
#ifdef MGFX_HAS_GRAPHITE
    window->setSkiaRenderCallback([](SkCanvas* canvas) {
        // Skia rendering code
    });
#endif
```

For features requiring both ImGui and Graphite:

```cpp
#if defined(MGFX_HAS_IMGUI) && defined(MGFX_HAS_GRAPHITE)
    window->rebuildImGuiFonts();
#endif
```

### Future: Enabling Graphite for WASM

When upstream Skia fixes the Emscripten 4.x compatibility issues, Graphite can be enabled for WASM:

1. Update `skia-builder/build-skia.py` WASM config:
   ```python
   skia_enable_graphite = true
   skia_enable_ganesh = false
   skia_use_webgpu = true
   skia_use_dawn = true
   ```

2. Update `CMakeLists.txt` Emscripten section:
   ```cmake
   if(EMSCRIPTEN)
       set(MGFX_USE_GANESH OFF)
       set(MGFX_USE_GRAPHITE ON)
   ```

3. Rebuild Skia WASM and publish to GitHub releases

4. Clear the FetchContent cache: `rm -rf mgfx-cache/web/skia_prebuilt-src`

### Tracking Upstream

- Skia uses emdawnwebgpu for WASM WebGPU support
- CanvasKit (Skia's official WASM build) currently uses Ganesh, not Graphite
- Monitor Skia and Dawn repositories for Emscripten 4.x compatibility fixes

## Troubleshooting

### "Could not create webgl context"

- Ensure canvas element exists with correct ID
- Check SDL_GL_SetAttribute calls are before SDL_CreateWindow
- Verify WebGL2 is supported in browser

### Function signature mismatch warnings

- Ensure `SK_TRIVIAL_ABI` is defined to match Skia build
- Rebuild with clean CMake cache after changing defines

### "Failed to create Skia backend"

- Check that required GPU libraries are linked
- Verify SDL window was created with correct flags
- Check console for more specific Skia error messages
