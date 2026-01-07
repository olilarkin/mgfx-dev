#include "example_app.h"

#include <cstring>
#include <cstdio>
#include <algorithm>
#include <filesystem>

// Skia headers for image encoding
#include "include/core/SkBitmap.h"
#include "include/core/SkColorSpace.h"
#include "include/core/SkData.h"
#include "include/core/SkImage.h"
#include "include/core/SkPixmap.h"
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
                      const std::string& path, int quality) {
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

    // Create SkImageInfo and pixmap
    SkImageInfo info = SkImageInfo::Make(width, height, colorType, kPremul_SkAlphaType);
    SkPixmap srcPixmap(info, pixels, srcRowBytes);

    // Create a bitmap with packed rows (no padding)
    SkBitmap bitmap;
    if (!bitmap.tryAllocPixels(info)) {
        fprintf(stderr, "Screenshot: Failed to allocate bitmap\n");
        return false;
    }

    // Copy row by row to remove padding
    for (int y = 0; y < height; ++y) {
        memcpy(bitmap.getAddr(0, y), srcPixmap.addr(0, y), static_cast<size_t>(width) * 4);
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
        fprintf(stderr, "Screenshot saved to: %s\n", path.c_str());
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

void Screenshot::captureToFile(const std::string& path, int quality) {
    pending_ = true;
    pendingPath_ = path;
    pendingQuality_ = quality;
    callback_ = nullptr;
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
                savePixelsToFile(
                    static_cast<const uint8_t*>(data),
                    width, height,
                    rowBytes,
                    window_->surfaceFormat(),
                    pendingPath_,
                    pendingQuality_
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
    callback_ = nullptr;
}

bool Screenshot::processFrame() {
    // The actual capture is done by the post-render callback set in the constructor.
    // This method is kept for API compatibility but is now a no-op.
    // Returns true if a capture was pending (and will be processed by the callback).
    return pending_;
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

} // namespace mgfx
