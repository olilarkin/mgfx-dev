#include "mgfx_context.h"
#include "mgfx_gamepad.h"
#include "mgfx_theme.h"
#include "mgfx_trace.h"

#define SDL_MAIN_HANDLED
#include <SDL3/SDL.h>
#include <cmath>
#define SDL_MAIN_HANDLED // declarations only — the host app owns main()
#include <SDL3/SDL_main.h>
#ifdef __APPLE__
#include <TargetConditionals.h>
#endif

#ifdef MGFX_HAS_IMGUI
#include <imgui.h>
#include <imgui_impl_sdl3.h>
#endif

#ifdef MGFX_HAS_GRAPHITE
#include "mgfx_graphite.h"
#include "mgfx_fonts.h"
// Dawn native initialization (not needed for Emscripten - uses browser WebGPU)
#ifndef __EMSCRIPTEN__
#include <dawn/dawn_proc.h>
#include <dawn/native/DawnNative.h>
#endif
// Skia image encoding for screenshots
#include "include/core/SkBitmap.h"
#include "include/core/SkFontMgr.h"
#include "include/core/SkPixmap.h"
#include "include/core/SkStream.h"
#include "include/encode/SkJpegEncoder.h"
#include "include/encode/SkPngEncoder.h"
#endif

#include "mgfx_log.h"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

#include <thread>
#include <algorithm>
#include <mutex>
#include <condition_variable>
#include <queue>
#include <atomic>
#include <chrono>
#include <unordered_map>
#include <vector>
#include <cstring>
#include <filesystem>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <optional>

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#include <emscripten/em_js.h>

// The browser hands out adapters and devices through promises, and without
// Asyncify C++ cannot wait for one. The page acquires them before the module
// runs and leaves them on Module (wasm/mgfx_pre.js does this for every target
// that links mgfx); here they are imported into the C API. The instance is
// passed as parent so their futures are served by its ProcessEvents.
EM_JS_DEPS(mgfx_webgpu_import, "$WebGPU");

EM_JS(WGPUAdapter, mgfxImportPreinitializedAdapter, (WGPUInstance instance), {
    var adapter = Module['preinitializedWebGPUAdapter'];
    return adapter ? WebGPU.importJsAdapter(adapter, instance) : 0;
});

EM_JS(WGPUDevice, mgfxImportPreinitializedDevice, (WGPUInstance instance), {
    var device = Module['preinitializedWebGPUDevice'];
    return device ? WebGPU.importJsDevice(device, instance) : 0;
});
#endif

#ifdef __APPLE__
#include "mgfx_modal_timer.h"
#if !TARGET_OS_IPHONE
#include <CoreAudio/CoreAudio.h>
#endif
#endif

namespace mgfx {

#if defined(_WIN32) && defined(MGFX_HAS_GRAPHITE) && !defined(__EMSCRIPTEN__)
// See mgfx_types.h: lets the exe bind its Dawn proc table to this DLL's Dawn.
MGFX_API const DawnProcTable* getDawnProcs() {
    return &dawn::native::GetProcs();
}
#endif

// Helper to convert const char* to WGPUStringView
static WGPUStringView toStringView(const char* str) {
    WGPUStringView sv;
    sv.data = str;
    sv.length = strlen(str);
    return sv;
}

// Helper to convert SDL system theme to MGFX SystemTheme
static SystemTheme sdlThemeToMgfx(SDL_SystemTheme sdlTheme) {
    switch (sdlTheme) {
        case SDL_SYSTEM_THEME_LIGHT: return SystemTheme::Light;
        case SDL_SYSTEM_THEME_DARK: return SystemTheme::Dark;
        default: return SystemTheme::Unknown;
    }
}

// Async request state (global for callback simplicity)
// Protected by g_webgpuInitMutex to prevent races when multiple Context
// instances initialize concurrently (e.g., multiple plugin instances in a DAW)
static WGPUAdapter g_requestedAdapter = nullptr;
static WGPUDevice g_requestedDevice = nullptr;
static bool g_adapterRequestComplete = false;
static bool g_deviceRequestComplete = false;
static std::mutex g_webgpuInitMutex;

#ifdef _WIN32
// Detect if running in Remote Desktop session
// (MGFX_ALLOW_REMOTE_DESKTOP=1 bypasses the check, e.g. for automated testing
// over RDP where a D3D12 adapter is still available)
static bool isRemoteDesktopSession() {
    if (std::getenv("MGFX_ALLOW_REMOTE_DESKTOP")) {
        return false;
    }
    return GetSystemMetrics(SM_REMOTESESSION) != 0;
}
#endif

#if defined(__APPLE__) && !TARGET_OS_IPHONE
// The first CoreAudio HAL call in a process connects to coreaudiod and builds the
// device list, which blocks for ~100ms. SDL_Init(SDL_INIT_AUDIO) would pay that
// on the main thread before the first window can be created. Make that first
// call on a background thread instead, so it overlaps with video init (itself
// ~100ms of unavoidable AppKit startup). The HAL initializes once per process
// under its own lock: by the time SDL's audio init runs it is either done or
// SDL just waits out the remainder.
static void prewarmCoreAudio() {
    static std::once_flag once;
    std::call_once(once, [] {
        std::thread([] {
            AudioObjectPropertyAddress addr = {kAudioHardwarePropertyDevices,
                                               kAudioObjectPropertyScopeGlobal,
                                               kAudioObjectPropertyElementMain};
            UInt32 size = 0;
            AudioObjectGetPropertyDataSize(kAudioObjectSystemObject, &addr, 0, nullptr, &size);
        }).detach();
    });
}
#endif

static void onAdapterRequestEnded(WGPURequestAdapterStatus status, WGPUAdapter adapter,
                                   WGPUStringView message, void*, void*) {
    if (status == WGPURequestAdapterStatus_Success) {
        g_requestedAdapter = adapter;
    } else {
        log::error("MGFX: Could not get WebGPU adapter: {}",
                   std::string_view(message.data, message.length));
    }
    g_adapterRequestComplete = true;
}

static void onDeviceRequestEnded(WGPURequestDeviceStatus status, WGPUDevice device,
                                  WGPUStringView message, void*, void*) {
    if (status == WGPURequestDeviceStatus_Success) {
        g_requestedDevice = device;
    } else {
        log::error("MGFX: Could not get WebGPU device: {}",
                   std::string_view(message.data, message.length));
    }
    g_deviceRequestComplete = true;
}

static void onDeviceError(WGPUDevice const*, WGPUErrorType type,
                          WGPUStringView message, void*, void*) {
    log::error("MGFX: WebGPU device error ({}): {}",
               static_cast<int>(type), std::string_view(message.data, message.length));
}

#ifdef MGFX_HAS_GRAPHITE
// Screenshot helper functions
namespace {

constexpr uint32_t kBytesPerRowAlignment = 256;

uint32_t alignedBytesPerRow(int width) {
    uint32_t bytesPerRow = static_cast<uint32_t>(width) * 4;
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
            log::error("Screenshot: Unsupported texture format {}", static_cast<int>(format));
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
            log::error("Screenshot: Region is outside image bounds");
            return false;
        }
    }

    SkImageInfo info = SkImageInfo::Make(outW, outH, colorType, kPremul_SkAlphaType);

    SkBitmap bitmap;
    if (!bitmap.tryAllocPixels(info)) {
        log::error("Screenshot: Failed to allocate bitmap");
        return false;
    }

    // Copy row by row, extracting the region
    for (int y = 0; y < outH; ++y) {
        const uint8_t* srcRow = pixels + static_cast<size_t>(outY + y) * srcRowBytes + static_cast<size_t>(outX) * 4;
        memcpy(bitmap.getAddr(0, y), srcRow, static_cast<size_t>(outW) * 4);
    }

    SkFILEWStream stream(path.c_str());
    if (!stream.isValid()) {
        log::error("Screenshot: Failed to open file '{}' for writing", path);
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
        log::error("Screenshot: Unsupported file format. Use .png or .jpg");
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
        log::error("Screenshot: Failed to encode image");
    }
    return success;
}

// Video recording helper class for piping frames to ffmpeg
class VideoRecorderInternal {
public:
    VideoRecorderInternal() = default;
    ~VideoRecorderInternal() { stop(); }

    bool start(const RunOptions& options, int width, int height, WGPUTextureFormat format) {
        if (recording_) return false;
        if (options.videoPath.empty()) return false;
        if (width <= 0 || height <= 0) return false;

        width_ = width;
        height_ = height;
        format_ = format;
        outputPath_ = options.videoPath;
        fps_ = options.videoFPS > 0 ? options.videoFPS : 60;
        targetFrames_ = options.maxFrames;
        lastProgressPct_ = -1;

        std::string cmd = buildCommand(options);
        log::info("VideoRecorder: Starting ffmpeg with command:\n  {}", cmd);

#ifdef _WIN32
        pipe_ = _popen(cmd.c_str(), "wb");
#else
        pipe_ = popen(cmd.c_str(), "w");
#endif

        if (!pipe_) {
            log::error("VideoRecorder: Failed to start ffmpeg. Make sure ffmpeg is installed and in PATH.");
            return false;
        }

        recording_ = true;
        frameCount_ = 0;
        int outW = (options.videoScale > 1) ? width_ / options.videoScale : width_;
        int outH = (options.videoScale > 1) ? height_ / options.videoScale : height_;
        log::info("VideoRecorder: Recording to {} at {}x{}, {} fps", outputPath_, outW, outH, fps_);
        return true;
    }

    bool writeFrame(const uint8_t* pixels, size_t rowBytes) {
        if (!recording_ || !pipe_) return false;

        size_t expectedRowBytes = static_cast<size_t>(width_) * 4;
        for (int y = 0; y < height_; ++y) {
            const uint8_t* row = pixels + static_cast<size_t>(y) * rowBytes;
            size_t written = fwrite(row, 1, expectedRowBytes, pipe_);
            if (written != expectedRowBytes) {
                log::error("VideoRecorder: Failed to write frame data");
                return false;
            }
        }
        frameCount_++;

        // Report progress every 5% or every 60 frames (whichever is more frequent)
        if (targetFrames_ > 0) {
            int pct = (frameCount_ * 100) / targetFrames_;
            int progressInterval = std::max(1, targetFrames_ / 20);  // 5% intervals
            if (pct != lastProgressPct_ && (frameCount_ % progressInterval == 0 || frameCount_ == targetFrames_)) {
                float duration = static_cast<float>(frameCount_) / static_cast<float>(fps_);
                float totalDuration = static_cast<float>(targetFrames_) / static_cast<float>(fps_);
                printf("\rVideoRecorder: %d/%d frames (%d%%) - %.1fs/%.1fs   ",
                       frameCount_, targetFrames_, pct, duration, totalDuration);
                fflush(stdout);
                lastProgressPct_ = pct;
            }
        } else if (frameCount_ % 60 == 0) {
            // No target, just report frame count every second
            float duration = static_cast<float>(frameCount_) / static_cast<float>(fps_);
            printf("\rVideoRecorder: %d frames (%.1fs)   ", frameCount_, duration);
            fflush(stdout);
        }

        return true;
    }

    void stop() {
        if (!recording_) return;

        if (pipe_) {
#ifdef _WIN32
            _pclose(pipe_);
#else
            pclose(pipe_);
#endif
            pipe_ = nullptr;
        }

        recording_ = false;

        // Clear progress line and print final output
        printf("\r                                                                        \r");
        auto absPath = std::filesystem::absolute(outputPath_);
        printf("VIDEO:%s\n", absPath.string().c_str());
        fflush(stdout);
        log::info("VideoRecorder: Finished recording {} frames to {}", frameCount_, outputPath_);
    }

    bool isRecording() const { return recording_; }
    int frameCount() const { return frameCount_; }

private:
    std::string detectCodec() const {
        if (hasExtension(outputPath_, ".mp4") || hasExtension(outputPath_, ".m4v")) return "libx264";
        if (hasExtension(outputPath_, ".webm")) return "libvpx-vp9";
        if (hasExtension(outputPath_, ".mkv")) return "libx264";
        if (hasExtension(outputPath_, ".mov")) return "libx264";
        return "libx264";
    }

