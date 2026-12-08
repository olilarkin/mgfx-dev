// MGFX Frame Capture Implementation
//
// GPU-accelerated frame capture using WebGPU staging buffers.
// Extracted from examples/common/example_app.cpp to make it available
// as a core library API.

#include "mgfx_framecapture.h"
#include "mgfx_window.h"
#include "mgfx_context.h"
#include "mgfx_log.h"

#include <SDL3/SDL.h>

#ifdef MGFX_HAS_GRAPHITE
#include "include/core/SkBitmap.h"
#include "include/core/SkColorSpace.h"
#include "include/core/SkStream.h"
#include "include/encode/SkPngEncoder.h"
#include "include/encode/SkJpegEncoder.h"
#include <algorithm>
#include <filesystem>
#endif

namespace mgfx {

namespace {

// WebGPU requires 256-byte alignment for buffer copies
constexpr uint32_t kBytesPerRowAlignment = 256;

uint32_t alignedBytesPerRow(int width) {
    uint32_t bytesPerRow = static_cast<uint32_t>(width) * 4;  // RGBA/BGRA
    return (bytesPerRow + kBytesPerRowAlignment - 1) & ~(kBytesPerRowAlignment - 1);
}

#ifdef MGFX_HAS_GRAPHITE
bool hasExtension(const std::string& path, const char* ext) {
    if (path.length() < strlen(ext)) return false;
    std::string lower = path.substr(path.length() - strlen(ext));
    std::transform(lower.begin(), lower.end(), lower.begin(), ::tolower);
    return lower == ext;
}

bool savePixelsToFileInternal(const uint8_t* pixels, int width, int height,
                              size_t srcRowBytes, WGPUTextureFormat format,
                              const std::string& path, int quality,
                              const ScreenshotRegion& region = ScreenshotRegion{}) {
    SkColorType colorType;
    switch (format) {
        case WGPUTextureFormat_RGBA8Unorm:
        case WGPUTextureFormat_RGBA8UnormSrgb:
            colorType = kRGBA_8888_SkColorType;
            break;
        case WGPUTextureFormat_BGRA8Unorm:
        case WGPUTextureFormat_BGRA8UnormSrgb:
            colorType = kBGRA_8888_SkColorType;
            break;
        default:
            log::error("FrameCapture: Unsupported texture format {}", static_cast<int>(format));
            return false;
    }

    // Determine output dimensions (full image or region)
    int outX = 0, outY = 0, outW = width, outH = height;
    if (region.valid) {
        // Clamp region to image bounds
        outX = std::max(0, std::min(region.x, width));
        outY = std::max(0, std::min(region.y, height));
        outW = std::max(0, std::min(region.w, width - outX));
        outH = std::max(0, std::min(region.h, height - outY));

        if (outW <= 0 || outH <= 0) {
            log::error("FrameCapture: Region is outside image bounds");
            return false;
        }
    }

    SkImageInfo info = SkImageInfo::Make(outW, outH, colorType, kPremul_SkAlphaType);

    SkBitmap bitmap;
    if (!bitmap.tryAllocPixels(info)) {
        log::error("FrameCapture: Failed to allocate bitmap");
        return false;
    }

    // Copy row by row, extracting the region
    for (int y = 0; y < outH; ++y) {
        const uint8_t* srcRow = pixels + static_cast<size_t>(outY + y) * srcRowBytes + static_cast<size_t>(outX) * 4;
        memcpy(bitmap.getAddr(0, y), srcRow, static_cast<size_t>(outW) * 4);
    }

    SkFILEWStream stream(path.c_str());
    if (!stream.isValid()) {
        log::error("FrameCapture: Failed to open file '{}' for writing", path);
        return false;
    }

    bool success = false;
    if (hasExtension(path, ".png")) {
        SkPngEncoder::Options options;
        success = SkPngEncoder::Encode(&stream, bitmap.pixmap(), options);
    } else if (hasExtension(path, ".jpg") || hasExtension(path, ".jpeg")) {
        SkJpegEncoder::Options options;
        options.fQuality = quality;
        success = SkJpegEncoder::Encode(&stream, bitmap.pixmap(), options);
    } else {
        log::error("FrameCapture: Unsupported file format. Use .png or .jpg");
        return false;
    }

    if (success) {
        // Print absolute path to stdout for agent parsing
        auto absPath = std::filesystem::absolute(path);
        printf("SCREENSHOT:%s\n", absPath.string().c_str());
        fflush(stdout);
        fprintf(stderr, "FrameCapture saved to: %s\n", path.c_str());
    } else {
        log::error("FrameCapture: Failed to encode image");
    }
    return success;
}
#endif

} // anonymous namespace

// State machine for capture
enum class CaptureState {
    Idle,       // No capture in progress
    Pending,    // Waiting for frame to render
    Ready,      // Data captured and mapped, ready for reading
};

struct FrameCapture::Impl {
    Window* window = nullptr;
    Context* context = nullptr;
    CaptureState state = CaptureState::Idle;

