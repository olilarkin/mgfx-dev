// Skia Graphite (WebGPU/Dawn) Backend Implementation
//
// This provides Skia GPU rendering via Graphite/Dawn for native platforms.
// WebAssembly uses the Ganesh backend instead.

#include "mgfx_skia_graphite.h"
#include "mgfx_log.h"

#ifdef MGFX_HAS_GRAPHITE

#include "mgfx.h"
#include <SDL3/SDL.h>
#include <include/core/SkCanvas.h>
#include <include/core/SkSurface.h>

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif

namespace mgfx {

GraphiteBackend::GraphiteBackend(Context& context, Window* window)
    : context_(context)
    , window_(window) {
}

GraphiteBackend::~GraphiteBackend() {
    recorder_.reset();
}

std::unique_ptr<GraphiteBackend> GraphiteBackend::Create(Context& context, Window* window) {
    auto backend = std::unique_ptr<GraphiteBackend>(new GraphiteBackend(context, window));
    if (!backend->initialize()) {
        return nullptr;
    }
    return backend;
}

bool GraphiteBackend::initialize() {
    // Get the shared Graphite context from MGFX Context
    GraphiteContext* graphiteCtx = context_.graphiteContext();
    if (!graphiteCtx) {
        log::error("MGFX Graphite: No GraphiteContext available");
        return false;
    }

    // Create a recorder for this window
    recorder_ = graphiteCtx->makeRecorder();
    if (!recorder_) {
        log::error("MGFX Graphite: Failed to create GraphiteRecorder");
        return false;
    }

    // Get initial dimensions
    SDL_Window* sdlWindow = window_->sdlWindow();
    if (sdlWindow) {
        SDL_GetWindowSizeInPixels(sdlWindow, &surfaceWidth_, &surfaceHeight_);
    }

    log::info("MGFX Graphite: Initialized with {}x{} surface", surfaceWidth_, surfaceHeight_);
    return true;
}

GraphiteContext* GraphiteBackend::graphiteContext() const {
    return context_.graphiteContext();
}

void GraphiteBackend::handleResize(int width, int height) {
    surfaceWidth_ = width;
    surfaceHeight_ = height;
}

void GraphiteBackend::renderFrame(const SkiaRenderCallback& callback) {
    if (!recorder_ || !callback) return;

    SDL_Window* sdlWindow = window_->sdlWindow();
    if (!sdlWindow) return;

    // Get the WebGPU surface from the window
    WGPUSurface surface = window_->surface();
    if (!surface) return;

    // Get current texture from swapchain
    WGPUSurfaceTexture surfaceTexture;
    wgpuSurfaceGetCurrentTexture(surface, &surfaceTexture);

    // Handle non-success statuses
    if (surfaceTexture.status == WGPUSurfaceGetCurrentTextureStatus_Timeout) {
        return;
    }
    if (surfaceTexture.status == WGPUSurfaceGetCurrentTextureStatus_Outdated ||
        surfaceTexture.status == WGPUSurfaceGetCurrentTextureStatus_Lost) {
        // Surface needs reconfiguration - let window handle it
        window_->handleResize();
        return;
    }
    if (surfaceTexture.status != WGPUSurfaceGetCurrentTextureStatus_SuccessOptimal &&
        surfaceTexture.status != WGPUSurfaceGetCurrentTextureStatus_SuccessSuboptimal) {
        return;
    }
    if (!surfaceTexture.texture) {
        return;
    }

    // Query actual texture dimensions
    uint32_t textureWidth = wgpuTextureGetWidth(surfaceTexture.texture);
    uint32_t textureHeight = wgpuTextureGetHeight(surfaceTexture.texture);

    // Skip rendering if minimized (zero size)
    if (textureWidth == 0 || textureHeight == 0) {
        wgpuTextureRelease(surfaceTexture.texture);
        return;
    }

    // Update stored dimensions
    surfaceWidth_ = static_cast<int>(textureWidth);
    surfaceHeight_ = static_cast<int>(textureHeight);

    // Create SkSurface wrapping the swapchain texture
    std::unique_ptr<SkSurface> skSurface = recorder_->makeSwapchainSurface(
        surfaceTexture.texture,
        surfaceWidth_, surfaceHeight_,
        window_->surfaceFormat()
    );

    if (skSurface) {
        // Call user's Skia render callback
        SkCanvas* canvas = skSurface->getCanvas();
        canvas->clear(SK_ColorBLACK);
        callback(canvas);
    }

    // Snap and submit the recording to the GPU
    recorder_->snapAndSubmit();

    // Destroy the surface
    skSurface.reset();

    // Present
#ifndef __EMSCRIPTEN__
    wgpuSurfacePresent(surface);
#endif

    wgpuTextureRelease(surfaceTexture.texture);
}

} // namespace mgfx

#endif // MGFX_HAS_GRAPHITE
