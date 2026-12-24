#pragma once

/**
 * @defgroup Optional Optional Modules
 * @brief Optional features that can be enabled via build options
 *
 * Optional modules provide additional functionality that may not be needed
 * for all applications:
 * - **JavaScript scripting** - QuickJS integration (`MGFX_ENABLE_JS=ON`)
 * - **Camera capture** - SDL3 camera support (`MGFX_ENABLE_CAMERA=ON`)
 *
 * @see mgfx::JsContext
 * @see mgfx::Camera
 */

/**
 * @ingroup Optional
 * @file mgfx_js.h
 * @brief QuickJS JavaScript integration for scripting MGFX applications
 *
 * Enable with CMake option: `-DMGFX_ENABLE_JS=ON`
 *
 * Usage:
 * @code
 * // Create graphics context and window
 * auto ctx = mgfx::Context::Create(mgfx::Config{.title = "JS Canvas", .width = 800, .height = 600});
 * if (!ctx) return 1;
 * auto* window = ctx->windows().front();
 *
 * // Create JavaScript context for window
 * auto jsCtx = std::make_unique<mgfx::JsContext>(window);
 * jsCtx->loadModule("scripts/main.js");
 *
 * // In render callback:
 * jsCtx->processTimers();
 * jsCtx->processAnimationFrame(timestamp);
 *
 * // Run
 * ctx->run();
 * @endcode
 */

#ifdef MGFX_HAS_JS

#include "mgfx_types.h"

#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace mgfx {

// Forward declarations
class Context;
class Window;
class Canvas2D;
class ResourceManager;
class JsContext;
class BeatClock;
class WidgetContext;

// Older XCFrameworks support only one active widget binding per process.
#define MGFX_HAS_CONTEXT_LOCAL_WIDGETS 1

// Forward declaration for friend function (must match MGFX_API declaration in mgfx_widget.h)
MGFX_API void registerWidgetBindings(JsContext& js, WidgetContext& ctx);

// Callback types
using JsErrorCallback = std::function<void(const std::string& message, const std::string& stack)>;

/// JavaScript engine type for JsContext. A build has one of them (QuickJS
/// unless MGFX_ENABLE_JS_V8 or MGFX_ENABLE_JS_JSC is set), and that one is
/// the default.
enum class JsEngineType {
    QuickJS,          ///< Lightweight interpreter
    V8,               ///< High-performance JIT engine (requires JSENGINE_V8)
    JavaScriptCore    ///< Apple's JSC engine (requires JSENGINE_JSC, Apple platforms only)
};

// JsContext - Per-window JavaScript execution context
//
// Each JsContext owns a JavaScript context, providing:
// - ES Module loading
// - Script execution
// - Event dispatch
// - Timer management (setTimeout, requestAnimationFrame)
// - Hot reload support
// - Canvas2D API bindings
class MGFX_API JsContext {
public:
    /// Set the default JavaScript engine type for new contexts
    /// Call before creating JsContext instances
    static void setDefaultEngineType(JsEngineType type);

    /// Get the current default engine type. Until it is set, this is the
    /// engine the build has.
    static JsEngineType defaultEngineType();

    /// Create JS context with a single window (uses global default engine type)
    explicit JsContext(Window* window);

    /// Create JS context with a single window and explicit engine type
    JsContext(Window* window, JsEngineType engineType);

    /// Create JS context with access to the full context (uses global default engine type)
    JsContext(Context* context, Window* primaryWindow);

    /// Create JS context with access to the full context and explicit engine type
    JsContext(Context* context, Window* primaryWindow, JsEngineType engineType);

    ~JsContext();

    // Non-copyable, movable
    JsContext(const JsContext&) = delete;
    JsContext& operator=(const JsContext&) = delete;
    JsContext(JsContext&&) noexcept;
    JsContext& operator=(JsContext&&) noexcept;

    // Module loading
    bool loadModule(const std::string& path);
    bool loadModule(const std::filesystem::path& path);
    /// Files read or requested by the most recent module load, including missing imports.
    const std::vector<std::filesystem::path>& moduleFiles() const;

    // Script execution (for inline scripts, REPL, etc.)
    bool executeScript(const std::string& code, const std::string& filename = "<script>");

    // Evaluate a host expression and copy the result before returning to the caller.
    bool evaluateString(const std::string& code, std::string& result);

    // Hot reload - destroys and recreates context, reloads entry module
    void reload();

    // File watching for automatic hot reload
    // When enabled, script changes on disk trigger automatic reload
    void enableFileWatcher(bool enable = true);
    bool fileWatcherEnabled() const;

    // Check for pending reload from file watcher (call from render loop)
    // Returns true if a reload occurred
    bool checkForReload();

    // Event dispatch (called from mgfx event loop)
    void dispatchEvent(const struct Event& event);

    // Animation frame handling (call each frame with timestamp in ms)
    void processAnimationFrame(double timestamp);

    // Offline hosts can supply a clock for setTimeout / setInterval. Set it
    // before loading the module and advance it before dispatching frame events.
    void setVirtualTime(double milliseconds);

    // Timer processing (call each frame)
    void processTimers();

    // Check if there are pending animation frames
    bool hasAnimationFrameCallbacks() const;

    // Set callback for JavaScript errors
    void setErrorCallback(JsErrorCallback callback);

    // Set base path for module resolution (defaults to current directory)
    void setBasePath(const std::filesystem::path& path);

    /// Get the script's mgfx.clock on the UI thread, before starting audio.
    /// Retain it outside the callback. JsContext::reload preserves the clock.
    std::shared_ptr<BeatClock> beatClock();
    /// Share a host-owned clock. Call before loading the script.
    void setBeatClock(std::shared_ptr<BeatClock> clock);
    const std::filesystem::path& basePath() const;

    // Access window and context
    Window* window() const;
    Context* context() const;

    // Set current canvas for rendering (called before processAnimationFrame)
    void setCurrentCanvas(Canvas2D* canvas);
    Canvas2D* currentCanvas() const;

    // Set resource manager for image loading
    void setResourceManager(ResourceManager* resources);
    ResourceManager* resourceManager() const;

    // Execute JavaScript code directly (returns true on success)
    bool run(const std::string& code);

    // Overlay canvas - set the canvas to use for overlay rendering (after post-processing)
    void setOverlayCanvas(Canvas2D* canvas);
    Canvas2D* overlayCanvas() const;

    // Call JavaScript overlay render callback (for use in setOverlayRenderCallback)
    void callOverlayRender();

    // Call JavaScript ImGui render callback (for use in setImGuiCallback)
    void callImGuiRender();

    // Check if WebGPU JS mode is active (canvas.getContext('webgpu') was used)
    // When true, Skia rendering should be skipped as WebGPU handles rendering
    bool isWebGPUModeActive() const;

private:
    // Allow audio bridge bindings to access internal jsContext
    friend void registerAudioBridgeBindings(JsContext& js, class AudioDataBridge& bridge, const char* name);

    // Allow widget bindings to access internal jsContext
    friend void registerWidgetBindings(JsContext& js, class WidgetContext& ctx);

    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace mgfx

#endif // MGFX_HAS_JS