    // Staging buffer
    WGPUBuffer stagingBuffer = nullptr;
    size_t stagingBufferSize = 0;

    // Captured frame metadata
    int capturedWidth = 0;
    int capturedHeight = 0;
    uint32_t capturedBytesPerRow = 0;
    WGPUTextureFormat capturedFormat = WGPUTextureFormat_BGRA8Unorm;
    const void* mappedData = nullptr;

    // Pending capture options
    ScreenshotRegion pendingRegion;
    FrameCallback pendingCallback;
    std::string pendingPath;
    int pendingQuality = 90;
    bool skipImGui = true;

    Impl(Window* win) : window(win) {
        setupPostRenderCallback();
    }

    Impl(Context& ctx, Window* win) : window(win), context(&ctx) {
        setupPostRenderCallback();
    }

    ~Impl() {
        if (window) {
            window->setPostRenderCallback(nullptr);
        }
        if (stagingBuffer) {
            if (mappedData) {
                wgpuBufferUnmap(stagingBuffer);
                mappedData = nullptr;
            }
            wgpuBufferRelease(stagingBuffer);
        }
    }

    void setupPostRenderCallback() {
        if (!window) return;

        window->setPostRenderCallback([this](WGPUTexture texture, int width, int height) {
            if (state == CaptureState::Pending) {
                captureTexture(texture, width, height);
            }
        });
    }

    WGPUDevice device() const {
        return window ? window->device() : nullptr;
    }

    WGPUQueue queue() const {
        return window ? window->queue() : nullptr;
    }

    WGPUInstance instance() const {
        // Access instance through context if available
        if (context) {
            return context->instance();
        }
        // Otherwise we need to get it from window's context
        // Window doesn't directly expose instance, so use a workaround
        // For now, return nullptr and rely on poll-based waiting
        return nullptr;
    }

    void ensureStagingBuffer(int width, int height) {
        uint32_t rowBytes = alignedBytesPerRow(width);
        size_t requiredSize = static_cast<size_t>(rowBytes) * static_cast<size_t>(height);

        if (stagingBuffer && stagingBufferSize >= requiredSize) {
            return;  // Existing buffer is large enough
        }

        if (stagingBuffer) {
            if (mappedData) {
                wgpuBufferUnmap(stagingBuffer);
                mappedData = nullptr;
            }
            wgpuBufferRelease(stagingBuffer);
        }

        WGPUBufferDescriptor bufferDesc = {};
        bufferDesc.usage = WGPUBufferUsage_MapRead | WGPUBufferUsage_CopyDst;
        bufferDesc.size = requiredSize;
        bufferDesc.mappedAtCreation = false;

        stagingBuffer = wgpuDeviceCreateBuffer(device(), &bufferDesc);
        stagingBufferSize = requiredSize;
    }

