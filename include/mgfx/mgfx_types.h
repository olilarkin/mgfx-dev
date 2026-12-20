#pragma once

#include <climits>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <webgpu/webgpu.h>

// Export macro for shared library builds
#if defined(_WIN32)
  #if defined(MGFX_EXPORTS)
    #define MGFX_API __declspec(dllexport)
  #elif defined(MGFX_SHARED)
    #define MGFX_API __declspec(dllimport)
  #else
    #define MGFX_API
  #endif
#else
  #if defined(MGFX_EXPORTS)
    #define MGFX_API __attribute__((visibility("default")))
  #else
    #define MGFX_API
  #endif
#endif

#ifdef MGFX_HAS_IMGUI
struct ImGuiContext;
#endif

#ifdef MGFX_HAS_GRAPHITE
class SkCanvas;
#endif

// Windows + shared mgfx.dll: Dawn is linked statically into both mgfx.dll and the
// consuming exe, and Dawn's wgpu* functions dispatch through a per-module proc
// table. Only mgfx.dll's table gets filled in (Context init), so wgpu* calls made
// from the exe would jump through null pointers. Bind the exe's table to the
// DLL's Dawn implementation during static initialization.
#if defined(_WIN32) && defined(MGFX_DLL) && !defined(MGFX_EXPORTS) &&     defined(MGFX_HAS_GRAPHITE) && !defined(__EMSCRIPTEN__)
#include <dawn/dawn_proc.h>
namespace mgfx {
__declspec(dllimport) const DawnProcTable* getDawnProcs();
namespace detail {
inline const bool dawnProcsBound = (dawnProcSetProcs(getDawnProcs()), true);
} // namespace detail
} // namespace mgfx
#endif

/**
 * @defgroup Core Core Framework
 * @brief Core classes for window management and WebGPU context
 *
 * The Core module provides the fundamental classes for creating windows,
 * managing WebGPU resources, and running the main event loop.
 *
 * Key classes:
 * - mgfx::Context - Manages WebGPU instance, adapter, device and windows
 * - mgfx::Window - Individual window with rendering and event callbacks
 * - mgfx::Config - Configuration options for window creation
 */

namespace mgfx {

using WindowID = uint32_t;

/// Mouse cursor types for UI feedback
enum class CursorType {
    Arrow,          ///< Default pointer
    IBeam,          ///< Text editing cursor
    Hand,           ///< Clickable/link cursor
    Crosshair,      ///< Precision selection
    ResizeH,        ///< Horizontal resize (left-right)
    ResizeV,        ///< Vertical resize (up-down)
    ResizeNESW,     ///< Diagonal resize (northeast-southwest)
    ResizeNWSE,     ///< Diagonal resize (northwest-southeast)
    Move,           ///< Move/drag cursor
    NotAllowed,     ///< Disabled/not allowed
    Hidden          ///< Invisible cursor (for drag operations)
};

/// System color theme (light/dark mode)
enum class SystemTheme {
    Unknown,  ///< Theme cannot be determined
    Light,    ///< Light mode (light background, dark text)
    Dark      ///< Dark mode (dark background, light text)
};

class Window;

// Configuration for creating a window
struct Config {
    const char* title = "MGFX Window";
    int width = 640;
    int height = 480;
    bool resizable = true;
    bool highDPI = true;
    bool transparent = false;  // Enable window transparency (see-through background)
    bool borderless = false;   // No title bar or window decorations
    bool alwaysOnTop = false;  // Window stays above other windows
    bool popup = false;        // Popup window (implies borderless + alwaysOnTop + skip taskbar)
    // Parent window for a popup. With popup = true and a parent, the window is a
    // real popup menu (SDL_CreatePopupWindow): x/y are relative to the parent,
    // in logical units like mouse events, and it closes when it is
    // dismissed (WindowCloseRequested). Required for popups on Wayland, where
    // top-level windows cannot be positioned.
    Window* parent = nullptr;

    // Extended window options
    bool hidden = false;        // Start hidden, call show() to display
    bool minimized = false;     // Start minimized
    bool maximized = false;     // Start maximized
    bool fullscreen = false;    // Start in fullscreen mode
    bool utility = false;       // Utility window (skip taskbar/dock, like tool palette)
    bool notFocusable = false;  // Window cannot receive focus
    bool centered = false;      // Center window on screen
    int x = INT_MIN;            // Initial X position (INT_MIN = let OS decide)
    int y = INT_MIN;            // Initial Y position (INT_MIN = let OS decide)