    std::string buildCommand(const RunOptions& options) const {
        std::string cmd = "ffmpeg -y -f rawvideo -pix_fmt ";

        // Input pixel format
        switch (format_) {
            case WGPUTextureFormat_RGBA8Unorm:
            case WGPUTextureFormat_RGBA8UnormSrgb:
                cmd += "rgba";
                break;
            default:
                cmd += "bgra";
                break;
        }

        cmd += " -s " + std::to_string(width_) + "x" + std::to_string(height_);
        cmd += " -r " + std::to_string(fps_);
        cmd += " -i -";

        // Scale down for HiDPI (e.g., scale=2 halves dimensions for Retina)
        if (options.videoScale > 1) {
            int outW = width_ / options.videoScale;
            int outH = height_ / options.videoScale;
            cmd += " -vf scale=" + std::to_string(outW) + ":" + std::to_string(outH) + ":flags=lanczos";
        }

        std::string codec = options.videoCodec.empty() ? detectCodec() : options.videoCodec;
        cmd += " -c:v " + codec;

        if (codec == "libx264" || codec == "libx265") {
            if (options.videoBitrate > 0) {
                cmd += " -b:v " + std::to_string(options.videoBitrate) + "k";
            } else {
                cmd += " -crf 18";
            }
            cmd += " -preset fast";
        } else if (codec == "libvpx-vp9") {
            if (options.videoBitrate > 0) {
                cmd += " -b:v " + std::to_string(options.videoBitrate) + "k";
            } else {
                cmd += " -crf 30 -b:v 0";
            }
        }

        std::string pixFmt = options.videoPixelFormat.empty() ? "yuv420p" : options.videoPixelFormat;
        cmd += " -pix_fmt " + pixFmt;
        cmd += " \"" + outputPath_ + "\"";

#ifndef _WIN32
        cmd += " 2>/dev/null";
#else
        cmd += " 2>NUL";
#endif

        return cmd;
    }

    FILE* pipe_ = nullptr;
    bool recording_ = false;
    int frameCount_ = 0;
    int targetFrames_ = 0;
    int lastProgressPct_ = -1;
    int width_ = 0;
    int height_ = 0;
    int fps_ = 60;
    std::string outputPath_;
    WGPUTextureFormat format_ = WGPUTextureFormat_BGRA8Unorm;
};

} // anonymous namespace
#endif // MGFX_HAS_GRAPHITE

struct Context::Impl {
#ifdef _WIN32
    // Win32 runs its move/size loop inside SDL_PollEvent. Only allow a
    // synchronous redraw while the standalone main thread is in that pump.
    bool canRenderInPump = false;
    struct PumpRenderScope {
        bool& flag;
        bool previous;
        PumpRenderScope(bool& f, bool enabled) : flag(f), previous(f) { flag = enabled; }
        ~PumpRenderScope() { flag = previous; }
    };
#endif

    // Event watcher callback for live resize handling
    // Called directly when events are generated, including during modal resize loops
    static bool eventWatcherCallback(void* userdata, SDL_Event* event) {
        auto* impl = static_cast<Impl*>(userdata);

#ifdef _WIN32
        // SDL sets data1 only on timer-driven live move/resize exposes.
        // Queued event dispatch won't resume until the user lets go.
        if (event->type == SDL_EVENT_WINDOW_EXPOSED && event->window.data1 == 1 &&
            SDL_IsMainThread() && impl->canRenderInPump && !impl->shouldStop &&
            impl->findWindow(event->window.windowID)) {
            PumpRenderScope guard(impl->canRenderInPump, false);
            impl->renderAllWindows();
        }
#endif

        // Handle resize events during live resize
        if (event->type == SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED ||
            event->type == SDL_EVENT_WINDOW_RESIZED) {
            // Embedded (plugin) mode: this watcher fires synchronously on
            // whatever thread changed the view frame (e.g. the DAW's live
            // resize on the main thread) while the render THREAD owns all
            // drawing — handleResize()/renderFrame() here would race it on
            // one Dawn device (observed crash: main thread inside
            // DawnCommandBuffer::addDrawPass during an Ableton live resize).
            // The embedder reconfigures the surface with the render thread
            // paused, and the queued event still reaches callbacks via the
            // normal pump — so skip the live-resize special handling.
            if (impl->isEmbedded) {
                return true;
            }
            WindowID windowId = event->window.windowID;
            WindowScope scope(*impl);
            if (auto* window = impl->findWindow(windowId); window && !window->shouldClose()) {

                // Handle resize for the target window. SDL sends RESIZED and then
                // PIXEL_SIZE_CHANGED for the same step; only the first one actually
                // reconfigures the surface, so only that one triggers a render below.
                const bool reconfigured = window->handleResize();

                // presentsWithTransaction handling. CAMetalLayer.presentsWithTransaction
                // synchronizes presentation with Core Animation transactions, which keeps
                // content glued to the window edge during an interactive resize. But
                // Dawn's Metal swapchain has no support for it: it calls a bare
                // [drawable present] with no CATransaction, and presented drawables are
                // only recycled when a transaction commits. During a fullscreen Space
                // animation no per-present transaction commits, so the 3-drawable pool
                // exhausts and the main thread deadlocks inside
                // -[CAMetalLayer nextDrawable] (holding the layer's os_unfair_lock that the
                // compositor's present-completion thread also needs).
                //
                // Therefore presentsWithTransaction is enabled ONLY while NSView.inLiveResize
                // is true (user dragging an edge/corner) — AppKit's modal resize loop commits
                // an implicit transaction every tick, recycling drawables — and never for
                // fullscreen transitions, zoom/maximize, minimize, programmatic resizes, or
                // threaded/embedded mode (present must stay on the main thread). Frames
                // presented around a resize wait for their GPU work first (see
                // Window renderFrame), which also satisfies Apple's scheduled-before-present
                // requirement for presentsWithTransaction.
                impl->updatePresentsWithTransaction(window);

                // Dispatch resize event to callbacks during live resize
                // Note: data1/data2 are the NEW logical window dimensions from SDL
                Event resizeEvent;
                resizeEvent.type = Event::Type::WindowResized;
                resizeEvent.windowID = windowId;
                resizeEvent.window.data1 = event->window.data1;
                resizeEvent.window.data2 = event->window.data2;
#ifdef _WIN32
                PumpRenderScope guard(impl->canRenderInPump, false);
#endif
                window->dispatchEvent(resizeEvent);

#ifdef __APPLE__
                // Render immediately at the new size. AppKit performs interactive
                // live resize AND the animated zoom/maximize (title-bar double-click,
                // Window > Zoom, option-click green button) synchronously inside
                // SDL_PumpEvents, so the main loop is blocked for the whole gesture.
                // Without rendering here the layer keeps showing the last drawable,
                // stretched to the new bounds, until the gesture ends.
                //
                // Render ALL windows to keep animations running in other windows.
                // Skipped when nested inside a render or a user callback (re-entrancy,
                // e.g. setSize() called from an event handler — the main loop renders
                // the new size right after), and in threaded mode where the render
                // thread owns all drawing.
                if (reconfigured && !impl->threaded &&
                    !impl->mainThreadBusy.exchange(true)) {
                    impl->renderAllWindows();
                    impl->lastRenderEnd = std::chrono::steady_clock::now();
                    impl->lastResizeRender = impl->lastRenderEnd;
                    impl->mainThreadBusy = false;
                }
#else
                (void)reconfigured;
#endif
            }
        }

        // Return true to also queue the event for normal processing
        // This ensures the final state is correct after resize completes
        return true;
    }

    // Enable presentsWithTransaction only for the window the user is actively
    // live-resizing; disable it the moment live resize ends. See the comment in
    // eventWatcherCallback for why it must never be on outside live resize.
    void updatePresentsWithTransaction(Window* window) {
        if (pwtWindow && (pwtWindow != window || !pwtWindow->inLiveResize())) {
            pwtWindow->setPresentsWithTransaction(false);
            pwtWindow = nullptr;
        }
        const bool allowed = !isEmbedded && !threaded;
        if (allowed && window->inLiveResize()) {
            window->setPresentsWithTransaction(true);
            pwtWindow = window;
        }
    }

    // Window currently presenting with CAMetalLayer.presentsWithTransaction enabled
    // (non-null only during an interactive live resize)
    Window* pwtWindow = nullptr;

    // WebGPU shared resources
    WGPUInstance instance = nullptr;
    WGPUAdapter adapter = nullptr;
    WGPUDevice device = nullptr;
    WGPUQueue queue = nullptr;

#ifdef MGFX_HAS_GRAPHITE
    // Skia Graphite context (shared across all windows)
    std::unique_ptr<GraphiteContext> graphiteContext;
#endif

    // Windows
    std::vector<std::unique_ptr<Window>> windows;
    std::vector<Window*> windowPtrs;
    std::unordered_map<WindowID, Window*> windowMap;
    size_t pendingDestroyCount = 0;
    // The dirty predicate reads the registry too. Use one lock for both,
    // never held while dispatching callbacks or destroying native windows.
    mutable std::mutex dirtyMutex;
    size_t activeScopes = 0;
    bool draining = false;
    const std::thread::id ownerThread = std::this_thread::get_id();

    // While any scope exists, the registry is append-only. Capture the count
    // once, then fetch by index so callback-driven reallocations are harmless.
    struct WindowScope {
        Impl& impl;
        size_t count;

        explicit WindowScope(Impl& owner) : impl(owner) {
            std::lock_guard lock(impl.dirtyMutex);
            ++impl.activeScopes;
            count = impl.windowPtrs.size();
        }
        ~WindowScope() {
            std::lock_guard lock(impl.dirtyMutex);
            --impl.activeScopes;
        }
        WindowScope(const WindowScope&) = delete;
        WindowScope& operator=(const WindowScope&) = delete;

        template <typename Fn>
        void forEachOpen(Fn&& fn) const {
            for (size_t i = 0; i < count; ++i) {
                Window* window;
                {
                    std::lock_guard lock(impl.dirtyMutex);
                    window = impl.windowPtrs[i];
                }
                if (!window->shouldClose()) fn(window);
            }
        }
    };

    Window* findWindow(WindowID id) const {
        std::lock_guard lock(dirtyMutex);
        auto it = windowMap.find(id);
        return it == windowMap.end() ? nullptr : it->second;
    }

    bool requestClose(WindowID id) {
        std::lock_guard lock(dirtyMutex);
        auto it = windowMap.find(id);
        if (it == windowMap.end() || it->second->shouldClose()) return false;
        it->second->markClosing();
        ++pendingDestroyCount;
        // The registry is in creation order. Parents precede all descendants,
        // so a single forward pass also marks nested popup menus.
        for (auto* child : windowPtrs) {
            auto* parent = child->popupParent();
            if (parent && parent->shouldClose() && !child->shouldClose()) {
                child->markClosing();
                ++pendingDestroyCount;
            }
        }
        return true;
    }

    // Callbacks
    GlobalEventCallback globalEventCallback;

    // Thread state
    // Serialize host start/join operations. The worker never takes this lock:
    // a callback may request a stop while the host is already joining it.
    std::mutex lifecycleMutex;
    std::thread renderThread;
    std::thread::id workerId;  // Protected by dirtyMutex
    std::atomic<bool> threaded{false};
    std::atomic<bool> running{false};
    std::atomic<bool> shouldStop{false};

    // On-demand rendering: condition variable for sleeping when all windows clean
    std::condition_variable dirtyCV;

    // Queue membership is part of the dirtyCV predicate, protected by dirtyMutex.
    std::queue<std::function<void()>> updateQueue;

    // SDL initialized flag
    bool sdlInitialized = false;
    Uint32 sdlSubsystems = 0;  // Track which subsystems we actually initialized
    // Subsystems whose init is put off until the first frame is on screen (see
    // initDeferredSubsystems)
    Uint32 deferredSubsystems = 0;
    // Holding a reference on the process-wide controller registry (mgfx_gamepad.cpp)
    bool gamepadsAcquired = false;

    // Per-context theme override (when set, takes priority over global theme during rendering)
    std::optional<theme::Colors> themeOverride;

