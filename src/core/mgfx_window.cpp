#include "mgfx_cursor.h"
#include "mgfx_window.h"
#include "mgfx_context.h"
#include "mgfx_pointer_lock.h"
#include "mgfx_trace.h"

#define SDL_MAIN_HANDLED
#include <SDL3/SDL.h>
#include <cmath>
#include "sdl3webgpu.h"
#include <thread>
#include <chrono>
#include <utility>

#ifdef MGFX_HAS_IMGUI
#include <imgui.h>
#include <imgui_impl_sdl3.h>
#include <imgui_impl_wgpu.h>
#include "imgui_font_roboto.h"
#endif

#include "mgfx_graphite.h"
#include "mgfx_postprocess.h"
#include "include/core/SkCanvas.h"
#include "include/core/SkSurface.h"

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#include <emscripten/html5.h>
#endif

#ifdef MGFX_HAS_WEBVIEW
#include "mgfx_subview.h"
#include "mgfx_webview_subview.h"
#endif

#include "mgfx_log.h"

#ifdef __APPLE__
#include <TargetConditionals.h>
#endif

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <vector>

namespace mgfx {

#if defined(__APPLE__) && !TARGET_OS_IPHONE
void platformAttachEmbeddedFocus(SDL_Window* window);
void platformDetachEmbeddedFocus(SDL_Window* window);
#endif

struct Window::Impl {
    Context* context;
    Config config;

    // SDL
    SDL_Window* window = nullptr;
    WindowID windowId = 0;

    // WebGPU surface
    WGPUSurface surface = nullptr;
    WGPUTextureFormat surfaceFormat = WGPUTextureFormat_Undefined;
    WGPUCompositeAlphaMode preferredAlphaMode = WGPUCompositeAlphaMode_Auto;
    WGPUSurfaceConfiguration surfaceConfig = {};
    WGPUPresentMode presentMode = WGPUPresentMode_Fifo;
    uint64_t presents = 0;
    std::chrono::steady_clock::time_point benchmarkStart;

    // Dimensions
    std::atomic<int> pixelWidth_{0};
    std::atomic<int> pixelHeight_{0};
    int logicalWidth_ = 0;
    int logicalHeight_ = 0;

    // State
    std::atomic<bool> shouldClose_{false};
    CursorType currentCursor_ = CursorType::Arrow;

    // Pointer lock, in logical units
    std::unique_ptr<detail::PointerLock> pointerLock_;
    float pointerX_ = 0.0f;  // Position in the last mouse event
    float pointerY_ = 0.0f;
    float lockedX_ = 0.0f;   // Virtual position while locked
    float lockedY_ = 0.0f;
    bool lockedWithButton_ = false;       // The primary button was down when locking
    bool pointerUnlocked_ = false;        // Report the real position again
    bool ignoreNextRelease_ = false;      // A missing release was already delivered
    std::atomic<bool> isDirty_{true};  // Start dirty for initial draw
    bool isRenderingFrame_ = false;  // True while inside renderFrame()
    bool pendingResize_ = false;  // True if setSize() was called during renderFrame()
    int pendingPixelWidth_ = 0;   // If >0, explicit pixel size for the deferred reconfigure
    int pendingPixelHeight_ = 0;  // (setSizePixels while mid-frame; bypasses SDL scale)
    bool presentsWithTransaction_ = false;  // macOS: current CAMetalLayer presentsWithTransaction state
    std::chrono::steady_clock::time_point lastReconfigure_{};  // Last surface size change

    // True for a short while after the surface changed size (see renderFrame)
    bool recentlyReconfigured() const {
        constexpr auto kSettleTime = std::chrono::milliseconds(500);
        return std::chrono::steady_clock::now() - lastReconfigure_ < kSettleTime;
    }

    // Block until all work submitted to the queue so far has completed
    void waitForSubmittedWork() {
        bool done = false;
        WGPUQueueWorkDoneCallbackInfo info{};
        info.mode = WGPUCallbackMode_AllowProcessEvents;
        info.callback = [](WGPUQueueWorkDoneStatus, WGPUStringView, void* userdata1, void*) {
            *static_cast<bool*>(userdata1) = true;
        };
        info.userdata1 = &done;
        wgpuQueueOnSubmittedWorkDone(context->queue(), info);
        while (!done) {
            wgpuInstanceProcessEvents(context->instance());
            if (!done) std::this_thread::yield();
        }
    }

    // Callbacks
    RenderCallback renderCallback;
    RawWgpuRenderCallback rawWgpuRenderCallback;
    EventCallback eventCallback;
    PostRenderCallback postRenderCallback;
    PostRenderCallback runCaptureCallback;

    std::unique_ptr<GraphiteRecorder> graphiteRecorder;
    SkiaRenderCallback skiaRenderCallback;

    // Post-processing pipeline (owned externally, we just hold a pointer)
    PostProcessPipeline* postProcessPipeline = nullptr;
    float postProcessTime = 0.0f;

    // Overlay canvas - renders AFTER post-processing, BEFORE ImGui
    SkiaRenderCallback overlayRenderCallback;
    struct Layer {
        int id;
        SkiaRenderCallback draw;
        LayerEventCallback onEvent;
        std::function<void()> onDetach;
    };
    std::vector<Layer> layers;
    int nextLayerId = 1;

#ifdef MGFX_HAS_IMGUI
    bool imguiEnabled = false;
    ImGuiContext* imguiContext = nullptr;
    ImGuiCallback imguiCallback;
    float imguiFontScale = 1.0f;  // Current font scale (for HiDPI rebuild detection)
    bool skipImGuiForScreenshot = false;  // Skip ImGui rendering for clean screenshot capture
#endif

    bool skipPresent = false;  // Skip present/vsync for offline rendering (video recording)

#ifdef MGFX_HAS_WEBVIEW
    // SubViews attached to this window
    std::vector<std::unique_ptr<SubView>> subViews;
#endif

    Impl(Context& ctx, const Config& cfg) : context(&ctx), config(cfg) {
        initSDL();
        if (!window) return; // Window creation already reported the SDL error.
        initSurface();
#ifdef MGFX_HAS_IMGUI
        if (config.enableImGui) {
            initImGui();
        }
#endif
    }

    ~Impl() {
#ifdef MGFX_HAS_IMGUI
        shutdownImGui();
#endif
        cleanup();
    }

    // See Window::sdlUnitsPerLogical(). Embedded (nativeView) windows are excluded:
    // their host sizes them via setSizePixels() and owns the coordinate mapping.
    bool usesScaledSdlUnits() const {
#ifdef _WIN32
        return window && !config.nativeView && config.highDPI;
#else
        return false;
#endif
    }

    float sdlUnitsPerLogical() const {
        if (!usesScaledSdlUnits()) return 1.0f;
        const float density = SDL_GetWindowPixelDensity(window);
        float s = SDL_GetWindowDisplayScale(window) / (density > 0.0f ? density : 1.0f);
        return (s > 0.0f) ? s : 1.0f;
    }

    int toSdlUnits(int logical) const {
        return static_cast<int>(std::lround(logical * sdlUnitsPerLogical()));
    }

    // Logical size from SDL's current window size
    void updateLogicalSize() {
        int w = 0, h = 0;
        SDL_GetWindowSize(window, &w, &h);
        const float s = sdlUnitsPerLogical();
        logicalWidth_ = static_cast<int>(std::lround(w / s));
        logicalHeight_ = static_cast<int>(std::lround(h / s));
    }

    bool isPopupChild = false;  // Created with SDL_CreatePopupWindow (position is parent-relative)

    void initSDL() {
        if (config.nativeView) {
            // Plugin embedding mode - attach as subview of parent view
            SDL_PropertiesID props = SDL_CreateProperties();

#if defined(__APPLE__) && TARGET_OS_IPHONE
            // Use parent view embedding - SDL creates a metal-backed UIView subview
            SDL_SetPointerProperty(props, SDL_PROP_WINDOW_CREATE_UIKIT_PARENT_VIEW_POINTER, config.nativeView);
#elif defined(__APPLE__)
            // Use parent view embedding - SDL creates SDL3View as subview
            SDL_SetPointerProperty(props, SDL_PROP_WINDOW_CREATE_COCOA_PARENT_VIEW_POINTER, config.nativeView);
#elif defined(_WIN32)
            SDL_SetPointerProperty(props, SDL_PROP_WINDOW_CREATE_WIN32_HWND_POINTER, config.nativeView);
#elif defined(__linux__) || defined(__FreeBSD__)
            // An X11 Window ID to wrap. Only SDL's X11 driver can draw into it.
            SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_X11_WINDOW_NUMBER,
                                  static_cast<Sint64>(reinterpret_cast<uintptr_t>(config.nativeView)));
#endif
            SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_WIDTH_NUMBER, config.width);
            SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_HEIGHT_NUMBER, config.height);
            if (config.highDPI) {
                SDL_SetBooleanProperty(props, SDL_PROP_WINDOW_CREATE_HIGH_PIXEL_DENSITY_BOOLEAN, true);
            }