    void captureTexture(WGPUTexture texture, int width, int height) {
#ifdef __EMSCRIPTEN__
        // The readback below maps the staging buffer and waits for it, which
        // the browser's main thread cannot do.
        (void)texture; (void)width; (void)height;
        log::error("FrameCapture: frame readback is not supported on the web");
        finishCapture(false);
#else
        ensureStagingBuffer(width, height);
        if (!stagingBuffer) {
            log::error("FrameCapture: Failed to create staging buffer");
            finishCapture(false);
            return;
        }

        uint32_t rowBytes = alignedBytesPerRow(width);
        size_t bufferSize = static_cast<size_t>(rowBytes) * static_cast<size_t>(height);

        // Create command encoder for copy
        WGPUCommandEncoderDescriptor encoderDesc = {};
        WGPUCommandEncoder encoder = wgpuDeviceCreateCommandEncoder(device(), &encoderDesc);

        // Set up copy from texture to buffer
        WGPUTexelCopyTextureInfo srcCopy = {};
        srcCopy.texture = texture;
        srcCopy.mipLevel = 0;
        srcCopy.origin = {0, 0, 0};
        srcCopy.aspect = WGPUTextureAspect_All;

        WGPUTexelCopyBufferInfo dstCopy = {};
        dstCopy.buffer = stagingBuffer;
        dstCopy.layout.bytesPerRow = rowBytes;
        dstCopy.layout.rowsPerImage = static_cast<uint32_t>(height);
        dstCopy.layout.offset = 0;

        WGPUExtent3D copySize = {static_cast<uint32_t>(width), static_cast<uint32_t>(height), 1};

        wgpuCommandEncoderCopyTextureToBuffer(encoder, &srcCopy, &dstCopy, &copySize);

        WGPUCommandBufferDescriptor cmdBufferDesc = {};
        WGPUCommandBuffer cmdBuffer = wgpuCommandEncoderFinish(encoder, &cmdBufferDesc);
        wgpuQueueSubmit(queue(), 1, &cmdBuffer);

        wgpuCommandBufferRelease(cmdBuffer);
        wgpuCommandEncoderRelease(encoder);

        // Store metadata for later access
        capturedWidth = width;
        capturedHeight = height;
        capturedBytesPerRow = rowBytes;
        capturedFormat = window->surfaceFormat();

        // Map the buffer
        bool mappingSuccess = false;

        WGPUBufferMapCallbackInfo callbackInfo = {};
        callbackInfo.mode = WGPUCallbackMode_WaitAnyOnly;
        callbackInfo.callback = [](WGPUMapAsyncStatus status, WGPUStringView, void* userdata1, void*) {
            auto* success = static_cast<bool*>(userdata1);
            *success = (status == WGPUMapAsyncStatus_Success);
        };
        callbackInfo.userdata1 = &mappingSuccess;
        callbackInfo.userdata2 = nullptr;

        WGPUFuture future = wgpuBufferMapAsync(stagingBuffer, WGPUMapMode_Read, 0, bufferSize, callbackInfo);

        // Wait for the mapping to complete
        WGPUInstance inst = instance();
        if (inst) {
            WGPUFutureWaitInfo waitInfo = {};
            waitInfo.future = future;
            waitInfo.completed = false;

            WGPUWaitStatus waitStatus = wgpuInstanceWaitAny(inst, 1, &waitInfo, 5000000000ULL);  // 5 second timeout
            mappingSuccess = (waitStatus == WGPUWaitStatus_Success && waitInfo.completed && mappingSuccess);
        } else {
            // Fallback: poll device until mapping completes
            // This works when we don't have direct instance access
            for (int i = 0; i < 1000; ++i) {  // Max 1000 iterations
                wgpuDeviceTick(device());
                if (mappingSuccess) break;
                // Small sleep to avoid busy-waiting
                SDL_Delay(1);
            }
        }

        if (mappingSuccess) {
            mappedData = wgpuBufferGetConstMappedRange(stagingBuffer, 0, bufferSize);

            if (mappedData) {
                // If we have a callback, invoke it now
                if (pendingCallback) {
                    FrameData frameData;
                    frameData.pixels = static_cast<const uint8_t*>(mappedData);
                    frameData.width = capturedWidth;
                    frameData.height = capturedHeight;
                    frameData.bytesPerRow = capturedBytesPerRow;
                    frameData.format = capturedFormat;
                    pendingCallback(frameData, true);
                    pendingCallback = nullptr;
                }

                // If we have a pending file save, do it now
                if (!pendingPath.empty()) {
                    #ifdef MGFX_HAS_GRAPHITE
                    // Scale region by display scale for HiDPI
                    ScreenshotRegion scaledRegion = pendingRegion;
                    if (scaledRegion.valid && window) {
                        float scale = window->effectiveScale();
                        scaledRegion.x = static_cast<int>(scaledRegion.x * scale);
                        scaledRegion.y = static_cast<int>(scaledRegion.y * scale);
                        scaledRegion.w = static_cast<int>(scaledRegion.w * scale);
                        scaledRegion.h = static_cast<int>(scaledRegion.h * scale);
                    }
                    savePixelsToFileInternal(
                        static_cast<const uint8_t*>(mappedData),
                        capturedWidth, capturedHeight,
                        capturedBytesPerRow,
                        capturedFormat,
                        pendingPath,
                        pendingQuality,
                        scaledRegion
                    );
                    #endif
                    pendingPath.clear();
                    pendingRegion = ScreenshotRegion{};
                }

                // If using accessor API (no callback and no file), keep mapped and set Ready
                if (!pendingCallback && pendingPath.empty()) {
                    state = CaptureState::Ready;
                } else {
                    // Otherwise unmap and go back to idle
                    wgpuBufferUnmap(stagingBuffer);
                    mappedData = nullptr;
                    state = CaptureState::Idle;
                }
            } else {
                finishCapture(false);
            }
        } else {
            log::error("FrameCapture: Buffer map failed or timed out");
            finishCapture(false);
        }
#endif // !__EMSCRIPTEN__

        // Re-enable ImGui
        #if defined(MGFX_HAS_IMGUI) && defined(MGFX_HAS_GRAPHITE)
        if (window && skipImGui) {
            window->setSkipImGuiForScreenshot(false);
        }
        #endif
    }