    // Embedded mode flag - when true, skip SDL event polling (host app handles events)
    std::atomic<bool> isEmbedded{false};

#ifdef __APPLE__
    // Modal timer for rendering during macOS modal loops (menu tracking, window dragging)
    std::unique_ptr<ModalTimer> modalTimer;

    // Main-thread re-entrancy guard. True while rendering or while running user
    // code (update lambdas, event callbacks). Deliberately NOT held while SDL pumps
    // the Cocoa event loop: AppKit runs modal loops (live resize, animated zoom,
    // menu tracking) inside the pump, and those are exactly when the resize
    // watcher / ModalTimer must be able to render.
    std::atomic<bool> mainThreadBusy{false};

    // When the last frame finished rendering on the main thread (main loop, resize
    // watcher or ModalTimer). The ModalTimer only renders once this is stale, i.e.
    // the main loop is stuck in a modal loop.
    std::chrono::steady_clock::time_point lastRenderEnd{};

    // When the resize watcher last rendered. While resize events are driving frames
    // the ModalTimer stays out of it, so it doesn't add extra frames in the tail of
    // AppKit's zoom animation (after the final setFrame: step) that only compete
    // for drawables with the frames that matter.
    std::chrono::steady_clock::time_point lastResizeRender{};

    struct ScopedBusy {
        std::atomic<bool>& flag;
        bool prev;
        explicit ScopedBusy(std::atomic<bool>& f) : flag(f), prev(f.exchange(true)) {}
        ~ScopedBusy() { flag = prev; }
        ScopedBusy(const ScopedBusy&) = delete;
        ScopedBusy& operator=(const ScopedBusy&) = delete;
    };
#endif

    explicit Impl(const ContextOptions& options = {}) : isEmbedded(options.pluginMode) {
#if defined(MGFX_HAS_GRAPHITE) && !defined(__EMSCRIPTEN__)
        // Bring up the GPU device on a worker while SDL initializes on this
        // thread: neither depends on the other, and SDL's video init dominates
        // (on macOS it is ~100ms of AppKit startup).
        // The worker also builds the system font manager (font enumeration,
        // ~10ms), which practically every first frame with text needs.
        std::thread gpuInit([this] {
            initWebGPU();
            getFontManager();
        });
        initSDL(options);
        gpuInit.join();
        initGraphite();
#elif defined(MGFX_HAS_GRAPHITE)
        initSDL(options);
        initWebGPU();
        initGraphite();
#else
        initSDL(options);
#endif
    }

    ~Impl() {
        cleanup();
    }

    void initSDL(const ContextOptions& options) {
        if (sdlInitialized) return;
        const bool pluginMode = options.pluginMode;

        if (pluginMode) {
            // Prevent SDL from installing signal handlers that conflict with the host
            SDL_SetHint(SDL_HINT_NO_SIGNAL_HANDLERS, "1");
            // Never take mouse buttons from GameController (GCMouse) inside a host:
            // with a GCMouse connected SDL drops the NSEvent button path and sends
            // every click in the host app to its mouse-focus window instead, which
            // for an embedded view means clicks with no window at stale coordinates.
#ifdef SDL_HINT_MAC_USE_GCMOUSE // SDL >= 3.6
            SDL_SetHint(SDL_HINT_MAC_USE_GCMOUSE, "0");
#endif
            // On SDL_MAIN_NEEDED platforms (iOS) SDL_Init refuses to run unless
            // SDL owns main(). We embed into an existing host app, so mark main
            // ready explicitly (no-op elsewhere).
            SDL_SetMainReady();
            sdlSubsystems = SDL_INIT_VIDEO;
        } else {
            sdlSubsystems = SDL_INIT_VIDEO | SDL_INIT_AUDIO;
#if defined(__APPLE__) && !TARGET_OS_IPHONE
            prewarmCoreAudio();
#endif
        }

        if (options.enableGamepads.value_or(!pluginMode)) {
            // Enumerating HID devices and game controllers takes ~20ms that
            // nothing needs before the first frame; connected devices are
            // announced through the usual added events once this is initialized.
            deferredSubsystems = SDL_INIT_JOYSTICK | SDL_INIT_GAMEPAD;
            // SDL drops controller input while none of its windows has the
            // keyboard focus. A plugin's view is a child of the host's window,
            // whose focus SDL doesn't see, so there it would drop everything.
            if (pluginMode || options.gamepadBackgroundInput) {
                SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
            }
        }

        SDL_Init(sdlSubsystems);
        // Register event watcher for live resize handling
        SDL_AddEventWatch(&Impl::eventWatcherCallback, this);
        sdlInitialized = true;
    }

    // Main thread only (joystick init attaches to the calling thread's run loop
    // on macOS). Called once the first frame has been presented.
    void initDeferredSubsystems() {
        if (!deferredSubsystems || !sdlInitialized) return;
        const Uint32 flags = deferredSubsystems;
        deferredSubsystems = 0;
        if (SDL_InitSubSystem(flags)) {
            sdlSubsystems |= flags;
            if (flags & SDL_INIT_GAMEPAD) {
                detail::gamepadsAcquire();
                gamepadsAcquired = true;
            }
        } else {
            log::warn("MGFX: Failed to initialize input devices: {}", SDL_GetError());
        }
    }

    void initWebGPU() {
        MGFX_TRACE_SCOPE("mgfx.gpu", "initWebGPU");
        // Serialize WebGPU init — the async callbacks write to file-scope globals
        std::lock_guard<std::mutex> initLock(g_webgpuInitMutex);

#ifdef _WIN32
        // Check for Remote Desktop early - WebGPU/Dawn crashes without GPU access
        if (isRemoteDesktopSession()) {
            log::error("MGFX: Remote Desktop session detected");
            log::error("MGFX: WebGPU requires direct GPU access which is not available over Remote Desktop");
            log::error("MGFX: Please run this application locally or use a remote solution with GPU passthrough (e.g., Parsec, Moonlight)");
            // Don't attempt to initialize Dawn - it will crash without GPU access
            return;
        }
#endif

#ifdef MGFX_HAS_GRAPHITE
#ifndef __EMSCRIPTEN__
        // Initialize Dawn's proc table for native Dawn usage
        dawnProcSetProcs(&dawn::native::GetProcs());

        // Create instance with TimedWaitAny feature for Graphite
        WGPUInstanceDescriptor instanceDesc = {};
        WGPUInstanceFeatureName timedWaitAnyFeature = WGPUInstanceFeatureName_TimedWaitAny;
        instanceDesc.requiredFeatureCount = 1;
        instanceDesc.requiredFeatures = &timedWaitAnyFeature;
        instance = wgpuCreateInstance(&instanceDesc);
#else
        // Browser WebGPU: import the device the page acquired (see the
        // EM_JS helpers at the top of this file).
        // A program linked with JSPI (or Asyncify) can wait on a future, as the
        // native examples do for GPU readbacks; without it the request is refused.
        WGPUInstanceDescriptor instanceDesc = {};
        WGPUInstanceFeatureName timedWaitAnyFeature = WGPUInstanceFeatureName_TimedWaitAny;
        if (emscripten_has_asyncify()) {
            instanceDesc.requiredFeatureCount = 1;
            instanceDesc.requiredFeatures = &timedWaitAnyFeature;
        }
        instance = wgpuCreateInstance(&instanceDesc);
        if (!instance) {
            log::error("MGFX: Could not create WebGPU instance");
            return;
        }
        adapter = mgfxImportPreinitializedAdapter(instance);  // optional on the web
        device = mgfxImportPreinitializedDevice(instance);
        if (!device) {
            log::error("MGFX: No WebGPU device. The page must set "
                       "Module.preinitializedWebGPUDevice before the module runs "
                       "(wasm/mgfx_pre.js does this unless the browser has no WebGPU)");
            return;
        }
        queue = wgpuDeviceGetQueue(device);
        return;
#endif
#else
        // Create instance
        instance = wgpuCreateInstance(nullptr);
#endif
        if (!instance) {
            log::error("MGFX: Could not create WebGPU instance");
            return;
        }

        // Request adapter (without compatible surface - we'll configure per-window)
        WGPURequestAdapterOptions adapterOpts = {};

        g_requestedAdapter = nullptr;
        g_adapterRequestComplete = false;
        WGPURequestAdapterCallbackInfo adapterCbInfo = {};
        adapterCbInfo.mode = WGPUCallbackMode_AllowProcessEvents;
        adapterCbInfo.callback = onAdapterRequestEnded;
        wgpuInstanceRequestAdapter(instance, &adapterOpts, adapterCbInfo);
        while (!g_adapterRequestComplete) {
            wgpuInstanceProcessEvents(instance);
        }
        adapter = g_requestedAdapter;

        if (!adapter) {
            log::error("MGFX: Failed to acquire WebGPU adapter - GPU may not be available");
#ifdef _WIN32
            if (isRemoteDesktopSession()) {
                log::error("MGFX: Remote Desktop detected - WebGPU requires direct GPU access");
                log::error("MGFX: Please run this application locally or use a remote desktop solution with GPU passthrough");
            }
#endif
            return;
        }

        // Request device
        WGPUDeviceDescriptor deviceDesc = {};
        deviceDesc.label = toStringView("MGFX Device");
        deviceDesc.defaultQueue.label = toStringView("MGFX Queue");

#if defined(__APPLE__) && TARGET_OS_SIMULATOR
        // iOS simulator: Dawn's Metal backend conservatively defaults
        // disable_base_instance/disable_base_vertex ON (the MTLFeatureSet
        // iOS_GPUFamily3 check fails under the simulator), but Skia Graphite
        // records draws with non-zero firstInstance — every command buffer then
        // fails validation ("First instance (N) must be zero") and windows
        // render black. The simulator executes on the host GPU, which supports
        // baseInstance/baseVertex, so force the toggles off there.
        WGPUDawnTogglesDescriptor simToggles = {};
        static const char *kSimDisabledToggles[] = {"disable_base_instance", "disable_base_vertex"};
        simToggles.chain.sType = WGPUSType_DawnTogglesDescriptor;
        simToggles.disabledToggleCount = 2;
        simToggles.disabledToggles = kSimDisabledToggles;
        deviceDesc.nextInChain = &simToggles.chain;
#endif

        WGPUUncapturedErrorCallbackInfo errorCbInfo = {};
        errorCbInfo.callback = onDeviceError;
        deviceDesc.uncapturedErrorCallbackInfo = errorCbInfo;

        // Opt into IOSurface-based shared-texture-memory on macOS so that apps
        // (e.g. filament_demo) can bridge a third-party renderer's MTLTexture
        // into MGFX/Skia/Dawn without copies. Adapter is queried first because
        // the feature isn't universal.
#ifdef __APPLE__
        std::vector<WGPUFeatureName> requiredFeatures;
        if (wgpuAdapterHasFeature(adapter, WGPUFeatureName_SharedTextureMemoryIOSurface)) {
            requiredFeatures.push_back(WGPUFeatureName_SharedTextureMemoryIOSurface);
        }
        // Required by SharedTextureMemory's EndAccess to return a Metal fence
        // (MTLSharedEvent) describing when WGPU's pending writes/reads have
        // completed — Dawn won't allow EndAccess on an IOSurface STM without it.
        if (wgpuAdapterHasFeature(adapter, WGPUFeatureName_SharedFenceMTLSharedEvent)) {
            requiredFeatures.push_back(WGPUFeatureName_SharedFenceMTLSharedEvent);
        }
        if (!requiredFeatures.empty()) {
            deviceDesc.requiredFeatures = requiredFeatures.data();
            deviceDesc.requiredFeatureCount = requiredFeatures.size();
        }
#endif

        g_requestedDevice = nullptr;
        g_deviceRequestComplete = false;
        WGPURequestDeviceCallbackInfo deviceCbInfo = {};
        deviceCbInfo.mode = WGPUCallbackMode_AllowProcessEvents;
        deviceCbInfo.callback = onDeviceRequestEnded;
        wgpuAdapterRequestDevice(adapter, &deviceDesc, deviceCbInfo);
        while (!g_deviceRequestComplete) {
            wgpuInstanceProcessEvents(instance);
        }
        device = g_requestedDevice;

        if (!device) {
            log::error("MGFX: Failed to acquire WebGPU device");
            return;
        }

        queue = wgpuDeviceGetQueue(device);
    }

#ifdef MGFX_HAS_GRAPHITE
    void initGraphite() {
        if (!instance || !device || !queue) {
            log::error("MGFX: Cannot initialize Graphite - WebGPU not ready");
            return;
        }

        graphiteContext = GraphiteContext::Create(instance, device, queue);
        if (!graphiteContext) {
            log::error("MGFX: Failed to create Skia Graphite context");
        }
    }
#endif