            window = SDL_CreateWindowWithProperties(props);
            SDL_DestroyProperties(props);
        } else {
#ifdef __EMSCRIPTEN__
            // The window is an existing <canvas>; tell SDL which one before it
            // is created.
            SDL_SetHint(SDL_HINT_EMSCRIPTEN_CANVAS_SELECTOR,
                        config.canvasSelector ? config.canvasSelector : "#canvas");
#endif
            // Create standalone window
            Uint32 flags = 0;
            if (config.highDPI) flags |= SDL_WINDOW_HIGH_PIXEL_DENSITY;
            if (config.resizable && !config.popup) flags |= SDL_WINDOW_RESIZABLE;
            if (config.transparent) flags |= SDL_WINDOW_TRANSPARENT;
            if (config.borderless || config.popup) flags |= SDL_WINDOW_BORDERLESS;
            if (config.alwaysOnTop || config.popup) flags |= SDL_WINDOW_ALWAYS_ON_TOP;
            if (config.popup || config.utility) flags |= SDL_WINDOW_UTILITY;  // Skip taskbar

            // Extended window options
            if (config.hidden) flags |= SDL_WINDOW_HIDDEN;
            if (config.minimized) flags |= SDL_WINDOW_MINIMIZED;
            if (config.maximized) flags |= SDL_WINDOW_MAXIMIZED;
            if (config.fullscreen) flags |= SDL_WINDOW_FULLSCREEN;
            if (config.notFocusable) flags |= SDL_WINDOW_NOT_FOCUSABLE;

            // config.width/height are logical. On Windows SDL sizes windows in
            // physical pixels, so scale by the display scale up front (the window's
            // display isn't known yet: assume primary, corrected below).
            int createWidth = config.width;
            int createHeight = config.height;
#ifdef _WIN32
            if (config.highDPI) {
                const float s = SDL_GetDisplayContentScale(SDL_GetPrimaryDisplay());
                if (s > 0.0f) {
                    createWidth = static_cast<int>(std::lround(config.width * s));
                    createHeight = static_cast<int>(std::lround(config.height * s));
                }
            }
#endif
            if (config.popup && config.parent && config.parent->sdlWindow()) {
                // Real popup: positioned relative to its parent (xdg_popup on
                // Wayland, child window elsewhere). Popups can't be resizable,
                // utility, always-on-top or borderless-flagged.
                Uint32 popupFlags = SDL_WINDOW_POPUP_MENU;
                if (config.highDPI) popupFlags |= SDL_WINDOW_HIGH_PIXEL_DENSITY;
                if (config.transparent) popupFlags |= SDL_WINDOW_TRANSPARENT;
                if (config.hidden) popupFlags |= SDL_WINDOW_HIDDEN;
                if (config.notFocusable) popupFlags |= SDL_WINDOW_NOT_FOCUSABLE;
                // x/y are logical, like mouse events; SDL wants the parent's units
                const float ps = config.parent->sdlUnitsPerLogical();
                const int offX = static_cast<int>(std::lround(((config.x != INT_MIN) ? config.x : 0) * ps));
                const int offY = static_cast<int>(std::lround(((config.y != INT_MIN) ? config.y : 0) * ps));
                window = SDL_CreatePopupWindow(config.parent->sdlWindow(), offX, offY,
                                               createWidth, createHeight, popupFlags);
                isPopupChild = true;
            } else {
                window = SDL_CreateWindow(config.title, createWidth, createHeight, flags);
            }
        }

        if (!window) {
            log::error("MGFX: Failed to create window: {}", SDL_GetError());
            return;
        }

        windowId = SDL_GetWindowID(window);
#if defined(__APPLE__) && !TARGET_OS_IPHONE
        if (config.nativeView) platformAttachEmbeddedFocus(window);
#endif

        // Handle initial position
        if (isPopupChild) {
            // Already placed relative to the parent by SDL_CreatePopupWindow
        } else if (config.centered) {
            SDL_SetWindowPosition(window, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED);
        } else if (config.x != INT_MIN || config.y != INT_MIN) {
            int px = (config.x != INT_MIN) ? config.x : SDL_WINDOWPOS_UNDEFINED;
            int py = (config.y != INT_MIN) ? config.y : SDL_WINDOWPOS_UNDEFINED;
            SDL_SetWindowPosition(window, px, py);
        }

        // If the window landed on a display with a different scale than the one
        // assumed at creation, resize so the logical size matches the request.
        if (usesScaledSdlUnits() && !config.fullscreen && !config.maximized) {
            int w = 0, h = 0;
            SDL_GetWindowSize(window, &w, &h);
            const int wantW = toSdlUnits(config.width);
            const int wantH = toSdlUnits(config.height);
            if (w != wantW || h != wantH) {
                SDL_SetWindowSize(window, wantW, wantH);
                if (config.centered) {
                    SDL_SetWindowPosition(window, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED);
                }
            }
        }

        // Get initial dimensions
        int pw = 0, ph = 0;
        SDL_GetWindowSizeInPixels(window, &pw, &ph);
        pixelWidth_ = pw;
        pixelHeight_ = ph;
        updateLogicalSize();
    }

    void initSurface() {
        if (!window) return;

#ifdef __EMSCRIPTEN__
        // The surface is the window's <canvas>, found by its CSS selector.
        {
            const char* selector = config.canvasSelector ? config.canvasSelector : "#canvas";
            WGPUEmscriptenSurfaceSourceCanvasHTMLSelector canvasSource = {};
            canvasSource.chain.sType = WGPUSType_EmscriptenSurfaceSourceCanvasHTMLSelector;
            canvasSource.selector.data = selector;
            canvasSource.selector.length = std::strlen(selector);
            WGPUSurfaceDescriptor surfaceDesc = {};
            surfaceDesc.nextInChain = &canvasSource.chain;
            surface = wgpuInstanceCreateSurface(context->instance(), &surfaceDesc);
        }
#else
        // Get surface from SDL window using shared instance
        surface = SDL_GetWGPUSurface(context->instance(), window);
#endif
        if (!surface) {
            log::error("MGFX: Failed to create WebGPU surface");
            return;
        }

#if defined(__APPLE__) && !TARGET_OS_IPHONE
        platformPrepareFullscreenTransitions(window);
#endif

        // Determine surface format and alpha mode from capabilities
        WGPUSurfaceCapabilities caps = {};
        wgpuSurfaceGetCapabilities(surface, context->adapter(), &caps);
        if (!config.vsync) {
            for (size_t i = 0; i < caps.presentModeCount; ++i) {
                if (caps.presentModes[i] == WGPUPresentMode_Immediate) {
                    presentMode = WGPUPresentMode_Immediate;
                    break;
                }
            }
            if (presentMode == WGPUPresentMode_Fifo)
                log::warn("MGFX: Immediate presentation unavailable, using FIFO");
        }

        // Prefer linear formats to avoid double gamma when using Skia
        surfaceFormat = WGPUTextureFormat_Undefined;
        for (size_t i = 0; i < caps.formatCount; i++) {
            if (caps.formats[i] == WGPUTextureFormat_BGRA8Unorm ||
                caps.formats[i] == WGPUTextureFormat_RGBA8Unorm) {
                surfaceFormat = caps.formats[i];
                break;
            }
        }
        if (surfaceFormat == WGPUTextureFormat_Undefined && caps.formatCount > 0) {
            surfaceFormat = caps.formats[0];
        }

        // Determine alpha mode based on transparency request and capabilities
        preferredAlphaMode = WGPUCompositeAlphaMode_Auto;
        if (config.transparent && caps.alphaModeCount > 0) {
            // Try alpha modes in order of preference for transparency
            const WGPUCompositeAlphaMode preferredModes[] = {
                WGPUCompositeAlphaMode_Premultiplied,
                WGPUCompositeAlphaMode_Unpremultiplied,
                WGPUCompositeAlphaMode_Inherit,
            };
            for (auto mode : preferredModes) {
                for (size_t i = 0; i < caps.alphaModeCount; i++) {
                    if (caps.alphaModes[i] == mode) {
                        preferredAlphaMode = mode;
                        log::info("MGFX: Using alpha mode {} for transparency", static_cast<int>(mode));
                        goto alphaModeDone;
                    }
                }
            }
            log::warn("MGFX: No suitable alpha mode for transparency, window may not be transparent");
        }
        alphaModeDone:
        wgpuSurfaceCapabilitiesFreeMembers(caps);

        configureSurface();
    }

    // Returns true if the surface was (re)configured, false if unchanged/skipped
    bool configureSurface(int explicitPixelWidth = 0, int explicitPixelHeight = 0) {
        if (!surface || !context->device()) return false;

        int w, h;
        if (explicitPixelWidth > 0 && explicitPixelHeight > 0) {
            // Use explicit dimensions (e.g., from programmatic resize)
            w = explicitPixelWidth;
            h = explicitPixelHeight;
        } else {
            // Query SDL for current dimensions
            SDL_GetWindowSizeInPixels(window, &w, &h);
        }

        // Skip reconfiguration if size hasn't changed (reduces jitter during rapid resize)
        if (w == static_cast<int>(surfaceConfig.width) &&
            h == static_cast<int>(surfaceConfig.height) &&
            surfaceConfig.device != nullptr) {
            return false;
        }

        pixelWidth_ = w;
        pixelHeight_ = h;
        if (explicitPixelWidth == 0) {
            updateLogicalSize();
        }

        surfaceConfig = {};
        surfaceConfig.device = context->device();
        surfaceConfig.format = surfaceFormat;
        // Graphite needs TextureBinding and CopySrc/CopyDst in addition to RenderAttachment
        surfaceConfig.usage = WGPUTextureUsage_RenderAttachment |
                              WGPUTextureUsage_TextureBinding |
                              WGPUTextureUsage_CopySrc |
                              WGPUTextureUsage_CopyDst;
        surfaceConfig.width = w;
        surfaceConfig.height = h;
        surfaceConfig.presentMode = presentMode;
        surfaceConfig.alphaMode = preferredAlphaMode;
        wgpuSurfaceConfigure(surface, &surfaceConfig);
        SDL_SyncWGPUSurfaceContentsScale(window);
        lastReconfigure_ = std::chrono::steady_clock::now();
        return true;
    }

