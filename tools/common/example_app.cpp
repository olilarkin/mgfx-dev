#include "example_app.h"
#include <mgfx/mgfx_theme.h>
#include <mgfx/mgfx_log.h>
#include <mgfx/mgfx_widget_context.h>
#include <mgfx/mgfx_trace.h>

#include <cstring>
#include <cstdio>
#include <algorithm>
#include <filesystem>

// Skia headers for image encoding and overlay rendering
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
// ArgParser Implementation
// -----------------------------------------------------------------------------

ArgParser::ArgParser(const char* appName, const char* description)
    : appName_(appName ? appName : "example")
    , description_(description ? description : "") {
    // Register standard arguments
    addFlag("help", 'h', "Show this help message", &help_);
    addString("screenshot", 's', "Screenshot output path (.jpg, .png)", &screenshot_);
    addInt("screenshot-frame", '\0', "Frame to capture (default: 1)", &screenshotFrame_);
    addInt("quality", 'q', "JPEG quality 1-100 (default: 70)", &quality_);
    addInt("width", 'w', "Window width", &width_);
    addInt("height", '\0', "Window height", &height_);  // No short flag to avoid -h conflict
    addInt("frames", 'f', "Exit after N frames", &frames_);
    addString("trace", 't', "Perfetto trace output path (.pftrace)", &trace_);
    addString("theme", '\0', "Color theme: dark, light", &theme_);
    addFlag("headless", '\0', "Run with hidden window (CI mode)", &headless_);
    addFlag("fullscreen", '\0', "Start in fullscreen mode", &fullscreen_);
    addFlag("no-vsync", '\0', "Request immediate presentation (may tear)", &noVsync_);
    addFlag("benchmark", '\0', "Report FPS every 60 presents after 30 warmup frames", &benchmark_);
    // --region is handled specially in parse() since it needs x,y,w,h parsing

    // Video recording arguments
    addString("video", 'v', "Video output path (.mp4, .webm) - requires ffmpeg", &video_);
    addInt("fps", '\0', "Video frame rate (default: 60)", &videoFPS_);
    addString("codec", '\0', "Video codec (e.g., libx264, libx265, libvpx-vp9)", &videoCodec_);
    addInt("bitrate", '\0', "Video bitrate in kbps (0 = auto)", &videoBitrate_);
    addString("pix-fmt", '\0', "Pixel format (e.g., yuv420p)", &videoPixelFormat_);
    addInt("video-scale", '\0', "Output scale divisor (2 = half size for Retina)", &videoScale_);
}

void ArgParser::addWidgetArgs(int* widgetTag, std::string* widgetName,
                               ScreenshotRegion* region, bool* listWidgets) {
    if (widgetTag) {
        addInt("widget-tag", '\0', "Screenshot widget with tag N", widgetTag);
    }
    if (widgetName) {
        addString("widget-name", '\0', "Screenshot widget by name", widgetName);
    }
    // Note: region parameter is ignored - use args.region() to access the standard --region arg
    (void)region;
    if (listWidgets) {
        addFlag("list-widgets", '\0', "List all widgets and exit", listWidgets);
    }
}

ArgParser& ArgParser::addFlag(const char* longName, char shortName, const char* description, bool* target) {
    ArgDef def;
    def.longName = longName;
    def.shortName = shortName;
    def.description = description;
    def.target = target;
    def.isFlag = true;
    args_.push_back(std::move(def));
    return *this;
}

ArgParser& ArgParser::addInt(const char* longName, char shortName, const char* description, int* target) {
    ArgDef def;
    def.longName = longName;
    def.shortName = shortName;
    def.description = description;
    def.target = target;
    def.isFlag = false;
    args_.push_back(std::move(def));
    return *this;
}

ArgParser& ArgParser::addFloat(const char* longName, char shortName, const char* description, float* target) {
    ArgDef def;
    def.longName = longName;
    def.shortName = shortName;
    def.description = description;
    def.target = target;
    def.isFlag = false;
    args_.push_back(std::move(def));
    return *this;
}

ArgParser& ArgParser::addString(const char* longName, char shortName, const char* description, std::string* target) {
    ArgDef def;
    def.longName = longName;
    def.shortName = shortName;
    def.description = description;
    def.target = target;
    def.isFlag = false;
    args_.push_back(std::move(def));
    return *this;
}

