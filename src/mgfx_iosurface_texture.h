#pragma once

// Apple-only. Bridges a third-party Metal renderer's output into MGFX/Skia
// via an IOSurface that's wrapped on both sides without copies:
//
//   - Metal side: a CVPixelBuffer (which is IOSurface-backed) that the
//     external renderer writes into, either directly or by
//     creating its own MTLTexture from `ioSurface()` via
//     `[device newTextureWithDescriptor:desc iosurface:plane:0]`.
//
//   - WGPU side: a WGPUTexture obtained through
//     wgpuDeviceImportSharedTextureMemory + wgpuSharedTextureMemoryCreateTexture,
//     which Skia/Graphite can sample as an SkImage and composite into the
//     window's swap chain.
//
// Per-frame contract:
//   1. The external renderer writes into pixelBuffer() / its MTLTexture view
//      of ioSurface().
//   2. The caller blocks the CPU until that Metal work is committed
//      (e.g. [commandBuffer waitUntilCompleted]) — IOSurface itself does not
//      synchronize across GPU contexts.
//   3. Inside a SkiaRenderCallback the caller calls beginAccess(), draws
//      the result via makeImage(), and the SkiaRenderCallback returns.
//   4. After the window's snapAndSubmit (which submits the WGPU commands
//      that read this texture) the caller calls endAccess() — typically
//      from a Window::setRawWgpuRenderCallback handler, which fires after
//      Skia/Graphite's submit. (setPostRenderCallback is commandeered by
//      MGFX's --screenshot path, so it isn't reliable for this.)
//
// MGFX's Context opts the WGPU device into
// WGPUFeatureName_SharedTextureMemoryIOSurface and
// WGPUFeatureName_SharedFenceMTLSharedEvent on macOS automatically.
//
// Synchronization between the external Metal queue and Dawn's queue is the
// caller's responsibility (CPU sync is the simplest approach). A fence-based
// API using MTLSharedEvent could be layered on later by passing a signaled
// value into beginAccess()'s WGPUSharedTextureMemoryBeginAccessDescriptor.

#include "mgfx_types.h"
#include <memory>
#include <webgpu/webgpu.h>

#ifdef __APPLE__

#ifdef MGFX_HAS_GRAPHITE
class SkImage;
template <typename T> class sk_sp;

namespace skgpu::graphite {
class Recorder;
}
#endif

namespace mgfx {

class GraphiteRecorder;

class MGFX_API IOSurfaceTexture {
public:
    // Create an IOSurface-backed shared texture sized in pixels.
    // `device` must have been created with WGPUFeatureName_SharedTextureMemoryIOSurface
    // enabled (mgfx::Context does this automatically on macOS).
    // Returns nullptr on failure.
    static std::unique_ptr<IOSurfaceTexture> Create(WGPUDevice device,
                                                    int width, int height);

    ~IOSurfaceTexture();

    IOSurfaceTexture(const IOSurfaceTexture&) = delete;
    IOSurfaceTexture& operator=(const IOSurfaceTexture&) = delete;

    int width() const { return width_; }
    int height() const { return height_; }

    // Recreate at new dimensions. Any pending access window is ended first.
    bool resize(int newWidth, int newHeight);

    // Native handles. Cast in Obj-C++:
    //   CVPixelBufferRef cv = (CVPixelBufferRef)tex->cvPixelBuffer();
    //   IOSurfaceRef     io = (IOSurfaceRef)tex->ioSurface();
    void* cvPixelBuffer() const;
    void* ioSurface() const;

    // The WGPU texture view of the IOSurface. Always WGPUTextureFormat_BGRA8Unorm
    // because that's the only format the macOS IOSurface ↔ Dawn pipeline
    // supports here. The bytes already contain the gamma-encoded data the
    // external renderer wrote, so SkImage callers should treat this as sRGB.
    WGPUTexture wgpuTexture() const { return wgpuTexture_; }

    // Mark the WGPU texture as available for read. Caller MUST ensure the
    // external Metal renderer's writes are committed (CPU-blocking
    // wait-for-completion) before calling — IOSurface synchronisation is
    // not implicit. No-op if already in an access window.
    bool beginAccess();

    // Release WGPU's hold on the texture. Must run AFTER the WGPU command
    // buffer that reads the texture has been submitted (i.e. after
    // Skia/Graphite's snapAndSubmit). Pairs with beginAccess(); calling
    // endAccess() without a matching beginAccess() is a no-op.
    void endAccess();

#ifdef MGFX_HAS_GRAPHITE
    // Wraps the WGPU texture as an SkImage suitable for canvas->drawImage().
    // The image keeps a non-owning reference, valid until endAccess() runs.
    // Caller must beginAccess() before calling this.
    sk_sp<SkImage> makeImage(skgpu::graphite::Recorder* recorder);
    sk_sp<SkImage> makeImage(GraphiteRecorder* recorder);
#endif

private:
    IOSurfaceTexture(WGPUDevice device, int width, int height);
    bool createResources();
    void releaseResources();

    WGPUDevice device_ = nullptr;
    int width_ = 0;
    int height_ = 0;

    // Pimpl holds the Obj-C / CoreFoundation refs (CVPixelBuffer + IOSurface)
    // so this header stays plain C++.
    struct Impl;
    std::unique_ptr<Impl> impl_;

    WGPUSharedTextureMemory stm_ = nullptr;
    WGPUTexture wgpuTexture_ = nullptr;
    bool accessActive_ = false;
};

}  // namespace mgfx

#endif  // __APPLE__
