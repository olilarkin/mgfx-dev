#pragma once

#include <cstdint>
#include <functional>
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

namespace mgfx {

using WindowID = uint32_t;

// Configuration for creating a window
struct Config {
    const char* title = "MGFX Window";
    int width = 640;
    int height = 480;
    bool resizable = true;
    bool highDPI = true;

    // Native view attachment (optional - nullptr creates standalone window)
    void* nativeView = nullptr;     // NSView* on macOS, HWND on Windows
    void* nativeWindow = nullptr;   // NSWindow* on macOS (optional)

#ifdef MGFX_HAS_IMGUI
    bool enableImGui = false;
#endif
};

// Forward declarations
class Context;
class Window;
struct Event;

// Callback types
using RenderCallback = std::function<void(WGPURenderPassEncoder)>;
using EventCallback = std::function<void(const Event&)>;
using GlobalEventCallback = std::function<void(const Event&)>;

#ifdef MGFX_HAS_IMGUI
using ImGuiCallback = std::function<void()>;
#endif

#ifdef MGFX_HAS_GRAPHITE
using SkiaRenderCallback = std::function<void(SkCanvas*)>;
#endif

} // namespace mgfx