    void cleanup() {
        if (sdlInitialized) SDL_RemoveEventWatch(&Impl::eventWatcherCallback, this);
        draining = true;
        windowPtrs.clear();
        windowMap.clear();
        // SDL destroys popup children with their parent. Retire children first.
        while (!windows.empty()) windows.pop_back();

#ifdef MGFX_HAS_GRAPHITE
        // Release Graphite context before WebGPU resources
        graphiteContext.reset();
#endif

        // Release WebGPU resources
        if (device) wgpuDeviceRelease(device);
        if (adapter) wgpuAdapterRelease(adapter);
        if (instance) wgpuInstanceRelease(instance);

        device = nullptr;
        adapter = nullptr;
        instance = nullptr;

        // Quit SDL subsystems (not SDL_Quit which ignores refcounts and kills
        // SDL for all instances sharing this dylib)
        if (gamepadsAcquired) {
            detail::gamepadsRelease();
            gamepadsAcquired = false;
        }
        if (sdlInitialized) {
            SDL_QuitSubSystem(sdlSubsystems);
            sdlInitialized = false;
        }
    }

    Window* createWindowInternal(Context& ctx, const Config& config) {
        WindowScope scope(*this);
        if (config.popup && config.parent) {
            std::lock_guard lock(dirtyMutex);
            if (std::find(windowPtrs.begin(), windowPtrs.end(), config.parent) == windowPtrs.end()
                || config.parent->shouldClose()) return nullptr;
        }
        auto window = std::unique_ptr<Window>(new Window(ctx, config));
        Window* ptr = window.get();
        if (!ptr->id()) return nullptr;

        std::lock_guard lock(dirtyMutex);
        if (auto* parent = ptr->popupParent(); parent && parent->shouldClose()) return nullptr;
        windowMap[ptr->id()] = ptr;
        windowPtrs.push_back(ptr);
        windows.push_back(std::move(window));

        // If attached to a native view, we're in embedded mode - host handles events
        if (config.nativeView != nullptr) {
            isEmbedded = true;
        }

        dirtyCV.notify_one();
        return ptr;
    }

    void processUpdates() {
        MGFX_TRACE_SCOPE("mgfx.updates", "processUpdates");
        std::queue<std::function<void()>> pending;
        {
            MGFX_TRACE_SCOPE("mgfx.updates", "acquireLock");
            std::lock_guard lock(dirtyMutex);
            std::swap(pending, updateQueue);
        }
        while (!pending.empty()) {
            MGFX_TRACE_SCOPE("mgfx.updates", "executeUpdate");
            WindowScope scope(*this);
            pending.front()();
            pending.pop();
        }
    }

    void processPendingDestructions(bool standalone = false) {
        if (std::this_thread::get_id() != ownerThread) return;
#ifdef __APPLE__
        ScopedBusy busy(mainThreadBusy);
#endif

        std::vector<std::unique_ptr<Window>> retired;
        {
            std::lock_guard lock(dirtyMutex);
            if (draining || activeScopes || !pendingDestroyCount) return;
            retired.reserve(pendingDestroyCount);
            draining = true;
            for (auto& window : windows) {
                if (!window->shouldClose()) continue;
                if (pwtWindow == window.get()) pwtWindow = nullptr;
                windowMap.erase(window->id());
                retired.push_back(std::move(window));
            }
            std::erase(windows, nullptr);
            std::erase_if(windowPtrs, [](Window* w) { return w->shouldClose(); });
            pendingDestroyCount = 0;
        }

        // Children must go first. Native teardown can enqueue another batch.
        while (!retired.empty()) retired.pop_back();
        std::lock_guard lock(dirtyMutex);
        draining = false;
        if (standalone && windows.empty()) shouldStop = true;
    }

    bool pollEvent(SDL_Event* event, [[maybe_unused]] bool allowLiveRender) {
#ifdef _WIN32
        if (allowLiveRender && !isEmbedded && !threaded && SDL_IsMainThread()) {
            PumpRenderScope scope(canRenderInPump, true);
            return SDL_PollEvent(event);
        }
#endif
        return SDL_PollEvent(event);
    }

