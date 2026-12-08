#include "mgfx_graphite.h"
#include "mgfx_log.h"

#ifdef SK_GRAPHITE

#include "include/core/SkCanvas.h"
#include "include/core/SkColorSpace.h"
#include "include/core/SkSurface.h"
#include "include/gpu/graphite/BackendTexture.h"
#include "include/gpu/graphite/Context.h"
#include "include/gpu/graphite/ContextOptions.h"
#include "include/gpu/graphite/GraphiteTypes.h"
#include "include/gpu/graphite/Recorder.h"
#include "include/gpu/graphite/Recording.h"
#include "include/gpu/graphite/Surface.h"
#include "include/gpu/graphite/dawn/DawnBackendContext.h"
#include "include/gpu/graphite/dawn/DawnGraphiteTypes.h"

#include <cassert>

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif

namespace mgfx {

// =============================================================================
// GraphiteRecorder Implementation
// =============================================================================

struct GraphiteRecorder::Impl {
    skgpu::graphite::Context* graphiteContext = nullptr;
    std::unique_ptr<skgpu::graphite::Recorder> recorder;
};

GraphiteRecorder::GraphiteRecorder(skgpu::graphite::Context* ctx)
    : impl_(std::make_unique<Impl>()) {
    impl_->graphiteContext = ctx;
    impl_->recorder = ctx->makeRecorder();
}

GraphiteRecorder::~GraphiteRecorder() = default;

GraphiteRecorder::GraphiteRecorder(GraphiteRecorder&&) noexcept = default;
GraphiteRecorder& GraphiteRecorder::operator=(GraphiteRecorder&&) noexcept = default;

skgpu::graphite::Recorder* GraphiteRecorder::recorder() const {
    return impl_->recorder.get();
}

std::unique_ptr<SkSurface> GraphiteRecorder::makeSwapchainSurface(
    WGPUTexture swapchainTexture,
    int width, int height,
    WGPUTextureFormat format) {

    if (!swapchainTexture || width <= 0 || height <= 0) {
        return nullptr;
    }

    // Create BackendTexture from the swapchain texture using the factory function
    // This queries texture info directly from the WGPUTexture
    skgpu::graphite::BackendTexture backendTexture =
        skgpu::graphite::BackendTextures::MakeDawn(swapchainTexture);

    if (!backendTexture.isValid()) {
        log::error("MGFX Graphite: BackendTexture creation failed");
        return nullptr;
    }

    // Map WebGPU format to Skia color type
    SkColorType colorType;
    switch (format) {
        case WGPUTextureFormat_BGRA8Unorm:
            colorType = kBGRA_8888_SkColorType;
            break;
        case WGPUTextureFormat_RGBA8Unorm:
            colorType = kRGBA_8888_SkColorType;
            break;
        default:
            colorType = kBGRA_8888_SkColorType;
            break;
    }

    // Create SkSurface wrapping the swapchain texture
    sk_sp<SkSurface> surface = SkSurfaces::WrapBackendTexture(
        impl_->recorder.get(),
        backendTexture,
        colorType,
        SkColorSpace::MakeSRGB(),
        nullptr  // SkSurfaceProps
    );

    if (!surface) {
        log::error("MGFX Graphite: SkSurfaces::WrapBackendTexture failed");
        return nullptr;
    }

    // Release ownership to caller
    return std::unique_ptr<SkSurface>(surface.release());
}

void GraphiteRecorder::snapAndSubmit(bool syncToCpu) {
    if (!impl_->recorder || !impl_->graphiteContext) {
        return;
    }

    // Snap the recording from the recorder
    std::unique_ptr<skgpu::graphite::Recording> recording = impl_->recorder->snap();
    if (!recording) {
        return;
    }

#ifdef __EMSCRIPTEN__
    // The browser never lets the main thread wait on the GPU, and it doesn't
    // need to: WebGPU runs submitted command buffers in order, so later passes
    // on the same queue (ImGui, post-processing) already see Skia's output.
    syncToCpu = false;
#endif

    // Submit to the Graphite context
    // Use SyncToCpu::kYes when there are subsequent render passes (like ImGui)
    // to ensure Skia work completes before they begin
    skgpu::graphite::InsertRecordingInfo insertInfo;
    insertInfo.fRecording = recording.get();
    impl_->graphiteContext->insertRecording(insertInfo);
    impl_->graphiteContext->submit(syncToCpu ? skgpu::graphite::SyncToCpu::kYes
                                             : skgpu::graphite::SyncToCpu::kNo);
}

// =============================================================================
// GraphiteContext Implementation
// =============================================================================

#ifdef __EMSCRIPTEN__
namespace {

// Graphite cannot wait for the GPU on the web, and its context must not be
// destroyed with submitted work outstanding. A context that is let go of is
// kept until the browser has reported that work as finished.
void retireContext(void* arg) {
    auto* context = static_cast<skgpu::graphite::Context*>(arg);
    context->checkAsyncWorkCompletion();
    if (context->hasUnfinishedGpuWork()) {
        emscripten_async_call(retireContext, context, 16);
        return;
    }
    delete context;
}

} // anonymous namespace
#endif

struct GraphiteContext::Impl {
    std::unique_ptr<skgpu::graphite::Context> context;

#ifdef __EMSCRIPTEN__
    ~Impl() {
        if (context) {
            retireContext(context.release());
        }
    }
#endif
};

std::unique_ptr<GraphiteContext> GraphiteContext::Create(
    WGPUInstance instance,
    WGPUDevice device,
    WGPUQueue queue) {

    if (!instance || !device || !queue) {
        return nullptr;
    }

    // Set up the Dawn backend context
    skgpu::graphite::DawnBackendContext backendContext;
    backendContext.fInstance = wgpu::Instance(instance);
    backendContext.fDevice = wgpu::Device(device);
    backendContext.fQueue = wgpu::Queue(queue);

    // Create Graphite context with default options
    skgpu::graphite::ContextOptions options;

    std::unique_ptr<skgpu::graphite::Context> graphiteCtx =
        skgpu::graphite::ContextFactory::MakeDawn(backendContext, options);

    if (!graphiteCtx) {
        return nullptr;
    }

    return std::unique_ptr<GraphiteContext>(
        new GraphiteContext(std::move(graphiteCtx))
    );
}

GraphiteContext::GraphiteContext(std::unique_ptr<skgpu::graphite::Context> ctx)
    : impl_(std::make_unique<Impl>()) {
    impl_->context = std::move(ctx);
}

GraphiteContext::~GraphiteContext() = default;

GraphiteContext::GraphiteContext(GraphiteContext&&) noexcept = default;
GraphiteContext& GraphiteContext::operator=(GraphiteContext&&) noexcept = default;

std::unique_ptr<GraphiteRecorder> GraphiteContext::makeRecorder() {
    if (!impl_->context) {
        return nullptr;
    }
    return std::unique_ptr<GraphiteRecorder>(
        new GraphiteRecorder(impl_->context.get())
    );
}

void GraphiteContext::submit(std::unique_ptr<skgpu::graphite::Recording> recording) {
    if (!impl_->context || !recording) {
        return;
    }

    skgpu::graphite::InsertRecordingInfo insertInfo;
    insertInfo.fRecording = recording.get();
    impl_->context->insertRecording(insertInfo);
    impl_->context->submit(skgpu::graphite::SyncToCpu::kNo);
}

bool GraphiteContext::hasUnfinishedGpuWork() const {
    if (!impl_->context) {
        return false;
    }
    return impl_->context->hasUnfinishedGpuWork();
}

skgpu::graphite::Context* GraphiteContext::context() const {
    return impl_->context.get();
}

} // namespace mgfx

#endif // SK_GRAPHITE