ArgParser::ArgDef* ArgParser::findArg(const std::string& name) {
    for (auto& arg : args_) {
        if (arg.longName == name) {
            return &arg;
        }
    }
    return nullptr;
}

ArgParser::ArgDef* ArgParser::findArgByShort(char shortName) {
    if (shortName == '\0') return nullptr;
    for (auto& arg : args_) {
        if (arg.shortName == shortName) {
            return &arg;
        }
    }
    return nullptr;
}

bool ArgParser::setValue(ArgDef& arg, const char* value) {
    if (std::holds_alternative<bool*>(arg.target)) {
        *std::get<bool*>(arg.target) = true;
        return true;
    }
    else if (std::holds_alternative<int*>(arg.target)) {
        *std::get<int*>(arg.target) = std::atoi(value);
        return true;
    }
    else if (std::holds_alternative<float*>(arg.target)) {
        *std::get<float*>(arg.target) = std::strtof(value, nullptr);
        return true;
    }
    else if (std::holds_alternative<std::string*>(arg.target)) {
        *std::get<std::string*>(arg.target) = value;
        return true;
    }
    return false;
}

bool ArgParser::wasProvided(const std::string& longName) const {
    for (const auto& name : providedArgs_) {
        if (name == longName) return true;
    }
    return false;
}

bool ArgParser::parse(int argc, char* argv[], bool rejectUnknown) {
    positionalArgs_.clear();
    providedArgs_.clear();

    for (int i = 1; i < argc; ++i) {
        const char* argStr = argv[i];

        // Check for long option (--name or --name=value)
        if (strncmp(argStr, "--", 2) == 0) {
            std::string name = argStr + 2;
            const char* valueStr = nullptr;

            // Check for --name=value format
            auto eqPos = name.find('=');
            if (eqPos != std::string::npos) {
                valueStr = argStr + 2 + eqPos + 1;
                name = name.substr(0, eqPos);
            }

            // Special handling for --region (x,y,w,h format)
            if (name == "region") {
                if (valueStr == nullptr) {
                    if (i + 1 < argc) {
                        valueStr = argv[++i];
                    } else {
                        log::diagnostic("error", "usage", "Error: --region requires x,y,w,h argument");
                        return false;
                    }
                }
                int x, y, w, h;
                if (sscanf(valueStr, "%d,%d,%d,%d", &x, &y, &w, &h) == 4) {
                    region_.x = x;
                    region_.y = y;
                    region_.w = w;
                    region_.h = h;
                    region_.valid = true;
                    providedArgs_.push_back("region");
                } else {
                    log::diagnostic("error", "usage", "Error: --region requires x,y,w,h format");
                    return false;
                }
                continue;
            }

            ArgDef* arg = findArg(name);
            if (!arg) {
                log::diagnostic(rejectUnknown ? "error" : "warning", "usage",
                                std::format("{}: Unknown option '--{}'", rejectUnknown ? "Error" : "Warning", name));
                if (rejectUnknown) return false;
                continue;
            }

            providedArgs_.push_back(name);

            if (arg->isFlag) {
                *std::get<bool*>(arg->target) = true;
                // Check if --help was requested
                if (name == "help") {
                    printHelp();
                    return false;
                }
            } else {
                // Need a value
                if (valueStr == nullptr) {
                    if (i + 1 < argc) {
                        valueStr = argv[++i];
                    } else {
                        log::diagnostic("error", "usage", std::format("Error: --{} requires a value", name.c_str()));
                        return false;
                    }
                }
                if (!setValue(*arg, valueStr)) {
                    log::diagnostic("error", "usage", std::format("Error: Invalid value for --{}", name.c_str()));
                    return false;
                }
            }
        }
        // Check for short option (-x or -xvalue)
        else if (argStr[0] == '-' && argStr[1] != '\0') {
            char shortName = argStr[1];
            ArgDef* arg = findArgByShort(shortName);

            if (!arg) {
                log::diagnostic(rejectUnknown ? "error" : "warning", "usage",
                                std::format("{}: Unknown option '-{}'", rejectUnknown ? "Error" : "Warning", shortName));
                if (rejectUnknown) return false;
                continue;
            }

            providedArgs_.push_back(arg->longName);

            if (arg->isFlag) {
                *std::get<bool*>(arg->target) = true;
                // Check if -h (help) was requested
                if (arg->longName == "help") {
                    printHelp();
                    return false;
                }
            } else {
                // Need a value - could be attached (-xvalue) or separate (-x value)
                const char* valueStr = nullptr;
                if (argStr[2] != '\0') {
                    valueStr = argStr + 2;
                } else if (i + 1 < argc) {
                    valueStr = argv[++i];
                } else {
                    log::diagnostic("error", "usage", std::format("Error: -{} requires a value", shortName));
                    return false;
                }
                if (!setValue(*arg, valueStr)) {
                    log::diagnostic("error", "usage", std::format("Error: Invalid value for -{}", shortName));
                    return false;
                }
            }
        }
        // Positional argument
        else {
            positionalArgs_.push_back(argStr);
        }
    }

    return true;
}

