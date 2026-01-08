#include "example_app.h"
#include "mgfx_widget_context.h"

#include <cstring>
#include <cstdio>
#include <algorithm>
#include <filesystem>

// Skia headers for image encoding and overlay rendering
#include "include/core/SkBitmap.h"
#include "include/core/SkCanvas.h"
#include "include/core/SkColorSpace.h"
#include "include/core/SkData.h"
#include "include/core/SkImage.h"
#include "include/core/SkPaint.h"
#include "include/core/SkPixmap.h"
#include "include/core/SkRect.h"
#include "include/core/SkStream.h"
#include "include/encode/SkJpegEncoder.h"
#include "include/encode/SkPngEncoder.h"

#ifdef MGFX_HAS_GRAPHITE
#include "include/core/SkCanvas.h"
#endif

namespace mgfx {

// -----------------------------------------------------------------------------
// Argument Parsing
// -----------------------------------------------------------------------------

void printUsage(const char* appName) {
    const char* name = appName ? appName : "example";
    fprintf(stderr, "Usage: %s [options]\n", name);
    fprintf(stderr, "\nOptions:\n");
    fprintf(stderr, "  --help, -h              Show this help message\n");
    fprintf(stderr, "  --screenshot <path>     Capture screenshot and save to file (.jpg, .png)\n");
    fprintf(stderr, "  --screenshot-frame <n>  Frame to capture (default: 1)\n");
    fprintf(stderr, "  --quality, -q <n>       JPEG quality 1-100 (default: 70)\n");
    fprintf(stderr, "  --width <w>             Window width\n");
    fprintf(stderr, "  --height <h>            Window height\n");
    fprintf(stderr, "  --frames <n>            Exit after N frames\n");
    fprintf(stderr, "\nWidget Screenshot Options:\n");
    fprintf(stderr, "  --widget-tag <n>        Screenshot widget with tag N\n");
    fprintf(stderr, "  --widget-name <name>    Screenshot widget with name\n");
    fprintf(stderr, "  --region <x,y,w,h>      Screenshot rectangular region\n");
    fprintf(stderr, "  --list-widgets          List all widgets with tags/names/bounds and exit\n");
}

bool parseArgs(int argc, char* argv[], ExampleArgs& args, const char* appName) {
    args = ExampleArgs{};  // Reset to defaults

    for (int i = 1; i < argc; ++i) {
        const char* arg = argv[i];

        if (strcmp(arg, "--help") == 0 || strcmp(arg, "-h") == 0) {
            args.help = true;
            printUsage(appName ? appName : (argc > 0 ? argv[0] : "example"));
            return false;
        }
        else if (strcmp(arg, "--screenshot") == 0) {
            if (i + 1 < argc) {
                args.screenshot = argv[++i];
                if (args.screenshotFrame == 0) {
                    args.screenshotFrame = 1;  // Default to first frame
                }
            } else {
                fprintf(stderr, "Error: --screenshot requires a path argument\n");
                return false;
            }
        }
        else if (strcmp(arg, "--screenshot-frame") == 0) {
            if (i + 1 < argc) {
                args.screenshotFrame = std::atoi(argv[++i]);
            } else {
                fprintf(stderr, "Error: --screenshot-frame requires a number\n");
                return false;
            }
        }
        else if (strcmp(arg, "--width") == 0) {
            if (i + 1 < argc) {
                args.width = std::atoi(argv[++i]);
            } else {
                fprintf(stderr, "Error: --width requires a number\n");
                return false;
            }
        }
        else if (strcmp(arg, "--height") == 0) {
            if (i + 1 < argc) {
                args.height = std::atoi(argv[++i]);
            } else {
                fprintf(stderr, "Error: --height requires a number\n");
                return false;
            }
        }
        else if (strcmp(arg, "--frames") == 0) {
            if (i + 1 < argc) {
                args.frames = std::atoi(argv[++i]);
            } else {
                fprintf(stderr, "Error: --frames requires a number\n");
                return false;
            }
        }
        else if (strcmp(arg, "--quality") == 0 || strcmp(arg, "-q") == 0) {
            if (i + 1 < argc) {
                args.quality = std::atoi(argv[++i]);
            } else {
                fprintf(stderr, "Error: --quality requires a number\n");
                return false;
            }
        }
        else if (strcmp(arg, "--widget-tag") == 0) {
            if (i + 1 < argc) {
                args.widgetTag = std::atoi(argv[++i]);
            } else {
                fprintf(stderr, "Error: --widget-tag requires a number\n");
                return false;
            }
        }
        else if (strcmp(arg, "--widget-name") == 0) {
            if (i + 1 < argc) {
                args.widgetName = argv[++i];
            } else {
                fprintf(stderr, "Error: --widget-name requires a name\n");
                return false;
            }
        }
        else if (strcmp(arg, "--region") == 0) {
            if (i + 1 < argc) {
                // Parse x,y,w,h format
                int x, y, w, h;
                if (sscanf(argv[++i], "%d,%d,%d,%d", &x, &y, &w, &h) == 4) {
                    args.region.x = x;
                    args.region.y = y;
                    args.region.w = w;
                    args.region.h = h;
                    args.region.valid = true;
                } else {
                    fprintf(stderr, "Error: --region requires x,y,w,h format\n");
                    return false;
                }
            } else {
                fprintf(stderr, "Error: --region requires x,y,w,h argument\n");
                return false;
            }
        }
        else if (strcmp(arg, "--list-widgets") == 0) {
            args.listWidgets = true;
        }
        else if (strcmp(arg, "--example") == 0 || strcmp(arg, "-e") == 0) {
            // Skip --example and its value (handled by wgpu_demo)
            if (i + 1 < argc) ++i;
        }
        else if (arg[0] == '-') {
            fprintf(stderr, "Warning: Unknown option '%s'\n", arg);
        }
        else {
            args.positionalArgs.push_back(arg);
        }
    }

    return true;
}

void applyArgsToConfig(const ExampleArgs& args, Config& config) {
    if (args.width > 0) config.width = args.width;
    if (args.height > 0) config.height = args.height;
}

// -----------------------------------------------------------------------------
// Screenshot Implementation
// -----------------------------------------------------------------------------

namespace {

// WebGPU requires 256-byte alignment for buffer copies
constexpr uint32_t kBytesPerRowAlignment = 256;

uint32_t alignedBytesPerRow(int width) {
    uint32_t bytesPerRow = static_cast<uint32_t>(width) * 4;  // RGBA/BGRA
    return (bytesPerRow + kBytesPerRowAlignment - 1) & ~(kBytesPerRowAlignment - 1);
}

bool hasExtension(const std::string& path, const char* ext) {
    if (path.length() < strlen(ext)) return false;
    std::string lower = path.substr(path.length() - strlen(ext));
    std::transform(lower.begin(), lower.end(), lower.begin(), ::tolower);
    return lower == ext;
}

bool savePixelsToFile(const uint8_t* pixels, int width, int height,
                      size_t srcRowBytes, WGPUTextureFormat format,
                      const std::string& path, int quality,
                      const ScreenshotRegion& region = ScreenshotRegion{}) {
    // Determine color type based on WebGPU format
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
            fprintf(stderr, "Screenshot: Unsupported texture format %d\n", static_cast<int>(format));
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
            fprintf(stderr, "Screenshot: Region is outside image bounds\n");
            return false;
        }
    }