    void processEvents(bool allowLiveRender = false) {
        MGFX_TRACE_SCOPE("mgfx.events", "processEvents");
        SDL_Event sdlEvent;
        while (pollEvent(&sdlEvent, allowLiveRender)) {
#ifdef __APPLE__
            // Dispatching runs user callbacks; don't let a nested resize render
            // interrupt them (the pump itself, inside SDL_PollEvent, stays unguarded)
            ScopedBusy busy(mainThreadBusy);
#endif
            WindowScope scope(*this);
            Event event = {};
            event.timestamp = sdlEvent.common.timestamp;
            bool shouldDispatch = true;
            Window* targetWindow = nullptr;

            // Determine target window for window-specific events
            WindowID eventWindowId = 0;

            switch (sdlEvent.type) {
                // ============ Application Events ============
                case SDL_EVENT_QUIT:
                    event.type = Event::Type::Quit;
                    shouldStop = true;
                    break;

                case SDL_EVENT_TERMINATING:
                    event.type = Event::Type::Terminating;
                    break;

                case SDL_EVENT_LOW_MEMORY:
                    event.type = Event::Type::LowMemory;
                    break;

                case SDL_EVENT_WILL_ENTER_BACKGROUND:
                    event.type = Event::Type::WillEnterBackground;
                    break;

                case SDL_EVENT_DID_ENTER_BACKGROUND:
                    event.type = Event::Type::DidEnterBackground;
                    break;

                case SDL_EVENT_WILL_ENTER_FOREGROUND:
                    event.type = Event::Type::WillEnterForeground;
                    break;

                case SDL_EVENT_DID_ENTER_FOREGROUND:
                    event.type = Event::Type::DidEnterForeground;
                    break;

                case SDL_EVENT_LOCALE_CHANGED:
                    event.type = Event::Type::LocaleChanged;
                    break;

                case SDL_EVENT_SYSTEM_THEME_CHANGED:
                    event.type = Event::Type::SystemThemeChanged;
                    event.systemTheme.theme = sdlThemeToMgfx(SDL_GetSystemTheme());
                    break;

                // ============ Display Events ============
                case SDL_EVENT_DISPLAY_ADDED:
                    event.type = Event::Type::DisplayAdded;
                    event.display.displayID = sdlEvent.display.displayID;
                    break;

                case SDL_EVENT_DISPLAY_REMOVED:
                    event.type = Event::Type::DisplayRemoved;
                    event.display.displayID = sdlEvent.display.displayID;
                    break;

                case SDL_EVENT_DISPLAY_MOVED:
                    event.type = Event::Type::DisplayMoved;
                    event.display.displayID = sdlEvent.display.displayID;
                    break;

                case SDL_EVENT_DISPLAY_ORIENTATION:
                    event.type = Event::Type::DisplayOrientation;
                    event.display.displayID = sdlEvent.display.displayID;
                    event.display.orientation = static_cast<DisplayOrientation>(sdlEvent.display.data1);
                    break;

                case SDL_EVENT_DISPLAY_CONTENT_SCALE_CHANGED:
                    event.type = Event::Type::DisplayContentScaleChanged;
                    event.display.displayID = sdlEvent.display.displayID;
                    break;

                // ============ Window Events ============
                case SDL_EVENT_WINDOW_SHOWN:
                    event.type = Event::Type::WindowShown;
                    eventWindowId = sdlEvent.window.windowID;
                    break;

                case SDL_EVENT_WINDOW_HIDDEN:
                    event.type = Event::Type::WindowHidden;
                    eventWindowId = sdlEvent.window.windowID;
                    break;

                case SDL_EVENT_WINDOW_EXPOSED:
                    event.type = Event::Type::WindowExposed;
                    eventWindowId = sdlEvent.window.windowID;
                    break;

                case SDL_EVENT_WINDOW_MOVED:
                    event.type = Event::Type::WindowMoved;
                    eventWindowId = sdlEvent.window.windowID;
                    event.window.data1 = sdlEvent.window.data1;
                    event.window.data2 = sdlEvent.window.data2;
                    break;

                case SDL_EVENT_WINDOW_RESIZED:
                    event.type = Event::Type::WindowResized;
                    eventWindowId = sdlEvent.window.windowID;
                    event.window.data1 = sdlEvent.window.data1;
                    event.window.data2 = sdlEvent.window.data2;
                    // Note: handleResize() is called by the event watcher callback
                    // during live resize, so we don't call it here to avoid double-handling
                    break;

                case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
                    event.type = Event::Type::WindowPixelSizeChanged;
                    eventWindowId = sdlEvent.window.windowID;
                    event.window.data1 = sdlEvent.window.data1;
                    event.window.data2 = sdlEvent.window.data2;
                    // Note: handleResize() is called by the event watcher callback
                    // during live resize, so we don't call it here to avoid double-handling
                    break;

                case SDL_EVENT_WINDOW_MINIMIZED:
                    event.type = Event::Type::WindowMinimized;
                    eventWindowId = sdlEvent.window.windowID;
                    break;

                case SDL_EVENT_WINDOW_MAXIMIZED:
                    event.type = Event::Type::WindowMaximized;
                    eventWindowId = sdlEvent.window.windowID;
                    break;

                case SDL_EVENT_WINDOW_RESTORED:
                    event.type = Event::Type::WindowRestored;
                    eventWindowId = sdlEvent.window.windowID;
                    break;

                case SDL_EVENT_WINDOW_MOUSE_ENTER:
                    event.type = Event::Type::WindowMouseEnter;
                    eventWindowId = sdlEvent.window.windowID;
                    break;

                case SDL_EVENT_WINDOW_MOUSE_LEAVE:
                    event.type = Event::Type::WindowMouseLeave;
                    eventWindowId = sdlEvent.window.windowID;
                    break;

                case SDL_EVENT_WINDOW_FOCUS_GAINED:
                    event.type = Event::Type::WindowFocusGained;
                    eventWindowId = sdlEvent.window.windowID;
                    break;

                case SDL_EVENT_WINDOW_FOCUS_LOST:
                    event.type = Event::Type::WindowFocusLost;
                    eventWindowId = sdlEvent.window.windowID;
                    break;

                case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
                    event.type = Event::Type::WindowCloseRequested;
                    eventWindowId = sdlEvent.window.windowID;
                    if (!requestClose(eventWindowId)) continue;
                    break;

                case SDL_EVENT_WINDOW_DISPLAY_CHANGED:
                    event.type = Event::Type::WindowDisplayChanged;
                    eventWindowId = sdlEvent.window.windowID;
                    event.window.data1 = sdlEvent.window.data1;
                    break;

                case SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED:
                    event.type = Event::Type::WindowDisplayScaleChanged;
                    eventWindowId = sdlEvent.window.windowID;
                    break;

                case SDL_EVENT_WINDOW_OCCLUDED:
                    event.type = Event::Type::WindowOccluded;
                    eventWindowId = sdlEvent.window.windowID;
                    break;

                case SDL_EVENT_WINDOW_ENTER_FULLSCREEN:
                    event.type = Event::Type::WindowEnterFullscreen;
                    eventWindowId = sdlEvent.window.windowID;
                    break;

                case SDL_EVENT_WINDOW_LEAVE_FULLSCREEN:
                    event.type = Event::Type::WindowLeaveFullscreen;
                    eventWindowId = sdlEvent.window.windowID;
                    break;

                case SDL_EVENT_WINDOW_DESTROYED:
                    event.type = Event::Type::WindowDestroyed;
                    eventWindowId = sdlEvent.window.windowID;
                    break;

                // ============ Keyboard Events ============
                case SDL_EVENT_KEY_DOWN:
                case SDL_EVENT_KEY_UP:
                    event.type = (sdlEvent.type == SDL_EVENT_KEY_DOWN) ? Event::Type::KeyDown : Event::Type::KeyUp;
                    eventWindowId = sdlEvent.key.windowID;
                    event.key.keyboardID = sdlEvent.key.which;
                    event.key.scancode = sdlEvent.key.scancode;
                    event.key.keycode = sdlEvent.key.key;
                    event.key.mod = static_cast<KeyMod>(sdlEvent.key.mod);
                    event.key.raw = sdlEvent.key.raw;
                    event.key.down = sdlEvent.key.down;
                    event.key.repeat = sdlEvent.key.repeat;
                    break;

                case SDL_EVENT_TEXT_EDITING:
                    event.type = Event::Type::TextEditing;
                    eventWindowId = sdlEvent.edit.windowID;
                    event.edit.text = sdlEvent.edit.text;
                    event.edit.start = sdlEvent.edit.start;
                    event.edit.length = sdlEvent.edit.length;
                    break;

                case SDL_EVENT_TEXT_INPUT:
                    event.type = Event::Type::TextInput;
                    eventWindowId = sdlEvent.text.windowID;
                    event.text.text = sdlEvent.text.text;
                    break;

                case SDL_EVENT_KEYMAP_CHANGED:
                    event.type = Event::Type::KeymapChanged;
                    break;

                case SDL_EVENT_KEYBOARD_ADDED:
                    event.type = Event::Type::KeyboardAdded;
                    event.kdevice.keyboardID = sdlEvent.kdevice.which;
                    break;

                case SDL_EVENT_KEYBOARD_REMOVED:
                    event.type = Event::Type::KeyboardRemoved;
                    event.kdevice.keyboardID = sdlEvent.kdevice.which;
                    break;

                // ============ Mouse Events ============
                case SDL_EVENT_MOUSE_MOTION:
                    event.type = Event::Type::MouseMotion;
                    eventWindowId = sdlEvent.motion.windowID;
                    event.motion.mouseID = sdlEvent.motion.which;
                    event.motion.state = static_cast<MouseButton>(sdlEvent.motion.state);
                    event.motion.x = sdlEvent.motion.x;
                    event.motion.y = sdlEvent.motion.y;
                    event.motion.xrel = sdlEvent.motion.xrel;
                    event.motion.yrel = sdlEvent.motion.yrel;
                    break;

                case SDL_EVENT_MOUSE_BUTTON_DOWN:
                case SDL_EVENT_MOUSE_BUTTON_UP:
                    event.type = (sdlEvent.type == SDL_EVENT_MOUSE_BUTTON_DOWN) ? Event::Type::MouseButtonDown : Event::Type::MouseButtonUp;
                    eventWindowId = sdlEvent.button.windowID;
                    event.button.mouseID = sdlEvent.button.which;
                    event.button.button = sdlEvent.button.button;
                    event.button.down = sdlEvent.button.down;
                    event.button.clicks = sdlEvent.button.clicks;
                    event.button.x = sdlEvent.button.x;
                    event.button.y = sdlEvent.button.y;
                    break;

                case SDL_EVENT_MOUSE_WHEEL:
                    event.type = Event::Type::MouseWheel;
                    eventWindowId = sdlEvent.wheel.windowID;
                    event.wheel.mouseID = sdlEvent.wheel.which;
                    event.wheel.x = sdlEvent.wheel.x;
                    event.wheel.y = sdlEvent.wheel.y;
                    event.wheel.mouseX = sdlEvent.wheel.mouse_x;
                    event.wheel.mouseY = sdlEvent.wheel.mouse_y;
                    event.wheel.flipped = (sdlEvent.wheel.direction == SDL_MOUSEWHEEL_FLIPPED);
                    break;

                case SDL_EVENT_MOUSE_ADDED:
                    event.type = Event::Type::MouseAdded;
                    event.mdevice.mouseID = sdlEvent.mdevice.which;
                    break;

                case SDL_EVENT_MOUSE_REMOVED:
                    event.type = Event::Type::MouseRemoved;
                    event.mdevice.mouseID = sdlEvent.mdevice.which;
                    break;

                // ============ Touch Events ============
                case SDL_EVENT_FINGER_DOWN:
                    event.type = Event::Type::FingerDown;
                    eventWindowId = sdlEvent.tfinger.windowID;
                    event.finger.touchID = sdlEvent.tfinger.touchID;
                    event.finger.fingerID = sdlEvent.tfinger.fingerID;
                    event.finger.x = sdlEvent.tfinger.x;
                    event.finger.y = sdlEvent.tfinger.y;
                    event.finger.dx = sdlEvent.tfinger.dx;
                    event.finger.dy = sdlEvent.tfinger.dy;
                    event.finger.pressure = sdlEvent.tfinger.pressure;
                    break;

                case SDL_EVENT_FINGER_UP:
                    event.type = Event::Type::FingerUp;
                    eventWindowId = sdlEvent.tfinger.windowID;
                    event.finger.touchID = sdlEvent.tfinger.touchID;
                    event.finger.fingerID = sdlEvent.tfinger.fingerID;
                    event.finger.x = sdlEvent.tfinger.x;
                    event.finger.y = sdlEvent.tfinger.y;
                    event.finger.dx = sdlEvent.tfinger.dx;
                    event.finger.dy = sdlEvent.tfinger.dy;
                    event.finger.pressure = sdlEvent.tfinger.pressure;
                    break;

                case SDL_EVENT_FINGER_MOTION:
                    event.type = Event::Type::FingerMotion;
                    eventWindowId = sdlEvent.tfinger.windowID;
                    event.finger.touchID = sdlEvent.tfinger.touchID;
                    event.finger.fingerID = sdlEvent.tfinger.fingerID;
                    event.finger.x = sdlEvent.tfinger.x;
                    event.finger.y = sdlEvent.tfinger.y;
                    event.finger.dx = sdlEvent.tfinger.dx;
                    event.finger.dy = sdlEvent.tfinger.dy;
                    event.finger.pressure = sdlEvent.tfinger.pressure;
                    break;

                case SDL_EVENT_FINGER_CANCELED:
                    event.type = Event::Type::FingerCanceled;
                    eventWindowId = sdlEvent.tfinger.windowID;
                    event.finger.touchID = sdlEvent.tfinger.touchID;
                    event.finger.fingerID = sdlEvent.tfinger.fingerID;
                    break;

#ifndef __EMSCRIPTEN__
                // ============ Pinch Events ============
                // Note: Not available in Emscripten SDL3 port
                case SDL_EVENT_PINCH_BEGIN:
                    event.type = Event::Type::PinchBegin;
                    eventWindowId = sdlEvent.pinch.windowID;
                    event.pinch.scale = sdlEvent.pinch.scale;
                    break;

                case SDL_EVENT_PINCH_UPDATE:
                    event.type = Event::Type::PinchUpdate;
                    eventWindowId = sdlEvent.pinch.windowID;
                    event.pinch.scale = sdlEvent.pinch.scale;
                    break;

                case SDL_EVENT_PINCH_END:
                    event.type = Event::Type::PinchEnd;
                    eventWindowId = sdlEvent.pinch.windowID;
                    event.pinch.scale = sdlEvent.pinch.scale;
                    break;
#endif

                // ============ Pen Events ============
                case SDL_EVENT_PEN_PROXIMITY_IN:
                    event.type = Event::Type::PenProximityIn;
                    eventWindowId = sdlEvent.pproximity.windowID;
                    event.penProximity.penID = sdlEvent.pproximity.which;
                    break;

                case SDL_EVENT_PEN_PROXIMITY_OUT:
                    event.type = Event::Type::PenProximityOut;
                    eventWindowId = sdlEvent.pproximity.windowID;
                    event.penProximity.penID = sdlEvent.pproximity.which;
                    break;

                case SDL_EVENT_PEN_DOWN:
                case SDL_EVENT_PEN_UP:
                    event.type = (sdlEvent.type == SDL_EVENT_PEN_DOWN) ? Event::Type::PenDown : Event::Type::PenUp;
                    eventWindowId = sdlEvent.ptouch.windowID;
                    event.penTouch.penID = sdlEvent.ptouch.which;
                    event.penTouch.state = static_cast<PenInput>(sdlEvent.ptouch.pen_state);
                    event.penTouch.x = sdlEvent.ptouch.x;
                    event.penTouch.y = sdlEvent.ptouch.y;
                    event.penTouch.eraser = sdlEvent.ptouch.eraser;
                    event.penTouch.down = sdlEvent.ptouch.down;
                    break;

                case SDL_EVENT_PEN_MOTION:
                    event.type = Event::Type::PenMotion;
                    eventWindowId = sdlEvent.pmotion.windowID;
                    event.penMotion.penID = sdlEvent.pmotion.which;
                    event.penMotion.state = static_cast<PenInput>(sdlEvent.pmotion.pen_state);
                    event.penMotion.x = sdlEvent.pmotion.x;
                    event.penMotion.y = sdlEvent.pmotion.y;
                    break;

                case SDL_EVENT_PEN_BUTTON_DOWN:
                case SDL_EVENT_PEN_BUTTON_UP:
                    event.type = (sdlEvent.type == SDL_EVENT_PEN_BUTTON_DOWN) ? Event::Type::PenButtonDown : Event::Type::PenButtonUp;
                    eventWindowId = sdlEvent.pbutton.windowID;
                    event.penButton.penID = sdlEvent.pbutton.which;
                    event.penButton.state = static_cast<PenInput>(sdlEvent.pbutton.pen_state);
                    event.penButton.x = sdlEvent.pbutton.x;
                    event.penButton.y = sdlEvent.pbutton.y;
                    event.penButton.button = sdlEvent.pbutton.button;
                    event.penButton.down = sdlEvent.pbutton.down;
                    break;

                case SDL_EVENT_PEN_AXIS:
                    event.type = Event::Type::PenAxis;
                    eventWindowId = sdlEvent.paxis.windowID;
                    event.penAxis.penID = sdlEvent.paxis.which;
                    event.penAxis.state = static_cast<PenInput>(sdlEvent.paxis.pen_state);
                    event.penAxis.x = sdlEvent.paxis.x;
                    event.penAxis.y = sdlEvent.paxis.y;
                    event.penAxis.axis = static_cast<mgfx::PenAxis>(sdlEvent.paxis.axis);
                    event.penAxis.value = sdlEvent.paxis.value;
                    break;

                // ============ Joystick Events ============
                case SDL_EVENT_JOYSTICK_AXIS_MOTION:
                    event.type = Event::Type::JoystickAxisMotion;
                    event.jaxis.joystickID = sdlEvent.jaxis.which;
                    event.jaxis.axis = sdlEvent.jaxis.axis;
                    event.jaxis.value = sdlEvent.jaxis.value;
                    break;

                case SDL_EVENT_JOYSTICK_BALL_MOTION:
                    event.type = Event::Type::JoystickBallMotion;
                    event.jball.joystickID = sdlEvent.jball.which;
                    event.jball.ball = sdlEvent.jball.ball;
                    event.jball.xrel = sdlEvent.jball.xrel;
                    event.jball.yrel = sdlEvent.jball.yrel;
                    break;

                case SDL_EVENT_JOYSTICK_HAT_MOTION:
                    event.type = Event::Type::JoystickHatMotion;
                    event.jhat.joystickID = sdlEvent.jhat.which;
                    event.jhat.hat = sdlEvent.jhat.hat;
                    event.jhat.value = static_cast<HatPosition>(sdlEvent.jhat.value);
                    break;

                case SDL_EVENT_JOYSTICK_BUTTON_DOWN:
                case SDL_EVENT_JOYSTICK_BUTTON_UP:
                    event.type = (sdlEvent.type == SDL_EVENT_JOYSTICK_BUTTON_DOWN) ? Event::Type::JoystickButtonDown : Event::Type::JoystickButtonUp;
                    event.jbutton.joystickID = sdlEvent.jbutton.which;
                    event.jbutton.button = sdlEvent.jbutton.button;
                    event.jbutton.down = sdlEvent.jbutton.down;
                    break;

                case SDL_EVENT_JOYSTICK_ADDED:
                    detail::gamepadsSync();  // open it before anyone hears of it
                    event.type = Event::Type::JoystickAdded;
                    event.jdevice.joystickID = sdlEvent.jdevice.which;
                    break;

                case SDL_EVENT_JOYSTICK_REMOVED:
                    event.type = Event::Type::JoystickRemoved;
                    event.jdevice.joystickID = sdlEvent.jdevice.which;
                    break;

                case SDL_EVENT_JOYSTICK_BATTERY_UPDATED:
                    event.type = Event::Type::JoystickBatteryUpdated;
                    event.jbattery.joystickID = sdlEvent.jbattery.which;
                    event.jbattery.state = sdlEvent.jbattery.state;
                    event.jbattery.percent = sdlEvent.jbattery.percent;
                    break;

                // ============ Gamepad Events ============
                case SDL_EVENT_GAMEPAD_AXIS_MOTION:
                    event.type = Event::Type::GamepadAxisMotion;
                    event.gaxis.gamepadID = sdlEvent.gaxis.which;
                    event.gaxis.axis = static_cast<GamepadAxis>(sdlEvent.gaxis.axis);
                    event.gaxis.value = sdlEvent.gaxis.value;
                    break;

                case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
                case SDL_EVENT_GAMEPAD_BUTTON_UP:
                    event.type = (sdlEvent.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) ? Event::Type::GamepadButtonDown : Event::Type::GamepadButtonUp;
                    event.gbutton.gamepadID = sdlEvent.gbutton.which;
                    event.gbutton.button = static_cast<GamepadButton>(sdlEvent.gbutton.button);
                    event.gbutton.down = sdlEvent.gbutton.down;
                    break;

                case SDL_EVENT_GAMEPAD_ADDED:
                    detail::gamepadsSync();
                    event.type = Event::Type::GamepadAdded;
                    event.gdevice.gamepadID = sdlEvent.gdevice.which;
                    break;

                case SDL_EVENT_GAMEPAD_REMOVED:
                    event.type = Event::Type::GamepadRemoved;
                    event.gdevice.gamepadID = sdlEvent.gdevice.which;
                    break;

                case SDL_EVENT_GAMEPAD_REMAPPED:
                    event.type = Event::Type::GamepadRemapped;
                    event.gdevice.gamepadID = sdlEvent.gdevice.which;
                    break;

                case SDL_EVENT_GAMEPAD_TOUCHPAD_DOWN:
                    event.type = Event::Type::GamepadTouchpadDown;
                    event.gtouchpad.gamepadID = sdlEvent.gtouchpad.which;
                    event.gtouchpad.touchpad = sdlEvent.gtouchpad.touchpad;
                    event.gtouchpad.finger = sdlEvent.gtouchpad.finger;
                    event.gtouchpad.x = sdlEvent.gtouchpad.x;
                    event.gtouchpad.y = sdlEvent.gtouchpad.y;
                    event.gtouchpad.pressure = sdlEvent.gtouchpad.pressure;
                    break;

                case SDL_EVENT_GAMEPAD_TOUCHPAD_MOTION:
                    event.type = Event::Type::GamepadTouchpadMotion;
                    event.gtouchpad.gamepadID = sdlEvent.gtouchpad.which;
                    event.gtouchpad.touchpad = sdlEvent.gtouchpad.touchpad;
                    event.gtouchpad.finger = sdlEvent.gtouchpad.finger;
                    event.gtouchpad.x = sdlEvent.gtouchpad.x;
                    event.gtouchpad.y = sdlEvent.gtouchpad.y;
                    event.gtouchpad.pressure = sdlEvent.gtouchpad.pressure;
                    break;

                case SDL_EVENT_GAMEPAD_TOUCHPAD_UP:
                    event.type = Event::Type::GamepadTouchpadUp;
                    event.gtouchpad.gamepadID = sdlEvent.gtouchpad.which;
                    event.gtouchpad.touchpad = sdlEvent.gtouchpad.touchpad;
                    event.gtouchpad.finger = sdlEvent.gtouchpad.finger;
                    event.gtouchpad.x = sdlEvent.gtouchpad.x;
                    event.gtouchpad.y = sdlEvent.gtouchpad.y;
                    event.gtouchpad.pressure = sdlEvent.gtouchpad.pressure;
                    break;

                case SDL_EVENT_GAMEPAD_SENSOR_UPDATE:
                    event.type = Event::Type::GamepadSensorUpdate;
                    event.gsensor.gamepadID = sdlEvent.gsensor.which;
                    event.gsensor.sensor = sdlEvent.gsensor.sensor;
                    event.gsensor.data[0] = sdlEvent.gsensor.data[0];
                    event.gsensor.data[1] = sdlEvent.gsensor.data[1];
                    event.gsensor.data[2] = sdlEvent.gsensor.data[2];
                    event.gsensor.sensorTimestamp = sdlEvent.gsensor.sensor_timestamp;
                    break;

                // ============ Audio Device Events ============
                case SDL_EVENT_AUDIO_DEVICE_ADDED:
                    event.type = Event::Type::AudioDeviceAdded;
                    event.adevice.audioDeviceID = sdlEvent.adevice.which;
                    event.adevice.recording = sdlEvent.adevice.recording;
                    break;

                case SDL_EVENT_AUDIO_DEVICE_REMOVED:
                    event.type = Event::Type::AudioDeviceRemoved;
                    event.adevice.audioDeviceID = sdlEvent.adevice.which;
                    event.adevice.recording = sdlEvent.adevice.recording;
                    break;

                case SDL_EVENT_AUDIO_DEVICE_FORMAT_CHANGED:
                    event.type = Event::Type::AudioDeviceFormatChanged;
                    event.adevice.audioDeviceID = sdlEvent.adevice.which;
                    event.adevice.recording = sdlEvent.adevice.recording;
                    break;

                // ============ Drop Events ============
                case SDL_EVENT_DROP_FILE:
                    event.type = Event::Type::DropFile;
                    eventWindowId = sdlEvent.drop.windowID;
                    event.drop.x = sdlEvent.drop.x;
                    event.drop.y = sdlEvent.drop.y;
                    event.drop.source = sdlEvent.drop.source;
                    event.drop.data = sdlEvent.drop.data;
                    break;

                case SDL_EVENT_DROP_TEXT:
                    event.type = Event::Type::DropText;
                    eventWindowId = sdlEvent.drop.windowID;
                    event.drop.x = sdlEvent.drop.x;
                    event.drop.y = sdlEvent.drop.y;
                    event.drop.source = sdlEvent.drop.source;
                    event.drop.data = sdlEvent.drop.data;
                    break;

                case SDL_EVENT_DROP_BEGIN:
                    event.type = Event::Type::DropBegin;
                    eventWindowId = sdlEvent.drop.windowID;
                    break;

                case SDL_EVENT_DROP_COMPLETE:
                    event.type = Event::Type::DropComplete;
                    eventWindowId = sdlEvent.drop.windowID;
                    break;

                case SDL_EVENT_DROP_POSITION:
                    event.type = Event::Type::DropPosition;
                    eventWindowId = sdlEvent.drop.windowID;
                    event.drop.x = sdlEvent.drop.x;
                    event.drop.y = sdlEvent.drop.y;
                    break;

                // ============ Clipboard Events ============
                case SDL_EVENT_CLIPBOARD_UPDATE:
                    event.type = Event::Type::ClipboardUpdate;
                    event.clipboard.owner = sdlEvent.clipboard.owner;
                    event.clipboard.numMimeTypes = sdlEvent.clipboard.num_mime_types;
                    event.clipboard.mimeTypes = sdlEvent.clipboard.mime_types;
                    break;

                // ============ Render Events ============
                case SDL_EVENT_RENDER_TARGETS_RESET:
                    event.type = Event::Type::RenderTargetsReset;
                    eventWindowId = sdlEvent.render.windowID;
                    break;

                case SDL_EVENT_RENDER_DEVICE_RESET:
                    event.type = Event::Type::RenderDeviceReset;
                    eventWindowId = sdlEvent.render.windowID;
                    break;

                case SDL_EVENT_RENDER_DEVICE_LOST:
                    event.type = Event::Type::RenderDeviceLost;
                    eventWindowId = sdlEvent.render.windowID;
                    break;

                default:
                    shouldDispatch = false;
                    break;
            }

            event.windowID = eventWindowId;

            // Find target window
            if (eventWindowId != 0) {
                targetWindow = findWindow(eventWindowId);
                if (!targetWindow || (targetWindow->shouldClose() &&
                    event.type != Event::Type::WindowCloseRequested)) continue;
            }

            // SDL reports window-relative positions and sizes in SDL units, which
            // are physical pixels on Windows; MGFX events are logical.
            if (targetWindow) {
                const float s = targetWindow->sdlUnitsPerLogical();
                if (s != 1.0f) {
                    auto toLogical = [s](int v) { return static_cast<int>(std::lround(v / s)); };
                    switch (event.type) {
                        case Event::Type::MouseMotion:
                            event.motion.x /= s; event.motion.y /= s;
                            event.motion.xrel /= s; event.motion.yrel /= s;
                            break;
                        case Event::Type::MouseButtonDown:
                        case Event::Type::MouseButtonUp:
                            event.button.x /= s; event.button.y /= s;
                            break;
                        case Event::Type::MouseWheel:
                            event.wheel.mouseX /= s; event.wheel.mouseY /= s;
                            break;
                        case Event::Type::PenDown:
                        case Event::Type::PenUp:
                            event.penTouch.x /= s; event.penTouch.y /= s;
                            break;
                        case Event::Type::PenMotion:
                            event.penMotion.x /= s; event.penMotion.y /= s;
                            break;
                        case Event::Type::PenButtonDown:
                        case Event::Type::PenButtonUp:
                            event.penButton.x /= s; event.penButton.y /= s;
                            break;
                        case Event::Type::PenAxis:
                            event.penAxis.x /= s; event.penAxis.y /= s;
                            break;
                        case Event::Type::WindowResized:
                            event.window.data1 = toLogical(event.window.data1);
                            event.window.data2 = toLogical(event.window.data2);
                            break;
                        default:
                            break;
                    }
                }
            }

#if defined(MGFX_HAS_IMGUI) && defined(MGFX_HAS_GRAPHITE)
            // Rebuild ImGui fonts when display scale changes (for HiDPI support)
            if (event.type == Event::Type::WindowDisplayScaleChanged && targetWindow && targetWindow->imguiEnabled()) {
                targetWindow->rebuildImGuiFonts();
            }
#endif

#ifdef MGFX_HAS_IMGUI
            // ImGui keeps its own list of gamepads (for gamepad navigation) and
            // refreshes it on these, which belong to no window
            if (sdlEvent.type == SDL_EVENT_GAMEPAD_ADDED || sdlEvent.type == SDL_EVENT_GAMEPAD_REMOVED) {
                scope.forEachOpen([&](Window* w) {
                    if (w->imguiEnabled()) w->processSDLEvent(sdlEvent);
                });
            }
            // Send to ImGui for the target window
            if (targetWindow && targetWindow->imguiEnabled()) {
                targetWindow->processSDLEvent(sdlEvent);

                // Filter events if ImGui wants capture
                if (targetWindow->imguiWantCaptureMouse() && targetWindow->isMouseEvent(event.type)) {
                    shouldDispatch = false;
                }
                if (targetWindow->imguiWantCaptureKeyboard() && targetWindow->isKeyboardEvent(event.type)) {
                    shouldDispatch = false;
                }
            }
#endif

#ifdef MGFX_HAS_GRAPHITE
            // Layers (views MGFX draws itself) get first refusal
            if (shouldDispatch && targetWindow && targetWindow->dispatchEventToLayers(event)) {
                shouldDispatch = false;
            }
#endif

            // Dispatch to window callback
            if (shouldDispatch && targetWindow && targetWindow->hasEventCallback()) {
                targetWindow->dispatchEvent(event);
            }

            // For global events (no window ID), dispatch to all windows
            // This handles events like SystemThemeChanged that affect all windows
            if (shouldDispatch && eventWindowId == 0) {
                scope.forEachOpen([&](Window* w) {
                    if (w->hasEventCallback()) w->dispatchEvent(event);
                });
                // Also dispatch to global callback
                if (globalEventCallback) {
                    globalEventCallback(event);
                }
            }

            // Close a controller only once the callbacks have heard it is gone,
            // so they can still ask gamepads::info() about it
            if (event.type == Event::Type::JoystickRemoved ||
                event.type == Event::Type::GamepadRemoved) {
                detail::gamepadsSync();
            }
        }
    }