void ArgParser::printHelp(FILE* out) const {
    fprintf(out, "Usage: %s [options]", appName_.c_str());
    if (!description_.empty()) {
        fprintf(out, " - %s", description_.c_str());
    }
    fprintf(out, "\n\nOptions:\n");

    // Calculate max option width for alignment
    size_t maxWidth = 0;
    for (const auto& arg : args_) {
        size_t width = arg.longName.length() + 2;  // --name
        if (arg.shortName != '\0') {
            width += 4;  // , -x
        }
        if (!arg.isFlag) {
            width += 8;  // <value>
        }
        maxWidth = std::max(maxWidth, width);
    }

    // Print arguments
    for (const auto& arg : args_) {
        std::string optStr;
        if (arg.shortName != '\0') {
            optStr = std::string("-") + arg.shortName + ", --" + arg.longName;
        } else {
            optStr = "    --" + arg.longName;
        }
        if (!arg.isFlag) {
            optStr += " <value>";
        }

        fprintf(out, "  %-*s  %s\n", static_cast<int>(maxWidth + 6), optStr.c_str(), arg.description.c_str());
    }

    // Print --region if widget args were added
    fprintf(out, "      --region <x,y,w,h>        Screenshot rectangular region\n");
}

void ArgParser::applyToConfig(Config& config) const {
    if (width_ > 0) config.width = width_;
    if (height_ > 0) config.height = height_;
    if (headless_) config.hidden = true;
    if (fullscreen_) config.fullscreen = true;
    if (noVsync_) config.vsync = false;
    if (benchmark_) config.benchmark = true;
}

void ArgParser::applyTheme() const {
    if (!theme_.empty()) {
        theme::setTheme(theme_);
    }
}

void ArgParser::setDefaultQuality(int quality) {
    quality_ = quality;
    for (auto& arg : args_) {
        if (arg.longName == "quality") {
            arg.description = "JPEG quality 1-100 (default: " + std::to_string(quality) + ")";
        }
    }
}

RunOptions ArgParser::toRunOptions() const {
    RunOptions opts;
    opts.maxFrames = frames_;
    opts.screenshotPath = screenshot_;
    // Apply the windowed capture defaults here so offline hosts can read
    // the original frame number and validate it against their own timeline.
    opts.screenshotFrame = screenshotFrame_;
    if (!screenshot_.empty()) {
        if (opts.screenshotFrame == 0) opts.screenshotFrame = 1;
        if (frames_ > 1 && opts.screenshotFrame == 1) opts.screenshotFrame = frames_ - 1;
    }
    opts.jpegQuality = quality_;
    opts.screenshotRegion = region_;

    // Video recording options
    opts.videoPath = video_;
    opts.videoFPS = videoFPS_;
    opts.videoCodec = videoCodec_;
    opts.videoBitrate = videoBitrate_;
    opts.videoPixelFormat = videoPixelFormat_;
    opts.videoScale = videoScale_;

    return opts;
}

void ArgParser::startTracing() {
    if (!trace_.empty()) {
#ifdef MGFX_ENABLE_TRACING
        trace::initialize();
        trace::startSession(trace_.c_str());
#else
        log::warn("--trace needs a build with MGFX_ENABLE_TRACING=ON. No trace will be written.");
#endif
    }
}