    // Create SkImageInfo for output dimensions
    SkImageInfo info = SkImageInfo::Make(outW, outH, colorType, kPremul_SkAlphaType);

    // Create a bitmap with packed rows (no padding)
    SkBitmap bitmap;
    if (!bitmap.tryAllocPixels(info)) {
        fprintf(stderr, "Screenshot: Failed to allocate bitmap\n");
        return false;
    }

    // Copy row by row, extracting the region
    for (int y = 0; y < outH; ++y) {
        const uint8_t* srcRow = pixels + static_cast<size_t>(outY + y) * srcRowBytes + static_cast<size_t>(outX) * 4;
        memcpy(bitmap.getAddr(0, y), srcRow, static_cast<size_t>(outW) * 4);
    }

    // Encode to file
    SkFILEWStream stream(path.c_str());
    if (!stream.isValid()) {
        fprintf(stderr, "Screenshot: Failed to open file '%s' for writing\n", path.c_str());
        return false;
    }

    bool success = false;
    if (hasExtension(path, ".png")) {
        SkPngEncoder::Options options;
        success = SkPngEncoder::Encode(&stream, bitmap.pixmap(), options);
    }
    else if (hasExtension(path, ".jpg") || hasExtension(path, ".jpeg")) {
        SkJpegEncoder::Options options;
        options.fQuality = quality;
        success = SkJpegEncoder::Encode(&stream, bitmap.pixmap(), options);
    }
    else {
        fprintf(stderr, "Screenshot: Unsupported file format. Use .png or .jpg\n");
        return false;
    }

