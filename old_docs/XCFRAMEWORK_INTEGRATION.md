# MGFX.xcframework Integration Guide

## Overview

`MGFX.xcframework` combines MGFX and dependencies such as Skia, Dawn, SDL3
and QuickJS into one `libmgfx.a` per slice. The packaged headers include
the MGFX public API, `webgpu/webgpu.h` and `dawn/dawn_version.h`.

## Supported Platforms

| Slice | Architectures |
|-------|---------------|
| macOS | arm64 |
| iOS | arm64 |
| iOS Simulator | arm64 |
| visionOS | arm64 |
| visionOS Simulator | arm64 |

The [packaging script](../scripts/build-xcframework.sh) thins universal
archives to arm64 before merging, including macOS and iOS Simulator inputs.
The [link check](../scripts/check-xcframework.sh) tests arm64 only.

## Building

Follow the [preset and submodule requirements](../README.md#building)
and install Xcode with the SDKs for the requested platforms.

```bash
make xcframework                                            # All slices, then a link check of each one
make xcframework XCFRAMEWORK_ARGS="--macos-only --arm64"    # Some slices, without the check
```

The output is `build/MGFX.xcframework`. `XCFRAMEWORK_ARGS` takes the options listed at the top of `scripts/build-xcframework.sh`.

## JavaScript Engine

The framework runs scripts with QuickJS. `--v8` builds the macOS slice with V8 instead:

```bash
./scripts/build-xcframework.sh --macos-only --arm64 --v8
```

- The script downloads the static V8 library that [olilarkin/v8-builder](https://github.com/olilarkin/v8-builder) publishes to `build/v8-prebuilt/` and merges it into `libmgfx.a`. The release it takes, and the checksums of its archives, are at the top of the script. `--v8-dir=<folder>` uses the V8 in a folder instead (`include/` and `libv8_monolith.a`).
- There is a V8 library for macOS only, so the iOS and visionOS slices keep QuickJS.
- An app that links the framework needs nothing more for V8: no headers, definitions or libraries.
- V8 adds about 65 MB to the macOS `libmgfx.a` (about 147 MB against 80 MB, stripped).
- The V8 build has a folder of its own (`build/macos-arm64-release-v8`), beside the QuickJS one.

## Adding to Your Xcode Project

1. Drag `MGFX.xcframework` into your Xcode project (or add via **File > Add Files**)
2. Ensure it appears under **Frameworks, Libraries, and Embedded Content** in your target's General tab
3. Set the embed option to **Do Not Embed** (it's a static library)

### Header Search Paths

Xcode should automatically find headers inside the `.xcframework`. If not, add to **Header Search Paths**:

```
$(SRCROOT)/path/to/MGFX.xcframework/*/Headers
```

Headers are organized as:

```
MGFX.xcframework/
  macos-arm64/
    libmgfx.a
    Headers/
      mgfx/         # MGFX public API headers
      webgpu/        # webgpu.h (Dawn)
      dawn/          # dawn_version.h, which webgpu.h includes
```

### Required System Frameworks

The static library depends on system frameworks that you must link in your target:

**macOS:**
- `AppKit`
- `AudioToolbox`
- `AVFoundation`
- `Carbon`
- `CoreAudio`
- `CoreFoundation`
- `CoreGraphics`
- `CoreHaptics`
- `CoreMedia`
- `CoreServices`
- `CoreText`
- `CoreVideo`
- `ForceFeedback`
- `Foundation`
- `GameController`
- `IOKit`
- `IOSurface`
- `Metal`
- `QuartzCore`
- `UniformTypeIdentifiers`
- `WebKit`

**iOS / visionOS:**
- `AudioToolbox`
- `AVFoundation`
- `CoreFoundation`
- `CoreGraphics`
- `CoreHaptics`
- `CoreMotion`
- `CoreText`
- `CoreVideo`
- `Foundation`
- `GameController`
- `IOSurface`
- `Metal`
- `QuartzCore`
- `UIKit`
- `CoreBluetooth` (iOS only)
- `OpenGLES` (iOS only)

### Other Linker Flags

Add to **Other Linker Flags**:

```
-lc++
```

## Include Paths

After adding the framework, include MGFX headers with the `mgfx/` prefix:

```cpp
#include <mgfx/mgfx.h>
#include <mgfx/mgfx_context.h>
#include <mgfx/mgfx_window.h>
#include <mgfx/mgfx_canvas.h>
#include <mgfx/mgfx_resources.h>
```

WebGPU is available as:

```cpp
#include <webgpu/webgpu.h>
```

## Compile Definitions

Compile consumers as C++20. Match the public definitions of each slice in
the target's preprocessor macros. These are common to the default builds.

```
MGFX_HAS_GRAPHITE=1
MGFX_HAS_SVG=1
MGFX_HAS_SKPARAGRAPH=1
MGFX_HAS_JS=1
MGFX_HAS_MARKDOWN=1
MGFX_HAS_SFX=1
```

For the default **macOS** slice also define `MGFX_HAS_IMGUI=1` and
`MGFX_HAS_WEBVIEW=1`. Leave both undefined on iOS and visionOS, including
simulators. `MGFX_HAS_IMGUI` changes the layout of `mgfx::Config`.

Camera capture defaults to off. Leave `MGFX_HAS_CAMERA` undefined unless
you built that slice with camera support. For custom builds, check the
public definitions on the `mgfx` target for each SDK. Defining an
`#ifdef`-guarded macro to zero still enables the guarded declarations.

## Using Skia Types

Most MGFX headers use forward declarations for Skia types (`SkImage`, `sk_sp<T>`, etc.), so they compile without Skia headers. However, to **use** return values from APIs like `ResourceManager::loadImage()` or `ScaledImage::skImage()`, you need Skia headers.

### Headers That Require Skia

| Header | Skia Dependency | Notes |
|--------|----------------|-------|
| `mgfx_controls_bitmap.h` | `SkImage.h` | Header-only template; needs full include |
| `mgfx_skia.h` | `SkCanvas.h` and `SkSurface.h` | Includes both headers directly |

### When You Need Skia Headers

You need Skia headers if you:
- Call `ResourceManager::loadImage()` and use the returned `sk_sp<SkImage>`
- Access `ScaledImage::skImage()` to get the underlying `sk_sp<SkImage>`
- Use `mgfx_controls_bitmap.h` (bitmap-based widget controls)
- Call `ResourceManager::loadTypeface()` and use the returned `sk_sp<SkTypeface>`
- Call `ResourceManager::loadData()` and use the returned `sk_sp<SkData>`

### Providing Skia Headers

If your code needs Skia types, add the Skia include path to **Header Search Paths**:

```
$(SRCROOT)/path/to/skia
```

The Skia headers must match the version bundled in `libmgfx.a`. You can find the headers in the prebuilt Skia package used to build the framework (typically under `skia_prebuilt-src/include/`).

For Canvas2D drawing through a borrowed `SkCanvas*`, the forward
declaration is sufficient. Include the matching Skia headers when you
need concrete Skia types.

## Minimal Example (macOS)

Use an Objective-C++ source file and call `runMGFX()` on the main thread
when MGFX owns the event loop.

```objective-c++
// AppDelegate.mm
#import <Cocoa/Cocoa.h>

#include <mgfx/mgfx.h>
#include <mgfx/mgfx_context.h>
#include <mgfx/mgfx_window.h>
#include <mgfx/mgfx_canvas.h>

void runMGFX() {
    mgfx::Config config;
    config.title = "MGFX App";
    config.width = 800;
    config.height = 600;

    auto ctx = mgfx::Context::Create(config);
    if (!ctx) return;
    auto* win = ctx->windows()[0];

    win->setSkiaRenderCallback([win](SkCanvas* skCanvas) {
        const float scale = win->effectiveScale();
        const float width = static_cast<float>(win->width());
        const float height = static_cast<float>(win->height());

        mgfx::Canvas2D canvas(skCanvas);
        canvas.scale(scale, scale);  // draw in logical coordinates
        canvas.setFillStyle("#2196F3");
        canvas.fillRect(50, 50, width - 100, height - 100);

        canvas.setFillStyle("white");
        canvas.setFont("24px sans-serif");
        canvas.fillText("Hello from MGFX!", 100, 100);
    });

    ctx->run();
}
```

## Plugin Mode (Embedding in a Host App)

The macOS slice can be linked into several audio plugins loaded by the same
host. Each binary registers its own MGFX and SDL Cocoa classes at runtime.
No plugin-specific prefix or separate framework build is needed. Rebuild
plugins that still link an older archive to pick up this change.

Create a context for each editor on the main thread and pass its host view.
Let AppKit dispatch input normally. Each editor's UI timer can poll in any
order, even when multiple instances share a plugin binary.

```cpp
#include <mgfx/mgfx.h>

mgfx::Config config;
config.title = "Plugin UI";
config.width = 600;
config.height = 400;
config.nativeView = (__bridge void*)parentNSView;

auto ctx = mgfx::Context::Create(config);
if (!ctx || !ctx->windowCount()) return;
ctx->start();

// On each host UI timer tick while the editor is open
ctx->pollEvents();

// On close, cancel the timer before releasing the editor and its parent view.
ctx->stop();
ctx.reset();
```

Close the editor and finish pending callbacks before releasing the plugin.
The runtime keeps registered classes for the life of the process. Their method
implementations live in the plugin binary, which must remain loaded while any
of its objects can receive messages.

## Troubleshooting

### "Unknown type name 'sk_sp'"
You're including a header that returns Skia types but haven't added Skia headers to your search paths. See [Using Skia Types](#using-skia-types).

### "Undefined symbols for architecture arm64"
You're likely missing a required system framework. See [Required System Frameworks](#required-system-frameworks). Common missing ones: `Metal`, `QuartzCore`, `IOSurface`.

### "webgpu/webgpu.h not found"
Verify that the XCFramework is added to your target. The include search
path must contain the selected slice's `Headers` directory so both
`webgpu/webgpu.h` and `dawn/dawn_version.h` resolve.