#ifdef MGFX_HAS_IMGUI
    void initImGui() {
        imguiContext = ImGui::CreateContext();
        ImGui::SetCurrentContext(imguiContext);
        ImGui::StyleColorsDark();
        if (config.imguiGamepadNavigation) {
            ImGui::GetIO().ConfigFlags |= ImGuiConfigFlags_NavEnableGamepad;
        }

        // Platform backend
        ImGui_ImplSDL3_InitForOther(window);

        // Renderer backend
        ImGui_ImplWGPU_InitInfo init_info{};
        init_info.Device = context->device();
        init_info.NumFramesInFlight = 3;
        init_info.RenderTargetFormat = static_cast<WGPUTextureFormat>(surfaceFormat);
        ImGui_ImplWGPU_Init(&init_info);

        // Load fonts at HiDPI scale for crisp rendering on Retina displays
        rebuildImGuiFonts();

        imguiEnabled = true;
    }

    void rebuildImGuiFonts() {
        // Use actual pixel/logical ratio instead of displayScale to handle
        // Windows DPI virtualization (where pixel size == logical size)
        int pw = pixelWidth_.load();
        int lw = logicalWidth_;
        float scale = (lw > 0) ? static_cast<float>(pw) / static_cast<float>(lw) : 1.0f;
        if (scale <= 0.0f) scale = 1.0f;

        // Skip rebuild if scale hasn't changed significantly
        if (imguiEnabled && std::abs(scale - imguiFontScale) < 0.01f) {
            return;
        }
        imguiFontScale = scale;

        ImGuiIO& io = ImGui::GetIO();
        io.Fonts->Clear();

        // Load font at scaled pixel size for crisp HiDPI rendering
        const auto& cfg = config;
        float scaledSize = cfg.imguiFontSize * scale;
        if (cfg.imguiFontPath) {
            io.Fonts->AddFontFromFileTTF(cfg.imguiFontPath, scaledSize);
        } else if (cfg.imguiFontData) {
            ImFontConfig fontCfg;
            fontCfg.FontDataOwnedByAtlas = false;
            io.Fonts->AddFontFromMemoryTTF(
                const_cast<void*>(cfg.imguiFontData), cfg.imguiFontDataSize,
                scaledSize, &fontCfg);
        } else {
            io.Fonts->AddFontFromMemoryCompressedTTF(
                RobotoMedium_compressed_data, RobotoMedium_compressed_size,
                scaledSize);
        }

        io.Fonts->Build();
        ImGui_ImplWGPU_InvalidateDeviceObjects();

        // Font atlas is pre-scaled; render at 1/scale in logical coords
        ImGuiStyle& style = ImGui::GetStyle();
        style.FontScaleMain = 1.0f / scale;
    }

    void shutdownImGui() {
        if (!imguiEnabled) return;
        ImGui::SetCurrentContext(imguiContext);
        ImGui_ImplWGPU_Shutdown();
        ImGui_ImplSDL3_Shutdown();
        ImGui::DestroyContext(imguiContext);
        imguiContext = nullptr;
        imguiEnabled = false;
    }
#endif

#ifdef MGFX_HAS_IMGUI
    // These utility methods only need ImGui, not Graphite
    bool isMouseEvent(Event::Type type) const {
        return type == Event::Type::MouseMotion ||
               type == Event::Type::MouseButtonDown ||
               type == Event::Type::MouseButtonUp ||
               type == Event::Type::MouseWheel;
    }

    bool isKeyboardEvent(Event::Type type) const {
        return type == Event::Type::KeyDown ||
               type == Event::Type::KeyUp ||
               type == Event::Type::TextInput ||
               type == Event::Type::TextEditing;
    }