    if (success) {
        // Print absolute path to stdout for agent parsing
        // Use SCREENSHOT: prefix for easy grep filtering
        auto absPath = std::filesystem::absolute(path);
        printf("SCREENSHOT:%s\n", absPath.string().c_str());
        fflush(stdout);
#ifndef NDEBUG
        if (region.valid) {
            fprintf(stderr, "Screenshot saved to: %s (region: %d,%d %dx%d)\n",
                    path.c_str(), outX, outY, outW, outH);
        } else {
            fprintf(stderr, "Screenshot saved to: %s\n", path.c_str());
        }
#endif
    } else {
        fprintf(stderr, "Screenshot: Failed to encode image\n");
    }

    return success;
}

} // anonymous namespace

Screenshot::Screenshot(Context& ctx, Window* window)
    : ctx_(ctx)
    , window_(window ? window : (ctx.windows().empty() ? nullptr : ctx.windows()[0])) {
    // Set up post-render callback to capture when pending
    if (window_) {
        window_->setPostRenderCallback([this](WGPUTexture texture, int width, int height) {
            if (pending_) {
                captureTexture(texture, width, height);
            }
        });
    }
}

Screenshot::~Screenshot() {
    // Clear the post-render callback
    if (window_) {
        window_->setPostRenderCallback(nullptr);
    }
    if (stagingBuffer_) {
        wgpuBufferRelease(stagingBuffer_);
    }
}

void Screenshot::capture(ScreenshotCallback callback) {
    pending_ = true;
    callback_ = std::move(callback);
    pendingPath_.clear();
}

void Screenshot::captureToFile(const std::string& path, int quality,
                               const ScreenshotRegion& region) {
    pendingPath_ = path;
    pendingQuality_ = quality;
    pendingRegion_ = region;
    callback_ = nullptr;

    // If visual feedback is enabled and we have a region, start animation
    if (feedback_.enabled && region.valid) {
        startOverlayAnimation();
    } else {
        // No feedback - capture immediately
        pending_ = true;
    }
}

void Screenshot::ensureStagingBuffer(int width, int height) {
    uint32_t rowBytes = alignedBytesPerRow(width);
    size_t requiredSize = static_cast<size_t>(rowBytes) * static_cast<size_t>(height);

    if (stagingBuffer_ && stagingBufferSize_ >= requiredSize) {
        return;  // Existing buffer is large enough
    }

    if (stagingBuffer_) {
        wgpuBufferRelease(stagingBuffer_);
    }

    WGPUBufferDescriptor bufferDesc = {};
    bufferDesc.usage = WGPUBufferUsage_MapRead | WGPUBufferUsage_CopyDst;
    bufferDesc.size = requiredSize;
    bufferDesc.mappedAtCreation = false;

    stagingBuffer_ = wgpuDeviceCreateBuffer(ctx_.device(), &bufferDesc);
    stagingBufferSize_ = requiredSize;
}