    void renderAllWindows() {
        MGFX_TRACE_SCOPE("mgfx.render", "renderAllWindows");
        // Scope per-context theme override so theme::current() returns this
        // context's theme during render callbacks
        theme::ScopedOverride themeScope(
            themeOverride ? &*themeOverride : nullptr);
        WindowScope scope(*this);
        scope.forEachOpen([](Window* window) { window->renderFrame(); });
    }

    void threadMain() {
        {
            std::lock_guard lock(dirtyMutex);
            workerId = std::this_thread::get_id();
        }
        while (!shouldStop) {
            MGFX_TRACE_SCOPE("mgfx.frame", "threadFrame");
            // Work can arrive while every window is clean or even with no windows.
            {
                std::unique_lock<std::mutex> lock(dirtyMutex);
                dirtyCV.wait(lock, [this] {
                    return shouldStop || !updateQueue.empty() || anyWindowDirty();
                });
                if (shouldStop) break;
                // Consume only requests preceding this frame. Invalidation from
                // an update, render callback or another thread survives for the next.
                for (auto* window : windowPtrs) window->clearDirty();
            }

            processUpdates();
            if (shouldStop) break;
            // In embedded mode, skip event polling here - host calls pollEvents() from main thread
            if (!isEmbedded) {
                processEvents();
            }
            if (!shouldStop) renderAllWindows();
        }
        std::lock_guard lock(dirtyMutex);
        workerId = {};
        running = false;
    }