#endif

    void cleanup() {
#ifdef MGFX_HAS_WEBVIEW
        subViews.clear();
#endif
        if (surface) wgpuSurfaceRelease(surface);
        surface = nullptr;
#if defined(__APPLE__) && !TARGET_OS_IPHONE
        if (window && config.nativeView) platformDetachEmbeddedFocus(window);
#endif
        if (window) SDL_DestroyWindow(window);
        window = nullptr;
    }

    bool handleResize() {
        return configureSurface();
    }

    void renderFrame() {
        MGFX_TRACE_SCOPE("mgfx.render", "Window::renderFrame");
        if (shouldClose_ || !surface) {
            return;
        }

        // Handle pending resize from setSize() called during previous frame's callbacks
        if (pendingResize_) {
            pendingResize_ = false;
            // setSizePixels() supplies an explicit pixel size (embedded windows can't
            // trust SDL's frozen display scale); plain setSize() leaves these 0 and
            // reconfigures from SDL's current size.
            if (pendingPixelWidth_ > 0 && pendingPixelHeight_ > 0) {
                configureSurface(pendingPixelWidth_, pendingPixelHeight_);
                pendingPixelWidth_ = pendingPixelHeight_ = 0;
            } else {
                configureSurface();
            }
        }

#if defined(__APPLE__) && !TARGET_OS_IPHONE
        // AppKit scales the last drawable during its Space animation. SDL
        // reports the final size at the end. Presenting in between can exhaust
        // the drawable pool and block the main thread in nextDrawable.
        if (SDL_GetWGPUSurfaceInFullscreenTransition(window)) {
            // Stand in for the skipped vsync wait.
            SDL_DelayNS(SDL_NS_PER_SECOND / 120);
            return;
        }
#endif

        // Mark that we're rendering (callbacks shouldn't reconfigure surface mid-frame)
        isRenderingFrame_ = true;

        // Get current texture
        WGPUSurfaceTexture surfaceTexture;
        {
            MGFX_TRACE_SCOPE("mgfx.gpu", "acquireSwapchainTexture");
            wgpuSurfaceGetCurrentTexture(surface, &surfaceTexture);
        }

        // Handle non-success statuses
        if (surfaceTexture.status == WGPUSurfaceGetCurrentTextureStatus_Timeout) {
            // Timeout waiting for texture - skip this frame
            isRenderingFrame_ = false;
            return;
        }
        if (surfaceTexture.status == WGPUSurfaceGetCurrentTextureStatus_Outdated ||
            surfaceTexture.status == WGPUSurfaceGetCurrentTextureStatus_Lost) {
            // Surface needs reconfiguration - reconfigure and retry immediately
            // This is critical for macOS fullscreen transitions where the surface
            // becomes outdated during the animation but we need to keep rendering
            configureSurface();
            wgpuSurfaceGetCurrentTexture(surface, &surfaceTexture);
            // If retry also fails, skip this frame
            if (surfaceTexture.status != WGPUSurfaceGetCurrentTextureStatus_SuccessOptimal &&
                surfaceTexture.status != WGPUSurfaceGetCurrentTextureStatus_SuccessSuboptimal) {
                if (surfaceTexture.texture) wgpuTextureRelease(surfaceTexture.texture);
                isRenderingFrame_ = false;
                return;
            }
        }
        if (surfaceTexture.status != WGPUSurfaceGetCurrentTextureStatus_SuccessOptimal &&
            surfaceTexture.status != WGPUSurfaceGetCurrentTextureStatus_SuccessSuboptimal) {
            // Other error - skip frame
            isRenderingFrame_ = false;
            return;
        }
        if (!surfaceTexture.texture) {
            isRenderingFrame_ = false;
            return;
        }

        // On suboptimal, reconfigure surface for next frame (but still render this frame)
        if (surfaceTexture.status == WGPUSurfaceGetCurrentTextureStatus_SuccessSuboptimal) {
            configureSurface();
        }

        // Query actual texture dimensions from swapchain texture
        uint32_t textureWidth = wgpuTextureGetWidth(surfaceTexture.texture);
        uint32_t textureHeight = wgpuTextureGetHeight(surfaceTexture.texture);

        // Skip rendering if minimized (zero size)
        if (textureWidth == 0 || textureHeight == 0) {
            wgpuTextureRelease(surfaceTexture.texture);
            isRenderingFrame_ = false;
            return;
        }

        // Update stored dimensions if they differ (for user queries via width()/height())
        if (textureWidth != static_cast<uint32_t>(pixelWidth_.load()) ||
            textureHeight != static_cast<uint32_t>(pixelHeight_.load())) {
            pixelWidth_ = static_cast<int>(textureWidth);
            pixelHeight_ = static_cast<int>(textureHeight);
        }

#ifdef MGFX_HAS_IMGUI
        // Start ImGui frame BEFORE render pass
        if (imguiEnabled) {
            MGFX_TRACE_SCOPE("mgfx.imgui", "ImGui::newFrame");
            ImGui::SetCurrentContext(imguiContext);
            ImGui_ImplWGPU_NewFrame();
            ImGui_ImplSDL3_NewFrame();

            // Override ImGui's display size with actual texture dimensions
            // Use actual pixel/logical ratio instead of displayScale to handle
            // Windows DPI virtualization (where pixel size == logical size)
            ImGuiIO& io = ImGui::GetIO();
            // Scale is computed per-axis: logical sizes are rounded integers, so a
            // single width-derived scale can make logicalHeight * scale exceed the
            // texture height by a pixel, producing an out-of-bounds scissor rect.
            float scaleX = logicalWidth_ > 0
                ? static_cast<float>(textureWidth) / static_cast<float>(logicalWidth_) : 1.0f;
            float scaleY = logicalHeight_ > 0
                ? static_cast<float>(textureHeight) / static_cast<float>(logicalHeight_) : 1.0f;
            if (scaleX <= 0.0f) scaleX = 1.0f;
            if (scaleY <= 0.0f) scaleY = 1.0f;
            io.DisplaySize = ImVec2(static_cast<float>(logicalWidth_),
                                    static_cast<float>(logicalHeight_));
            io.DisplayFramebufferScale = ImVec2(scaleX, scaleY);

            ImGui::NewFrame();
            if (imguiCallback) {
                imguiCallback();
            }
            ImGui::Render();
        }
#endif

        // Graphite, post-processing and overlays share one ordered Dawn queue.
        // Let the CPU record the next frame while the GPU finishes this one.
        // On macOS we skip Space transitions above and wait once before present
        // around resizes below. Keep the old behavior for non-fullscreen frames.
#if defined(__APPLE__) && !TARGET_OS_IPHONE
        const bool syncGraphiteToCpu = skipPresent || !SDL_IsMainThread() ||
                                       !(SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN);
#elif defined(_WIN32)
        constexpr bool syncGraphiteToCpu = false;
#else
        constexpr bool syncGraphiteToCpu = true;
#endif

        // Post-processing: check if we should resize the pipeline
        bool usePostProcess = postProcessPipeline != nullptr &&
                              postProcessPipeline->isEnabled() &&
                              skiaRenderCallback && graphiteRecorder;
        if (usePostProcess) {
            if (postProcessPipeline->width() != static_cast<int>(textureWidth) ||
                postProcessPipeline->height() != static_cast<int>(textureHeight)) {
                postProcessPipeline->resize(static_cast<int>(textureWidth),
                                            static_cast<int>(textureHeight));
            }
        }

        // Skia Graphite rendering path
        std::unique_ptr<SkSurface> skSurface;
        if (skiaRenderCallback && graphiteRecorder) {
            MGFX_TRACE_SCOPE("mgfx.skia", "GraphiteRender");

            // Choose render target: post-process scene texture or swapchain
            WGPUTexture renderTarget = usePostProcess
                ? postProcessPipeline->sceneTexture()
                : surfaceTexture.texture;

            // Create SkSurface wrapping the render target
            {
                MGFX_TRACE_SCOPE("mgfx.skia", "makeSwapchainSurface");
                skSurface = graphiteRecorder->makeSwapchainSurface(
                    renderTarget,
                    static_cast<int>(textureWidth), static_cast<int>(textureHeight),
                    surfaceFormat
                );
            }

            if (skSurface) {
                // Call user's Skia render callback
                {
                    MGFX_TRACE_SCOPE("mgfx.skia", "userCallback");
                    SkCanvas* canvas = skSurface->getCanvas();
                    skiaRenderCallback(canvas);
                }

                // Snap and submit the recording to the GPU
                // NOTE: Keep skSurface alive until after snap - the surface destructor will
                // flush pending work, but snap() needs the device to still be tracked
                {
                    MGFX_TRACE_SCOPE("mgfx.skia", "snapAndSubmit");
                    graphiteRecorder->snapAndSubmit(syncGraphiteToCpu);
                }

                // Now we can destroy the surface
                skSurface.reset();
            } else {
                log::warn("MGFX: makeSwapchainSurface failed (texture: {}x{})",
                          textureWidth, textureHeight);
            }
        }

        // Process post-processing effects and blit to swapchain
        // Re-check postProcessPipeline since it may have been cleared during skiaRenderCallback
        // (e.g., when JS context is reloaded via loadScript)
        bool postProcessRenderedToSwapchain = false;
        if (usePostProcess && postProcessPipeline != nullptr) {
            MGFX_TRACE_SCOPE("mgfx.postprocess", "PostProcessPipeline::process");

            // Create render pass targeting swapchain
            WGPUTextureViewDescriptor viewDesc = {};
            viewDesc.format = surfaceFormat;
            viewDesc.dimension = WGPUTextureViewDimension_2D;
            viewDesc.mipLevelCount = 1;
            viewDesc.arrayLayerCount = 1;
            WGPUTextureView swapchainView = wgpuTextureCreateView(surfaceTexture.texture, &viewDesc);

            WGPUCommandEncoderDescriptor encoderDesc = {};
            WGPUCommandEncoder encoder = wgpuDeviceCreateCommandEncoder(context->device(), &encoderDesc);

            // Create render pass for post-process output
            WGPURenderPassColorAttachment colorAttachment = {};
            colorAttachment.view = swapchainView;
            colorAttachment.depthSlice = WGPU_DEPTH_SLICE_UNDEFINED;
            colorAttachment.loadOp = WGPULoadOp_Clear;
            colorAttachment.storeOp = WGPUStoreOp_Store;
            colorAttachment.clearValue = {0.0, 0.0, 0.0, 1.0};

            WGPURenderPassDescriptor passDesc = {};
            passDesc.colorAttachmentCount = 1;
            passDesc.colorAttachments = &colorAttachment;

            WGPURenderPassEncoder renderPass = wgpuCommandEncoderBeginRenderPass(encoder, &passDesc);

            // Process effect chain and blit to swapchain
            postProcessPipeline->process(renderPass, postProcessTime);

            wgpuRenderPassEncoderEnd(renderPass);
            wgpuRenderPassEncoderRelease(renderPass);

            // Submit
            WGPUCommandBufferDescriptor cmdBufDesc = {};
            WGPUCommandBuffer cmdBuffer = wgpuCommandEncoderFinish(encoder, &cmdBufDesc);
            wgpuQueueSubmit(context->queue(), 1, &cmdBuffer);
            wgpuCommandBufferRelease(cmdBuffer);
            wgpuCommandEncoderRelease(encoder);
            wgpuTextureViewRelease(swapchainView);

            postProcessRenderedToSwapchain = true;
        }

        // Overlay canvas - renders AFTER post-processing and the window's own WebGPU
        // drawing, BEFORE ImGui. This is for HUD elements that should NOT be affected
        // by post-processing effects, and for layers (Linux WebViews draw as one).
        bool overlayDrawn = false;
        auto drawOverlay = [&]() {
            if (!(overlayRenderCallback || !layers.empty()) || !graphiteRecorder) return false;
            MGFX_TRACE_SCOPE("mgfx.skia", "OverlayRender");

            // Create SkSurface wrapping the swapchain texture
            auto overlaySurface = graphiteRecorder->makeSwapchainSurface(
                surfaceTexture.texture,
                static_cast<int>(textureWidth), static_cast<int>(textureHeight),
                surfaceFormat
            );
            if (!overlaySurface) return false;

            SkCanvas* overlayCanvas = overlaySurface->getCanvas();
            if (overlayRenderCallback) overlayRenderCallback(overlayCanvas);
            // Copy: a layer may add or remove layers while drawing
            auto layersNow = layers;
            for (auto& layer : layersNow) {
                if (layer.draw) layer.draw(overlayCanvas);
            }
            graphiteRecorder->snapAndSubmit(syncGraphiteToCpu);
            overlaySurface.reset();
            return true;
        };
        // With WebGPU drawing of its own the window draws the overlay after that
        // drawing, and ImGui in a pass of its own after the overlay (below)
        const bool userWebGPU = static_cast<bool>(renderCallback) || static_cast<bool>(rawWgpuRenderCallback);
        const bool overlayAfterWebGPU = userWebGPU && (overlayRenderCallback || !layers.empty()) && graphiteRecorder;
        if (!overlayAfterWebGPU) overlayDrawn = drawOverlay();

        auto beginSwapchainPass = [&](WGPUCommandEncoder encoder, WGPUTextureView targetView, bool load) {
            WGPURenderPassColorAttachment colorAttachment = {};
            colorAttachment.view = targetView;
            colorAttachment.depthSlice = WGPU_DEPTH_SLICE_UNDEFINED;
            colorAttachment.loadOp = load ? WGPULoadOp_Load : WGPULoadOp_Clear;
            colorAttachment.storeOp = WGPUStoreOp_Store;
            colorAttachment.clearValue = {0.05, 0.05, 0.05, 1.0};

            WGPURenderPassDescriptor renderPassDesc = {};
            renderPassDesc.colorAttachmentCount = 1;
            renderPassDesc.colorAttachments = &colorAttachment;
            return wgpuCommandEncoderBeginRenderPass(encoder, &renderPassDesc);
        };
        auto renderImGui = [&]([[maybe_unused]] WGPURenderPassEncoder renderPass) {
#ifdef MGFX_HAS_IMGUI
            // ImGui overlay on top (skip for clean screenshot capture)
            if (imguiEnabled && !skipImGuiForScreenshot) {
                MGFX_TRACE_SCOPE("mgfx.imgui", "ImGui::RenderDrawData");
                ImGui::SetCurrentContext(imguiContext);
                ImGui_ImplWGPU_RenderDrawData(ImGui::GetDrawData(), renderPass);
            }
#endif
        };
        auto submit = [&](WGPUCommandEncoder encoder) {
            MGFX_TRACE_SCOPE("mgfx.gpu", "queueSubmit");
            WGPUCommandBufferDescriptor cmdBufferDesc = {};
            WGPUCommandBuffer cmdBuffer = wgpuCommandEncoderFinish(encoder, &cmdBufferDesc);
            wgpuQueueSubmit(context->queue(), 1, &cmdBuffer);
            wgpuCommandBufferRelease(cmdBuffer);
        };
        WGPUTextureViewDescriptor viewDesc = {};
        viewDesc.format = surfaceFormat;
        viewDesc.dimension = WGPUTextureViewDimension_2D;
        viewDesc.mipLevelCount = 1;
        viewDesc.arrayLayerCount = 1;
        WGPUCommandEncoderDescriptor encoderDesc = {};

        // Raw WebGPU rendering path (and ImGui overlay)
        bool needsWebGPUPass = static_cast<bool>(renderCallback) || static_cast<bool>(rawWgpuRenderCallback);
#ifdef MGFX_HAS_IMGUI
        needsWebGPUPass = needsWebGPUPass || imguiEnabled;
#endif

        if (needsWebGPUPass) {
            MGFX_TRACE_SCOPE("mgfx.gpu", "WebGPURenderPass");
            WGPUTextureView targetView = wgpuTextureCreateView(surfaceTexture.texture, &viewDesc);
            WGPUCommandEncoder encoder = wgpuDeviceCreateCommandEncoder(context->device(), &encoderDesc);

            // Call raw WebGPU callback first (it creates its own render pass for stencil support)
            if (rawWgpuRenderCallback) {
                MGFX_TRACE_SCOPE("mgfx.render", "rawWgpuCallback");
                rawWgpuRenderCallback(targetView, encoder);
            }

            // Begin render pass for regular callback and/or ImGui
            bool needsRenderPass = static_cast<bool>(renderCallback);
#ifdef MGFX_HAS_IMGUI
            needsRenderPass = needsRenderPass || (imguiEnabled && !overlayAfterWebGPU);
#endif
            if (needsRenderPass) {
                // If Skia/post-process/overlay already rendered, or raw callback ran, load the content
                bool contentAlreadyPresent = (skiaRenderCallback && graphiteRecorder) ||
                                             postProcessRenderedToSwapchain ||
                                             overlayDrawn ||
                                             rawWgpuRenderCallback;
                WGPURenderPassEncoder renderPass = beginSwapchainPass(encoder, targetView, contentAlreadyPresent);

                // Call user's render callback
                if (renderCallback) {
                    MGFX_TRACE_SCOPE("mgfx.render", "userRenderCallback");
                    renderCallback(renderPass);
                }

                if (!overlayAfterWebGPU) renderImGui(renderPass);

                wgpuRenderPassEncoderEnd(renderPass);
                wgpuRenderPassEncoderRelease(renderPass);
            }

            submit(encoder);

            // Cleanup frame resources
            wgpuCommandEncoderRelease(encoder);
            wgpuTextureViewRelease(targetView);
        }

        if (overlayAfterWebGPU) {
            // The queue orders the overlay after the submission above
            drawOverlay();
#ifdef MGFX_HAS_IMGUI
            if (imguiEnabled && !skipImGuiForScreenshot) {
                WGPUTextureView targetView = wgpuTextureCreateView(surfaceTexture.texture, &viewDesc);
                WGPUCommandEncoder encoder = wgpuDeviceCreateCommandEncoder(context->device(), &encoderDesc);
                WGPURenderPassEncoder renderPass = beginSwapchainPass(encoder, targetView, true);
                renderImGui(renderPass);
                wgpuRenderPassEncoderEnd(renderPass);
                wgpuRenderPassEncoderRelease(renderPass);
                submit(encoder);
                wgpuCommandEncoderRelease(encoder);
                wgpuTextureViewRelease(targetView);
            }
#endif
        }

        // Call post-render callback (for screenshots) before present
        if (postRenderCallback) {
            postRenderCallback(surfaceTexture.texture,
                               static_cast<int>(textureWidth),
                               static_cast<int>(textureHeight));
        }

        if (runCaptureCallback) {
            runCaptureCallback(surfaceTexture.texture, static_cast<int>(textureWidth),
                               static_cast<int>(textureHeight));
        }

        // Present (vsync happens here with Fifo mode)
        // Skip present for offline rendering (video recording) to avoid vsync blocking
        // On Emscripten, the browser handles presentation via requestAnimationFrame
#ifndef __EMSCRIPTEN__
#if defined(__APPLE__) && !TARGET_OS_IPHONE
        // Around a resize, wait for this frame's GPU work before presenting. Dawn
        // presents with a bare [drawable present]; while the window is changing size
        // (live resize, animated zoom) and for a moment after, a drawable presented
        // before its command buffers complete can leave the CAMetalLayer pool
        // exhausted, so a later -[CAMetalLayer nextDrawable] blocks for its full 1s
        // timeout. With presentsWithTransaction on, Apple also requires the work to
        // be scheduled before present. Outside resizes, frames are not synced so
        // CPU and GPU keep overlapping.
        if (!skipPresent && (presentsWithTransaction_ || recentlyReconfigured())) {
            MGFX_TRACE_SCOPE("mgfx.gpu", "waitForGpuBeforePresent");
            waitForSubmittedWork();
        }
#endif
        if (!skipPresent) {
            MGFX_TRACE_SCOPE("mgfx.gpu", "present");
            const auto status = wgpuSurfacePresent(surface);
            if (config.benchmark && status == WGPUStatus_Success && ++presents % 60 == 30) {
                const auto now = std::chrono::steady_clock::now();
                if (presents > 30) {
                    const double seconds = std::chrono::duration<double>(now - benchmarkStart).count();
                    log::info("MGFX benchmark: {}x{} {} {} {:.2f} FPS", textureWidth, textureHeight,
                              (SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN) ? "fullscreen" : "windowed",
                              presentMode == WGPUPresentMode_Fifo ? "fifo" : "immediate", 60.0 / seconds);
                    std::fflush(stdout);
                }
                benchmarkStart = now;
            }
        }
#endif

        wgpuTextureRelease(surfaceTexture.texture);

        // Done rendering - safe to reconfigure surface now
        isRenderingFrame_ = false;
    }
};