void Screenshot::captureTexture(WGPUTexture texture, int width, int height) {
    ensureStagingBuffer(width, height);
    if (!stagingBuffer_) {
        fprintf(stderr, "Screenshot: Failed to create staging buffer\n");
        if (callback_) {
            callback_(nullptr, width, height, false);
        }
        pending_ = false;
        return;
    }

    uint32_t rowBytes = alignedBytesPerRow(width);
    size_t bufferSize = static_cast<size_t>(rowBytes) * static_cast<size_t>(height);

    // Create command encoder for copy
    WGPUCommandEncoderDescriptor encoderDesc = {};
    WGPUCommandEncoder encoder = wgpuDeviceCreateCommandEncoder(ctx_.device(), &encoderDesc);

    // Set up copy from texture to buffer
    WGPUTexelCopyTextureInfo srcCopy = {};
    srcCopy.texture = texture;
    srcCopy.mipLevel = 0;
    srcCopy.origin = {0, 0, 0};
    srcCopy.aspect = WGPUTextureAspect_All;

    WGPUTexelCopyBufferInfo dstCopy = {};
    dstCopy.buffer = stagingBuffer_;
    dstCopy.layout.bytesPerRow = rowBytes;
    dstCopy.layout.rowsPerImage = static_cast<uint32_t>(height);
    dstCopy.layout.offset = 0;

    WGPUExtent3D copySize = {static_cast<uint32_t>(width), static_cast<uint32_t>(height), 1};

    wgpuCommandEncoderCopyTextureToBuffer(encoder, &srcCopy, &dstCopy, &copySize);

    WGPUCommandBufferDescriptor cmdBufferDesc = {};
    WGPUCommandBuffer cmdBuffer = wgpuCommandEncoderFinish(encoder, &cmdBufferDesc);
    wgpuQueueSubmit(ctx_.queue(), 1, &cmdBuffer);

    wgpuCommandBufferRelease(cmdBuffer);
    wgpuCommandEncoderRelease(encoder);

    // Wait for GPU to finish using Dawn's WaitAny mechanism
    bool mappingSuccess = false;

    WGPUBufferMapCallbackInfo callbackInfo = {};
    callbackInfo.mode = WGPUCallbackMode_WaitAnyOnly;
    callbackInfo.callback = [](WGPUMapAsyncStatus status, WGPUStringView message, void* userdata1, void* userdata2) {
        (void)message;
        (void)userdata2;
        auto* success = static_cast<bool*>(userdata1);
        *success = (status == WGPUMapAsyncStatus_Success);
    };
    callbackInfo.userdata1 = &mappingSuccess;
    callbackInfo.userdata2 = nullptr;

    WGPUFuture future = wgpuBufferMapAsync(stagingBuffer_, WGPUMapMode_Read, 0, bufferSize, callbackInfo);

    // Wait for the mapping to complete (5 second timeout)
    WGPUFutureWaitInfo waitInfo = {};
    waitInfo.future = future;
    waitInfo.completed = false;

    WGPUWaitStatus waitStatus = wgpuInstanceWaitAny(ctx_.instance(), 1, &waitInfo, 5000000000ULL);

    if (waitStatus == WGPUWaitStatus_Success && waitInfo.completed && mappingSuccess) {
        const void* data = wgpuBufferGetConstMappedRange(stagingBuffer_, 0, bufferSize);

        if (data) {
            if (callback_) {
                callback_(static_cast<const uint8_t*>(data), width, height, true);
            }
            else if (!pendingPath_.empty()) {
                // Scale region by display scale for HiDPI
                ScreenshotRegion scaledRegion = pendingRegion_;
                if (scaledRegion.valid && window_) {
                    float scale = window_->displayScale();
                    scaledRegion.x = static_cast<int>(scaledRegion.x * scale);
                    scaledRegion.y = static_cast<int>(scaledRegion.y * scale);
                    scaledRegion.w = static_cast<int>(scaledRegion.w * scale);
                    scaledRegion.h = static_cast<int>(scaledRegion.h * scale);
                }
                savePixelsToFile(
                    static_cast<const uint8_t*>(data),
                    width, height,
                    rowBytes,
                    window_->surfaceFormat(),
                    pendingPath_,
                    pendingQuality_,
                    scaledRegion
                );
            }
        }

        wgpuBufferUnmap(stagingBuffer_);
    } else {
        fprintf(stderr, "Screenshot: Buffer map failed or timed out\n");
        if (callback_) {
            callback_(nullptr, width, height, false);
        }
    }

    pending_ = false;
    pendingPath_.clear();
    pendingRegion_ = ScreenshotRegion{};
    callback_ = nullptr;

    // Mark as complete and invoke completion callback
    captureComplete_ = true;
    if (completionCallback_) {
        completionCallback_();
    }
}

