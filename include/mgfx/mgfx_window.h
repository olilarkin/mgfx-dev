#pragma once

#include "mgfx_types.h"
#include "mgfx_events.h"
#include <memory>

/**
 * @ingroup Core
 * @file mgfx_window.h
 * @brief Window class for individual window management
 */

struct SDL_Window;
union SDL_Event;

namespace mgfx {

class GraphiteRecorder;
class PostProcessPipeline;
class SubView;
struct SubViewConfig;

#ifdef MGFX_HAS_WEBVIEW
class WebViewSubView;
struct WebViewConfig;
#endif

class MGFX_API Window {
public:
    ~Window();

    // Non-copyable
    Window(const Window&) = delete;
    Window& operator=(const Window&) = delete;

    // The context registers this exact address for the lifetime of the window.
    Window(Window&&) = delete;
    Window& operator=(Window&&) = delete;

    // Window identification
    WindowID id() const;

    // Callbacks
    void setRenderCallback(RenderCallback callback);
    void setRawWgpuRenderCallback(RawWgpuRenderCallback callback);  // For stencil-based rendering
    void setEventCallback(EventCallback callback);
    void setPostRenderCallback(PostRenderCallback callback);

    // Dimensions (logical coordinates)
    int width() const;
    int height() const;

    // Dimensions (pixel coordinates, may differ on high-DPI)
    int pixelWidth() const;
    int pixelHeight() const;

    // Display scale factor (1.0 = standard, 2.0 = Retina/HiDPI)
    float displayScale() const;

    // Effective HiDPI scale for canvas/text. Returns displayScale() on true HiDPI
    // displays (pixel size > logical size), and 1.0 when the platform virtualizes
    // at 1x (e.g. Windows DPI scaling). Scale a canvas by this and draw in logical coords.
    float effectiveScale() const;

    // Surface format
    WGPUTextureFormat surfaceFormat() const;

    // WebGPU resources (shared via Context)
    WGPUDevice device() const;
    WGPUQueue queue() const;
    WGPUInstance instance() const;

    // Window control
    void setTitle(const char* title);
    void setSize(int width, int height);
    // Resize the drawable using an explicitly supplied pixel size instead of
    // deriving it from SDL's display scale. Embedded (parent-view) windows have
    // no live NSWindow, so SDL_SetWindowSize is a no-op and SDL's cached pixel
    // size (hence SDL_GetWindowDisplayScale) freezes at the creation size — which
    // pins the swapchain drawable and makes host resizes render blurry/stretched.
    // The embedder passes the real backing pixels (e.g. from the parent NSView's
    // convertSizeToBacking:) so the surface reconfigures to the correct resolution.
    void setSizePixels(int logicalWidth, int logicalHeight, int pixelWidth, int pixelHeight);
    void setAspectRatio(int numerator, int denominator);  // 0,0 to disable constraint
    // Request deferred destruction. Repeated requests are harmless while alive.
    void close();
    bool shouldClose() const;

    // Window positioning (screen coordinates)
    void getPosition(int& x, int& y) const;
    void setPosition(int x, int y);
    void getBounds(int& x, int& y, int& w, int& h) const;
    void setPositionRelativeTo(Window* parent, int offsetX, int offsetY);

    // Visibility
    void show();
    void hide();
    bool isVisible() const;

    // Window state
    void minimize();
    void maximize();
    void restore();
    bool isMinimized() const;
    bool isMaximized() const;

    // Fullscreen
    void setFullscreen(bool fullscreen);
    bool isFullscreen() const;

    // Focus
    void focus();
    void raise();
    bool hasFocus() const;

    // On-demand rendering (power efficiency)
    void invalidate();      // Mark window as needing redraw (thread-safe)
    bool isDirty() const;   // Check if window needs redrawing
    void clearDirty();      // Mark as clean after rendering

    // Cursor control
    void setCursor(CursorType type);
    CursorType cursor() const;
    /// Move the pointer to window-local (logical) coordinates — e.g. warping
    /// it back to a knob after a hidden-cursor drag.
    void warpPointer(float x, float y);
    /// Hold the pointer still, so that a drag isn't stopped by the edge of the
    /// screen. Until it is unlocked, mouse motion and button events carry a
    /// virtual position that keeps moving, beyond the window if need be. If
    /// the primary button is down when locking and its release goes missing
    /// (e.g. another app takes over), a MouseButtonUp is delivered for it.
    /// This doesn't hide the pointer: see setCursor(). UI thread only.
    /// Returns whether the pointer is now in the requested state: locking is
    /// supported on macOS and Windows.
    bool setPointerLocked(bool locked);
    bool pointerLocked() const;

    // Platform handles
    SDL_Window* sdlWindow() const;
    /// The mgfx::Window that owns an SDL window, or nullptr
    static Window* fromSdlWindow(SDL_Window* sdlWindow);
    static constexpr const char* kSdlWindowProperty = "mgfx.window";
    WGPUSurface surface() const;

    // Internal use by Context
    bool handleResize();  // Returns true if the surface was reconfigured (size changed)
    void renderFrame();
    void dispatchEvent(const Event& event);
    bool applyPointerLock(Event& event);  // Returns false if the event must be dropped
    void pumpPointerLock();  // Deliver movement made while the pointer is locked
    bool hasEventCallback() const;
    void setPresentsWithTransaction(bool enabled);  // macOS: toggle smooth resize mode
    bool inLiveResize() const;  // macOS: true while the user drags a window edge/corner