// Window public interface

Window::Window(Context& ctx, const Config& config)
    : impl_(std::make_unique<Impl>(ctx, config)) {
    // Lets code that is only given the SDL window find its mgfx::Window
    // (e.g. Linux WebViews, which draw through it)
    if (impl_->window) {
        SDL_SetPointerProperty(SDL_GetWindowProperties(impl_->window), kSdlWindowProperty, this);
    }
}

Window* Window::fromSdlWindow(SDL_Window* sdlWindow) {
    if (!sdlWindow) return nullptr;
    return static_cast<Window*>(
        SDL_GetPointerProperty(SDL_GetWindowProperties(sdlWindow), kSdlWindowProperty, nullptr));
}

Window::~Window() {
    lifetime_.reset();
    // Never leave the user with a frozen or invisible pointer
    if (impl_) {
        impl_->pointerLock_.reset();
        if (impl_->currentCursor_ == CursorType::Hidden) setCursor(CursorType::Arrow);
    }
    // Layers can outlive the window (e.g. a WebView kept after its window
    // closed): tell them before it goes
    if (impl_) {
        auto layers = std::move(impl_->layers);
        impl_->layers.clear();
        for (auto& layer : layers) {
            if (layer.onDetach) layer.onDetach();
        }
    }
}

void Window::rebindContext(Context& ctx) {
    impl_->context = &ctx;
}