    bool anyWindowDirty() const {
        for (auto* w : windowPtrs) {
            if (!w->shouldClose() && w->isDirty()) {
                return true;
            }
        }
        return false;
    }
};

// Context public interface

Context::Context()
    : impl_(std::make_unique<Impl>(ContextOptions{})) {}

Context::Context(const ContextOptions& options)
    : impl_(std::make_unique<Impl>(options)) {}

Context::Context(const Config& config)
    // A context made for a hidden window (headless runs) never has the keyboard
    // focus, and SDL drops controller input without it
    : impl_(std::make_unique<Impl>(ContextOptions{.pluginMode = config.nativeView != nullptr,
                                                  .gamepadBackgroundInput = config.hidden})) {
    createWindow(config);
}

#ifdef __EMSCRIPTEN__
// Static state for Emscripten main loop callback
static struct {
    void* impl;
    void (*tick)(void*);
    int frameCount;
    int maxFrames;
} g_emscriptenLoop = {nullptr, nullptr, 0, 0};

static void emscriptenMainLoop() {
    if (g_emscriptenLoop.impl && g_emscriptenLoop.tick) {
        g_emscriptenLoop.tick(g_emscriptenLoop.impl);
    }
}

// Whether the program was linked with JSPI (-sJSPI), which lets wasm wait for
// a JavaScript promise in the middle of a call.
EM_JS(int, mgfxCanSuspend, (), {
    return typeof Asyncify != 'undefined' ? 1 : 0;
});

// Returns at the browser's next animation frame. Only with JSPI.
EM_ASYNC_JS(void, mgfxWaitForAnimationFrame, (), {
    await new Promise((resolve) => requestAnimationFrame(resolve));
});
#endif

Context::~Context() {
    if (!impl_) return;
#ifdef __EMSCRIPTEN__
    if (g_emscriptenLoop.impl == impl_.get()) {
        // run() left its loop with the browser (see there) and the stack it
        // was called from has been unwound
        log::error("MGFX: Context destroyed while its run() loop is active: "
                   "link with -sJSPI so that run() can block, or keep the Context off the stack");
        emscripten_cancel_main_loop();
        g_emscriptenLoop.impl = nullptr;
        g_emscriptenLoop.tick = nullptr;
    }
#endif
    stop();
}

// Factory functions
std::unique_ptr<Context> Context::Create() {
    auto ctx = std::unique_ptr<Context>(new Context());
    if (!ctx->isValid()) {
        return nullptr;
    }
    return ctx;
}

std::unique_ptr<Context> Context::Create(const ContextOptions& options) {
    auto ctx = std::unique_ptr<Context>(new Context(options));
    if (!ctx->isValid()) {
        return nullptr;
    }
    return ctx;
}

std::unique_ptr<Context> Context::Create(const Config& config) {
    auto ctx = std::unique_ptr<Context>(new Context(config));
    if (!ctx->isValid()) {
        return nullptr;
    }
    // Window already created in constructor; check it succeeded
    if (ctx->windowCount() == 0) {
        return nullptr;
    }
    return ctx;
}

Context::Context(Context&& other) noexcept : impl_(std::move(other.impl_)) {
    if (impl_) {
        for (auto* window : impl_->windowPtrs) window->rebindContext(*this);
    }
}

Context& Context::operator=(Context&& other) noexcept {
    if (this != &other) {
        if (impl_) stop();
        impl_ = std::move(other.impl_);
        if (impl_) {
            for (auto* window : impl_->windowPtrs) window->rebindContext(*this);
        }
    }
    return *this;
}

Window* Context::createWindow(const Config& config) {
    if (std::this_thread::get_id() != impl_->ownerThread) {
        log::error("MGFX: Create windows on the context owner thread");
        return nullptr;
    }
    if (!isValid()) {
        log::error("MGFX: Cannot create window - GPU not initialized");
        return nullptr;
    }
    return impl_->createWindowInternal(*this, config);
}

void Context::destroyWindow(Window* window) {
    if (!window) return;
    Impl::WindowScope scope(*impl_);
    {
        std::lock_guard lock(impl_->dirtyMutex);
        const auto& list = impl_->windowPtrs;
        if (std::find(list.begin(), list.end(), window) == list.end()) return;
    }
    requestWindowClose(window->id());
}

void Context::requestWindowClose(WindowID id) {
    impl_->requestClose(id);
}

void Context::flushPendingWindowDestruction() {
    impl_->processPendingDestructions();
}

Window* Context::windowById(WindowID id) {
    return impl_->findWindow(id);
}

std::vector<Window*> Context::windows() const {
    std::lock_guard lock(impl_->dirtyMutex);
    return impl_->windowPtrs;
}

size_t Context::windowCount() const {
    std::lock_guard lock(impl_->dirtyMutex);
    return impl_->windows.size();
}

void Context::setGlobalEventCallback(GlobalEventCallback callback) {
    impl_->globalEventCallback = std::move(callback);
}