bool Screenshot::processFrame() {
    // The actual capture is done by the post-render callback set in the constructor.
    // This method is kept for API compatibility but is now a no-op.
    // Returns true if a capture was pending (and will be processed by the callback).
    return pending_;
}

// -----------------------------------------------------------------------------
// Screenshot Visual Feedback
// -----------------------------------------------------------------------------

void Screenshot::startOverlayAnimation() {
    overlayState_ = OverlayState::Crosshairs;
    overlayStartTime_ = std::chrono::steady_clock::now();
#ifndef NDEBUG
    fprintf(stderr, "Screenshot: Starting visual feedback animation\n");
#endif
}

void Screenshot::advanceOverlayState() {
    switch (overlayState_) {
        case OverlayState::Crosshairs:
            overlayState_ = OverlayState::Flash;
            overlayStartTime_ = std::chrono::steady_clock::now();
            break;
        case OverlayState::Flash:
            overlayState_ = OverlayState::Capture;
            pending_ = true;  // Now ready to capture
            break;
        case OverlayState::Capture:
            overlayState_ = OverlayState::Idle;
            break;
        case OverlayState::Idle:
            break;
    }
}

float Screenshot::overlayProgress() const {
    if (overlayState_ == OverlayState::Idle || overlayState_ == OverlayState::Capture) {
        return 0.f;
    }

    auto now = std::chrono::steady_clock::now();
    auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(now - overlayStartTime_).count();

    int durationMs = (overlayState_ == OverlayState::Crosshairs)
        ? feedback_.crosshairDurationMs
        : feedback_.flashDurationMs;

    if (durationMs <= 0) return 1.f;
    return std::min(1.f, static_cast<float>(elapsed) / static_cast<float>(durationMs));
}

bool Screenshot::updateOverlay() {
    if (overlayState_ == OverlayState::Idle) {
        return false;
    }

    float progress = overlayProgress();
    if (progress >= 1.f) {
        advanceOverlayState();
        return true;
    }
    return false;
}