WindowID Window::id() const {
    return impl_->windowId;
}

void Window::setRenderCallback(RenderCallback callback) {
    impl_->renderCallback = std::move(callback);
}

void Window::setRawWgpuRenderCallback(RawWgpuRenderCallback callback) {
    impl_->rawWgpuRenderCallback = std::move(callback);
}

void Window::setEventCallback(EventCallback callback) {
    impl_->eventCallback = std::move(callback);
}

void Window::setPostRenderCallback(PostRenderCallback callback) {
    impl_->postRenderCallback = std::move(callback);
}

void Window::setRunCaptureCallback(PostRenderCallback callback) {
    impl_->runCaptureCallback = std::move(callback);
}

int Window::width() const {
    return impl_->logicalWidth_;
}

int Window::height() const {
    return impl_->logicalHeight_;
}

int Window::pixelWidth() const {
    return impl_->pixelWidth_;
}

int Window::pixelHeight() const {
    return impl_->pixelHeight_;
}

float Window::displayScale() const {
#ifdef __EMSCRIPTEN__
    // SDL doesn't report HiDPI correctly in Emscripten, use browser API
    return static_cast<float>(emscripten_get_device_pixel_ratio());
#else
    float scale = SDL_GetWindowDisplayScale(impl_->window);
    // Guard against invalid scale during fullscreen transitions
    if (scale <= 0.0f) scale = 1.0f;
    return scale;
#endif
}

float Window::sdlUnitsPerLogical() const {
    return impl_->sdlUnitsPerLogical();
}

float Window::effectiveScale() const {
    const float ratio = width() > 0
        ? static_cast<float>(pixelWidth()) / static_cast<float>(width())
        : 1.0f;
    return (ratio > 1.01f) ? displayScale() : 1.0f;
}

WGPUTextureFormat Window::surfaceFormat() const {
    return impl_->surfaceFormat;
}

WGPUDevice Window::device() const {
    return impl_->context->device();
}

WGPUQueue Window::queue() const {
    return impl_->context->queue();
}

WGPUInstance Window::instance() const {
    return impl_->context->instance();
}

void Window::setTitle(const char* title) {
    if (impl_->window) {
        SDL_SetWindowTitle(impl_->window, title);
    }
}

void Window::setSize(int width, int height) {
    if (impl_->window) {
        // Update logical dimensions immediately so JS sees new values
        impl_->logicalWidth_ = width;
        impl_->logicalHeight_ = height;

        // Calculate pixel dimensions based on display scale
        const float scale = displayScale();
        int pixelWidth = static_cast<int>(width * scale);
        int pixelHeight = static_cast<int>(height * scale);
        impl_->pixelWidth_ = pixelWidth;
        impl_->pixelHeight_ = pixelHeight;

        // Set the window size (SDL units: physical pixels on Windows)
        SDL_SetWindowSize(impl_->window, impl_->toSdlUnits(width), impl_->toSdlUnits(height));

        // Reconfigure the surface with the new dimensions
        // If we're mid-frame, defer to avoid invalidating the current texture
        if (impl_->isRenderingFrame_) {
            impl_->pendingResize_ = true;
        } else {
            impl_->configureSurface(pixelWidth, pixelHeight);
        }
    }
}

void Window::setSizePixels(int width, int height, int pixelWidth, int pixelHeight) {
    if (!impl_->window) return;
    if (pixelWidth <= 0 || pixelHeight <= 0) { setSize(width, height); return; }

    impl_->logicalWidth_ = width;
    impl_->logicalHeight_ = height;
    impl_->pixelWidth_ = pixelWidth;
    impl_->pixelHeight_ = pixelHeight;

    // Do NOT derive pixels from SDL's display scale — that's the frozen value we're
    // routing around. The caller supplies the true backing pixel size.
    // EXTERNAL windows (a wrapped DAW HWND) are the HOST's to size: win32's
    // SetWindowSize is NOT a no-op there, and width/height are LOGICAL units
    // while the HWND is sized in physical pixels — resizing it here echoes back
    // as WM_SIZE -> another setSizePixels, shrinking the window by the display
    // scale every round trip.
    if (!(SDL_GetWindowFlags(impl_->window) & SDL_WINDOW_EXTERNAL)) {
        SDL_SetWindowSize(impl_->window, impl_->toSdlUnits(width), impl_->toSdlUnits(height));
    }

    if (impl_->isRenderingFrame_) {
        impl_->pendingResize_ = true;
        impl_->pendingPixelWidth_ = pixelWidth;
        impl_->pendingPixelHeight_ = pixelHeight;
    } else {
        impl_->configureSurface(pixelWidth, pixelHeight);
    }
}

void Window::setAspectRatio(int numerator, int denominator) {
    if (impl_->window) {
        if (numerator > 0 && denominator > 0) {
            float ratio = static_cast<float>(numerator) / denominator;
            SDL_SetWindowAspectRatio(impl_->window, ratio, ratio);
        } else {
            SDL_SetWindowAspectRatio(impl_->window, 0.0f, 0.0f);
        }
    }
}