void Context::run(const RunOptions& options) {
    impl_->running = true;
    impl_->shouldStop = false;

    int frameCount = 0;

#ifdef MGFX_HAS_GRAPHITE
    // Screenshot state
    bool screenshotPending = !options.screenshotPath.empty();
    bool screenshotTaken = false;
    WGPUBuffer stagingBuffer = nullptr;
    size_t stagingBufferSize = 0;

    // Video recording state
    bool videoRecording = !options.videoPath.empty();
#ifdef __EMSCRIPTEN__
    // Both read the frame back with a blocking buffer map, which the browser's
    // main thread cannot do.
    if (screenshotPending || videoRecording) {
        log::warn("MGFX: --screenshot and --video are not supported on the web");
        screenshotPending = false;
        videoRecording = false;
    }
#endif
    std::unique_ptr<VideoRecorderInternal> videoRecorder;
    if (videoRecording) {
        videoRecorder = std::make_unique<VideoRecorderInternal>();
    }

    // Set up post-render callback for screenshot/video if needed
    const WindowID captureId = (screenshotPending || videoRecording) && !impl_->windowPtrs.empty()
        ? impl_->windowPtrs.front()->id() : 0;
    if (auto* win = captureId ? windowById(captureId) : nullptr) {
        win->setRunCaptureCallback([&, win](WGPUTexture texture, int width, int height) {
            // Handle video recording - capture every frame
            if (videoRecording && videoRecorder) {
                // Start recording on first frame (now we have dimensions)
                if (!videoRecorder->isRecording()) {
                    if (!videoRecorder->start(options, width, height, win->surfaceFormat())) {
                        log::error("VideoRecorder: Failed to start recording");
                        videoRecording = false;
                        return;
                    }
                }

                // Ensure staging buffer is large enough
                uint32_t rowBytes = alignedBytesPerRow(width);
                size_t requiredSize = static_cast<size_t>(rowBytes) * static_cast<size_t>(height);

                if (!stagingBuffer || stagingBufferSize < requiredSize) {
                    if (stagingBuffer) wgpuBufferRelease(stagingBuffer);
                    WGPUBufferDescriptor bufferDesc = {};
                    bufferDesc.usage = WGPUBufferUsage_MapRead | WGPUBufferUsage_CopyDst;
                    bufferDesc.size = requiredSize;
                    stagingBuffer = wgpuDeviceCreateBuffer(device(), &bufferDesc);
                    stagingBufferSize = requiredSize;
                }

                if (!stagingBuffer) {
                    log::error("VideoRecorder: Failed to create staging buffer");
                    return;
                }

                // Copy texture to buffer
                WGPUCommandEncoderDescriptor encoderDesc = {};
                WGPUCommandEncoder encoder = wgpuDeviceCreateCommandEncoder(device(), &encoderDesc);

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

                // Map and write frame
                bool mappingSuccess = false;
                WGPUBufferMapCallbackInfo callbackInfo = {};
                callbackInfo.mode = WGPUCallbackMode_WaitAnyOnly;
                callbackInfo.callback = [](WGPUMapAsyncStatus status, WGPUStringView, void* userdata1, void*) {
                    *static_cast<bool*>(userdata1) = (status == WGPUMapAsyncStatus_Success);
                };
                callbackInfo.userdata1 = &mappingSuccess;

                WGPUFuture future = wgpuBufferMapAsync(stagingBuffer, WGPUMapMode_Read, 0, requiredSize, callbackInfo);
                WGPUFutureWaitInfo waitInfo = {};
                waitInfo.future = future;
                WGPUWaitStatus waitStatus = wgpuInstanceWaitAny(instance(), 1, &waitInfo, 5000000000ULL);

                if (waitStatus == WGPUWaitStatus_Success && waitInfo.completed && mappingSuccess) {
                    const void* data = wgpuBufferGetConstMappedRange(stagingBuffer, 0, requiredSize);
                    if (data) {
                        videoRecorder->writeFrame(static_cast<const uint8_t*>(data), rowBytes);
                    }
                    wgpuBufferUnmap(stagingBuffer);
                } else {
                    log::error("VideoRecorder: Buffer map failed or timed out");
                }
                return;  // Don't also capture screenshot on same frame
            }

            // Handle screenshot - capture specific frame
            if (!screenshotPending || screenshotTaken) return;
            if (frameCount != options.screenshotFrame) return;

            // Create staging buffer
            uint32_t rowBytes = alignedBytesPerRow(width);
            size_t requiredSize = static_cast<size_t>(rowBytes) * static_cast<size_t>(height);

            if (!stagingBuffer || stagingBufferSize < requiredSize) {
                if (stagingBuffer) wgpuBufferRelease(stagingBuffer);
                WGPUBufferDescriptor bufferDesc = {};
                bufferDesc.usage = WGPUBufferUsage_MapRead | WGPUBufferUsage_CopyDst;
                bufferDesc.size = requiredSize;
                stagingBuffer = wgpuDeviceCreateBuffer(device(), &bufferDesc);
                stagingBufferSize = requiredSize;
            }

            if (!stagingBuffer) {
                log::error("Screenshot: Failed to create staging buffer");
                return;
            }

            // Copy texture to buffer
            WGPUCommandEncoderDescriptor encoderDesc = {};
            WGPUCommandEncoder encoder = wgpuDeviceCreateCommandEncoder(device(), &encoderDesc);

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

            // Map and save
            bool mappingSuccess = false;
            WGPUBufferMapCallbackInfo callbackInfo = {};
            callbackInfo.mode = WGPUCallbackMode_WaitAnyOnly;
            callbackInfo.callback = [](WGPUMapAsyncStatus status, WGPUStringView, void* userdata1, void*) {
                *static_cast<bool*>(userdata1) = (status == WGPUMapAsyncStatus_Success);
            };
            callbackInfo.userdata1 = &mappingSuccess;

            WGPUFuture future = wgpuBufferMapAsync(stagingBuffer, WGPUMapMode_Read, 0, requiredSize, callbackInfo);
            WGPUFutureWaitInfo waitInfo = {};
            waitInfo.future = future;
            WGPUWaitStatus waitStatus = wgpuInstanceWaitAny(instance(), 1, &waitInfo, 5000000000ULL);

            if (waitStatus == WGPUWaitStatus_Success && waitInfo.completed && mappingSuccess) {
                const void* data = wgpuBufferGetConstMappedRange(stagingBuffer, 0, requiredSize);
                if (data) {
                    savePixelsToFile(static_cast<const uint8_t*>(data), width, height,
                                     rowBytes, win->surfaceFormat(),
                                     options.screenshotPath, options.jpegQuality,
                                     options.screenshotRegion);
                }
                wgpuBufferUnmap(stagingBuffer);
            } else {
                log::error("Screenshot: Buffer map failed or timed out");
            }

            screenshotTaken = true;
        });
    }
#endif // MGFX_HAS_GRAPHITE

#ifdef __EMSCRIPTEN__
    g_emscriptenLoop.impl = impl_.get();
    g_emscriptenLoop.frameCount = 0;
    g_emscriptenLoop.maxFrames = options.maxFrames;
    g_emscriptenLoop.tick = [](void* ptr) {
        auto* impl = static_cast<Impl*>(ptr);
        impl->processUpdates();
        impl->processEvents();
        impl->renderAllWindows();
        impl->processPendingDestructions(true);
        g_emscriptenLoop.frameCount++;

        bool shouldExit = impl->shouldStop;
        if (g_emscriptenLoop.maxFrames > 0 && g_emscriptenLoop.frameCount >= g_emscriptenLoop.maxFrames) {
            shouldExit = true;
        }

        if (shouldExit) {
            emscripten_cancel_main_loop();
            impl->running = false;
            g_emscriptenLoop.impl = nullptr;
            g_emscriptenLoop.tick = nullptr;
        }
    };
    impl_->initDeferredSubsystems();
    if (mgfxCanSuspend()) {
        // With JSPI run() blocks as it does on the other platforms: each
        // frame it waits, on its own stack, for the browser's next one.
        while (g_emscriptenLoop.tick) {
            emscriptenMainLoop();
            if (g_emscriptenLoop.tick) {
                mgfxWaitForAnimationFrame();
            }
        }
        return;
    }
    // Without JSPI the browser only gets its turn if run() is left: the loop
    // is handed to the browser and the stack is unwound, never to return here
    // (0 = use requestAnimationFrame, 1 = simulate infinite loop). With wasm
    // exceptions that unwinding runs the destructors of the callers' locals,
    // so this only suits programs whose Context and state are not on the
    // stack; ~Context() ends the loop if it does get destroyed.
    emscripten_set_main_loop(emscriptenMainLoop, 0, 1);
#else
#ifdef __APPLE__
    // Start modal timer for rendering during macOS modal loops (menu tracking, etc.)
    impl_->lastRenderEnd = std::chrono::steady_clock::now();
    impl_->modalTimer = std::make_unique<ModalTimer>();
    impl_->modalTimer->start([this]() {
        // NSTimer in common modes also fires during ordinary event pumps; only
        // render when the main loop hasn't produced a frame recently, i.e. it is
        // blocked in a modal loop (menu tracking, window drag, etc.)
        constexpr auto kStallThreshold = std::chrono::milliseconds(20);
        constexpr auto kResizeQuietPeriod = std::chrono::milliseconds(200);
        const auto now = std::chrono::steady_clock::now();
        if (now - impl_->lastRenderEnd < kStallThreshold) return;
        // Resize events are driving frames (see lastResizeRender)
        if (now - impl_->lastResizeRender < kResizeQuietPeriod) return;
        // Never re-enter a render or a user callback
        if (impl_->mainThreadBusy.exchange(true)) return;
        impl_->renderAllWindows();
        impl_->lastRenderEnd = std::chrono::steady_clock::now();
        impl_->mainThreadBusy = false;
    });
#endif

    while (!impl_->shouldStop) {
        MGFX_TRACE_SCOPE("mgfx.frame", "frame");
        MGFX_TRACE_COUNTER("mgfx.frame", "frameCount", frameCount);

        {
#ifdef __APPLE__
            Impl::ScopedBusy busy(impl_->mainThreadBusy);
#endif
            impl_->processUpdates();
        }
        // Draw the first frame before the first event pump: on macOS that pump
        // is what puts the new window on screen (and takes ~35ms doing it), so
        // this way the window appears with its content instead of blank.
        if (frameCount > 0) {
            // Captures must only render on the normal, frame-counted path.
            impl_->processEvents(options.screenshotPath.empty() && options.videoPath.empty());
        }

        // Live resize over? Disable presentsWithTransaction before rendering any
        // frame outside AppKit's per-tick transaction commits (see eventWatcherCallback).
        if (impl_->pwtWindow && !impl_->pwtWindow->inLiveResize()) {
            impl_->pwtWindow->setPresentsWithTransaction(false);
            impl_->pwtWindow = nullptr;
        }

#ifdef MGFX_HAS_GRAPHITE
        auto* win = captureId ? windowById(captureId) : nullptr;
        // Skip present (vsync) for offline video recording - render as fast as possible
        if (win && videoRecording && videoRecorder && videoRecorder->isRecording()) {
            win->setSkipPresent(true);
        }

#ifdef MGFX_HAS_IMGUI
        // Skip ImGui for clean captures during screenshot or video recording
        if (win) {
            bool skipImGui = false;
            // Skip on screenshot frame
            if (screenshotPending && !screenshotTaken && frameCount == options.screenshotFrame) {
                skipImGui = true;
            }
            // Skip during video recording
            if (videoRecording && videoRecorder && videoRecorder->isRecording()) {
                skipImGui = true;
            }
            win->setSkipImGuiForScreenshot(skipImGui);
        }
#endif
#endif

        {
#ifdef __APPLE__
            Impl::ScopedBusy busy(impl_->mainThreadBusy);
#endif
            impl_->renderAllWindows();
        }
#ifdef __APPLE__
        impl_->lastRenderEnd = std::chrono::steady_clock::now();
#endif

        impl_->processPendingDestructions(true);
#ifdef MGFX_HAS_GRAPHITE
        if (videoRecording && videoRecorder && !windowById(captureId)) {
            videoRecorder->stop();
            videoRecording = false;
        }
#endif
        // Second frame: the first one is on screen by now (it was drawn before
        // the first event pump, which is what shows the window)
        if (frameCount == 1) {
            impl_->initDeferredSubsystems();
        }
        frameCount++;

        if (options.maxFrames > 0 && frameCount >= options.maxFrames) {
            impl_->shouldStop = true;
        }
    }
    impl_->running = false;

#ifdef __APPLE__
    // Stop modal timer
    impl_->modalTimer->stop();
    impl_->modalTimer.reset();
#endif
#endif

#ifdef MGFX_HAS_GRAPHITE
    // Stop video recording if active
    if (videoRecorder && videoRecorder->isRecording()) {
        videoRecorder->stop();
    }
    videoRecorder.reset();

    if (auto* win = captureId ? windowById(captureId) : nullptr) {
        win->setRunCaptureCallback(nullptr);
        win->setSkipPresent(false);
#ifdef MGFX_HAS_IMGUI
        win->setSkipImGuiForScreenshot(false);
#endif
    }
    if (stagingBuffer) {
        wgpuBufferRelease(stagingBuffer);
    }
#endif
}

void Context::quit() {
    {
        std::lock_guard lock(impl_->dirtyMutex);
        impl_->shouldStop = true;
    }
    impl_->dirtyCV.notify_one();
}

void Context::runFrame() {
    impl_->initDeferredSubsystems();
    {
#ifdef __APPLE__
        Impl::ScopedBusy busy(impl_->mainThreadBusy);
#endif
        impl_->processUpdates();
    }
    // In embedded mode the host pumps events through pollEvents()
    if (!impl_->isEmbedded) {
        impl_->processEvents(true);
    }
    {
#ifdef __APPLE__
        Impl::ScopedBusy busy(impl_->mainThreadBusy);
#endif
        impl_->renderAllWindows();
    }
#ifdef __APPLE__
    impl_->lastRenderEnd = std::chrono::steady_clock::now();
#endif
    impl_->processPendingDestructions();
}

void Context::pollEvents() {
    // Call from main thread in plugin mode to poll SDL events
    impl_->initDeferredSubsystems();
    impl_->processEvents();
    impl_->processPendingDestructions();
}

void Context::start() {
#ifdef __EMSCRIPTEN__
    // Threaded mode not supported on web - use run() instead
    log::warn("MGFX: start()/stop() not supported on web, use run()");
    return;
#else
    if (impl_->running) return;
    std::lock_guard lifecycle(impl_->lifecycleMutex);
    if (impl_->running) return;
    // A previous worker may have exited via quit() or a render callback.
    if (impl_->renderThread.joinable()) impl_->renderThread.join();
    impl_->initDeferredSubsystems();
    // presentsWithTransaction requires main-thread presentation; make sure it's
    // off before the render thread starts presenting (see eventWatcherCallback)
    if (impl_->pwtWindow) {
        impl_->pwtWindow->setPresentsWithTransaction(false);
        impl_->pwtWindow = nullptr;
    }
    impl_->shouldStop = false;
    impl_->threaded = true;
    impl_->running = true;
    try {
        impl_->renderThread = std::thread(&Impl::threadMain, impl_.get());
    } catch (...) {
        impl_->running = false;
        impl_->threaded = false;
        throw;
    }
#endif
}

void Context::stop() {
#ifdef __EMSCRIPTEN__
    return;
#else
    {
        std::lock_guard lock(impl_->dirtyMutex);
        if (impl_->workerId == std::this_thread::get_id()) {
            impl_->shouldStop = true;
            return;
        }
    }
    std::lock_guard lifecycle(impl_->lifecycleMutex);
    quit();
    if (impl_->renderThread.joinable()) impl_->renderThread.join();
    impl_->threaded = false;
#endif
}

bool Context::isRunning() const {
    return impl_->running;
}

void Context::postUpdate(std::function<void()> fn) {
    if (!fn) return;
    {
        std::lock_guard lock(impl_->dirtyMutex);
        impl_->updateQueue.push(std::move(fn));
    }
    impl_->dirtyCV.notify_one();
}

void Context::notifyDirty() {
    // Synchronize with the predicate check before the render thread sleeps.
    std::lock_guard lock(impl_->dirtyMutex);
    impl_->dirtyCV.notify_one();
}

void Context::invalidateAll() {
    Impl::WindowScope scope(*impl_);
    scope.forEachOpen([](Window* window) { window->invalidate(); });
}

bool Context::anyWindowDirty() const {
    std::lock_guard lock(impl_->dirtyMutex);
    return impl_->anyWindowDirty();
}

void Context::setGamepadBackgroundInput(bool enabled) {
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, enabled ? "1" : "0");
}

SystemTheme Context::systemTheme() const {
    return sdlThemeToMgfx(SDL_GetSystemTheme());
}

WGPUInstance Context::instance() const {
    return impl_->instance;
}

WGPUAdapter Context::adapter() const {
    return impl_->adapter;
}

WGPUDevice Context::device() const {
    return impl_->device;
}

WGPUQueue Context::queue() const {
    return impl_->queue;
}

bool Context::isValid() const {
    return impl_->instance && impl_->device && impl_->queue;
}

void Context::setTheme(const theme::Colors& colors) {
    impl_->themeOverride = colors;
}

const theme::Colors& Context::theme() const {
    if (impl_->themeOverride) return *impl_->themeOverride;
    return theme::current();
}

#ifdef MGFX_HAS_GRAPHITE
GraphiteContext* Context::graphiteContext() const {
    return impl_->graphiteContext.get();
}
#endif

} // namespace mgfx