    // SDL window units per MGFX logical unit. MGFX sizes and mouse coordinates
    // are logical (DPI-independent) on every platform. On macOS SDL already works
    // in logical points, so this is 1.0. On Windows SDL works in physical pixels,
    // so for standalone highDPI windows it is the display scale (e.g. 2.0 at 200%).
    float sdlUnitsPerLogical() const;

#ifdef MGFX_HAS_IMGUI
    void processSDLEvent(const SDL_Event& sdlEvent);
    bool isMouseEvent(Event::Type type) const;
    bool isKeyboardEvent(Event::Type type) const;
#endif

#ifdef MGFX_HAS_IMGUI
    // ImGui integration
    void setImGuiCallback(ImGuiCallback callback);
    bool imguiEnabled() const;
    ImGuiContext* imguiContext() const;
    bool imguiWantCaptureMouse() const;
    bool imguiWantCaptureKeyboard() const;
#endif

#ifdef MGFX_HAS_IMGUI
    // Rebuild ImGui fonts for current display scale (call on display scale change)
    void rebuildImGuiFonts();

    // Skip ImGui rendering for screenshot capture (used by Screenshot class)
    void setSkipImGuiForScreenshot(bool skip);
#endif

    // Skip present/vsync for offline rendering (video recording)
    // When enabled, frames render as fast as possible without waiting for vsync
    void setSkipPresent(bool skip);

    // Skia Graphite integration
    void setSkiaRenderCallback(SkiaRenderCallback callback);
    bool skiaEnabled() const;
    GraphiteRecorder* graphiteRecorder() const;

    // Post-processing pipeline
    void setPostProcessPipeline(PostProcessPipeline* pipeline);
    PostProcessPipeline* postProcessPipeline() const;
    void setPostProcessTime(float time);  // Set time for animated effects

    // Overlay canvas - renders AFTER post-processing, BEFORE ImGui
    // Use for HUD elements that should not be affected by CRT/bloom effects
    void setOverlayRenderCallback(SkiaRenderCallback callback);

    // Layers - views that MGFX draws itself (e.g. WebViews on Linux, which
    // render offscreen). Each frame, after the overlay canvas and before ImGui,
    // every layer draws onto a canvas in pixels. Layers also see the window's
    // events before its event callback: returning true consumes the event.
    using LayerEventCallback = std::function<bool(const Event& event)>;
    /// Add a layer; returns its id for removeLayer(). onDetach is called if the
    /// window is destroyed first: after it, the layer must not use the window.
    int addLayer(SkiaRenderCallback draw, LayerEventCallback onEvent = nullptr,
                 std::function<void()> onDetach = nullptr);
    void removeLayer(int id);
    /// Offer an event to the layers, topmost first. Returns true if one consumed it.
    bool dispatchEventToLayers(const Event& event);

#ifdef MGFX_HAS_WEBVIEW
    // -------------------------------------------------------------------------
    // SubView Management
    // -------------------------------------------------------------------------

    /// Add a SubView to this window
    /// @param subView The SubView to add (ownership transferred)
    /// @param config Position and configuration for the SubView
    /// @return Pointer to the added SubView, or nullptr on failure
    SubView* addSubView(std::unique_ptr<SubView> subView, const SubViewConfig& config);

    /// Remove a SubView from this window
    /// @param subView The SubView to remove
    void removeSubView(SubView* subView);

    /// Get the number of SubViews attached to this window
    size_t subViewCount() const;

    /// Get a SubView by index
    SubView* subViewAt(size_t index) const;

    /// Convenience factory: Create and attach a WebViewSubView
    /// @param webViewConfig Configuration for the WebView content
    /// @param subViewConfig Position and configuration for the SubView
    /// @return Pointer to the created WebViewSubView, or nullptr on failure
    WebViewSubView* createWebView(const WebViewConfig& webViewConfig,
                                   const SubViewConfig& subViewConfig);
#endif

private:
    void dispatchLockedMotion();
    void dispatchPointerEvent(const Event& event);
    friend class Context;
    friend class WindowRef;
    void setRunCaptureCallback(PostRenderCallback callback);
    Window* popupParent() const;
    void markClosing();
    void rebindContext(Context& ctx);
    std::shared_ptr<void> lifetime_ = std::make_shared<int>(0);
    Window(Context& ctx, const Config& config);

    struct Impl;
    std::unique_ptr<Impl> impl_;
};

// A non-owning reference for clients that outlive a window. Use on the window
// thread or within a context callback. This does not pin a window across threads.
class WindowRef {
public:
    WindowRef(Window* window = nullptr) : window_(window) {
        if (window) lifetime_ = window->lifetime_;
    }

    Window* get() const { return lifetime_.expired() ? nullptr : window_; }
    Window* operator->() const { return get(); }
    operator Window*() const { return get(); }

private:
    Window* window_;
    std::weak_ptr<void> lifetime_;
};

// Platform-specific cursor hiding (more reliable than SDL in embedded mode)
// macOS only - iOS/visionOS have no cursor
#ifdef __APPLE__
#include <TargetConditionals.h>
#if !TARGET_OS_IPHONE
void platformPrepareFullscreenTransitions(SDL_Window* window);
void platformHideCursor();
void platformShowCursor();
#endif
#endif

} // namespace mgfx
