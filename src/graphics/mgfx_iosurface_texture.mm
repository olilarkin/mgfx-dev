#include "mgfx_iosurface_texture.h"

#ifdef __APPLE__

#include "mgfx_log.h"

#ifdef MGFX_HAS_GRAPHITE
#include "mgfx_graphite.h"

#include "include/core/SkColorSpace.h"
#include "include/core/SkImage.h"
#include "include/gpu/graphite/BackendTexture.h"
#include "include/gpu/graphite/Image.h"
#include "include/gpu/graphite/Recorder.h"
#include "include/gpu/graphite/dawn/DawnGraphiteTypes.h"
#endif

#import <CoreVideo/CoreVideo.h>
#include <TargetConditionals.h>
#if TARGET_OS_IPHONE
#import <IOSurface/IOSurfaceRef.h>  // iOS has no IOSurface.h umbrella header
#else
#import <IOSurface/IOSurface.h>
#endif

namespace mgfx {

struct IOSurfaceTexture::Impl {
    CVPixelBufferRef pixelBuffer = nullptr;  // owns one CF retain
    IOSurfaceRef ioSurface = nullptr;        // borrowed from pixelBuffer
};

std::unique_ptr<IOSurfaceTexture> IOSurfaceTexture::Create(WGPUDevice device,
                                                           int width, int height) {
    if (!device || width <= 0 || height <= 0) {
        return nullptr;
    }
    auto tex = std::unique_ptr<IOSurfaceTexture>(new IOSurfaceTexture(device, width, height));
    if (!tex->createResources()) {
        return nullptr;
    }
    return tex;
}

IOSurfaceTexture::IOSurfaceTexture(WGPUDevice device, int width, int height)
    : device_(device), width_(width), height_(height), impl_(std::make_unique<Impl>()) {}

IOSurfaceTexture::~IOSurfaceTexture() {
    if (accessActive_) {
        endAccess();
    }
    releaseResources();
}

bool IOSurfaceTexture::createResources() {
    NSDictionary* attrs = @{
        (id)kCVPixelBufferIOSurfacePropertiesKey: @{},
        (id)kCVPixelBufferMetalCompatibilityKey: @YES,
    };
    CVReturn rc = CVPixelBufferCreate(kCFAllocatorDefault,
                                      (size_t)width_, (size_t)height_,
                                      kCVPixelFormatType_32BGRA,
                                      (__bridge CFDictionaryRef)attrs,
                                      &impl_->pixelBuffer);
    if (rc != kCVReturnSuccess || !impl_->pixelBuffer) {
        log::error("IOSurfaceTexture: CVPixelBufferCreate failed ({})", (int)rc);
        return false;
    }
    impl_->ioSurface = CVPixelBufferGetIOSurface(impl_->pixelBuffer);
    if (!impl_->ioSurface) {
        log::error("IOSurfaceTexture: CVPixelBuffer has no IOSurface backing");
        CFRelease(impl_->pixelBuffer);
        impl_->pixelBuffer = nullptr;
        return false;
    }

    WGPUSharedTextureMemoryIOSurfaceDescriptor iosurfaceDesc = {};
    iosurfaceDesc.chain.sType = WGPUSType_SharedTextureMemoryIOSurfaceDescriptor;
    iosurfaceDesc.ioSurface = impl_->ioSurface;
    iosurfaceDesc.allowStorageBinding = false;

    WGPUSharedTextureMemoryDescriptor stmDesc = {};
    stmDesc.nextInChain = (WGPUChainedStruct*)&iosurfaceDesc;

    stm_ = wgpuDeviceImportSharedTextureMemory(device_, &stmDesc);
    if (!stm_) {
        log::error("IOSurfaceTexture: wgpuDeviceImportSharedTextureMemory failed "
                   "(device probably wasn't created with "
                   "WGPUFeatureName_SharedTextureMemoryIOSurface)");
        CFRelease(impl_->pixelBuffer);
        impl_->pixelBuffer = nullptr;
        impl_->ioSurface = nullptr;
        return false;
    }

    WGPUTextureDescriptor texDesc = {};
    texDesc.usage = WGPUTextureUsage_TextureBinding;
    texDesc.dimension = WGPUTextureDimension_2D;
    texDesc.size = { (uint32_t)width_, (uint32_t)height_, 1 };
    texDesc.format = WGPUTextureFormat_BGRA8Unorm;
    texDesc.mipLevelCount = 1;
    texDesc.sampleCount = 1;

    wgpuTexture_ = wgpuSharedTextureMemoryCreateTexture(stm_, &texDesc);
    if (!wgpuTexture_) {
        log::error("IOSurfaceTexture: wgpuSharedTextureMemoryCreateTexture failed");
        wgpuSharedTextureMemoryRelease(stm_);
        stm_ = nullptr;
        CFRelease(impl_->pixelBuffer);
        impl_->pixelBuffer = nullptr;
        impl_->ioSurface = nullptr;
        return false;
    }

    return true;
}

void IOSurfaceTexture::releaseResources() {
    if (wgpuTexture_) { wgpuTextureRelease(wgpuTexture_); wgpuTexture_ = nullptr; }
    if (stm_) { wgpuSharedTextureMemoryRelease(stm_); stm_ = nullptr; }
    impl_->ioSurface = nullptr;  // borrowed
    if (impl_->pixelBuffer) { CFRelease(impl_->pixelBuffer); impl_->pixelBuffer = nullptr; }
}

bool IOSurfaceTexture::resize(int newWidth, int newHeight) {
    if (newWidth == width_ && newHeight == height_) return true;
    if (newWidth <= 0 || newHeight <= 0) return false;
    if (accessActive_) endAccess();
    releaseResources();
    width_ = newWidth;
    height_ = newHeight;
    return createResources();
}

void* IOSurfaceTexture::cvPixelBuffer() const {
    return (void*)impl_->pixelBuffer;
}

void* IOSurfaceTexture::ioSurface() const {
    return (void*)impl_->ioSurface;
}

bool IOSurfaceTexture::beginAccess() {
    if (accessActive_) return true;
    if (!stm_ || !wgpuTexture_) return false;

    WGPUSharedTextureMemoryBeginAccessDescriptor beginDesc = {};
    beginDesc.initialized = true;
    beginDesc.fenceCount = 0;
    beginDesc.fences = nullptr;
    beginDesc.signaledValues = nullptr;
    if (wgpuSharedTextureMemoryBeginAccess(stm_, wgpuTexture_, &beginDesc) != WGPUStatus_Success) {
        return false;
    }
    accessActive_ = true;
    return true;
}

void IOSurfaceTexture::endAccess() {
    if (!accessActive_) return;
    WGPUSharedTextureMemoryEndAccessState endState = {};
    wgpuSharedTextureMemoryEndAccess(stm_, wgpuTexture_, &endState);
    wgpuSharedTextureMemoryEndAccessStateFreeMembers(endState);
    accessActive_ = false;
}

#ifdef MGFX_HAS_GRAPHITE

sk_sp<SkImage> IOSurfaceTexture::makeImage(skgpu::graphite::Recorder* recorder) {
    if (!recorder || !wgpuTexture_) return nullptr;
    skgpu::graphite::BackendTexture bt =
        skgpu::graphite::BackendTextures::MakeDawn(wgpuTexture_);
    if (!bt.isValid()) {
        log::error("IOSurfaceTexture: BackendTextures::MakeDawn failed");
        return nullptr;
    }
    return SkImages::WrapTexture(recorder, bt,
                                 kBGRA_8888_SkColorType,
                                 kPremul_SkAlphaType,
                                 SkColorSpace::MakeSRGB());
}

sk_sp<SkImage> IOSurfaceTexture::makeImage(GraphiteRecorder* recorder) {
    if (!recorder) return nullptr;
    return makeImage(recorder->recorder());
}

#endif  // MGFX_HAS_GRAPHITE

}  // namespace mgfx

#endif  // __APPLE__
