# XCFramework Header Packaging Strategy

## Problem Statement

The current MGFX XCFramework bundles all dependency headers (Skia ~500+ files, SDL3, WebGPU) per platform slice. This approach is:
- **Bloated**: ~600+ header files duplicated per platform (macOS, iOS, visionOS)
- **Messy**: Mixed dependency versions and conflicting includes
- **Hard to maintain**: Header changes require rebuilding entire framework

## Current Header Dependencies

### Dependency Analysis by Header

| Header | WebGPU | SDL3 | Skia | Issue |
|--------|--------|------|------|-------|
| mgfx_types.h | **FULL** | - | - | Includes `<webgpu/webgpu.h>` |
| mgfx_resources.h | - | - | **FULL** | Includes `SkImage.h`, `SkRefCnt.h` |
| mgfx_camera.h | FULL | **FULL** | - | Includes `<SDL3/SDL_camera.h>` |
| mgfx_canvas.h | - | - | Forward | Clean - forward declares only |
| mgfx_shader.h | - | - | Forward | Clean - forward declares only |
| mgfx_paragraph.h | - | - | Partial | Includes `SkRefCnt.h` for `sk_sp` |
| mgfx_svg.h | - | - | Partial | Includes `SkSize.h` |
| mgfx_window.h | Types | Forward | - | SDL3 forward-declared properly |

### Consumer Scenarios

**Scenario 1: Basic Windowing + WebGPU**
- Needs: mgfx_types.h, mgfx_context.h, mgfx_window.h, mgfx_events.h
- Currently requires: All WebGPU headers (~50KB)
- Optimal: WebGPU headers only

**Scenario 2: Skia 2D Graphics**
- Needs: Above + mgfx_canvas.h, mgfx_resources.h, mgfx_shader.h
- Currently requires: Full Skia headers (~500KB) due to mgfx_resources.h
- Optimal: Forward declarations only, consumer provides Skia

**Scenario 3: Camera Capture**
- Needs: mgfx_camera.h
- Currently requires: Full SDL3 camera headers
- Optimal: Opaque types, no SDL3 exposure

## Proposed Solutions

### Option 1: Minimal Headers in XCFramework (Recommended)

**Strategy**: Refactor MGFX headers to minimize external dependencies. Only bundle:
- WebGPU headers (small, fundamental to API)
- MGFX headers (our public API)

**Consumers provide**: Skia headers if using Skia features, SDL3 if needed.

**Refactoring Required**:

#### 1. mgfx_resources.h (Critical)
```cpp
// CURRENT (includes full Skia):
#include "include/core/SkRefCnt.h"
#include "include/core/SkImage.h"
sk_sp<SkImage> loadImage(...);

// PROPOSED (forward declare only):
class SkImage;
template<typename T> class sk_sp;
sk_sp<SkImage> loadImage(...);
// Consumer includes Skia when they USE the return value
```

#### 2. mgfx_camera.h (High Priority)
```cpp
// CURRENT (includes SDL3):
#include <SDL3/SDL_camera.h>
bool open(SDL_CameraID id = 0);

// PROPOSED (opaque types):
namespace mgfx {
  using CameraID = uint32_t;
  enum class CameraPermission { Pending, Approved, Denied };
}
bool open(CameraID id = 0);
```

#### 3. mgfx_paragraph.h / mgfx_svg.h (Medium Priority)
```cpp
// Remove SkRefCnt.h include, use forward declaration:
template<typename T> class sk_sp;
```

**Pros**:
- Smallest XCFramework size
- Clean separation of concerns
- Consumers control Skia version
- No header duplication across platforms

**Cons**:
- Consumers must set up Skia headers separately
- More documentation needed

### Option 2: Tiered Headers

**Strategy**: Provide multiple header tiers in XCFramework:
```
MGFX.xcframework/
  Headers/
    mgfx/           # Always included - MGFX public API
    webgpu/         # Always included - fundamental dependency
    skia-minimal/   # Optional - minimal Skia forward decls
  Headers-Full/     # Optional download - full Skia headers
```