    // Native view attachment (optional - nullptr creates standalone window)
    // On macOS: NSView* to embed into (SDL creates subview for rendering)
    // On Windows: HWND to attach to
    // On Linux: X11 Window ID cast to void*, with SDL's x11 video driver
    void* nativeView = nullptr;

#ifdef __EMSCRIPTEN__
    // Canvas selector for Emscripten (CSS selector, e.g., "#canvas" or "#my-canvas")
    const char* canvasSelector = "#canvas";
#endif

#ifdef MGFX_HAS_IMGUI
    bool enableImGui = false;

    // ImGui font configuration
    const char* imguiFontPath = nullptr;   // Path to .ttf (nullptr = bundled Roboto-Medium)
    const void* imguiFontData = nullptr;   // Alternative: font data in memory
    int imguiFontDataSize = 0;
    float imguiFontSize = 13.0f;           // Base size in logical pixels
    bool imguiGamepadNavigation = false;   // Navigate ImGui with a game controller (ImGuiConfigFlags_NavEnableGamepad)
#endif
    bool vsync = true;       // Request immediate presentation when false (may tear)
    bool benchmark = false;  // Log presentation throughput after warmup
};

// Forward declarations
class Context;
class Window;
struct Event;

// Callback types
using RenderCallback = std::function<void(WGPURenderPassEncoder)>;
using EventCallback = std::function<void(const Event&)>;
using GlobalEventCallback = std::function<void(const Event&)>;

// Raw WebGPU render callback - provides color target and command encoder
// for creating custom render passes (e.g., with stencil attachment)
using RawWgpuRenderCallback = std::function<void(WGPUTextureView colorTarget, WGPUCommandEncoder encoder)>;

// Post-render callback for screenshot/capture - called after rendering, before present
using PostRenderCallback = std::function<void(WGPUTexture texture, int width, int height)>;

#ifdef MGFX_HAS_IMGUI
using ImGuiCallback = std::function<void()>;
#endif

#ifdef MGFX_HAS_GRAPHITE
using SkiaRenderCallback = std::function<void(SkCanvas*)>;
#endif

// Screenshot region specification
struct ScreenshotRegion {
    int x = 0;
    int y = 0;
    int w = 0;
    int h = 0;
    bool valid = false;  // True if region was specified
};

// Context-level options (apply to all windows, set once at creation)
struct ContextOptions {
    bool pluginMode = false;  // When true, only init VIDEO subsystem + set plugin-safe SDL hints
    // Game controllers (mgfx_gamepad.h): open them and deliver Gamepad*/Joystick*
    // events. Unset: on for standalone apps, off in plugin mode (controller
    // access is process-wide and the host may use them; set true to opt in).
    // Started once the first frame is on screen (in plugin mode, on the first
    // pollEvents()/start()/runFrame()).
    std::optional<bool> enableGamepads;
    // Deliver controller input while no window of the app has the keyboard
    // focus. Always on in plugin mode, where the host owns the focus.
    bool gamepadBackgroundInput = false;
};

// Run loop options for Context::run()
struct RunOptions {
    int maxFrames = 0;              // Exit after N frames (0 = unlimited)
    std::string screenshotPath;     // Output path for screenshot (empty = no screenshot)
    int screenshotFrame = 1;        // Frame to capture (1-indexed)
    int jpegQuality = 90;           // JPEG quality (1-100)
    ScreenshotRegion screenshotRegion;  // Region to capture (optional)

    // Video recording options (requires ffmpeg in PATH)
    std::string videoPath;          // Output video path (.mp4, .webm, etc.) - empty = no video
    int videoFPS = 60;              // Frame rate for video recording
    std::string videoCodec;         // Video codec (e.g., "libx264", "libx265", "libvpx-vp9")
    int videoBitrate = 0;           // Video bitrate in kbps (0 = let ffmpeg decide)
    std::string videoPixelFormat;   // Pixel format (e.g., "yuv420p") - empty = auto
    int videoScale = 1;             // Output scale divisor (2 = half size for Retina)
};

} // namespace mgfx
