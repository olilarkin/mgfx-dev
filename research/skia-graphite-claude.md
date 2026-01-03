# Rendering with Skia Graphite and WebGPU via Dawn in C++

Skia's **Graphite API** is the next-generation GPU backend replacing Ganesh, and when combined with **Dawn** (Google's WebGPU implementation), it provides a powerful cross-platform rendering solution. Chrome has already shipped Graphite on Apple Silicon Macs with **~15% performance improvements** in graphics benchmarks. This guide covers complete initialization, the rendering workflow, and cross-platform configuration for C++ implementations.

## Core architecture and key components

Graphite introduces a fundamentally different architecture from Ganesh, built around **command recording and deferred submission**. The API centers on three primary classes in the `skgpu::graphite` namespace:

| Class | Purpose |
|-------|---------|
| **Context** | Main GPU context managing resources and work submission |
| **Recorder** | Records draw commands (multiple can exist per Context) |
| **Recording** | Captured draw operations ready for GPU submission |
| **DawnBackendContext** | Dawn-specific configuration (device, queue, instance) |

The key conceptual shift is that Graphite separates command recording from execution. Multiple **Recorders** can operate on different threads, capturing draw commands independently. These recordings are then snapped, inserted into the Context, and submitted to the GPU in a controlled sequence.

### Essential header files

```cpp
// Core Graphite headers
#include "include/gpu/graphite/Context.h"
#include "include/gpu/graphite/ContextOptions.h"
#include "include/gpu/graphite/Recorder.h"
#include "include/gpu/graphite/Recording.h"
#include "include/gpu/graphite/Surface.h"
#include "include/gpu/graphite/BackendTexture.h"

// Dawn/WebGPU-specific headers
#include "include/gpu/graphite/dawn/DawnTypes.h"
#include "include/gpu/graphite/dawn/DawnUtils.h"
#include "dawn/dawn_proc.h"
#include "dawn/native/DawnNative.h"
```

**Note**: As of Milestone 135, Dawn headers are being renamed—`DawnTypes.h` becomes `DawnGraphiteTypes.h` and `DawnUtils.h` content moves to `DawnBackendContext.h`.

## Complete Dawn backend initialization

The initialization process involves setting up Dawn's procedure table, creating a WebGPU device, and constructing the Graphite Context. Here's a production-ready example adapted from Skia's `GraphiteDawnTestContext`:

```cpp
#include "include/gpu/graphite/Context.h"
#include "include/gpu/graphite/ContextOptions.h"
#include "include/gpu/graphite/dawn/DawnTypes.h"
#include "include/gpu/graphite/dawn/DawnUtils.h"
#include "dawn/dawn_proc.h"
#include "dawn/native/DawnNative.h"

std::unique_ptr<skgpu::graphite::Context> CreateGraphiteDawnContext() {
    // Step 1: Initialize Dawn procedure table (critical!)
    DawnProcTable backendProcs = dawn::native::GetProcs();
    dawnProcSetProcs(&backendProcs);

    // Step 2: Create Dawn instance and enumerate adapters
    auto instance = std::make_unique<dawn::native::Instance>();
    std::vector<dawn::native::Adapter> adapters = instance->EnumerateAdapters();

    // Step 3: Select appropriate adapter based on backend type
    dawn::native::Adapter selectedAdapter;
    for (const auto& adapter : adapters) {
        wgpu::AdapterProperties props;
        adapter.GetProperties(&props);
        
        // Skip null/undefined backends, prefer discrete GPU
        if (props.backendType != wgpu::BackendType::Null &&
            props.backendType != wgpu::BackendType::Undefined) {
            selectedAdapter = adapter;
            // Prefer discrete GPUs over integrated
            if (props.adapterType == wgpu::AdapterType::DiscreteGPU) break;
        }
    }

    // Step 4: Configure device features for optimal Graphite performance
    wgpu::Adapter adapter = selectedAdapter.Get();
    std::vector<wgpu::FeatureName> features;
    
    auto enableIfSupported = [&](wgpu::FeatureName feature) {
        if (adapter.HasFeature(feature)) features.push_back(feature);
    };
    
    enableIfSupported(wgpu::FeatureName::MSAARenderToSingleSampled);
    enableIfSupported(wgpu::FeatureName::TransientAttachments);
    enableIfSupported(wgpu::FeatureName::Norm16TextureFormats);
    enableIfSupported(wgpu::FeatureName::DualSourceBlending);
    enableIfSupported(wgpu::FeatureName::FramebufferFetch);
    enableIfSupported(wgpu::FeatureName::BufferMapExtendedUsages);

    // Step 5: Create device descriptor with toggles
    wgpu::DeviceDescriptor deviceDesc;
    deviceDesc.requiredFeatureCount = features.size();
    deviceDesc.requiredFeatures = features.data();

    wgpu::DawnTogglesDescriptor togglesDesc;
    static constexpr const char* kEnabledToggles[] = {
        "allow_unsafe_apis",                    // Required for dual-source blending
        "use_user_defined_labels_in_backend",   // Debug labels
    };
    togglesDesc.enabledToggleCount = std::size(kEnabledToggles);
    togglesDesc.enabledToggles = kEnabledToggles;
    deviceDesc.nextInChain = &togglesDesc;

    // Step 6: Create the WebGPU device
    wgpu::Device device = wgpu::Device::Acquire(
        selectedAdapter.CreateDevice(&deviceDesc));

    // Step 7: Set error callbacks for debugging
    device.SetUncapturedErrorCallback(
        [](WGPUErrorType type, const char* message, void*) {
            fprintf(stderr, "Dawn error (%d): %s\n", type, message);
        }, nullptr);

    device.SetDeviceLostCallback(
        [](WGPUDeviceLostReason reason, const char* message, void*) {
            if (reason != WGPUDeviceLostReason_Destroyed) {
                fprintf(stderr, "Device lost: %s\n", message);
            }
        }, nullptr);

    // Step 8: Configure DawnBackendContext
    skgpu::graphite::DawnBackendContext backendContext;
    backendContext.fInstance = wgpu::Instance(instance->Get());
    backendContext.fDevice = device;
    backendContext.fQueue = device.GetQueue();

    // Step 9: Create Graphite Context with options
    skgpu::graphite::ContextOptions options;
    options.fGpuBudgetInBytes = 512 * (1 << 20);  // 512MB GPU budget
    options.fInternalMultisampleCount = 4;        // MSAA sample count

    return skgpu::graphite::ContextFactory::MakeDawn(backendContext, options);
}
```