void Window::getPosition(int& x, int& y) const {
    if (impl_->window) {
        SDL_GetWindowPosition(impl_->window, &x, &y);
    } else {
        x = y = 0;
    }
}

void Window::setPosition(int x, int y) {
    if (impl_->window) {
        SDL_SetWindowPosition(impl_->window, x, y);
    }
}

void Window::getBounds(int& x, int& y, int& w, int& h) const {
    if (impl_->window) {
        SDL_GetWindowPosition(impl_->window, &x, &y);
        w = impl_->logicalWidth_;
        h = impl_->logicalHeight_;
    } else {
        x = y = w = h = 0;
    }
}

void Window::setPositionRelativeTo(Window* parent, int offsetX, int offsetY) {
    if (!impl_->window || !parent) return;
    int px, py;
    parent->getPosition(px, py);
    setPosition(px + offsetX, py + offsetY);
}

void Window::close() {
    impl_->context->requestWindowClose(id());
}

Window* Window::popupParent() const {
    return impl_->isPopupChild ? impl_->config.parent : nullptr;
}

void Window::markClosing() {
    impl_->shouldClose_ = true;
}

bool Window::shouldClose() const {
    return impl_->shouldClose_;
}

void Window::show() {
    if (impl_->window) {
        SDL_ShowWindow(impl_->window);
    }
}

void Window::hide() {
    if (impl_->window) {
        SDL_HideWindow(impl_->window);
    }
}

bool Window::isVisible() const {
    if (!impl_->window) return false;
    return (SDL_GetWindowFlags(impl_->window) & SDL_WINDOW_HIDDEN) == 0;
}

void Window::minimize() {
    if (impl_->window) {
        SDL_MinimizeWindow(impl_->window);
    }
}

void Window::maximize() {
    if (impl_->window) {
        SDL_MaximizeWindow(impl_->window);
    }
}

void Window::restore() {
    if (impl_->window) {
        SDL_RestoreWindow(impl_->window);
    }
}

bool Window::isMinimized() const {
    if (!impl_->window) return false;
    return (SDL_GetWindowFlags(impl_->window) & SDL_WINDOW_MINIMIZED) != 0;
}

bool Window::isMaximized() const {
    if (!impl_->window) return false;
    return (SDL_GetWindowFlags(impl_->window) & SDL_WINDOW_MAXIMIZED) != 0;
}

void Window::setFullscreen(bool fullscreen) {
    if (impl_->window) {
        SDL_SetWindowFullscreen(impl_->window, fullscreen);
    }
}

bool Window::isFullscreen() const {
    if (!impl_->window) return false;
    return (SDL_GetWindowFlags(impl_->window) & SDL_WINDOW_FULLSCREEN) != 0;
}

void Window::focus() {
    if (impl_->window) {
        SDL_RaiseWindow(impl_->window);
    }
}

void Window::raise() {
    if (impl_->window) {
        SDL_RaiseWindow(impl_->window);
    }
}

bool Window::hasFocus() const {
    if (!impl_->window) return false;
    return (SDL_GetWindowFlags(impl_->window) & SDL_WINDOW_INPUT_FOCUS) != 0;
}

void Window::invalidate() {
    bool wasClean = !impl_->isDirty_.exchange(true, std::memory_order_acq_rel);
    if (wasClean) {
        // Notify context that a window needs redraw
        impl_->context->notifyDirty();
    }
}

bool Window::isDirty() const {
    return impl_->isDirty_.load(std::memory_order_acquire);
}

void Window::clearDirty() {
    impl_->isDirty_.exchange(false, std::memory_order_acq_rel);
}

void Window::setCursor(CursorType type) {
    if (impl_->currentCursor_ != type) {
        CursorType oldType = impl_->currentCursor_;
        impl_->currentCursor_ = type;

        if (type == CursorType::Hidden) {
#if defined(__APPLE__) && !TARGET_OS_IPHONE
            // Use CoreGraphics for reliable cursor hiding in embedded mode
            platformHideCursor();
#else
            SDL_HideCursor();
#endif
        } else {
            // If we were hidden, show cursor first
            if (oldType == CursorType::Hidden) {
#if defined(__APPLE__) && !TARGET_OS_IPHONE
                platformShowCursor();
#else
                SDL_ShowCursor();
#endif
            }
            SDL_SetCursor(detail::getSDLCursor(type));
        }
    }
}

CursorType Window::cursor() const {
    return impl_->currentCursor_;
}

void Window::warpPointer(float x, float y) {
    if (impl_->window) {
        const float s = impl_->sdlUnitsPerLogical();
        SDL_WarpMouseInWindow(impl_->window, x * s, y * s);
    }
}

bool Window::setPointerLocked(bool locked) {
    if (locked == pointerLocked()) return true;
    if (!locked) {
        impl_->pointerLock_.reset();
        impl_->pointerUnlocked_ = true;
        return true;
    }
#if (defined(__APPLE__) && !TARGET_OS_IPHONE) || defined(_WIN32)
    impl_->pointerLock_ = detail::PointerLock::create();
#endif
    if (!impl_->pointerLock_) return false;
    impl_->lockedX_ = impl_->pointerX_;
    impl_->lockedY_ = impl_->pointerY_;
    impl_->lockedWithButton_ = impl_->pointerLock_->isPrimaryButtonDown();
    impl_->pointerUnlocked_ = false;
    return true;
}

bool Window::pointerLocked() const {
    return impl_->pointerLock_ != nullptr;
}

bool Window::applyPointerLock(Event& event) {
    const bool isButton = event.type == Event::Type::MouseButtonDown ||
                          event.type == Event::Type::MouseButtonUp;
    if (!isButton && event.type != Event::Type::MouseMotion) return true;

    if (isButton && event.button.button == SDL_BUTTON_LEFT && std::exchange(impl_->ignoreNextRelease_, false) &&
        event.type == Event::Type::MouseButtonUp) {
        return false;
    }

    if (pointerLocked()) {
        // pumpPointerLock() reports the movement
        if (!isButton) return false;
        // Movement made before the click comes first
        dispatchLockedMotion();
        event.button.x = impl_->lockedX_;
        event.button.y = impl_->lockedY_;
        return true;
    }

    impl_->pointerX_ = isButton ? event.button.x : event.motion.x;
    impl_->pointerY_ = isButton ? event.button.y : event.motion.y;
    return true;
}

void Window::pumpPointerLock() {
    dispatchLockedMotion();

    if (pointerLocked() && impl_->lockedWithButton_ && !impl_->pointerLock_->isPrimaryButtonDown()) {
        impl_->lockedWithButton_ = false;
        impl_->ignoreNextRelease_ = true;  // It may just be late
        Event event = {};
        event.type = Event::Type::MouseButtonUp;
        event.button.button = SDL_BUTTON_LEFT;
        event.button.clicks = 1;
        event.button.x = impl_->lockedX_;
        event.button.y = impl_->lockedY_;
        dispatchPointerEvent(event);
    }

    if (!pointerLocked() && std::exchange(impl_->pointerUnlocked_, false)) {
        Event event = {};
        event.type = Event::Type::MouseMotion;
        event.motion.state = static_cast<MouseButton>(SDL_GetMouseState(nullptr, nullptr));
        event.motion.x = impl_->pointerX_;
        event.motion.y = impl_->pointerY_;
        dispatchPointerEvent(event);
    }
}

void Window::dispatchLockedMotion() {
    if (!pointerLocked()) return;
    const auto delta = impl_->pointerLock_->takeDelta();
    if (delta.x == 0.0f && delta.y == 0.0f) return;

    const float s = impl_->sdlUnitsPerLogical();
    impl_->lockedX_ += delta.x / s;
    impl_->lockedY_ += delta.y / s;
    Event event = {};
    event.type = Event::Type::MouseMotion;
    event.motion.state = static_cast<MouseButton>(SDL_GetMouseState(nullptr, nullptr));
    event.motion.x = impl_->lockedX_;
    event.motion.y = impl_->lockedY_;
    event.motion.xrel = delta.x / s;
    event.motion.yrel = delta.y / s;
    dispatchPointerEvent(event);
}