bool Screenshot::drawOverlay(SkCanvas* canvas) {
    if (!canvas || !hasOverlay() || !pendingRegion_.valid) {
        return false;
    }

    // Apply display scale for HiDPI support
    float scale = window_ ? window_->displayScale() : 1.0f;
    canvas->save();
    canvas->scale(scale, scale);

    float progress = overlayProgress();
    const auto& r = pendingRegion_;

    // Convert region to SkRect (in logical coordinates)
    SkRect regionRect = SkRect::MakeXYWH(
        static_cast<float>(r.x),
        static_cast<float>(r.y),
        static_cast<float>(r.w),
        static_cast<float>(r.h)
    );

    // Get logical canvas dimensions for crosshairs that span the full window
    float canvasWidth = window_ ? static_cast<float>(window_->width()) : 0;
    float canvasHeight = window_ ? static_cast<float>(window_->height()) : 0;

    if (overlayState_ == OverlayState::Crosshairs) {
        // Draw red crosshairs at region bounds
        SkPaint linePaint;
        linePaint.setAntiAlias(true);
        linePaint.setStrokeWidth(feedback_.crosshairThickness);
        linePaint.setStyle(SkPaint::kStroke_Style);

        // Convert ARGB to Skia color
        uint8_t a = (feedback_.crosshairColor >> 24) & 0xFF;
        uint8_t rr = (feedback_.crosshairColor >> 16) & 0xFF;
        uint8_t g = (feedback_.crosshairColor >> 8) & 0xFF;
        uint8_t b = feedback_.crosshairColor & 0xFF;

        // Pulsing effect: vary alpha with progress
        float pulse = 0.7f + 0.3f * std::sin(progress * 6.f * 3.14159f);
        linePaint.setColor(SkColorSetARGB(
            static_cast<uint8_t>(a * pulse),
            rr, g, b
        ));

        // Horizontal lines at top and bottom of region (spanning full width)
        float top = static_cast<float>(r.y);
        float bottom = static_cast<float>(r.y + r.h);
        canvas->drawLine(0, top, canvasWidth, top, linePaint);
        canvas->drawLine(0, bottom, canvasWidth, bottom, linePaint);

        // Vertical lines at left and right of region (spanning full height)
        float left = static_cast<float>(r.x);
        float right = static_cast<float>(r.x + r.w);
        canvas->drawLine(left, 0, left, canvasHeight, linePaint);
        canvas->drawLine(right, 0, right, canvasHeight, linePaint);

        // Draw corner markers for emphasis
        float markerSize = 20.f;
        linePaint.setStrokeWidth(feedback_.crosshairThickness * 2.f);

        // Top-left corner
        canvas->drawLine(left, top, left + markerSize, top, linePaint);
        canvas->drawLine(left, top, left, top + markerSize, linePaint);

        // Top-right corner
        canvas->drawLine(right - markerSize, top, right, top, linePaint);
        canvas->drawLine(right, top, right, top + markerSize, linePaint);

        // Bottom-left corner
        canvas->drawLine(left, bottom - markerSize, left, bottom, linePaint);
        canvas->drawLine(left, bottom, left + markerSize, bottom, linePaint);

        // Bottom-right corner
        canvas->drawLine(right - markerSize, bottom, right, bottom, linePaint);
        canvas->drawLine(right, bottom - markerSize, right, bottom, linePaint);

    } else if (overlayState_ == OverlayState::Flash) {
        // Draw flash effect: bright overlay that fades
        SkPaint flashPaint;
        flashPaint.setAntiAlias(true);
        flashPaint.setStyle(SkPaint::kFill_Style);

        // Convert ARGB to Skia color with fade
        uint8_t a = (feedback_.flashColor >> 24) & 0xFF;
        uint8_t rr = (feedback_.flashColor >> 16) & 0xFF;
        uint8_t g = (feedback_.flashColor >> 8) & 0xFF;
        uint8_t b = feedback_.flashColor & 0xFF;

        // Flash starts bright and fades out
        float fadeOut = 1.f - progress;
        flashPaint.setColor(SkColorSetARGB(
            static_cast<uint8_t>(a * fadeOut),
            rr, g, b
        ));

        canvas->drawRect(regionRect, flashPaint);

        // Draw border around flash region
        SkPaint borderPaint;
        borderPaint.setAntiAlias(true);
        borderPaint.setStyle(SkPaint::kStroke_Style);
        borderPaint.setStrokeWidth(3.f);
        borderPaint.setColor(SkColorSetARGB(
            static_cast<uint8_t>(255 * fadeOut),
            255, 255, 255
        ));
        canvas->drawRect(regionRect, borderPaint);
    }

    // Restore canvas state (undo scale)
    canvas->restore();
    return true;
}

// -----------------------------------------------------------------------------
// ExampleApp Implementation
// -----------------------------------------------------------------------------