## The three-step rendering workflow

Graphite uses a distinctive **snap-insert-submit** workflow that enables multi-threaded rendering. Understanding this pattern is essential for optimal performance:

```cpp
void RenderFrame(skgpu::graphite::Context* context, int width, int height) {
    // 1. Create a Recorder from the Context
    std::unique_ptr<skgpu::graphite::Recorder> recorder = context->makeRecorder();

    // 2. Create a Surface for drawing
    SkImageInfo imageInfo = SkImageInfo::MakeN32Premul(width, height);
    sk_sp<SkSurface> surface = SkSurfaces::RenderTarget(recorder.get(), imageInfo);

    // 3. Get canvas and perform drawing operations
    SkCanvas* canvas = surface->getCanvas();
    canvas->clear(SK_ColorWHITE);
    
    SkPaint paint;
    paint.setColor(SK_ColorBLUE);
    paint.setAntiAlias(true);
    canvas->drawCircle(width/2.f, height/2.f, 100.f, paint);

    // 4. Snap the recording - creates pipelines, uploads data
    std::unique_ptr<skgpu::graphite::Recording> recording = recorder->snap();

    // 5. Insert recording into context - converts to backend commands
    skgpu::graphite::InsertRecordingInfo insertInfo;
    insertInfo.fRecording = recording.get();
    context->insertRecording(insertInfo);

    // 6. Submit to GPU
    context->submit(skgpu::graphite::SyncToCpu::kNo);
}
```

### What happens at each step

The workflow division is intentional for performance optimization:

- **`snap()`** performs the heavy lifting: creating GPU pipelines, allocating buffers and textures, uploading data. This step can run on **worker threads** in parallel because it doesn't touch backend command buffers.

- **`insertRecording()`** is designed to be cheap—it converts Graphite's backend-agnostic command buffer to platform-specific commands (VkCommandBuffer, MTLCommandBuffer, etc.) and must be **serialized on the main thread** to establish proper barrier ordering.

- **`submit()`** sends all inserted recordings to the GPU queue, equivalent to `vkQueueSubmit` or similar.

## Rendering to a swapchain texture

For real-time applications, you'll render to swapchain textures obtained from Dawn:

```cpp
void RenderToSwapchain(skgpu::graphite::Context* context,
                       skgpu::graphite::Recorder* recorder,
                       wgpu::TextureView swapchainView,
                       int width, int height) {
    // Create TextureInfo matching swapchain format
    skgpu::graphite::DawnTextureInfo dawnTextureInfo;
    dawnTextureInfo.fFormat = wgpu::TextureFormat::BGRA8Unorm;
    dawnTextureInfo.fUsage = wgpu::TextureUsage::RenderAttachment;
    dawnTextureInfo.fSampleCount = 1;
    
    skgpu::graphite::TextureInfo textureInfo(dawnTextureInfo);

    // Wrap the swapchain texture as a BackendTexture
    skgpu::graphite::BackendTexture backendTexture(
        swapchainView.GetTexture().Get(),
        width, height,
        textureInfo);

    // Create surface from backend texture
    sk_sp<SkSurface> surface = SkSurfaces::WrapBackendTexture(
        recorder,
        backendTexture,
        kTopLeft_GrSurfaceOrigin,
        SkColorSpace::MakeSRGB(),
        nullptr);  // SkSurfaceProps

    // Draw to canvas
    SkCanvas* canvas = surface->getCanvas();
    // ... drawing code ...

    // Snap and submit
    auto recording = recorder->snap();
    skgpu::graphite::InsertRecordingInfo info;
    info.fRecording = recording.get();
    context->insertRecording(info);
    context->submit(skgpu::graphite::SyncToCpu::kNo);
}
```