void Window::dispatchPointerEvent(const Event& source) {
    Event event = source;
    event.windowID = id();
    event.timestamp = SDL_GetTicksNS();
    if (!dispatchEventToLayers(event) && hasEventCallback()) dispatchEvent(event);
}

SDL_Window* Window::sdlWindow() const {
    return impl_->window;
}

WGPUSurface Window::surface() const {
    return impl_->surface;
}

#ifdef MGFX_HAS_IMGUI
void Window::setImGuiCallback(ImGuiCallback callback) {
    impl_->imguiCallback = std::move(callback);
}

bool Window::imguiEnabled() const {
    return impl_->imguiEnabled;
}

ImGuiContext* Window::imguiContext() const {
    return impl_->imguiContext;
}

bool Window::imguiWantCaptureMouse() const {
    if (!impl_->imguiEnabled) return false;
    ImGui::SetCurrentContext(impl_->imguiContext);
    return ImGui::GetIO().WantCaptureMouse;
}

bool Window::imguiWantCaptureKeyboard() const {
    if (!impl_->imguiEnabled) return false;
    ImGui::SetCurrentContext(impl_->imguiContext);
    return ImGui::GetIO().WantCaptureKeyboard;
}

void Window::processSDLEvent(const SDL_Event& sdlEvent) {
    if (!impl_->imguiEnabled) return;
    ImGui::SetCurrentContext(impl_->imguiContext);

    // ImGui runs in logical coordinates (io.DisplaySize is the logical size), so
    // convert SDL mouse positions when SDL works in physical pixels (Windows).
    const float s = impl_->sdlUnitsPerLogical();
    if (s != 1.0f) {
        SDL_Event e = sdlEvent;
        switch (e.type) {
            case SDL_EVENT_MOUSE_MOTION:
                e.motion.x /= s; e.motion.y /= s;
                e.motion.xrel /= s; e.motion.yrel /= s;
                break;
            case SDL_EVENT_MOUSE_BUTTON_DOWN:
            case SDL_EVENT_MOUSE_BUTTON_UP:
                e.button.x /= s; e.button.y /= s;
                break;
            case SDL_EVENT_MOUSE_WHEEL:
                e.wheel.mouse_x /= s; e.wheel.mouse_y /= s;
                break;
            default:
                break;
        }
        ImGui_ImplSDL3_ProcessEvent(&e);
        return;
    }
    ImGui_ImplSDL3_ProcessEvent(&sdlEvent);
}

bool Window::isMouseEvent(Event::Type type) const {
    return impl_->isMouseEvent(type);
}

bool Window::isKeyboardEvent(Event::Type type) const {
    return impl_->isKeyboardEvent(type);
}
#endif

#ifdef MGFX_HAS_IMGUI
void Window::rebuildImGuiFonts() {
    if (!impl_->imguiEnabled) return;
    ImGui::SetCurrentContext(impl_->imguiContext);
    impl_->rebuildImGuiFonts();
}

void Window::setSkipImGuiForScreenshot(bool skip) {
    impl_->skipImGuiForScreenshot = skip;
}
#endif

void Window::setSkipPresent(bool skip) {
    impl_->skipPresent = skip;
}

void Window::setSkiaRenderCallback(SkiaRenderCallback callback) {
    impl_->skiaRenderCallback = std::move(callback);

    // Create recorder if we have a callback and don't have one yet
    if (impl_->skiaRenderCallback && !impl_->graphiteRecorder) {
        GraphiteContext* graphiteCtx = impl_->context->graphiteContext();
        if (graphiteCtx) {
            impl_->graphiteRecorder = graphiteCtx->makeRecorder();
        }
    }
}

bool Window::skiaEnabled() const {
    return impl_->graphiteRecorder != nullptr && impl_->skiaRenderCallback != nullptr;
}

GraphiteRecorder* Window::graphiteRecorder() const {
    return impl_->graphiteRecorder.get();
}

void Window::setPostProcessPipeline(PostProcessPipeline* pipeline) {
    impl_->postProcessPipeline = pipeline;
}

PostProcessPipeline* Window::postProcessPipeline() const {
    return impl_->postProcessPipeline;
}

void Window::setPostProcessTime(float time) {
    impl_->postProcessTime = time;
}

int Window::addLayer(SkiaRenderCallback draw, LayerEventCallback onEvent, std::function<void()> onDetach) {
    // Layers draw with Skia even in a window that doesn't otherwise
    if (draw && !impl_->graphiteRecorder) {
        if (GraphiteContext* graphiteCtx = impl_->context->graphiteContext()) {
            impl_->graphiteRecorder = graphiteCtx->makeRecorder();
        }
    }
    const int id = impl_->nextLayerId++;
    impl_->layers.push_back({id, std::move(draw), std::move(onEvent), std::move(onDetach)});
    return id;
}

void Window::removeLayer(int id) {
    std::erase_if(impl_->layers, [id](const Impl::Layer& l) { return l.id == id; });
}

bool Window::dispatchEventToLayers(const Event& event) {
    if (impl_->layers.empty()) return false;
    auto layersNow = impl_->layers;
    for (auto it = layersNow.rbegin(); it != layersNow.rend(); ++it) {
        if (it->onEvent && it->onEvent(event)) return true;
    }
    return false;
}

void Window::setOverlayRenderCallback(SkiaRenderCallback callback) {
    impl_->overlayRenderCallback = std::move(callback);

    // Create recorder if we have a callback and don't have one yet
    if (impl_->overlayRenderCallback && !impl_->graphiteRecorder) {
        GraphiteContext* graphiteCtx = impl_->context->graphiteContext();
        if (graphiteCtx) {
            impl_->graphiteRecorder = graphiteCtx->makeRecorder();
        }
    }
}

// Internal methods for Context
bool Window::handleResize() {
    return impl_->handleResize();
}

void Window::renderFrame() {
    impl_->renderFrame();
}

void Window::dispatchEvent(const Event& event) {
    if (impl_->eventCallback) {
        impl_->eventCallback(event);
    }

    // Mark window as needing redraw for visual events
    // (Close events don't need redraw - window is going away)
    if (event.type != Event::Type::WindowCloseRequested &&
        event.type != Event::Type::Quit) {
        invalidate();
    }
}

bool Window::hasEventCallback() const {
    return static_cast<bool>(impl_->eventCallback);
}

void Window::setPresentsWithTransaction(bool enabled) {
    if (impl_->presentsWithTransaction_ == enabled) {
        return;
    }
    impl_->presentsWithTransaction_ = enabled;
    SDL_SetWGPUSurfacePresentsWithTransaction(impl_->window, enabled);
}

bool Window::inLiveResize() const {
    return SDL_GetWGPUSurfaceInLiveResize(impl_->window);
}

// ─────────────────────────────────────────────────────────────────────────────
// SubView Management
// ─────────────────────────────────────────────────────────────────────────────

#ifdef MGFX_HAS_WEBVIEW

SubView* Window::addSubView(std::unique_ptr<SubView> subView, const SubViewConfig& config)
{
    if (!subView) {
        return nullptr;
    }

    // Attach the SubView to this window
    if (!subView->attach(this, config)) {
        log::error("Window: Failed to attach SubView");
        return nullptr;
    }

    // Store ownership
    SubView* rawPtr = subView.get();
    impl_->subViews.push_back(std::move(subView));
    return rawPtr;
}

void Window::removeSubView(SubView* subView)
{
    if (!subView) {
        return;
    }

    auto it = std::find_if(impl_->subViews.begin(), impl_->subViews.end(),
        [subView](const std::unique_ptr<SubView>& sv) {
            return sv.get() == subView;
        });

    if (it != impl_->subViews.end()) {
        // Detach first, then remove
        (*it)->detach();
        impl_->subViews.erase(it);
    }
}

size_t Window::subViewCount() const
{
    return impl_->subViews.size();
}

SubView* Window::subViewAt(size_t index) const
{
    if (index >= impl_->subViews.size()) {
        return nullptr;
    }
    return impl_->subViews[index].get();
}

WebViewSubView* Window::createWebView(const WebViewConfig& webViewConfig,
                                       const SubViewConfig& subViewConfig)
{
    auto webView = std::make_unique<WebViewSubView>(webViewConfig);
    SubView* added = addSubView(std::move(webView), subViewConfig);
    return static_cast<WebViewSubView*>(added);
}

#endif // MGFX_HAS_WEBVIEW

} // namespace mgfx