ExampleApp::ExampleApp(int argc, char* argv[], const char* title, int defaultWidth, int defaultHeight) {
    // Parse command-line arguments
    parseArgs(argc, argv, args_, title);

    if (args_.help) {
        return;  // Will exit early
    }

    // Set up config
    config_.title = title;
    config_.width = defaultWidth;
    config_.height = defaultHeight;
#ifdef MGFX_HAS_IMGUI
    config_.enableImGui = true;
#endif

    // Apply CLI overrides
    applyArgsToConfig(args_, config_);

    // Create context with primary window
    ctx_ = Context(config_);
    window_ = ctx_.windows().empty() ? nullptr : ctx_.windows()[0];
}

ExampleApp::~ExampleApp() = default;

int ExampleApp::run() {
    if (args_.help) {
        return 0;
    }

    if (!window_) {
        fprintf(stderr, "Failed to create window\n");
        return 1;
    }

    // Set up callbacks
    window_->setRenderCallback([this](WGPURenderPassEncoder encoder) {
        onRender(encoder);
    });

    window_->setEventCallback([this](const mgfx::Event& event) {
        onEvent(event);
    });

#ifdef MGFX_HAS_IMGUI
    window_->setImGuiCallback([this]() {
        onImGui();
    });
#endif

#ifdef MGFX_HAS_GRAPHITE
    window_->setSkiaRenderCallback([this](SkCanvas* canvas) {
        onSkiaRender(canvas);
    });
#endif

    // Run with options (handles frame limits and screenshots internally)
    ctx_.run(toRunOptions(args_));

    return 0;
}

// -----------------------------------------------------------------------------
// Widget Screenshot Utilities
// -----------------------------------------------------------------------------

namespace {

void printWidgetRecursive(Widget* widget, int depth) {
    if (!widget) return;

    // Print this widget
    const auto& bounds = widget->bounds();
    int x = static_cast<int>(bounds.left);
    int y = static_cast<int>(bounds.top);
    int w = static_cast<int>(bounds.width());
    int h = static_cast<int>(bounds.height());

    // Machine-parseable format: WIDGET:<tag>|<name>|<x>,<y>,<w>,<h>|<depth>
    printf("WIDGET:%d|%s|%d,%d,%d,%d|%d\n",
           widget->tag(),
           std::string(widget->name()).c_str(),
           x, y, w, h,
           depth);

    // Recurse into children if this is a container
    if (auto* container = dynamic_cast<Container*>(widget)) {
        container->forEachChild([depth](Widget* child) {
            printWidgetRecursive(child, depth + 1);
        });
    }
}

} // anonymous namespace

void listWidgets(WidgetContext* ctx) {
    if (!ctx) {
        fprintf(stderr, "No widget context available\n");
        return;
    }

    printf("# Widget List (WIDGET:<tag>|<name>|<x>,<y>,<w>,<h>|<depth>)\n");
    printWidgetRecursive(ctx->root(), 0);
    fflush(stdout);
}

ScreenshotRegion getWidgetRegion(WidgetContext* ctx, int tag, const std::string& name) {
    ScreenshotRegion region;

    if (!ctx) {
        return region;
    }

    Widget* widget = nullptr;

    // Try tag first (if specified)
    if (tag >= 0) {
        widget = ctx->widgetWithTag(tag);
    }
    // Fall back to name lookup
    else if (!name.empty()) {
        widget = ctx->widgetWithName(name);
    }

    if (widget) {
        const auto& bounds = widget->bounds();
        region.x = static_cast<int>(bounds.left);
        region.y = static_cast<int>(bounds.top);
        region.w = static_cast<int>(bounds.width());
        region.h = static_cast<int>(bounds.height());
        region.valid = true;

#ifndef NDEBUG
        fprintf(stderr, "Found widget '%s' (tag: %d) at %d,%d size %dx%d\n",
                std::string(widget->name()).c_str(),
                widget->tag(),
                region.x, region.y, region.w, region.h);
#endif
    } else {
        if (tag >= 0) {
            fprintf(stderr, "Widget with tag %d not found\n", tag);
        } else if (!name.empty()) {
            fprintf(stderr, "Widget with name '%s' not found\n", name.c_str());
        }
    }

    return region;
}

} // namespace mgfx