    void finishCapture(bool success) {
        if (pendingCallback) {
            FrameData frameData = {};
            frameData.width = capturedWidth;
            frameData.height = capturedHeight;
            frameData.bytesPerRow = capturedBytesPerRow;
            frameData.format = capturedFormat;
            pendingCallback(frameData, success);
            pendingCallback = nullptr;
        }
        pendingPath.clear();
        pendingRegion = ScreenshotRegion{};
        state = CaptureState::Idle;

        #if defined(MGFX_HAS_IMGUI) && defined(MGFX_HAS_GRAPHITE)
        if (window && skipImGui) {
            window->setSkipImGuiForScreenshot(false);
        }
        #endif
    }

    void startCapture() {
        state = CaptureState::Pending;

        #if defined(MGFX_HAS_IMGUI) && defined(MGFX_HAS_GRAPHITE)
        if (window && skipImGui) {
            window->setSkipImGuiForScreenshot(true);
        }
        #endif
    }
};

// FrameCapture implementation

FrameCapture::FrameCapture(Window* window)
    : impl_(std::make_unique<Impl>(window)) {}

FrameCapture::FrameCapture(Context& ctx, Window* window)
    : impl_(std::make_unique<Impl>(ctx, window)) {}

FrameCapture::~FrameCapture() = default;

void FrameCapture::capture(FrameCallback callback, const ScreenshotRegion& region) {
    impl_->pendingCallback = std::move(callback);
    impl_->pendingRegion = region;
    impl_->pendingPath.clear();
    impl_->startCapture();
}

void FrameCapture::captureToFile(const std::string& path, int quality,
                                  const ScreenshotRegion& region) {
    impl_->pendingPath = path;
    impl_->pendingQuality = quality;
    impl_->pendingRegion = region;
    impl_->pendingCallback = nullptr;
    impl_->startCapture();
}

void FrameCapture::requestCapture(const ScreenshotRegion& region) {
    impl_->pendingRegion = region;
    impl_->pendingCallback = nullptr;
    impl_->pendingPath.clear();
    impl_->startCapture();
}

bool FrameCapture::isPending() const {
    return impl_->state == CaptureState::Pending;
}

bool FrameCapture::isReady() const {
    return impl_->state == CaptureState::Ready;
}

void FrameCapture::clearReady() {
    if (impl_->state == CaptureState::Ready) {
        if (impl_->mappedData && impl_->stagingBuffer) {
            wgpuBufferUnmap(impl_->stagingBuffer);
            impl_->mappedData = nullptr;
        }
        impl_->state = CaptureState::Idle;
    }
}

const void* FrameCapture::getBufferData() const {
    return impl_->mappedData;
}

size_t FrameCapture::getBufferSize() const {
    return static_cast<size_t>(impl_->capturedBytesPerRow) * static_cast<size_t>(impl_->capturedHeight);
}

uint32_t FrameCapture::getBytesPerRow() const {
    return impl_->capturedBytesPerRow;
}

int FrameCapture::getWidth() const {
    return impl_->capturedWidth;
}

int FrameCapture::getHeight() const {
    return impl_->capturedHeight;
}

WGPUTextureFormat FrameCapture::getFormat() const {
    return impl_->capturedFormat;
}

bool FrameCapture::shouldSkipImGui() const {
    return impl_->skipImGui && impl_->state == CaptureState::Pending;
}

} // namespace mgfx