## Build configuration with GN

Skia uses the GN build system. Here are the essential flags for Graphite with Dawn:

```python
# Core Graphite and Dawn flags
skia_enable_graphite = true
skia_use_dawn = true

# Optional: Enable specific backends Dawn will use
skia_use_vulkan = true      # Linux, Android, Windows
skia_use_metal = true       # macOS, iOS

# Production build settings
is_official_build = true
is_debug = false

# Optional performance flags
skia_enable_sksl = true
skia_enable_skshaper = true
```

**Build commands:**
```bash
# Generate build files
bin/gn gen out/graphite-dawn --args='
  skia_enable_graphite=true
  skia_use_dawn=true
  is_official_build=true
'

# Build
ninja -C out/graphite-dawn
```

### Using vcpkg for easier integration

For CMake-based projects, vcpkg provides Skia with Graphite support:

```cmake
# vcpkg.json manifest
{
  "dependencies": [
    { "name": "skia", "features": ["graphite", "dawn", "vulkan"] }
  ]
}
```

```cmake
# CMakeLists.txt
find_package(unofficial-skia CONFIG REQUIRED)
target_link_libraries(myapp PRIVATE unofficial::skia::skia)
```

## Cross-platform backend selection

Dawn abstracts multiple GPU APIs, and Graphite will use the appropriate one based on platform:

| Platform | Primary Backend | Notes |
|----------|----------------|-------|
| macOS | Metal | Stable, shipped in Chrome |
| iOS | Metal | Set `framebufferOnly=FALSE`; disable Metal Validation on simulator |
| Windows | D3D12 or D3D11 | D3D11 more tested; D3D12 functional |
| Linux | Vulkan | Requires Vulkan 1.1+ |
| Android | Vulkan | API Level 26+, Vulkan 1.1 devices |
| Web | Native WebGPU | Requires Emscripten build with WGSL shaders |

To select a specific backend programmatically:

```cpp
wgpu::BackendType preferredBackend = wgpu::BackendType::Undefined;

#if defined(__APPLE__)
    preferredBackend = wgpu::BackendType::Metal;
#elif defined(_WIN32)
    preferredBackend = wgpu::BackendType::D3D12;  // Or D3D11 for wider compatibility
#elif defined(__linux__) || defined(__ANDROID__)
    preferredBackend = wgpu::BackendType::Vulkan;
#endif

// Filter adapters by preferred backend
for (const auto& adapter : adapters) {
    wgpu::AdapterProperties props;
    adapter.GetProperties(&props);
    if (props.backendType == preferredBackend) {
        selectedAdapter = adapter;
        break;
    }
}
```

## Critical considerations for production use

### Memory management differences

Graphite handles GPU memory differently than Ganesh. **SkSurfaces and SkImages no longer count against Skia's internal GPU budget**—the client is responsible for caching. The default budget is **256MB**, but large surfaces (e.g., 8K × 8K) can cause texture thrashing:

```cpp
skgpu::graphite::ContextOptions options;
options.fGpuBudgetInBytes = 512 * (1 << 20);  // Increase to 512MB for large surfaces
```

### SkImage handling requires explicit conversion

Graphite requires GPU-backed SkImages. CPU-backed images must be converted:

```cpp
// Convert CPU image to GPU-backed image for Graphite
sk_sp<SkImage> gpuImage = SkImages::TextureFromImage(recorder, cpuImage);
```

You can also set a callback to catch non-Graphite images:

```cpp
skgpu::graphite::RecorderOptions recorderOpts;
recorderOpts.fClientImageProvider = [](SkImage* img, SkImage::RequiredProperties props) {
    // Convert or return nullptr
};
```

### Current API limitations

As of late 2025, two SkCanvas APIs are not yet ported to Graphite:
- `drawMesh()` 
- `drawImageLattice()`

These are targeted for completion in 2025 but may require workarounds in the meantime.

## Reference implementations and resources

The best source code references within Skia itself:

- **`tools/graphite/dawn/GraphiteDawnTestContext.cpp`** — Complete initialization example
- **`tools/window/GraphiteDawnWindowContext.cpp`** — Window/swapchain integration
- **`src/gpu/graphite/dawn/`** — Dawn backend implementation

Third-party references include **React Native Skia** (Shopify), which implements Graphite experimentally with `SK_GRAPHITE=1`, and the **Learn WebGPU** documentation at eliemichel.github.io/LearnWebGPU for general Dawn/WebGPU C++ patterns.

## Conclusion

Skia Graphite with Dawn provides a modern, high-performance rendering path that Chrome has validated at scale. The key architectural concepts are the **separation of recording from submission** (enabling multi-threaded rendering) and **Dawn's role as a GPU abstraction layer** that handles Metal, Vulkan, D3D11/12, and WebGPU under a single API. For cross-platform C++ applications, this combination eliminates the need to maintain separate rendering backends while providing performance improvements of 15-50% over Ganesh on supported platforms. The main considerations are adjusting to Graphite's explicit SkImage handling, tuning the GPU memory budget for your use case, and being aware of the few remaining API gaps as the Skia team completes the Ganesh-to-Graphite transition.