void ArgParser::stopTracing() {
    if (!trace_.empty()) {
        trace::stopSession();
    }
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

    auto info = SkImageInfo::Make(width, height, colorType, kPremul_SkAlphaType);
    return Screenshot::save(SkPixmap(info, pixels, srcRowBytes), path, quality, region);
}

} // anonymous namespace

bool Screenshot::save(const SkPixmap& pixels, const std::string& path, int quality,
                      const ScreenshotRegion& region, bool announce) {
    SkPixmap image = pixels;
    if (region.valid) {
        const int x = std::clamp(region.x, 0, pixels.width());
        const int y = std::clamp(region.y, 0, pixels.height());
        const int w = std::min(region.w, pixels.width() - x);
        const int h = std::min(region.h, pixels.height() - y);
        if (w <= 0 || h <= 0 || !pixels.extractSubset(&image, SkIRect::MakeXYWH(x, y, w, h))) {
            log::diagnostic("error", "capture", "Screenshot: Region is outside image bounds");
            return false;
        }
    }

    const bool png = hasExtension(path, ".png");
    if (!png && !hasExtension(path, ".jpg") && !hasExtension(path, ".jpeg")) {
        log::diagnostic("error", "capture", "Screenshot: Unsupported file format. Use .png or .jpg");
        return false;
    }

    // Encode to file
    SkFILEWStream stream(path.c_str());
    if (!stream.isValid()) {
        log::diagnostic("error", "capture", std::format("Screenshot: Failed to open file '{}' for writing", path));
        return false;
    }

    bool success = false;
    if (png) {
        SkPngEncoder::Options options;
        success = SkPngEncoder::Encode(&stream, image, options);
    }
    else {
        SkJpegEncoder::Options options;
        options.fQuality = quality;
        success = SkJpegEncoder::Encode(&stream, image, options);
    }

    if (success) {
        if (!announce) return true;
        // Print absolute path to stdout for agent parsing
        // Use SCREENSHOT: prefix for easy grep filtering
        auto absPath = std::filesystem::absolute(path);
        printf("SCREENSHOT:%s\n", absPath.string().c_str());
        fflush(stdout);
#ifndef NDEBUG
        if (log::diagnosticSink) return true;
        if (region.valid) {
            fprintf(stderr, "Screenshot saved to: %s (region: %d,%d %dx%d)\n",
                    path.c_str(), region.x, region.y, image.width(), image.height());
        } else {
            fprintf(stderr, "Screenshot saved to: %s\n", path.c_str());
        }
#endif
    } else {
        log::diagnostic("error", "capture", "Screenshot: Failed to encode image");
    }

    return success;
}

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
    // Clear the post-render callback (only if window is still valid)
    // Window may have been destroyed when user closed the window during ctx.run()
    if (window_) {
        window_->setPostRenderCallback(nullptr);
    }
    if (stagingBuffer_) {
        wgpuBufferRelease(stagingBuffer_);
    }
}

void Screenshot::capture(ScreenshotCallback callback) {
    pending_ = true;
#if defined(MGFX_HAS_IMGUI) && defined(MGFX_HAS_GRAPHITE)
    if (window_) window_->setSkipImGuiForScreenshot(true);
#endif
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
#if defined(MGFX_HAS_IMGUI) && defined(MGFX_HAS_GRAPHITE)
        if (window_) window_->setSkipImGuiForScreenshot(true);
#endif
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
#if defined(MGFX_HAS_IMGUI) && defined(MGFX_HAS_GRAPHITE)
        if (window_) window_->setSkipImGuiForScreenshot(false);
#endif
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
                // Use actual pixel/logical ratio to handle Windows DPI virtualization
                ScreenshotRegion scaledRegion = pendingRegion_;
                if (scaledRegion.valid && window_) {
                    float scale = window_->effectiveScale();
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
#if defined(MGFX_HAS_IMGUI) && defined(MGFX_HAS_GRAPHITE)
    if (window_) window_->setSkipImGuiForScreenshot(false);
#endif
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
#if defined(MGFX_HAS_IMGUI) && defined(MGFX_HAS_GRAPHITE)
    // Hide ImGui during entire animation so user sees what will be captured
    if (window_) window_->setSkipImGuiForScreenshot(true);
#endif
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
    // Use actual pixel/logical ratio to handle Windows DPI virtualization
    float scale = window_ ? window_->effectiveScale() : 1.0f;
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
