// MGFX JavaScript Support - QuickJS Implementation via CHOC
//
// This file must be compiled exactly once in the project as it includes
// the QuickJS implementation from CHOC.

#include "mgfx_js.h"
#include "mgfx_js_webgpu.h"
#include "mgfx_js_fetch.h"
#include "mgfx_log.h"

#ifdef MGFX_HAS_JS

#include "mgfx_context.h"
#include "mgfx_audio.h"
#include "mgfx_canvas.h"
#include "mgfx_dialogs.h"
#include "mgfx_events.h"
#include "mgfx_fonts.h"
#include "mgfx_gamepad.h"
#include "mgfx_resources.h"
#include "mgfx_textinput.h"
#include "mgfx_shader.h"
#include "mgfx_window.h"
#include "mgfx_widget.h"
#include "mgfx_widget_context.h"
#include "mgfx_controls.h"
#include "mgfx_controls_vector.h"
#include "mgfx_controls_meters.h"
#include "mgfx_controls_svg.h"

#include "include/core/SkBitmap.h"
#include "include/core/SkCanvas.h"
#include "include/core/SkData.h"
#include "include/core/SkFont.h"
#include "include/core/SkImage.h"
#include "include/core/SkPaint.h"
#include "include/core/SkPath.h"
#include "include/core/SkRect.h"
#include "include/core/SkShader.h"
#include "include/core/SkStream.h"
#include "include/core/SkSurface.h"
#include "include/encode/SkJpegEncoder.h"
#include "include/encode/SkPngEncoder.h"

#include <SDL3/SDL.h>

#ifdef MGFX_HAS_SVG
#include "mgfx_svg.h"
#endif

#ifdef MGFX_HAS_CLAY
#include "mgfx_clay.h"
#endif

#ifdef MGFX_HAS_SKPARAGRAPH
#include "mgfx_paragraph.h"
#endif

#ifdef MGFX_HAS_CAMERA
#include "mgfx_camera.h"
#include "mgfx_graphite.h"
#include "include/gpu/graphite/BackendTexture.h"
#include "include/gpu/graphite/Image.h"
#include "include/gpu/graphite/Recorder.h"
#include "include/gpu/graphite/dawn/DawnGraphiteTypes.h"
#include "include/core/SkColorSpace.h"
#endif

#ifdef MGFX_HAS_SFX
#include "mgfx_sfx.h"
#endif

#ifdef MGFX_HAS_GRAPHITE
#include "mgfx_postprocess.h"
#include "mgfx_postprocess_effects.h"
#include "mgfx_framecapture.h"
#include "mgfx_offscreen3d.h"
#ifndef MGFX_HAS_CAMERA
// Need Graphite includes for Offscreen3DTexture if camera is not enabled
#include "mgfx_graphite.h"
#include "include/gpu/graphite/BackendTexture.h"
#include "include/gpu/graphite/Image.h"
#include "include/gpu/graphite/Recorder.h"
#include "include/gpu/graphite/dawn/DawnGraphiteTypes.h"
#include "include/core/SkColorSpace.h"
#endif
#endif

#ifdef MGFX_HAS_IMGUI
#include <imgui.h>
#endif

#ifdef MGFX_HAS_WEBVIEW
#include "mgfx_webview.h"
#endif

// jsengine for JavaScript support (QuickJS-based, replaces CHOC wrapper)
#include <jsengine/jsengine.h>

// CHOC for JSON parsing and file watching
#include <choc/text/choc_JSON.h>
#ifdef MGFX_HAS_FILE_WATCHER
#include <choc/platform/choc_FileWatcher.h>
#endif

#include <algorithm>
#include <atomic>
#include <chrono>
#include <fstream>
#include <iostream>
#include <map>
#include <queue>
#include <set>
#include <sstream>

namespace mgfx {
#ifdef MGFX_HAS_LABSOUND
void registerWebAudioBindings(jsengine::Context&);
#endif

// The engine a context uses unless it is told otherwise: the one this build
// has. (jsengine is built with one engine.)
static constexpr JsEngineType builtInEngineType() {
    switch (jsengine::defaultEngineType()) {
        case jsengine::EngineType::V8: return JsEngineType::V8;
        case jsengine::EngineType::JavaScriptCore: return JsEngineType::JavaScriptCore;
        default: return JsEngineType::QuickJS;
    }
}

static JsEngineType g_defaultEngineType = builtInEngineType();

void JsContext::setDefaultEngineType(JsEngineType type) {
    g_defaultEngineType = type;
}

JsEngineType JsContext::defaultEngineType() {
    return g_defaultEngineType;
}

namespace {

// Helper functions for extracting arguments from jsengine::Value with defaults
template<typename T>
T getArg(std::span<const jsengine::Value> args, size_t index, T defaultValue);

template<>
double getArg(std::span<const jsengine::Value> args, size_t index, double defaultValue) {
    if (index < args.size() && !args[index].isNullOrUndefined())
        return args[index].toNumber();
    return defaultValue;
}

template<>
float getArg(std::span<const jsengine::Value> args, size_t index, float defaultValue) {
    if (index < args.size() && !args[index].isNullOrUndefined())
        return static_cast<float>(args[index].toNumber());
    return defaultValue;
}

template<>
int getArg(std::span<const jsengine::Value> args, size_t index, int defaultValue) {
    if (index < args.size() && !args[index].isNullOrUndefined())
        return args[index].toInt32();
    return defaultValue;
}

template<>
bool getArg(std::span<const jsengine::Value> args, size_t index, bool defaultValue) {
    if (index < args.size() && !args[index].isNullOrUndefined())
        return args[index].toBoolean();
    return defaultValue;
}

template<>
std::string getArg(std::span<const jsengine::Value> args, size_t index, std::string defaultValue) {
    if (index < args.size() && !args[index].isNullOrUndefined())
        return args[index].toString();
    return defaultValue;
}

// Convenience: get argument with const char* default that returns std::string
inline std::string getArgStr(std::span<const jsengine::Value> args, size_t index, const char* defaultValue = "") {
    if (index < args.size() && !args[index].isNullOrUndefined())
        return args[index].toString();
    return defaultValue;
}

// Helper to register a function as a global
template<typename Fn>
void registerFunc(jsengine::Context& ctx, const char* name, Fn&& fn) {
    ctx.setGlobal(name, ctx.function(name, std::forward<Fn>(fn)));
}

// Get native window handle from SDL window
void* getNativeWindowHandle(SDL_Window* sdlWindow)
{
    if (!sdlWindow) return nullptr;

#ifdef __APPLE__
    return SDL_GetPointerProperty(
        SDL_GetWindowProperties(sdlWindow),
        SDL_PROP_WINDOW_COCOA_WINDOW_POINTER,
        nullptr
    );
#elif defined(_WIN32)
    return SDL_GetPointerProperty(
        SDL_GetWindowProperties(sdlWindow),
        SDL_PROP_WINDOW_WIN32_HWND_POINTER,
        nullptr
    );
#elif defined(__linux__)
    // On Linux, dialogs belong to the SDL window
    return sdlWindow;
#else
    return nullptr;
#endif
}

// Get current time in milliseconds
double getCurrentTimeMs()
{
    static auto startTime = std::chrono::steady_clock::now();
    auto now = std::chrono::steady_clock::now();
    return std::chrono::duration<double, std::milli>(now - startTime).count();
}

// Read file contents
std::optional<std::string> readFile(const std::filesystem::path& path)
{
    std::ifstream file(path);
    if (! file.is_open())
        return std::nullopt;

    std::stringstream buffer;
    buffer << file.rdbuf();
    return buffer.str();
}

} // anonymous namespace

// Timer entry for setTimeout/setInterval
struct Timer {
    int id;
    double fireTime;
    std::string callback;
    double interval;  // 0 for setTimeout, >0 for setInterval
    bool cancelled = false;
};

// Animation frame callback entry
struct AnimationFrameCallback {
    int id;
    std::string callback;
    bool cancelled = false;
};

// Implementation
struct JsContext::Impl {
    Context* context = nullptr;  // For multi-window support
    WindowRef window;
    Canvas2D* currentCanvas = nullptr;
    Canvas2D* overlayCanvas = nullptr;  // For overlay rendering (after post-processing)
    // Declared before the engine so that finalizers can still release surfaces.
    static constexpr int64_t maxCanvasPixels = 64 * 1024 * 1024;
    struct Surface {
        sk_sp<SkSurface> surface;
        std::unique_ptr<Canvas2D> context;
    };
    std::unordered_map<void*, std::unique_ptr<Surface>> surfaces;
    jsengine::ClassID surfaceClass = jsengine::InvalidClassID;
    std::unique_ptr<jsengine::Engine> jsEngine;
    std::unique_ptr<jsengine::Context> jsContext;
    JsErrorCallback errorCallback;
    std::filesystem::path basePath_;
    std::string entryModulePath_;

    // Mutex for thread-safe JS access (JS context is not thread-safe)
    std::recursive_mutex jsMutex;

    // Timer state
    std::vector<Timer> timers;
    int nextTimerId = 1;

    // Animation frame state
    std::vector<AnimationFrameCallback> animationFrameCallbacks;
    int nextAnimationFrameId = 1;

    // Event listeners (type -> list of callback function names)
    std::map<std::string, std::vector<std::string>> eventListeners;

    // Class IDs for native objects with private data
    jsengine::ClassID path2dClass = jsengine::InvalidClassID;
    jsengine::ClassID gradientClass = jsengine::InvalidClassID;
    jsengine::ClassID imageClass = jsengine::InvalidClassID;
    jsengine::ClassID patternClass = jsengine::InvalidClassID;
    jsengine::ClassID shaderClass = jsengine::InvalidClassID;
    jsengine::ClassID rawShaderClass = jsengine::InvalidClassID;  // For camera/image shaders as children
    jsengine::ClassID popupMenuClass = jsengine::InvalidClassID;
#ifdef MGFX_HAS_SVG
    jsengine::ClassID svgClass = jsengine::InvalidClassID;
#endif
#ifdef MGFX_HAS_SKPARAGRAPH
    jsengine::ClassID paragraphBuilderClass = jsengine::InvalidClassID;
    jsengine::ClassID paragraphClass = jsengine::InvalidClassID;
#endif
    jsengine::ClassID textInputClass = jsengine::InvalidClassID;
#ifdef MGFX_HAS_CAMERA
    jsengine::ClassID cameraClass = jsengine::InvalidClassID;
#endif
#ifdef MGFX_HAS_SFX
    jsengine::ClassID soundClass = jsengine::InvalidClassID;
#endif
    jsengine::ClassID frameCaptureClass = jsengine::InvalidClassID;
    jsengine::ClassID offscreen3DClass = jsengine::InvalidClassID;

    // Gradient info (stored as private data on JS objects)
    struct GradientInfo {
        bool isLinear;
        float x0, y0, x1, y1, r0, r1;
        std::vector<std::pair<float, std::string>> stops;
    };

    // RuntimeShader storage (id -> shader and uniforms)
    struct ShaderInfo {
        RuntimeShader shader;
        UniformData uniforms;
        std::unordered_map<std::string, sk_sp<SkShader>> childShaders;
        std::string lastError;
    };
    std::string lastShaderError;

    // Raw SkShader wrapper (stored as private data on JS objects)
    // Used for camera/image shaders as children of RuntimeShaders
    struct RawShaderInfo {
        sk_sp<SkShader> shader;
    };


    // Image storage (id -> image info)
    struct ImageInfo {
        sk_sp<SkImage> image;
        std::string path;
        int width = 0;
        int height = 0;
        bool complete = false;
    };

    // Pattern info (stored as private data on JS objects)
    struct PatternInfo {
        ImageInfo* image = nullptr;  // Reference to image (not owned)
        std::string repeat;
    };

    // Resource manager for image loading
    ResourceManager* resourceManager = nullptr;

    // ParagraphBuilder and Paragraph now use private data on JS objects (no maps needed)

#ifdef MGFX_HAS_CLAY
    // Clay UI state
    std::unique_ptr<ClayContext> clayContext;
    std::unique_ptr<ClayRenderer> clayRenderer;
#endif


#ifdef MGFX_HAS_SFX
    // Sound effects engine
    std::unique_ptr<SfxEngine> sfxEngine;
#endif

#ifdef MGFX_HAS_GRAPHITE
    // Post-processing pipeline
    std::unique_ptr<PostProcessPipeline> postProcessPipeline;

    // Frame capture info (stored as private data on JS objects)
    struct FrameCaptureInfo {
        std::unique_ptr<FrameCapture> capture;
        std::string pendingBase64Type;  // For async data URL requests
        int pendingBase64Quality = 92;
        bool dataUrlReady = false;
        std::string dataUrlResult;
    };

    // Offscreen 3D texture info (stored as private data on JS objects)
    // Enables rendering WebGPU 3D content and drawing it to Canvas 2D
    struct Offscreen3DInfo {
        std::unique_ptr<Offscreen3DTexture> texture;
        sk_sp<SkImage> currentImage;  // Cached SkImage from makeImage()
    };
#endif

    // WebGPU object registry (for WebGPU JS bindings)
    WebGPURegistry webgpuRegistry;

    // File watcher for hot reload (macOS only - requires FSEvents)
#ifdef MGFX_HAS_FILE_WATCHER
    std::unique_ptr<choc::file::Watcher> fileWatcher;
    std::atomic<bool> needsReload{false};
#endif

    Impl(Window* win, JsEngineType type = JsEngineType::QuickJS) : window(win), requestedEngineType(type)
    {
        basePath_ = std::filesystem::current_path();
        initContext();
    }

    Impl(Context* ctx, Window* win, JsEngineType type = JsEngineType::QuickJS) : context(ctx), window(win), requestedEngineType(type)
    {
        basePath_ = std::filesystem::current_path();
        initContext();
    }

    ~Impl() {
        // Secondary render/event callbacks capture this script instance. Retire
        // their windows before reload or destruction can leave stale callbacks.
        for (auto& entry : jsWindows) {
            if (auto* child = entry.second.get()) child->close();
        }
    }

    // Per-instance engine type (avoids reading the process-global default)
    JsEngineType requestedEngineType = builtInEngineType();

    void initContext()
    {
        // Create engine based on per-instance engine type (set at construction)
        jsengine::EngineType engineType = jsengine::defaultEngineType();
        if (requestedEngineType == JsEngineType::V8) {
#ifdef JSENGINE_V8
            engineType = jsengine::EngineType::V8;
#else
            log::warn("V8 engine requested but not available (JSENGINE_V8 not defined). Using default.");
#endif
        } else if (requestedEngineType == JsEngineType::JavaScriptCore) {
#ifdef JSENGINE_JSC
            engineType = jsengine::EngineType::JavaScriptCore;
#else
            log::warn("JavaScriptCore engine requested but not available (JSENGINE_JSC not defined). Using default.");
#endif
        } else if (requestedEngineType == JsEngineType::QuickJS) {
#ifdef JSENGINE_QUICKJS
            engineType = jsengine::EngineType::QuickJS;
#else
            log::warn("QuickJS engine requested but not available (JSENGINE_QUICKJS not defined). Using default.");
#endif
        }
        jsEngine = jsengine::createEngine(engineType);
        jsContext = jsEngine->createContext();

        // An error in an async function that nothing awaits rejects a promise
        // and is not an exception: without this it goes unreported
        jsContext->setUnhandledRejectionHandler([this](const std::string& message) {
            reportError("Uncaught (in promise) " + message);
        });

        // Register native classes with finalizers for automatic cleanup
        path2dClass = jsContext->registerClass("Path2D", [](void* data) {
            delete static_cast<Path2D*>(data);
        });
        gradientClass = jsContext->registerClass("Gradient", [](void* data) {
            delete static_cast<GradientInfo*>(data);
        });
        surfaceClass = jsContext->registerClass("CanvasSurface", [this](void* data) {
            surfaces.erase(data);
        });
        imageClass = jsContext->registerClass("Image", [](void* data) {
            delete static_cast<ImageInfo*>(data);
        });
        patternClass = jsContext->registerClass("Pattern", [](void* data) {
            delete static_cast<PatternInfo*>(data);
        });
        shaderClass = jsContext->registerClass("Shader", [](void* data) {
            delete static_cast<ShaderInfo*>(data);
        });
        rawShaderClass = jsContext->registerClass("RawShader", [](void* data) {
            delete static_cast<RawShaderInfo*>(data);
        });
        popupMenuClass = jsContext->registerClass("PopupMenu", [](void* data) {
            delete static_cast<dialogs::PopupMenu*>(data);
        });
#ifdef MGFX_HAS_SVG
        svgClass = jsContext->registerClass("SVGDocument", [](void* data) {
            delete static_cast<SVGDocument*>(data);
        });
#endif
#ifdef MGFX_HAS_SKPARAGRAPH
        paragraphBuilderClass = jsContext->registerClass("ParagraphBuilder", [](void* data) {
            delete static_cast<ParagraphBuilder*>(data);
        });
        paragraphClass = jsContext->registerClass("Paragraph", [](void* data) {
            delete static_cast<Paragraph*>(data);
        });
#endif
        textInputClass = jsContext->registerClass("TextInput", [](void* data) {
            delete static_cast<TextInput*>(data);
        });
#ifdef MGFX_HAS_CAMERA
        cameraClass = jsContext->registerClass("Camera", [](void* data) {
            delete static_cast<CameraInfo*>(data);
        });
#endif
#ifdef MGFX_HAS_SFX
        soundClass = jsContext->registerClass("SoundEffect", [](void* data) {
            delete static_cast<SoundEffect*>(data);
        });
#endif
        frameCaptureClass = jsContext->registerClass("FrameCapture", [](void* data) {
            delete static_cast<FrameCaptureInfo*>(data);
        });
        offscreen3DClass = jsContext->registerClass("Offscreen3D", [](void* data) {
            delete static_cast<Offscreen3DInfo*>(data);
        });

        registerBindings();
        setupFontEnumerationBindings();
        setupTextInputBindings();
        injectPreamble();

        // WebGPU bindings (after main preamble so canvas object exists)
        // Pass pointer to resourceManager so it can be accessed when JS runs
        registerWebGPUBindings(*jsContext, window, webgpuRegistry, &resourceManager);
        injectWebGPUPreamble(*jsContext);
        registerFetchBindings(*jsContext, &resourceManager, &basePath_);
#ifdef MGFX_HAS_LABSOUND
        registerWebAudioBindings(*jsContext);
#endif
    }

    void registerBindings()
    {
        auto& ctx = *jsContext;

        // Console
        registerFunc(ctx, "_console_log", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            for (size_t i = 0; i < args.size(); ++i) {
                if (i > 0) std::cout << " ";
                if (!args[i].isNullOrUndefined())
                    std::cout << args[i].toString();
            }
            std::cout << std::endl;
            return c.undefined();
        });

        registerFunc(ctx, "_console_warn", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            std::cerr << "[WARN] ";
            for (size_t i = 0; i < args.size(); ++i) {
                if (i > 0) std::cerr << " ";
                if (!args[i].isNullOrUndefined())
                    std::cerr << args[i].toString();
            }
            std::cerr << std::endl;
            return c.undefined();
        });

        registerFunc(ctx, "_console_error", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            std::cerr << "[ERROR] ";
            for (size_t i = 0; i < args.size(); ++i) {
                if (i > 0) std::cerr << " ";
                if (!args[i].isNullOrUndefined())
                    std::cerr << args[i].toString();
            }
            std::cerr << std::endl;
            return c.undefined();
        });

        // The clock behind performance.now(), where the engine has none of
        // its own. The same clock times the timers and stamps the gamepads.
        registerFunc(ctx, "_performance_now", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
            return c.number(getCurrentTimeMs());
        });

        // Timers - store callback as string to call later
        registerFunc(ctx, "_setTimeout", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto callbackName = getArgStr(args, 0);
            auto delay = getArg<double>(args, 1, 0.0);

            Timer timer;
            timer.id = nextTimerId++;
            timer.fireTime = getCurrentTimeMs() + delay;
            timer.callback = callbackName;
            timer.interval = 0;
            timers.push_back(timer);

            return c.number(timer.id);
        });

        registerFunc(ctx, "_setInterval", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto callbackName = getArgStr(args, 0);
            auto delay = getArg<double>(args, 1, 0.0);

            Timer timer;
            timer.id = nextTimerId++;
            timer.fireTime = getCurrentTimeMs() + delay;
            timer.callback = callbackName;
            timer.interval = delay;
            timers.push_back(timer);

            return c.number(timer.id);
        });

        registerFunc(ctx, "_clearTimeout", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto id = getArg<int>(args, 0, 0);
            for (auto& t : timers) {
                if (t.id == id)
                    t.cancelled = true;
            }
            return c.undefined();
        });

        registerFunc(ctx, "_clearInterval", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto id = getArg<int>(args, 0, 0);
            for (auto& t : timers) {
                if (t.id == id)
                    t.cancelled = true;
            }
            return c.undefined();
        });

        registerFunc(ctx, "_requestAnimationFrame", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto callbackName = getArgStr(args, 0);

            AnimationFrameCallback cb;
            cb.id = nextAnimationFrameId++;
            cb.callback = callbackName;
            animationFrameCallbacks.push_back(cb);

            return c.number(cb.id);
        });

        registerFunc(ctx, "_cancelAnimationFrame", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto id = getArg<int>(args, 0, 0);
            for (auto& cb : animationFrameCallbacks) {
                if (cb.id == id)
                    cb.cancelled = true;
            }
            return c.undefined();
        });

        // Window invalidation (on-demand rendering)
        registerFunc(ctx, "_invalidate", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
            if (window) {
                window->invalidate();
            }
            return c.undefined();
        });

        // Event listeners
        registerFunc(ctx, "_addEventListener", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto eventType = getArgStr(args, 0);
            auto callbackName = getArgStr(args, 1);
            if (!eventType.empty() && !callbackName.empty()) {
                eventListeners[eventType].push_back(callbackName);
            }
            return c.undefined();
        });

        registerFunc(ctx, "_removeEventListener", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto eventType = getArgStr(args, 0);
            auto callbackName = getArgStr(args, 1);
            if (eventListeners.count(eventType)) {
                auto& listeners = eventListeners[eventType];
                listeners.erase(
                    std::remove(listeners.begin(), listeners.end(), callbackName),
                    listeners.end());
            }
            return c.undefined();
        });

        // Canvas2D bindings
        registerCanvasBindings();

        // Window bindings
        registerWindowBindings();

        // Multi-window bindings (requires context)
        registerMultiWindowBindings();

        // Path2D bindings
        registerPath2DBindings();

        // Gradient bindings
        registerGradientBindings();

        // RuntimeShader bindings
        registerShaderBindings();

        // Popup menu bindings
        registerPopupMenuBindings();

        // Game controller bindings
        registerGamepadBindings();

#ifdef MGFX_HAS_SVG
        // SVG bindings
        registerSVGBindings();
#endif

        // Image bindings
        registerImageBindings();

#ifdef MGFX_HAS_SKPARAGRAPH
        // Paragraph bindings
        registerParagraphBindings();
#endif

#ifdef MGFX_HAS_CLAY
        // Clay UI bindings
        registerClayBindings();
#endif

#ifdef MGFX_HAS_CAMERA
        // Camera bindings
        registerCameraBindings();
#endif

#ifdef MGFX_HAS_SFX
        // Sound effects bindings
        registerSfxBindings();
#endif

#ifdef MGFX_HAS_GRAPHITE
        // Post-processing bindings
        registerPostProcessBindings();

        // Overlay canvas bindings (renders after post-processing)
        registerOverlayCanvasBindings();

        // Frame capture bindings
        registerFrameCaptureBindings();

        // Offscreen 3D texture bindings (WebGPU 3D -> Canvas 2D)
        registerOffscreen3DBindings();
#endif

#ifdef MGFX_HAS_IMGUI
        // ImGui bindings for JavaScript
        registerImGuiBindings();
#endif

#ifdef MGFX_HAS_WEBVIEW
        // WebView bindings
        registerWebViewBindings();
#endif
    }

    void registerCanvasBindings()
    {
        auto& ctx = *jsContext;

        // State
        registerFunc(ctx, "_canvas_save", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
            if (currentCanvas) currentCanvas->save();
            return c.undefined();
        });

        registerFunc(ctx, "_canvas_restore", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
            if (currentCanvas) currentCanvas->restore();
            return c.undefined();
        });

        // Transform
        registerFunc(ctx, "_canvas_scale", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (currentCanvas) {
                currentCanvas->scale(getArg<float>(args, 0, 1.0f), getArg<float>(args, 1, 1.0f));
            }
            return c.undefined();
        });

        registerFunc(ctx, "_canvas_rotate", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (currentCanvas) {
                currentCanvas->rotate(getArg<float>(args, 0, 0.0f));
            }
            return c.undefined();
        });

        registerFunc(ctx, "_canvas_translate", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (currentCanvas) {
                currentCanvas->translate(getArg<float>(args, 0, 0.0f), getArg<float>(args, 1, 0.0f));
            }
            return c.undefined();
        });

        registerFunc(ctx, "_canvas_transform", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (currentCanvas) {
                currentCanvas->transform(
                    getArg<float>(args, 0, 1.0f), getArg<float>(args, 1, 0.0f),
                    getArg<float>(args, 2, 0.0f), getArg<float>(args, 3, 1.0f),
                    getArg<float>(args, 4, 0.0f), getArg<float>(args, 5, 0.0f));
            }
            return c.undefined();
        });

        registerFunc(ctx, "_canvas_setTransform", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (currentCanvas) {
                currentCanvas->setTransform(
                    getArg<float>(args, 0, 1.0f), getArg<float>(args, 1, 0.0f),
                    getArg<float>(args, 2, 0.0f), getArg<float>(args, 3, 1.0f),
                    getArg<float>(args, 4, 0.0f), getArg<float>(args, 5, 0.0f));
            }
            return c.undefined();
        });

        registerFunc(ctx, "_canvas_getTransform", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
            if (!currentCanvas) return c.undefined();
            const auto m = currentCanvas->getTransform();
            auto result = c.object();
            result.setProperty("a", c.number(m.a));
            result.setProperty("b", c.number(m.b));
            result.setProperty("c", c.number(m.c));
            result.setProperty("d", c.number(m.d));
            result.setProperty("e", c.number(m.e));
            result.setProperty("f", c.number(m.f));
            return result;
        });

        registerFunc(ctx, "_canvas_resetTransform", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
            if (currentCanvas) currentCanvas->resetTransform();
            return c.undefined();
        });

        // Drawing rectangles
        registerFunc(ctx, "_canvas_clearRect", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (currentCanvas) {
                currentCanvas->clearRect(
                    getArg<float>(args, 0, 0.0f), getArg<float>(args, 1, 0.0f),
                    getArg<float>(args, 2, 0.0f), getArg<float>(args, 3, 0.0f));
            }
            return c.undefined();
        });

        registerFunc(ctx, "_canvas_fillRect", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (currentCanvas) {
                currentCanvas->fillRect(
                    getArg<float>(args, 0, 0.0f), getArg<float>(args, 1, 0.0f),
                    getArg<float>(args, 2, 0.0f), getArg<float>(args, 3, 0.0f));
            }
            return c.undefined();
        });

        registerFunc(ctx, "_canvas_strokeRect", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (currentCanvas) {
                currentCanvas->strokeRect(
                    getArg<float>(args, 0, 0.0f), getArg<float>(args, 1, 0.0f),
                    getArg<float>(args, 2, 0.0f), getArg<float>(args, 3, 0.0f));
            }
            return c.undefined();
        });

        // Path operations
        registerFunc(ctx, "_canvas_beginPath", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
            if (currentCanvas) currentCanvas->beginPath();
            return c.undefined();
        });

        registerFunc(ctx, "_canvas_closePath", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
            if (currentCanvas) currentCanvas->closePath();
            return c.undefined();
        });

        registerFunc(ctx, "_canvas_moveTo", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (currentCanvas) {
                currentCanvas->moveTo(getArg<float>(args, 0, 0.0f), getArg<float>(args, 1, 0.0f));
            }
            return c.undefined();
        });

        registerFunc(ctx, "_canvas_lineTo", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (currentCanvas) {
                currentCanvas->lineTo(getArg<float>(args, 0, 0.0f), getArg<float>(args, 1, 0.0f));
            }
            return c.undefined();
        });

        registerFunc(ctx, "_canvas_arc", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (currentCanvas) {
                currentCanvas->arc(
                    getArg<float>(args, 0, 0.0f), getArg<float>(args, 1, 0.0f),
                    getArg<float>(args, 2, 0.0f),
                    getArg<float>(args, 3, 0.0f), getArg<float>(args, 4, 0.0f),
                    getArg<bool>(args, 5, false));
            }
            return c.undefined();
        });

        registerFunc(ctx, "_canvas_arcTo", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (currentCanvas) {
                currentCanvas->arcTo(
                    getArg<float>(args, 0, 0.0f), getArg<float>(args, 1, 0.0f),
                    getArg<float>(args, 2, 0.0f), getArg<float>(args, 3, 0.0f),
                    getArg<float>(args, 4, 0.0f));
            }
            return c.undefined();
        });

        registerFunc(ctx, "_canvas_bezierCurveTo", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (currentCanvas) {
                currentCanvas->bezierCurveTo(
                    getArg<float>(args, 0, 0.0f), getArg<float>(args, 1, 0.0f),
                    getArg<float>(args, 2, 0.0f), getArg<float>(args, 3, 0.0f),
                    getArg<float>(args, 4, 0.0f), getArg<float>(args, 5, 0.0f));
            }
            return c.undefined();
        });

        registerFunc(ctx, "_canvas_quadraticCurveTo", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (currentCanvas) {
                currentCanvas->quadraticCurveTo(
                    getArg<float>(args, 0, 0.0f), getArg<float>(args, 1, 0.0f),
                    getArg<float>(args, 2, 0.0f), getArg<float>(args, 3, 0.0f));
            }
            return c.undefined();
        });

        registerFunc(ctx, "_canvas_rect", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (currentCanvas) {
                currentCanvas->rect(
                    getArg<float>(args, 0, 0.0f), getArg<float>(args, 1, 0.0f),
                    getArg<float>(args, 2, 0.0f), getArg<float>(args, 3, 0.0f));
            }
            return c.undefined();
        });

        registerFunc(ctx, "_canvas_roundRect", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (currentCanvas) {
                currentCanvas->roundRect(
                    getArg<float>(args, 0, 0.0f), getArg<float>(args, 1, 0.0f),
                    getArg<float>(args, 2, 0.0f), getArg<float>(args, 3, 0.0f),
                    getArg<float>(args, 4, 0.0f));
            }
            return c.undefined();
        });

        registerFunc(ctx, "_canvas_ellipse", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (currentCanvas) {
                currentCanvas->ellipse(
                    getArg<float>(args, 0, 0.0f), getArg<float>(args, 1, 0.0f),
                    getArg<float>(args, 2, 0.0f), getArg<float>(args, 3, 0.0f),
                    getArg<float>(args, 4, 0.0f),
                    getArg<float>(args, 5, 0.0f), getArg<float>(args, 6, 0.0f),
                    getArg<bool>(args, 7, false));
            }
            return c.undefined();
        });

        // Fill and stroke
        registerFunc(ctx, "_canvas_fill", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (currentCanvas) {
                if (auto* path = args.empty() ? nullptr : args[0].getPrivateData<Path2D>()) {
                    currentCanvas->fill(*path);
                } else {
                    currentCanvas->fill();
                }
            }
            return c.undefined();
        });

        registerFunc(ctx, "_canvas_stroke", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (currentCanvas) {
                if (auto* path = args.empty() ? nullptr : args[0].getPrivateData<Path2D>()) {
                    currentCanvas->stroke(*path);
                } else {
                    currentCanvas->stroke();
                }
            }
            return c.undefined();
        });

        registerFunc(ctx, "_canvas_clip", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (currentCanvas) {
                if (auto* path = args.empty() ? nullptr : args[0].getPrivateData<Path2D>()) {
                    currentCanvas->clip(*path);
                } else {
                    currentCanvas->clip();
                }
            }
            return c.undefined();
        });

        // Text
        registerFunc(ctx, "_canvas_fillText", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (currentCanvas) {
                auto text = getArgStr(args, 0);
                currentCanvas->fillText(
                    text.c_str(),
                    getArg<float>(args, 1, 0.0f), getArg<float>(args, 2, 0.0f));
            }
            return c.undefined();
        });

        registerFunc(ctx, "_canvas_strokeText", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (currentCanvas) {
                auto text = getArgStr(args, 0);
                currentCanvas->strokeText(
                    text.c_str(),
                    getArg<float>(args, 1, 0.0f), getArg<float>(args, 2, 0.0f));
            }
            return c.undefined();
        });

        registerFunc(ctx, "_canvas_measureText", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (currentCanvas) {
                auto text = getArgStr(args, 0);
                auto metrics = currentCanvas->measureText(text.c_str());
                auto result = c.object();
                result.setProperty("width", c.number(metrics.width));
                return result;
            }
            return c.undefined();
        });

        // Style setters
        registerFunc(ctx, "_canvas_setFillStyle", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (currentCanvas) {
                auto styleType = getArgStr(args, 0, "color");
                if (styleType == "color") {
                    auto color = getArgStr(args, 1, "#000000");
                    currentCanvas->setFillStyle(color.c_str());
                } else if (styleType == "gradient") {
                    if (auto* g = args.size() > 1 ? args[1].getPrivateData<GradientInfo>() : nullptr) {
                        CanvasGradient grad = g->isLinear
                            ? currentCanvas->createLinearGradient(g->x0, g->y0, g->x1, g->y1)
                            : currentCanvas->createRadialGradient(g->x0, g->y0, g->r0, g->x1, g->y1, g->r1);
                        for (auto& stop : g->stops) {
                            grad.addColorStop(stop.first, stop.second.c_str());
                        }
                        currentCanvas->setFillStyle(grad);
                    }
                }
            }
            return c.undefined();
        });

        registerFunc(ctx, "_canvas_setStrokeStyle", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (currentCanvas) {
                auto styleType = getArgStr(args, 0, "color");
                if (styleType == "color") {
                    auto color = getArgStr(args, 1, "#000000");
                    currentCanvas->setStrokeStyle(color.c_str());
                } else if (styleType == "gradient") {
                    if (auto* g = args.size() > 1 ? args[1].getPrivateData<GradientInfo>() : nullptr) {
                        CanvasGradient grad = g->isLinear
                            ? currentCanvas->createLinearGradient(g->x0, g->y0, g->x1, g->y1)
                            : currentCanvas->createRadialGradient(g->x0, g->y0, g->r0, g->x1, g->y1, g->r1);
                        for (auto& stop : g->stops) {
                            grad.addColorStop(stop.first, stop.second.c_str());
                        }
                        currentCanvas->setStrokeStyle(grad);
                    }
                }
            }
            return c.undefined();
        });

        // Fill/stroke current path with a shader
        registerFunc(ctx, "_canvas_fillWithShader", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto* info = args.empty() ? nullptr : args[0].getPrivateData<ShaderInfo>();
            auto* path = args.size() > 1 ? args[1].getPrivateData<Path2D>() : nullptr;

            if (currentCanvas && info && info->shader.isValid() && path) {
                auto skShader = info->shader.makeShader(info->uniforms);
                if (skShader) {
                    SkPaint paint;
                    paint.setShader(skShader);
                    paint.setAntiAlias(true);
                    currentCanvas->skCanvas()->drawPath(*path->skPath(), paint);
                }
            }
            return c.undefined();
        });

        registerFunc(ctx, "_canvas_strokeWithShader", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto* info = args.empty() ? nullptr : args[0].getPrivateData<ShaderInfo>();
            auto* path = args.size() > 1 ? args[1].getPrivateData<Path2D>() : nullptr;
            float lineWidth = getArg<float>(args, 2, 1.0f);

            if (currentCanvas && info && info->shader.isValid() && path) {
                auto skShader = info->shader.makeShader(info->uniforms);
                if (skShader) {
                    SkPaint paint;
                    paint.setShader(skShader);
                    paint.setStyle(SkPaint::kStroke_Style);
                    paint.setStrokeWidth(lineWidth);
                    paint.setAntiAlias(true);
                    currentCanvas->skCanvas()->drawPath(*path->skPath(), paint);
                }
            }
            return c.undefined();
        });

        // Fill rect with shader (convenience method)
        registerFunc(ctx, "_canvas_fillRectWithShader", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto* info = args.empty() ? nullptr : args[0].getPrivateData<ShaderInfo>();
            float x = getArg<float>(args, 1, 0.0f);
            float y = getArg<float>(args, 2, 0.0f);
            float width = getArg<float>(args, 3, 0.0f);
            float height = getArg<float>(args, 4, 0.0f);

            if (currentCanvas && info && info->shader.isValid()) {
                auto skShader = info->shader.makeShader(info->uniforms);
                if (skShader) {
                    SkPaint paint;
                    paint.setShader(skShader);
                    currentCanvas->skCanvas()->drawRect(
                        SkRect::MakeXYWH(x, y, width, height), paint);
                }
            }
            return c.undefined();
        });

        registerFunc(ctx, "_canvas_setLineWidth", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (currentCanvas) {
                currentCanvas->setLineWidth(getArg<float>(args, 0, 1.0f));
            }
            return c.undefined();
        });

        registerFunc(ctx, "_canvas_setLineCap", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (currentCanvas) {
                auto cap = getArgStr(args, 0, "butt");
                LineCap lineCap = LineCap::Butt;
                if (cap == "round") lineCap = LineCap::Round;
                else if (cap == "square") lineCap = LineCap::Square;
                currentCanvas->setLineCap(lineCap);
            }
            return c.undefined();
        });

        registerFunc(ctx, "_canvas_setLineJoin", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (currentCanvas) {
                auto join = getArgStr(args, 0, "miter");
                LineJoin lineJoin = LineJoin::Miter;
                if (join == "round") lineJoin = LineJoin::Round;
                else if (join == "bevel") lineJoin = LineJoin::Bevel;
                currentCanvas->setLineJoin(lineJoin);
            }
            return c.undefined();
        });

        registerFunc(ctx, "_canvas_setMiterLimit", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (currentCanvas) {
                currentCanvas->setMiterLimit(getArg<float>(args, 0, 10.0f));
            }
            return c.undefined();
        });

        registerFunc(ctx, "_canvas_setLineDash", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (currentCanvas) {
                std::vector<float> dashes;
                if (!args.empty() && args[0].isArray()) {
                    auto arr = args[0];
                    uint32_t len = arr.length();
                    for (uint32_t i = 0; i < len; ++i) {
                        dashes.push_back(static_cast<float>(arr.getProperty(i).toNumber()));
                    }
                }
                currentCanvas->setLineDash(dashes);
            }
            return c.undefined();
        });

        registerFunc(ctx, "_canvas_setLineDashOffset", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (currentCanvas) {
                currentCanvas->setLineDashOffset(getArg<float>(args, 0, 0.0f));
            }
            return c.undefined();
        });

        registerFunc(ctx, "_canvas_setFont", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (currentCanvas) {
                auto font = getArgStr(args, 0, "10px sans-serif");
                currentCanvas->setFont(font.c_str());
            }
            return c.undefined();
        });

        registerFunc(ctx, "_canvas_setTextAlign", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (currentCanvas) {
                auto align = getArgStr(args, 0, "start");
                TextAlign textAlign = TextAlign::Start;
                if (align == "left") textAlign = TextAlign::Left;
                else if (align == "right") textAlign = TextAlign::Right;
                else if (align == "center") textAlign = TextAlign::Center;
                else if (align == "end") textAlign = TextAlign::End;
                currentCanvas->setTextAlign(textAlign);
            }
            return c.undefined();
        });

        registerFunc(ctx, "_canvas_setTextBaseline", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (currentCanvas) {
                auto baseline = getArgStr(args, 0, "alphabetic");
                TextBaseline textBaseline = TextBaseline::Alphabetic;
                if (baseline == "top") textBaseline = TextBaseline::Top;
                else if (baseline == "hanging") textBaseline = TextBaseline::Hanging;
                else if (baseline == "middle") textBaseline = TextBaseline::Middle;
                else if (baseline == "ideographic") textBaseline = TextBaseline::Ideographic;
                else if (baseline == "bottom") textBaseline = TextBaseline::Bottom;
                currentCanvas->setTextBaseline(textBaseline);
            }
            return c.undefined();
        });

        registerFunc(ctx, "_canvas_setGlobalAlpha", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (currentCanvas) {
                currentCanvas->setGlobalAlpha(getArg<float>(args, 0, 1.0f));
            }
            return c.undefined();
        });

        registerFunc(ctx, "_canvas_setGlobalCompositeOperation", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (currentCanvas) {
                auto op = getArgStr(args, 0, "source-over");
                CompositeOperation compOp = CompositeOperation::SourceOver;
                if (op == "source-in") compOp = CompositeOperation::SourceIn;
                else if (op == "source-out") compOp = CompositeOperation::SourceOut;
                else if (op == "source-atop") compOp = CompositeOperation::SourceAtop;
                else if (op == "destination-over") compOp = CompositeOperation::DestinationOver;
                else if (op == "destination-in") compOp = CompositeOperation::DestinationIn;
                else if (op == "destination-out") compOp = CompositeOperation::DestinationOut;
                else if (op == "destination-atop") compOp = CompositeOperation::DestinationAtop;
                else if (op == "lighter") compOp = CompositeOperation::Lighter;
                else if (op == "copy") compOp = CompositeOperation::Copy;
                else if (op == "xor") compOp = CompositeOperation::Xor;
                else if (op == "multiply") compOp = CompositeOperation::Multiply;
                else if (op == "screen") compOp = CompositeOperation::Screen;
                else if (op == "overlay") compOp = CompositeOperation::Overlay;
                else if (op == "darken") compOp = CompositeOperation::Darken;
                else if (op == "lighten") compOp = CompositeOperation::Lighten;
                else if (op == "color-dodge") compOp = CompositeOperation::ColorDodge;
                else if (op == "color-burn") compOp = CompositeOperation::ColorBurn;
                else if (op == "hard-light") compOp = CompositeOperation::HardLight;
                else if (op == "soft-light") compOp = CompositeOperation::SoftLight;
                else if (op == "difference") compOp = CompositeOperation::Difference;
                else if (op == "exclusion") compOp = CompositeOperation::Exclusion;
                else if (op == "hue") compOp = CompositeOperation::Hue;
                else if (op == "saturation") compOp = CompositeOperation::Saturation;
                else if (op == "color") compOp = CompositeOperation::Color;
                else if (op == "luminosity") compOp = CompositeOperation::Luminosity;
                currentCanvas->setGlobalCompositeOperation(compOp);
            }
            return c.undefined();
        });

        registerFunc(ctx, "_canvas_setShadowColor", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (currentCanvas) {
                auto color = getArgStr(args, 0, "transparent");
                currentCanvas->setShadowColor(color.c_str());
            }
            return c.undefined();
        });

        registerFunc(ctx, "_canvas_setShadowBlur", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (currentCanvas) {
                currentCanvas->setShadowBlur(getArg<float>(args, 0, 0.0f));
            }
            return c.undefined();
        });

        registerFunc(ctx, "_canvas_setShadowOffsetX", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (currentCanvas) {
                currentCanvas->setShadowOffsetX(getArg<float>(args, 0, 0.0f));
            }
            return c.undefined();
        });

        registerFunc(ctx, "_canvas_setShadowOffsetY", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (currentCanvas) {
                currentCanvas->setShadowOffsetY(getArg<float>(args, 0, 0.0f));
            }
            return c.undefined();
        });

        // Canvas info - return logical (CSS-like) dimensions
        // JS draws in logical coordinates, host applies HiDPI scaling
        registerFunc(ctx, "_canvas_getWidth", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
#ifdef __EMSCRIPTEN__
            // Web: use SkCanvas dimensions (always current) divided by DPR
            if (currentCanvas && window) {
                float scale = window->displayScale();
                return c.number(currentCanvas->width() / scale);
            }
#endif
            if (window) {
                return c.number(window->width());
            }
            if (currentCanvas) {
                return c.number(currentCanvas->width());
            }
            return c.number(0);
        });

        registerFunc(ctx, "_canvas_getHeight", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
#ifdef __EMSCRIPTEN__
            // Web: use SkCanvas dimensions (always current) divided by DPR
            if (currentCanvas && window) {
                float scale = window->displayScale();
                return c.number(currentCanvas->height() / scale);
            }
#endif
            if (window) {
                return c.number(window->height());
            }
            if (currentCanvas) {
                return c.number(currentCanvas->height());
            }
            return c.number(0);
        });
    }

    void registerWindowBindings()
    {
        auto& ctx = *jsContext;

        registerFunc(ctx, "_window_setSize", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto width = getArg<int>(args, 0, 800);
            auto height = getArg<int>(args, 1, 600);
            if (window && context && currentCanvas && getArg<bool>(args, 2, false)) {
                // A resize invalidates the swap chain texture being rendered.
                context->postUpdate([ctx = context, win = window, width, height] {
                    const auto& windows = ctx->windows();
                    if (std::find(windows.begin(), windows.end(), win) != windows.end())
                        win->setSize(width, height);
                });
            } else if (window) {
                window->setSize(width, height);
            }
            return c.undefined();
        });

        registerFunc(ctx, "_window_setTitle", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto title = getArgStr(args, 0, "");
            if (window) window->setTitle(title.c_str());
            return c.undefined();
        });

        registerFunc(ctx, "_window_setAspectRatio", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto num = getArg<int>(args, 0, 0);
            auto den = getArg<int>(args, 1, 0);
            if (window) window->setAspectRatio(num, den);
            return c.undefined();
        });

        registerFunc(ctx, "_window_close", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
            if (window) window->close();
            return c.undefined();
        });

        registerFunc(ctx, "_window_setCursor", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto cursor = getArgStr(args, 0, "default");
            if (window) {
                CursorType type = CursorType::Arrow;
                if (cursor == "none" || cursor == "hidden") type = CursorType::Hidden;
                else if (cursor == "text" || cursor == "ibeam") type = CursorType::IBeam;
                else if (cursor == "pointer" || cursor == "hand") type = CursorType::Hand;
                else if (cursor == "crosshair") type = CursorType::Crosshair;
                else if (cursor == "ew-resize") type = CursorType::ResizeH;
                else if (cursor == "ns-resize") type = CursorType::ResizeV;
                else if (cursor == "nesw-resize") type = CursorType::ResizeNESW;
                else if (cursor == "nwse-resize") type = CursorType::ResizeNWSE;
                else if (cursor == "move") type = CursorType::Move;
                else if (cursor == "not-allowed") type = CursorType::NotAllowed;
                window->setCursor(type);
            }
            return c.undefined();
        });
    }

    // Multi-window storage
    std::map<uint32_t, WindowRef> jsWindows;
    std::map<uint32_t, std::string> windowRenderCallbacks;  // Window ID -> JS callback name
    std::map<uint32_t, std::string> windowClickCallbacks;   // Window ID -> JS click callback
    std::map<uint32_t, std::string> windowMouseMoveCallbacks; // Window ID -> JS mousemove callback
    std::map<uint32_t, std::string> windowKeyDownCallbacks;  // Window ID -> JS keydown callback
    std::map<uint32_t, std::string> windowKeyUpCallbacks;    // Window ID -> JS keyup callback
    std::map<uint32_t, std::string> windowFocusCallbacks;    // Window ID -> JS focus callback
    std::map<uint32_t, std::string> windowBlurCallbacks;     // Window ID -> JS blur callback
    std::map<uint32_t, std::string> windowResizeCallbacks;   // Window ID -> JS resize callback
    uint32_t nextJsWindowId = 1;

#ifdef MGFX_HAS_WEBVIEW
    // WebView storage - maps window ID to WebView
    std::map<uint32_t, std::unique_ptr<WebView>> jsWebViews;
    std::map<uint32_t, std::string> webViewMessageCallbacks;  // Window ID -> JS message callback
    std::map<uint32_t, std::string> webViewReadyCallbacks;    // Window ID -> JS ready callback
    std::map<uint32_t, std::string> webViewLoadedCallbacks;   // Window ID -> JS loaded callback
    std::set<uint32_t> webViewReadyFired;  // Track which WebViews have fired ready
#endif

    // Helper to clean up all callbacks for a window
    void cleanupWindowCallbacks(uint32_t id) {
        windowRenderCallbacks.erase(id);
        windowClickCallbacks.erase(id);
        windowMouseMoveCallbacks.erase(id);
        windowKeyDownCallbacks.erase(id);
        windowKeyUpCallbacks.erase(id);
        windowFocusCallbacks.erase(id);
        windowBlurCallbacks.erase(id);
        windowResizeCallbacks.erase(id);
#ifdef MGFX_HAS_WEBVIEW
        jsWebViews.erase(id);
        webViewMessageCallbacks.erase(id);
        webViewReadyCallbacks.erase(id);
        webViewLoadedCallbacks.erase(id);
        webViewReadyFired.erase(id);
#endif
    }

    void registerMultiWindowBindings()
    {
        auto& ctx = *jsContext;
        // Create a new window
        registerFunc(ctx, "_mgfx_createWindow", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (!context) {
                mgfx::log::error("[JS] mgfx.createWindow requires Context - use JsContext(ctx, window) constructor");
                return c.number(-1);
            }

            Config config;
            auto titleStr = getArgStr(args, 0, "Window");
            config.title = titleStr.c_str();
            config.width = getArg<int>(args, 1, 400);
            config.height = getArg<int>(args, 2, 300);

            // Optional config from object (4th arg)
            if (args.size() > 3 && args[3].isObject()) {
                auto obj = args[3];
                if (obj.hasProperty("popup")) config.popup = obj.getProperty("popup").toBoolean();
                if (obj.hasProperty("transparent")) config.transparent = obj.getProperty("transparent").toBoolean();
                if (obj.hasProperty("resizable")) config.resizable = obj.getProperty("resizable").toBoolean();
                if (obj.hasProperty("borderless")) config.borderless = obj.getProperty("borderless").toBoolean();
                if (obj.hasProperty("alwaysOnTop")) config.alwaysOnTop = obj.getProperty("alwaysOnTop").toBoolean();
                // Extended window options
                if (obj.hasProperty("hidden")) config.hidden = obj.getProperty("hidden").toBoolean();
                if (obj.hasProperty("minimized")) config.minimized = obj.getProperty("minimized").toBoolean();
                if (obj.hasProperty("maximized")) config.maximized = obj.getProperty("maximized").toBoolean();
                if (obj.hasProperty("fullscreen")) config.fullscreen = obj.getProperty("fullscreen").toBoolean();
                if (obj.hasProperty("utility")) config.utility = obj.getProperty("utility").toBoolean();
                if (obj.hasProperty("notFocusable")) config.notFocusable = obj.getProperty("notFocusable").toBoolean();
                if (obj.hasProperty("centered")) config.centered = obj.getProperty("centered").toBoolean();
                if (obj.hasProperty("x")) config.x = static_cast<int>(obj.getProperty("x").toNumber());
                if (obj.hasProperty("y")) config.y = static_cast<int>(obj.getProperty("y").toNumber());
            }

            Window* win = context->createWindow(config);
            if (!win) {
                return c.number(-1);
            }

            uint32_t id = nextJsWindowId++;
            jsWindows[id] = win;

            // Set a render callback that can call JS if a callback is registered
            win->setSkiaRenderCallback([this, id, win, titleStr](SkCanvas* canvas) {
                std::lock_guard<std::recursive_mutex> lock(jsMutex);

                // Check if there's a JS render callback for this window
                auto cbIt = windowRenderCallbacks.find(id);
                if (cbIt != windowRenderCallbacks.end() && !cbIt->second.empty()) {
                    // Create a Canvas2D wrapper for this window
                    float scale = win->displayScale();
                    canvas->save();
                    canvas->scale(scale, scale);

                    Canvas2D windowCanvas(canvas);
                    Canvas2D* previousCanvas = currentCanvas;
                    currentCanvas = &windowCanvas;

                    // Call the JS render callback with timestamp
                    try {
                        auto now = std::chrono::steady_clock::now();
                        double timestamp = std::chrono::duration<double, std::milli>(now.time_since_epoch()).count();
                        std::string code = cbIt->second + "(" + std::to_string(timestamp) + ")";
                        evalCallback(code);
                    } catch (const std::exception& e) {
                        reportError(e.what());
                    }

                    currentCanvas = previousCanvas;
                    canvas->restore();
                } else {
                    // Default placeholder rendering
                    canvas->clear(SkColorSetRGB(40, 42, 54));

                    SkPaint paint;
                    paint.setColor(SK_ColorWHITE);
                    paint.setAntiAlias(true);

                    float scale = win->displayScale();
                    SkFont font(nullptr, 16 * scale);
                    canvas->drawString(titleStr.c_str(), 20 * scale, 30 * scale, font, paint);

                    paint.setColor(SkColorSetRGB(128, 128, 140));
                    SkFont smallFont(nullptr, 12 * scale);
                    canvas->drawString("Use window.setRenderCallback(fn) to draw", 20 * scale, 60 * scale, smallFont, paint);
                }
            });

            // Set event callback for mouse events
            win->setEventCallback([this, id, win](const Event& event) {
                std::lock_guard<std::recursive_mutex> lock(jsMutex);

                if (event.type == Event::Type::WindowCloseRequested) {
                    cleanupWindowCallbacks(id);
                    jsWindows.erase(id);
                    return;
                }
                if (event.type == Event::Type::MouseButtonDown && event.button.button == 1) {
                    auto cbIt = windowClickCallbacks.find(id);
                    if (cbIt != windowClickCallbacks.end() && !cbIt->second.empty()) {
                        try {
                            std::string code = cbIt->second + "(" +
                                std::to_string(event.button.x) + ", " +
                                std::to_string(event.button.y) + ")";
                            evalCallback(code);
                        } catch (const std::exception& e) {
                            reportError(e.what());
                        }
                    }
                } else if (event.type == Event::Type::MouseMotion) {
                    auto cbIt = windowMouseMoveCallbacks.find(id);
                    if (cbIt != windowMouseMoveCallbacks.end() && !cbIt->second.empty()) {
                        try {
                            std::string code = cbIt->second + "(" +
                                std::to_string(event.motion.x) + ", " +
                                std::to_string(event.motion.y) + ")";
                            evalCallback(code);
                        } catch (const std::exception& e) {
                            reportError(e.what());
                        }
                    }
                } else if (event.type == Event::Type::KeyDown) {
                    auto cbIt = windowKeyDownCallbacks.find(id);
                    if (cbIt != windowKeyDownCallbacks.end() && !cbIt->second.empty()) {
                        try {
                            // Simple key string for printable ASCII chars
                            std::string keyStr;
                            int32_t kc = event.key.keycode;
                            if (kc >= 32 && kc < 127) keyStr = std::string(1, static_cast<char>(kc));
                            else keyStr = std::to_string(kc);

                            std::string eventJson = std::format(
                                "{{ key: '{}', keyCode: {}, shiftKey: {}, ctrlKey: {}, altKey: {}, metaKey: {}, repeat: {} }}",
                                keyStr,
                                event.key.keycode,
                                !!(event.key.mod & KeyMod::Shift),
                                !!(event.key.mod & KeyMod::Ctrl),
                                !!(event.key.mod & KeyMod::Alt),
                                !!(event.key.mod & KeyMod::Gui),
                                event.key.repeat);
                            std::string code = cbIt->second + "(" + eventJson + ")";
                            evalCallback(code);
                        } catch (const std::exception& e) {
                            reportError(e.what());
                        }
                    }
                } else if (event.type == Event::Type::KeyUp) {
                    auto cbIt = windowKeyUpCallbacks.find(id);
                    if (cbIt != windowKeyUpCallbacks.end() && !cbIt->second.empty()) {
                        try {
                            // Simple key string for printable ASCII chars
                            std::string keyStr;
                            int32_t kc = event.key.keycode;
                            if (kc >= 32 && kc < 127) keyStr = std::string(1, static_cast<char>(kc));
                            else keyStr = std::to_string(kc);

                            std::string eventJson = std::format(
                                "{{ key: '{}', keyCode: {}, shiftKey: {}, ctrlKey: {}, altKey: {}, metaKey: {}, repeat: {} }}",
                                keyStr,
                                event.key.keycode,
                                !!(event.key.mod & KeyMod::Shift),
                                !!(event.key.mod & KeyMod::Ctrl),
                                !!(event.key.mod & KeyMod::Alt),
                                !!(event.key.mod & KeyMod::Gui),
                                event.key.repeat);
                            std::string code = cbIt->second + "(" + eventJson + ")";
                            evalCallback(code);
                        } catch (const std::exception& e) {
                            reportError(e.what());
                        }
                    }
                } else if (event.type == Event::Type::WindowFocusGained) {
                    auto cbIt = windowFocusCallbacks.find(id);
                    if (cbIt != windowFocusCallbacks.end() && !cbIt->second.empty()) {
                        try {
                            evalCallback(cbIt->second + "()");
                        } catch (const std::exception& e) {
                            reportError(e.what());
                        }
                    }
                } else if (event.type == Event::Type::WindowFocusLost) {
                    auto cbIt = windowBlurCallbacks.find(id);
                    if (cbIt != windowBlurCallbacks.end() && !cbIt->second.empty()) {
                        try {
                            evalCallback(cbIt->second + "()");
                        } catch (const std::exception& e) {
                            reportError(e.what());
                        }
                    }
                } else if (event.type == Event::Type::WindowResized) {
                    auto cbIt = windowResizeCallbacks.find(id);
                    if (cbIt != windowResizeCallbacks.end() && !cbIt->second.empty()) {
                        try {
                            std::string code = cbIt->second + "(" +
                                std::to_string(event.window.data1) + ", " +
                                std::to_string(event.window.data2) + ")";
                            evalCallback(code);
                        } catch (const std::exception& e) {
                            reportError(e.what());
                        }
                    }
                }
            });

            return c.number(static_cast<int32_t>(id));
        });

        // Destroy a window by ID
        registerFunc(ctx, "_mgfx_destroyWindow", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (!context) return c.undefined();

            auto id = static_cast<uint32_t>(getArg<int>(args, 0, 0));
            auto it = jsWindows.find(id);
            if (it != jsWindows.end()) {
                context->destroyWindow(it->second);
                cleanupWindowCallbacks(id);
                jsWindows.erase(it);
            }
            return c.undefined();
        });

        // Get window count
        registerFunc(ctx, "_mgfx_getWindowCount", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
            if (!context) return c.number(0);
            return c.number(static_cast<int32_t>(context->windows().size()));
        });

        // Check if a window is still valid (not closed)
        registerFunc(ctx, "_mgfx_window_isValid", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto id = static_cast<uint32_t>(getArg<int>(args, 0, 0));
            auto it = jsWindows.find(id);
            if (it == jsWindows.end()) return c.boolean(false);

            if (!it->second || it->second->shouldClose()) {
                cleanupWindowCallbacks(id);
                jsWindows.erase(it);
                return c.boolean(false);
            }

            return c.boolean(true);
        });

        // Window operations by ID
        registerFunc(ctx, "_mgfx_window_setPosition", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto id = static_cast<uint32_t>(getArg<int>(args, 0, 0));
            auto x = getArg<int>(args, 1, 0);
            auto y = getArg<int>(args, 2, 0);

            auto it = jsWindows.find(id);
            if (it != jsWindows.end() && it->second) {
                it->second->setPosition(x, y);
            }
            return c.undefined();
        });

        registerFunc(ctx, "_mgfx_window_getPosition", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto id = static_cast<uint32_t>(getArg<int>(args, 0, 0));

            auto it = jsWindows.find(id);
            if (it != jsWindows.end() && it->second) {
                int x, y;
                it->second->getPosition(x, y);
                auto result = c.object();
                result.setProperty("x", c.number(x));
                result.setProperty("y", c.number(y));
                return result;
            }
            return c.undefined();
        });

        registerFunc(ctx, "_mgfx_window_setSize", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto id = static_cast<uint32_t>(getArg<int>(args, 0, 0));
            auto width = getArg<int>(args, 1, 400);
            auto height = getArg<int>(args, 2, 300);

            auto it = jsWindows.find(id);
            if (it != jsWindows.end() && it->second) {
                it->second->setSize(width, height);
            }
            return c.undefined();
        });

        registerFunc(ctx, "_mgfx_window_getSize", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto id = static_cast<uint32_t>(getArg<int>(args, 0, 0));

            auto it = jsWindows.find(id);
            if (it != jsWindows.end() && it->second) {
                auto result = c.object();
                result.setProperty("width", c.number(it->second->width()));
                result.setProperty("height", c.number(it->second->height()));
                return result;
            }
            return c.undefined();
        });

        registerFunc(ctx, "_mgfx_window_getDisplayScale", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto id = static_cast<uint32_t>(getArg<int>(args, 0, 0));

            auto it = jsWindows.find(id);
            if (it != jsWindows.end() && it->second) {
                return c.number(it->second->displayScale());
            }
            return c.number(1.0);
        });

        registerFunc(ctx, "_mgfx_window_setTitle", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto id = static_cast<uint32_t>(getArg<int>(args, 0, 0));
            auto title = getArgStr(args, 1, "");

            auto it = jsWindows.find(id);
            if (it != jsWindows.end() && it->second) {
                it->second->setTitle(title.c_str());
            }
            return c.undefined();
        });

        registerFunc(ctx, "_mgfx_window_close", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto id = static_cast<uint32_t>(getArg<int>(args, 0, 0));

            auto it = jsWindows.find(id);
            if (it != jsWindows.end() && it->second) {
                it->second->close();
            }
            return c.undefined();
        });

        registerFunc(ctx, "_mgfx_window_invalidate", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto id = static_cast<uint32_t>(getArg<int>(args, 0, 0));

            auto it = jsWindows.find(id);
            if (it != jsWindows.end() && it->second) {
                it->second->invalidate();
            }
            return c.undefined();
        });

        // Set render callback for a window
        registerFunc(ctx, "_mgfx_window_setRenderCallback", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto id = static_cast<uint32_t>(getArg<int>(args, 0, 0));
            auto callbackName = getArgStr(args, 1, "");

            auto it = jsWindows.find(id);
            if (it != jsWindows.end() && it->second) {
                windowRenderCallbacks[id] = callbackName;
                it->second->invalidate();  // Trigger redraw
            }
            return c.undefined();
        });

        // Set click callback for a window
        registerFunc(ctx, "_mgfx_window_setClickCallback", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto id = static_cast<uint32_t>(getArg<int>(args, 0, 0));
            auto callbackName = getArgStr(args, 1, "");
            windowClickCallbacks[id] = callbackName;
            return c.undefined();
        });

        // Set mousemove callback for a window
        registerFunc(ctx, "_mgfx_window_setMouseMoveCallback", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto id = static_cast<uint32_t>(getArg<int>(args, 0, 0));
            auto callbackName = getArgStr(args, 1, "");
            windowMouseMoveCallbacks[id] = callbackName;
            return c.undefined();
        });

        // Visibility methods
        registerFunc(ctx, "_mgfx_window_show", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto id = static_cast<uint32_t>(getArg<int>(args, 0, 0));
            auto it = jsWindows.find(id);
            if (it != jsWindows.end() && it->second) {
                it->second->show();
            }
            return c.undefined();
        });

        registerFunc(ctx, "_mgfx_window_hide", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto id = static_cast<uint32_t>(getArg<int>(args, 0, 0));
            auto it = jsWindows.find(id);
            if (it != jsWindows.end() && it->second) {
                it->second->hide();
            }
            return c.undefined();
        });

        registerFunc(ctx, "_mgfx_window_isVisible", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto id = static_cast<uint32_t>(getArg<int>(args, 0, 0));
            auto it = jsWindows.find(id);
            if (it != jsWindows.end() && it->second) {
                return c.boolean(it->second->isVisible());
            }
            return c.boolean(false);
        });

        // Window state methods
        registerFunc(ctx, "_mgfx_window_minimize", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto id = static_cast<uint32_t>(getArg<int>(args, 0, 0));
            auto it = jsWindows.find(id);
            if (it != jsWindows.end() && it->second) {
                it->second->minimize();
            }
            return c.undefined();
        });

        registerFunc(ctx, "_mgfx_window_maximize", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto id = static_cast<uint32_t>(getArg<int>(args, 0, 0));
            auto it = jsWindows.find(id);
            if (it != jsWindows.end() && it->second) {
                it->second->maximize();
            }
            return c.undefined();
        });

        registerFunc(ctx, "_mgfx_window_restore", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto id = static_cast<uint32_t>(getArg<int>(args, 0, 0));
            auto it = jsWindows.find(id);
            if (it != jsWindows.end() && it->second) {
                it->second->restore();
            }
            return c.undefined();
        });

        registerFunc(ctx, "_mgfx_window_isMinimized", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto id = static_cast<uint32_t>(getArg<int>(args, 0, 0));
            auto it = jsWindows.find(id);
            if (it != jsWindows.end() && it->second) {
                return c.boolean(it->second->isMinimized());
            }
            return c.boolean(false);
        });

        registerFunc(ctx, "_mgfx_window_isMaximized", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto id = static_cast<uint32_t>(getArg<int>(args, 0, 0));
            auto it = jsWindows.find(id);
            if (it != jsWindows.end() && it->second) {
                return c.boolean(it->second->isMaximized());
            }
            return c.boolean(false);
        });

        // Fullscreen methods
        registerFunc(ctx, "_mgfx_window_setFullscreen", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto id = static_cast<uint32_t>(getArg<int>(args, 0, 0));
            auto fullscreen = getArg<bool>(args, 1, false);
            auto it = jsWindows.find(id);
            if (it != jsWindows.end() && it->second) {
                it->second->setFullscreen(fullscreen);
            }
            return c.undefined();
        });

        registerFunc(ctx, "_mgfx_window_isFullscreen", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto id = static_cast<uint32_t>(getArg<int>(args, 0, 0));
            auto it = jsWindows.find(id);
            if (it != jsWindows.end() && it->second) {
                return c.boolean(it->second->isFullscreen());
            }
            return c.boolean(false);
        });

        // Focus methods
        registerFunc(ctx, "_mgfx_window_focus", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto id = static_cast<uint32_t>(getArg<int>(args, 0, 0));
            auto it = jsWindows.find(id);
            if (it != jsWindows.end() && it->second) {
                it->second->focus();
            }
            return c.undefined();
        });

        registerFunc(ctx, "_mgfx_window_raise", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto id = static_cast<uint32_t>(getArg<int>(args, 0, 0));
            auto it = jsWindows.find(id);
            if (it != jsWindows.end() && it->second) {
                it->second->raise();
            }
            return c.undefined();
        });

        registerFunc(ctx, "_mgfx_window_hasFocus", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto id = static_cast<uint32_t>(getArg<int>(args, 0, 0));
            auto it = jsWindows.find(id);
            if (it != jsWindows.end() && it->second) {
                return c.boolean(it->second->hasFocus());
            }
            return c.boolean(false);
        });

        // Keyboard callbacks
        registerFunc(ctx, "_mgfx_window_setKeyDownCallback", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto id = static_cast<uint32_t>(getArg<int>(args, 0, 0));
            auto callbackName = getArgStr(args, 1, "");
            windowKeyDownCallbacks[id] = callbackName;
            return c.undefined();
        });

        registerFunc(ctx, "_mgfx_window_setKeyUpCallback", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto id = static_cast<uint32_t>(getArg<int>(args, 0, 0));
            auto callbackName = getArgStr(args, 1, "");
            windowKeyUpCallbacks[id] = callbackName;
            return c.undefined();
        });

        // Focus callbacks
        registerFunc(ctx, "_mgfx_window_setFocusCallback", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto id = static_cast<uint32_t>(getArg<int>(args, 0, 0));
            auto callbackName = getArgStr(args, 1, "");
            windowFocusCallbacks[id] = callbackName;
            return c.undefined();
        });

        registerFunc(ctx, "_mgfx_window_setBlurCallback", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto id = static_cast<uint32_t>(getArg<int>(args, 0, 0));
            auto callbackName = getArgStr(args, 1, "");
            windowBlurCallbacks[id] = callbackName;
            return c.undefined();
        });

        registerFunc(ctx, "_mgfx_window_setResizeCallback", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto id = static_cast<uint32_t>(getArg<int>(args, 0, 0));
            auto callbackName = getArgStr(args, 1, "");
            windowResizeCallbacks[id] = callbackName;
            return c.undefined();
        });
    }

    // Helper to create a new Path2D JS object with private data
    jsengine::Value createPath2DObject(jsengine::Context& c, Path2D* path) {
        auto obj = c.newInstance(path2dClass);
        obj.setPrivateData(path);
        return obj;
    }

    // Helper to create a new Gradient JS object with private data
    jsengine::Value createGradientObject(jsengine::Context& c, GradientInfo* gradient) {
        auto obj = c.newInstance(gradientClass);
        obj.setPrivateData(gradient);
        return obj;
    }

    // Helper to create a new Image JS object with private data
    jsengine::Value createImageObject(jsengine::Context& c, ImageInfo* image) {
        auto obj = c.newInstance(imageClass);
        obj.setPrivateData(image);
        return obj;
    }

    // Helper to create a new Pattern JS object with private data
    jsengine::Value createPatternObject(jsengine::Context& c, PatternInfo* pattern) {
        auto obj = c.newInstance(patternClass);
        obj.setPrivateData(pattern);
        return obj;
    }

    // Helper to create a new Shader JS object with private data
    jsengine::Value createShaderObject(jsengine::Context& c, ShaderInfo* shader) {
        auto obj = c.newInstance(shaderClass);
        obj.setPrivateData(shader);
        return obj;
    }

    // Helper to create a new RawShader JS object with private data
    jsengine::Value createRawShaderObject(jsengine::Context& c, RawShaderInfo* rawShader) {
        auto obj = c.newInstance(rawShaderClass);
        obj.setPrivateData(rawShader);
        return obj;
    }

    // Helper to create a new PopupMenu JS object with private data
    jsengine::Value createPopupMenuObject(jsengine::Context& c, dialogs::PopupMenu* menu) {
        auto obj = c.newInstance(popupMenuClass);
        obj.setPrivateData(menu);
        return obj;
    }

#ifdef MGFX_HAS_SVG
    // Helper to create a new SVG JS object with private data
    jsengine::Value createSVGObject(jsengine::Context& c, SVGDocument* doc) {
        auto obj = c.newInstance(svgClass);
        obj.setPrivateData(doc);
        return obj;
    }
#endif

    // Helper to create a new TextInput JS object with private data
    jsengine::Value createTextInputObject(jsengine::Context& c, TextInput* input) {
        auto obj = c.newInstance(textInputClass);
        obj.setPrivateData(input);
        return obj;
    }

#ifdef MGFX_HAS_CAMERA
    // Camera storage struct now used as private data
    struct CameraInfo {
        std::unique_ptr<Camera> camera;
        sk_sp<SkImage> currentFrame;
        int width = 0;
        int height = 0;
    };

    // Helper to create a new Camera JS object with private data
    jsengine::Value createCameraObject(jsengine::Context& c, CameraInfo* info) {
        auto obj = c.newInstance(cameraClass);
        obj.setPrivateData(info);
        return obj;
    }
#endif

#ifdef MGFX_HAS_SFX
    // Helper to create a new SoundEffect JS object with private data
    jsengine::Value createSoundObject(jsengine::Context& c, SoundEffect* sfx) {
        auto obj = c.newInstance(soundClass);
        obj.setPrivateData(sfx);
        return obj;
    }
#endif

#ifdef MGFX_HAS_SKPARAGRAPH
    // Helper to create a new ParagraphBuilder JS object with private data
    jsengine::Value createParagraphBuilderObject(jsengine::Context& c, ParagraphBuilder* builder) {
        auto obj = c.newInstance(paragraphBuilderClass);
        obj.setPrivateData(builder);
        return obj;
    }

    // Helper to create a new Paragraph JS object with private data
    jsengine::Value createParagraphObject(jsengine::Context& c, Paragraph* paragraph) {
        auto obj = c.newInstance(paragraphClass);
        obj.setPrivateData(paragraph);
        return obj;
    }
#endif

#ifdef MGFX_HAS_GRAPHITE
    // Helper to create a new FrameCapture JS object with private data
    jsengine::Value createFrameCaptureObject(jsengine::Context& c, FrameCaptureInfo* info) {
        auto obj = c.newInstance(frameCaptureClass);
        obj.setPrivateData(info);
        return obj;
    }

    // Helper to create a new Offscreen3D JS object with private data
    jsengine::Value createOffscreen3DObject(jsengine::Context& c, Offscreen3DInfo* info) {
        auto obj = c.newInstance(offscreen3DClass);
        obj.setPrivateData(info);
        return obj;
    }
#endif

    // Helper to get Path2D* from first argument
    Path2D* getPath2D(std::span<const jsengine::Value> args) {
        if (args.empty()) return nullptr;
        return args[0].getPrivateData<Path2D>();
    }

    void registerPath2DBindings()
    {
        auto& ctx = *jsContext;

        // Create a new Path2D - returns JS object with private data
        registerFunc(ctx, "_path2d_create", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto svgPath = getArgStr(args, 0, "");
            Path2D* path = svgPath.empty() ? new Path2D() : new Path2D(svgPath.c_str());
            return createPath2DObject(c, path);
        });

        // Destroy is now a no-op - GC handles cleanup via finalizer
        registerFunc(ctx, "_path2d_destroy", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
            return c.undefined();
        });

        registerFunc(ctx, "_path2d_moveTo", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (auto* path = args.empty() ? nullptr : args[0].getPrivateData<Path2D>()) {
                path->moveTo(getArg<float>(args, 1, 0.0f), getArg<float>(args, 2, 0.0f));
            }
            return c.undefined();
        });

        registerFunc(ctx, "_path2d_lineTo", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (auto* path = args.empty() ? nullptr : args[0].getPrivateData<Path2D>()) {
                path->lineTo(getArg<float>(args, 1, 0.0f), getArg<float>(args, 2, 0.0f));
            }
            return c.undefined();
        });

        registerFunc(ctx, "_path2d_arc", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (auto* path = args.empty() ? nullptr : args[0].getPrivateData<Path2D>()) {
                path->arc(
                    getArg<float>(args, 1, 0.0f), getArg<float>(args, 2, 0.0f),
                    getArg<float>(args, 3, 0.0f),
                    getArg<float>(args, 4, 0.0f), getArg<float>(args, 5, 0.0f),
                    getArg<bool>(args, 6, false));
            }
            return c.undefined();
        });

        registerFunc(ctx, "_path2d_arcTo", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (auto* path = args.empty() ? nullptr : args[0].getPrivateData<Path2D>()) {
                path->arcTo(
                    getArg<float>(args, 1, 0.0f), getArg<float>(args, 2, 0.0f),
                    getArg<float>(args, 3, 0.0f), getArg<float>(args, 4, 0.0f),
                    getArg<float>(args, 5, 0.0f));
            }
            return c.undefined();
        });

        registerFunc(ctx, "_path2d_bezierCurveTo", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (auto* path = args.empty() ? nullptr : args[0].getPrivateData<Path2D>()) {
                path->bezierCurveTo(
                    getArg<float>(args, 1, 0.0f), getArg<float>(args, 2, 0.0f),
                    getArg<float>(args, 3, 0.0f), getArg<float>(args, 4, 0.0f),
                    getArg<float>(args, 5, 0.0f), getArg<float>(args, 6, 0.0f));
            }
            return c.undefined();
        });

        registerFunc(ctx, "_path2d_quadraticCurveTo", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (auto* path = args.empty() ? nullptr : args[0].getPrivateData<Path2D>()) {
                path->quadraticCurveTo(
                    getArg<float>(args, 1, 0.0f), getArg<float>(args, 2, 0.0f),
                    getArg<float>(args, 3, 0.0f), getArg<float>(args, 4, 0.0f));
            }
            return c.undefined();
        });

        registerFunc(ctx, "_path2d_rect", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (auto* path = args.empty() ? nullptr : args[0].getPrivateData<Path2D>()) {
                path->rect(
                    getArg<float>(args, 1, 0.0f), getArg<float>(args, 2, 0.0f),
                    getArg<float>(args, 3, 0.0f), getArg<float>(args, 4, 0.0f));
            }
            return c.undefined();
        });

        registerFunc(ctx, "_path2d_roundRect", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (auto* path = args.empty() ? nullptr : args[0].getPrivateData<Path2D>()) {
                path->roundRect(
                    getArg<float>(args, 1, 0.0f), getArg<float>(args, 2, 0.0f),
                    getArg<float>(args, 3, 0.0f), getArg<float>(args, 4, 0.0f),
                    getArg<float>(args, 5, 0.0f));
            }
            return c.undefined();
        });

        registerFunc(ctx, "_path2d_ellipse", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (auto* path = args.empty() ? nullptr : args[0].getPrivateData<Path2D>()) {
                path->ellipse(
                    getArg<float>(args, 1, 0.0f), getArg<float>(args, 2, 0.0f),
                    getArg<float>(args, 3, 0.0f), getArg<float>(args, 4, 0.0f),
                    getArg<float>(args, 5, 0.0f),
                    getArg<float>(args, 6, 0.0f), getArg<float>(args, 7, 0.0f),
                    getArg<bool>(args, 8, false));
            }
            return c.undefined();
        });

        registerFunc(ctx, "_path2d_closePath", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (auto* path = args.empty() ? nullptr : args[0].getPrivateData<Path2D>()) {
                path->closePath();
            }
            return c.undefined();
        });

        registerFunc(ctx, "_path2d_addPath", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto* path = args.empty() ? nullptr : args[0].getPrivateData<Path2D>();
            auto* other = args.size() < 2 ? nullptr : args[1].getPrivateData<Path2D>();
            if (path && other) {
                path->addPath(*other);
            }
            return c.undefined();
        });

        // === Conic curves ===
        registerFunc(ctx, "_path2d_conicTo", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (auto* path = args.empty() ? nullptr : args[0].getPrivateData<Path2D>()) {
                path->conicTo(
                    getArg<float>(args, 1, 0.0f), getArg<float>(args, 2, 0.0f),
                    getArg<float>(args, 3, 0.0f), getArg<float>(args, 4, 0.0f),
                    getArg<float>(args, 5, 1.0f));
            }
            return c.undefined();
        });

        // === Relative path commands ===
        registerFunc(ctx, "_path2d_rMoveTo", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (auto* path = args.empty() ? nullptr : args[0].getPrivateData<Path2D>()) {
                path->rMoveTo(getArg<float>(args, 1, 0.0f), getArg<float>(args, 2, 0.0f));
            }
            return c.undefined();
        });

        registerFunc(ctx, "_path2d_rLineTo", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (auto* path = args.empty() ? nullptr : args[0].getPrivateData<Path2D>()) {
                path->rLineTo(getArg<float>(args, 1, 0.0f), getArg<float>(args, 2, 0.0f));
            }
            return c.undefined();
        });

        registerFunc(ctx, "_path2d_rQuadraticCurveTo", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (auto* path = args.empty() ? nullptr : args[0].getPrivateData<Path2D>()) {
                path->rQuadraticCurveTo(
                    getArg<float>(args, 1, 0.0f), getArg<float>(args, 2, 0.0f),
                    getArg<float>(args, 3, 0.0f), getArg<float>(args, 4, 0.0f));
            }
            return c.undefined();
        });

        registerFunc(ctx, "_path2d_rBezierCurveTo", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (auto* path = args.empty() ? nullptr : args[0].getPrivateData<Path2D>()) {
                path->rBezierCurveTo(
                    getArg<float>(args, 1, 0.0f), getArg<float>(args, 2, 0.0f),
                    getArg<float>(args, 3, 0.0f), getArg<float>(args, 4, 0.0f),
                    getArg<float>(args, 5, 0.0f), getArg<float>(args, 6, 0.0f));
            }
            return c.undefined();
        });

        registerFunc(ctx, "_path2d_rConicTo", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (auto* path = args.empty() ? nullptr : args[0].getPrivateData<Path2D>()) {
                path->rConicTo(
                    getArg<float>(args, 1, 0.0f), getArg<float>(args, 2, 0.0f),
                    getArg<float>(args, 3, 0.0f), getArg<float>(args, 4, 0.0f),
                    getArg<float>(args, 5, 1.0f));
            }
            return c.undefined();
        });

        // === Add primitives ===
        registerFunc(ctx, "_path2d_addCircle", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (auto* path = args.empty() ? nullptr : args[0].getPrivateData<Path2D>()) {
                path->addCircle(
                    getArg<float>(args, 1, 0.0f), getArg<float>(args, 2, 0.0f),
                    getArg<float>(args, 3, 0.0f));
            }
            return c.undefined();
        });

        registerFunc(ctx, "_path2d_addOval", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (auto* path = args.empty() ? nullptr : args[0].getPrivateData<Path2D>()) {
                path->addOval(
                    getArg<float>(args, 1, 0.0f), getArg<float>(args, 2, 0.0f),
                    getArg<float>(args, 3, 0.0f), getArg<float>(args, 4, 0.0f));
            }
            return c.undefined();
        });

        registerFunc(ctx, "_path2d_addArc", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (auto* path = args.empty() ? nullptr : args[0].getPrivateData<Path2D>()) {
                path->addArc(
                    getArg<float>(args, 1, 0.0f), getArg<float>(args, 2, 0.0f),
                    getArg<float>(args, 3, 0.0f), getArg<float>(args, 4, 0.0f),
                    getArg<float>(args, 5, 0.0f), getArg<float>(args, 6, 0.0f));
            }
            return c.undefined();
        });

        registerFunc(ctx, "_path2d_addPolygon", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (auto* path = args.empty() ? nullptr : args[0].getPrivateData<Path2D>()) {
                std::vector<float> points;
                if (args.size() > 1 && args[1].isArray()) {
                    auto arr = args[1];
                    uint32_t len = arr.length();
                    for (uint32_t i = 0; i < len; ++i) {
                        points.push_back(static_cast<float>(arr.getProperty(i).toNumber()));
                    }
                }
                bool close = getArg<bool>(args, 2, true);
                if (points.size() >= 4) {
                    path->addPolygon(points, close);
                }
            }
            return c.undefined();
        });

        // === Path queries ===
        registerFunc(ctx, "_path2d_isEmpty", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (auto* path = args.empty() ? nullptr : args[0].getPrivateData<Path2D>()) {
                return c.boolean(path->isEmpty());
            }
            return c.boolean(true);
        });

        registerFunc(ctx, "_path2d_getBounds", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (auto* path = args.empty() ? nullptr : args[0].getPrivateData<Path2D>()) {
                auto bounds = path->getBounds();
                auto result = c.object();
                result.setProperty("left", c.number(bounds.left));
                result.setProperty("top", c.number(bounds.top));
                result.setProperty("right", c.number(bounds.right));
                result.setProperty("bottom", c.number(bounds.bottom));
                result.setProperty("width", c.number(bounds.width()));
                result.setProperty("height", c.number(bounds.height()));
                return result;
            }
            return c.undefined();
        });

        registerFunc(ctx, "_path2d_getTightBounds", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (auto* path = args.empty() ? nullptr : args[0].getPrivateData<Path2D>()) {
                auto bounds = path->getTightBounds();
                auto result = c.object();
                result.setProperty("left", c.number(bounds.left));
                result.setProperty("top", c.number(bounds.top));
                result.setProperty("right", c.number(bounds.right));
                result.setProperty("bottom", c.number(bounds.bottom));
                result.setProperty("width", c.number(bounds.width()));
                result.setProperty("height", c.number(bounds.height()));
                return result;
            }
            return c.undefined();
        });

        registerFunc(ctx, "_path2d_getLastPoint", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (auto* path = args.empty() ? nullptr : args[0].getPrivateData<Path2D>()) {
                float x, y;
                if (path->getLastPoint(x, y)) {
                    auto result = c.object();
                    result.setProperty("x", c.number(x));
                    result.setProperty("y", c.number(y));
                    return result;
                }
            }
            return c.undefined();
        });

        registerFunc(ctx, "_path2d_countPoints", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (auto* path = args.empty() ? nullptr : args[0].getPrivateData<Path2D>()) {
                return c.number(path->countPoints());
            }
            return c.number(0);
        });

        registerFunc(ctx, "_path2d_countVerbs", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (auto* path = args.empty() ? nullptr : args[0].getPrivateData<Path2D>()) {
                return c.number(path->countVerbs());
            }
            return c.number(0);
        });

        registerFunc(ctx, "_path2d_contains", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (auto* path = args.empty() ? nullptr : args[0].getPrivateData<Path2D>()) {
                return c.boolean(path->contains(
                    getArg<float>(args, 1, 0.0f), getArg<float>(args, 2, 0.0f)));
            }
            return c.boolean(false);
        });

        // === Fill type ===
        registerFunc(ctx, "_path2d_getFillType", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (auto* path = args.empty() ? nullptr : args[0].getPrivateData<Path2D>()) {
                auto fillType = path->getFillType();
                switch (fillType) {
                    case PathFillType::Winding: return c.string("nonzero");
                    case PathFillType::EvenOdd: return c.string("evenodd");
                    case PathFillType::InverseWinding: return c.string("inverse-nonzero");
                    case PathFillType::InverseEvenOdd: return c.string("inverse-evenodd");
                }
            }
            return c.string("nonzero");
        });

        registerFunc(ctx, "_path2d_setFillType", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (auto* path = args.empty() ? nullptr : args[0].getPrivateData<Path2D>()) {
                auto fillType = getArgStr(args, 1, "nonzero");
                PathFillType ft = PathFillType::Winding;
                if (fillType == "evenodd") ft = PathFillType::EvenOdd;
                else if (fillType == "inverse-nonzero") ft = PathFillType::InverseWinding;
                else if (fillType == "inverse-evenodd") ft = PathFillType::InverseEvenOdd;
                path->setFillType(ft);
            }
            return c.undefined();
        });

        // === Path modifications ===
        registerFunc(ctx, "_path2d_reset", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (auto* path = args.empty() ? nullptr : args[0].getPrivateData<Path2D>()) {
                path->reset();
            }
            return c.undefined();
        });

        registerFunc(ctx, "_path2d_transform", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (auto* path = args.empty() ? nullptr : args[0].getPrivateData<Path2D>()) {
                TransformMatrix matrix;
                matrix.a = getArg<float>(args, 1, 1.0f);
                matrix.b = getArg<float>(args, 2, 0.0f);
                matrix.c = getArg<float>(args, 3, 0.0f);
                matrix.d = getArg<float>(args, 4, 1.0f);
                matrix.e = getArg<float>(args, 5, 0.0f);
                matrix.f = getArg<float>(args, 6, 0.0f);
                path->transform(matrix);
            }
            return c.undefined();
        });

        registerFunc(ctx, "_path2d_offset", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (auto* path = args.empty() ? nullptr : args[0].getPrivateData<Path2D>()) {
                path->offset(getArg<float>(args, 1, 0.0f), getArg<float>(args, 2, 0.0f));
            }
            return c.undefined();
        });

        registerFunc(ctx, "_path2d_reverse", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (auto* path = args.empty() ? nullptr : args[0].getPrivateData<Path2D>()) {
                path->reverse();
            }
            return c.undefined();
        });

        // === Boolean operations ===
        registerFunc(ctx, "_path2d_op", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto* path = args.empty() ? nullptr : args[0].getPrivateData<Path2D>();
            auto* other = args.size() < 2 ? nullptr : args[1].getPrivateData<Path2D>();
            auto opName = getArgStr(args, 2, "union");
            if (path && other) {
                PathOp op = PathOp::Union;
                if (opName == "difference") op = PathOp::Difference;
                else if (opName == "intersect") op = PathOp::Intersect;
                else if (opName == "xor") op = PathOp::XOR;
                else if (opName == "reverseDifference") op = PathOp::ReverseDifference;
                return c.boolean(path->op(*other, op));
            }
            return c.boolean(false);
        });

        registerFunc(ctx, "_path2d_unite", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto* path1 = args.empty() ? nullptr : args[0].getPrivateData<Path2D>();
            auto* path2 = args.size() < 2 ? nullptr : args[1].getPrivateData<Path2D>();
            if (path1 && path2) {
                return createPath2DObject(c, new Path2D(Path2D::unite(*path1, *path2)));
            }
            return c.undefined();
        });

        registerFunc(ctx, "_path2d_intersect", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto* path1 = args.empty() ? nullptr : args[0].getPrivateData<Path2D>();
            auto* path2 = args.size() < 2 ? nullptr : args[1].getPrivateData<Path2D>();
            if (path1 && path2) {
                return createPath2DObject(c, new Path2D(Path2D::intersect(*path1, *path2)));
            }
            return c.undefined();
        });

        registerFunc(ctx, "_path2d_subtract", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto* path1 = args.empty() ? nullptr : args[0].getPrivateData<Path2D>();
            auto* path2 = args.size() < 2 ? nullptr : args[1].getPrivateData<Path2D>();
            if (path1 && path2) {
                return createPath2DObject(c, new Path2D(Path2D::subtract(*path1, *path2)));
            }
            return c.undefined();
        });

        registerFunc(ctx, "_path2d_exclude", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto* path1 = args.empty() ? nullptr : args[0].getPrivateData<Path2D>();
            auto* path2 = args.size() < 2 ? nullptr : args[1].getPrivateData<Path2D>();
            if (path1 && path2) {
                return createPath2DObject(c, new Path2D(Path2D::exclude(*path1, *path2)));
            }
            return c.undefined();
        });

        // === Path simplification ===
        registerFunc(ctx, "_path2d_simplify", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (auto* path = args.empty() ? nullptr : args[0].getPrivateData<Path2D>()) {
                return c.boolean(path->simplify());
            }
            return c.boolean(false);
        });

        // === Stroke to fill ===
        registerFunc(ctx, "_path2d_strokeToFill", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (auto* path = args.empty() ? nullptr : args[0].getPrivateData<Path2D>()) {
                float strokeWidth = getArg<float>(args, 1, 1.0f);
                auto capStr = getArgStr(args, 2, "butt");
                auto joinStr = getArgStr(args, 3, "miter");
                float miterLimit = getArg<float>(args, 4, 4.0f);

                LineCap cap = LineCap::Butt;
                if (capStr == "round") cap = LineCap::Round;
                else if (capStr == "square") cap = LineCap::Square;

                LineJoin join = LineJoin::Miter;
                if (joinStr == "round") join = LineJoin::Round;
                else if (joinStr == "bevel") join = LineJoin::Bevel;

                return createPath2DObject(c, new Path2D(path->strokeToFill(strokeWidth, cap, join, miterLimit)));
            }
            return c.undefined();
        });

        // === Export ===
        registerFunc(ctx, "_path2d_toSVGString", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (auto* path = args.empty() ? nullptr : args[0].getPrivateData<Path2D>()) {
                return c.string(path->toSVGString());
            }
            return c.string("");
        });

        // === Raw data access ===
        registerFunc(ctx, "_path2d_getPoints", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (auto* path = args.empty() ? nullptr : args[0].getPrivateData<Path2D>()) {
                auto points = path->getPoints();
                auto result = c.array();
                uint32_t idx = 0;
                for (const auto& [x, y] : points) {
                    auto pt = c.object();
                    pt.setProperty("x", c.number(x));
                    pt.setProperty("y", c.number(y));
                    result.setProperty(idx++, pt);
                }
                return result;
            }
            return c.array();
        });
    }

    void registerGradientBindings()
    {
        auto& ctx = *jsContext;
        registerFunc(ctx, "_gradient_createLinear", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto* info = new GradientInfo();
            info->isLinear = true;
            info->x0 = getArg<float>(args, 0, 0.0f);
            info->y0 = getArg<float>(args, 1, 0.0f);
            info->x1 = getArg<float>(args, 2, 0.0f);
            info->y1 = getArg<float>(args, 3, 0.0f);
            info->r0 = 0;
            info->r1 = 0;
            return createGradientObject(c, info);
        });

        registerFunc(ctx, "_gradient_createRadial", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto* info = new GradientInfo();
            info->isLinear = false;
            info->x0 = getArg<float>(args, 0, 0.0f);
            info->y0 = getArg<float>(args, 1, 0.0f);
            info->r0 = getArg<float>(args, 2, 0.0f);
            info->x1 = getArg<float>(args, 3, 0.0f);
            info->y1 = getArg<float>(args, 4, 0.0f);
            info->r1 = getArg<float>(args, 5, 0.0f);
            return createGradientObject(c, info);
        });

        registerFunc(ctx, "_gradient_addColorStop", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (auto* g = args.empty() ? nullptr : args[0].getPrivateData<GradientInfo>()) {
                auto color = getArgStr(args, 2, "#000000");
                g->stops.push_back({
                    getArg<float>(args, 1, 0.0f),
                    color
                });
            }
            return c.undefined();
        });

        // Destroy is now a no-op - GC handles cleanup via finalizer
        registerFunc(ctx, "_gradient_destroy", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
            return c.undefined();
        });
    }

    void registerShaderBindings()
    {
        auto& ctx = *jsContext;
        // Compile shader from SkSL source - returns shader object
        registerFunc(ctx, "_shader_compile", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto skslSource = getArgStr(args, 0, "");
            auto shaderType = getArgStr(args, 1, "shader");

            Result<RuntimeShader> result;
            if (shaderType == "colorFilter") {
                result = RuntimeShader::MakeColorFilter(skslSource);
            } else if (shaderType == "blender") {
                result = RuntimeShader::MakeBlender(skslSource);
            } else {
                result = RuntimeShader::MakeShader(skslSource);
            }

            if (result.ok()) {
                auto* info = new ShaderInfo();
                info->shader = std::move(*result);
                return createShaderObject(c, info);
            } else {
                lastShaderError = result.error;
                return c.undefined();
            }
        });

        // Load and compile shader from file
        registerFunc(ctx, "_shader_compileFromFile", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto path = getArgStr(args, 0, "");
            auto shaderType = getArgStr(args, 1, "shader");

            // Resolve path relative to base path
            std::filesystem::path fullPath;
            std::filesystem::path filePath(path);
            if (filePath.is_absolute()) {
                fullPath = filePath;
            } else {
                fullPath = basePath_ / filePath;
            }

            Result<RuntimeShader> result;
            if (shaderType == "colorFilter") {
                result = RuntimeShader::MakeColorFilterFromFile(fullPath.string());
            } else if (shaderType == "blender") {
                result = RuntimeShader::MakeBlenderFromFile(fullPath.string());
            } else {
                result = RuntimeShader::MakeShaderFromFile(fullPath.string());
            }

            if (result.ok()) {
                auto* info = new ShaderInfo();
                info->shader = std::move(*result);
                return createShaderObject(c, info);
            } else {
                lastShaderError = result.error;
                return c.undefined();
            }
        });

        // Load and compile shader from ResourceManager (supports res:// paths)
        registerFunc(ctx, "_shader_compileFromResource", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto path = getArgStr(args, 0, "");
            auto shaderType = getArgStr(args, 1, "shader");

            if (!resourceManager) {
                lastShaderError = "No ResourceManager available";
                return c.undefined();
            }

            // Convert shader type string to enum
            ShaderType type = ShaderType::Shader;
            if (shaderType == "colorFilter") {
                type = ShaderType::ColorFilter;
            } else if (shaderType == "blender") {
                type = ShaderType::Blender;
            }

            auto result = resourceManager->loadShader(path, type);
            if (result.ok()) {
                auto* info = new ShaderInfo();
                info->shader = std::move(*result);
                return createShaderObject(c, info);
            } else {
                lastShaderError = result.error;
                return c.undefined();
            }
        });

        // Get last shader compilation error
        registerFunc(ctx, "_shader_getError", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
            return c.string(lastShaderError);
        });

        // Get shader uniforms metadata
        registerFunc(ctx, "_shader_getUniforms", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (auto* info = args.empty() ? nullptr : args[0].getPrivateData<ShaderInfo>()) {
                auto uniforms = info->shader.uniforms();

                auto result = c.array();
                for (uint32_t i = 0; i < static_cast<uint32_t>(uniforms.size()); ++i) {
                    const auto& u = uniforms[i];
                    auto uniformObj = c.object();
                    uniformObj.setProperty("name", c.string(u.name));
                    uniformObj.setProperty("type", c.number(static_cast<int>(u.type)));
                    uniformObj.setProperty("count", c.number(u.count));
                    uniformObj.setProperty("isColor", c.boolean(u.isColor));
                    result.setProperty(i, uniformObj);
                }
                return result;
            }
            return c.array();
        });

        // Set float uniform (1-4 components)
        registerFunc(ctx, "_shader_setUniformFloat", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto* info = args.empty() ? nullptr : args[0].getPrivateData<ShaderInfo>();
            auto name = getArgStr(args, 1, "");
            if (info && !name.empty()) {
                auto& uniforms = info->uniforms;
                size_t numValues = args.size() - 2;
                if (numValues == 1) {
                    uniforms.set(name, getArg<float>(args, 2, 0.0f));
                } else if (numValues == 2) {
                    uniforms.set(name, getArg<float>(args, 2, 0.0f), getArg<float>(args, 3, 0.0f));
                } else if (numValues == 3) {
                    uniforms.set(name, getArg<float>(args, 2, 0.0f), getArg<float>(args, 3, 0.0f),
                                getArg<float>(args, 4, 0.0f));
                } else if (numValues >= 4) {
                    uniforms.set(name, getArg<float>(args, 2, 0.0f), getArg<float>(args, 3, 0.0f),
                                getArg<float>(args, 4, 0.0f), getArg<float>(args, 5, 0.0f));
                }
            }
            return c.undefined();
        });

        // Set int uniform (1-4 components)
        registerFunc(ctx, "_shader_setUniformInt", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto* info = args.empty() ? nullptr : args[0].getPrivateData<ShaderInfo>();
            auto name = getArgStr(args, 1, "");
            if (info && !name.empty()) {
                auto& uniforms = info->uniforms;
                size_t numValues = args.size() - 2;
                if (numValues == 1) {
                    uniforms.set(name, getArg<int>(args, 2, 0));
                } else if (numValues == 2) {
                    uniforms.setInt(name, getArg<int>(args, 2, 0), getArg<int>(args, 3, 0));
                } else if (numValues == 3) {
                    uniforms.setInt(name, getArg<int>(args, 2, 0), getArg<int>(args, 3, 0),
                                   getArg<int>(args, 4, 0));
                } else if (numValues >= 4) {
                    uniforms.setInt(name, getArg<int>(args, 2, 0), getArg<int>(args, 3, 0),
                                   getArg<int>(args, 4, 0), getArg<int>(args, 5, 0));
                }
            }
            return c.undefined();
        });

        // Set color uniform (RGBA 0-1 range)
        registerFunc(ctx, "_shader_setUniformColor", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto* info = args.empty() ? nullptr : args[0].getPrivateData<ShaderInfo>();
            auto name = getArgStr(args, 1, "");
            if (info && !name.empty()) {
                info->uniforms.setColor(name,
                    getArg<float>(args, 2, 0.0f),
                    getArg<float>(args, 3, 0.0f),
                    getArg<float>(args, 4, 0.0f),
                    getArg<float>(args, 5, 1.0f));
            }
            return c.undefined();
        });

        // Clear all uniforms for a shader
        registerFunc(ctx, "_shader_clearUniforms", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (auto* info = args.empty() ? nullptr : args[0].getPrivateData<ShaderInfo>()) {
                info->uniforms.clear();
            }
            return c.undefined();
        });

        // Set child shader (for shaders with 'uniform shader' declarations)
        // Child shaders come from RawShader objects (camera/image shaders)
        registerFunc(ctx, "_shader_setChildShader", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto* info = args.empty() ? nullptr : args[0].getPrivateData<ShaderInfo>();
            auto childName = getArgStr(args, 1, "");
            auto* rawInfo = args.size() > 2 ? args[2].getPrivateData<RawShaderInfo>() : nullptr;

            if (!info || childName.empty()) {
                return c.boolean(false);
            }

            // Extract shader from RawShader object
            if (rawInfo && rawInfo->shader) {
                info->childShaders[childName] = rawInfo->shader;
                return c.boolean(true);
            }

            return c.boolean(false);
        });

        // Convert RuntimeShader to RawShader (for use as child of another shader)
        registerFunc(ctx, "_shader_makeRawShader", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto* info = args.empty() ? nullptr : args[0].getPrivateData<ShaderInfo>();
            if (!info || !info->shader.isValid()) {
                return c.null();
            }

            sk_sp<SkShader> skShader;
            if (!info->childShaders.empty()) {
                skShader = info->shader.makeShader(info->uniforms, info->childShaders);
            } else {
                skShader = info->shader.makeShader(info->uniforms);
            }

            if (!skShader) {
                return c.null();
            }

            auto* raw = new RawShaderInfo();
            raw->shader = skShader;
            return createRawShaderObject(c, raw);
        });

        // Clear child shaders
        registerFunc(ctx, "_shader_clearChildShaders", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (auto* info = args.empty() ? nullptr : args[0].getPrivateData<ShaderInfo>()) {
                info->childShaders.clear();
            }
            return c.undefined();
        });

        // Destroy shader - no-op, GC handles cleanup via finalizer
        registerFunc(ctx, "_shader_destroy", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
            return c.undefined();
        });

        // Check if shader is valid
        registerFunc(ctx, "_shader_isValid", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (auto* info = args.empty() ? nullptr : args[0].getPrivateData<ShaderInfo>()) {
                return c.boolean(info->shader.isValid());
            }
            return c.boolean(false);
        });

        // Get shader source
        registerFunc(ctx, "_shader_getSource", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (auto* info = args.empty() ? nullptr : args[0].getPrivateData<ShaderInfo>()) {
                return c.string(info->shader.source());
            }
            return c.string("");
        });

        // Draw shader to full canvas rect
        registerFunc(ctx, "_shader_draw", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto* info = args.empty() ? nullptr : args[0].getPrivateData<ShaderInfo>();
            float x = getArg<float>(args, 1, 0.0f);
            float y = getArg<float>(args, 2, 0.0f);
            float width = getArg<float>(args, 3, -1.0f);
            float height = getArg<float>(args, 4, -1.0f);

            if (currentCanvas && info && info->shader.isValid()) {
                // Use child shaders if any are set
                sk_sp<SkShader> skShader;
                if (!info->childShaders.empty()) {
                    skShader = info->shader.makeShader(info->uniforms, info->childShaders);
                } else {
                    skShader = info->shader.makeShader(info->uniforms);
                }

                if (skShader) {
                    // Use actual canvas dimensions if not specified
                    if (width < 0) width = static_cast<float>(currentCanvas->width());
                    if (height < 0) height = static_cast<float>(currentCanvas->height());

                    SkPaint paint;
                    paint.setShader(skShader);
                    currentCanvas->skCanvas()->drawRect(
                        SkRect::MakeXYWH(x, y, width, height), paint);
                }
            }
            return c.undefined();
        });
    }

    void registerPopupMenuBindings()
    {
        auto& ctx = *jsContext;
        // Create a new popup menu - returns JS object with private data
        registerFunc(ctx, "_popupmenu_create", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto title = getArgStr(args, 0, "");
            auto* menu = new dialogs::PopupMenu(title);
            return createPopupMenuObject(c, menu);
        });

        // Destroy is now a no-op - GC handles cleanup via finalizer
        registerFunc(ctx, "_popupmenu_destroy", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
            return c.undefined();
        });

        // Add a regular item
        registerFunc(ctx, "_popupmenu_addItem", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto* menu = args.empty() ? nullptr : args[0].getPrivateData<dialogs::PopupMenu>();
            if (menu) {
                auto text = getArgStr(args, 1, "");
                auto tag = getArg<int>(args, 2, -1);
                auto flagsInt = getArg<int>(args, 3, 0);
                auto flags = static_cast<dialogs::MenuItemFlags>(flagsInt);
                menu->addItem(text, flags, tag);
            }
            return c.undefined();
        });

        // Add a separator
        registerFunc(ctx, "_popupmenu_addSeparator", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto* menu = args.empty() ? nullptr : args[0].getPrivateData<dialogs::PopupMenu>();
            if (menu) {
                menu->addSeparator();
            }
            return c.undefined();
        });

        // Add a title (section header)
        registerFunc(ctx, "_popupmenu_addTitle", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto* menu = args.empty() ? nullptr : args[0].getPrivateData<dialogs::PopupMenu>();
            if (menu) {
                auto text = getArgStr(args, 1, "");
                menu->addTitle(text);
            }
            return c.undefined();
        });

        // Add a submenu - transfers ownership of submenu to parent
        registerFunc(ctx, "_popupmenu_addSubmenu", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (args.size() < 2) return c.undefined();
            auto* menu = args[0].getPrivateData<dialogs::PopupMenu>();
            auto* submenu = args[1].getPrivateData<dialogs::PopupMenu>();
            if (menu && submenu) {
                auto text = getArgStr(args, 2, "");
                auto tag = getArg<int>(args, 3, -1);
                // Create a unique_ptr to transfer ownership
                auto submenuPtr = std::unique_ptr<dialogs::PopupMenu>(submenu);
                menu->addSubmenu(text, std::move(submenuPtr), tag);
                // Clear the JS object's private data since ownership transferred
                const_cast<jsengine::Value&>(args[1]).setPrivateData(nullptr);
            }
            return c.undefined();
        });

        // Show popup menu at position
        registerFunc(ctx, "_popupmenu_show", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto* menu = args.empty() ? nullptr : args[0].getPrivateData<dialogs::PopupMenu>();
            auto x = getArg<float>(args, 1, 0.0f);
            auto y = getArg<float>(args, 2, 0.0f);

            if (!menu || !window) {
                auto result = c.object();
                result.setProperty("index", c.number(-1));
                result.setProperty("tag", c.number(-1));
                return result;
            }

            // Get native window handle from SDL window
            void* nativeHandle = getNativeWindowHandle(window->sdlWindow());
            dialogs::DialogContext dlg(nativeHandle);
            auto selection = dlg.showPopupMenu(*menu, x, y);

            auto result = c.object();
            result.setProperty("index", c.number(selection.index));
            result.setProperty("tag", c.number(selection.tag));
            return result;
        });

        // Show popup menu anchored to a rectangle
        registerFunc(ctx, "_popupmenu_showAnchored", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto* menu = args.empty() ? nullptr : args[0].getPrivateData<dialogs::PopupMenu>();
            auto anchorX = getArg<float>(args, 1, 0.0f);
            auto anchorY = getArg<float>(args, 2, 0.0f);
            auto anchorW = getArg<float>(args, 3, 0.0f);
            auto anchorH = getArg<float>(args, 4, 0.0f);
            auto preferBelow = getArg<bool>(args, 5, true);

            if (!menu || !window) {
                auto result = c.object();
                result.setProperty("index", c.number(-1));
                result.setProperty("tag", c.number(-1));
                return result;
            }

            // Get native window handle from SDL window
            void* nativeHandle = getNativeWindowHandle(window->sdlWindow());
            dialogs::DialogContext dlg(nativeHandle);
            dialogs::Rect anchor(anchorX, anchorY, anchorW, anchorH);
            auto selection = dlg.showPopupMenuAnchored(*menu, anchor, preferBelow);

            auto result = c.object();
            result.setProperty("index", c.number(selection.index));
            result.setProperty("tag", c.number(selection.tag));
            return result;
        });

        // Set checked state for an item by index
        registerFunc(ctx, "_popupmenu_setChecked", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto* menu = args.empty() ? nullptr : args[0].getPrivateData<dialogs::PopupMenu>();
            auto index = getArg<int>(args, 1, -1);
            auto checked = getArg<bool>(args, 2, false);
            if (menu) {
                menu->setChecked(index, checked);
            }
            return c.undefined();
        });

        // Set disabled state for an item by index
        registerFunc(ctx, "_popupmenu_setDisabled", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto* menu = args.empty() ? nullptr : args[0].getPrivateData<dialogs::PopupMenu>();
            auto index = getArg<int>(args, 1, -1);
            auto disabled = getArg<bool>(args, 2, false);
            if (menu) {
                menu->setDisabled(index, disabled);
            }
            return c.undefined();
        });

        // Set radio checked (check one, uncheck others)
        registerFunc(ctx, "_popupmenu_setRadioChecked", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto* menu = args.empty() ? nullptr : args[0].getPrivateData<dialogs::PopupMenu>();
            auto index = getArg<int>(args, 1, -1);
            if (menu) {
                menu->setRadioChecked(index);
            }
            return c.undefined();
        });

        // Get item count
        registerFunc(ctx, "_popupmenu_itemCount", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto* menu = args.empty() ? nullptr : args[0].getPrivateData<dialogs::PopupMenu>();
            if (menu) {
                return c.number(static_cast<int>(menu->itemCount()));
            }
            return c.number(0);
        });

        // Clear all items
        registerFunc(ctx, "_popupmenu_clear", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto* menu = args.empty() ? nullptr : args[0].getPrivateData<dialogs::PopupMenu>();
            if (menu) {
                menu->clear();
            }
            return c.undefined();
        });
    }

#ifdef MGFX_HAS_SVG
    void registerSVGBindings()
    {
        auto& ctx = *jsContext;
        // Load SVG from string content - returns JS object with private data
        registerFunc(ctx, "_svg_loadFromString", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto svgContent = getArgStr(args, 0, "");
            if (svgContent.empty()) {
                return c.undefined();
            }

            SVGDocument doc = SVGDocument::MakeFromString(svgContent);
            if (!doc) {
                return c.undefined();
            }

            return createSVGObject(c, new SVGDocument(std::move(doc)));
        });

        // Load SVG from file path (relative to basePath) - returns JS object with private data
        registerFunc(ctx, "_svg_loadFromFile", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto path = getArgStr(args, 0, "");
            if (path.empty()) {
                return c.undefined();
            }

            // Resolve path relative to basePath
            std::filesystem::path fullPath;
            if (std::filesystem::path(path).is_absolute()) {
                fullPath = path;
            } else {
                fullPath = basePath_ / path;
            }

            // Read file content
            auto content = readFile(fullPath);
            if (!content) {
                return c.undefined();
            }

            SVGDocument doc = SVGDocument::MakeFromString(*content);
            if (!doc) {
                return c.undefined();
            }

            return createSVGObject(c, new SVGDocument(std::move(doc)));
        });

        // Get SVG intrinsic width
        registerFunc(ctx, "_svg_getWidth", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto* doc = args.empty() ? nullptr : args[0].getPrivateData<SVGDocument>();
            if (doc) {
                return c.number(doc->intrinsicWidth());
            }
            return c.number(0);
        });

        // Get SVG intrinsic height
        registerFunc(ctx, "_svg_getHeight", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto* doc = args.empty() ? nullptr : args[0].getPrivateData<SVGDocument>();
            if (doc) {
                return c.number(doc->intrinsicHeight());
            }
            return c.number(0);
        });

        // Set container size for responsive SVGs
        registerFunc(ctx, "_svg_setContainerSize", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto* doc = args.empty() ? nullptr : args[0].getPrivateData<SVGDocument>();
            if (doc) {
                doc->setContainerSize(
                    getArg<float>(args, 1, 0.0f),
                    getArg<float>(args, 2, 0.0f));
            }
            return c.undefined();
        });

        // Destroy is now a no-op - GC handles cleanup via finalizer
        registerFunc(ctx, "_svg_destroy", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
            return c.undefined();
        });

        // Draw SVG on canvas (with optional size)
        registerFunc(ctx, "_canvas_drawSVG", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto* doc = args.empty() ? nullptr : args[0].getPrivateData<SVGDocument>();
            if (!currentCanvas || !doc) {
                return c.undefined();
            }

            float dx = getArg<float>(args, 1, 0.0f);
            float dy = getArg<float>(args, 2, 0.0f);

            // Check if width and height are provided
            if (args.size() >= 5) {
                float dWidth = getArg<float>(args, 3, 0.0f);
                float dHeight = getArg<float>(args, 4, 0.0f);
                currentCanvas->drawSVG(*doc, dx, dy, dWidth, dHeight);
            } else {
                currentCanvas->drawSVG(*doc, dx, dy);
            }
            return c.undefined();
        });
    }
#endif

    void registerImageBindings()
    {
        auto& ctx = *jsContext;
        // Create an image object and return it
        registerFunc(ctx, "_image_create", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
            return createImageObject(c, new ImageInfo());
        });

        // Set image source (path) and trigger loading
        registerFunc(ctx, "_image_setSrc", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto* info = args.empty() ? nullptr : args[0].getPrivateData<ImageInfo>();
            if (!info) return c.undefined();

            info->complete = false;
            info->image = nullptr;
            info->width = info->height = 0;
            if (args.size() > 1 && args[1].isArrayBuffer()) {
                size_t size = 0;
                auto* bytes = args[1].getArrayBufferData(&size);
                if (bytes && size)
                    info->image = SkImages::DeferredFromEncodedData(SkData::MakeWithCopy(bytes, size));
            } else if (resourceManager) {
                info->path = getArgStr(args, 1, "");
                if (!info->path.empty()) info->image = resourceManager->loadImage(info->path);
            }
            if (info->image) {
                info->width = info->image->width();
                info->height = info->image->height();
                info->complete = true;
            }

            return c.undefined();
        });

        // Get image width
        registerFunc(ctx, "_image_getWidth", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (auto* info = args.empty() ? nullptr : args[0].getPrivateData<ImageInfo>()) {
                return c.number(info->width);
            }
            return c.number(0);
        });

        // Get image height
        registerFunc(ctx, "_image_getHeight", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (auto* info = args.empty() ? nullptr : args[0].getPrivateData<ImageInfo>()) {
                return c.number(info->height);
            }
            return c.number(0);
        });

        // Get image naturalWidth
        registerFunc(ctx, "_image_getNaturalWidth", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (auto* info = args.empty() ? nullptr : args[0].getPrivateData<ImageInfo>()) {
                return c.number(info->width);
            }
            return c.number(0);
        });

        // Get image naturalHeight
        registerFunc(ctx, "_image_getNaturalHeight", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (auto* info = args.empty() ? nullptr : args[0].getPrivateData<ImageInfo>()) {
                return c.number(info->height);
            }
            return c.number(0);
        });

        // Get image complete status
        registerFunc(ctx, "_image_isComplete", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (auto* info = args.empty() ? nullptr : args[0].getPrivateData<ImageInfo>()) {
                return c.boolean(info->complete);
            }
            return c.boolean(false);
        });

        // Destroy image - no-op, GC handles cleanup via finalizer
        registerFunc(ctx, "_image_destroy", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
            return c.undefined();
        });

        // A persistent canvas can be used as an image source between frames.
        registerFunc(ctx, "_canvas_createSurface", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            int w = getArg<int>(args, 0, 0), h = getArg<int>(args, 1, 0);
            if (w <= 0 || h <= 0 || int64_t(w) * h > maxCanvasPixels) return c.undefined();
            auto surface = SkSurfaces::Raster(SkImageInfo::MakeN32Premul(w, h));
            if (!surface) return c.undefined();
            auto info = std::make_unique<Surface>();
            info->surface = std::move(surface);
            info->context = std::make_unique<Canvas2D>(info->surface->getCanvas());
            auto obj = c.newInstance(surfaceClass);
            auto* key = info.get();
            obj.setPrivateData(key);
            surfaces.emplace(key, std::move(info));
            return obj;
        });

        registerFunc(ctx, "_canvas_withSurface", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (args.size() < 2 || !args[1].isFunction()) return c.undefined();
            auto it = surfaces.find(args[0].getPrivateData());
            if (it == surfaces.end()) return c.undefined();
            struct Restore {
                Canvas2D*& target;
                Canvas2D* previous;
                ~Restore() { target = previous; }
            } restore{currentCanvas, currentCanvas};
            currentCanvas = it->second->context.get();
            return args[1].call();
        });

        registerFunc(ctx, "_canvas_pixels", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            int x = getArg<int>(args, 0, 0), y = getArg<int>(args, 1, 0);
            int w = getArg<int>(args, 2, 0), h = getArg<int>(args, 3, 0);
            if (!currentCanvas || w <= 0 || h <= 0 || int64_t(w) * h > maxCanvasPixels) return c.undefined();
            size_t bytes = size_t(w) * h * 4;
            if (args.size() == 4) {
                auto pixels = currentCanvas->getImageData(x, y, w, h);
                return c.newArrayBuffer(pixels.data(), bytes);
            }
            if (args.size() >= 5 && args[4].isArrayBuffer()) {
                size_t size = 0;
                auto* data = static_cast<uint8_t*>(args[4].getArrayBufferData(&size));
                if (!data || size != bytes) return c.undefined();
                ImageData pixels(data, w, h);
                currentCanvas->putImageData(pixels, x, y, getArg<int>(args, 5, 0), getArg<int>(args, 6, 0),
                                            getArg<int>(args, 7, w), getArg<int>(args, 8, h));
            }
            return c.undefined();
        });

        registerFunc(ctx, "_canvas_drawImage", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (!currentCanvas) return c.undefined();

            auto* info = args.empty() ? nullptr : args[0].getPrivateData<ImageInfo>();
            if (!info) return c.undefined();
            auto it = surfaces.find(info);
            auto snapshot = it != surfaces.end() ? it->second->surface->makeImageSnapshot() : info->image;
            if (!snapshot) return c.undefined();
            auto numArgs = args.size();
            auto* img = snapshot.get();

            if (numArgs == 3) {
                // drawImage(img, dx, dy)
                auto dx = getArg<float>(args, 1, 0.0f);
                auto dy = getArg<float>(args, 2, 0.0f);
                currentCanvas->drawImage(img, dx, dy);
            } else if (numArgs == 5) {
                // drawImage(img, dx, dy, dWidth, dHeight)
                auto dx = getArg<float>(args, 1, 0.0f);
                auto dy = getArg<float>(args, 2, 0.0f);
                auto dw = getArg<float>(args, 3, 0.0f);
                auto dh = getArg<float>(args, 4, 0.0f);
                currentCanvas->drawImage(img, dx, dy, dw, dh);
            } else if (numArgs == 9) {
                // drawImage(img, sx, sy, sWidth, sHeight, dx, dy, dWidth, dHeight)
                auto sx = getArg<float>(args, 1, 0.0f);
                auto sy = getArg<float>(args, 2, 0.0f);
                auto sw = getArg<float>(args, 3, 0.0f);
                auto sh = getArg<float>(args, 4, 0.0f);
                auto dx = getArg<float>(args, 5, 0.0f);
                auto dy = getArg<float>(args, 6, 0.0f);
                auto dw = getArg<float>(args, 7, 0.0f);
                auto dh = getArg<float>(args, 8, 0.0f);
                currentCanvas->drawImage(img, sx, sy, sw, sh, dx, dy, dw, dh);
            }

            return c.undefined();
        });

        // Create pattern - returns pattern object
        registerFunc(ctx, "_canvas_createPattern", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto* imgInfo = args.empty() ? nullptr : args[0].getPrivateData<ImageInfo>();
            auto repeatStr = getArgStr(args, 1, "repeat");

            if (!imgInfo || !imgInfo->image) {
                return c.undefined();
            }

            auto* patternInfo = new PatternInfo();
            patternInfo->image = imgInfo;  // Store reference to image
            patternInfo->repeat = repeatStr;

            return createPatternObject(c, patternInfo);
        });

        // Set fill style to pattern
        registerFunc(ctx, "_canvas_setFillStylePattern", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (!currentCanvas) return c.undefined();

            auto* patInfo = args.empty() ? nullptr : args[0].getPrivateData<PatternInfo>();
            if (!patInfo || !patInfo->image || !patInfo->image->image) {
                return c.undefined();
            }

            PatternRepeat repeat = PatternRepeat::Repeat;
            if (patInfo->repeat == "repeat-x") repeat = PatternRepeat::RepeatX;
            else if (patInfo->repeat == "repeat-y") repeat = PatternRepeat::RepeatY;
            else if (patInfo->repeat == "no-repeat") repeat = PatternRepeat::NoRepeat;

            auto pattern = currentCanvas->createPattern(patInfo->image->image.get(), repeat);
            currentCanvas->setFillStyle(pattern);

            return c.undefined();
        });

        // Set stroke style to pattern
        registerFunc(ctx, "_canvas_setStrokeStylePattern", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (!currentCanvas) return c.undefined();

            auto* patInfo = args.empty() ? nullptr : args[0].getPrivateData<PatternInfo>();
            if (!patInfo || !patInfo->image || !patInfo->image->image) {
                return c.undefined();
            }

            PatternRepeat repeat = PatternRepeat::Repeat;
            if (patInfo->repeat == "repeat-x") repeat = PatternRepeat::RepeatX;
            else if (patInfo->repeat == "repeat-y") repeat = PatternRepeat::RepeatY;
            else if (patInfo->repeat == "no-repeat") repeat = PatternRepeat::NoRepeat;

            auto pattern = currentCanvas->createPattern(patInfo->image->image.get(), repeat);
            currentCanvas->setStrokeStyle(pattern);

            return c.undefined();
        });

        // Destroy pattern - no-op, GC handles cleanup via finalizer
        registerFunc(ctx, "_pattern_destroy", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
            return c.undefined();
        });
    }

#ifdef MGFX_HAS_SKPARAGRAPH
    // Helper to parse color from JS (supports "#RRGGBB", "#AARRGGBB", or number)
    static uint32_t parseColor(const std::string& colorStr, uint32_t defaultColor = 0xFFFFFFFF)
    {
        if (colorStr.empty())
            return defaultColor;

        if (colorStr[0] == '#') {
            std::string hex = colorStr.substr(1);
            if (hex.length() == 6) {
                // #RRGGBB -> add full alpha
                return 0xFF000000 | static_cast<uint32_t>(std::stoul(hex, nullptr, 16));
            } else if (hex.length() == 8) {
                // #AARRGGBB
                return static_cast<uint32_t>(std::stoul(hex, nullptr, 16));
            }
        }

        // Try as number
        try {
            return static_cast<uint32_t>(std::stoul(colorStr));
        } catch (...) {
            return defaultColor;
        }
    }

    void registerParagraphBindings()
    {
        auto& ctx = *jsContext;
        // === ParagraphBuilder ===

        // Create a new ParagraphBuilder with optional style config
        // Args: textAlign, textDirection, maxLines, ellipsis, lineHeightMultiplier
        registerFunc(ctx, "_paragraphBuilder_create", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            ParagraphStyleConfig config;

            // Parse textAlign
            auto align = getArgStr(args, 0, "left");
            if (align == "left") config.textAlign = ParagraphAlign::Left;
            else if (align == "right") config.textAlign = ParagraphAlign::Right;
            else if (align == "center") config.textAlign = ParagraphAlign::Center;
            else if (align == "justify") config.textAlign = ParagraphAlign::Justify;
            else if (align == "start") config.textAlign = ParagraphAlign::Start;
            else if (align == "end") config.textAlign = ParagraphAlign::End;

            // Parse textDirection
            auto dir = getArgStr(args, 1, "ltr");
            config.textDirection = (dir == "rtl") ? TextDirection::RightToLeft : TextDirection::LeftToRight;

            // maxLines (0 or negative = unlimited)
            auto maxLines = getArg<int>(args, 2, 0);
            config.maxLines = (maxLines > 0) ? static_cast<size_t>(maxLines) : SIZE_MAX;

            // ellipsis
            config.ellipsis = getArgStr(args, 3, "");

            // lineHeightMultiplier
            config.lineHeightMultiplier = getArg<float>(args, 4, 1.0f);

            return createParagraphBuilderObject(c, new ParagraphBuilder(config));
        });

        // Destroy a ParagraphBuilder - now a no-op, GC handles cleanup
        registerFunc(ctx, "_paragraphBuilder_destroy", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
            return c.undefined();
        });

        // Push a text style onto the style stack
        // Args: native, fontFamily, fontSize, color, bold, italic, decoration, decorationColor,
        //       letterSpacing, wordSpacing, backgroundColor
        registerFunc(ctx, "_paragraphBuilder_pushStyle", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto* builder = args.empty() ? nullptr : args[0].getPrivateData<ParagraphBuilder>();
            if (!builder)
                return c.undefined();

            TextStyleSpan style;
            style.fontFamily = getArgStr(args, 1, "sans-serif");
            style.fontSize = getArg<float>(args, 2, 14.0f);
            style.color = parseColor(getArgStr(args, 3, "#FFFFFFFF"));
            style.bold = getArg<bool>(args, 4, false);
            style.italic = getArg<bool>(args, 5, false);

            // Parse decoration flags
            auto decStr = getArgStr(args, 6, "none");
            style.decoration = TextDecoration::None;
            if (decStr.find("underline") != std::string::npos)
                style.decoration = style.decoration | TextDecoration::Underline;
            if (decStr.find("overline") != std::string::npos)
                style.decoration = style.decoration | TextDecoration::Overline;
            if (decStr.find("line-through") != std::string::npos)
                style.decoration = style.decoration | TextDecoration::LineThrough;

            style.decorationColor = parseColor(getArgStr(args, 7, "#FFFFFFFF"));
            style.letterSpacing = getArg<float>(args, 8, 0.0f);
            style.wordSpacing = getArg<float>(args, 9, 0.0f);
            style.backgroundColor = parseColor(getArgStr(args, 10, "#00000000"), 0x00000000);

            builder->pushStyle(style);
            return c.undefined();
        });

        // Pop the top style from the stack
        registerFunc(ctx, "_paragraphBuilder_pop", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (auto* builder = args.empty() ? nullptr : args[0].getPrivateData<ParagraphBuilder>()) {
                builder->pop();
            }
            return c.undefined();
        });

        // Add text to the paragraph
        registerFunc(ctx, "_paragraphBuilder_addText", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (auto* builder = args.empty() ? nullptr : args[0].getPrivateData<ParagraphBuilder>()) {
                auto text = getArgStr(args, 1, "");
                builder->addText(text);
            }
            return c.undefined();
        });

        // Build the paragraph (returns Paragraph object with private data)
        registerFunc(ctx, "_paragraphBuilder_build", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto* builder = args.empty() ? nullptr : args[0].getPrivateData<ParagraphBuilder>();
            if (!builder)
                return c.null();

            auto paragraph = builder->build();
            if (!paragraph)
                return c.null();

            return createParagraphObject(c, paragraph.release());
        });

        // Reset the builder for reuse
        registerFunc(ctx, "_paragraphBuilder_reset", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (auto* builder = args.empty() ? nullptr : args[0].getPrivateData<ParagraphBuilder>()) {
                builder->reset();
            }
            return c.undefined();
        });

        // === Paragraph ===

        // Destroy a Paragraph - now a no-op, GC handles cleanup
        registerFunc(ctx, "_paragraph_destroy", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
            return c.undefined();
        });

        // Layout the paragraph for a given width
        registerFunc(ctx, "_paragraph_layout", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (auto* paragraph = args.empty() ? nullptr : args[0].getPrivateData<Paragraph>()) {
                auto width = getArg<float>(args, 1, 0.0f);
                paragraph->layout(width);
            }
            return c.undefined();
        });

        // Paint the paragraph at position (x, y)
        registerFunc(ctx, "_paragraph_paint", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto* paragraph = args.empty() ? nullptr : args[0].getPrivateData<Paragraph>();
            if (paragraph && currentCanvas) {
                auto x = getArg<float>(args, 1, 0.0f);
                auto y = getArg<float>(args, 2, 0.0f);
                paragraph->paint(*currentCanvas, x, y);
            }
            return c.undefined();
        });

        // Get paragraph height (after layout)
        registerFunc(ctx, "_paragraph_getHeight", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (auto* paragraph = args.empty() ? nullptr : args[0].getPrivateData<Paragraph>()) {
                return c.number(paragraph->height());
            }
            return c.number(0);
        });

        // Get paragraph width (after layout)
        registerFunc(ctx, "_paragraph_getWidth", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (auto* paragraph = args.empty() ? nullptr : args[0].getPrivateData<Paragraph>()) {
                return c.number(paragraph->width());
            }
            return c.number(0);
        });

        // Get min intrinsic width
        registerFunc(ctx, "_paragraph_getMinIntrinsicWidth", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (auto* paragraph = args.empty() ? nullptr : args[0].getPrivateData<Paragraph>()) {
                return c.number(paragraph->minIntrinsicWidth());
            }
            return c.number(0);
        });

        // Get max intrinsic width
        registerFunc(ctx, "_paragraph_getMaxIntrinsicWidth", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (auto* paragraph = args.empty() ? nullptr : args[0].getPrivateData<Paragraph>()) {
                return c.number(paragraph->maxIntrinsicWidth());
            }
            return c.number(0);
        });

        // Get longest line width
        registerFunc(ctx, "_paragraph_getLongestLine", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (auto* paragraph = args.empty() ? nullptr : args[0].getPrivateData<Paragraph>()) {
                return c.number(paragraph->longestLine());
            }
            return c.number(0);
        });

        // Get alphabetic baseline
        registerFunc(ctx, "_paragraph_getAlphabeticBaseline", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (auto* paragraph = args.empty() ? nullptr : args[0].getPrivateData<Paragraph>()) {
                return c.number(paragraph->alphabeticBaseline());
            }
            return c.number(0);
        });

        // Get line count
        registerFunc(ctx, "_paragraph_getLineCount", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (auto* paragraph = args.empty() ? nullptr : args[0].getPrivateData<Paragraph>()) {
                return c.number(static_cast<int>(paragraph->lineCount()));
            }
            return c.number(0);
        });

        // Get line metrics (returns array of objects)
        registerFunc(ctx, "_paragraph_getLineMetrics", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto* paragraph = args.empty() ? nullptr : args[0].getPrivateData<Paragraph>();
            if (!paragraph) {
                return c.array();
            }

            auto metrics = paragraph->getLineMetrics();
            auto result = c.array();
            uint32_t idx = 0;

            for (const auto& m : metrics) {
                auto lineObj = c.object();
                lineObj.setProperty("ascent", c.number(m.ascent));
                lineObj.setProperty("descent", c.number(m.descent));
                lineObj.setProperty("height", c.number(m.height));
                lineObj.setProperty("width", c.number(m.width));
                lineObj.setProperty("left", c.number(m.left));
                lineObj.setProperty("startIndex", c.number(static_cast<int>(m.startIndex)));
                lineObj.setProperty("endIndex", c.number(static_cast<int>(m.endIndex)));
                result.setProperty(idx++, lineObj);
            }
            return result;
        });

        // Hit test - get character index at coordinate
        registerFunc(ctx, "_paragraph_getGlyphPositionAtCoordinate", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto* paragraph = args.empty() ? nullptr : args[0].getPrivateData<Paragraph>();
            if (paragraph) {
                auto x = getArg<float>(args, 1, 0.0f);
                auto y = getArg<float>(args, 2, 0.0f);
                return c.number(static_cast<int>(paragraph->getGlyphPositionAtCoordinate(x, y)));
            }
            return c.number(0);
        });

        // Register a custom font file for use with ParagraphBuilder
        // Args: path (relative to script), familyName
        // Returns: true on success, false on failure
        registerFunc(ctx, "_font_register", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto path = getArgStr(args, 0, "");
            auto familyName = getArgStr(args, 1, "");

            if (path.empty() || familyName.empty()) {
                return c.boolean(false);
            }

            if (!resourceManager) {
                mgfx::log::warn("[JS] Font registration failed: no ResourceManager available");
                return c.boolean(false);
            }

            // Resolve path relative to basePath
            std::filesystem::path fullPath;
            std::filesystem::path filePath(path);
            if (filePath.is_absolute()) {
                fullPath = filePath;
            } else {
                fullPath = basePath_ / filePath;
            }

            bool success = mgfx::ParagraphBuilder::registerFont(
                *resourceManager, fullPath.string(), familyName);

            if (!success) {
                mgfx::log::error("[JS] Failed to register font: {} as '{}'", fullPath.string(), familyName);
            }

            return c.boolean(success);
        });
    }
#endif // MGFX_HAS_SKPARAGRAPH

#ifdef MGFX_HAS_CLAY
    void registerClayBindings()
    {
        auto& ctx = *jsContext;
        // Initialize Clay
        registerFunc(ctx, "_clay_init", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            float width = getArg<float>(args, 0, 800.0f);
            float height = getArg<float>(args, 1, 600.0f);

            clayContext = std::make_unique<ClayContext>();
            clayRenderer = std::make_unique<ClayRenderer>();

            clayContext->setMeasureTextCallback([this](const char* text, int length, uint16_t /*fontId*/, uint16_t fontSize) {
                // Use same default as render code for consistency
                if (fontSize == 0) fontSize = 16;
                if (!currentCanvas) {
                    return std::make_pair(static_cast<float>(length) * fontSize * 0.6f, static_cast<float>(fontSize));
                }
                char fontBuf[64];
                snprintf(fontBuf, sizeof(fontBuf), "%dpx sans-serif", fontSize);
                currentCanvas->setFont(fontBuf);
                std::string str(text, length);
                auto metrics = currentCanvas->measureText(str.c_str());
                return std::make_pair(metrics.width, static_cast<float>(fontSize));
            });

            clayContext->initialize(width, height);
            return c.undefined();
        });

        registerFunc(ctx, "_clay_setDimensions", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (clayContext) clayContext->setDimensions(getArg<float>(args, 0, 800.0f), getArg<float>(args, 1, 600.0f));
            return c.undefined();
        });

        registerFunc(ctx, "_clay_setPointerState", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (clayContext) clayContext->setPointerState(getArg<float>(args, 0, 0.0f), getArg<float>(args, 1, 0.0f), getArg<bool>(args, 2, false));
            return c.undefined();
        });

        registerFunc(ctx, "_clay_beginLayout", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
            if (clayContext) clayContext->beginLayout();
            return c.undefined();
        });

        registerFunc(ctx, "_clay_endLayoutAndRender", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
            if (clayContext && clayRenderer && currentCanvas) {
                clayContext->endLayout();
                clayContext->render(*currentCanvas, *clayRenderer);
            }
            return c.undefined();
        });

        registerFunc(ctx, "_clay_openElement", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (!clayContext) return c.number(0);

            auto id = getArgStr(args, 0, "element");
            int index = getArg<int>(args, 1, 0);

            ClayLayout layout;
            if (auto* layoutObj = args[2]) {
                if (layoutObj->isObject()) {
                    if (layoutObj->hasObjectMember("width")) {
                        auto w = (*layoutObj)["width"];
                        if (w.isString()) {
                            std::string ws = w.toString();
                            if (ws == "grow") layout.width.type = ClaySizingType::Grow;
                            else if (ws == "fit") layout.width.type = ClaySizingType::Fit;
                        } else if (w.isFloat() || w.isInt()) {
                            layout.width.type = ClaySizingType::Fixed;
                            layout.width.value = static_cast<float>(w.getFloat64());
                        }
                    }
                    if (layoutObj->hasObjectMember("height")) {
                        auto h = (*layoutObj)["height"];
                        if (h.isString()) {
                            std::string hs = h.toString();
                            if (hs == "grow") layout.height.type = ClaySizingType::Grow;
                            else if (hs == "fit") layout.height.type = ClaySizingType::Fit;
                        } else if (h.isFloat() || h.isInt()) {
                            layout.height.type = ClaySizingType::Fixed;
                            layout.height.value = static_cast<float>(h.getFloat64());
                        }
                    }
                    if (layoutObj->hasObjectMember("padding")) {
                        auto p = static_cast<uint16_t>((*layoutObj)["padding"].getFloat64());
                        layout.padding = ClayPadding(p);
                    }
                    if (layoutObj->hasObjectMember("childGap")) {
                        layout.childGap = static_cast<uint16_t>((*layoutObj)["childGap"].getFloat64());
                    }
                    if (layoutObj->hasObjectMember("direction")) {
                        std::string dir = (*layoutObj)["direction"].toString();
                        if (dir == "column" || dir == "topToBottom") layout.direction = ClayLayoutDirection::TopToBottom;
                    }
                    if (layoutObj->hasObjectMember("alignX")) {
                        std::string ax = (*layoutObj)["alignX"].toString();
                        if (ax == "center") layout.alignX = ClayAlignX::Center;
                        else if (ax == "right") layout.alignX = ClayAlignX::Right;
                    }
                    if (layoutObj->hasObjectMember("alignY")) {
                        std::string ay = (*layoutObj)["alignY"].toString();
                        if (ay == "center") layout.alignY = ClayAlignY::Center;
                        else if (ay == "bottom") layout.alignY = ClayAlignY::Bottom;
                    }
                }
            }

            ClayRectConfig rect;
            bool hasRect = false;
            if (auto* rectObj = args[3]) {
                if (rectObj->isObject()) {
                    hasRect = true;
                    if (rectObj->hasObjectMember("color")) {
                        auto c = (*rectObj)["color"];
                        if (c.isArray() && c.size() >= 3) {
                            rect.color.r = static_cast<float>(c[0].getFloat64());
                            rect.color.g = static_cast<float>(c[1].getFloat64());
                            rect.color.b = static_cast<float>(c[2].getFloat64());
                            rect.color.a = c.size() >= 4 ? static_cast<float>(c[3].getFloat64()) : 255.0f;
                        }
                    }
                    if (rectObj->hasObjectMember("cornerRadius")) {
                        float r = static_cast<float>((*rectObj)["cornerRadius"].getFloat64());
                        rect.cornerRadius = ClayCornerRadius(r);
                    }
                }
            }

            uint32_t elemId = clayContext->openElement(id.c_str(), index, layout, hasRect ? &rect : nullptr);
            return c.number(static_cast<int32_t>(elemId));
        });

        registerFunc(ctx, "_clay_closeElement", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
            if (clayContext) clayContext->closeElement();
            return c.undefined();
        });

        registerFunc(ctx, "_clay_text", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (!clayContext) return c.undefined();

            auto text = getArgStr(args, 0, "");
            ClayTextConfig config;

            if (auto* configObj = args[1]) {
                if (configObj->isObject()) {
                    if (configObj->hasObjectMember("color")) {
                        auto c = (*configObj)["color"];
                        if (c.isArray() && c.size() >= 3) {
                            config.color.r = static_cast<float>(c[0].getFloat64());
                            config.color.g = static_cast<float>(c[1].getFloat64());
                            config.color.b = static_cast<float>(c[2].getFloat64());
                            config.color.a = c.size() >= 4 ? static_cast<float>(c[3].getFloat64()) : 255.0f;
                        }
                    }
                    if (configObj->hasObjectMember("fontSize")) {
                        config.fontSize = static_cast<uint16_t>((*configObj)["fontSize"].getFloat64());
                    }
                }
            }

            clayContext->text(text.c_str(), config);
            return c.undefined();
        });

        registerFunc(ctx, "_clay_isHovered", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
            return c.boolean(clayContext ? clayContext->isHovered() : false);
        });

        registerFunc(ctx, "_clay_setDebugEnabled", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (clayContext) clayContext->setDebugEnabled(getArg<bool>(args, 0, false));
            return c.undefined();
        });
    }
#endif // MGFX_HAS_CLAY

#ifdef MGFX_HAS_CAMERA
    void registerCameraBindings()
    {
        auto& ctx = *jsContext;
        // Enumerate available cameras
        registerFunc(ctx, "_camera_enumerate", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
            auto cameraList = Camera::enumerate();
            auto result = c.array();
            uint32_t idx = 0;
            for (const auto& cam : cameraList) {
                auto camObj = c.object();
                camObj.setProperty("id", c.number(static_cast<double>(cam.id)));
                camObj.setProperty("name", c.string(cam.name));
                result.setProperty(idx++, camObj);
            }
            return result;
        });

        // Create a camera object - returns JS object with private data
        registerFunc(ctx, "_camera_create", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
            auto* info = new CameraInfo();
            info->camera = std::make_unique<Camera>();
            return createCameraObject(c, info);
        });

        // Open camera by device ID
        registerFunc(ctx, "_camera_open", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto* info = args.empty() ? nullptr : args[0].getPrivateData<CameraInfo>();
            if (!info || !info->camera) {
                return c.boolean(false);
            }
            auto deviceId = getArg<int>(args, 1, 0);
            return c.boolean(info->camera->open(static_cast<SDL_CameraID>(deviceId)));
        });

        // Close camera
        registerFunc(ctx, "_camera_close", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto* info = args.empty() ? nullptr : args[0].getPrivateData<CameraInfo>();
            if (info && info->camera) {
                info->camera->close();
                info->currentFrame = nullptr;
                info->width = 0;
                info->height = 0;
            }
            return c.undefined();
        });

        // Destroy is now a no-op - GC handles cleanup via finalizer
        registerFunc(ctx, "_camera_destroy", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
            return c.undefined();
        });

        // Check if camera permission is approved
        registerFunc(ctx, "_camera_isApproved", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto* info = args.empty() ? nullptr : args[0].getPrivateData<CameraInfo>();
            if (!info || !info->camera) {
                return c.boolean(false);
            }
            return c.boolean(info->camera->permissionState() == Camera::PermissionState::Approved);
        });

        // Get camera permission state
        registerFunc(ctx, "_camera_permissionState", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto* info = args.empty() ? nullptr : args[0].getPrivateData<CameraInfo>();
            if (!info || !info->camera) {
                return c.string("denied");
            }
            switch (info->camera->permissionState()) {
                case Camera::PermissionState::Pending: return c.string("pending");
                case Camera::PermissionState::Approved: return c.string("approved");
                case Camera::PermissionState::Denied:
                default: return c.string("denied");
            }
        });

        // Get camera width
        registerFunc(ctx, "_camera_getWidth", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto* info = args.empty() ? nullptr : args[0].getPrivateData<CameraInfo>();
            if (info) {
                return c.number(info->width);
            }
            return c.number(0);
        });

        // Get camera height
        registerFunc(ctx, "_camera_getHeight", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto* info = args.empty() ? nullptr : args[0].getPrivateData<CameraInfo>();
            if (info) {
                return c.number(info->height);
            }
            return c.number(0);
        });

        // Update camera frame - acquires frame and converts to SkImage
        // Returns true if we have valid frame data to draw (even if not new)
        registerFunc(ctx, "_camera_updateFrame", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto* info = args.empty() ? nullptr : args[0].getPrivateData<CameraInfo>();
            if (!info || !info->camera) {
                return c.boolean(false);
            }

            // Check permission
            if (info->camera->permissionState() != Camera::PermissionState::Approved) {
                return c.boolean(false);
            }

            // Get device and queue from window
            if (!window) return c.boolean(false);
            WGPUDevice device = window->device();
            WGPUQueue queue = window->queue();
            if (!device || !queue) {
                return c.boolean(false);
            }

            // Try to update WebGPU texture from camera (may fail if no new frame)
            info->camera->updateTexture(device, queue);

            // Check if we have a valid texture (from this or previous frame)
            WGPUTexture tex = info->camera->texture();
            if (!tex) {
                return c.boolean(false);
            }

            // Always re-wrap the texture as SkImage each frame
            // (Graphite may invalidate the wrapper between frames)
            auto* recorder = window->graphiteRecorder();
            if (!recorder) {
                return c.boolean(false);
            }

            auto backendTex = skgpu::graphite::BackendTextures::MakeDawn(tex);
            if (!backendTex.isValid()) {
                return c.boolean(false);
            }

            info->currentFrame = SkImages::WrapTexture(
                recorder->recorder(),
                backendTex,
                kBGRA_8888_SkColorType,
                kPremul_SkAlphaType,
                SkColorSpace::MakeSRGB()
            );

            info->width = info->camera->width();
            info->height = info->camera->height();

            return c.boolean(info->currentFrame != nullptr);
        });

        // Draw camera frame - draws to current canvas
        registerFunc(ctx, "_camera_drawImage", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (!currentCanvas) return c.undefined();

            auto* info = args.empty() ? nullptr : args[0].getPrivateData<CameraInfo>();
            if (!info || !info->currentFrame) {
                return c.undefined();
            }

            auto* img = info->currentFrame.get();
            auto numArgs = args.size();

            if (numArgs == 3) {
                // drawImage(camera, dx, dy)
                auto dx = getArg<float>(args, 1, 0.0f);
                auto dy = getArg<float>(args, 2, 0.0f);
                currentCanvas->drawImage(img, dx, dy);
            } else if (numArgs == 5) {
                // drawImage(camera, dx, dy, dWidth, dHeight)
                auto dx = getArg<float>(args, 1, 0.0f);
                auto dy = getArg<float>(args, 2, 0.0f);
                auto dw = getArg<float>(args, 3, 0.0f);
                auto dh = getArg<float>(args, 4, 0.0f);
                currentCanvas->drawImage(img, dx, dy, dw, dh);
            } else if (numArgs == 9) {
                // drawImage(camera, sx, sy, sWidth, sHeight, dx, dy, dWidth, dHeight)
                auto sx = getArg<float>(args, 1, 0.0f);
                auto sy = getArg<float>(args, 2, 0.0f);
                auto sw = getArg<float>(args, 3, 0.0f);
                auto sh = getArg<float>(args, 4, 0.0f);
                auto dx = getArg<float>(args, 5, 0.0f);
                auto dy = getArg<float>(args, 6, 0.0f);
                auto dw = getArg<float>(args, 7, 0.0f);
                auto dh = getArg<float>(args, 8, 0.0f);
                currentCanvas->drawImage(img, sx, sy, sw, sh, dx, dy, dw, dh);
            }

            return c.undefined();
        });

        // Get camera frame as shader for use with RuntimeShader
        // Returns a RawShader object for use as child shader
        registerFunc(ctx, "_camera_makeShader", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto* info = args.empty() ? nullptr : args[0].getPrivateData<CameraInfo>();
            if (!info || !info->currentFrame) {
                return c.null();
            }

            // Create shader from the camera image (samples at pixel coordinates)
            auto imgShader = info->currentFrame->makeShader(
                SkTileMode::kClamp,
                SkTileMode::kClamp,
                SkSamplingOptions(SkFilterMode::kLinear)
            );

            if (!imgShader) {
                return c.null();
            }

            // Create RawShader object for use as child shader
            auto* rawInfo = new RawShaderInfo();
            rawInfo->shader = imgShader;
            return createRawShaderObject(c, rawInfo);
        });
    }
#endif // MGFX_HAS_CAMERA

#ifdef MGFX_HAS_SFX
    void registerSfxBindings()
    {
        auto& ctx = *jsContext;
        // Initialize the sound effects engine lazily
        registerFunc(ctx, "_sfx_init", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
            if (!sfxEngine) {
                sfxEngine = std::make_unique<SfxEngine>();
            }
            return c.boolean(sfxEngine && sfxEngine->isValid());
        });

        // Load a WAV file - returns JS object with private data
        // Supports res:// paths (via ResourceManager) and filesystem paths
        registerFunc(ctx, "_sfx_load", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto path = getArgStr(args, 0, "");
            if (path.empty()) return c.undefined();

            // Ensure engine is initialized
            if (!sfxEngine) {
                sfxEngine = std::make_unique<SfxEngine>();
            }
            if (!sfxEngine->isValid()) return c.undefined();

            std::unique_ptr<SoundEffect> sfx;

            // Check for res:// prefix - use ResourceManager
            if (path.substr(0, 6) == "res://" && resourceManager) {
                sfx = sfxEngine->loadAudio(*resourceManager, path);
            } else {
                // Resolve path relative to script base path
                std::filesystem::path fullPath = path;
                if (!fullPath.is_absolute()) {
                    fullPath = basePath_ / path;
                }
                sfx = sfxEngine->loadAudio(fullPath.string());
            }

            if (!sfx || !sfx->isValid()) {
                return c.undefined();
            }

            return createSoundObject(c, sfx.release());
        });

        // Play a sound
        registerFunc(ctx, "_sfx_play", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto* sfx = args.empty() ? nullptr : args[0].getPrivateData<SoundEffect>();
            auto volume = getArg<double>(args, 1, 1.0);
            if (sfxEngine && sfx) {
                sfxEngine->play(sfx, static_cast<float>(volume));
            }
            return c.undefined();
        });

        // Check if a sound is valid
        registerFunc(ctx, "_sfx_isValid", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto* sfx = args.empty() ? nullptr : args[0].getPrivateData<SoundEffect>();
            if (sfx) {
                return c.boolean(sfx->isValid());
            }
            return c.boolean(false);
        });

        // Get sound duration
        registerFunc(ctx, "_sfx_duration", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto* sfx = args.empty() ? nullptr : args[0].getPrivateData<SoundEffect>();
            if (sfx) {
                return c.number(sfx->duration());
            }
            return c.number(0);
        });

        // Set master volume
        registerFunc(ctx, "_sfx_setMasterVolume", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto volume = getArg<double>(args, 0, 1.0);
            if (sfxEngine) {
                sfxEngine->setMasterVolume(static_cast<float>(volume));
            }
            return c.undefined();
        });

        // Get master volume
        registerFunc(ctx, "_sfx_getMasterVolume", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
            if (sfxEngine) {
                return c.number(sfxEngine->masterVolume());
            }
            return c.number(1.0);
        });

        // Stop all sounds
        registerFunc(ctx, "_sfx_stopAll", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
            if (sfxEngine) {
                sfxEngine->stopAll();
            }
            return c.undefined();
        });

        // Unload a sound - now a no-op, GC handles cleanup via finalizer
        registerFunc(ctx, "_sfx_unload", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
            return c.undefined();
        });

        // Get last error
        registerFunc(ctx, "_sfx_lastError", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
            if (sfxEngine) {
                return c.string(sfxEngine->lastError());
            }
            return c.string("Not initialized");
        });
    }
#endif // MGFX_HAS_SFX

#ifdef MGFX_HAS_GRAPHITE
    void registerPostProcessBindings()
    {
        auto& ctx = *jsContext;
        // Initialize/get post-processing pipeline
        // This creates the pipeline lazily on first use
        registerFunc(ctx, "_postprocess_init", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
            if (!window) return c.boolean(false);

            if (!postProcessPipeline) {
                postProcessPipeline = PostProcessPipeline::Create(
                    window->device(),
                    window->queue(),
                    window->pixelWidth(),
                    window->pixelHeight(),
                    window->surfaceFormat()
                );
                if (postProcessPipeline) {
                    window->setPostProcessPipeline(postProcessPipeline.get());
                }
            }
            return c.boolean(postProcessPipeline != nullptr);
        });

        // Check if post-processing is available
        registerFunc(ctx, "_postprocess_isAvailable", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
            return c.boolean(postProcessPipeline != nullptr);
        });

        // Enable/disable the entire pipeline
        registerFunc(ctx, "_postprocess_setEnabled", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto enabled = getArg<bool>(args, 0, true);
            if (postProcessPipeline) {
                postProcessPipeline->setEnabled(enabled);
            }
            return c.undefined();
        });

        // Get enabled state
        registerFunc(ctx, "_postprocess_isEnabled", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
            if (postProcessPipeline) {
                return c.boolean(postProcessPipeline->isEnabled());
            }
            return c.boolean(false);
        });

        // Add effect by name with optional parameters
        registerFunc(ctx, "_postprocess_addEffect", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto name = getArgStr(args, 0, "");
            if (name.empty()) return c.boolean(false);

            // Auto-initialize pipeline if needed
            if (!postProcessPipeline && window) {
                postProcessPipeline = PostProcessPipeline::Create(
                    window->device(),
                    window->queue(),
                    window->pixelWidth(),
                    window->pixelHeight(),
                    window->surfaceFormat()
                );
                if (postProcessPipeline) {
                    window->setPostProcessPipeline(postProcessPipeline.get());
                }
            }

            if (!postProcessPipeline) return c.boolean(false);

            // Check if effect already exists
            if (postProcessPipeline->getEffect(name)) {
                return c.boolean(true); // Already exists
            }

            auto effect = createEffect(name);
            if (!effect) return c.boolean(false);

            // Apply initial parameters if provided
            // Note: jsengine doesn't support object iteration, so params must be set individually
            // via _postprocess_setParam after adding the effect
            (void)args; // Suppress unused warning

            postProcessPipeline->addEffect(std::move(effect));
            return c.boolean(true);
        });

        // Remove effect by name
        registerFunc(ctx, "_postprocess_removeEffect", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto name = getArgStr(args, 0, "");
            if (!name.empty() && postProcessPipeline) {
                postProcessPipeline->removeEffect(name);
            }
            return c.undefined();
        });

        // Clear all effects
        registerFunc(ctx, "_postprocess_clearEffects", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
            if (postProcessPipeline) {
                postProcessPipeline->clearEffects();
            }
            return c.undefined();
        });

        // Set effect parameter (float)
        registerFunc(ctx, "_postprocess_setEffectParam", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto effectName = getArgStr(args, 0, "");
            auto paramName = getArgStr(args, 1, "");
            auto value = getArg<double>(args, 2, 0.0);

            if (!effectName.empty() && !paramName.empty() && postProcessPipeline) {
                auto* effect = postProcessPipeline->getEffect(effectName);
                if (effect) {
                    effect->setFloat(paramName, static_cast<float>(value));
                }
            }
            return c.undefined();
        });

        // Enable/disable specific effect
        registerFunc(ctx, "_postprocess_setEffectEnabled", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto effectName = getArgStr(args, 0, "");
            auto enabled = getArg<bool>(args, 1, true);

            if (!effectName.empty() && postProcessPipeline) {
                auto* effect = postProcessPipeline->getEffect(effectName);
                if (effect) {
                    effect->setEnabled(enabled);
                }
            }
            return c.undefined();
        });

        // Check if effect is enabled
        registerFunc(ctx, "_postprocess_isEffectEnabled", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto effectName = getArgStr(args, 0, "");

            if (!effectName.empty() && postProcessPipeline) {
                auto* effect = postProcessPipeline->getEffect(effectName);
                if (effect) {
                    return c.boolean(effect->isEnabled());
                }
            }
            return c.boolean(false);
        });

        // Set animation time (for animated effects like CRT flicker, film grain)
        registerFunc(ctx, "_postprocess_setTime", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto time = getArg<double>(args, 0, 0.0);
            if (window) {
                window->setPostProcessTime(static_cast<float>(time));
            }
            return c.undefined();
        });

        // Get list of available effect names
        registerFunc(ctx, "_postprocess_getAvailableEffects", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
            auto result = c.array();
            result.setProperty(0u, c.string("vignette"));
            result.setProperty(1u, c.string("pixelate"));
            result.setProperty(2u, c.string("chromatic"));
            result.setProperty(3u, c.string("colorgrade"));
            result.setProperty(4u, c.string("crt"));
            result.setProperty(5u, c.string("filmgrain"));
            result.setProperty(6u, c.string("bloom"));
            return result;
        });

        // Get list of active effects
        registerFunc(ctx, "_postprocess_getActiveEffects", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
            auto result = c.array();
            if (postProcessPipeline) {
                uint32_t idx = 0;
                for (const auto& effect : postProcessPipeline->effects()) {
                    result.setProperty(idx++, c.string(effect->name()));
                }
            }
            return result;
        });

        // Set the effective resolution for effects (for when canvas is smaller than window)
        registerFunc(ctx, "_postprocess_setResolution", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto width = getArg<int>(args, 0, 0);
            auto height = getArg<int>(args, 1, 0);
            if (postProcessPipeline && width > 0 && height > 0) {
                postProcessPipeline->setEffectResolution(width, height);
            }
            return c.undefined();
        });
    }

    // Overlay canvas bindings - mirrors Canvas2D API but renders after post-processing
    void registerOverlayCanvasBindings()
    {
        auto& ctx = *jsContext;
        // State
        registerFunc(ctx, "_overlay_save", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
            if (overlayCanvas) overlayCanvas->save();
            return c.undefined();
        });

        registerFunc(ctx, "_overlay_restore", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
            if (overlayCanvas) overlayCanvas->restore();
            return c.undefined();
        });

        // Transform
        registerFunc(ctx, "_overlay_scale", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (overlayCanvas) {
                overlayCanvas->scale(getArg<float>(args, 0, 1.0f), getArg<float>(args, 1, 1.0f));
            }
            return c.undefined();
        });

        registerFunc(ctx, "_overlay_rotate", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (overlayCanvas) {
                overlayCanvas->rotate(getArg<float>(args, 0, 0.0f));
            }
            return c.undefined();
        });

        registerFunc(ctx, "_overlay_translate", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (overlayCanvas) {
                overlayCanvas->translate(getArg<float>(args, 0, 0.0f), getArg<float>(args, 1, 0.0f));
            }
            return c.undefined();
        });

        registerFunc(ctx, "_overlay_resetTransform", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
            if (overlayCanvas) overlayCanvas->resetTransform();
            return c.undefined();
        });

        // Drawing rectangles
        registerFunc(ctx, "_overlay_clearRect", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (overlayCanvas) {
                overlayCanvas->clearRect(
                    getArg<float>(args, 0, 0.0f), getArg<float>(args, 1, 0.0f),
                    getArg<float>(args, 2, 0.0f), getArg<float>(args, 3, 0.0f));
            }
            return c.undefined();
        });

        registerFunc(ctx, "_overlay_fillRect", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (overlayCanvas) {
                overlayCanvas->fillRect(
                    getArg<float>(args, 0, 0.0f), getArg<float>(args, 1, 0.0f),
                    getArg<float>(args, 2, 0.0f), getArg<float>(args, 3, 0.0f));
            }
            return c.undefined();
        });

        registerFunc(ctx, "_overlay_strokeRect", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (overlayCanvas) {
                overlayCanvas->strokeRect(
                    getArg<float>(args, 0, 0.0f), getArg<float>(args, 1, 0.0f),
                    getArg<float>(args, 2, 0.0f), getArg<float>(args, 3, 0.0f));
            }
            return c.undefined();
        });

        // Path operations
        registerFunc(ctx, "_overlay_beginPath", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
            if (overlayCanvas) overlayCanvas->beginPath();
            return c.undefined();
        });

        registerFunc(ctx, "_overlay_closePath", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
            if (overlayCanvas) overlayCanvas->closePath();
            return c.undefined();
        });

        registerFunc(ctx, "_overlay_moveTo", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (overlayCanvas) {
                overlayCanvas->moveTo(getArg<float>(args, 0, 0.0f), getArg<float>(args, 1, 0.0f));
            }
            return c.undefined();
        });

        registerFunc(ctx, "_overlay_lineTo", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (overlayCanvas) {
                overlayCanvas->lineTo(getArg<float>(args, 0, 0.0f), getArg<float>(args, 1, 0.0f));
            }
            return c.undefined();
        });

        registerFunc(ctx, "_overlay_arc", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (overlayCanvas) {
                overlayCanvas->arc(
                    getArg<float>(args, 0, 0.0f), getArg<float>(args, 1, 0.0f),
                    getArg<float>(args, 2, 0.0f),
                    getArg<float>(args, 3, 0.0f), getArg<float>(args, 4, 0.0f),
                    getArg<bool>(args, 5, false));
            }
            return c.undefined();
        });

        registerFunc(ctx, "_overlay_rect", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (overlayCanvas) {
                overlayCanvas->rect(
                    getArg<float>(args, 0, 0.0f), getArg<float>(args, 1, 0.0f),
                    getArg<float>(args, 2, 0.0f), getArg<float>(args, 3, 0.0f));
            }
            return c.undefined();
        });

        registerFunc(ctx, "_overlay_roundRect", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (overlayCanvas) {
                overlayCanvas->roundRect(
                    getArg<float>(args, 0, 0.0f), getArg<float>(args, 1, 0.0f),
                    getArg<float>(args, 2, 0.0f), getArg<float>(args, 3, 0.0f),
                    getArg<float>(args, 4, 0.0f));
            }
            return c.undefined();
        });

        // Fill and stroke
        registerFunc(ctx, "_overlay_fill", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
            if (overlayCanvas) overlayCanvas->fill();
            return c.undefined();
        });

        registerFunc(ctx, "_overlay_stroke", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
            if (overlayCanvas) overlayCanvas->stroke();
            return c.undefined();
        });

        // Text
        registerFunc(ctx, "_overlay_fillText", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (overlayCanvas) {
                auto text = getArgStr(args, 0, "");
                overlayCanvas->fillText(
                    text.c_str(),
                    getArg<float>(args, 1, 0.0f), getArg<float>(args, 2, 0.0f));
            }
            return c.undefined();
        });

        registerFunc(ctx, "_overlay_strokeText", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (overlayCanvas) {
                auto text = getArgStr(args, 0, "");
                overlayCanvas->strokeText(
                    text.c_str(),
                    getArg<float>(args, 1, 0.0f), getArg<float>(args, 2, 0.0f));
            }
            return c.undefined();
        });

        registerFunc(ctx, "_overlay_measureText", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (overlayCanvas) {
                auto text = getArgStr(args, 0, "");
                auto metrics = overlayCanvas->measureText(text.c_str());
                auto result = c.object();
                result.setProperty("width", c.number(metrics.width));
                return result;
            }
            return c.undefined();
        });

        // Style setters
        registerFunc(ctx, "_overlay_setFillStyle", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (overlayCanvas) {
                auto color = getArgStr(args, 0, "#000000");
                overlayCanvas->setFillStyle(color.c_str());
            }
            return c.undefined();
        });

        registerFunc(ctx, "_overlay_setStrokeStyle", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (overlayCanvas) {
                auto color = getArgStr(args, 0, "#000000");
                overlayCanvas->setStrokeStyle(color.c_str());
            }
            return c.undefined();
        });

        registerFunc(ctx, "_overlay_setLineWidth", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (overlayCanvas) {
                overlayCanvas->setLineWidth(getArg<float>(args, 0, 1.0f));
            }
            return c.undefined();
        });

        registerFunc(ctx, "_overlay_setLineCap", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (overlayCanvas) {
                auto cap = getArgStr(args, 0, "butt");
                LineCap lineCap = LineCap::Butt;
                if (cap == "round") lineCap = LineCap::Round;
                else if (cap == "square") lineCap = LineCap::Square;
                overlayCanvas->setLineCap(lineCap);
            }
            return c.undefined();
        });

        registerFunc(ctx, "_overlay_setLineJoin", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (overlayCanvas) {
                auto join = getArgStr(args, 0, "miter");
                LineJoin lineJoin = LineJoin::Miter;
                if (join == "round") lineJoin = LineJoin::Round;
                else if (join == "bevel") lineJoin = LineJoin::Bevel;
                overlayCanvas->setLineJoin(lineJoin);
            }
            return c.undefined();
        });

        registerFunc(ctx, "_overlay_setFont", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (overlayCanvas) {
                auto font = getArgStr(args, 0, "10px sans-serif");
                overlayCanvas->setFont(font.c_str());
            }
            return c.undefined();
        });

        registerFunc(ctx, "_overlay_setTextAlign", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (overlayCanvas) {
                auto align = getArgStr(args, 0, "start");
                TextAlign textAlign = TextAlign::Start;
                if (align == "left") textAlign = TextAlign::Left;
                else if (align == "right") textAlign = TextAlign::Right;
                else if (align == "center") textAlign = TextAlign::Center;
                else if (align == "end") textAlign = TextAlign::End;
                overlayCanvas->setTextAlign(textAlign);
            }
            return c.undefined();
        });

        registerFunc(ctx, "_overlay_setTextBaseline", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (overlayCanvas) {
                auto baseline = getArgStr(args, 0, "alphabetic");
                TextBaseline textBaseline = TextBaseline::Alphabetic;
                if (baseline == "top") textBaseline = TextBaseline::Top;
                else if (baseline == "hanging") textBaseline = TextBaseline::Hanging;
                else if (baseline == "middle") textBaseline = TextBaseline::Middle;
                else if (baseline == "ideographic") textBaseline = TextBaseline::Ideographic;
                else if (baseline == "bottom") textBaseline = TextBaseline::Bottom;
                overlayCanvas->setTextBaseline(textBaseline);
            }
            return c.undefined();
        });

        registerFunc(ctx, "_overlay_setGlobalAlpha", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (overlayCanvas) {
                overlayCanvas->setGlobalAlpha(getArg<float>(args, 0, 1.0f));
            }
            return c.undefined();
        });

        registerFunc(ctx, "_overlay_setGlobalCompositeOperation", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (overlayCanvas) {
                auto op = getArgStr(args, 0, "source-over");
                CompositeOperation compOp = CompositeOperation::SourceOver;
                if (op == "source-atop") compOp = CompositeOperation::SourceAtop;
                else if (op == "source-in") compOp = CompositeOperation::SourceIn;
                else if (op == "source-out") compOp = CompositeOperation::SourceOut;
                else if (op == "destination-over") compOp = CompositeOperation::DestinationOver;
                else if (op == "destination-atop") compOp = CompositeOperation::DestinationAtop;
                else if (op == "destination-in") compOp = CompositeOperation::DestinationIn;
                else if (op == "destination-out") compOp = CompositeOperation::DestinationOut;
                else if (op == "lighter") compOp = CompositeOperation::Lighter;
                else if (op == "copy") compOp = CompositeOperation::Copy;
                else if (op == "xor") compOp = CompositeOperation::Xor;
                else if (op == "multiply") compOp = CompositeOperation::Multiply;
                else if (op == "screen") compOp = CompositeOperation::Screen;
                else if (op == "overlay") compOp = CompositeOperation::Overlay;
                else if (op == "darken") compOp = CompositeOperation::Darken;
                else if (op == "lighten") compOp = CompositeOperation::Lighten;
                else if (op == "color-dodge") compOp = CompositeOperation::ColorDodge;
                else if (op == "color-burn") compOp = CompositeOperation::ColorBurn;
                else if (op == "hard-light") compOp = CompositeOperation::HardLight;
                else if (op == "soft-light") compOp = CompositeOperation::SoftLight;
                else if (op == "difference") compOp = CompositeOperation::Difference;
                else if (op == "exclusion") compOp = CompositeOperation::Exclusion;
                else if (op == "hue") compOp = CompositeOperation::Hue;
                else if (op == "saturation") compOp = CompositeOperation::Saturation;
                else if (op == "color") compOp = CompositeOperation::Color;
                else if (op == "luminosity") compOp = CompositeOperation::Luminosity;
                overlayCanvas->setGlobalCompositeOperation(compOp);
            }
            return c.undefined();
        });

        registerFunc(ctx, "_overlay_setShadowColor", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (overlayCanvas) {
                auto color = getArgStr(args, 0, "transparent");
                overlayCanvas->setShadowColor(color.c_str());
            }
            return c.undefined();
        });

        registerFunc(ctx, "_overlay_setShadowBlur", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (overlayCanvas) {
                overlayCanvas->setShadowBlur(getArg<float>(args, 0, 0.0f));
            }
            return c.undefined();
        });

        registerFunc(ctx, "_overlay_setShadowOffsetX", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (overlayCanvas) {
                overlayCanvas->setShadowOffsetX(getArg<float>(args, 0, 0.0f));
            }
            return c.undefined();
        });

        registerFunc(ctx, "_overlay_setShadowOffsetY", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            if (overlayCanvas) {
                overlayCanvas->setShadowOffsetY(getArg<float>(args, 0, 0.0f));
            }
            return c.undefined();
        });
    }

    void registerFrameCaptureBindings()
    {
        auto& ctx = *jsContext;
        // Create a FrameCapture object - returns JS object with private data
        registerFunc(ctx, "_framecapture_create", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto windowId = getArg<int>(args, 0, 0);
            (void)windowId;  // TODO: Support multi-window when context is available

            if (!window) return c.null();

            auto* info = new FrameCaptureInfo();
            if (context) {
                info->capture = std::make_unique<FrameCapture>(*context, window);
            } else {
                info->capture = std::make_unique<FrameCapture>(window);
            }
            return createFrameCaptureObject(c, info);
        });

        // Destroy a FrameCapture object - now a no-op, GC handles cleanup
        registerFunc(ctx, "_framecapture_destroy", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
            return c.undefined();
        });

        // Request a frame capture (async)
        registerFunc(ctx, "_framecapture_request", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto* info = args.empty() ? nullptr : args[0].getPrivateData<FrameCaptureInfo>();
            if (!info || !info->capture) {
                return c.boolean(false);
            }

            // Parse optional region
            ScreenshotRegion region;
            if (args.size() > 1 && args[1].isObject()) {
                auto regionObj = args[1];
                if (regionObj.hasProperty("x")) {
                    region.x = static_cast<int>(regionObj.getProperty("x").toNumber());
                    region.y = static_cast<int>(regionObj.getProperty("y").toNumber());
                    region.w = static_cast<int>(regionObj.getProperty("w").toNumber());
                    region.h = static_cast<int>(regionObj.getProperty("h").toNumber());
                    region.valid = region.w > 0 && region.h > 0;
                }
            }

            info->capture->requestCapture(region);
            return c.boolean(true);
        });

        // Check if capture is pending
        registerFunc(ctx, "_framecapture_isPending", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto* info = args.empty() ? nullptr : args[0].getPrivateData<FrameCaptureInfo>();
            if (!info || !info->capture) {
                return c.boolean(false);
            }
            return c.boolean(info->capture->isPending());
        });

        // Check if captured data is ready
        registerFunc(ctx, "_framecapture_isReady", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto* info = args.empty() ? nullptr : args[0].getPrivateData<FrameCaptureInfo>();
            if (!info || !info->capture) {
                return c.boolean(false);
            }
            return c.boolean(info->capture->isReady());
        });

        // Clear ready state (must call before next capture)
        registerFunc(ctx, "_framecapture_clearReady", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto* info = args.empty() ? nullptr : args[0].getPrivateData<FrameCaptureInfo>();
            if (info && info->capture) {
                info->capture->clearReady();
            }
            return c.undefined();
        });

        // Get captured frame width
        registerFunc(ctx, "_framecapture_getWidth", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto* info = args.empty() ? nullptr : args[0].getPrivateData<FrameCaptureInfo>();
            if (info && info->capture) {
                return c.number(info->capture->getWidth());
            }
            return c.number(0);
        });

        // Get captured frame height
        registerFunc(ctx, "_framecapture_getHeight", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto* info = args.empty() ? nullptr : args[0].getPrivateData<FrameCaptureInfo>();
            if (info && info->capture) {
                return c.number(info->capture->getHeight());
            }
            return c.number(0);
        });

        // Get bytes per row (for manual buffer processing)
        registerFunc(ctx, "_framecapture_getBytesPerRow", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto* info = args.empty() ? nullptr : args[0].getPrivateData<FrameCaptureInfo>();
            if (info && info->capture) {
                return c.number(static_cast<int>(info->capture->getBytesPerRow()));
            }
            return c.number(0);
        });

        // Save captured frame to file
        registerFunc(ctx, "_framecapture_saveToFile", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto* info = args.empty() ? nullptr : args[0].getPrivateData<FrameCaptureInfo>();
            auto path = getArgStr(args, 1, "");
            auto quality = getArg<int>(args, 2, 90);

            if (!info || !info->capture || path.empty()) {
                return c.boolean(false);
            }

            // Parse optional region
            ScreenshotRegion region;
            if (args.size() > 3 && args[3].isObject()) {
                auto regionObj = args[3];
                if (regionObj.hasProperty("x")) {
                    region.x = static_cast<int>(regionObj.getProperty("x").toNumber());
                    region.y = static_cast<int>(regionObj.getProperty("y").toNumber());
                    region.w = static_cast<int>(regionObj.getProperty("w").toNumber());
                    region.h = static_cast<int>(regionObj.getProperty("h").toNumber());
                    region.valid = region.w > 0 && region.h > 0;
                }
            }

            info->capture->captureToFile(path, quality, region);
            return c.boolean(true);
        });

        // Get captured frame as base64 data URL (PNG or JPEG)
        // This returns null if not ready, or the data URL string if ready
        registerFunc(ctx, "_framecapture_getDataURL", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto* info = args.empty() ? nullptr : args[0].getPrivateData<FrameCaptureInfo>();
            auto mimeType = getArgStr(args, 1, "image/png");
            auto quality = getArg<float>(args, 2, 0.92f);

            if (!info || !info->capture) {
                return c.undefined();  // null
            }
            if (!info->capture->isReady()) {
                return c.undefined();  // null - not ready yet
            }

            const void* data = info->capture->getBufferData();
            if (!data) {
                return c.undefined();  // null
            }

            int width = info->capture->getWidth();
            int height = info->capture->getHeight();
            uint32_t bytesPerRow = info->capture->getBytesPerRow();
            WGPUTextureFormat format = info->capture->getFormat();

            // Determine Skia color type
            SkColorType colorType;
            switch (format) {
                case WGPUTextureFormat_RGBA8Unorm:
                case WGPUTextureFormat_RGBA8UnormSrgb:
                    colorType = kRGBA_8888_SkColorType;
                    break;
                case WGPUTextureFormat_BGRA8Unorm:
                case WGPUTextureFormat_BGRA8UnormSrgb:
                default:
                    colorType = kBGRA_8888_SkColorType;
                    break;
            }

            // Create bitmap and copy data
            SkImageInfo imageInfo = SkImageInfo::Make(width, height, colorType, kPremul_SkAlphaType);
            SkBitmap bitmap;
            if (!bitmap.tryAllocPixels(imageInfo)) {
                return c.undefined();
            }

            // Copy row by row (source may have padding)
            const uint8_t* srcPixels = static_cast<const uint8_t*>(data);
            for (int y = 0; y < height; ++y) {
                memcpy(bitmap.getAddr(0, y), srcPixels + y * bytesPerRow, width * 4);
            }

            // Encode to PNG or JPEG
            SkDynamicMemoryWStream stream;
            bool success = false;

            if (mimeType == "image/jpeg" || mimeType == "image/jpg") {
                SkJpegEncoder::Options options;
                options.fQuality = static_cast<int>(quality * 100);
                success = SkJpegEncoder::Encode(&stream, bitmap.pixmap(), options);
            } else {
                // Default to PNG
                SkPngEncoder::Options options;
                success = SkPngEncoder::Encode(&stream, bitmap.pixmap(), options);
                mimeType = "image/png";
            }

            if (!success) {
                return c.undefined();
            }

            // Convert to base64
            sk_sp<SkData> encodedData = stream.detachAsData();
            const uint8_t* encodedBytes = static_cast<const uint8_t*>(encodedData->data());
            size_t encodedSize = encodedData->size();

            // Base64 encode
            static const char base64Chars[] =
                "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

            std::string base64;
            base64.reserve(((encodedSize + 2) / 3) * 4);

            for (size_t i = 0; i < encodedSize; i += 3) {
                uint32_t n = (encodedBytes[i] << 16);
                if (i + 1 < encodedSize) n |= (encodedBytes[i + 1] << 8);
                if (i + 2 < encodedSize) n |= encodedBytes[i + 2];

                base64 += base64Chars[(n >> 18) & 0x3F];
                base64 += base64Chars[(n >> 12) & 0x3F];
                base64 += (i + 1 < encodedSize) ? base64Chars[(n >> 6) & 0x3F] : '=';
                base64 += (i + 2 < encodedSize) ? base64Chars[n & 0x3F] : '=';
            }

            // Return data URL
            std::string dataUrl = "data:" + mimeType + ";base64," + base64;
            return c.string(dataUrl);
        });
    }

    // Offscreen 3D texture bindings - enables rendering WebGPU 3D content
    // and drawing it to Canvas 2D using Skia Graphite
    void registerOffscreen3DBindings()
    {
        auto& ctx = *jsContext;

        // Create an offscreen 3D texture - returns JS object with private data
        // Args: width, height, format, sampleCount, withDepth
        registerFunc(ctx, "_offscreen3d_create",
            [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
                if (!window) return c.null();

                int width = getArg<int>(args, 0, 256);
                int height = getArg<int>(args, 1, 256);
                auto formatStr = getArgStr(args, 2, "bgra8unorm");
                int sampleCount = getArg<int>(args, 3, 1);
                bool withDepth = getArg<bool>(args, 4, true);

                // Validate sample count (must be 1 or 4)
                if (sampleCount != 1 && sampleCount != 4) {
                    sampleCount = 1;
                }

                // Convert format string to WGPUTextureFormat
                WGPUTextureFormat format = WGPUTextureFormat_BGRA8Unorm;
                if (formatStr == "rgba8unorm") {
                    format = WGPUTextureFormat_RGBA8Unorm;
                }

                // Create the offscreen texture
                auto texture = Offscreen3DTexture::Create(
                    window->device(),
                    window->queue(),
                    width, height,
                    format,
                    withDepth,
                    sampleCount
                );

                if (!texture) {
                    log::error("[JS] Failed to create Offscreen3DTexture");
                    return c.null();
                }

                auto* info = new Offscreen3DInfo();
                info->texture = std::move(texture);
                // Note: Texture views are now accessed directly via getColorView() etc.
                // No need to register in WebGPU registry

                return createOffscreen3DObject(c, info);
            });

        // Destroy an offscreen 3D texture
        // Note: GC handles cleanup, but explicit destroy() allows early cleanup
        registerFunc(ctx, "_offscreen3d_destroy",
            [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
                auto* info = args.empty() ? nullptr : args[0].getPrivateData<Offscreen3DInfo>();
                if (info) {
                    info->texture.reset();  // Releases the underlying texture
                }
                return c.undefined();
            });

        // Resize an offscreen 3D texture
        registerFunc(ctx, "_offscreen3d_resize",
            [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
                auto* info = args.empty() ? nullptr : args[0].getPrivateData<Offscreen3DInfo>();
                int width = getArg<int>(args, 1, 0);
                int height = getArg<int>(args, 2, 0);

                if (!info || !info->texture) {
                    return c.boolean(false);
                }

                // Clear cached image
                info->currentImage = nullptr;

                // Resize (texture handles view recreation internally)
                bool success = info->texture->resize(width, height);

                return c.boolean(success);
            });

        // Get dimensions
        registerFunc(ctx, "_offscreen3d_getWidth",
            [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
                auto* info = args.empty() ? nullptr : args[0].getPrivateData<Offscreen3DInfo>();
                if (info && info->texture) {
                    return c.number(info->texture->width());
                }
                return c.number(0);
            });

        registerFunc(ctx, "_offscreen3d_getHeight",
            [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
                auto* info = args.empty() ? nullptr : args[0].getPrivateData<Offscreen3DInfo>();
                if (info && info->texture) {
                    return c.number(info->texture->height());
                }
                return c.number(0);
            });

        registerFunc(ctx, "_offscreen3d_getSampleCount",
            [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
                auto* info = args.empty() ? nullptr : args[0].getPrivateData<Offscreen3DInfo>();
                if (info && info->texture) {
                    return c.number(info->texture->sampleCount());
                }
                return c.number(1);
            });

        // Get texture view objects for WebGPU rendering
        // Returns a GPUTextureView object (not an ID)
        // The view is borrowed from Offscreen3DTexture (ownsView=false)
        registerFunc(ctx, "_offscreen3d_getColorView",
            [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
                auto* info = args.empty() ? nullptr : args[0].getPrivateData<Offscreen3DInfo>();
                if (info && info->texture && info->texture->textureView()) {
                    // Don't own the view - Offscreen3DTexture owns it
                    return createGPUTextureViewObject(c, info->texture->textureView(), false);
                }
                return c.null();
            });

        // Begin a render pass targeting the offscreen texture
        // This is a convenience method that sets up the render pass correctly
        // Args: native, encoderNative, clearR, clearG, clearB, clearA, loadOp, storeOp
        // Returns: GPURenderPassEncoder object with private data
        registerFunc(ctx, "_offscreen3d_beginRenderPass",
            [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
                auto* info = args.empty() ? nullptr : args[0].getPrivateData<Offscreen3DInfo>();
                auto* encInfo = args.size() > 1 ? args[1].getPrivateData<GPUCommandEncoderInfo>() : nullptr;
                double clearR = getArg<double>(args, 2, 0.0);
                double clearG = getArg<double>(args, 3, 0.0);
                double clearB = getArg<double>(args, 4, 0.0);
                double clearA = getArg<double>(args, 5, 1.0);
                auto loadOpStr = getArgStr(args, 6, "clear");
                auto storeOpStr = getArgStr(args, 7, "store");

                if (!info || !info->texture) {
                    log::error("[JS] offscreen3d_beginRenderPass: invalid offscreen");
                    return c.null();
                }

                if (!encInfo || !encInfo->encoder) {
                    log::error("[JS] offscreen3d_beginRenderPass: encoder not found");
                    return c.null();
                }

                auto* tex = info->texture.get();

                // Convert string to enums
                WGPULoadOp loadOp = (loadOpStr == "load") ? WGPULoadOp_Load : WGPULoadOp_Clear;
                WGPUStoreOp storeOp = (storeOpStr == "discard") ? WGPUStoreOp_Discard : WGPUStoreOp_Store;

                // Create render pass descriptor
                WGPURenderPassColorAttachment colorAttachment{};
                colorAttachment.view = tex->textureView();
                colorAttachment.loadOp = loadOp;
                colorAttachment.storeOp = storeOp;
                colorAttachment.clearValue = {clearR, clearG, clearB, clearA};
                colorAttachment.depthSlice = WGPU_DEPTH_SLICE_UNDEFINED;

                WGPURenderPassDescriptor passDesc{};
                passDesc.colorAttachmentCount = 1;
                passDesc.colorAttachments = &colorAttachment;

                WGPURenderPassEncoder pass = wgpuCommandEncoderBeginRenderPass(
                    encInfo->encoder, &passDesc);
                if (!pass) {
                    return c.null();
                }

                // Set viewport to match texture size
                wgpuRenderPassEncoderSetViewport(pass, 0, 0,
                    static_cast<float>(tex->width()),
                    static_cast<float>(tex->height()),
                    0.0f, 1.0f);
                wgpuRenderPassEncoderSetScissorRect(pass, 0, 0,
                    static_cast<uint32_t>(tex->width()),
                    static_cast<uint32_t>(tex->height()));

                return createGPURenderPassEncoderObject(c, pass);
            });

        // Update the cached SkImage from the texture
        // Must be called before drawing to canvas
        registerFunc(ctx, "_offscreen3d_updateImage",
            [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
                auto* info = args.empty() ? nullptr : args[0].getPrivateData<Offscreen3DInfo>();
                if (!info || !info->texture) {
                    return c.boolean(false);
                }

                if (!window) return c.boolean(false);
                auto* recorder = window->graphiteRecorder();
                if (!recorder) {
                    return c.boolean(false);
                }

                info->currentImage = info->texture->makeImage(recorder);
                return c.boolean(info->currentImage != nullptr);
            });

        // Draw the offscreen texture to the current canvas
        // Args: native, dx, dy, [dw, dh] or [sx, sy, sw, sh, dx, dy, dw, dh]
        registerFunc(ctx, "_offscreen3d_drawImage",
            [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
                if (!currentCanvas) return c.undefined();

                auto* info = args.empty() ? nullptr : args[0].getPrivateData<Offscreen3DInfo>();
                if (!info || !info->currentImage) {
                    return c.undefined();
                }

                auto* img = info->currentImage.get();
                auto numArgs = args.size();

                if (numArgs == 3) {
                    // drawImage(id, dx, dy)
                    auto dx = getArg<float>(args, 1, 0.0f);
                    auto dy = getArg<float>(args, 2, 0.0f);
                    currentCanvas->drawImage(img, dx, dy);
                } else if (numArgs == 5) {
                    // drawImage(id, dx, dy, dWidth, dHeight)
                    auto dx = getArg<float>(args, 1, 0.0f);
                    auto dy = getArg<float>(args, 2, 0.0f);
                    auto dw = getArg<float>(args, 3, 0.0f);
                    auto dh = getArg<float>(args, 4, 0.0f);
                    currentCanvas->drawImage(img, dx, dy, dw, dh);
                } else if (numArgs == 9) {
                    // drawImage(id, sx, sy, sWidth, sHeight, dx, dy, dWidth, dHeight)
                    auto sx = getArg<float>(args, 1, 0.0f);
                    auto sy = getArg<float>(args, 2, 0.0f);
                    auto sw = getArg<float>(args, 3, 0.0f);
                    auto sh = getArg<float>(args, 4, 0.0f);
                    auto dx = getArg<float>(args, 5, 0.0f);
                    auto dy = getArg<float>(args, 6, 0.0f);
                    auto dw = getArg<float>(args, 7, 0.0f);
                    auto dh = getArg<float>(args, 8, 0.0f);
                    currentCanvas->drawImage(img, sx, sy, sw, sh, dx, dy, dw, dh);
                }

                return c.undefined();
            });
    }
#endif // MGFX_HAS_GRAPHITE

#ifdef MGFX_HAS_IMGUI
    void registerImGuiBindings()
    {
        auto& ctx = *jsContext;
        // Window management
        registerFunc(ctx, "_imgui_begin", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto name = getArgStr(args, 0, "Window");
            auto flags = getArg<int>(args, 1, 0);
            bool open = ImGui::Begin(name.c_str(), nullptr, flags);
            return c.boolean(open);
        });

        registerFunc(ctx, "_imgui_end", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
            ImGui::End();
            return c.undefined();
        });

        // Text
        registerFunc(ctx, "_imgui_text", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto text = getArgStr(args, 0, "");
            ImGui::TextUnformatted(text.c_str());
            return c.undefined();
        });

        registerFunc(ctx, "_imgui_textColored", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            float r = getArg<float>(args, 0, 1.0f);
            float g = getArg<float>(args, 1, 1.0f);
            float b = getArg<float>(args, 2, 1.0f);
            float a = getArg<float>(args, 3, 1.0f);
            auto text = getArgStr(args, 4, "");
            ImGui::TextColored(ImVec4(r, g, b, a), "%s", text.c_str());
            return c.undefined();
        });

        registerFunc(ctx, "_imgui_textDisabled", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto text = getArgStr(args, 0, "");
            ImGui::TextDisabled("%s", text.c_str());
            return c.undefined();
        });

        // Buttons
        registerFunc(ctx, "_imgui_button", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto label = getArgStr(args, 0, "Button");
            float w = getArg<float>(args, 1, 0.0f);
            float h = getArg<float>(args, 2, 0.0f);
            bool clicked = ImGui::Button(label.c_str(), ImVec2(w, h));
            return c.boolean(clicked);
        });

        registerFunc(ctx, "_imgui_smallButton", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto label = getArgStr(args, 0, "Button");
            bool clicked = ImGui::SmallButton(label.c_str());
            return c.boolean(clicked);
        });

        // Checkbox
        registerFunc(ctx, "_imgui_checkbox", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto label = getArgStr(args, 0, "");
            bool value = getArg<bool>(args, 1, false);
            ImGui::Checkbox(label.c_str(), &value);
            return c.boolean(value);
        });

        // Sliders
        registerFunc(ctx, "_imgui_sliderFloat", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto label = getArgStr(args, 0, "");
            float value = getArg<float>(args, 1, 0.0f);
            float min = getArg<float>(args, 2, 0.0f);
            float max = getArg<float>(args, 3, 1.0f);
            ImGui::SliderFloat(label.c_str(), &value, min, max);
            return c.number(value);
        });

        registerFunc(ctx, "_imgui_sliderInt", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto label = getArgStr(args, 0, "");
            int value = getArg<int>(args, 1, 0);
            int min = getArg<int>(args, 2, 0);
            int max = getArg<int>(args, 3, 100);
            ImGui::SliderInt(label.c_str(), &value, min, max);
            return c.number(value);
        });

        // Input text
        registerFunc(ctx, "_imgui_inputText", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto label = getArgStr(args, 0, "");
            auto value = getArgStr(args, 1, "");
            int maxLen = getArg<int>(args, 2, 256);

            // Create buffer for editing
            std::vector<char> buffer(maxLen + 1);
            std::strncpy(buffer.data(), value.c_str(), maxLen);
            buffer[maxLen] = '\0';

            ImGui::InputText(label.c_str(), buffer.data(), maxLen);
            return c.string(buffer.data());
        });

        // Combo box
        registerFunc(ctx, "_imgui_combo", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto label = getArgStr(args, 0, "");
            int currentIndex = getArg<int>(args, 1, 0);

            // Get items array
            std::vector<std::string> items;
            if (args.size() > 2 && args[2].isArray()) {
                uint32_t len = args[2].length();
                for (uint32_t i = 0; i < len; ++i) {
                    items.push_back(args[2].getProperty(i).toString());
                }
            }

            // Create preview string
            std::string preview = currentIndex >= 0 && currentIndex < static_cast<int>(items.size())
                ? items[currentIndex] : "";

            if (ImGui::BeginCombo(label.c_str(), preview.c_str())) {
                for (int i = 0; i < static_cast<int>(items.size()); ++i) {
                    bool isSelected = (i == currentIndex);
                    if (ImGui::Selectable(items[i].c_str(), isSelected)) {
                        currentIndex = i;
                    }
                    if (isSelected) {
                        ImGui::SetItemDefaultFocus();
                    }
                }
                ImGui::EndCombo();
            }

            return c.number(currentIndex);
        });

        // Color picker
        registerFunc(ctx, "_imgui_colorEdit3", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto label = getArgStr(args, 0, "");
            float r = getArg<float>(args, 1, 0.0f);
            float g = getArg<float>(args, 2, 0.0f);
            float b = getArg<float>(args, 3, 0.0f);

            float color[3] = {r, g, b};
            ImGui::ColorEdit3(label.c_str(), color);

            auto result = c.array();
            result.setProperty(0u, c.number(color[0]));
            result.setProperty(1u, c.number(color[1]));
            result.setProperty(2u, c.number(color[2]));
            return result;
        });

        registerFunc(ctx, "_imgui_colorEdit4", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto label = getArgStr(args, 0, "");
            float r = getArg<float>(args, 1, 0.0f);
            float g = getArg<float>(args, 2, 0.0f);
            float b = getArg<float>(args, 3, 0.0f);
            float a = getArg<float>(args, 4, 1.0f);

            float color[4] = {r, g, b, a};
            ImGui::ColorEdit4(label.c_str(), color);

            auto result = c.array();
            result.setProperty(0u, c.number(color[0]));
            result.setProperty(1u, c.number(color[1]));
            result.setProperty(2u, c.number(color[2]));
            result.setProperty(3u, c.number(color[3]));
            return result;
        });

        // Progress bar
        registerFunc(ctx, "_imgui_progressBar", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            float fraction = getArg<float>(args, 0, 0.0f);
            float w = getArg<float>(args, 1, -1.0f);
            float h = getArg<float>(args, 2, 0.0f);
            auto overlay = getArgStr(args, 3, "");
            ImGui::ProgressBar(fraction, ImVec2(w, h), overlay.empty() ? nullptr : overlay.c_str());
            return c.undefined();
        });

        // Layout
        registerFunc(ctx, "_imgui_separator", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
            ImGui::Separator();
            return c.undefined();
        });

        registerFunc(ctx, "_imgui_sameLine", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            float offset = getArg<float>(args, 0, 0.0f);
            float spacing = getArg<float>(args, 1, -1.0f);
            ImGui::SameLine(offset, spacing);
            return c.undefined();
        });

        registerFunc(ctx, "_imgui_spacing", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
            ImGui::Spacing();
            return c.undefined();
        });

        registerFunc(ctx, "_imgui_newLine", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
            ImGui::NewLine();
            return c.undefined();
        });

        registerFunc(ctx, "_imgui_indent", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            float width = getArg<float>(args, 0, 0.0f);
            ImGui::Indent(width);
            return c.undefined();
        });

        registerFunc(ctx, "_imgui_unindent", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            float width = getArg<float>(args, 0, 0.0f);
            ImGui::Unindent(width);
            return c.undefined();
        });

        // Tree nodes
        registerFunc(ctx, "_imgui_treeNode", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto label = getArgStr(args, 0, "");
            bool open = ImGui::TreeNode(label.c_str());
            return c.boolean(open);
        });

        registerFunc(ctx, "_imgui_treePop", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
            ImGui::TreePop();
            return c.undefined();
        });

        registerFunc(ctx, "_imgui_collapsingHeader", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto label = getArgStr(args, 0, "");
            auto flags = getArg<int>(args, 1, 0);
            bool open = ImGui::CollapsingHeader(label.c_str(), flags);
            return c.boolean(open);
        });

        // Window utilities
        registerFunc(ctx, "_imgui_setNextWindowPos", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            float x = getArg<float>(args, 0, 0.0f);
            float y = getArg<float>(args, 1, 0.0f);
            auto cond = getArg<int>(args, 2, 0);
            ImGui::SetNextWindowPos(ImVec2(x, y), cond);
            return c.undefined();
        });

        registerFunc(ctx, "_imgui_setNextWindowSize", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            float w = getArg<float>(args, 0, 0.0f);
            float h = getArg<float>(args, 1, 0.0f);
            auto cond = getArg<int>(args, 2, 0);
            ImGui::SetNextWindowSize(ImVec2(w, h), cond);
            return c.undefined();
        });

        // State queries
        registerFunc(ctx, "_imgui_isItemHovered", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
            return c.boolean(ImGui::IsItemHovered());
        });

        registerFunc(ctx, "_imgui_isItemClicked", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            int button = getArg<int>(args, 0, 0);
            return c.boolean(ImGui::IsItemClicked(button));
        });

        registerFunc(ctx, "_imgui_isItemActive", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
            return c.boolean(ImGui::IsItemActive());
        });

        // Tooltip
        registerFunc(ctx, "_imgui_beginTooltip", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
            return c.boolean(ImGui::BeginTooltip());
        });

        registerFunc(ctx, "_imgui_endTooltip", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
            ImGui::EndTooltip();
            return c.undefined();
        });

        registerFunc(ctx, "_imgui_setTooltip", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto text = getArgStr(args, 0, "");
            ImGui::SetTooltip("%s", text.c_str());
            return c.undefined();
        });
    }
#endif // MGFX_HAS_IMGUI

#ifdef MGFX_HAS_WEBVIEW
    // Helper to get native window handle from SDL_Window
    static void* getNativeWindowHandle(SDL_Window* sdlWindow) {
        if (!sdlWindow) return nullptr;
#ifdef __APPLE__
        return SDL_GetPointerProperty(
            SDL_GetWindowProperties(sdlWindow),
            SDL_PROP_WINDOW_COCOA_WINDOW_POINTER,
            nullptr
        );
#elif defined(_WIN32)
        return SDL_GetPointerProperty(
            SDL_GetWindowProperties(sdlWindow),
            SDL_PROP_WINDOW_WIN32_HWND_POINTER,
            nullptr
        );
#elif defined(__linux__)
        // Linux WebViews draw through the mgfx::Window that owns the SDL window
        return sdlWindow;
#else
        return nullptr;
#endif
    }

    void registerWebViewBindings()
    {
        auto& ctx = *jsContext;
        // Create a WebView for a window
        // Args: windowId, opaque, enableDevTools, customUrlScheme, webRoot
        registerFunc(ctx, "_webview_create", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto windowId = static_cast<uint32_t>(getArg<int>(args, 0, 0));

            // Find the window
            auto winIt = jsWindows.find(windowId);
            if (winIt == jsWindows.end() || !winIt->second) {
                mgfx::log::error("[JS] WebView: invalid window ID {}", windowId);
                return c.boolean(false);
            }

            // Check if webview already exists for this window
            if (jsWebViews.count(windowId)) {
                mgfx::log::warn("[JS] WebView already exists for window {}", windowId);
                return c.boolean(true);
            }

            // Get config options from separate arguments
            WebViewConfig config;
            config.opaque = getArg<bool>(args, 1, true);
            config.enableDevTools = getArg<bool>(args, 2, false);
            config.customUrlScheme = getArgStr(args, 3, "mgfx");
            config.webRoot = getArgStr(args, 4, "");

            // Create WebView
            auto webView = std::make_unique<WebView>(config);
            auto* wv = webView.get();
            auto* win = winIt->second.get();

            // Set up message callback
            wv->setMessageCallback([this, windowId](const std::string& json) {
                auto cbIt = webViewMessageCallbacks.find(windowId);
                if (cbIt != webViewMessageCallbacks.end() && !cbIt->second.empty()) {
                    try {
                        // Escape the JSON string for embedding in JS
                        std::string escaped;
                        for (char c : json) {
                            if (c == '\\') escaped += "\\\\";
                            else if (c == '"') escaped += "\\\"";
                            else if (c == '\n') escaped += "\\n";
                            else if (c == '\r') escaped += "\\r";
                            else if (c == '\t') escaped += "\\t";
                            else escaped += c;
                        }
                        std::string code = cbIt->second + "(\"" + escaped + "\")";
                        evalCallback(code);
                    } catch (const std::exception& e) {
                        reportError(e.what());
                    }
                }
            });

            // Set up ready callback (called after open())
            wv->setReadyCallback([this, windowId]() {
                // Mark that ready has fired (for callbacks set after open())
                webViewReadyFired.insert(windowId);

                // Call JS ready callback
                auto cbIt = webViewReadyCallbacks.find(windowId);
                if (cbIt != webViewReadyCallbacks.end() && !cbIt->second.empty()) {
                    try {
                        evalCallback(cbIt->second + "()");
                    } catch (const std::exception& e) {
                        reportError(e.what());
                    }
                }
            });

            // Set up content loaded callback
            wv->setContentLoadedCallback([this, windowId]() {
                auto cbIt = webViewLoadedCallbacks.find(windowId);
                if (cbIt != webViewLoadedCallbacks.end() && !cbIt->second.empty()) {
                    try {
                        evalCallback(cbIt->second + "()");
                    } catch (const std::exception& e) {
                        reportError(e.what());
                    }
                }
            });

            // Open the WebView in the window (this triggers the ready callback)
            void* nativeHandle = getNativeWindowHandle(win->sdlWindow());
            if (nativeHandle) {
                wv->open(nativeHandle, 0, 0,
                        static_cast<float>(win->width()),
                        static_cast<float>(win->height()),
                        win->displayScale());
            }

            jsWebViews[windowId] = std::move(webView);
            return c.boolean(true);
        });

        // Destroy WebView for a window
        registerFunc(ctx, "_webview_destroy", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto windowId = static_cast<uint32_t>(getArg<int>(args, 0, 0));
            auto it = jsWebViews.find(windowId);
            if (it != jsWebViews.end()) {
                it->second->close();
                jsWebViews.erase(it);
                webViewMessageCallbacks.erase(windowId);
                webViewReadyCallbacks.erase(windowId);
                webViewLoadedCallbacks.erase(windowId);
                webViewReadyFired.erase(windowId);
            }
            return c.undefined();
        });

        // Load HTML content
        registerFunc(ctx, "_webview_loadHTML", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto windowId = static_cast<uint32_t>(getArg<int>(args, 0, 0));
            auto html = getArgStr(args, 1, "");
            auto it = jsWebViews.find(windowId);
            if (it != jsWebViews.end()) {
                it->second->loadHTML(html);
            }
            return c.undefined();
        });

        // Load URL
        registerFunc(ctx, "_webview_loadURL", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto windowId = static_cast<uint32_t>(getArg<int>(args, 0, 0));
            auto url = getArgStr(args, 1, "");
            auto it = jsWebViews.find(windowId);
            if (it != jsWebViews.end()) {
                it->second->loadURL(url);
            }
            return c.undefined();
        });

        // Load file (relative to webRoot)
        registerFunc(ctx, "_webview_loadFile", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto windowId = static_cast<uint32_t>(getArg<int>(args, 0, 0));
            auto path = getArgStr(args, 1, "");
            auto it = jsWebViews.find(windowId);
            if (it != jsWebViews.end()) {
                it->second->loadFile(path);
            }
            return c.undefined();
        });

        // Reload
        registerFunc(ctx, "_webview_reload", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto windowId = static_cast<uint32_t>(getArg<int>(args, 0, 0));
            auto it = jsWebViews.find(windowId);
            if (it != jsWebViews.end()) {
                it->second->reload();
            }
            return c.undefined();
        });

        // Evaluate JavaScript in WebView
        registerFunc(ctx, "_webview_evaluateJS", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto windowId = static_cast<uint32_t>(getArg<int>(args, 0, 0));
            auto script = getArgStr(args, 1, "");
            auto callbackName = getArgStr(args, 2, "");
            auto it = jsWebViews.find(windowId);
            if (it != jsWebViews.end()) {
                if (callbackName.empty()) {
                    it->second->evaluateJS(script);
                } else {
                    it->second->evaluateJS(script, [this, callbackName](const std::string& result) {
                        try {
                            std::string escaped;
                            for (char c : result) {
                                if (c == '\\') escaped += "\\\\";
                                else if (c == '"') escaped += "\\\"";
                                else if (c == '\n') escaped += "\\n";
                                else if (c == '\r') escaped += "\\r";
                                else if (c == '\t') escaped += "\\t";
                                else escaped += c;
                            }
                            std::string code = callbackName + "(\"" + escaped + "\")";
                            evalCallback(code);
                        } catch (const std::exception& e) {
                            reportError(e.what());
                        }
                    });
                }
            }
            return c.undefined();
        });

        // Set bounds
        registerFunc(ctx, "_webview_setBounds", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto windowId = static_cast<uint32_t>(getArg<int>(args, 0, 0));
            auto x = getArg<float>(args, 1, 0);
            auto y = getArg<float>(args, 2, 0);
            auto w = getArg<float>(args, 3, 0);
            auto h = getArg<float>(args, 4, 0);
            auto scale = getArg<float>(args, 5, 1.0f);
            auto it = jsWebViews.find(windowId);
            if (it != jsWebViews.end()) {
                it->second->setBounds(x, y, w, h, scale);
            }
            return c.undefined();
        });

        // Hide/show
        registerFunc(ctx, "_webview_hide", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto windowId = static_cast<uint32_t>(getArg<int>(args, 0, 0));
            auto hidden = getArg<bool>(args, 1, true);
            auto it = jsWebViews.find(windowId);
            if (it != jsWebViews.end()) {
                it->second->hide(hidden);
            }
            return c.undefined();
        });

        // Set callbacks
        registerFunc(ctx, "_webview_setMessageCallback", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto windowId = static_cast<uint32_t>(getArg<int>(args, 0, 0));
            auto callbackName = getArgStr(args, 1, "");
            webViewMessageCallbacks[windowId] = callbackName;
            return c.undefined();
        });

        registerFunc(ctx, "_webview_setReadyCallback", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto windowId = static_cast<uint32_t>(getArg<int>(args, 0, 0));
            auto callbackName = getArgStr(args, 1, "");
            webViewReadyCallbacks[windowId] = callbackName;

            // If ready already fired (synchronous from open()), call the callback now
            if (webViewReadyFired.count(windowId) > 0 && !callbackName.empty()) {
                try {
                    evalCallback(callbackName + "()");
                } catch (const std::exception& e) {
                    reportError(e.what());
                }
            }

            return c.undefined();
        });

        registerFunc(ctx, "_webview_setLoadedCallback", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto windowId = static_cast<uint32_t>(getArg<int>(args, 0, 0));
            auto callbackName = getArgStr(args, 1, "");
            webViewLoadedCallbacks[windowId] = callbackName;
            return c.undefined();
        });

        // Check if WebView exists for window
        registerFunc(ctx, "_webview_exists", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto windowId = static_cast<uint32_t>(getArg<int>(args, 0, 0));
            return c.boolean(jsWebViews.count(windowId) > 0);
        });
    }
#endif // MGFX_HAS_WEBVIEW

    void setupFontEnumerationBindings()
    {
        auto& ctx = *jsContext;

        // Enumerate all font families on the system
        registerFunc(ctx, "_font_enumerateFamilies", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
            auto families = mgfx::enumerateFontFamilies();
            auto result = c.array();
            uint32_t idx = 0;
            for (const auto& family : families) {
                result.setProperty(idx++, c.string(family));
            }
            return result;
        });

        // Get available styles for a font family
        registerFunc(ctx, "_font_getStyles", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto family = getArgStr(args, 0, "");
            auto styles = mgfx::getFontStyles(family);
            auto result = c.array();
            uint32_t idx = 0;
            for (const auto& style : styles) {
                auto styleObj = c.object();
                styleObj.setProperty("name", c.string(style.name));
                styleObj.setProperty("weight", c.number(style.weight));
                styleObj.setProperty("width", c.number(style.width));
                styleObj.setProperty("italic", c.boolean(style.italic));
                result.setProperty(idx++, styleObj);
            }
            return result;
        });
    }

    void setupTextInputBindings()
    {
        auto& ctx = *jsContext;

        // Create a TextInput - returns JS object with private data
        registerFunc(ctx, "_textInput_create", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            TextInput::Options opts;
            if (!args.empty() && args[0].isObject()) {
                auto options = args[0];
                if (options.hasProperty("multiline"))
                    opts.multiline = options.getProperty("multiline").toBoolean();
                if (options.hasProperty("fontFamily"))
                    opts.fontFamily = options.getProperty("fontFamily").toString();
                if (options.hasProperty("fontSize"))
                    opts.fontSize = static_cast<float>(options.getProperty("fontSize").toNumber());
                if (options.hasProperty("width"))
                    opts.width = static_cast<float>(options.getProperty("width").toNumber());
                if (options.hasProperty("placeholder"))
                    opts.placeholder = options.getProperty("placeholder").toString();
            }

            return createTextInputObject(c, new TextInput(opts));
        });

        // Destroy is now a no-op - GC handles cleanup via finalizer
        registerFunc(ctx, "_textInput_destroy", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
            return c.undefined();
        });

        // Get/set text
        registerFunc(ctx, "_textInput_getText", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto* input = args.empty() ? nullptr : args[0].getPrivateData<TextInput>();
            if (input)
                return c.string(input->text());
            return c.string("");
        });

        registerFunc(ctx, "_textInput_setText", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto* input = args.empty() ? nullptr : args[0].getPrivateData<TextInput>();
            auto text = getArgStr(args, 1, "");
            if (input)
                input->setText(text);
            return c.undefined();
        });

        // Focus - also controls SDL text input mode
        registerFunc(ctx, "_textInput_setFocused", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto* input = args.empty() ? nullptr : args[0].getPrivateData<TextInput>();
            auto focused = getArg<bool>(args, 1, false);
            if (input) {
                input->setFocused(focused);
                if (!window) return c.undefined();
                // Enable/disable SDL text input for proper character handling
                if (focused) {
                    SDL_StartTextInput(window->sdlWindow());
                } else {
                    SDL_StopTextInput(window->sdlWindow());
                }
            }
            return c.undefined();
        });

        registerFunc(ctx, "_textInput_isFocused", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto* input = args.empty() ? nullptr : args[0].getPrivateData<TextInput>();
            if (input)
                return c.boolean(input->isFocused());
            return c.boolean(false);
        });

        // Dimensions
        registerFunc(ctx, "_textInput_getWidth", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto* input = args.empty() ? nullptr : args[0].getPrivateData<TextInput>();
            if (input)
                return c.number(input->width());
            return c.number(0);
        });

        registerFunc(ctx, "_textInput_getHeight", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto* input = args.empty() ? nullptr : args[0].getPrivateData<TextInput>();
            if (input)
                return c.number(input->height());
            return c.number(0);
        });

        // Selection
        registerFunc(ctx, "_textInput_hasSelection", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto* input = args.empty() ? nullptr : args[0].getPrivateData<TextInput>();
            if (input)
                return c.boolean(input->hasSelection());
            return c.boolean(false);
        });

        registerFunc(ctx, "_textInput_selectAll", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto* input = args.empty() ? nullptr : args[0].getPrivateData<TextInput>();
            if (input)
                input->selectAll();
            return c.undefined();
        });

        // Mouse events
        registerFunc(ctx, "_textInput_onMouseDown", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto* input = args.empty() ? nullptr : args[0].getPrivateData<TextInput>();
            auto x = static_cast<float>(getArg<double>(args, 1, 0.0));
            auto y = static_cast<float>(getArg<double>(args, 2, 0.0));
            if (input)
                return c.boolean(input->onMouseDown(x, y));
            return c.boolean(false);
        });

        registerFunc(ctx, "_textInput_onMouseDrag", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto* input = args.empty() ? nullptr : args[0].getPrivateData<TextInput>();
            auto x = static_cast<float>(getArg<double>(args, 1, 0.0));
            auto y = static_cast<float>(getArg<double>(args, 2, 0.0));
            if (input)
                return c.boolean(input->onMouseDrag(x, y));
            return c.boolean(false);
        });

        registerFunc(ctx, "_textInput_onMouseUp", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto* input = args.empty() ? nullptr : args[0].getPrivateData<TextInput>();
            auto x = static_cast<float>(getArg<double>(args, 1, 0.0));
            auto y = static_cast<float>(getArg<double>(args, 2, 0.0));
            if (input)
                return c.boolean(input->onMouseUp(x, y));
            return c.boolean(false);
        });

        // Key events - map JS key names to KeyCode
        registerFunc(ctx, "_textInput_onKeyDown", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto* input = args.empty() ? nullptr : args[0].getPrivateData<TextInput>();
            auto key = getArgStr(args, 1, "");
            auto shift = getArg<bool>(args, 2, false);
            auto ctrl = getArg<bool>(args, 3, false);
            auto alt = getArg<bool>(args, 4, false);
            auto meta = getArg<bool>(args, 5, false);

            if (!input)
                return c.boolean(false);

            KeyCode keyCode = KeyCode::Unknown;
            if (key == "Backspace") keyCode = KeyCode::Backspace;
            else if (key == "Delete") keyCode = KeyCode::Delete;
            else if (key == "Tab") keyCode = KeyCode::Tab;
            else if (key == "Enter") keyCode = KeyCode::Return;
            else if (key == "Escape") keyCode = KeyCode::Escape;
            else if (key == "ArrowLeft") keyCode = KeyCode::Left;
            else if (key == "ArrowRight") keyCode = KeyCode::Right;
            else if (key == "ArrowUp") keyCode = KeyCode::Up;
            else if (key == "ArrowDown") keyCode = KeyCode::Down;
            else if (key == "Home") keyCode = KeyCode::Home;
            else if (key == "End") keyCode = KeyCode::End;
            else if (key == "PageUp") keyCode = KeyCode::PageUp;
            else if (key == "PageDown") keyCode = KeyCode::PageDown;
            else if (key == "a" || key == "A") keyCode = KeyCode::A;
            else if (key == "c" || key == "C") keyCode = KeyCode::C;
            else if (key == "v" || key == "V") keyCode = KeyCode::V;
            else if (key == "x" || key == "X") keyCode = KeyCode::X;
            else if (key == "z" || key == "Z") keyCode = KeyCode::Z;

            KeyModifiers mods = KeyModifiers::None;
            if (shift) mods = mods | KeyModifiers::Shift;
            if (ctrl) mods = mods | KeyModifiers::Ctrl;
            if (alt) mods = mods | KeyModifiers::Alt;
            if (meta) mods = mods | KeyModifiers::Meta;

            return c.boolean(input->onKeyDown(keyCode, mods));
        });

        // Text input event
        registerFunc(ctx, "_textInput_onTextInput", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto* input = args.empty() ? nullptr : args[0].getPrivateData<TextInput>();
            auto text = getArgStr(args, 1, "");
            if (input)
                return c.boolean(input->onTextInput(text));
            return c.boolean(false);
        });

        // Paint - uses current canvas context
        registerFunc(ctx, "_textInput_paint", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto* input = args.empty() ? nullptr : args[0].getPrivateData<TextInput>();
            auto x = static_cast<float>(getArg<double>(args, 1, 0.0));
            auto y = static_cast<float>(getArg<double>(args, 2, 0.0));

            if (!currentCanvas || !input)
                return c.undefined();

            SkCanvas* sk = currentCanvas->skCanvas();
            if (sk) {
                sk->save();
                sk->translate(x, y);
                input->paint(sk);
                sk->restore();
            }
            return c.undefined();
        });
    }

    // ------------------------------------------------------------------
    // Game controllers: navigator.getGamepads() and friends (mgfx_gamepad.h)
    // ------------------------------------------------------------------
    static std::string gamepadJsonString(const std::string& s)
    {
        std::string out = "\"";
        for (unsigned char ch : s) {
            switch (ch) {
                case '"': out += "\\\""; break;
                case '\\': out += "\\\\"; break;
                case '\n': out += "\\n"; break;
                case '\r': out += "\\r"; break;
                case '\t': out += "\\t"; break;
                default:
                    if (ch < 0x20) out += std::format("\\u{:04x}", static_cast<int>(ch));
                    else out += static_cast<char>(ch);
            }
        }
        return out + "\"";
    }

    static std::optional<GamepadSensor> gamepadSensorFromName(const std::string& name)
    {
        if (name == "accelerometer" || name == "accel") return GamepadSensor::Accelerometer;
        if (name == "gyroscope" || name == "gyro") return GamepadSensor::Gyroscope;
        if (name == "accelerometer-left") return GamepadSensor::AccelerometerLeft;
        if (name == "gyroscope-left") return GamepadSensor::GyroscopeLeft;
        if (name == "accelerometer-right") return GamepadSensor::AccelerometerRight;
        if (name == "gyroscope-right") return GamepadSensor::GyroscopeRight;
        return std::nullopt;
    }

    static const char* gamepadPowerName(GamepadPower p)
    {
        switch (p) {
            case GamepadPower::OnBattery: return "battery";
            case GamepadPower::NoBattery: return "wired";
            case GamepadPower::Charging: return "charging";
            case GamepadPower::Charged: return "charged";
            default: return "unknown";
        }
    }

    // One gamepad as JSON, in the browser's "standard" layout plus MGFX extras
    static std::string gamepadToJson(JoystickID id, double timestamp)
    {
        auto info = gamepads::info(id);
        if (!info || !info->isGamepad) return "null";
        const GamepadState s = gamepads::state(id);

        // Standard buttons 0..16 (17 = touchpad click on controllers with one)
        const int count = info->touchpadCount > 0 ? 18 : 17;
        std::string buttons = "[";
        for (int i = 0; i < count; ++i) {
            float value = 0.0f;
            if (i == 6) value = s.axis(GamepadAxis::LeftTrigger);
            else if (i == 7) value = s.axis(GamepadAxis::RightTrigger);
            else {
                for (int b = 0; b < kGamepadButtonCount; ++b) {
                    if (gamepads::standardButtonIndex(static_cast<GamepadButton>(b)) == i) {
                        value = s.buttons[b] ? 1.0f : 0.0f;
                        break;
                    }
                }
            }
            // Like browsers, a trigger counts as pressed past a small threshold
            const bool pressed = (i == 6 || i == 7) ? value > 0.12f : value > 0.5f;
            if (i) buttons += ',';
            buttons += std::format("[{},{}]", pressed ? 1 : 0, value);
        }
        buttons += "]";

        // Buttons outside the standard layout, by SDL name
        std::string extra = "{";
        bool first = true;
        for (int b = 0; b < kGamepadButtonCount; ++b) {
            auto button = static_cast<GamepadButton>(b);
            if (gamepads::standardButtonIndex(button) >= 0) continue;
            if (!first) extra += ',';
            first = false;
            extra += std::format("\"{}\":{}", gamepads::buttonName(button), s.buttons[b] ? "true" : "false");
        }
        extra += "}";

        // Browsers report a device as "Name (Vendor: xxxx Product: xxxx)"
        const std::string idString = std::format("{} (Vendor: {:04x} Product: {:04x})",
                                                 info->name, info->vendor, info->product);
        return std::format(
            "{{\"sdlId\":{},\"index\":{},\"id\":{},\"name\":{},\"type\":\"{}\",\"connected\":{},"
            "\"timestamp\":{},\"buttons\":{},\"axes\":[{},{},{},{}],\"triggers\":[{},{}],"
            "\"extraButtons\":{},\"touch\":{{\"down\":{},\"x\":{},\"y\":{},\"pressure\":{}}},"
            "\"touchpads\":{},\"battery\":{{\"state\":\"{}\",\"level\":{}}},\"playerIndex\":{},"
            "\"wireless\":{},\"hasRumble\":{},\"hasTriggerRumble\":{},\"hasLED\":{},"
            "\"hasAccelerometer\":{},\"hasGyroscope\":{}}}",
            id, info->slot, gamepadJsonString(idString), gamepadJsonString(info->name),
            gamepads::typeName(info->type), s.connected ? "true" : "false", timestamp, buttons,
            s.axis(GamepadAxis::LeftX), s.axis(GamepadAxis::LeftY),
            s.axis(GamepadAxis::RightX), s.axis(GamepadAxis::RightY),
            s.axis(GamepadAxis::LeftTrigger), s.axis(GamepadAxis::RightTrigger),
            extra, s.touch.down ? "true" : "false", s.touch.x, s.touch.y, s.touch.pressure,
            info->touchpadCount, gamepadPowerName(s.power),
            s.batteryPercent >= 0 ? std::format("{}", s.batteryPercent / 100.0) : std::string("null"),
            info->playerIndex,
            info->connection == GamepadConnection::Wireless ? "true" : "false",
            info->hasRumble ? "true" : "false", info->hasTriggerRumble ? "true" : "false",
            info->hasRGBLED ? "true" : "false",
            info->hasAccelerometer ? "true" : "false", info->hasGyroscope ? "true" : "false");
    }

    void registerGamepadBindings()
    {
        auto& ctx = *jsContext;

        // All connected gamepads as a JSON array, in slot order
        registerFunc(ctx, "_gamepad_list", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
            const double now = getCurrentTimeMs();
            std::string json = "[";
            bool first = true;
            for (auto id : gamepads::connected()) {
                auto pad = gamepadToJson(id, now);
                if (pad == "null") continue;
                if (!first) json += ',';
                first = false;
                json += pad;
            }
            json += "]";
            return c.string(json);
        });

        registerFunc(ctx, "_gamepad_get", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto id = static_cast<JoystickID>(getArg<double>(args, 0, 0.0));
            return c.string(gamepadToJson(id, getCurrentTimeMs()));
        });

        registerFunc(ctx, "_gamepad_rumble", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto id = static_cast<JoystickID>(getArg<double>(args, 0, 0.0));
            bool ok = gamepads::rumble(id, static_cast<float>(getArg<double>(args, 1, 0.0)),
                                       static_cast<float>(getArg<double>(args, 2, 0.0)),
                                       static_cast<uint32_t>(std::max(0.0, getArg<double>(args, 3, 0.0))));
            return c.boolean(ok);
        });

        registerFunc(ctx, "_gamepad_rumbleTriggers", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto id = static_cast<JoystickID>(getArg<double>(args, 0, 0.0));
            bool ok = gamepads::rumbleTriggers(id, static_cast<float>(getArg<double>(args, 1, 0.0)),
                                               static_cast<float>(getArg<double>(args, 2, 0.0)),
                                               static_cast<uint32_t>(std::max(0.0, getArg<double>(args, 3, 0.0))));
            return c.boolean(ok);
        });

        registerFunc(ctx, "_gamepad_setLED", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto id = static_cast<JoystickID>(getArg<double>(args, 0, 0.0));
            auto channel = [&](size_t i) {
                return static_cast<uint8_t>(std::clamp(getArg<double>(args, i, 0.0), 0.0, 255.0));
            };
            return c.boolean(gamepads::setLED(id, channel(1), channel(2), channel(3)));
        });

        registerFunc(ctx, "_gamepad_setPlayerIndex", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto id = static_cast<JoystickID>(getArg<double>(args, 0, 0.0));
            return c.boolean(gamepads::setPlayerIndex(id, getArg<int>(args, 1, -1)));
        });

        registerFunc(ctx, "_gamepad_setSensorEnabled", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto id = static_cast<JoystickID>(getArg<double>(args, 0, 0.0));
            auto sensor = gamepadSensorFromName(getArgStr(args, 1));
            if (!sensor) return c.boolean(false);
            return c.boolean(gamepads::setSensorEnabled(id, *sensor, getArg<bool>(args, 2, true)));
        });

        // [x, y, z] or null
        registerFunc(ctx, "_gamepad_sensorData", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto id = static_cast<JoystickID>(getArg<double>(args, 0, 0.0));
            auto sensor = gamepadSensorFromName(getArgStr(args, 1));
            if (!sensor) return c.null();
            auto data = gamepads::sensorData(id, *sensor);
            if (!data) return c.null();
            return c.string(std::format("[{},{},{}]", (*data)[0], (*data)[1], (*data)[2]));
        });

        registerFunc(ctx, "_gamepad_addMappings", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            return c.number(gamepads::addMappings(getArgStr(args, 0)));
        });

        // Virtual gamepads, for trying scripts without a controller
        registerFunc(ctx, "_gamepad_attachVirtual", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto name = getArgStr(args, 0, "MGFX Virtual Gamepad");
            auto type = gamepads::typeFromName(getArgStr(args, 1, "xboxone"));
            return c.number(gamepads::attachVirtualGamepad(name, type));
        });

        registerFunc(ctx, "_gamepad_detachVirtual", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            return c.boolean(gamepads::detachVirtualGamepad(static_cast<JoystickID>(getArg<double>(args, 0, 0.0))));
        });

        registerFunc(ctx, "_gamepad_setVirtualButton", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto id = static_cast<JoystickID>(getArg<double>(args, 0, 0.0));
            auto button = gamepads::buttonFromName(getArgStr(args, 1));
            return c.boolean(button != GamepadButton::Invalid &&
                             gamepads::setVirtualButton(id, button, getArg<bool>(args, 2, true)));
        });

        registerFunc(ctx, "_gamepad_setVirtualAxis", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto id = static_cast<JoystickID>(getArg<double>(args, 0, 0.0));
            auto axis = gamepads::axisFromName(getArgStr(args, 1));
            return c.boolean(axis != GamepadAxis::Invalid &&
                             gamepads::setVirtualAxis(id, axis, static_cast<float>(getArg<double>(args, 2, 0.0))));
        });

        registerFunc(ctx, "_gamepad_setVirtualTouch", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            auto id = static_cast<JoystickID>(getArg<double>(args, 0, 0.0));
            return c.boolean(gamepads::setVirtualTouch(id, getArg<bool>(args, 1, false),
                                                       static_cast<float>(getArg<double>(args, 2, 0.0)),
                                                       static_cast<float>(getArg<double>(args, 3, 0.0))));
        });

        registerFunc(ctx, "_gamepad_available", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
            return c.boolean(gamepads::available());
        });
    }

    void injectPreamble()
    {
        // JavaScript preamble that creates user-facing API wrapping native functions
        const char* preamble = R"JS(
// Console
const console = {
    log: (...args) => _console_log(...args.map(a => typeof a === 'object' ? JSON.stringify(a) : String(a))),
    warn: (...args) => _console_warn(...args.map(a => typeof a === 'object' ? JSON.stringify(a) : String(a))),
    error: (...args) => _console_error(...args.map(a => a instanceof Error ? String(a) + '\n' + (a.stack || '') :
        typeof a === 'object' ? JSON.stringify(a) : String(a))),
    info: (...args) => _console_log(...args.map(a => typeof a === 'object' ? JSON.stringify(a) : String(a))),
    debug: (...args) => _console_log(...args.map(a => typeof a === 'object' ? JSON.stringify(a) : String(a)))
};

// Theme - centralized color palette for consistent styling
// Colors are available as CSS hex strings and ARGB uint32 (for widget styles)
const Theme = {
    _current: 'dark',

    themes: {
        dark: {
            // Core UI - neutral grays
            background: '#1a1a1a',
            backgroundAlt: '#242424',
            surface: '#2d2d2d',
            surfaceAlt: '#383838',
            // Text
            text: '#E8E8E8',
            textDim: '#9E9E9E',
            textDisabled: '#5C5C5C',
            // Accents - refined, less saturated
            accent: '#5C9CE6',
            accentAlt: '#9575CD',
            success: '#66BB6A',
            warning: '#FFB74D',
            error: '#EF5350',
            info: '#42A5F5',
            // Controls
            controlBg: '#333333',
            controlFg: '#5C9CE6',
            controlFrame: '#505050',
            controlHighlight: 'rgba(255,255,255,0.1)',
            // Palette - balanced, not overly saturated
            red: '#EF5350',
            orange: '#FF7043',
            yellow: '#FFCA28',
            green: '#66BB6A',
            cyan: '#4DD0E1',
            blue: '#42A5F5',
            purple: '#9575CD',
            pink: '#EC407A',
        },
        light: {
            // Core UI
            background: '#F5F5F5',
            backgroundAlt: '#E8E8E8',
            surface: '#FFFFFF',
            surfaceAlt: '#FAFAFA',
            // Text
            text: '#1a1a1a',
            textDim: '#666666',
            textDisabled: '#AAAAAA',
            // Accents
            accent: '#00897B',
            accentAlt: '#7B1FA2',
            success: '#388E3C',
            warning: '#F57C00',
            error: '#D32F2F',
            info: '#1976D2',
            // Controls
            controlBg: '#E0E0E0',
            controlFg: '#1976D2',
            controlFrame: '#BDBDBD',
            controlHighlight: 'rgba(0,0,0,0.1)',
            // Palette
            red: '#D32F2F',
            orange: '#F57C00',
            yellow: '#FBC02D',
            green: '#388E3C',
            cyan: '#00897B',
            blue: '#1976D2',
            purple: '#7B1FA2',
            pink: '#C2185B',
        },
    },

    // ARGB format colors (for widget styles that need 0xAARRGGBB)
    argb: {
        dark: {
            background: 0xFF1a1a1a,
            backgroundAlt: 0xFF242424,
            surface: 0xFF2d2d2d,
            surfaceAlt: 0xFF383838,
            text: 0xFFE8E8E8,
            textDim: 0xFF9E9E9E,
            textDisabled: 0xFF5C5C5C,
            accent: 0xFF5C9CE6,
            accentAlt: 0xFF9575CD,
            success: 0xFF66BB6A,
            warning: 0xFFFFB74D,
            error: 0xFFEF5350,
            info: 0xFF42A5F5,
            controlBg: 0xFF333333,
            controlFg: 0xFF5C9CE6,
            controlFrame: 0xFF505050,
            controlHighlight: 0x1AFFFFFF,
            red: 0xFFEF5350,
            orange: 0xFFFF7043,
            yellow: 0xFFFFCA28,
            green: 0xFF66BB6A,
            cyan: 0xFF4DD0E1,
            blue: 0xFF42A5F5,
            purple: 0xFF9575CD,
            pink: 0xFFEC407A,
        },
        light: {
            background: 0xFFF5F5F5,
            backgroundAlt: 0xFFE8E8E8,
            surface: 0xFFFFFFFF,
            surfaceAlt: 0xFFFAFAFA,
            text: 0xFF1a1a1a,
            textDim: 0xFF666666,
            textDisabled: 0xFFAAAAAA,
            accent: 0xFF00897B,
            accentAlt: 0xFF7B1FA2,
            success: 0xFF388E3C,
            warning: 0xFFF57C00,
            error: 0xFFD32F2F,
            info: 0xFF1976D2,
            controlBg: 0xFFE0E0E0,
            controlFg: 0xFF1976D2,
            controlFrame: 0xFFBDBDBD,
            controlHighlight: 0x1A000000,
            red: 0xFFD32F2F,
            orange: 0xFFF57C00,
            yellow: 0xFFFBC02D,
            green: 0xFF388E3C,
            cyan: 0xFF00897B,
            blue: 0xFF1976D2,
            purple: 0xFF7B1FA2,
            pink: 0xFFC2185B,
        },
    },

    // Get current theme colors (CSS hex strings)
    get colors() { return this.themes[this._current]; },

    // Semantic accessors
    get background() { return this.colors.background; },
    get backgroundAlt() { return this.colors.backgroundAlt; },
    get surface() { return this.colors.surface; },
    get surfaceAlt() { return this.colors.surfaceAlt; },
    get text() { return this.colors.text; },
    get textDim() { return this.colors.textDim; },
    get textDisabled() { return this.colors.textDisabled; },
    get accent() { return this.colors.accent; },
    get accentAlt() { return this.colors.accentAlt; },
    get success() { return this.colors.success; },
    get warning() { return this.colors.warning; },
    get error() { return this.colors.error; },
    get info() { return this.colors.info; },
    get controlBg() { return this.colors.controlBg; },
    get controlFg() { return this.colors.controlFg; },
    get red() { return this.colors.red; },
    get orange() { return this.colors.orange; },
    get yellow() { return this.colors.yellow; },
    get green() { return this.colors.green; },
    get cyan() { return this.colors.cyan; },
    get blue() { return this.colors.blue; },
    get purple() { return this.colors.purple; },
    get pink() { return this.colors.pink; },

    // Get ARGB color for current theme (for widget styles)
    getArgb(colorName) {
        return this.argb[this._current][colorName];
    },

    // Set theme by name
    set(themeName) {
        if (this.themes[themeName]) {
            this._current = themeName;
            return true;
        }
        return false;
    },

    // Get current theme name
    get current() { return this._current; },
};

// Timer callback storage
const _timerCallbacks = new Map();
let _timerCallbackId = 0;

function setTimeout(callback, delay = 0) {
    const id = _timerCallbackId++;
    const fnName = `_timerCb_${id}`;
    _timerCallbacks.set(fnName, callback);
    globalThis[fnName] = () => {
        const cb = _timerCallbacks.get(fnName);
        _timerCallbacks.delete(fnName);
        delete globalThis[fnName];
        if (cb) cb();
    };
    return _setTimeout(fnName, delay);
}

function setInterval(callback, delay = 0) {
    const id = _timerCallbackId++;
    const fnName = `_intervalCb_${id}`;
    _timerCallbacks.set(fnName, callback);
    globalThis[fnName] = () => {
        const cb = _timerCallbacks.get(fnName);
        if (cb) cb();
    };
    return _setInterval(fnName, delay);
}

function clearTimeout(id) {
    _clearTimeout(id);
}

function clearInterval(id) {
    _clearInterval(id);
}

// performance.now() belongs to the web, not to the language, so an engine has
// it only if it adds it itself: QuickJS does, V8 does not.
if (typeof globalThis.performance === 'undefined') {
    globalThis.performance = {
        now: () => _performance_now(),
        timeOrigin: Date.now() - _performance_now()
    };
}

// Animation frame callback storage
const _rafCallbacks = new Map();
let _rafCallbackId = 0;

function requestAnimationFrame(callback) {
    const id = _rafCallbackId++;
    const fnName = `_rafCb_${id}`;
    _rafCallbacks.set(fnName, callback);
    globalThis[fnName] = (timestamp) => {
        const cb = _rafCallbacks.get(fnName);
        _rafCallbacks.delete(fnName);
        delete globalThis[fnName];
        if (cb) cb(timestamp);
    };
    return _requestAnimationFrame(fnName);
}

function cancelAnimationFrame(id) {
    _cancelAnimationFrame(id);
}

// Window invalidation - mark window as needing redraw
// Call this when state changes that should trigger a repaint
function invalidate() {
    _invalidate();
}

// Event listener storage and canvas object
const _eventListeners = new Map();
let _eventListenerId = 0;

const canvas = {
    addEventListener: function(type, callback) {
        const id = _eventListenerId++;
        const fnName = `_eventCb_${type}_${id}`;
        _eventListeners.set(fnName, callback);
        globalThis[fnName] = (event) => {
            const cb = _eventListeners.get(fnName);
            if (!cb) return;
            event.type = type;
            event.preventDefault = () => { event.defaultPrevented = true; };
            if (type.startsWith('pointer')) {
                event.pointerId = 1;
                event.pointerType = 'mouse';
                event.pageX = event.clientX;
                event.pageY = event.clientY;
            }
            cb(event);
        };
        _addEventListener(type, fnName);
        return fnName;
    },
    removeEventListener: function(type, fnName) {
        if (typeof fnName === 'function') {
            for (const [key, callback] of _eventListeners) {
                if (callback === fnName && key.startsWith('_eventCb_' + type + '_'))
                    canvas.removeEventListener(type, key);
            }
            return;
        }
        _eventListeners.delete(fnName);
        delete globalThis[fnName];
        _removeEventListener(type, fnName);
    },
    get width() { return _canvas_getWidth(); },
    get height() { return _canvas_getHeight(); }
};

// Window object for controlling window properties
let _keepAspectRatio = false;

const window = {
    get innerWidth() { return this.width; },
    get innerHeight() { return this.height; },
    get devicePixelRatio() { return this.width ? _gpu_getCanvasWidth() / this.width : 1; },
    requestAnimationFrame, cancelAnimationFrame,
    get width() { return _canvas_getWidth(); },
    set width(v) {
        const h = _keepAspectRatio ? Math.round(v * this.height / this.width) : this.height;
        _window_setSize(v, h);
    },

    get height() { return _canvas_getHeight(); },
    set height(v) {
        const w = _keepAspectRatio ? Math.round(v * this.width / this.height) : this.width;
        _window_setSize(w, v);
    },

    get keepAspectRatio() { return _keepAspectRatio; },
    set keepAspectRatio(v) {
        _keepAspectRatio = !!v;
        if (_keepAspectRatio) {
            _window_setAspectRatio(this.width, this.height);
        } else {
            _window_setAspectRatio(0, 0);
        }
    },

    set title(v) { _window_setTitle(String(v)); },

    close: function() { _window_close(); },

    setCursor: function(type) { _window_setCursor(String(type)); }
};

// Global cursor functions for convenience
function setCursor(type) { _window_setCursor(String(type)); }
function hideCursor() { _window_setCursor('hidden'); }
function showCursor() { _window_setCursor('default'); }

// CanvasGradient class
class CanvasGradient {
    constructor(native) {
        this._native = native;
    }
    addColorStop(offset, color) {
        _gradient_addColorStop(this._native, offset, color);
    }
}

// CanvasPattern class
class CanvasPattern {
    constructor(native) {
        this._native = native;
    }
    setTransform(transform) {
        // TODO: implement pattern transform
    }
}

// Image class (HTMLImageElement-like)
class Image {
    constructor(width, height) {
        this._native = _image_create();
        this._onload = null;
        this._onerror = null;
        this._src = '';
        if (width !== undefined) this._width = width;
        if (height !== undefined) this._height = height;
    }

    get src() { return this._src; }
    set src(value) {
        this._src = String(value);
        this._generation = (this._generation || 0) + 1;
        if (/^https?:\/\//i.test(this._src)) {
            const generation = this._generation;
            this._source = null;
            _image_setSrc(this._native, null);
            fetch(this._src).then(response => response.ok ? response.arrayBuffer() : null)
                .then(data => { if (generation === this._generation) this._load(data); },
                      () => { if (generation === this._generation) this._load(null); });
            return;
        }
        let source;
        try { source = _assetImageSource(this._src); } catch { source = null; }
        this._load(source);
    }

    _pixels() { return loadImageData(this._source); }

    _load(source) {
        const value = this._src, generation = this._generation;
        this._source = source;
        _image_setSrc(this._native, source);
        const type = this.complete ? 'load' : 'error';
        const cb = this['on' + type];
        if (!cb && !this._listeners?.[type]?.size) return;
        setTimeout(() => {
            if (generation !== this._generation) return;
            const event = { type, target: this };
            cb?.call(this, type === 'load' ? event : Object.assign(new Error('Failed to load image: ' + value), event));
            this._listeners?.[type]?.forEach(fn => fn.call(this, event));
        }, 0);
    }

    addEventListener(type, fn) {
        this._listeners ??= Object.create(null);
        (this._listeners[type] ??= new Set()).add(fn);
    }

    removeEventListener(type, fn) {
        this._listeners?.[type]?.delete(fn);
    }

    get width() { return _image_getWidth(this._native); }
    set width(v) { this._width = v; }

    get height() { return _image_getHeight(this._native); }
    set height(v) { this._height = v; }

    get naturalWidth() { return _image_getNaturalWidth(this._native); }
    get naturalHeight() { return _image_getNaturalHeight(this._native); }

    get complete() { return _image_isComplete(this._native); }

    get onload() { return this._onload; }
    set onload(fn) { this._onload = fn; }

    get onerror() { return this._onerror; }
    set onerror(fn) { this._onerror = fn; }
}

)JS" R"JS(// FrameCapture class - Capture window framebuffer
// Captures the rendered frame and provides access as data URL or saves to file
class FrameCapture {
    constructor(windowId = 0) {
        // Check if frame capture support is available
        if (typeof _framecapture_create !== 'function') {
            throw new Error('FrameCapture not available. Ensure SKIA_USE_GRAPHITE=ON');
        }
        this._native = _framecapture_create(windowId);
        if (!this._native) {
            throw new Error('Failed to create FrameCapture');
        }
    }

    // Request a frame capture (async - must wait for isReady)
    // Optional region: {x, y, w, h} to capture a portion of the frame
    request(region = null) {
        if (!this._native) return false;
        return _framecapture_request(this._native, region);
    }

    // Check if a capture is pending (waiting for frame)
    get isPending() {
        if (!this._native) return false;
        return _framecapture_isPending(this._native);
    }

    // Check if captured data is ready to read
    get isReady() {
        if (!this._native) return false;
        return _framecapture_isReady(this._native);
    }

    // Get captured frame width
    get width() {
        if (!this._native) return 0;
        return _framecapture_getWidth(this._native);
    }

    // Get captured frame height
    get height() {
        if (!this._native) return 0;
        return _framecapture_getHeight(this._native);
    }

    // Get bytes per row (for raw buffer access)
    get bytesPerRow() {
        if (!this._native) return 0;
        return _framecapture_getBytesPerRow(this._native);
    }

    // Clear ready state (must call before next capture)
    clearReady() {
        if (!this._native) return;
        _framecapture_clearReady(this._native);
    }

    // Save captured frame to file (PNG or JPEG based on extension)
    // quality: 1-100 for JPEG (ignored for PNG)
    // region: optional {x, y, w, h} to save a portion
    saveToFile(path, quality = 90, region = null) {
        if (!this._native) return false;
        return _framecapture_saveToFile(this._native, path, quality, region);
    }

    // Get captured frame as base64 data URL
    // mimeType: 'image/png' or 'image/jpeg'
    // quality: 0.0-1.0 for JPEG (ignored for PNG)
    // Returns null if not ready, data URL string if ready
    getDataURL(mimeType = 'image/png', quality = 0.92) {
        if (!this._native) return null;
        return _framecapture_getDataURL(this._native, mimeType, quality);
    }

    // Promise-based capture - request and wait for completion
    // Returns: {width, height, dataURL}
    async captureFrame(options = {}) {
        const mimeType = options.mimeType || 'image/png';
        const quality = options.quality || 0.92;
        const region = options.region || null;

        // Request capture
        this.request(region);

        // Wait for capture to complete (poll each frame)
        return new Promise((resolve, reject) => {
            const check = () => {
                if (this.isReady) {
                    const dataURL = this.getDataURL(mimeType, quality);
                    const width = this.width;
                    const height = this.height;
                    this.clearReady();
                    if (dataURL) {
                        resolve({ width, height, dataURL });
                    } else {
                        reject(new Error('Failed to encode frame'));
                    }
                } else if (this.isPending) {
                    requestAnimationFrame(check);
                } else {
                    reject(new Error('Capture failed'));
                }
            };
            requestAnimationFrame(check);
        });
    }

    // Promise-based save to file
    async saveToFileAsync(path, quality = 90, region = null) {
        // Request capture
        this.request(region);

        // Wait for capture to complete
        return new Promise((resolve, reject) => {
            const check = () => {
                if (this.isReady) {
                    const success = this.saveToFile(path, quality, region);
                    this.clearReady();
                    if (success) {
                        resolve(path);
                    } else {
                        reject(new Error('Failed to save frame'));
                    }
                } else if (this.isPending) {
                    requestAnimationFrame(check);
                } else {
                    reject(new Error('Capture failed'));
                }
            };
            requestAnimationFrame(check);
        });
    }

    // Destroy the FrameCapture (no-op, GC handles cleanup)
    destroy() {
    }
}

)JS" R"JS(// CameraCapture class - Access device cameras
// NOTE: Requires MGFX_HAS_CAMERA=ON and app bundle with camera permissions on macOS
class CameraCapture {
    constructor() {
        // Check if camera support is available
        if (typeof _camera_create !== 'function') {
            throw new Error('Camera support not available. Ensure MGFX_HAS_CAMERA=ON');
        }
        this._native = _camera_create();
    }

    // Enumerate available cameras - returns array of {id, name}
    static enumerate() {
        if (typeof _camera_enumerate !== 'function') {
            return [];
        }
        return _camera_enumerate();
    }

    // Open camera by device ID (0 = default camera)
    open(deviceId = 0) {
        if (!this._native) return false;
        return _camera_open(this._native, deviceId);
    }

    // Close the camera
    close() {
        if (!this._native) return;
        _camera_close(this._native);
    }

    // Destroy - now a no-op, GC handles cleanup
    destroy() {
        this._native = null;
    }

    // Check if camera permission is approved
    get isApproved() {
        if (!this._native) return false;
        return _camera_isApproved(this._native);
    }

    // Get permission state: 'pending', 'approved', or 'denied'
    get permissionState() {
        if (!this._native) return 'denied';
        return _camera_permissionState(this._native);
    }

    // Get current frame width (0 if no frame yet)
    get width() {
        if (!this._native) return 0;
        return _camera_getWidth(this._native);
    }

    // Get current frame height (0 if no frame yet)
    get height() {
        if (!this._native) return 0;
        return _camera_getHeight(this._native);
    }

    // Update frame from camera - returns true if new frame available
    // Must be called each frame before drawing
    updateFrame() {
        if (!this._native) return false;
        return _camera_updateFrame(this._native);
    }

    // Draw camera frame to canvas
    // Supports same signatures as drawImage:
    //   draw(dx, dy)
    //   draw(dx, dy, dWidth, dHeight)
    //   draw(sx, sy, sWidth, sHeight, dx, dy, dWidth, dHeight)
    draw(dx, dy, dw, dh, sx, sy, sw, sh) {
        if (!this._native) return;
        if (arguments.length === 2) {
            _camera_drawImage(this._native, dx, dy);
        } else if (arguments.length === 4) {
            _camera_drawImage(this._native, dx, dy, dw, dh);
        } else if (arguments.length === 8) {
            _camera_drawImage(this._native, dx, dy, dw, dh, sx, sy, sw, sh);
        }
    }

    // Get camera frame as shader for use with RuntimeShader
    // Returns shader ID or -1 on failure
    makeShader() {
        if (!this._native) return -1;
        return _camera_makeShader(this._native);
    }
}

// Audio class - Simple sound effects for games
// NOTE: Requires MGFX_HAS_SFX=ON
class Audio {
    constructor() {
        this._native = null;
    }

    // Load a WAV file and return an Audio object
    // Usage: const sound = Audio.load('sound.wav');
    static load(path) {
        // Check if SFX support is available
        if (typeof _sfx_load !== 'function') {
            console.log('Audio: SFX support not available. Ensure MGFX_ENABLE_SFX=ON');
            return new Audio();
        }
        const audio = new Audio();
        audio._native = _sfx_load(path);
        if (!audio._native) {
            console.log('Audio: Failed to load ' + path);
        }
        return audio;
    }

    // Check if sound loaded successfully
    get isValid() {
        return this._native && (typeof _sfx_isValid === 'function') && _sfx_isValid(this._native);
    }

    // Get duration in seconds
    get duration() {
        if (!this._native || typeof _sfx_duration !== 'function') return 0;
        return _sfx_duration(this._native);
    }

    // Play the sound (fire-and-forget)
    // volume: 0.0 to 1.0 (default 1.0)
    play(volume = 1.0) {
        if (this._native && typeof _sfx_play === 'function') {
            _sfx_play(this._native, volume);
        }
    }

    // Unload - now a no-op, GC handles cleanup
    unload() {
        this._native = null;
    }

    // Set master volume for all sounds (0.0 to 1.0)
    static setMasterVolume(volume) {
        if (typeof _sfx_setMasterVolume === 'function') {
            _sfx_setMasterVolume(volume);
        }
    }

    // Get current master volume
    static getMasterVolume() {
        if (typeof _sfx_getMasterVolume === 'function') {
            return _sfx_getMasterVolume();
        }
        return 1.0;
    }

    // Stop all currently playing sounds
    static stopAll() {
        if (typeof _sfx_stopAll === 'function') {
            _sfx_stopAll();
        }
    }

    // Get last error message
    static getLastError() {
        if (typeof _sfx_lastError === 'function') {
            return _sfx_lastError();
        }
        return 'SFX not available';
    }
}

// Path2D class - Extended with Skia PathBuilder features
class Path2D {
    constructor(pathOrSvg) {
        if (typeof pathOrSvg === 'object' && pathOrSvg !== null && !(pathOrSvg instanceof Path2D)) {
            // Internal: create from existing native object
            this._native = pathOrSvg;
        } else if (typeof pathOrSvg === 'string') {
            this._native = _path2d_create(pathOrSvg);
        } else if (pathOrSvg instanceof Path2D) {
            this._native = _path2d_create('');
            _path2d_addPath(this._native, pathOrSvg._native);
        } else {
            this._native = _path2d_create('');
        }
    }

    // === Basic path operations ===
    moveTo(x, y) { _path2d_moveTo(this._native, x, y); }
    lineTo(x, y) { _path2d_lineTo(this._native, x, y); }
    arc(x, y, radius, startAngle, endAngle, ccw = false) {
        _path2d_arc(this._native, x, y, radius, startAngle, endAngle, ccw);
    }
    arcTo(x1, y1, x2, y2, radius) { _path2d_arcTo(this._native, x1, y1, x2, y2, radius); }
    bezierCurveTo(cp1x, cp1y, cp2x, cp2y, x, y) {
        _path2d_bezierCurveTo(this._native, cp1x, cp1y, cp2x, cp2y, x, y);
    }
    quadraticCurveTo(cpx, cpy, x, y) { _path2d_quadraticCurveTo(this._native, cpx, cpy, x, y); }
    rect(x, y, w, h) { _path2d_rect(this._native, x, y, w, h); }
    roundRect(x, y, w, h, radii) { _path2d_roundRect(this._native, x, y, w, h, radii); }
    ellipse(x, y, rx, ry, rotation, startAngle, endAngle, ccw = false) {
        _path2d_ellipse(this._native, x, y, rx, ry, rotation, startAngle, endAngle, ccw);
    }
    closePath() { _path2d_closePath(this._native); }
    addPath(path) { _path2d_addPath(this._native, path._native); }

    // === Conic curves (weighted quadratic - precise circles/ellipses) ===
    // Weight of 1.0 is equivalent to quadraticCurveTo
    // Weight < 1.0 creates elliptical curves, weight > 1.0 creates hyperbolic curves
    conicTo(cpx, cpy, x, y, weight = 1.0) {
        _path2d_conicTo(this._native, cpx, cpy, x, y, weight);
    }

    // === Relative path commands (relative to current point) ===
    rMoveTo(dx, dy) { _path2d_rMoveTo(this._native, dx, dy); }
    rLineTo(dx, dy) { _path2d_rLineTo(this._native, dx, dy); }
    rQuadraticCurveTo(dcpx, dcpy, dx, dy) {
        _path2d_rQuadraticCurveTo(this._native, dcpx, dcpy, dx, dy);
    }
    rBezierCurveTo(dcp1x, dcp1y, dcp2x, dcp2y, dx, dy) {
        _path2d_rBezierCurveTo(this._native, dcp1x, dcp1y, dcp2x, dcp2y, dx, dy);
    }
    rConicTo(dcpx, dcpy, dx, dy, weight = 1.0) {
        _path2d_rConicTo(this._native, dcpx, dcpy, dx, dy, weight);
    }

    // === Add primitives directly ===
    addCircle(cx, cy, radius) { _path2d_addCircle(this._native, cx, cy, radius); }
    addOval(x, y, width, height) { _path2d_addOval(this._native, x, y, width, height); }
    addArc(x, y, width, height, startAngle, sweepAngle) {
        _path2d_addArc(this._native, x, y, width, height, startAngle, sweepAngle);
    }
    addPolygon(points, close = true) {
        // points can be [[x,y], [x,y], ...] or [x,y,x,y,...]
        let flat = points;
        if (points.length > 0 && Array.isArray(points[0])) {
            flat = points.flat();
        }
        _path2d_addPolygon(this._native, flat, close);
    }

    // === Path queries ===
    isEmpty() { return _path2d_isEmpty(this._native); }
    getBounds() { return _path2d_getBounds(this._native); }
    getTightBounds() { return _path2d_getTightBounds(this._native); }
    getLastPoint() { return _path2d_getLastPoint(this._native); }
    countPoints() { return _path2d_countPoints(this._native); }
    countVerbs() { return _path2d_countVerbs(this._native); }
    contains(x, y) { return _path2d_contains(this._native, x, y); }

    // === Fill type ===
    get fillType() { return _path2d_getFillType(this._native); }
    set fillType(value) { _path2d_setFillType(this._native, value); }

    // === Path modifications ===
    reset() { _path2d_reset(this._native); }
    transform(a, b, c, d, e, f) {
        _path2d_transform(this._native, a, b, c, d, e, f);
    }
    offset(dx, dy) { _path2d_offset(this._native, dx, dy); }
    reverse() { _path2d_reverse(this._native); }

    // === Boolean operations (modifies this path in place) ===
    op(otherPath, operation) {
        return _path2d_op(this._native, otherPath._native, operation);
    }

    // === Static boolean operations (return new paths) ===
    static unite(path1, path2) {
        const native = _path2d_unite(path1._native, path2._native);
        if (!native) return null;
        return new Path2D(native);
    }
    static intersect(path1, path2) {
        const native = _path2d_intersect(path1._native, path2._native);
        if (!native) return null;
        return new Path2D(native);
    }
    static subtract(path1, path2) {
        const native = _path2d_subtract(path1._native, path2._native);
        if (!native) return null;
        return new Path2D(native);
    }
    static exclude(path1, path2) {
        const native = _path2d_exclude(path1._native, path2._native);
        if (!native) return null;
        return new Path2D(native);
    }

    // === Path simplification ===
    simplify() { return _path2d_simplify(this._native); }

    // === Stroke to fill conversion ===
    strokeToFill(strokeWidth = 1, lineCap = 'butt', lineJoin = 'miter', miterLimit = 4) {
        const native = _path2d_strokeToFill(this._native, strokeWidth, lineCap, lineJoin, miterLimit);
        if (!native) return null;
        return new Path2D(native);
    }

    // === Export ===
    toSVGString() { return _path2d_toSVGString(this._native); }

    // === Raw data access ===
    getPoints() { return _path2d_getPoints(this._native); }
}

// RuntimeShader - SkSL runtime shader support
// Uniform types (matches mgfx::UniformType enum)
const UniformType = {
    Float: 0,
    Float2: 1,
    Float3: 2,
    Float4: 3,
    Float2x2: 4,
    Float3x3: 5,
    Float4x4: 6,
    Int: 7,
    Int2: 8,
    Int3: 9,
    Int4: 10
};

class RuntimeShader {
    // Create from SkSL source code
    // type: 'shader' (default), 'colorFilter', or 'blender'
    constructor(skslSource, type = 'shader') {
        if (typeof skslSource === 'object' && skslSource !== null) {
            // Internal: create from existing native object
            this._native = skslSource;
        } else {
            this._native = _shader_compile(skslSource, type);
            if (!this._native) {
                this._error = _shader_getError();
                throw new Error('Shader compilation failed: ' + this._error);
            }
        }
        this._type = type;
        this._uniforms = null;
    }

    // Load shader from file
    static fromFile(path, type = 'shader') {
        const native = _shader_compileFromFile(path, type);
        if (!native) {
            const error = _shader_getError();
            throw new Error('Shader compilation failed: ' + error);
        }
        const shader = new RuntimeShader(native);
        shader._type = type;
        return shader;
    }

    // Load shader from ResourceManager (supports res:// paths and embedded resources)
    static fromResource(path, type = 'shader') {
        const native = _shader_compileFromResource(path, type);
        if (!native) {
            const error = _shader_getError();
            throw new Error('Shader compilation failed: ' + error);
        }
        const shader = new RuntimeShader(native);
        shader._type = type;
        return shader;
    }

    // Check if shader is valid
    get isValid() {
        return _shader_isValid(this._native);
    }

    // Get shader source code
    get source() {
        return _shader_getSource(this._native);
    }

    // Get uniform metadata
    getUniforms() {
        if (!this._uniforms) {
            this._uniforms = _shader_getUniforms(this._native);
        }
        return this._uniforms;
    }

    // Set uniform value(s)
    // Usage:
    //   shader.setUniform('iTime', 1.5);
    //   shader.setUniform('iResolution', width, height);
    //   shader.setUniform('color', r, g, b, a);
    setUniform(name, ...values) {
        if (values.length === 0) return this;
        // Always use float uniforms (most common in shaders)
        // Use setUniformInt() explicitly for integer uniforms
        _shader_setUniformFloat(this._native, name, ...values);
        return this;
    }

    // Set integer uniform (for int/int2/int3/int4 uniforms)
    setUniformInt(name, ...values) {
        if (values.length === 0) return this;
        _shader_setUniformInt(this._native, name, ...values);
        return this;
    }

    // Set color uniform (RGBA, 0-1 range)
    setColor(name, r, g, b, a = 1.0) {
        _shader_setUniformColor(this._native, name, r, g, b, a);
        return this;
    }

    // Clear all uniform values
    clearUniforms() {
        _shader_clearUniforms(this._native);
        this._uniforms = null;
        return this;
    }

    // Set child shader (for shaders with 'uniform shader' declarations)
    // child can be a RawShader (from camera.makeShader()/image.makeShader())
    // or a RuntimeShader (auto-converted via makeChildShader())
    setChildShader(name, child) {
        if (child instanceof RuntimeShader) {
            child = child.makeChildShader();
        }
        _shader_setChildShader(this._native, name, child);
        return this;
    }

    // Convert this RuntimeShader to a RawShader for use as a child of another shader
    makeChildShader() {
        return _shader_makeRawShader(this._native);
    }

    // Clear all child shaders
    clearChildShaders() {
        _shader_clearChildShaders(this._native);
        return this;
    }

    // Draw shader to a rectangle
    // If no dimensions specified, fills the entire canvas
    draw(x = 0, y = 0, width = -1, height = -1) {
        _shader_draw(this._native, x, y, width, height);
        return this;
    }

    // Draw shader to full canvas
    drawFullscreen() {
        _shader_draw(this._native, 0, 0, -1, -1);
        return this;
    }

    // Get internal native object (for advanced use)
    get _nativeShader() {
        return this._native;
    }

    // Destroy shader - no-op, GC handles cleanup
    destroy() {
        // GC handles cleanup via finalizer
        this._native = null;
    }
}

)JS" R"JS(// SVGImage class - similar to HTML Image but for SVG
class SVGImage {
    constructor() {
        this._native = null;
        this._loaded = false;
        this._onload = null;
        this._onerror = null;
    }

    /**
     * Load SVG from a file path (relative to script base path)
     * @param {string} path - Path to SVG file
     */
    static async load(path) {
        const img = new SVGImage();
        return new Promise((resolve, reject) => {
            const native = _svg_loadFromFile(path);
            if (!native) {
                reject(new Error(`Failed to load SVG: ${path}`));
            } else {
                img._native = native;
                img._loaded = true;
                resolve(img);
            }
        });
    }

    /**
     * Create SVG from string content
     * @param {string} svgContent - SVG markup string
     */
    static fromString(svgContent) {
        const img = new SVGImage();
        const native = _svg_loadFromString(svgContent);
        if (!native) {
            throw new Error('Failed to parse SVG content');
        }
        img._native = native;
        img._loaded = true;
        return img;
    }

    /**
     * Get intrinsic width of SVG
     */
    get width() {
        return this._native ? _svg_getWidth(this._native) : 0;
    }

    /**
     * Get intrinsic height of SVG
     */
    get height() {
        return this._native ? _svg_getHeight(this._native) : 0;
    }

    /**
     * Check if the SVG is loaded and valid
     */
    get loaded() {
        return this._loaded && this._native;
    }

    /**
     * Set container size for responsive SVGs (percentage dimensions)
     * @param {number} width - Container width
     * @param {number} height - Container height
     */
    setContainerSize(width, height) {
        if (this._native) {
            _svg_setContainerSize(this._native, width, height);
        }
    }

    /**
     * Clean up resources - now a no-op, GC handles cleanup
     */
    dispose() {
        this._native = null;
        this._loaded = false;
    }
}
// CanvasRenderingContext2D class
class CanvasRenderingContext2D {
    constructor() {
        this._fillStyle = '#000000';
        this._strokeStyle = '#000000';
        this._lineWidth = 1;
        this._lineCap = 'butt';
        this._lineJoin = 'miter';
        this._miterLimit = 10;
        this._lineDashOffset = 0;
        this._font = '10px sans-serif';
        this._textAlign = 'start';
        this._textBaseline = 'alphabetic';
        this._globalAlpha = 1;
        this._globalCompositeOperation = 'source-over';
        this._shadowColor = 'transparent';
        this._shadowBlur = 0;
        this._shadowOffsetX = 0;
        this._shadowOffsetY = 0;
        this._lineDash = [];
    }

    get canvas() {
        return { width: _canvas_getWidth(), height: _canvas_getHeight() };
    }

    // State
    save() { _canvas_save(); }
    restore() { _canvas_restore(); }

    // Transform
    scale(x, y) { _canvas_scale(x, y); }
    rotate(angle) { _canvas_rotate(angle); }
    translate(x, y) { _canvas_translate(x, y); }
    transform(a, b, c, d, e, f) { _canvas_transform(a, b, c, d, e, f); }
    setTransform(a, b, c, d, e, f) { _canvas_setTransform(a, b, c, d, e, f); }
    resetTransform() { _canvas_resetTransform(); }

    // Rectangles
    clearRect(x, y, w, h) { _canvas_clearRect(x, y, w, h); }
    fillRect(x, y, w, h) { _canvas_fillRect(x, y, w, h); }
    strokeRect(x, y, w, h) { _canvas_strokeRect(x, y, w, h); }

    // Path
    beginPath() { _canvas_beginPath(); }
    closePath() { _canvas_closePath(); }
    moveTo(x, y) { _canvas_moveTo(x, y); }
    lineTo(x, y) { _canvas_lineTo(x, y); }
    arc(x, y, radius, startAngle, endAngle, ccw = false) {
        _canvas_arc(x, y, radius, startAngle, endAngle, ccw);
    }
    arcTo(x1, y1, x2, y2, radius) { _canvas_arcTo(x1, y1, x2, y2, radius); }
    bezierCurveTo(cp1x, cp1y, cp2x, cp2y, x, y) {
        _canvas_bezierCurveTo(cp1x, cp1y, cp2x, cp2y, x, y);
    }
    quadraticCurveTo(cpx, cpy, x, y) { _canvas_quadraticCurveTo(cpx, cpy, x, y); }
    rect(x, y, w, h) { _canvas_rect(x, y, w, h); }
    roundRect(x, y, w, h, radii) { _canvas_roundRect(x, y, w, h, radii); }
    ellipse(x, y, rx, ry, rotation, startAngle, endAngle, ccw = false) {
        _canvas_ellipse(x, y, rx, ry, rotation, startAngle, endAngle, ccw);
    }

    // Fill/stroke
    fill(pathOrRule) {
        if (pathOrRule instanceof Path2D) {
            _canvas_fill(pathOrRule._native);
        } else {
            _canvas_fill(-1);
        }
    }
    stroke(path) {
        if (path instanceof Path2D) {
            _canvas_stroke(path._native);
        } else {
            _canvas_stroke(-1);
        }
    }
    clip(path) {
        if (path instanceof Path2D) {
            _canvas_clip(path._native);
        } else {
            _canvas_clip(-1);
        }
    }

    // Text
    fillText(text, x, y, maxWidth) { _canvas_fillText(text, x, y); }
    strokeText(text, x, y, maxWidth) { _canvas_strokeText(text, x, y); }
    measureText(text) { return _canvas_measureText(text); }

    // SVG drawing
    /**
     * Draw an SVG image on the canvas
     * @param {SVGImage} svg - The SVGImage to draw
     * @param {number} dx - X position to draw at
     * @param {number} dy - Y position to draw at
     * @param {number} [dWidth] - Optional width to scale to
     * @param {number} [dHeight] - Optional height to scale to
     */
    drawSVG(svg, dx, dy, dWidth, dHeight) {
        if (!(svg instanceof SVGImage) || !svg.loaded) {
            console.warn('drawSVG: invalid or unloaded SVGImage');
            return;
        }
        if (dWidth !== undefined && dHeight !== undefined) {
            _canvas_drawSVG(svg._native, dx, dy, dWidth, dHeight);
        } else {
            _canvas_drawSVG(svg._native, dx, dy);
        }
    }

    // Gradients
    createLinearGradient(x0, y0, x1, y1) {
        return new CanvasGradient(_gradient_createLinear(x0, y0, x1, y1));
    }
    createRadialGradient(x0, y0, r0, x1, y1, r1) {
        return new CanvasGradient(_gradient_createRadial(x0, y0, r0, x1, y1, r1));
    }

    // Shader drawing methods
    // Fill a Path2D with a RuntimeShader
    fillWithShader(shader, path) {
        if (shader instanceof RuntimeShader && path instanceof Path2D) {
            _canvas_fillWithShader(shader._native, path._native);
        }
    }

    // Stroke a Path2D with a RuntimeShader
    strokeWithShader(shader, path) {
        if (shader instanceof RuntimeShader && path instanceof Path2D) {
            _canvas_strokeWithShader(shader._native, path._native, this._lineWidth);
        }
    }

    // Fill a rectangle with a RuntimeShader
    fillRectWithShader(shader, x, y, w, h) {
        if (shader instanceof RuntimeShader) {
            _canvas_fillRectWithShader(shader._native, x, y, w, h);
        }
    }

    // Images
    drawImage(image, ...args) {
        // Handle Offscreen3DTexture
        if (typeof Offscreen3DTexture !== 'undefined' && image instanceof Offscreen3DTexture) {
            // Update the SkImage wrapper before drawing
            image.updateImage();
            _offscreen3d_drawImage(image._native, ...args);
            return;
        }

        // Handle regular Image
        if (!(image instanceof Image)) {
            console.error('drawImage: first argument must be an Image or Offscreen3DTexture');
            return;
        }
        if (!image.complete) {
            console.warn('drawImage: image not loaded yet');
            return;
        }
        // Pass native image object
        _canvas_drawImage(image._native, ...args);
    }

    // Patterns
    createPattern(image, repetition = 'repeat') {
        if (!(image instanceof Image)) {
            console.error('createPattern: first argument must be an Image');
            return null;
        }
        if (!image.complete) {
            console.warn('createPattern: image not loaded yet');
            return null;
        }
        const native = _canvas_createPattern(image._native, repetition);
        if (!native) return null;
        return new CanvasPattern(native);
    }

    // Style properties
    get fillStyle() { return this._fillStyle; }
    set fillStyle(v) {
        this._fillStyle = v;
        if (v instanceof CanvasGradient) {
            _canvas_setFillStyle('gradient', v._native);
        } else if (v instanceof CanvasPattern) {
            _canvas_setFillStylePattern(v._native);
        } else {
            _canvas_setFillStyle('color', v);
        }
    }

    get strokeStyle() { return this._strokeStyle; }
    set strokeStyle(v) {
        this._strokeStyle = v;
        if (v instanceof CanvasGradient) {
            _canvas_setStrokeStyle('gradient', v._native);
        } else if (v instanceof CanvasPattern) {
            _canvas_setStrokeStylePattern(v._native);
        } else {
            _canvas_setStrokeStyle('color', v);
        }
    }

    get lineWidth() { return this._lineWidth; }
    set lineWidth(v) { this._lineWidth = v; _canvas_setLineWidth(v); }

    get lineCap() { return this._lineCap; }
    set lineCap(v) { this._lineCap = v; _canvas_setLineCap(v); }

    get lineJoin() { return this._lineJoin; }
    set lineJoin(v) { this._lineJoin = v; _canvas_setLineJoin(v); }

    get miterLimit() { return this._miterLimit; }
    set miterLimit(v) { this._miterLimit = v; _canvas_setMiterLimit(v); }

    getLineDash() { return this._lineDash.slice(); }
    setLineDash(segments) { this._lineDash = segments.slice(); _canvas_setLineDash(segments); }

    get lineDashOffset() { return this._lineDashOffset; }
    set lineDashOffset(v) { this._lineDashOffset = v; _canvas_setLineDashOffset(v); }

    get font() { return this._font; }
    set font(v) { this._font = v; _canvas_setFont(v); }

    get textAlign() { return this._textAlign; }
    set textAlign(v) { this._textAlign = v; _canvas_setTextAlign(v); }

    get textBaseline() { return this._textBaseline; }
    set textBaseline(v) { this._textBaseline = v; _canvas_setTextBaseline(v); }

    get globalAlpha() { return this._globalAlpha; }
    set globalAlpha(v) { this._globalAlpha = v; _canvas_setGlobalAlpha(v); }

    get globalCompositeOperation() { return this._globalCompositeOperation; }
    set globalCompositeOperation(v) { this._globalCompositeOperation = v; _canvas_setGlobalCompositeOperation(v); }

    get shadowColor() { return this._shadowColor; }
    set shadowColor(v) { this._shadowColor = v; _canvas_setShadowColor(v); }

    get shadowBlur() { return this._shadowBlur; }
    set shadowBlur(v) { this._shadowBlur = v; _canvas_setShadowBlur(v); }

    get shadowOffsetX() { return this._shadowOffsetX; }
    set shadowOffsetX(v) { this._shadowOffsetX = v; _canvas_setShadowOffsetX(v); }

    get shadowOffsetY() { return this._shadowOffsetY; }
    set shadowOffsetY(v) { this._shadowOffsetY = v; _canvas_setShadowOffsetY(v); }

    // Canvas element reference (for ctx.canvas.width/height)
    get canvas() { return canvas; }
}

// Global canvas context instance (set during requestAnimationFrame callbacks)
let ctx = new CanvasRenderingContext2D();

// Clay UI API (if available)
const Clay = {
    _initialized: false,
    _mouseX: 0,
    _mouseY: 0,
    _mousePressed: false,

    init: function(width, height) {
        if (typeof _clay_init === 'function') {
            _clay_init(width || canvas.width, height || canvas.height);
            this._initialized = true;
        }
        return this;
    },

    setDimensions: function(width, height) {
        if (this._initialized) _clay_setDimensions(width, height);
        return this;
    },

    setPointerState: function(x, y, pressed) {
        this._mouseX = x;
        this._mouseY = y;
        this._mousePressed = pressed;
        if (this._initialized) _clay_setPointerState(x, y, pressed);
        return this;
    },

    beginLayout: function() {
        if (this._initialized) _clay_beginLayout();
        return this;
    },

    endLayout: function() {
        if (this._initialized) _clay_endLayoutAndRender();
        return this;
    },

    element: function(id, layout, rect, callback) {
        if (!this._initialized) return this;
        const index = typeof layout === 'number' ? layout : 0;
        const actualLayout = typeof layout === 'object' ? layout : {};
        const actualRect = typeof rect === 'object' ? rect : null;
        _clay_openElement(id, index, actualLayout, actualRect);
        if (typeof callback === 'function') callback();
        else if (typeof rect === 'function') rect();
        else if (typeof layout === 'function') layout();
        _clay_closeElement();
        return this;
    },

    open: function(id, indexOrLayout, layoutOrRect, rect) {
        if (!this._initialized) return this;
        // Support both: open(id, layout, rect) and open(id, index, layout, rect)
        if (typeof indexOrLayout === 'number') {
            _clay_openElement(id, indexOrLayout, layoutOrRect || {}, rect || null);
        } else {
            _clay_openElement(id, 0, indexOrLayout || {}, layoutOrRect || null);
        }
        return this;
    },

    close: function() {
        if (this._initialized) _clay_closeElement();
        return this;
    },

    text: function(content, config) {
        if (this._initialized) _clay_text(content, config || {});
        return this;
    },

    isHovered: function() {
        return this._initialized && typeof _clay_isHovered === 'function' ? _clay_isHovered() : false;
    },

    setDebugEnabled: function(enabled) {
        if (this._initialized) _clay_setDebugEnabled(enabled);
        return this;
    }
};

// MenuItemFlags enum (matches C++ MenuItemFlags)
const MenuItemFlags = {
    None: 0,
    Disabled: 1,
    Checked: 2,
    Separator: 4,
    Title: 8
};

)JS" R"JS(// PopupMenu class - creates and manages native popup/context menus
class PopupMenu {
    constructor(title = '') {
        this._native = _popupmenu_create(title);
        this._items = [];
    }

    // Add a regular menu item
    // Returns this for chaining
    addItem(text, tag = -1, options = {}) {
        if (!this._native) return this;
        let flags = 0;
        if (options.disabled) flags |= MenuItemFlags.Disabled;
        if (options.checked) flags |= MenuItemFlags.Checked;
        _popupmenu_addItem(this._native, text, tag, flags);
        this._items.push({ text, tag, type: 'item' });
        return this;
    }

    // Add a disabled item
    addDisabledItem(text, tag = -1) {
        return this.addItem(text, tag, { disabled: true });
    }

    // Add a checked item
    addCheckedItem(text, tag = -1) {
        return this.addItem(text, tag, { checked: true });
    }

    // Add a separator line
    addSeparator() {
        if (!this._native) return this;
        _popupmenu_addSeparator(this._native);
        this._items.push({ type: 'separator' });
        return this;
    }

    // Add a section title (non-selectable header)
    addTitle(text) {
        if (!this._native) return this;
        _popupmenu_addTitle(this._native, text);
        this._items.push({ text, type: 'title' });
        return this;
    }

    // Add a submenu - transfers ownership to this menu
    addSubmenu(text, submenu, tag = -1) {
        if (!this._native) return this;
        if (!(submenu instanceof PopupMenu)) {
            throw new Error('submenu must be a PopupMenu instance');
        }
        _popupmenu_addSubmenu(this._native, submenu._native, text, tag);
        submenu._native = null; // Ownership transferred to parent
        this._items.push({ text, tag, type: 'submenu', submenu });
        return this;
    }

    // Set checked state for an item by index
    setChecked(index, checked) {
        if (!this._native) return this;
        _popupmenu_setChecked(this._native, index, checked);
        return this;
    }

    // Set disabled state for an item by index
    setDisabled(index, disabled) {
        if (!this._native) return this;
        _popupmenu_setDisabled(this._native, index, disabled);
        return this;
    }

    // Set radio checked (check one item, uncheck all others)
    setRadioChecked(index) {
        if (!this._native) return this;
        _popupmenu_setRadioChecked(this._native, index);
        return this;
    }

    // Get the number of items
    get itemCount() {
        if (!this._native) return 0;
        return _popupmenu_itemCount(this._native);
    }

    // Clear all items
    clear() {
        if (!this._native) return this;
        _popupmenu_clear(this._native);
        this._items = [];
        return this;
    }

    // Show the menu at a position (x, y)
    // Returns { index, tag } of selected item, or { index: -1, tag: -1 } if cancelled
    show(x, y) {
        if (!this._native) return { index: -1, tag: -1 };
        return _popupmenu_show(this._native, x, y);
    }

    // Show the menu anchored to a rectangle (e.g., below a button)
    // anchor: { x, y, width, height }
    // preferBelow: if true, show below the anchor; if false, above
    // Returns { index, tag } of selected item, or { index: -1, tag: -1 } if cancelled
    showAnchored(anchor, preferBelow = true) {
        if (!this._native) return { index: -1, tag: -1 };
        return _popupmenu_showAnchored(
            this._native,
            anchor.x, anchor.y, anchor.width, anchor.height,
            preferBelow
        );
    }

    // Destroy is now a no-op - GC handles cleanup
    destroy() {
        this._native = null;
    }
}

// TextStyle helper for ParagraphBuilder
class TextStyle {
    constructor(options = {}) {
        this.fontFamily = options.fontFamily ?? 'sans-serif';
        this.fontSize = options.fontSize ?? 14;
        this.color = options.color ?? '#FFFFFF';
        this.bold = options.bold ?? false;
        this.italic = options.italic ?? false;
        this.decoration = options.decoration ?? 'none';
        this.decorationColor = options.decorationColor ?? '#FFFFFF';
        this.letterSpacing = options.letterSpacing ?? 0;
        this.wordSpacing = options.wordSpacing ?? 0;
        this.backgroundColor = options.backgroundColor ?? '#00000000';
    }
}

// Paragraph class - represents a built, immutable paragraph
class Paragraph {
    constructor(native) {
        this._native = native;
    }

    // Layout the paragraph for a given width
    layout(width) {
        if (!this._native) return;
        _paragraph_layout(this._native, width);
    }

    // Paint the paragraph at position (x, y)
    paint(x, y) {
        if (!this._native) return;
        _paragraph_paint(this._native, x, y);
    }

    // Get height after layout
    get height() {
        if (!this._native) return 0;
        return _paragraph_getHeight(this._native);
    }

    // Get width (the constraint width passed to layout)
    get width() {
        if (!this._native) return 0;
        return _paragraph_getWidth(this._native);
    }

    // Get the minimum width that would fit the content
    get minIntrinsicWidth() {
        if (!this._native) return 0;
        return _paragraph_getMinIntrinsicWidth(this._native);
    }

    // Get the maximum width (if content had unlimited space)
    get maxIntrinsicWidth() {
        if (!this._native) return 0;
        return _paragraph_getMaxIntrinsicWidth(this._native);
    }

    // Get the width of the longest line
    get longestLine() {
        if (!this._native) return 0;
        return _paragraph_getLongestLine(this._native);
    }

    // Get alphabetic baseline
    get alphabeticBaseline() {
        if (!this._native) return 0;
        return _paragraph_getAlphabeticBaseline(this._native);
    }

    // Get number of lines
    get lineCount() {
        if (!this._native) return 0;
        return _paragraph_getLineCount(this._native);
    }

    // Get metrics for each line
    getLineMetrics() {
        if (!this._native) return [];
        return _paragraph_getLineMetrics(this._native);
    }

    // Hit test - get character index at coordinate (relative to paragraph origin)
    getGlyphPositionAtCoordinate(x, y) {
        if (!this._native) return 0;
        return _paragraph_getGlyphPositionAtCoordinate(this._native, x, y);
    }

    // Clean up native resources (no-op, GC handles cleanup)
    dispose() {
    }
}

// ParagraphBuilder class - builds styled paragraphs
class ParagraphBuilder {
    /**
     * Create a new ParagraphBuilder
     * @param {Object} options - Paragraph style options
     * @param {string} options.textAlign - 'left', 'right', 'center', 'justify', 'start', 'end'
     * @param {string} options.textDirection - 'ltr' or 'rtl'
     * @param {number} options.maxLines - Maximum number of lines (0 = unlimited)
     * @param {string} options.ellipsis - Ellipsis string (e.g., '...')
     * @param {number} options.lineHeight - Line height multiplier
     */
    constructor(options = {}) {
        const textAlign = options.textAlign ?? 'left';
        const textDirection = options.textDirection ?? 'ltr';
        const maxLines = options.maxLines ?? 0;
        const ellipsis = options.ellipsis ?? '';
        const lineHeight = options.lineHeight ?? 1.0;

        this._native = _paragraphBuilder_create(textAlign, textDirection, maxLines, ellipsis, lineHeight);
    }

    /**
     * Push a text style onto the style stack
     * @param {TextStyle|Object} style - Style to apply to subsequent text
     */
    pushStyle(style) {
        if (!this._native) return;
        const s = style instanceof TextStyle ? style : new TextStyle(style);
        _paragraphBuilder_pushStyle(
            this._native,
            s.fontFamily,
            s.fontSize,
            s.color,
            s.bold,
            s.italic,
            s.decoration,
            s.decorationColor,
            s.letterSpacing,
            s.wordSpacing,
            s.backgroundColor
        );
    }

    /**
     * Pop the top style from the stack
     */
    pop() {
        if (!this._native) return;
        _paragraphBuilder_pop(this._native);
    }

    /**
     * Add text with the current style
     * @param {string} text - Text to add
     */
    addText(text) {
        if (!this._native) return;
        _paragraphBuilder_addText(this._native, text);
    }

    /**
     * Build the paragraph (can be called multiple times)
     * @returns {Paragraph} The built paragraph
     */
    build() {
        if (!this._native) {
            throw new Error('ParagraphBuilder not initialized');
        }
        const native = _paragraphBuilder_build(this._native);
        if (!native) {
            throw new Error('Failed to build paragraph');
        }
        return new Paragraph(native);
    }

    /**
     * Reset the builder for reuse
     */
    reset() {
        if (!this._native) return;
        _paragraphBuilder_reset(this._native);
    }

    /**
     * Clean up native resources (no-op, GC handles cleanup)
     */
    dispose() {
    }

    /**
     * Register a custom font file for use with ParagraphBuilder
     * @param {string} path - Path to font file (relative to script or absolute)
     * @param {string} familyName - Family name to register the font under
     * @returns {boolean} True if font was registered successfully
     * @static
     */
    static registerFont(path, familyName) {
        return _font_register(path, familyName);
    }
}

// FontManager - enumerate system fonts
const FontManager = {
    /**
     * Get all font family names available on the system
     * @returns {string[]} Array of font family names sorted alphabetically
     */
    enumerateFamilies() {
        return _font_enumerateFamilies();
    },

    /**
     * Get available styles for a specific font family
     * @param {string} family - The font family name
     * @returns {Array<{name: string, weight: number, width: number, italic: boolean}>} Array of style info
     */
    getStyles(family) {
        return _font_getStyles(family);
    }
};

// TextInput - text editing widget
class TextInput {
    /**
     * Create a new TextInput
     * @param {Object} options - Configuration options
     * @param {boolean} options.multiline - Allow multiple lines (default: false)
     * @param {string} options.fontFamily - Font family name
     * @param {number} options.fontSize - Font size in points (default: 16)
     * @param {number} options.width - Width in pixels (default: 200)
     * @param {string} options.placeholder - Placeholder text when empty
     */
    constructor(options = {}) {
        this._native = _textInput_create(options);
    }

    /** Get the current text content */
    get text() {
        if (!this._native) return '';
        return _textInput_getText(this._native);
    }

    /** Set the text content */
    set text(value) {
        if (!this._native) return;
        _textInput_setText(this._native, value);
    }

    /** Check if input is focused */
    get focused() {
        if (!this._native) return false;
        return _textInput_isFocused(this._native);
    }

    /** Set focus state */
    set focused(value) {
        if (!this._native) return;
        _textInput_setFocused(this._native, value);
    }

    /** Get width in pixels */
    get width() {
        if (!this._native) return 0;
        return _textInput_getWidth(this._native);
    }

    /** Get height in pixels */
    get height() {
        if (!this._native) return 0;
        return _textInput_getHeight(this._native);
    }

    /** Check if there's a text selection */
    hasSelection() {
        if (!this._native) return false;
        return _textInput_hasSelection(this._native);
    }

    /** Select all text */
    selectAll() {
        if (!this._native) return;
        _textInput_selectAll(this._native);
    }

    /**
     * Handle mouse down event
     * @param {number} x - X coordinate relative to input
     * @param {number} y - Y coordinate relative to input
     */
    onMouseDown(x, y) {
        if (!this._native) return false;
        return _textInput_onMouseDown(this._native, x, y);
    }

    /**
     * Handle mouse drag event
     * @param {number} x - X coordinate relative to input
     * @param {number} y - Y coordinate relative to input
     */
    onMouseDrag(x, y) {
        if (!this._native) return false;
        return _textInput_onMouseDrag(this._native, x, y);
    }

    /**
     * Handle mouse up event
     * @param {number} x - X coordinate relative to input
     * @param {number} y - Y coordinate relative to input
     */
    onMouseUp(x, y) {
        if (!this._native) return false;
        return _textInput_onMouseUp(this._native, x, y);
    }

    /**
     * Handle key down event
     * @param {string} key - Key name (e.g., 'Backspace', 'ArrowLeft')
     * @param {boolean} shift - Shift key pressed
     * @param {boolean} ctrl - Ctrl key pressed
     * @param {boolean} alt - Alt key pressed
     * @param {boolean} meta - Meta/Cmd key pressed
     */
    onKeyDown(key, shift = false, ctrl = false, alt = false, meta = false) {
        if (!this._native) return false;
        return _textInput_onKeyDown(this._native, key, shift, ctrl, alt, meta);
    }

    /**
     * Handle text input event (for printable characters)
     * @param {string} text - Text to insert
     */
    onTextInput(text) {
        if (!this._native) return false;
        return _textInput_onTextInput(this._native, text);
    }

    /**
     * Paint the text input at a position
     * @param {number} x - X position
     * @param {number} y - Y position
     */
    paint(x, y) {
        if (!this._native) return;
        _textInput_paint(this._native, x, y);
    }

    /** Clean up native resources - now a no-op, GC handles cleanup */
    dispose() {
        this._native = null;
    }
}

)JS" R"JS(// Multi-window support
globalThis.mgfx = globalThis.mgfx || {};

/**
 * MgfxWindow - JavaScript wrapper for MGFX windows
 * Allows creating and controlling additional windows from JavaScript
 */
class MgfxWindow {
    constructor(id) {
        this._id = id;
        this._onRender = null;
        this._eventListeners = {};
    }

    /** Window ID */
    get id() { return this._id; }

    /** Get window position */
    get position() { return _mgfx_window_getPosition(this._id); }

    /** Set window position */
    setPosition(x, y) {
        _mgfx_window_setPosition(this._id, x, y);
        return this;
    }

    /** Get window size */
    get size() { return _mgfx_window_getSize(this._id); }

    /** Get window width */
    get width() {
        const s = _mgfx_window_getSize(this._id);
        return s ? s.width : 0;
    }

    /** Get window height */
    get height() {
        const s = _mgfx_window_getSize(this._id);
        return s ? s.height : 0;
    }

    /** Set window size */
    setSize(width, height) {
        _mgfx_window_setSize(this._id, width, height);
        return this;
    }

    /** Set window title */
    set title(value) {
        _mgfx_window_setTitle(this._id, String(value));
    }

    /** Check if window is still valid (not closed) */
    get isValid() {
        return _mgfx_window_isValid(this._id);
    }

    /** Close the window */
    close() {
        _mgfx_window_close(this._id);
    }

    /** Request window redraw */
    invalidate() {
        _mgfx_window_invalidate(this._id);
    }

    /**
     * Set a render callback for this window
     * The callback receives a timestamp and can use ctx to draw
     * @param {Function} callback - Function called each frame: (timestamp) => { ctx.fillRect(...); }
     */
    setRenderCallback(callback) {
        if (!callback) {
            _mgfx_window_setRenderCallback(this._id, '');
            this._renderCallback = null;
            return this;
        }
        // Store callback and create a globally accessible function
        const fnName = `_windowRender_${this._id}`;
        this._renderCallback = callback;
        globalThis[fnName] = (timestamp) => {
            if (this._renderCallback) {
                this._renderCallback(timestamp);
            }
        };
        _mgfx_window_setRenderCallback(this._id, fnName);
        return this;
    }

    /**
     * Set a click callback for this window
     * @param {Function} callback - Function called on click: (x, y) => { ... }
     */
    onClick(callback) {
        if (!callback) {
            _mgfx_window_setClickCallback(this._id, '');
            this._clickCallback = null;
            return this;
        }
        const fnName = `_windowClick_${this._id}`;
        this._clickCallback = callback;
        globalThis[fnName] = (x, y) => {
            if (this._clickCallback) {
                this._clickCallback(x, y);
            }
        };
        _mgfx_window_setClickCallback(this._id, fnName);
        return this;
    }

    /**
     * Set a mousemove callback for this window
     * @param {Function} callback - Function called on mouse move: (x, y) => { ... }
     */
    onMouseMove(callback) {
        if (!callback) {
            _mgfx_window_setMouseMoveCallback(this._id, '');
            this._mouseMoveCallback = null;
            return this;
        }
        const fnName = `_windowMouseMove_${this._id}`;
        this._mouseMoveCallback = callback;
        globalThis[fnName] = (x, y) => {
            if (this._mouseMoveCallback) {
                this._mouseMoveCallback(x, y);
            }
        };
        _mgfx_window_setMouseMoveCallback(this._id, fnName);
        return this;
    }

    /**
     * Set a keydown callback for this window
     * @param {Function} callback - Function called on key down: (event) => { ... }
     */
    onKeyDown(callback) {
        if (!callback) {
            _mgfx_window_setKeyDownCallback(this._id, '');
            this._keyDownCallback = null;
            return this;
        }
        const fnName = `_windowKeyDown_${this._id}`;
        this._keyDownCallback = callback;
        globalThis[fnName] = (event) => {
            if (this._keyDownCallback) {
                this._keyDownCallback(event);
            }
        };
        _mgfx_window_setKeyDownCallback(this._id, fnName);
        return this;
    }

    /**
     * Set a keyup callback for this window
     * @param {Function} callback - Function called on key up: (event) => { ... }
     */
    onKeyUp(callback) {
        if (!callback) {
            _mgfx_window_setKeyUpCallback(this._id, '');
            this._keyUpCallback = null;
            return this;
        }
        const fnName = `_windowKeyUp_${this._id}`;
        this._keyUpCallback = callback;
        globalThis[fnName] = (event) => {
            if (this._keyUpCallback) {
                this._keyUpCallback(event);
            }
        };
        _mgfx_window_setKeyUpCallback(this._id, fnName);
        return this;
    }

    /**
     * Set a focus callback for this window
     * @param {Function} callback - Function called when window gains focus
     */
    onFocus(callback) {
        if (!callback) {
            _mgfx_window_setFocusCallback(this._id, '');
            this._focusCallback = null;
            return this;
        }
        const fnName = `_windowFocus_${this._id}`;
        this._focusCallback = callback;
        globalThis[fnName] = () => {
            if (this._focusCallback) {
                this._focusCallback();
            }
        };
        _mgfx_window_setFocusCallback(this._id, fnName);
        return this;
    }

    /**
     * Set a blur callback for this window
     * @param {Function} callback - Function called when window loses focus
     */
    onBlur(callback) {
        if (!callback) {
            _mgfx_window_setBlurCallback(this._id, '');
            this._blurCallback = null;
            return this;
        }
        const fnName = `_windowBlur_${this._id}`;
        this._blurCallback = callback;
        globalThis[fnName] = () => {
            if (this._blurCallback) {
                this._blurCallback();
            }
        };
        _mgfx_window_setBlurCallback(this._id, fnName);
        return this;
    }

    /**
     * Set a resize callback for this window
     * @param {Function} callback - Function called on resize: (width, height) => { ... }
     */
    onResize(callback) {
        if (!callback) {
            _mgfx_window_setResizeCallback(this._id, '');
            this._resizeCallback = null;
            return this;
        }
        const fnName = `_windowResize_${this._id}`;
        this._resizeCallback = callback;
        globalThis[fnName] = (width, height) => {
            if (this._resizeCallback) {
                this._resizeCallback(width, height);
            }
        };
        _mgfx_window_setResizeCallback(this._id, fnName);
        return this;
    }

    /** Get the display scale factor (e.g., 2.0 for Retina) */
    get displayScale() {
        return _mgfx_window_getDisplayScale(this._id);
    }

    // Visibility methods

    /** Show the window */
    show() {
        _mgfx_window_show(this._id);
        return this;
    }

    /** Hide the window */
    hide() {
        _mgfx_window_hide(this._id);
        return this;
    }

    /** Check if window is visible */
    get isVisible() {
        return _mgfx_window_isVisible(this._id);
    }

    // Window state methods

    /** Minimize the window */
    minimize() {
        _mgfx_window_minimize(this._id);
        return this;
    }

    /** Maximize the window */
    maximize() {
        _mgfx_window_maximize(this._id);
        return this;
    }

    /** Restore the window from minimized/maximized state */
    restore() {
        _mgfx_window_restore(this._id);
        return this;
    }

    /** Check if window is minimized */
    get isMinimized() {
        return _mgfx_window_isMinimized(this._id);
    }

    /** Check if window is maximized */
    get isMaximized() {
        return _mgfx_window_isMaximized(this._id);
    }

    // Fullscreen methods

    /** Set fullscreen mode */
    setFullscreen(fullscreen) {
        _mgfx_window_setFullscreen(this._id, !!fullscreen);
        return this;
    }

    /** Check if window is fullscreen */
    get isFullscreen() {
        return _mgfx_window_isFullscreen(this._id);
    }

    // Focus methods

    /** Focus the window (bring to front and give keyboard focus) */
    focus() {
        _mgfx_window_focus(this._id);
        return this;
    }

    /** Raise the window (bring to front) */
    raise() {
        _mgfx_window_raise(this._id);
        return this;
    }

    /** Check if window has keyboard focus */
    get hasFocus() {
        return _mgfx_window_hasFocus(this._id);
    }

    /** Destroy the window and release resources */
    destroy() {
        // Clean up callbacks
        delete globalThis[`_windowRender_${this._id}`];
        delete globalThis[`_windowClick_${this._id}`];
        delete globalThis[`_windowMouseMove_${this._id}`];
        delete globalThis[`_windowKeyDown_${this._id}`];
        delete globalThis[`_windowKeyUp_${this._id}`];
        delete globalThis[`_windowFocus_${this._id}`];
        delete globalThis[`_windowBlur_${this._id}`];
        delete globalThis[`_windowResize_${this._id}`];
        _mgfx_destroyWindow(this._id);
    }
}

/**
 * Create a new window
 * @param {Object} options - Window configuration
 * @param {string} [options.title="Window"] - Window title
 * @param {number} [options.width=400] - Window width
 * @param {number} [options.height=300] - Window height
 * @param {boolean} [options.popup=false] - Create as popup (borderless, always on top)
 * @param {boolean} [options.transparent=false] - Enable transparency
 * @param {boolean} [options.resizable=true] - Allow resizing
 * @param {boolean} [options.borderless=false] - No title bar or decorations
 * @param {boolean} [options.alwaysOnTop=false] - Window stays above other windows
 * @param {boolean} [options.hidden=false] - Start hidden, call show() to display
 * @param {boolean} [options.minimized=false] - Start minimized
 * @param {boolean} [options.maximized=false] - Start maximized
 * @param {boolean} [options.fullscreen=false] - Start fullscreen
 * @param {boolean} [options.utility=false] - Utility window (skip taskbar/dock)
 * @param {boolean} [options.notFocusable=false] - Window cannot receive focus
 * @param {boolean} [options.centered=false] - Center window on screen
 * @param {number} [options.x] - Initial X position (undefined = let OS decide)
 * @param {number} [options.y] - Initial Y position (undefined = let OS decide)
 * @returns {MgfxWindow|null} The created window or null on failure
 */
mgfx.createWindow = function(options = {}) {
    const title = options.title || "Window";
    const width = options.width || 400;
    const height = options.height || 300;

    const configObj = {
        popup: !!options.popup,
        transparent: !!options.transparent,
        resizable: options.resizable !== false,
        borderless: !!options.borderless,
        alwaysOnTop: !!options.alwaysOnTop,
        // Extended options
        hidden: !!options.hidden,
        minimized: !!options.minimized,
        maximized: !!options.maximized,
        fullscreen: !!options.fullscreen,
        utility: !!options.utility,
        notFocusable: !!options.notFocusable,
        centered: !!options.centered
    };

    // Only add x/y if explicitly provided (allow undefined to mean "OS decides")
    if (typeof options.x === 'number') configObj.x = options.x;
    if (typeof options.y === 'number') configObj.y = options.y;

    const id = _mgfx_createWindow(title, width, height, configObj);

    if (id < 0) {
        console.error("Failed to create window - ensure JsContext was created with Context");
        return null;
    }

    return new MgfxWindow(id);
};

/**
 * Destroy a window
 * @param {MgfxWindow|number} windowOrId - Window object or window ID
 */
mgfx.destroyWindow = function(windowOrId) {
    const id = typeof windowOrId === 'object' ? windowOrId.id : windowOrId;
    _mgfx_destroyWindow(id);
};

/**
 * Get the number of open windows
 * @returns {number}
 */
mgfx.getWindowCount = function() {
    return _mgfx_getWindowCount();
};

)JS" R"JS(// ═══════════════════════════════════════════════════════════════════════════════
// WebView API - Embed web content in windows
// ═══════════════════════════════════════════════════════════════════════════════

/**
 * WebView class for embedding web content in a window
 * @example
 * const win = mgfx.createWindow({ title: 'WebView', width: 800, height: 600 });
 * const webView = new MgfxWebView(win);
 * webView.onReady(() => {
 *     webView.loadHTML('<h1>Hello World</h1>');
 * });
 * webView.onMessage((json) => {
 *     console.log('Message from WebView:', json);
 * });
 */
class MgfxWebView {
    /**
     * Create a WebView attached to a window
     * @param {MgfxWindow} window - The window to attach to
     * @param {Object} [config] - WebView configuration
     * @param {boolean} [config.opaque=true] - Opaque background (false for transparency)
     * @param {boolean} [config.enableDevTools=false] - Enable developer tools
     * @param {string} [config.customUrlScheme='mgfx'] - Custom URL scheme
     * @param {string} [config.webRoot=''] - Root directory for local files
     */
    constructor(window, config = {}) {
        this._window = window;
        this._windowId = window.id;
        this._messageCallback = null;
        this._readyCallback = null;
        this._loadedCallback = null;
        this._readyFired = false;

        // Set up callbacks before creating WebView
        const readyFnName = '_webviewReady_' + this._windowId;
        const loadedFnName = '_webviewLoaded_' + this._windowId;
        const messageFnName = '_webviewMessage_' + this._windowId;

        globalThis[readyFnName] = () => {
            this._readyFired = true;
            if (this._readyCallback) this._readyCallback();
        };
        globalThis[loadedFnName] = () => {
            if (this._loadedCallback) this._loadedCallback();
        };
        globalThis[messageFnName] = (json) => {
            if (this._messageCallback) this._messageCallback(json);
        };

        if (typeof _webview_setReadyCallback === 'function') {
            _webview_setReadyCallback(this._windowId, readyFnName);
            _webview_setLoadedCallback(this._windowId, loadedFnName);
            _webview_setMessageCallback(this._windowId, messageFnName);
        }

        // Create the WebView (pass config as separate args)
        if (typeof _webview_create === 'function') {
            const opaque = config.opaque !== false;
            const enableDevTools = !!config.enableDevTools;
            const customUrlScheme = config.customUrlScheme || 'mgfx';
            const webRoot = config.webRoot || '';
            this._created = _webview_create(this._windowId, opaque, enableDevTools, customUrlScheme, webRoot);
        } else {
            console.warn('WebView not available - build with MGFX_ENABLE_WEBVIEW=ON');
            this._created = false;
        }

        // Handle window resize
        window.onResize((width, height) => {
            if (typeof _webview_setBounds === 'function') {
                _webview_setBounds(this._windowId, 0, 0, width, height, window.displayScale);
            }
        });
    }

    /** Window ID this WebView is attached to */
    get windowId() { return this._windowId; }

    /** Whether the WebView was created successfully */
    get isValid() { return this._created; }

    /**
     * Load HTML content directly
     * @param {string} html - HTML string to load
     */
    loadHTML(html) {
        if (typeof _webview_loadHTML === 'function') {
            _webview_loadHTML(this._windowId, html);
        }
        return this;
    }

    /**
     * Navigate to a URL
     * @param {string} url - URL to load
     */
    loadURL(url) {
        if (typeof _webview_loadURL === 'function') {
            _webview_loadURL(this._windowId, url);
        }
        return this;
    }

    /**
     * Load a local file (relative to webRoot)
     * @param {string} path - File path relative to webRoot
     */
    loadFile(path) {
        if (typeof _webview_loadFile === 'function') {
            _webview_loadFile(this._windowId, path);
        }
        return this;
    }

    /** Reload the current page */
    reload() {
        if (typeof _webview_reload === 'function') {
            _webview_reload(this._windowId);
        }
        return this;
    }

    /**
     * Execute JavaScript in the WebView
     * @param {string} script - JavaScript code to execute
     * @param {Function} [callback] - Optional callback for result
     */
    evaluateJS(script, callback) {
        if (typeof _webview_evaluateJS === 'function') {
            if (callback) {
                const cbName = '_webviewEvalCb_' + this._windowId + '_' + Date.now();
                globalThis[cbName] = (result) => {
                    delete globalThis[cbName];
                    callback(result);
                };
                _webview_evaluateJS(this._windowId, script, cbName);
            } else {
                _webview_evaluateJS(this._windowId, script, '');
            }
        }
        return this;
    }

    /**
     * Set callback for when WebView is ready
     * @param {Function} callback - Called when WebView is ready to load content
     */
    onReady(callback) {
        this._readyCallback = callback;
        // If ready already fired (synchronous from open()), call callback now
        if (this._readyFired && callback) {
            callback();
        }
        return this;
    }

    /**
     * Set callback for when page content has loaded
     * @param {Function} callback - Called when page finishes loading
     */
    onLoaded(callback) {
        this._loadedCallback = callback;
        return this;
    }

    /**
     * Set callback for messages from JavaScript in the WebView
     * @param {Function} callback - Called with JSON string from mgfx.send()
     */
    onMessage(callback) {
        this._messageCallback = callback;
        return this;
    }

    /**
     * Update WebView bounds
     * @param {number} x - Left position
     * @param {number} y - Top position
     * @param {number} width - Width
     * @param {number} height - Height
     */
    setBounds(x, y, width, height) {
        if (typeof _webview_setBounds === 'function') {
            _webview_setBounds(this._windowId, x, y, width, height, this._window.displayScale);
        }
        return this;
    }

    /**
     * Show or hide the WebView
     * @param {boolean} hidden - true to hide, false to show
     */
    hide(hidden = true) {
        if (typeof _webview_hide === 'function') {
            _webview_hide(this._windowId, hidden);
        }
        return this;
    }

    /** Show the WebView */
    show() {
        return this.hide(false);
    }

    /** Destroy the WebView and release resources */
    destroy() {
        // Clean up global callbacks
        delete globalThis['_webviewReady_' + this._windowId];
        delete globalThis['_webviewLoaded_' + this._windowId];
        delete globalThis['_webviewMessage_' + this._windowId];

        if (typeof _webview_destroy === 'function') {
            _webview_destroy(this._windowId);
        }
        this._created = false;
    }
}

/**
 * Check if WebView support is available
 * @returns {boolean}
 */
mgfx.hasWebView = function() {
    return typeof _webview_create === 'function';
};

// ═══════════════════════════════════════════════════════════════════════════════
// Post-Processing API - Apply visual effects to canvas output
// ═══════════════════════════════════════════════════════════════════════════════

/**
 * Post-processing singleton for applying visual effects
 * @example
 * // Add a CRT monitor effect
 * postprocess.addEffect('crt', {
 *     scanlineIntensity: 0.3,
 *     curvature: 0.02,
 *     chromaticAberration: 0.003
 * });
 *
 * // Add vignette
 * postprocess.addEffect('vignette', { intensity: 0.5 });
 *
 * // Toggle effect
 * postprocess.setEffectEnabled('vignette', false);
 *
 * // Disable all effects
 * postprocess.enabled = false;
 */
const postprocess = {
    _initialized: false,

    /**
     * Initialize post-processing pipeline (called automatically on first use)
     */
    _init() {
        if (!this._initialized && typeof _postprocess_init === 'function') {
            this._initialized = _postprocess_init();
        }
        return this._initialized;
    },

    /**
     * Get/set whether post-processing is enabled
     */
    get enabled() {
        if (typeof _postprocess_isEnabled === 'function') {
            return _postprocess_isEnabled();
        }
        return false;
    },
    set enabled(value) {
        this._init();
        if (typeof _postprocess_setEnabled === 'function') {
            _postprocess_setEnabled(value);
        }
    },

    /**
     * Add an effect by name with optional parameters
     * @param {string} name - Effect name: vignette, pixelate, chromatic, colorgrade, crt, filmgrain, bloom
     * @param {Object} [params] - Initial effect parameters
     * @returns {boolean} True if effect was added successfully
     *
     * Effect parameters:
     * - vignette: intensity (0-1), radius (0-1), softness (0-1)
     * - pixelate: pixelSize (e.g., 8)
     * - chromatic: amount (0-0.1), angle (radians)
     * - colorgrade: saturation, contrast, brightness (-1 to 1), gamma, temperature (-1 to 1)
     * - crt: scanlineIntensity, curvature, chromaticAberration, vignetteIntensity, flickerIntensity, noiseIntensity
     * - filmgrain: intensity (0-1), speed, colored (bool)
     * - bloom: threshold (0-1), intensity, blurPasses (int)
     */
    addEffect(name, params = {}) {
        if (typeof _postprocess_addEffect === 'function') {
            return _postprocess_addEffect(name, params);
        }
        return false;
    },

    /**
     * Remove an effect by name
     * @param {string} name - Effect name
     */
    removeEffect(name) {
        if (typeof _postprocess_removeEffect === 'function') {
            _postprocess_removeEffect(name);
        }
    },

    /**
     * Remove all effects
     */
    clearEffects() {
        if (typeof _postprocess_clearEffects === 'function') {
            _postprocess_clearEffects();
        }
    },

    /**
     * Set a parameter on an effect
     * @param {string} effectName - Name of the effect
     * @param {string} paramName - Parameter name
     * @param {number} value - Parameter value
     */
    setEffectParam(effectName, paramName, value) {
        if (typeof _postprocess_setEffectParam === 'function') {
            _postprocess_setEffectParam(effectName, paramName, value);
        }
    },

    /**
     * Enable or disable a specific effect
     * @param {string} effectName - Name of the effect
     * @param {boolean} enabled - Whether to enable or disable
     */
    setEffectEnabled(effectName, enabled) {
        if (typeof _postprocess_setEffectEnabled === 'function') {
            _postprocess_setEffectEnabled(effectName, enabled);
        }
    },

    /**
     * Check if a specific effect is enabled
     * @param {string} effectName - Name of the effect
     * @returns {boolean}
     */
    isEffectEnabled(effectName) {
        if (typeof _postprocess_isEffectEnabled === 'function') {
            return _postprocess_isEffectEnabled(effectName);
        }
        return false;
    },

    /**
     * Set animation time for animated effects (CRT flicker, film grain)
     * Typically called with the frame timestamp
     * @param {number} time - Time in seconds
     */
    setTime(time) {
        if (typeof _postprocess_setTime === 'function') {
            _postprocess_setTime(time);
        }
    },

    /**
     * Get list of available effect names
     * @returns {string[]}
     */
    getAvailableEffects() {
        if (typeof _postprocess_getAvailableEffects === 'function') {
            return _postprocess_getAvailableEffects();
        }
        return [];
    },

    /**
     * Get list of currently active effects
     * @returns {string[]}
     */
    getActiveEffects() {
        if (typeof _postprocess_getActiveEffects === 'function') {
            return _postprocess_getActiveEffects();
        }
        return [];
    },

    /**
     * Set the effective resolution for effects
     * Use this when the canvas area is smaller than the window (e.g., split view)
     * @param {number} width - Effective canvas width
     * @param {number} height - Effective canvas height
     */
    setResolution(width, height) {
        if (typeof _postprocess_setResolution === 'function') {
            _postprocess_setResolution(width, height);
        }
    }
};

)JS" R"JS(// Overlay canvas object - mirrors canvas but uses overlay width/height
const overlay = {
    get width() { return canvas.width; },
    get height() { return canvas.height; }
};

// OverlayRenderingContext2D - same API as ctx but renders after post-processing
class OverlayRenderingContext2D {
    constructor() {
        this._fillStyle = '#000000';
        this._strokeStyle = '#000000';
        this._lineWidth = 1;
        this._lineCap = 'butt';
        this._lineJoin = 'miter';
        this._font = '10px sans-serif';
        this._textAlign = 'start';
        this._textBaseline = 'alphabetic';
        this._globalAlpha = 1;
        this._globalCompositeOperation = 'source-over';
        this._shadowColor = 'transparent';
        this._shadowBlur = 0;
        this._shadowOffsetX = 0;
        this._shadowOffsetY = 0;
    }

    get canvas() { return overlay; }

    // State
    save() { _overlay_save(); }
    restore() { _overlay_restore(); }

    // Transform
    scale(x, y) { _overlay_scale(x, y); }
    rotate(angle) { _overlay_rotate(angle); }
    translate(x, y) { _overlay_translate(x, y); }
    resetTransform() { _overlay_resetTransform(); }

    // Rectangles
    clearRect(x, y, w, h) { _overlay_clearRect(x, y, w, h); }
    fillRect(x, y, w, h) { _overlay_fillRect(x, y, w, h); }
    strokeRect(x, y, w, h) { _overlay_strokeRect(x, y, w, h); }

    // Path
    beginPath() { _overlay_beginPath(); }
    closePath() { _overlay_closePath(); }
    moveTo(x, y) { _overlay_moveTo(x, y); }
    lineTo(x, y) { _overlay_lineTo(x, y); }
    arc(x, y, radius, startAngle, endAngle, ccw = false) {
        _overlay_arc(x, y, radius, startAngle, endAngle, ccw);
    }
    rect(x, y, w, h) { _overlay_rect(x, y, w, h); }
    roundRect(x, y, w, h, radii) { _overlay_roundRect(x, y, w, h, radii); }

    // Fill/stroke
    fill() { _overlay_fill(); }
    stroke() { _overlay_stroke(); }

    // Text
    fillText(text, x, y, maxWidth) { _overlay_fillText(text, x, y); }
    strokeText(text, x, y, maxWidth) { _overlay_strokeText(text, x, y); }
    measureText(text) { return _overlay_measureText(text); }

    // Style properties
    get fillStyle() { return this._fillStyle; }
    set fillStyle(v) { this._fillStyle = v; _overlay_setFillStyle(v); }

    get strokeStyle() { return this._strokeStyle; }
    set strokeStyle(v) { this._strokeStyle = v; _overlay_setStrokeStyle(v); }

    get lineWidth() { return this._lineWidth; }
    set lineWidth(v) { this._lineWidth = v; _overlay_setLineWidth(v); }

    get lineCap() { return this._lineCap; }
    set lineCap(v) { this._lineCap = v; _overlay_setLineCap(v); }

    get lineJoin() { return this._lineJoin; }
    set lineJoin(v) { this._lineJoin = v; _overlay_setLineJoin(v); }

    get font() { return this._font; }
    set font(v) { this._font = v; _overlay_setFont(v); }

    get textAlign() { return this._textAlign; }
    set textAlign(v) { this._textAlign = v; _overlay_setTextAlign(v); }

    get textBaseline() { return this._textBaseline; }
    set textBaseline(v) { this._textBaseline = v; _overlay_setTextBaseline(v); }

    get globalAlpha() { return this._globalAlpha; }
    set globalAlpha(v) { this._globalAlpha = v; _overlay_setGlobalAlpha(v); }

    get globalCompositeOperation() { return this._globalCompositeOperation; }
    set globalCompositeOperation(v) { this._globalCompositeOperation = v; _overlay_setGlobalCompositeOperation(v); }

    get shadowColor() { return this._shadowColor; }
    set shadowColor(v) { this._shadowColor = v; _overlay_setShadowColor(v); }

    get shadowBlur() { return this._shadowBlur; }
    set shadowBlur(v) { this._shadowBlur = v; _overlay_setShadowBlur(v); }

    get shadowOffsetX() { return this._shadowOffsetX; }
    set shadowOffsetX(v) { this._shadowOffsetX = v; _overlay_setShadowOffsetX(v); }

    get shadowOffsetY() { return this._shadowOffsetY; }
    set shadowOffsetY(v) { this._shadowOffsetY = v; _overlay_setShadowOffsetY(v); }
}

// Global overlay context instance
let overlayCtx = new OverlayRenderingContext2D();

// Overlay render callback storage
var _overlayRenderCallback = null;

/**
 * Set a callback function to be called for overlay rendering (after post-processing)
 * Use this for HUD elements that should NOT be affected by CRT/bloom effects
 * @param {Function} callback - Function to call, receives no arguments
 * @example
 * setOverlayRender(function() {
 *     overlayCtx.font = '24px monospace';
 *     overlayCtx.fillStyle = '#fff';
 *     overlayCtx.fillText('SCORE: ' + score, 20, 40);
 * });
 */
function setOverlayRender(callback) {
    _overlayRenderCallback = callback;
}

// Internal function called by C++ to invoke overlay render callback
globalThis._jsOverlayRender = function() {
    if (_overlayRenderCallback) {
        _overlayRenderCallback();
    }
};

// ImGui bindings - expose Dear ImGui widgets to JavaScript
const imgui = {
    // Window management
    begin(name, flags = 0) { return _imgui_begin(name, flags); },
    end() { _imgui_end(); },

    // Text
    text(str) { _imgui_text(String(str)); },
    textColored(rgba, str) { _imgui_textColored(rgba[0], rgba[1], rgba[2], rgba[3] || 1, String(str)); },
    textDisabled(str) { _imgui_textDisabled(String(str)); },

    // Buttons
    button(label, width = 0, height = 0) { return _imgui_button(label, width, height); },
    smallButton(label) { return _imgui_smallButton(label); },

    // Checkbox
    checkbox(label, value) { return _imgui_checkbox(label, value); },

    // Sliders
    sliderFloat(label, value, min, max) { return _imgui_sliderFloat(label, value, min, max); },
    sliderInt(label, value, min, max) { return _imgui_sliderInt(label, value, min, max); },

    // Input
    inputText(label, value, maxLen = 256) { return _imgui_inputText(label, value, maxLen); },

    // Combo box
    combo(label, index, items) { return _imgui_combo(label, index, items); },

    // Color picker
    colorEdit3(label, rgb) { return _imgui_colorEdit3(label, rgb[0], rgb[1], rgb[2]); },
    colorEdit4(label, rgba) { return _imgui_colorEdit4(label, rgba[0], rgba[1], rgba[2], rgba[3] || 1); },

    // Progress bar
    progressBar(fraction, width = -1, height = 0, overlay = '') {
        _imgui_progressBar(fraction, width, height, overlay);
    },

    // Layout
    separator() { _imgui_separator(); },
    sameLine(offset = 0, spacing = -1) { _imgui_sameLine(offset, spacing); },
    spacing() { _imgui_spacing(); },
    newLine() { _imgui_newLine(); },
    indent(width = 0) { _imgui_indent(width); },
    unindent(width = 0) { _imgui_unindent(width); },

    // Tree nodes
    treeNode(label) { return _imgui_treeNode(label); },
    treePop() { _imgui_treePop(); },
    collapsingHeader(label, flags = 0) { return _imgui_collapsingHeader(label, flags); },

    // Window utilities
    setNextWindowPos(x, y, cond = 0) { _imgui_setNextWindowPos(x, y, cond); },
    setNextWindowSize(w, h, cond = 0) { _imgui_setNextWindowSize(w, h, cond); },

    // State queries
    isItemHovered() { return _imgui_isItemHovered(); },
    isItemClicked(button = 0) { return _imgui_isItemClicked(button); },
    isItemActive() { return _imgui_isItemActive(); },

    // Tooltip
    beginTooltip() { return _imgui_beginTooltip(); },
    endTooltip() { _imgui_endTooltip(); },
    setTooltip(text) { _imgui_setTooltip(String(text)); },

    // Condition constants
    Cond: {
        None: 0,
        Always: 1,
        Once: 2,
        FirstUseEver: 4,
        Appearing: 8
    },

    // Window flags
    WindowFlags: {
        None: 0,
        NoTitleBar: 1,
        NoResize: 2,
        NoMove: 4,
        NoScrollbar: 8,
        NoScrollWithMouse: 16,
        NoCollapse: 32,
        AlwaysAutoResize: 64,
        NoBackground: 128,
        NoSavedSettings: 256,
        NoMouseInputs: 512,
        MenuBar: 1024,
        HorizontalScrollbar: 2048,
        NoFocusOnAppearing: 4096,
        NoBringToFrontOnFocus: 8192,
        AlwaysVerticalScrollbar: 16384,
        AlwaysHorizontalScrollbar: 32768,
        NoNavInputs: 65536,
        NoNavFocus: 131072,
        UnsavedDocument: 262144,
        NoNav: 196608,
        NoDecoration: 43,
        NoInputs: 197120
    }
};

// ImGui render callback storage
var _imguiRenderCallback = null;

/**
 * Set a callback function to be called for ImGui rendering
 * @param {Function} callback - Function to call, receives no arguments
 * @example
 * setImGuiRender(function() {
 *     if (imgui.begin('Settings')) {
 *         volume = imgui.sliderFloat('Volume', volume, 0, 1);
 *     }
 *     imgui.end();
 * });
 */
function setImGuiRender(callback) {
    _imguiRenderCallback = callback;
}

// Internal function called by C++ to invoke ImGui render callback
globalThis._jsImGuiRender = function() {
    if (_imguiRenderCallback) {
        _imguiRenderCallback();
    }
};
)JS" R"JS(// ---------------------------------------------------------------------------
// Game controllers, as in the browser's Gamepad API
//
//   const pads = navigator.getGamepads();      // [Gamepad | null], by index
//   window.addEventListener('gamepadconnected', e => console.log(e.gamepad.id));
//
// Gamepads use the W3C "standard" layout: buttons[0..3] = A/B/X/Y (south, east,
// west, north), 4/5 = shoulders, 6/7 = triggers (analog .value), 8 = back,
// 9 = start, 10/11 = stick clicks, 12..15 = d-pad up/down/left/right,
// 16 = guide, 17 = touchpad click; axes = [leftX, leftY, rightX, rightY].
//
// MGFX additions: gamepad.name, .type ('xbox360', 'ps5', ...), .battery,
// .touch, .extraButtons (paddles, misc1...), .setLED(r, g, b),
// .setPlayerIndex(n), .enableSensor('gyroscope' | 'accelerometer'),
// .sensor(name) -> [x, y, z], .vibrationActuator.playEffect('trigger-rumble'),
// and events 'gamepadbuttondown' / 'gamepadbuttonup' / 'gamepadaxismove'.
// ---------------------------------------------------------------------------
class GamepadButton {
    constructor(pressed, value) {
        this.pressed = pressed;
        this.touched = pressed || value > 0;
        this.value = value;
    }
}

class GamepadHapticActuator {
    constructor(sdlId, hasTriggers) {
        this._id = sdlId;
        this.type = 'dual-rumble';
        this.effects = hasTriggers ? ['dual-rumble', 'trigger-rumble'] : ['dual-rumble'];
    }
    playEffect(type, params = {}) {
        const run = () => {
            const duration = params.duration ?? 200;
            let ok;
            if (type === 'trigger-rumble') {
                ok = _gamepad_rumbleTriggers(this._id, params.leftTrigger ?? 0, params.rightTrigger ?? 0, duration);
                if (params.strongMagnitude !== undefined || params.weakMagnitude !== undefined) {
                    _gamepad_rumble(this._id, params.strongMagnitude ?? 0, params.weakMagnitude ?? 0, duration);
                }
            } else if (type === 'dual-rumble') {
                ok = _gamepad_rumble(this._id, params.strongMagnitude ?? 0, params.weakMagnitude ?? 0, duration);
            } else {
                return Promise.reject(new Error(`Unsupported haptic effect: ${type}`));
            }
            return new Promise(resolve => setTimeout(() => resolve(ok ? 'complete' : 'preempted'), duration));
        };
        const delay = params.startDelay ?? 0;
        if (delay > 0) {
            return new Promise(resolve => setTimeout(() => run().then(resolve), delay));
        }
        return run();
    }
    reset() {
        _gamepad_rumble(this._id, 0, 0, 0);
        _gamepad_rumbleTriggers(this._id, 0, 0, 0);
        return Promise.resolve('complete');
    }
}

class Gamepad {
    constructor(d) {
        this._sdlId = d.sdlId;
        this.id = d.id;
        this.index = d.index;
        this.connected = d.connected;
        this.mapping = 'standard';
        this.timestamp = d.timestamp;
        this.buttons = d.buttons.map(b => new GamepadButton(!!b[0], b[1]));
        this.axes = d.axes;
        this.vibrationActuator = d.hasRumble || d.hasTriggerRumble
            ? new GamepadHapticActuator(d.sdlId, d.hasTriggerRumble) : null;
        // MGFX additions
        this.name = d.name;
        this.type = d.type;
        this.triggers = d.triggers;
        this.extraButtons = d.extraButtons;
        this.touch = d.touch;
        this.touchpads = d.touchpads;
        this.battery = d.battery;
        this.playerIndex = d.playerIndex;
        this.wireless = d.wireless;
        this.hasLED = d.hasLED;
        this.hasAccelerometer = d.hasAccelerometer;
        this.hasGyroscope = d.hasGyroscope;
    }
    setLED(r, g, b) { return _gamepad_setLED(this._sdlId, r, g, b); }
    setPlayerIndex(n) { return _gamepad_setPlayerIndex(this._sdlId, n); }
    enableSensor(name, enabled = true) { return _gamepad_setSensorEnabled(this._sdlId, String(name), !!enabled); }
    sensor(name) {
        const json = _gamepad_sensorData(this._sdlId, String(name));
        return json ? JSON.parse(json) : null;
    }
}

// Last known Gamepad per SDL id, so disconnect events can still describe it
const _gamepadLast = new Map();

function _gamepadFromJson(d) {
    const pad = new Gamepad(d);
    _gamepadLast.set(d.sdlId, pad);
    return pad;
}

function _gamepadForId(sdlId) {
    const json = _gamepad_get(sdlId);
    const d = json ? JSON.parse(json) : null;
    if (d) return _gamepadFromJson(d);
    const last = _gamepadLast.get(sdlId);
    if (last) last.connected = false;
    return last ?? null;
}

// Event object for gamepad events; .gamepad is only read from the device when used
function _gamepadEvent(sdlId, fields, disconnected) {
    const ev = Object.assign({}, fields);
    let pad;
    Object.defineProperty(ev, 'gamepad', {
        enumerable: true,
        get() {
            if (pad === undefined) {
                pad = _gamepadForId(sdlId);
                if (disconnected && pad) {
                    pad.connected = false;
                    _gamepadLast.delete(sdlId);
                }
            }
            return pad;
        }
    });
    return ev;
}

if (typeof navigator === 'undefined') {
    globalThis.navigator = {};
}
navigator.getGamepads = function() {
    const list = JSON.parse(_gamepad_list());
    const out = [];
    for (const d of list) {
        out[d.index] = _gamepadFromJson(d);
    }
    for (let i = 0; i < out.length; i++) {
        if (out[i] === undefined) out[i] = null;
    }
    return out;
};
// Virtual gamepad for trying scripts without a controller. Button names are
// SDL's: 'a' (south), 'b', 'x', 'y', 'back', 'guide', 'start', 'leftstick',
// 'rightstick', 'leftshoulder', 'rightshoulder', 'dpup', 'dpdown', 'dpleft',
// 'dpright', 'touchpad', ...; axes: 'leftx', 'lefty', 'rightx', 'righty',
// 'lefttrigger', 'righttrigger'. type: 'xboxone', 'ps5', 'switchpro', ...
// Returns null until controller support has started (after the first frame).
navigator.attachVirtualGamepad = function(name = 'MGFX Virtual Gamepad', type = 'xboxone') {
    const id = _gamepad_attachVirtual(String(name), String(type));
    if (!id) return null;
    return {
        id,
        setButton(button, down) { return _gamepad_setVirtualButton(id, String(button), !!down); },
        setAxis(axis, value) { return _gamepad_setVirtualAxis(id, String(axis), +value); },
        setTouch(down, x, y) { return _gamepad_setVirtualTouch(id, !!down, +x, +y); },
        detach() { return _gamepad_detachVirtual(id); },
    };
};
// Add SDL_GameControllerDB mappings ("guid,name,a:b0,..." lines)
navigator.addGamepadMappings = function(text) { return _gamepad_addMappings(String(text)); };

// Browser code listens for gamepad events on window
window.addEventListener = function(type, callback) { return canvas.addEventListener(type, callback); };
window.removeEventListener = function(type, fnName) { return canvas.removeEventListener(type, fnName); };
)JS";

        try {
            jsContext->eval(preamble);
        } catch (const std::exception& e) {
            mgfx::log::error("JS preamble error: {}", e.what());
        }
    }

    // Runs a script callback. eval() does not throw for an error in the
    // script: it leaves the exception on the context, to be reported here.
    void evalCallback(const std::string& code)
    {
        jsContext->eval(code);
        if (jsContext->hasException()) {
            reportError(jsContext->getExceptionMessage());
            jsContext->clearException();
        }
    }

    void reportError(const std::string& message, const std::string& stack = "")
    {
        if (errorCallback) {
            errorCallback(message, stack);
        } else {
            mgfx::log::error("[JS Error] {}", message);
            if (!stack.empty()) {
                mgfx::log::error("{}", stack);
            }
        }
    }
};

// JsContext implementation
JsContext::JsContext(Window* window)
    : impl_(std::make_unique<Impl>(window, g_defaultEngineType))
{
}

JsContext::JsContext(Window* window, JsEngineType engineType)
    : impl_(std::make_unique<Impl>(window, engineType))
{
}

JsContext::JsContext(Context* context, Window* primaryWindow)
    : impl_(std::make_unique<Impl>(context, primaryWindow, g_defaultEngineType))
{
}

JsContext::JsContext(Context* context, Window* primaryWindow, JsEngineType engineType)
    : impl_(std::make_unique<Impl>(context, primaryWindow, engineType))
{
}

JsContext::~JsContext()
{
    // Clear window's post-process pipeline before destroying impl
    // (otherwise window holds a dangling pointer after impl is destroyed)
#ifdef MGFX_HAS_GRAPHITE
    if (impl_ && impl_->window) {
        impl_->window->setPostProcessPipeline(nullptr);
    }
#endif
}

JsContext::JsContext(JsContext&&) noexcept = default;
JsContext& JsContext::operator=(JsContext&&) noexcept = default;

bool JsContext::loadModule(const std::string& path)
{
    return loadModule(std::filesystem::path(path));
}

bool JsContext::loadModule(const std::filesystem::path& path)
{
    std::filesystem::path fullPath;
    if (path.is_absolute()) {
        fullPath = path;
    } else {
        fullPath = impl_->basePath_ / path;
    }

    impl_->entryModulePath_ = fullPath.string();

    auto content = readFile(fullPath);
    if (! content) {
        impl_->reportError("Failed to read module: " + fullPath.string());
        return false;
    }

    // Store base path for relative imports
    auto moduleDir = fullPath.parent_path();

    try {
        impl_->jsContext->evalModule(
            *content,
            fullPath.filename().string().c_str(),
            [moduleDir](std::string_view specifier) -> std::optional<std::string> {
                std::filesystem::path importPath(specifier);
                std::filesystem::path resolvedPath;

                if (importPath.is_absolute()) {
                    resolvedPath = importPath;
                } else {
                    resolvedPath = moduleDir / importPath;
                }

                // QuickJS normalizes relative imports against the public module
                // name, so ./three.core.js inside three/webgpu is three/three.core.js.
                constexpr std::string_view addons = "three/addons/";
                if (specifier == "three" || specifier == "three/webgpu" ||
                    specifier == "three/tsl" || specifier == "three/three.core.js" ||
                    specifier.starts_with(addons)) {
                    // Keep a single module identity across add-ons and application imports.
                    if (specifier == "three")
                        return "export * from 'three/webgpu'; export { WebGPURenderer as WebGLRenderer } from 'three/webgpu';";
                    auto dir = std::filesystem::absolute(moduleDir.empty() ? "." : moduleDir);
                    while (!dir.empty()) {
                        auto package = dir / "node_modules" / "three";
                        if (std::filesystem::is_directory(package)) {
                            if (specifier.starts_with(addons))
                                return readFile(package / "examples/jsm" / specifier.substr(addons.size()));
                            if (specifier == "three/tsl")
                                return readFile(package / "build/three.tsl.js");
                            if (specifier == "three/three.core.js")
                                return readFile(package / "build/three.core.js");
                            return readFile(package / "build/three.webgpu.js");
                        }
                        if (dir == dir.parent_path()) break;
                        dir = dir.parent_path();
                    }
                }
                return readFile(resolvedPath);
            }
        );
        // Check for exceptions after module evaluation
        if (impl_->jsContext->hasException()) {
            impl_->reportError(impl_->jsContext->getExceptionMessage());
            impl_->jsContext->clearException();
            return false;
        }
        return true;
    } catch (const std::exception& e) {
        impl_->reportError(e.what());
        return false;
    }
}

bool JsContext::executeScript(const std::string& code, const std::string& filename)
{
    (void)filename;
    try {
        impl_->jsContext->eval(code);
        if (impl_->jsContext->hasException()) {
            impl_->reportError(impl_->jsContext->getExceptionMessage());
            impl_->jsContext->clearException();
            return false;
        }
        return true;
    } catch (const std::exception& e) {
        impl_->reportError(e.what());
        return false;
    }
}

void JsContext::reload()
{
    // Store entry module path
    auto entryPath = impl_->entryModulePath_;
    auto basePath = impl_->basePath_;
    auto errCallback = impl_->errorCallback;
    auto win = impl_->window;
    auto* context = impl_->context;
#ifdef MGFX_HAS_FILE_WATCHER
    bool watcherWasEnabled = impl_->fileWatcher != nullptr;
#endif

    // Reset window state before destroying impl
    if (win) {
        win->setAspectRatio(0, 0);  // Clear aspect ratio constraint
#ifdef MGFX_HAS_GRAPHITE
        win->setPostProcessPipeline(nullptr);
#endif
    }

    // Recreate context
    impl_ = std::make_unique<Impl>(context, win);
    impl_->basePath_ = basePath;
    impl_->errorCallback = errCallback;

    // Reload entry module if there was one
    if (! entryPath.empty()) {
        loadModule(entryPath);
    }

#ifdef MGFX_HAS_FILE_WATCHER
    // Re-enable file watcher if it was enabled
    if (watcherWasEnabled) {
        enableFileWatcher(true);
    }
#endif
}

#ifdef MGFX_HAS_FILE_WATCHER
void JsContext::enableFileWatcher(bool enable)
{
    if (enable) {
        // Need an entry module to watch
        if (impl_->entryModulePath_.empty()) {
            return;
        }

        // The script's own folder (it can be outside basePath_ if given as an absolute path)
        const std::filesystem::path entryPath = impl_->entryModulePath_;
        const auto watchDir = entryPath.parent_path();

        // Editors save in different ways: writing the file in place, writing a
        // new one, or renaming a temporary file over it (on Linux the watcher
        // reports no event naming the script for that). So on any change in
        // the folder, reload if the script's modification time has changed.
        auto modifiedTime = [entryPath] {
            std::error_code ec;
            auto time = std::filesystem::last_write_time(entryPath, ec);
            return ec ? std::filesystem::file_time_type{} : time;
        };
        impl_->fileWatcher = std::make_unique<choc::file::Watcher>(
            watchDir,
            [this, modifiedTime, lastTime = modifiedTime()](const choc::file::Watcher::Event&) mutable {
                // Called on the watcher's thread only
                const auto time = modifiedTime();
                if (time != lastTime && time != std::filesystem::file_time_type{}) {
                    lastTime = time;
                    impl_->needsReload = true;
                }
            }
        );
    } else {
        impl_->fileWatcher.reset();
    }
}

bool JsContext::fileWatcherEnabled() const
{
    return impl_->fileWatcher != nullptr;
}

bool JsContext::checkForReload()
{
    if (impl_->needsReload.exchange(false)) {
        reload();
        return true;
    }
    return false;
}
#else
void JsContext::enableFileWatcher(bool) {}
bool JsContext::fileWatcherEnabled() const { return false; }
bool JsContext::checkForReload() { return false; }
#endif

// Helper function to convert keycode to JavaScript key name
static std::string keycodeToKeyString(int32_t keycode)
{
    // Handle special keys (SDL scancodes use high values)
    switch (keycode) {
        // Arrow keys
        case 0x4000004F: return "ArrowRight";
        case 0x40000050: return "ArrowLeft";
        case 0x40000051: return "ArrowDown";
        case 0x40000052: return "ArrowUp";
        // Control keys
        case 0x0D: case 0x4000009C: return "Enter";
        case 0x1B: return "Escape";
        case 0x08: return "Backspace";
        case 0x09: return "Tab";
        case 0x20: return " ";
        case 0x7F: return "Delete";
        // Modifier keys
        case 0x400000E0: return "Control";
        case 0x400000E1: return "Shift";
        case 0x400000E2: return "Alt";
        case 0x400000E3: case 0x400000E7: return "Meta";
        // Function keys F1-F12
        case 0x4000003A: return "F1";
        case 0x4000003B: return "F2";
        case 0x4000003C: return "F3";
        case 0x4000003D: return "F4";
        case 0x4000003E: return "F5";
        case 0x4000003F: return "F6";
        case 0x40000040: return "F7";
        case 0x40000041: return "F8";
        case 0x40000042: return "F9";
        case 0x40000043: return "F10";
        case 0x40000044: return "F11";
        case 0x40000045: return "F12";
        default:
            // For printable ASCII characters
            if (keycode >= 32 && keycode < 127) {
                return std::string(1, static_cast<char>(keycode));
            }
            // Return empty string for unknown keys to avoid UTF-8 errors
            return "";
    }
}

void JsContext::dispatchEvent(const Event& event)
{
    std::lock_guard<std::recursive_mutex> lock(impl_->jsMutex);

    // Skip keyboard events for unfocused main window
    // This ensures only the focused window receives keyboard input
    if (impl_->window && !impl_->window->hasFocus()) {
        if (event.type == Event::Type::KeyDown ||
            event.type == Event::Type::KeyUp ||
            event.type == Event::Type::TextInput) {
            return;
        }
    }

    // Convert event to JS and dispatch
    // Mouse coordinates are already in logical pixels from SDL, no scaling needed
    // since the host application handles HiDPI scaling at the canvas level
    std::string eventType;
    std::string eventInit;

    switch (event.type) {
        case Event::Type::MouseMotion:
            eventType = "mousemove";
            eventInit = std::format("{{ clientX: {}, clientY: {} }}",
                                    event.motion.x, event.motion.y);
            break;
        case Event::Type::MouseButtonDown:
            {
                // Convert SDL button (1=left, 2=middle, 3=right) to JS button (0=left, 1=middle, 2=right)
                int jsButton = event.button.button > 0 ? event.button.button - 1 : 0;
                eventType = "mousedown";
                eventInit = std::format("{{ clientX: {}, clientY: {}, button: {} }}",
                                        event.button.x, event.button.y, jsButton);
            }
            break;
        case Event::Type::MouseButtonUp:
            {
                // Convert SDL button (1=left, 2=middle, 3=right) to JS button (0=left, 1=middle, 2=right)
                int jsButton = event.button.button > 0 ? event.button.button - 1 : 0;
                eventType = "mouseup";
                eventInit = std::format("{{ clientX: {}, clientY: {}, button: {} }}",
                                        event.button.x, event.button.y, jsButton);
                // Also dispatch click event on button up
                if (impl_->eventListeners.count("click")) {
                    auto clickInit = std::format("{{ clientX: {}, clientY: {}, button: {} }}",
                                                 event.button.x, event.button.y, jsButton);
                    for (const auto& listener : impl_->eventListeners["click"]) {
                        try {
                            auto code = std::format("{}({})", listener, clickInit);
                            impl_->evalCallback(code);
                        } catch (const std::exception& e) {
                            impl_->reportError(e.what());
                        }
                    }
                }
            }
            break;
        case Event::Type::MouseWheel:
            eventType = "wheel";
            eventInit = std::format("{{ deltaX: {}, deltaY: {}, clientX: {}, clientY: {} }}",
                                    event.wheel.x, event.wheel.y, event.wheel.mouseX, event.wheel.mouseY);
            break;
        case Event::Type::KeyDown:
            eventType = "keydown";
            eventInit = std::format("{{ key: '{}', keyCode: {}, shiftKey: {}, ctrlKey: {}, altKey: {}, metaKey: {}, repeat: {} }}",
                                    keycodeToKeyString(event.key.keycode),
                                    event.key.keycode,
                                    !!(event.key.mod & KeyMod::Shift),
                                    !!(event.key.mod & KeyMod::Ctrl),
                                    !!(event.key.mod & KeyMod::Alt),
                                    !!(event.key.mod & KeyMod::Gui),
                                    event.key.repeat);
            break;
        case Event::Type::KeyUp:
            eventType = "keyup";
            eventInit = std::format("{{ key: '{}', keyCode: {}, shiftKey: {}, ctrlKey: {}, altKey: {}, metaKey: {} }}",
                                    keycodeToKeyString(event.key.keycode),
                                    event.key.keycode,
                                    !!(event.key.mod & KeyMod::Shift),
                                    !!(event.key.mod & KeyMod::Ctrl),
                                    !!(event.key.mod & KeyMod::Alt),
                                    !!(event.key.mod & KeyMod::Gui));
            break;
        case Event::Type::TextInput:
            if (event.text.text) {
                eventType = "textinput";
                // Escape single quotes in the text
                std::string escapedText;
                for (const char* p = event.text.text; *p; ++p) {
                    if (*p == '\'' || *p == '\\') escapedText += '\\';
                    escapedText += *p;
                }
                eventInit = std::format("{{ data: '{}' }}", escapedText);
            }
            break;
        case Event::Type::WindowResized:
            eventType = "resize";
            eventInit = std::format("{{ width: {}, height: {} }}",
                                    event.window.data1, event.window.data2);
            break;
        // Game controllers. The event's .gamepad is read from the device only
        // if the listener uses it (see _gamepadEvent in the preamble).
        case Event::Type::GamepadAdded:
        case Event::Type::GamepadRemoved: {
            const bool added = event.type == Event::Type::GamepadAdded;
            eventType = added ? "gamepadconnected" : "gamepaddisconnected";
            if (!impl_->eventListeners.count(eventType)) return;
            eventInit = std::format("_gamepadEvent({}, {{ gamepadIndex: {} }}, {})",
                                    event.gdevice.gamepadID, gamepads::slot(event.gdevice.gamepadID),
                                    added ? "false" : "true");
            break;
        }
        case Event::Type::GamepadButtonDown:
        case Event::Type::GamepadButtonUp: {
            eventType = event.type == Event::Type::GamepadButtonDown ? "gamepadbuttondown" : "gamepadbuttonup";
            if (!impl_->eventListeners.count(eventType)) return;
            eventInit = std::format("_gamepadEvent({}, {{ gamepadIndex: {}, button: {}, name: '{}' }}, false)",
                                    event.gbutton.gamepadID, gamepads::slot(event.gbutton.gamepadID),
                                    gamepads::standardButtonIndex(event.gbutton.button),
                                    gamepads::buttonName(event.gbutton.button));
            break;
        }
        case Event::Type::GamepadAxisMotion: {
            eventType = "gamepadaxismove";
            if (!impl_->eventListeners.count(eventType)) return;
            // Standard axis index for sticks; triggers (standard buttons 6/7) have -1
            const int axis = static_cast<int>(event.gaxis.axis);
            const int standardAxis = axis < 4 ? axis : -1;
            float value = event.gaxis.value < 0 ? event.gaxis.value / 32768.0f : event.gaxis.value / 32767.0f;
            eventInit = std::format("_gamepadEvent({}, {{ gamepadIndex: {}, axis: {}, name: '{}', value: {} }}, false)",
                                    event.gaxis.gamepadID, gamepads::slot(event.gaxis.gamepadID),
                                    standardAxis, gamepads::axisName(event.gaxis.axis), value);
            break;
        }
        default:
            return;
    }

    // A pointer handler may remove itself (or another listener) during dispatch.
    auto dispatch = [&](const std::string& type) {
        auto it = impl_->eventListeners.find(type);
        if (it == impl_->eventListeners.end()) return;
        const auto listeners = it->second;
        for (const auto& listener : listeners) {
            if (std::find(it->second.begin(), it->second.end(), listener) == it->second.end()) continue;
            try {
                auto code = std::format("{}({})", listener, eventInit);
                impl_->evalCallback(code);
            } catch (const std::exception& e) {
                impl_->reportError(e.what());
            }
        }
    };
    if (eventType.starts_with("mouse")) dispatch("pointer" + eventType.substr(5));
    dispatch(eventType);
}

void JsContext::processAnimationFrame(double timestamp)
{
    std::lock_guard<std::recursive_mutex> lock(impl_->jsMutex);

    // Process all pending animation frame callbacks
    auto callbacks = std::move(impl_->animationFrameCallbacks);
    impl_->animationFrameCallbacks.clear();

    for (auto& cb : callbacks) {
        if (cb.cancelled) continue;

        try {
            std::string code = cb.callback + "(" + std::to_string(timestamp) + ")";
            impl_->evalCallback(code);
        } catch (const std::exception& e) {
            impl_->reportError(e.what());
        }
    }
    impl_->webgpuRegistry.finishFrame(impl_->window);
}

void JsContext::processTimers()
{
    std::lock_guard<std::recursive_mutex> lock(impl_->jsMutex);

    double now = getCurrentTimeMs();

    // Callbacks can add timers (a setTimeout chain) and cancel them, so the
    // list is not walked while they run: the timers that are due are noted
    // first and looked up again before each call. A timer added by a callback
    // fires on a later pass.
    std::vector<decltype(Timer::id)> due;
    for (const auto& timer : impl_->timers) {
        if (!timer.cancelled && now >= timer.fireTime) {
            due.push_back(timer.id);
        }
    }

    for (auto id : due) {
        auto it = std::find_if(impl_->timers.begin(), impl_->timers.end(),
                               [id](const Timer& timer) { return timer.id == id; });
        if (it == impl_->timers.end() || it->cancelled) continue;

        const std::string callback = it->callback;
        if (it->interval > 0) {
            it->fireTime = now + it->interval;  // re-schedule intervals
        } else {
            impl_->timers.erase(it);
        }

        try {
            impl_->evalCallback(callback + "()");
        } catch (const std::exception& e) {
            impl_->reportError(e.what());
        }
    }

    std::erase_if(impl_->timers, [](const Timer& timer) { return timer.cancelled; });

    // Note: jsengine handles Promise jobs internally after eval calls
}

bool JsContext::hasAnimationFrameCallbacks() const
{
    return ! impl_->animationFrameCallbacks.empty();
}

void JsContext::setErrorCallback(JsErrorCallback callback)
{
    impl_->errorCallback = std::move(callback);
}

void JsContext::setBasePath(const std::filesystem::path& path)
{
    impl_->basePath_ = path;
}

const std::filesystem::path& JsContext::basePath() const
{
    return impl_->basePath_;
}

Window* JsContext::window() const
{
    return impl_->window;
}

Context* JsContext::context() const
{
    return impl_->context;
}

void JsContext::setCurrentCanvas(Canvas2D* canvas)
{
    impl_->currentCanvas = canvas;
}

Canvas2D* JsContext::currentCanvas() const
{
    return impl_->currentCanvas;
}

void JsContext::setResourceManager(ResourceManager* resources)
{
    impl_->resourceManager = resources;
}

ResourceManager* JsContext::resourceManager() const
{
    return impl_->resourceManager;
}

// ─────────────────────────────────────────────────────────────────────────────
// Execute JavaScript Code
// ─────────────────────────────────────────────────────────────────────────────

bool JsContext::run(const std::string& code)
{
    try {
        impl_->jsContext->eval(code);
        // Check for exceptions
        if (impl_->jsContext->hasException()) {
            std::string errMsg = impl_->jsContext->getExceptionMessage();
            impl_->jsContext->clearException();
            if (impl_->errorCallback) {
                impl_->errorCallback(errMsg, "");
            }
            return false;
        }
        return true;
    } catch (const std::exception& e) {
        if (impl_->errorCallback) {
            impl_->errorCallback(e.what(), "");
        }
        return false;
    }
}

// ─────────────────────────────────────────────────────────────────────────────
// Overlay Canvas
// ─────────────────────────────────────────────────────────────────────────────

void JsContext::setOverlayCanvas(Canvas2D* canvas)
{
    impl_->overlayCanvas = canvas;
}

Canvas2D* JsContext::overlayCanvas() const
{
    return impl_->overlayCanvas;
}

void JsContext::callOverlayRender()
{
    try {
        impl_->evalCallback("_jsOverlayRender()");
    } catch (const std::exception& e) {
        impl_->reportError(e.what());
    }
}

void JsContext::callImGuiRender()
{
    try {
        impl_->evalCallback("_jsImGuiRender()");
    } catch (const std::exception& e) {
        impl_->reportError(e.what());
    }
}

bool JsContext::isWebGPUModeActive() const
{
    return impl_->webgpuRegistry.contextConfigured;
}

// ─────────────────────────────────────────────────────────────────────────────
// Audio Data Bridge JS Bindings
// ─────────────────────────────────────────────────────────────────────────────

void registerAudioBridgeBindings(JsContext& js, AudioDataBridge& bridge, const char* name)
{
    // Capture bridge pointer directly in lambdas — no global static map needed.
    // When this JsContext is destroyed, its jsengine::Context is destroyed too,
    // which cleans up all registered functions and their captured pointers.
    AudioDataBridge* bp = &bridge;

    // Access the internal jsengine context directly (friend function)
    auto& ctx = *js.impl_->jsContext;
    std::string prefix = std::string("_audio_") + name + "_";

    // Register getter for FFT size
    registerFunc(ctx, (prefix + "getFftSize").c_str(), [bp](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
        return c.number(static_cast<int32_t>(bp->fftSize()));
    });

    // Register getter for waveform size
    registerFunc(ctx, (prefix + "getWaveformSize").c_str(), [bp](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
        return c.number(static_cast<int32_t>(bp->waveformSize()));
    });

    // Register getter for number of channels
    registerFunc(ctx, (prefix + "getNumChannels").c_str(), [bp](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
        return c.number(static_cast<int32_t>(bp->numChannels()));
    });

    // Register getter for custom data size
    registerFunc(ctx, (prefix + "getCustomDataSize").c_str(), [bp](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
        return c.number(static_cast<int32_t>(bp->customDataSize()));
    });

    // Register getter for frame counter (for change detection)
    registerFunc(ctx, (prefix + "getFrameCounter").c_str(), [bp](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
        return c.number(static_cast<int32_t>(bp->frameCounter()));
    });

    // Register getter for FFT data (returns Float32Array via bulk copy)
    registerFunc(ctx, (prefix + "getFFT").c_str(), [bp](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        int channel = args.empty() ? 0 : static_cast<int>(args[0].toNumber());

        size_t count = 0;
        const float* data = bp->readFFTPtr(static_cast<size_t>(channel), count);
        if (!data || count == 0) return c.undefined();

        return c.newArrayBuffer(data, count * sizeof(float));
    });

    // Register getter for waveform data (returns Float32Array via bulk copy)
    registerFunc(ctx, (prefix + "getWaveform").c_str(), [bp](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        int channel = args.empty() ? 0 : static_cast<int>(args[0].toNumber());

        size_t count = 0;
        const float* data = bp->readWaveformPtr(static_cast<size_t>(channel), count);
        if (!data || count == 0) return c.undefined();

        return c.newArrayBuffer(data, count * sizeof(float));
    });

    // Register getter for custom data (returns Float32Array via bulk copy)
    registerFunc(ctx, (prefix + "getCustomData").c_str(), [bp](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
        size_t count = 0;
        const float* data = bp->readCustomPtr(count);
        if (!data || count == 0) return c.undefined();

        return c.newArrayBuffer(data, count * sizeof(float));
    });

    // Create JavaScript wrapper object
    std::string jsCode = R"(
        globalThis.)" + std::string(name) + R"( = {
            _lastFrameCounter: 0,

            get fftSize() { return )" + prefix + R"(getFftSize(); },
            get waveformSize() { return )" + prefix + R"(getWaveformSize(); },
            get numChannels() { return )" + prefix + R"(getNumChannels(); },
            get customDataSize() { return )" + prefix + R"(getCustomDataSize(); },
            get frameCounter() { return )" + prefix + R"(getFrameCounter(); },

            hasNewData() {
                const current = this.frameCounter;
                if (current !== this._lastFrameCounter) {
                    this._lastFrameCounter = current;
                    return true;
                }
                return false;
            },

            getFFT(channel = 0) {
                const buf = )" + prefix + R"(getFFT(channel);
                return buf ? new Float32Array(buf) : null;
            },

            getWaveform(channel = 0) {
                const buf = )" + prefix + R"(getWaveform(channel);
                return buf ? new Float32Array(buf) : null;
            },

            getCustomData() {
                const buf = )" + prefix + R"(getCustomData();
                return buf ? new Float32Array(buf) : null;
            }
        };
    )";

    js.run(jsCode);
}

// ─────────────────────────────────────────────────────────────────────────────
// Widget System JS Bindings
// ─────────────────────────────────────────────────────────────────────────────

namespace {
    // Map of widget IDs to widget pointers (for JS access)
    std::map<int, Widget*> gWidgetRegistry;
    int gNextWidgetId = 1;
    WidgetContext* gCurrentWidgetContext = nullptr;

    // For onValueChange callbacks
    std::map<int, std::string> gWidgetCallbacks;  // Widget ID -> JS callback function name
    JsContext* gCurrentJsContext = nullptr;

    int registerWidget(Widget* widget) {
        int id = gNextWidgetId++;
        gWidgetRegistry[id] = widget;
        return id;
    }

    Widget* getWidgetById(int id) {
        auto it = gWidgetRegistry.find(id);
        return (it != gWidgetRegistry.end()) ? it->second : nullptr;
    }
}

void registerWidgetBindings(JsContext& js, WidgetContext& widgetCtx)
{
    gCurrentWidgetContext = &widgetCtx;
    gCurrentJsContext = &js;
    auto& ctx = *js.impl_->jsContext;

    // Helper to get widget ID from JS argument (handles both int and float)
    // JavaScript numbers are always floats, so we need to accept both types
    auto getWidgetIdArg = [](const jsengine::Value& arg) -> int {
        return static_cast<int>(arg.toNumber());
    };

    // Rect creation helper
    registerFunc(ctx, "_mgfx_rect", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (args.size() < 4) return c.undefined();
        float x = static_cast<float>(args[0].toNumber());
        float y = static_cast<float>(args[1].toNumber());
        float w = static_cast<float>(args[2].toNumber());
        float h = static_cast<float>(args[3].toNumber());

        auto result = c.object();
        result.setProperty("left", c.number(x));
        result.setProperty("top", c.number(y));
        result.setProperty("right", c.number(x + w));
        result.setProperty("bottom", c.number(y + h));
        return result;
    });

    // Widget property accessors
    registerFunc(ctx, "_widget_getBounds", [getWidgetIdArg](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (args.empty()) return c.undefined();
        int id = getWidgetIdArg(args[0]);
        Widget* widget = (id >= 0) ? getWidgetById(id) : nullptr;
        if (!widget) return c.undefined();

        const Rect& r = widget->bounds();
        auto result = c.object();
        result.setProperty("left", c.number(r.left));
        result.setProperty("top", c.number(r.top));
        result.setProperty("right", c.number(r.right));
        result.setProperty("bottom", c.number(r.bottom));
        result.setProperty("width", c.number(r.width()));
        result.setProperty("height", c.number(r.height()));
        return result;
    });

    registerFunc(ctx, "_widget_setBounds", [getWidgetIdArg](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (args.size() < 5) return c.undefined();
        int id = getWidgetIdArg(args[0]);
        Widget* widget = (id >= 0) ? getWidgetById(id) : nullptr;
        if (!widget) return c.undefined();

        float x = static_cast<float>(args[1].toNumber());
        float y = static_cast<float>(args[2].toNumber());
        float w = static_cast<float>(args[3].toNumber());
        float h = static_cast<float>(args[4].toNumber());
        widget->setBounds(Rect(x, y, x + w, y + h));
        return c.undefined();
    });

    registerFunc(ctx, "_widget_getTag", [getWidgetIdArg](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (args.empty()) return c.number(-1);
        int id = getWidgetIdArg(args[0]);
        Widget* widget = (id >= 0) ? getWidgetById(id) : nullptr;
        if (!widget) return c.number(-1);
        return c.number(static_cast<int>(widget->tag()));
    });

    registerFunc(ctx, "_widget_setTag", [getWidgetIdArg](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (args.size() < 2) return c.undefined();
        int id = getWidgetIdArg(args[0]);
        int tag = getWidgetIdArg(args[1]);  // Tag is also a number
        Widget* widget = (id >= 0) ? getWidgetById(id) : nullptr;
        if (widget) widget->setTag(tag);
        return c.undefined();
    });

    registerFunc(ctx, "_widget_getName", [getWidgetIdArg](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (args.empty()) return c.string("");
        int id = getWidgetIdArg(args[0]);
        Widget* widget = (id >= 0) ? getWidgetById(id) : nullptr;
        if (!widget) return c.string("");
        return c.string(std::string(widget->name()));
    });

    registerFunc(ctx, "_widget_setName", [getWidgetIdArg](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (args.size() < 2 || !args[1].isString()) return c.undefined();
        int id = getWidgetIdArg(args[0]);
        Widget* widget = (id >= 0) ? getWidgetById(id) : nullptr;
        if (widget) widget->setName(args[1].toString());
        return c.undefined();
    });

    registerFunc(ctx, "_widget_isHidden", [getWidgetIdArg](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (args.empty()) return c.boolean(false);
        int id = getWidgetIdArg(args[0]);
        Widget* widget = (id >= 0) ? getWidgetById(id) : nullptr;
        return c.boolean(widget ? widget->isHidden() : false);
    });

    registerFunc(ctx, "_widget_setHidden", [getWidgetIdArg](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (args.size() < 2) return c.undefined();
        int id = getWidgetIdArg(args[0]);
        Widget* widget = (id >= 0) ? getWidgetById(id) : nullptr;
        if (widget) widget->setHidden(args[1].toBoolean());
        return c.undefined();
    });

    registerFunc(ctx, "_widget_isDisabled", [getWidgetIdArg](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (args.empty()) return c.boolean(false);
        int id = getWidgetIdArg(args[0]);
        Widget* widget = (id >= 0) ? getWidgetById(id) : nullptr;
        return c.boolean(widget ? widget->isDisabled() : false);
    });

    registerFunc(ctx, "_widget_setDisabled", [getWidgetIdArg](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (args.size() < 2) return c.undefined();
        int id = getWidgetIdArg(args[0]);
        Widget* widget = (id >= 0) ? getWidgetById(id) : nullptr;
        if (widget) widget->setDisabled(args[1].toBoolean());
        return c.undefined();
    });

    registerFunc(ctx, "_widget_setDirty", [getWidgetIdArg](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (args.empty()) return c.undefined();
        int id = getWidgetIdArg(args[0]);
        Widget* widget = (id >= 0) ? getWidgetById(id) : nullptr;
        if (widget) widget->setDirty();
        return c.undefined();
    });

    // Parameter widget value access
    registerFunc(ctx, "_widget_getValue", [getWidgetIdArg](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (args.empty()) return c.number(0.0);
        int id = getWidgetIdArg(args[0]);
        if (id < 0) return c.number(0.0);
        Widget* widget = getWidgetById(id);
        auto* paramWidget = dynamic_cast<ParameterWidget*>(widget);
        if (!paramWidget) return c.number(0.0);
        return c.number(paramWidget->value());
    });

    registerFunc(ctx, "_widget_setValue", [getWidgetIdArg](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (args.size() < 2) return c.undefined();
        int id = getWidgetIdArg(args[0]);
        if (id < 0) return c.undefined();
        Widget* widget = getWidgetById(id);
        auto* paramWidget = dynamic_cast<ParameterWidget*>(widget);
        if (paramWidget) paramWidget->setValue(args[1].toNumber());
        return c.undefined();
    });

    registerFunc(ctx, "_widget_getParamIndex", [getWidgetIdArg](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (args.empty()) return c.number(-1);
        int id = getWidgetIdArg(args[0]);
        Widget* widget = (id >= 0) ? getWidgetById(id) : nullptr;
        auto* paramWidget = dynamic_cast<ParameterWidget*>(widget);
        if (!paramWidget) return c.number(-1);
        return c.number(paramWidget->paramIndex());
    });

    // Style getter - returns object with fgColor, bgColor, frameColor, roundness
    registerFunc(ctx, "_widget_getStyle", [getWidgetIdArg](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (args.empty()) return c.undefined();
        int id = getWidgetIdArg(args[0]);
        Widget* widget = (id >= 0) ? getWidgetById(id) : nullptr;
        if (!widget) return c.undefined();

        auto result = c.object();

        if (auto* knob = dynamic_cast<VectorKnob*>(widget)) {
            const auto& s = knob->style();
            result.setProperty("fgColor", c.number(static_cast<double>(s.fgColor)));
            result.setProperty("bgColor", c.number(static_cast<double>(s.bgColor)));
            result.setProperty("frameColor", c.number(static_cast<double>(s.frameColor)));
            result.setProperty("roundness", c.number(s.roundness));
        } else if (auto* slider = dynamic_cast<VectorSlider*>(widget)) {
            const auto& s = slider->style();
            result.setProperty("fgColor", c.number(static_cast<double>(s.fgColor)));
            result.setProperty("bgColor", c.number(static_cast<double>(s.bgColor)));
            result.setProperty("frameColor", c.number(static_cast<double>(s.frameColor)));
            result.setProperty("roundness", c.number(s.roundness));
        } else if (auto* button = dynamic_cast<VectorButton*>(widget)) {
            const auto& s = button->style();
            result.setProperty("fgColor", c.number(static_cast<double>(s.fgColor)));
            result.setProperty("bgColor", c.number(static_cast<double>(s.bgColor)));
            result.setProperty("frameColor", c.number(static_cast<double>(s.frameColor)));
            result.setProperty("roundness", c.number(s.roundness));
        } else if (auto* sw = dynamic_cast<VectorSwitch*>(widget)) {
            const auto& s = sw->style();
            result.setProperty("fgColor", c.number(static_cast<double>(s.fgColor)));
            result.setProperty("bgColor", c.number(static_cast<double>(s.bgColor)));
            result.setProperty("frameColor", c.number(static_cast<double>(s.frameColor)));
            result.setProperty("roundness", c.number(s.roundness));
        } else if (auto* scope = dynamic_cast<VectorScope*>(widget)) {
            const auto& s = scope->style();
            result.setProperty("fgColor", c.number(static_cast<double>(s.fgColor)));
            result.setProperty("bgColor", c.number(static_cast<double>(s.bgColor)));
            result.setProperty("frameColor", c.number(static_cast<double>(s.frameColor)));
            result.setProperty("roundness", c.number(s.roundness));
        } else if (auto* spectrum = dynamic_cast<VectorSpectrum*>(widget)) {
            const auto& s = spectrum->style();
            result.setProperty("fgColor", c.number(static_cast<double>(s.fgColor)));
            result.setProperty("bgColor", c.number(static_cast<double>(s.bgColor)));
            result.setProperty("frameColor", c.number(static_cast<double>(s.frameColor)));
            result.setProperty("roundness", c.number(s.roundness));
        } else if (auto* ledMeter = dynamic_cast<VectorLEDMeter*>(widget)) {
            const auto& s = ledMeter->style();
            result.setProperty("fgColor", c.number(static_cast<double>(s.fgColor)));
            result.setProperty("bgColor", c.number(static_cast<double>(s.bgColor)));
            result.setProperty("frameColor", c.number(static_cast<double>(s.frameColor)));
            result.setProperty("roundness", c.number(s.roundness));
        } else if (auto* display = dynamic_cast<VectorDisplay*>(widget)) {
            const auto& s = display->style();
            result.setProperty("fgColor", c.number(static_cast<double>(s.fgColor)));
            result.setProperty("bgColor", c.number(static_cast<double>(s.bgColor)));
            result.setProperty("frameColor", c.number(static_cast<double>(s.frameColor)));
            result.setProperty("roundness", c.number(s.roundness));
        }

        return result;
    });

    // Style setter - accepts object with fgColor, bgColor, frameColor, roundness
    registerFunc(ctx, "_widget_setStyle", [getWidgetIdArg](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (args.size() < 2 || !args[1].isObject()) return c.undefined();
        int id = getWidgetIdArg(args[0]);
        Widget* widget = (id >= 0) ? getWidgetById(id) : nullptr;
        if (!widget) return c.undefined();

        auto styleObj = args[1];
        VectorStyle style;

        // Read existing style first to preserve unset properties
        if (auto* knob = dynamic_cast<VectorKnob*>(widget)) {
            style = knob->style();
        } else if (auto* slider = dynamic_cast<VectorSlider*>(widget)) {
            style = slider->style();
        } else if (auto* button = dynamic_cast<VectorButton*>(widget)) {
            style = button->style();
        } else if (auto* sw = dynamic_cast<VectorSwitch*>(widget)) {
            style = sw->style();
        } else if (auto* scope = dynamic_cast<VectorScope*>(widget)) {
            style = scope->style();
        } else if (auto* spectrum = dynamic_cast<VectorSpectrum*>(widget)) {
            style = spectrum->style();
        } else if (auto* ledMeter = dynamic_cast<VectorLEDMeter*>(widget)) {
            style = ledMeter->style();
        } else if (auto* display = dynamic_cast<VectorDisplay*>(widget)) {
            style = display->style();
        }

        // Helper to get uint32 color from JS value
        auto getColorValue = [](const jsengine::Value& v) -> uint32_t {
            return static_cast<uint32_t>(v.toNumber());
        };

        // Update with provided values
        if (styleObj.hasProperty("fgColor")) {
            style.fgColor = getColorValue(styleObj.getProperty("fgColor"));
        }
        if (styleObj.hasProperty("bgColor")) {
            style.bgColor = getColorValue(styleObj.getProperty("bgColor"));
        }
        if (styleObj.hasProperty("frameColor")) {
            style.frameColor = getColorValue(styleObj.getProperty("frameColor"));
        }
        if (styleObj.hasProperty("roundness")) {
            style.roundness = static_cast<float>(styleObj.getProperty("roundness").toNumber());
        }

        // Apply to widget
        if (auto* knob = dynamic_cast<VectorKnob*>(widget)) {
            knob->setStyle(style);
        } else if (auto* slider = dynamic_cast<VectorSlider*>(widget)) {
            slider->setStyle(style);
        } else if (auto* button = dynamic_cast<VectorButton*>(widget)) {
            button->setStyle(style);
        } else if (auto* sw = dynamic_cast<VectorSwitch*>(widget)) {
            sw->setStyle(style);
        } else if (auto* scope = dynamic_cast<VectorScope*>(widget)) {
            scope->setStyle(style);
        } else if (auto* spectrum = dynamic_cast<VectorSpectrum*>(widget)) {
            spectrum->setStyle(style);
        } else if (auto* ledMeter = dynamic_cast<VectorLEDMeter*>(widget)) {
            ledMeter->setStyle(style);
        } else if (auto* display = dynamic_cast<VectorDisplay*>(widget)) {
            display->setStyle(style);
        }

        return c.undefined();
    });

    // Callback registration for onValueChange
    registerFunc(ctx, "_widget_setOnValueChange", [getWidgetIdArg](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (args.size() < 2) return c.undefined();
        int widgetId = getWidgetIdArg(args[0]);
        if (widgetId < 0) return c.undefined();

        if (args[1].isString()) {
            gWidgetCallbacks[widgetId] = args[1].toString();
        } else {
            gWidgetCallbacks.erase(widgetId);
        }
        return c.undefined();
    });

    // Widget creation
    registerFunc(ctx, "_widget_createVectorKnob", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (!gCurrentWidgetContext || args.size() < 4) return c.number(-1);

        float x = static_cast<float>(args[0].toNumber());
        float y = static_cast<float>(args[1].toNumber());
        float w = static_cast<float>(args[2].toNumber());
        float h = static_cast<float>(args[3].toNumber());
        int paramIdx = args.size() > 4 ? static_cast<int>(args[4].toNumber()) : ParameterWidget::kNoParameter;

        Container* root = gCurrentWidgetContext->root();
        auto* knob = root->createChild<VectorKnob>(Rect(x, y, x + w, y + h), paramIdx);
        int widgetId = registerWidget(knob);

        // Set up action callback to invoke JS callback
        knob->setActionFunc([widgetId](Widget* w) {
            auto it = gWidgetCallbacks.find(widgetId);
            if (it != gWidgetCallbacks.end() && gCurrentJsContext) {
                auto* paramWidget = dynamic_cast<ParameterWidget*>(w);
                double value = paramWidget ? paramWidget->value() : 0.0;
                std::string code = it->second + "(" + std::to_string(widgetId) + "," + std::to_string(value) + ")";
                gCurrentJsContext->run(code);
            }
        });

        return c.number(widgetId);
    });

#ifdef MGFX_HAS_SVG
    registerFunc(ctx, "_widget_createSVGKnob", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (!gCurrentWidgetContext || args.size() < 6) return c.number(-1);

        float x = static_cast<float>(args[0].toNumber());
        float y = static_cast<float>(args[1].toNumber());
        float w = static_cast<float>(args[2].toNumber());
        float h = static_cast<float>(args[3].toNumber());
        int paramIdx = static_cast<int>(args[4].toNumber());

        auto* doc = args[5].getPrivateData<SVGDocument>();
        if (!doc) return c.number(-1);

        Container* root = gCurrentWidgetContext->root();
        auto* knob = root->createChild<SVGKnob>(Rect(x, y, x + w, y + h), paramIdx);
        knob->setSVG(std::shared_ptr<SVGDocument>(doc, [](SVGDocument*){}));

        if (args.size() > 6) knob->setRotationRange(static_cast<float>(args[6].toNumber()));
        if (args.size() > 7) knob->setStartAngle(static_cast<float>(args[7].toNumber()));

        int widgetId = registerWidget(knob);

        knob->setActionFunc([widgetId](Widget* w) {
            auto it = gWidgetCallbacks.find(widgetId);
            if (it != gWidgetCallbacks.end() && gCurrentJsContext) {
                auto* paramWidget = dynamic_cast<ParameterWidget*>(w);
                double value = paramWidget ? paramWidget->value() : 0.0;
                std::string code = it->second + "(" + std::to_string(widgetId) + "," + std::to_string(value) + ")";
                gCurrentJsContext->run(code);
            }
        });

        return c.number(widgetId);
    });

    registerFunc(ctx, "_widget_svgKnobSetRotationRange", [getWidgetIdArg](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (args.size() < 2) return c.undefined();
        int widgetId = getWidgetIdArg(args[0]);
        if (widgetId < 0) return c.undefined();
        auto* knob = dynamic_cast<SVGKnob*>(getWidgetById(widgetId));
        if (knob) knob->setRotationRange(static_cast<float>(args[1].toNumber()));
        return c.undefined();
    });

    registerFunc(ctx, "_widget_svgKnobSetStartAngle", [getWidgetIdArg](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (args.size() < 2) return c.undefined();
        int widgetId = getWidgetIdArg(args[0]);
        if (widgetId < 0) return c.undefined();
        auto* knob = dynamic_cast<SVGKnob*>(getWidgetById(widgetId));
        if (knob) knob->setStartAngle(static_cast<float>(args[1].toNumber()));
        return c.undefined();
    });
#endif // MGFX_HAS_SVG

    registerFunc(ctx, "_widget_createVectorSlider", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (!gCurrentWidgetContext || args.size() < 4) return c.number(-1);

        float x = static_cast<float>(args[0].toNumber());
        float y = static_cast<float>(args[1].toNumber());
        float w = static_cast<float>(args[2].toNumber());
        float h = static_cast<float>(args[3].toNumber());
        int paramIdx = args.size() > 4 ? static_cast<int>(args[4].toNumber()) : ParameterWidget::kNoParameter;

        Container* root = gCurrentWidgetContext->root();
        auto* slider = root->createChild<VectorSlider>(Rect(x, y, x + w, y + h), paramIdx);
        int widgetId = registerWidget(slider);

        slider->setActionFunc([widgetId](Widget* w) {
            auto it = gWidgetCallbacks.find(widgetId);
            if (it != gWidgetCallbacks.end() && gCurrentJsContext) {
                auto* paramWidget = dynamic_cast<ParameterWidget*>(w);
                double value = paramWidget ? paramWidget->value() : 0.0;
                std::string code = it->second + "(" + std::to_string(widgetId) + "," + std::to_string(value) + ")";
                gCurrentJsContext->run(code);
            }
        });

        return c.number(widgetId);
    });

    registerFunc(ctx, "_widget_createVectorButton", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (!gCurrentWidgetContext || args.size() < 4) return c.number(-1);

        float x = static_cast<float>(args[0].toNumber());
        float y = static_cast<float>(args[1].toNumber());
        float w = static_cast<float>(args[2].toNumber());
        float h = static_cast<float>(args[3].toNumber());
        std::string label;
        if (args.size() > 4 && args[4].isString())
            label = args[4].toString();

        Container* root = gCurrentWidgetContext->root();
        auto* button = root->createChild<VectorButton>(Rect(x, y, x + w, y + h), label);
        int widgetId = registerWidget(button);

        button->setActionFunc([widgetId](Widget*) {
            auto it = gWidgetCallbacks.find(widgetId);
            if (it != gWidgetCallbacks.end() && gCurrentJsContext) {
                std::string code = it->second + "(" + std::to_string(widgetId) + ",1)";
                gCurrentJsContext->run(code);
            }
        });

        return c.number(widgetId);
    });

    registerFunc(ctx, "_widget_createVectorSwitch", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (!gCurrentWidgetContext || args.size() < 4) return c.number(-1);

        float x = static_cast<float>(args[0].toNumber());
        float y = static_cast<float>(args[1].toNumber());
        float w = static_cast<float>(args[2].toNumber());
        float h = static_cast<float>(args[3].toNumber());
        int paramIdx = args.size() > 4 ? static_cast<int>(args[4].toNumber()) : ParameterWidget::kNoParameter;
        int numStates = args.size() > 5 ? static_cast<int>(args[5].toNumber()) : 2;

        Container* root = gCurrentWidgetContext->root();
        auto* sw = root->createChild<VectorSwitch>(Rect(x, y, x + w, y + h), paramIdx, numStates);
        int widgetId = registerWidget(sw);

        sw->setActionFunc([widgetId](Widget* w) {
            auto it = gWidgetCallbacks.find(widgetId);
            if (it != gWidgetCallbacks.end() && gCurrentJsContext) {
                auto* paramWidget = dynamic_cast<ParameterWidget*>(w);
                double value = paramWidget ? paramWidget->value() : 0.0;
                std::string code = it->second + "(" + std::to_string(widgetId) + "," + std::to_string(value) + ")";
                gCurrentJsContext->run(code);
            }
        });

        return c.number(widgetId);
    });

    // ─────────────────────────────────────────────────────────────────────────
    // Meter / Visualization Widget Creation
    // ─────────────────────────────────────────────────────────────────────────

    registerFunc(ctx, "_widget_createVectorScope", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (!gCurrentWidgetContext || args.size() < 4) return c.number(-1);
        float x = static_cast<float>(args[0].toNumber());
        float y = static_cast<float>(args[1].toNumber());
        float w = static_cast<float>(args[2].toNumber());
        float h = static_cast<float>(args[3].toNumber());
        size_t bufferSize = args.size() > 4 ? static_cast<size_t>(args[4].toNumber()) : 1024;
        Container* root = gCurrentWidgetContext->root();
        auto* scope = root->createChild<VectorScope>(Rect(x, y, x + w, y + h), bufferSize);
        return c.number(registerWidget(scope));
    });

    registerFunc(ctx, "_widget_createVectorSpectrum", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (!gCurrentWidgetContext || args.size() < 4) return c.number(-1);
        float x = static_cast<float>(args[0].toNumber());
        float y = static_cast<float>(args[1].toNumber());
        float w = static_cast<float>(args[2].toNumber());
        float h = static_cast<float>(args[3].toNumber());
        size_t numBins = args.size() > 4 ? static_cast<size_t>(args[4].toNumber()) : 256;
        Container* root = gCurrentWidgetContext->root();
        auto* spectrum = root->createChild<VectorSpectrum>(Rect(x, y, x + w, y + h), numBins);
        return c.number(registerWidget(spectrum));
    });

    registerFunc(ctx, "_widget_createVectorLEDMeter", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (!gCurrentWidgetContext || args.size() < 4) return c.number(-1);
        float x = static_cast<float>(args[0].toNumber());
        float y = static_cast<float>(args[1].toNumber());
        float w = static_cast<float>(args[2].toNumber());
        float h = static_cast<float>(args[3].toNumber());
        int numSegments = args.size() > 4 ? static_cast<int>(args[4].toNumber()) : 12;
        Container* root = gCurrentWidgetContext->root();
        auto* meter = root->createChild<VectorLEDMeter>(Rect(x, y, x + w, y + h), numSegments);
        return c.number(registerWidget(meter));
    });

    registerFunc(ctx, "_widget_createVectorDisplay", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (!gCurrentWidgetContext || args.size() < 4) return c.number(-1);
        float x = static_cast<float>(args[0].toNumber());
        float y = static_cast<float>(args[1].toNumber());
        float w = static_cast<float>(args[2].toNumber());
        float h = static_cast<float>(args[3].toNumber());
        size_t historySize = args.size() > 4 ? static_cast<size_t>(args[4].toNumber()) : 256;
        Container* root = gCurrentWidgetContext->root();
        auto* display = root->createChild<VectorDisplay>(Rect(x, y, x + w, y + h), historySize);
        return c.number(registerWidget(display));
    });

    // ─────────────────────────────────────────────────────────────────────────
    // Meter / Visualization Data Feeding
    // ─────────────────────────────────────────────────────────────────────────

    registerFunc(ctx, "_widget_scopePushSamples", [getWidgetIdArg](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (args.size() < 2) return c.undefined();
        int id = getWidgetIdArg(args[0]);
        Widget* widget = (id >= 0) ? getWidgetById(id) : nullptr;
        auto* scope = dynamic_cast<VectorScope*>(widget);
        if (!scope) return c.undefined();
        size_t byteSize = 0;
        void* data = args[1].getArrayBufferData(&byteSize);
        if (data && byteSize > 0) {
            scope->pushSamples(static_cast<const float*>(data), byteSize / sizeof(float));
        }
        return c.undefined();
    });

    registerFunc(ctx, "_widget_scopePushSamplesStereo", [getWidgetIdArg](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (args.size() < 3) return c.undefined();
        int id = getWidgetIdArg(args[0]);
        Widget* widget = (id >= 0) ? getWidgetById(id) : nullptr;
        auto* scope = dynamic_cast<VectorScope*>(widget);
        if (!scope) return c.undefined();
        size_t leftSize = 0, rightSize = 0;
        void* leftData = args[1].getArrayBufferData(&leftSize);
        void* rightData = args[2].getArrayBufferData(&rightSize);
        if (leftData && rightData && leftSize > 0 && rightSize > 0) {
            size_t count = std::min(leftSize, rightSize) / sizeof(float);
            scope->pushSamplesStereo(static_cast<const float*>(leftData),
                                     static_cast<const float*>(rightData), count);
        }
        return c.undefined();
    });

    registerFunc(ctx, "_widget_spectrumSetData", [getWidgetIdArg](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (args.size() < 2) return c.undefined();
        int id = getWidgetIdArg(args[0]);
        Widget* widget = (id >= 0) ? getWidgetById(id) : nullptr;
        auto* spectrum = dynamic_cast<VectorSpectrum*>(widget);
        if (!spectrum) return c.undefined();
        size_t byteSize = 0;
        void* data = args[1].getArrayBufferData(&byteSize);
        if (data && byteSize > 0) {
            spectrum->setSpectrum(static_cast<const float*>(data), byteSize / sizeof(float));
        }
        return c.undefined();
    });

    registerFunc(ctx, "_widget_meterSetValue", [getWidgetIdArg](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (args.size() < 2) return c.undefined();
        int id = getWidgetIdArg(args[0]);
        Widget* widget = (id >= 0) ? getWidgetById(id) : nullptr;
        if (auto* meter = dynamic_cast<VectorLEDMeter*>(widget)) {
            meter->setValueFromAudio(args[1].toNumber());
        } else if (auto* vmeter = dynamic_cast<VectorMeter*>(widget)) {
            vmeter->setValueFromAudio(args[1].toNumber());
        }
        return c.undefined();
    });

    registerFunc(ctx, "_widget_displayPushValue", [getWidgetIdArg](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (args.size() < 2) return c.undefined();
        int id = getWidgetIdArg(args[0]);
        Widget* widget = (id >= 0) ? getWidgetById(id) : nullptr;
        auto* display = dynamic_cast<VectorDisplay*>(widget);
        if (display) display->pushValue(args[1].toNumber());
        return c.undefined();
    });

    // ─────────────────────────────────────────────────────────────────────────
    // Meter / Visualization Configuration
    // ─────────────────────────────────────────────────────────────────────────

    // VectorScope configuration
    registerFunc(ctx, "_widget_scopeSetShowGrid", [getWidgetIdArg](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (args.size() < 2) return c.undefined();
        int id = getWidgetIdArg(args[0]);
        Widget* widget = (id >= 0) ? getWidgetById(id) : nullptr;
        if (auto* scope = dynamic_cast<VectorScope*>(widget)) scope->setShowGrid(args[1].toBoolean());
        return c.undefined();
    });

    registerFunc(ctx, "_widget_scopeSetLineColor", [getWidgetIdArg](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (args.size() < 2) return c.undefined();
        int id = getWidgetIdArg(args[0]);
        Widget* widget = (id >= 0) ? getWidgetById(id) : nullptr;
        if (auto* scope = dynamic_cast<VectorScope*>(widget)) scope->setLineColor(static_cast<uint32_t>(args[1].toNumber()));
        return c.undefined();
    });

    registerFunc(ctx, "_widget_scopeSetMode", [getWidgetIdArg](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (args.size() < 2) return c.undefined();
        int id = getWidgetIdArg(args[0]);
        Widget* widget = (id >= 0) ? getWidgetById(id) : nullptr;
        if (auto* scope = dynamic_cast<VectorScope*>(widget)) scope->setMode(static_cast<VectorScope::Mode>(static_cast<int>(args[1].toNumber())));
        return c.undefined();
    });

    // VectorSpectrum configuration
    registerFunc(ctx, "_widget_spectrumSetFreqScale", [getWidgetIdArg](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (args.size() < 2) return c.undefined();
        int id = getWidgetIdArg(args[0]);
        Widget* widget = (id >= 0) ? getWidgetById(id) : nullptr;
        if (auto* spectrum = dynamic_cast<VectorSpectrum*>(widget)) spectrum->setFrequencyScale(static_cast<VectorSpectrum::Scale>(static_cast<int>(args[1].toNumber())));
        return c.undefined();
    });

    registerFunc(ctx, "_widget_spectrumSetRangeDB", [getWidgetIdArg](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (args.size() < 3) return c.undefined();
        int id = getWidgetIdArg(args[0]);
        Widget* widget = (id >= 0) ? getWidgetById(id) : nullptr;
        if (auto* spectrum = dynamic_cast<VectorSpectrum*>(widget)) spectrum->setRangeDB(static_cast<float>(args[1].toNumber()), static_cast<float>(args[2].toNumber()));
        return c.undefined();
    });

    registerFunc(ctx, "_widget_spectrumSetPeakHold", [getWidgetIdArg](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (args.size() < 2) return c.undefined();
        int id = getWidgetIdArg(args[0]);
        Widget* widget = (id >= 0) ? getWidgetById(id) : nullptr;
        if (auto* spectrum = dynamic_cast<VectorSpectrum*>(widget)) spectrum->setPeakHoldEnabled(args[1].toBoolean());
        return c.undefined();
    });

    registerFunc(ctx, "_widget_spectrumSetDisplayStyle", [getWidgetIdArg](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (args.size() < 2) return c.undefined();
        int id = getWidgetIdArg(args[0]);
        Widget* widget = (id >= 0) ? getWidgetById(id) : nullptr;
        if (auto* spectrum = dynamic_cast<VectorSpectrum*>(widget)) spectrum->setDisplayStyle(static_cast<VectorSpectrum::DisplayStyle>(static_cast<int>(args[1].toNumber())));
        return c.undefined();
    });

    registerFunc(ctx, "_widget_spectrumSetGradient", [getWidgetIdArg](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (args.size() < 3) return c.undefined();
        int id = getWidgetIdArg(args[0]);
        Widget* widget = (id >= 0) ? getWidgetById(id) : nullptr;
        if (auto* spectrum = dynamic_cast<VectorSpectrum*>(widget)) spectrum->setGradient(static_cast<uint32_t>(args[1].toNumber()), static_cast<uint32_t>(args[2].toNumber()));
        return c.undefined();
    });

    // MeterBase configuration (shared by VectorMeter, VectorLEDMeter, VectorPeakAvgMeter)
    registerFunc(ctx, "_widget_meterSetRange", [getWidgetIdArg](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (args.size() < 3) return c.undefined();
        int id = getWidgetIdArg(args[0]);
        Widget* widget = (id >= 0) ? getWidgetById(id) : nullptr;
        if (auto* meter = dynamic_cast<MeterBase*>(widget)) meter->setRange(args[1].toNumber(), args[2].toNumber());
        return c.undefined();
    });

    registerFunc(ctx, "_widget_meterSetDirection", [getWidgetIdArg](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (args.size() < 2) return c.undefined();
        int id = getWidgetIdArg(args[0]);
        Widget* widget = (id >= 0) ? getWidgetById(id) : nullptr;
        if (auto* meter = dynamic_cast<MeterBase*>(widget)) meter->setDirection(static_cast<MeterBase::Direction>(static_cast<int>(args[1].toNumber())));
        return c.undefined();
    });

    registerFunc(ctx, "_widget_ledMeterSetThresholds", [getWidgetIdArg](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (args.size() < 3) return c.undefined();
        int id = getWidgetIdArg(args[0]);
        Widget* widget = (id >= 0) ? getWidgetById(id) : nullptr;
        if (auto* meter = dynamic_cast<VectorLEDMeter*>(widget)) meter->setThresholds(args[1].toNumber(), args[2].toNumber());
        return c.undefined();
    });

    // VectorDisplay configuration
    registerFunc(ctx, "_widget_displaySetRange", [getWidgetIdArg](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (args.size() < 3) return c.undefined();
        int id = getWidgetIdArg(args[0]);
        Widget* widget = (id >= 0) ? getWidgetById(id) : nullptr;
        if (auto* display = dynamic_cast<VectorDisplay*>(widget)) display->setRange(args[1].toNumber(), args[2].toNumber());
        return c.undefined();
    });

    registerFunc(ctx, "_widget_displaySetFilled", [getWidgetIdArg](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (args.size() < 2) return c.undefined();
        int id = getWidgetIdArg(args[0]);
        Widget* widget = (id >= 0) ? getWidgetById(id) : nullptr;
        if (auto* display = dynamic_cast<VectorDisplay*>(widget)) display->setFilled(args[1].toBoolean());
        return c.undefined();
    });

    // Context access
    registerFunc(ctx, "_widget_getRootId", [](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
        if (!gCurrentWidgetContext) return c.number(-1);
        Container* root = gCurrentWidgetContext->root();

        // Check if root is already registered
        for (const auto& [id, widget] : gWidgetRegistry) {
            if (widget == root) return c.number(id);
        }

        return c.number(registerWidget(root));
    });

    registerFunc(ctx, "_widget_getByTag", [getWidgetIdArg](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        if (!gCurrentWidgetContext || args.empty())
            return c.number(-1);
        int tag = getWidgetIdArg(args[0]);
        if (tag < 0) return c.number(-1);

        Widget* widget = gCurrentWidgetContext->widgetWithTag(tag);
        if (!widget) return c.number(-1);

        // Check if widget is already registered
        for (const auto& [id, w] : gWidgetRegistry) {
            if (w == widget) return c.number(id);
        }

        return c.number(registerWidget(widget));
    });

    // JavaScript wrapper API
    std::string jsCode = R"(
// MGFX Widget System JavaScript API
globalThis.mgfx = globalThis.mgfx || {};

mgfx.rect = function(x, y, w, h) {
    return _mgfx_rect(x, y, w, h);
};

// Widget wrapper class
class MgfxWidget {
    constructor(id) {
        this._id = id;
        this._onValueChangeFn = null;
    }

    get bounds() { return _widget_getBounds(this._id); }
    set bounds(b) { _widget_setBounds(this._id, b.left || b.x || 0, b.top || b.y || 0,
                                      b.width || b.w || 0, b.height || b.h || 0); }

    get tag() { return _widget_getTag(this._id); }
    set tag(t) { _widget_setTag(this._id, t); }

    get name() { return _widget_getName(this._id); }
    set name(n) { _widget_setName(this._id, n); }

    get hidden() { return _widget_isHidden(this._id); }
    set hidden(h) { _widget_setHidden(this._id, h); }

    get disabled() { return _widget_isDisabled(this._id); }
    set disabled(d) { _widget_setDisabled(this._id, d); }

    get value() { return _widget_getValue(this._id); }
    set value(v) { _widget_setValue(this._id, v); }

    get paramIndex() { return _widget_getParamIndex(this._id); }

    setDirty() { _widget_setDirty(this._id); }

    // Style property - get/set style object with fgColor, bgColor, frameColor, roundness
    get style() { return _widget_getStyle(this._id); }
    set style(s) { _widget_setStyle(this._id, s); }

    // onValueChange callback - registers a global callback that C++ can invoke
    set onValueChange(fn) {
        this._onValueChangeFn = fn;
        if (fn) {
            const callbackName = '_widgetCb_' + this._id;
            const self = this;
            globalThis[callbackName] = function(id, value) {
                if (self._onValueChangeFn) {
                    self._onValueChangeFn(value, self);
                }
            };
            _widget_setOnValueChange(this._id, callbackName);
        } else {
            _widget_setOnValueChange(this._id, null);
        }
    }
    get onValueChange() { return this._onValueChangeFn; }
}

// Visualization widget wrappers
class MgfxScope extends MgfxWidget {
    pushSamples(data) { _widget_scopePushSamples(this._id, data); }
    pushSamplesStereo(l, r) { _widget_scopePushSamplesStereo(this._id, l, r); }
    set showGrid(b) { _widget_scopeSetShowGrid(this._id, b); }
    set lineColor(c) { _widget_scopeSetLineColor(this._id, c); }
    set mode(m) { _widget_scopeSetMode(this._id, m); }
}

class MgfxSpectrum extends MgfxWidget {
    setData(data) { _widget_spectrumSetData(this._id, data); }
    set frequencyScale(s) { _widget_spectrumSetFreqScale(this._id, s); }
    setRangeDB(min, max) { _widget_spectrumSetRangeDB(this._id, min, max); }
    set peakHold(b) { _widget_spectrumSetPeakHold(this._id, b); }
    set displayStyle(s) { _widget_spectrumSetDisplayStyle(this._id, s); }
    setGradient(low, high) { _widget_spectrumSetGradient(this._id, low, high); }
}

class MgfxMeter extends MgfxWidget {
    setValue(dB) { _widget_meterSetValue(this._id, dB); }
    setRange(min, max) { _widget_meterSetRange(this._id, min, max); }
    set direction(d) { _widget_meterSetDirection(this._id, d); }
    setThresholds(mid, high) { _widget_ledMeterSetThresholds(this._id, mid, high); }
}

class MgfxDisplay extends MgfxWidget {
    pushValue(v) { _widget_displayPushValue(this._id, v); }
    setRange(min, max) { _widget_displaySetRange(this._id, min, max); }
    set filled(b) { _widget_displaySetFilled(this._id, b); }
}

class MgfxSVGKnob extends MgfxWidget {
    set rotationRange(degrees) { _widget_svgKnobSetRotationRange(this._id, degrees); }
    set startAngle(degrees) { _widget_svgKnobSetStartAngle(this._id, degrees); }
}

// Container wrapper with widget creation methods
class MgfxContainer extends MgfxWidget {
    createSVGKnob(opts = {}) {
        const svg = opts.svg;
        if (!svg || !svg._native) return null;
        const id = _widget_createSVGKnob(
            opts.x || 0, opts.y || 0,
            opts.w || opts.width || 60, opts.h || opts.height || 60,
            opts.paramIndex !== undefined ? opts.paramIndex : -1,
            svg._native,
            opts.rotationRange || 270,
            opts.startAngle !== undefined ? opts.startAngle : -135
        );
        if (id < 0) return null;
        return new MgfxSVGKnob(id);
    }

    createKnob(opts = {}) {
        const id = _widget_createVectorKnob(
            opts.x || 0, opts.y || 0,
            opts.w || opts.width || 60, opts.h || opts.height || 60,
            opts.paramIndex !== undefined ? opts.paramIndex : -1
        );
        return new MgfxWidget(id);
    }

    createSlider(opts = {}) {
        const id = _widget_createVectorSlider(
            opts.x || 0, opts.y || 0,
            opts.w || opts.width || 30, opts.h || opts.height || 120,
            opts.paramIndex !== undefined ? opts.paramIndex : -1
        );
        return new MgfxWidget(id);
    }

    createButton(opts = {}) {
        const id = _widget_createVectorButton(
            opts.x || 0, opts.y || 0,
            opts.w || opts.width || 80, opts.h || opts.height || 30,
            opts.label || ''
        );
        return new MgfxWidget(id);
    }

    createSwitch(opts = {}) {
        const id = _widget_createVectorSwitch(
            opts.x || 0, opts.y || 0,
            opts.w || opts.width || 50, opts.h || opts.height || 25,
            opts.paramIndex !== undefined ? opts.paramIndex : -1,
            opts.numStates || 2
        );
        return new MgfxWidget(id);
    }

    createScope(opts = {}) {
        const id = _widget_createVectorScope(
            opts.x || 0, opts.y || 0,
            opts.w || opts.width || 200, opts.h || opts.height || 150,
            opts.bufferSize || 1024
        );
        return new MgfxScope(id);
    }

    createSpectrum(opts = {}) {
        const id = _widget_createVectorSpectrum(
            opts.x || 0, opts.y || 0,
            opts.w || opts.width || 200, opts.h || opts.height || 150,
            opts.numBins || 256
        );
        return new MgfxSpectrum(id);
    }

    createLEDMeter(opts = {}) {
        const id = _widget_createVectorLEDMeter(
            opts.x || 0, opts.y || 0,
            opts.w || opts.width || 30, opts.h || opts.height || 200,
            opts.numSegments || 12
        );
        return new MgfxMeter(id);
    }

    createDisplay(opts = {}) {
        const id = _widget_createVectorDisplay(
            opts.x || 0, opts.y || 0,
            opts.w || opts.width || 200, opts.h || opts.height || 100,
            opts.historySize || 256
        );
        return new MgfxDisplay(id);
    }
}

// Root container accessor
Object.defineProperty(mgfx, 'root', {
    get: function() {
        const id = _widget_getRootId();
        return new MgfxContainer(id);
    }
});

// Get widget by tag
mgfx.getWidgetByTag = function(tag) {
    const id = _widget_getByTag(tag);
    if (id < 0) return null;
    return new MgfxWidget(id);
};
)";

    js.run(jsCode);
}

} // namespace mgfx

#endif // MGFX_HAS_JS