**Pros**:
- Flexibility for different use cases
- Full headers available when needed

**Cons**:
- Complex packaging
- Still ships large headers

### Option 3: Separate Dependency Frameworks

**Strategy**: Ship separate XCFrameworks:
- MGFX.xcframework (MGFX headers only)
- MGFXSkia.xcframework (Skia headers + libs)
- MGFXSDL3.xcframework (SDL3 headers + libs)

**Pros**:
- Clean separation
- Reusable dependencies
- Independent versioning

**Cons**:
- More frameworks to manage
- Complex linking for consumers

## Recommended Approach

**Use Option 1 (Minimal Headers)** with the following implementation:

### Phase 1: Header Refactoring

1. **mgfx_resources.h** - Remove full Skia includes
   - Forward declare `sk_sp<T>` and `SkImage`
   - Move includes to .cpp implementation

2. **mgfx_camera.h** - Hide SDL3 types
   - Define `mgfx::CameraID` as opaque uint32_t
   - Define `mgfx::CameraPermission` enum
   - Move SDL3 includes to .cpp

3. **mgfx_paragraph.h** - Remove SkRefCnt.h
   - Forward declare `sk_sp<SkTypeface>`
   - Consumer includes Skia when using typefaces

4. **mgfx_svg.h** - Remove SkSize.h
   - Use `float width, float height` or define `mgfx::Size`

### Phase 2: XCFramework Structure

```
MGFX.xcframework/
  macos-arm64_x86_64/
    libmgfx.a
    Headers/
      mgfx/           # MGFX public headers (refactored)
      webgpu/         # webgpu.h only
  ios-arm64/
    libmgfx.a
    Headers/
      mgfx/
      webgpu/
  xros-arm64/        # visionOS
    libmgfx.a
    Headers/
      mgfx/
      webgpu/
```

### Phase 3: Consumer Documentation

Provide clear documentation:
```markdown
## Using MGFX with Skia

To use Skia rendering features, add Skia headers to your project:
1. Download Skia headers from [skia.org]
2. Add to Header Search Paths: `/path/to/skia/include`
3. Define: `MGFX_HAS_GRAPHITE=1`
```

## Implementation Checklist

- [x] Refactor mgfx_resources.h - forward declare Skia types (pimpl for ScaledImage)
- [x] Refactor mgfx_camera.h - hide SDL3 types (pimpl, opaque CameraID/PixelFormat/CameraPosition)
- [x] Refactor mgfx_paragraph.h - remove SkRefCnt.h include (forward declare sk_sp)
- [x] Refactor mgfx_svg.h - remove SkSize.h include (pimpl, containerWidth/containerHeight methods)
- [x] Update build-xcframework.sh to only copy mgfx/ and webgpu/ headers
- [x] Test XCFramework with iPlug2 consumer project (IPlugMGFX xcconfig updated)
- [x] Write consumer integration documentation (docs/XCFRAMEWORK_INTEGRATION.md)
- [ ] Add iOS and visionOS platform slices

## Size Comparison

| Approach | Headers Size (per platform) |
|----------|----------------------------|
| Current (all deps) | ~5MB |
| Minimal (actual) | ~560KB (316K mgfx + 244K webgpu) |
| Savings | **~89%** |

## Headers Already Well-Designed

These headers use proper forward declaration patterns and need no changes:
- mgfx_canvas.h - Forward declares all Skia types
- mgfx_shader.h - Forward declares sk_sp template
- mgfx_window.h - Forward declares SDL_Window/Event
- mgfx_events.h - Self-contained, no external deps
- mgfx_widget*.h - Minimal dependencies

## Conclusion

Refactoring 4 headers (resources, camera, paragraph, svg) to use forward declarations will reduce XCFramework header size by ~96% and enable clean multi-platform distribution without bundling massive dependency headers.
