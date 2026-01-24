// MGFX JavaScript Support - QuickJS Implementation via CHOC
//
// This file must be compiled exactly once in the project as it includes
// the QuickJS implementation from CHOC.

#include "mgfx_js.h"
#include "mgfx_js_webgpu.h"
#include "mgfx_log.h"

#ifdef MGFX_HAS_JS

#include "mgfx_context.h"
#include "mgfx_audio.h"
#include "mgfx_canvas.h"
#include "mgfx_dialogs.h"
#include "mgfx_events.h"
#include "mgfx_fonts.h"
#include "mgfx_resources.h"
#include "mgfx_textinput.h"
#include "mgfx_shader.h"
#include "mgfx_window.h"
#include "mgfx_widget.h"
#include "mgfx_widget_context.h"
#include "mgfx_controls.h"
#include "mgfx_controls_vector.h"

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

// Include CHOC QuickJS (this includes the entire QuickJS implementation)
#ifdef __EMSCRIPTEN__
// Emscripten needs sys/time.h for struct timeval used in QuickJS
#include <sys/time.h>
#endif
#include <choc/javascript/choc_javascript_QuickJS.h>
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

namespace {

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
    Window* window = nullptr;
    Canvas2D* currentCanvas = nullptr;
    Canvas2D* overlayCanvas = nullptr;  // For overlay rendering (after post-processing)
    choc::javascript::Context jsContext;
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

    // Path2D storage (id -> path)
    std::map<int, Path2D> paths;
    int nextPathId = 1;

    // Gradient storage (id -> gradient info)
    struct GradientInfo {
        bool isLinear;
        float x0, y0, x1, y1, r0, r1;
        std::vector<std::pair<float, std::string>> stops;
    };
    std::map<int, GradientInfo> gradients;
    int nextGradientId = 1;

    // RuntimeShader storage (id -> shader and uniforms)
    struct ShaderInfo {
        RuntimeShader shader;
        UniformData uniforms;
        std::unordered_map<std::string, sk_sp<SkShader>> childShaders;
        std::string lastError;
    };
    std::map<int, ShaderInfo> shaders;
    int nextShaderId = 1;
    std::string lastShaderError;

    // Raw SkShader storage (for image/camera shaders used as children)
    std::map<int, sk_sp<SkShader>> rawShaders;
    int nextRawShaderId = 10000;  // Start high to avoid collision with RuntimeShader IDs

    // Popup menu storage (id -> menu)
    std::map<int, std::unique_ptr<dialogs::PopupMenu>> popupMenus;
    int nextPopupMenuId = 1;

#ifdef MGFX_HAS_SVG
    // SVG storage (id -> SVGDocument)
    std::map<int, SVGDocument> svgDocuments;
    int nextSvgId = 1;
#endif

    // Image storage (id -> image info)
    struct ImageInfo {
        sk_sp<SkImage> image;
        std::string path;
        int width = 0;
        int height = 0;
        bool complete = false;
    };
    std::map<int, ImageInfo> images;
    int nextImageId = 1;

    // Pattern storage (id -> pattern info)
    struct PatternInfo {
        int imageId;
        std::string repeat;
    };
    std::map<int, PatternInfo> patterns;
    int nextPatternId = 1;

    // Resource manager for image loading
    ResourceManager* resourceManager = nullptr;

#ifdef MGFX_HAS_SKPARAGRAPH
    // ParagraphBuilder storage (id -> builder)
    std::map<int, std::unique_ptr<ParagraphBuilder>> paragraphBuilders;
    int nextParagraphBuilderId = 1;

    // Paragraph storage (id -> paragraph)
    std::map<int, std::unique_ptr<Paragraph>> paragraphs;
    int nextParagraphId = 1;
#endif

    // TextInput storage (id -> textinput)
    std::map<int, std::unique_ptr<TextInput>> textInputs;
    int nextTextInputId = 1;

#ifdef MGFX_HAS_CLAY
    // Clay UI state
    std::unique_ptr<ClayContext> clayContext;
    std::unique_ptr<ClayRenderer> clayRenderer;
#endif

#ifdef MGFX_HAS_CAMERA
    // Camera storage (id -> camera info)
    struct CameraInfo {
        std::unique_ptr<Camera> camera;
        sk_sp<SkImage> currentFrame;  // Cached SkImage of current frame
        int width = 0;
        int height = 0;
    };
    std::map<int, CameraInfo> cameras;
    int nextCameraId = 1;
#endif

#ifdef MGFX_HAS_SFX
    // Sound effects engine and loaded sounds
    std::unique_ptr<SfxEngine> sfxEngine;
    std::map<int, std::unique_ptr<SoundEffect>> sounds;
    int nextSoundId = 1;
#endif

#ifdef MGFX_HAS_GRAPHITE
    // Post-processing pipeline
    std::unique_ptr<PostProcessPipeline> postProcessPipeline;

    // Frame capture storage (id -> capture info)
    struct FrameCaptureInfo {
        std::unique_ptr<FrameCapture> capture;
        std::string pendingBase64Type;  // For async data URL requests
        int pendingBase64Quality = 92;
        bool dataUrlReady = false;
        std::string dataUrlResult;
    };
    std::map<int, FrameCaptureInfo> frameCaptures;
    int nextFrameCaptureId = 1;

    // Offscreen 3D texture storage (id -> offscreen info)
    // Enables rendering WebGPU 3D content and drawing it to Canvas 2D
    struct Offscreen3DInfo {
        std::unique_ptr<Offscreen3DTexture> texture;
        sk_sp<SkImage> currentImage;  // Cached SkImage from makeImage()
        int colorViewId = -1;         // Registered view ID in WebGPURegistry
        int depthViewId = -1;
        int msaaViewId = -1;
    };
    std::map<int, Offscreen3DInfo> offscreen3DTextures;
    int nextOffscreen3DId = 1;
#endif

    // WebGPU object registry (for WebGPU JS bindings)
    WebGPURegistry webgpuRegistry;

    // File watcher for hot reload (macOS only - requires FSEvents)
#ifdef MGFX_HAS_FILE_WATCHER
    std::unique_ptr<choc::file::Watcher> fileWatcher;
    std::atomic<bool> needsReload{false};
#endif

    Impl(Window* win) : window(win)
    {
        basePath_ = std::filesystem::current_path();
        initContext();
    }

    Impl(Context* ctx, Window* win) : context(ctx), window(win)
    {
        basePath_ = std::filesystem::current_path();
        initContext();
    }

    void initContext()
    {
        jsContext = choc::javascript::createQuickJSContext();
        registerBindings();
        setupFontEnumerationBindings();
        setupTextInputBindings();
        injectPreamble();

        // WebGPU bindings (after main preamble so canvas object exists)
        // Pass pointer to resourceManager so it can be accessed when JS runs
        registerWebGPUBindings(jsContext, window, webgpuRegistry, &resourceManager);
        injectWebGPUPreamble(jsContext);
    }

    void registerBindings()
    {
        // Console
        jsContext.registerFunction("_console_log", [](choc::javascript::ArgumentList args) {
            for (size_t i = 0; i < args.size(); ++i) {
                if (i > 0) std::cout << " ";
                if (auto* v = args[i])
                    std::cout << choc::json::toString(*v, false);
            }
            std::cout << std::endl;
            return choc::value::Value();
        });

        jsContext.registerFunction("_console_warn", [](choc::javascript::ArgumentList args) {
            std::cerr << "[WARN] ";
            for (size_t i = 0; i < args.size(); ++i) {
                if (i > 0) std::cerr << " ";
                if (auto* v = args[i])
                    std::cerr << choc::json::toString(*v, false);
            }
            std::cerr << std::endl;
            return choc::value::Value();
        });

        jsContext.registerFunction("_console_error", [](choc::javascript::ArgumentList args) {
            std::cerr << "[ERROR] ";
            for (size_t i = 0; i < args.size(); ++i) {
                if (i > 0) std::cerr << " ";
                if (auto* v = args[i])
                    std::cerr << choc::json::toString(*v, false);
            }
            std::cerr << std::endl;
            return choc::value::Value();
        });

        // Timers - store callback as string to call later
        jsContext.registerFunction("_setTimeout", [this](choc::javascript::ArgumentList args) {
            auto callbackName = args.get<std::string>(0, "");
            auto delay = args.get<double>(1, 0.0);

            Timer timer;
            timer.id = nextTimerId++;
            timer.fireTime = getCurrentTimeMs() + delay;
            timer.callback = callbackName;
            timer.interval = 0;
            timers.push_back(timer);

            return choc::value::createInt32(timer.id);
        });

        jsContext.registerFunction("_setInterval", [this](choc::javascript::ArgumentList args) {
            auto callbackName = args.get<std::string>(0, "");
            auto delay = args.get<double>(1, 0.0);

            Timer timer;
            timer.id = nextTimerId++;
            timer.fireTime = getCurrentTimeMs() + delay;
            timer.callback = callbackName;
            timer.interval = delay;
            timers.push_back(timer);

            return choc::value::createInt32(timer.id);
        });

        jsContext.registerFunction("_clearTimeout", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, 0);
            for (auto& t : timers) {
                if (t.id == id)
                    t.cancelled = true;
            }
            return choc::value::Value();
        });

        jsContext.registerFunction("_clearInterval", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, 0);
            for (auto& t : timers) {
                if (t.id == id)
                    t.cancelled = true;
            }
            return choc::value::Value();
        });

        jsContext.registerFunction("_requestAnimationFrame", [this](choc::javascript::ArgumentList args) {
            auto callbackName = args.get<std::string>(0, "");

            AnimationFrameCallback cb;
            cb.id = nextAnimationFrameId++;
            cb.callback = callbackName;
            animationFrameCallbacks.push_back(cb);

            return choc::value::createInt32(cb.id);
        });

        jsContext.registerFunction("_cancelAnimationFrame", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, 0);
            for (auto& cb : animationFrameCallbacks) {
                if (cb.id == id)
                    cb.cancelled = true;
            }
            return choc::value::Value();
        });

        // Window invalidation (on-demand rendering)
        jsContext.registerFunction("_invalidate", [this](choc::javascript::ArgumentList) {
            if (window) {
                window->invalidate();
            }
            return choc::value::Value();
        });

        // Event listeners
        jsContext.registerFunction("_addEventListener", [this](choc::javascript::ArgumentList args) {
            auto eventType = args.get<std::string>(0, "");
            auto callbackName = args.get<std::string>(1, "");
            if (! eventType.empty() && ! callbackName.empty()) {
                eventListeners[eventType].push_back(callbackName);
            }
            return choc::value::Value();
        });

        jsContext.registerFunction("_removeEventListener", [this](choc::javascript::ArgumentList args) {
            auto eventType = args.get<std::string>(0, "");
            auto callbackName = args.get<std::string>(1, "");
            if (eventListeners.count(eventType)) {
                auto& listeners = eventListeners[eventType];
                listeners.erase(
                    std::remove(listeners.begin(), listeners.end(), callbackName),
                    listeners.end());
            }
            return choc::value::Value();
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
        // State
        jsContext.registerFunction("_canvas_save", [this](choc::javascript::ArgumentList) {
            if (currentCanvas) currentCanvas->save();
            return choc::value::Value();
        });

        jsContext.registerFunction("_canvas_restore", [this](choc::javascript::ArgumentList) {
            if (currentCanvas) currentCanvas->restore();
            return choc::value::Value();
        });

        // Transform
        jsContext.registerFunction("_canvas_scale", [this](choc::javascript::ArgumentList args) {
            if (currentCanvas) {
                currentCanvas->scale(args.get<float>(0, 1.0f), args.get<float>(1, 1.0f));
            }
            return choc::value::Value();
        });

        jsContext.registerFunction("_canvas_rotate", [this](choc::javascript::ArgumentList args) {
            if (currentCanvas) {
                currentCanvas->rotate(args.get<float>(0, 0.0f));
            }
            return choc::value::Value();
        });

        jsContext.registerFunction("_canvas_translate", [this](choc::javascript::ArgumentList args) {
            if (currentCanvas) {
                currentCanvas->translate(args.get<float>(0, 0.0f), args.get<float>(1, 0.0f));
            }
            return choc::value::Value();
        });

        jsContext.registerFunction("_canvas_transform", [this](choc::javascript::ArgumentList args) {
            if (currentCanvas) {
                currentCanvas->transform(
                    args.get<float>(0, 1.0f), args.get<float>(1, 0.0f),
                    args.get<float>(2, 0.0f), args.get<float>(3, 1.0f),
                    args.get<float>(4, 0.0f), args.get<float>(5, 0.0f));
            }
            return choc::value::Value();
        });

        jsContext.registerFunction("_canvas_setTransform", [this](choc::javascript::ArgumentList args) {
            if (currentCanvas) {
                currentCanvas->setTransform(
                    args.get<float>(0, 1.0f), args.get<float>(1, 0.0f),
                    args.get<float>(2, 0.0f), args.get<float>(3, 1.0f),
                    args.get<float>(4, 0.0f), args.get<float>(5, 0.0f));
            }
            return choc::value::Value();
        });

        jsContext.registerFunction("_canvas_resetTransform", [this](choc::javascript::ArgumentList) {
            if (currentCanvas) currentCanvas->resetTransform();
            return choc::value::Value();
        });

        // Drawing rectangles
        jsContext.registerFunction("_canvas_clearRect", [this](choc::javascript::ArgumentList args) {
            if (currentCanvas) {
                currentCanvas->clearRect(
                    args.get<float>(0, 0.0f), args.get<float>(1, 0.0f),
                    args.get<float>(2, 0.0f), args.get<float>(3, 0.0f));
            }
            return choc::value::Value();
        });

        jsContext.registerFunction("_canvas_fillRect", [this](choc::javascript::ArgumentList args) {
            if (currentCanvas) {
                currentCanvas->fillRect(
                    args.get<float>(0, 0.0f), args.get<float>(1, 0.0f),
                    args.get<float>(2, 0.0f), args.get<float>(3, 0.0f));
            }
            return choc::value::Value();
        });

        jsContext.registerFunction("_canvas_strokeRect", [this](choc::javascript::ArgumentList args) {
            if (currentCanvas) {
                currentCanvas->strokeRect(
                    args.get<float>(0, 0.0f), args.get<float>(1, 0.0f),
                    args.get<float>(2, 0.0f), args.get<float>(3, 0.0f));
            }
            return choc::value::Value();
        });

        // Path operations
        jsContext.registerFunction("_canvas_beginPath", [this](choc::javascript::ArgumentList) {
            if (currentCanvas) currentCanvas->beginPath();
            return choc::value::Value();
        });

        jsContext.registerFunction("_canvas_closePath", [this](choc::javascript::ArgumentList) {
            if (currentCanvas) currentCanvas->closePath();
            return choc::value::Value();
        });

        jsContext.registerFunction("_canvas_moveTo", [this](choc::javascript::ArgumentList args) {
            if (currentCanvas) {
                currentCanvas->moveTo(args.get<float>(0, 0.0f), args.get<float>(1, 0.0f));
            }
            return choc::value::Value();
        });

        jsContext.registerFunction("_canvas_lineTo", [this](choc::javascript::ArgumentList args) {
            if (currentCanvas) {
                currentCanvas->lineTo(args.get<float>(0, 0.0f), args.get<float>(1, 0.0f));
            }
            return choc::value::Value();
        });

        jsContext.registerFunction("_canvas_arc", [this](choc::javascript::ArgumentList args) {
            if (currentCanvas) {
                currentCanvas->arc(
                    args.get<float>(0, 0.0f), args.get<float>(1, 0.0f),
                    args.get<float>(2, 0.0f),
                    args.get<float>(3, 0.0f), args.get<float>(4, 0.0f),
                    args.get<bool>(5, false));
            }
            return choc::value::Value();
        });

        jsContext.registerFunction("_canvas_arcTo", [this](choc::javascript::ArgumentList args) {
            if (currentCanvas) {
                currentCanvas->arcTo(
                    args.get<float>(0, 0.0f), args.get<float>(1, 0.0f),
                    args.get<float>(2, 0.0f), args.get<float>(3, 0.0f),
                    args.get<float>(4, 0.0f));
            }
            return choc::value::Value();
        });

        jsContext.registerFunction("_canvas_bezierCurveTo", [this](choc::javascript::ArgumentList args) {
            if (currentCanvas) {
                currentCanvas->bezierCurveTo(
                    args.get<float>(0, 0.0f), args.get<float>(1, 0.0f),
                    args.get<float>(2, 0.0f), args.get<float>(3, 0.0f),
                    args.get<float>(4, 0.0f), args.get<float>(5, 0.0f));
            }
            return choc::value::Value();
        });

        jsContext.registerFunction("_canvas_quadraticCurveTo", [this](choc::javascript::ArgumentList args) {
            if (currentCanvas) {
                currentCanvas->quadraticCurveTo(
                    args.get<float>(0, 0.0f), args.get<float>(1, 0.0f),
                    args.get<float>(2, 0.0f), args.get<float>(3, 0.0f));
            }
            return choc::value::Value();
        });

        jsContext.registerFunction("_canvas_rect", [this](choc::javascript::ArgumentList args) {
            if (currentCanvas) {
                currentCanvas->rect(
                    args.get<float>(0, 0.0f), args.get<float>(1, 0.0f),
                    args.get<float>(2, 0.0f), args.get<float>(3, 0.0f));
            }
            return choc::value::Value();
        });

        jsContext.registerFunction("_canvas_roundRect", [this](choc::javascript::ArgumentList args) {
            if (currentCanvas) {
                currentCanvas->roundRect(
                    args.get<float>(0, 0.0f), args.get<float>(1, 0.0f),
                    args.get<float>(2, 0.0f), args.get<float>(3, 0.0f),
                    args.get<float>(4, 0.0f));
            }
            return choc::value::Value();
        });

        jsContext.registerFunction("_canvas_ellipse", [this](choc::javascript::ArgumentList args) {
            if (currentCanvas) {
                currentCanvas->ellipse(
                    args.get<float>(0, 0.0f), args.get<float>(1, 0.0f),
                    args.get<float>(2, 0.0f), args.get<float>(3, 0.0f),
                    args.get<float>(4, 0.0f),
                    args.get<float>(5, 0.0f), args.get<float>(6, 0.0f),
                    args.get<bool>(7, false));
            }
            return choc::value::Value();
        });

        // Fill and stroke
        jsContext.registerFunction("_canvas_fill", [this](choc::javascript::ArgumentList args) {
            if (currentCanvas) {
                auto pathId = args.get<int>(0, -1);
                if (pathId >= 0 && paths.count(pathId)) {
                    currentCanvas->fill(paths[pathId]);
                } else {
                    currentCanvas->fill();
                }
            }
            return choc::value::Value();
        });

        jsContext.registerFunction("_canvas_stroke", [this](choc::javascript::ArgumentList args) {
            if (currentCanvas) {
                auto pathId = args.get<int>(0, -1);
                if (pathId >= 0 && paths.count(pathId)) {
                    currentCanvas->stroke(paths[pathId]);
                } else {
                    currentCanvas->stroke();
                }
            }
            return choc::value::Value();
        });

        jsContext.registerFunction("_canvas_clip", [this](choc::javascript::ArgumentList args) {
            if (currentCanvas) {
                auto pathId = args.get<int>(0, -1);
                if (pathId >= 0 && paths.count(pathId)) {
                    currentCanvas->clip(paths[pathId]);
                } else {
                    currentCanvas->clip();
                }
            }
            return choc::value::Value();
        });

        // Text
        jsContext.registerFunction("_canvas_fillText", [this](choc::javascript::ArgumentList args) {
            if (currentCanvas) {
                auto text = args.get<std::string>(0, "");
                currentCanvas->fillText(
                    text.c_str(),
                    args.get<float>(1, 0.0f), args.get<float>(2, 0.0f));
            }
            return choc::value::Value();
        });

        jsContext.registerFunction("_canvas_strokeText", [this](choc::javascript::ArgumentList args) {
            if (currentCanvas) {
                auto text = args.get<std::string>(0, "");
                currentCanvas->strokeText(
                    text.c_str(),
                    args.get<float>(1, 0.0f), args.get<float>(2, 0.0f));
            }
            return choc::value::Value();
        });

        jsContext.registerFunction("_canvas_measureText", [this](choc::javascript::ArgumentList args) {
            if (currentCanvas) {
                auto text = args.get<std::string>(0, "");
                auto metrics = currentCanvas->measureText(text.c_str());
                auto result = choc::value::createObject("TextMetrics");
                result.setMember("width", metrics.width);
                return result;
            }
            return choc::value::Value();
        });

        // Style setters
        jsContext.registerFunction("_canvas_setFillStyle", [this](choc::javascript::ArgumentList args) {
            if (currentCanvas) {
                auto styleType = args.get<std::string>(0, "color");
                if (styleType == "color") {
                    auto color = args.get<std::string>(1, "#000000");
                    currentCanvas->setFillStyle(color.c_str());
                } else if (styleType == "gradient") {
                    auto gradId = args.get<int>(1, -1);
                    if (gradients.count(gradId)) {
                        auto& g = gradients[gradId];
                        CanvasGradient grad = g.isLinear
                            ? currentCanvas->createLinearGradient(g.x0, g.y0, g.x1, g.y1)
                            : currentCanvas->createRadialGradient(g.x0, g.y0, g.r0, g.x1, g.y1, g.r1);
                        for (auto& stop : g.stops) {
                            grad.addColorStop(stop.first, stop.second.c_str());
                        }
                        currentCanvas->setFillStyle(grad);
                    }
                }
            }
            return choc::value::Value();
        });

        jsContext.registerFunction("_canvas_setStrokeStyle", [this](choc::javascript::ArgumentList args) {
            if (currentCanvas) {
                auto styleType = args.get<std::string>(0, "color");
                if (styleType == "color") {
                    auto color = args.get<std::string>(1, "#000000");
                    currentCanvas->setStrokeStyle(color.c_str());
                } else if (styleType == "gradient") {
                    auto gradId = args.get<int>(1, -1);
                    if (gradients.count(gradId)) {
                        auto& g = gradients[gradId];
                        CanvasGradient grad = g.isLinear
                            ? currentCanvas->createLinearGradient(g.x0, g.y0, g.x1, g.y1)
                            : currentCanvas->createRadialGradient(g.x0, g.y0, g.r0, g.x1, g.y1, g.r1);
                        for (auto& stop : g.stops) {
                            grad.addColorStop(stop.first, stop.second.c_str());
                        }
                        currentCanvas->setStrokeStyle(grad);
                    }
                }
            }
            return choc::value::Value();
        });

        // Fill/stroke current path with a shader
        jsContext.registerFunction("_canvas_fillWithShader", [this](choc::javascript::ArgumentList args) {
            int shaderId = args.get<int>(0, -1);
            int pathId = args.get<int>(1, -1);

            if (currentCanvas && shaders.count(shaderId)) {
                auto& info = shaders[shaderId];
                if (info.shader.isValid()) {
                    auto skShader = info.shader.makeShader(info.uniforms);
                    if (skShader) {
                        SkPaint paint;
                        paint.setShader(skShader);
                        paint.setAntiAlias(true);

                        if (pathId >= 0 && paths.count(pathId)) {
                            currentCanvas->skCanvas()->drawPath(*paths[pathId].skPath(), paint);
                        }
                        // Note: To fill current path, JS should use Path2D
                    }
                }
            }
            return choc::value::Value();
        });

        jsContext.registerFunction("_canvas_strokeWithShader", [this](choc::javascript::ArgumentList args) {
            int shaderId = args.get<int>(0, -1);
            int pathId = args.get<int>(1, -1);
            float lineWidth = args.get<float>(2, 1.0f);

            if (currentCanvas && shaders.count(shaderId)) {
                auto& info = shaders[shaderId];
                if (info.shader.isValid()) {
                    auto skShader = info.shader.makeShader(info.uniforms);
                    if (skShader) {
                        SkPaint paint;
                        paint.setShader(skShader);
                        paint.setStyle(SkPaint::kStroke_Style);
                        paint.setStrokeWidth(lineWidth);
                        paint.setAntiAlias(true);

                        if (pathId >= 0 && paths.count(pathId)) {
                            currentCanvas->skCanvas()->drawPath(*paths[pathId].skPath(), paint);
                        }
                    }
                }
            }
            return choc::value::Value();
        });

        // Fill rect with shader (convenience method)
        jsContext.registerFunction("_canvas_fillRectWithShader", [this](choc::javascript::ArgumentList args) {
            int shaderId = args.get<int>(0, -1);
            float x = args.get<float>(1, 0.0f);
            float y = args.get<float>(2, 0.0f);
            float width = args.get<float>(3, 0.0f);
            float height = args.get<float>(4, 0.0f);

            if (currentCanvas && shaders.count(shaderId)) {
                auto& info = shaders[shaderId];
                if (info.shader.isValid()) {
                    auto skShader = info.shader.makeShader(info.uniforms);
                    if (skShader) {
                        SkPaint paint;
                        paint.setShader(skShader);
                        currentCanvas->skCanvas()->drawRect(
                            SkRect::MakeXYWH(x, y, width, height), paint);
                    }
                }
            }
            return choc::value::Value();
        });

        jsContext.registerFunction("_canvas_setLineWidth", [this](choc::javascript::ArgumentList args) {
            if (currentCanvas) {
                currentCanvas->setLineWidth(args.get<float>(0, 1.0f));
            }
            return choc::value::Value();
        });

        jsContext.registerFunction("_canvas_setLineCap", [this](choc::javascript::ArgumentList args) {
            if (currentCanvas) {
                auto cap = args.get<std::string>(0, "butt");
                LineCap lineCap = LineCap::Butt;
                if (cap == "round") lineCap = LineCap::Round;
                else if (cap == "square") lineCap = LineCap::Square;
                currentCanvas->setLineCap(lineCap);
            }
            return choc::value::Value();
        });

        jsContext.registerFunction("_canvas_setLineJoin", [this](choc::javascript::ArgumentList args) {
            if (currentCanvas) {
                auto join = args.get<std::string>(0, "miter");
                LineJoin lineJoin = LineJoin::Miter;
                if (join == "round") lineJoin = LineJoin::Round;
                else if (join == "bevel") lineJoin = LineJoin::Bevel;
                currentCanvas->setLineJoin(lineJoin);
            }
            return choc::value::Value();
        });

        jsContext.registerFunction("_canvas_setMiterLimit", [this](choc::javascript::ArgumentList args) {
            if (currentCanvas) {
                currentCanvas->setMiterLimit(args.get<float>(0, 10.0f));
            }
            return choc::value::Value();
        });

        jsContext.registerFunction("_canvas_setLineDash", [this](choc::javascript::ArgumentList args) {
            if (currentCanvas) {
                std::vector<float> dashes;
                if (auto* arr = args[0]) {
                    if (arr->isArray()) {
                        for (uint32_t i = 0; i < arr->size(); ++i) {
                            dashes.push_back(static_cast<float>((*arr)[i].getFloat64()));
                        }
                    }
                }
                currentCanvas->setLineDash(dashes);
            }
            return choc::value::Value();
        });

        jsContext.registerFunction("_canvas_setLineDashOffset", [this](choc::javascript::ArgumentList args) {
            if (currentCanvas) {
                currentCanvas->setLineDashOffset(args.get<float>(0, 0.0f));
            }
            return choc::value::Value();
        });

        jsContext.registerFunction("_canvas_setFont", [this](choc::javascript::ArgumentList args) {
            if (currentCanvas) {
                auto font = args.get<std::string>(0, "10px sans-serif");
                currentCanvas->setFont(font.c_str());
            }
            return choc::value::Value();
        });

        jsContext.registerFunction("_canvas_setTextAlign", [this](choc::javascript::ArgumentList args) {
            if (currentCanvas) {
                auto align = args.get<std::string>(0, "start");
                TextAlign textAlign = TextAlign::Start;
                if (align == "left") textAlign = TextAlign::Left;
                else if (align == "right") textAlign = TextAlign::Right;
                else if (align == "center") textAlign = TextAlign::Center;
                else if (align == "end") textAlign = TextAlign::End;
                currentCanvas->setTextAlign(textAlign);
            }
            return choc::value::Value();
        });

        jsContext.registerFunction("_canvas_setTextBaseline", [this](choc::javascript::ArgumentList args) {
            if (currentCanvas) {
                auto baseline = args.get<std::string>(0, "alphabetic");
                TextBaseline textBaseline = TextBaseline::Alphabetic;
                if (baseline == "top") textBaseline = TextBaseline::Top;
                else if (baseline == "hanging") textBaseline = TextBaseline::Hanging;
                else if (baseline == "middle") textBaseline = TextBaseline::Middle;
                else if (baseline == "ideographic") textBaseline = TextBaseline::Ideographic;
                else if (baseline == "bottom") textBaseline = TextBaseline::Bottom;
                currentCanvas->setTextBaseline(textBaseline);
            }
            return choc::value::Value();
        });

        jsContext.registerFunction("_canvas_setGlobalAlpha", [this](choc::javascript::ArgumentList args) {
            if (currentCanvas) {
                currentCanvas->setGlobalAlpha(args.get<float>(0, 1.0f));
            }
            return choc::value::Value();
        });

        jsContext.registerFunction("_canvas_setGlobalCompositeOperation", [this](choc::javascript::ArgumentList args) {
            if (currentCanvas) {
                auto op = args.get<std::string>(0, "source-over");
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
            return choc::value::Value();
        });

        jsContext.registerFunction("_canvas_setShadowColor", [this](choc::javascript::ArgumentList args) {
            if (currentCanvas) {
                auto color = args.get<std::string>(0, "transparent");
                currentCanvas->setShadowColor(color.c_str());
            }
            return choc::value::Value();
        });

        jsContext.registerFunction("_canvas_setShadowBlur", [this](choc::javascript::ArgumentList args) {
            if (currentCanvas) {
                currentCanvas->setShadowBlur(args.get<float>(0, 0.0f));
            }
            return choc::value::Value();
        });

        jsContext.registerFunction("_canvas_setShadowOffsetX", [this](choc::javascript::ArgumentList args) {
            if (currentCanvas) {
                currentCanvas->setShadowOffsetX(args.get<float>(0, 0.0f));
            }
            return choc::value::Value();
        });

        jsContext.registerFunction("_canvas_setShadowOffsetY", [this](choc::javascript::ArgumentList args) {
            if (currentCanvas) {
                currentCanvas->setShadowOffsetY(args.get<float>(0, 0.0f));
            }
            return choc::value::Value();
        });

        // Canvas info - return logical (CSS-like) dimensions
        // JS draws in logical coordinates, host applies HiDPI scaling
        jsContext.registerFunction("_canvas_getWidth", [this](choc::javascript::ArgumentList) {
#ifdef __EMSCRIPTEN__
            // Web: use SkCanvas dimensions (always current) divided by DPR
            if (currentCanvas && window) {
                float scale = window->displayScale();
                return choc::value::createFloat64(currentCanvas->width() / scale);
            }
#endif
            if (window) {
                return choc::value::createFloat64(window->width());
            }
            if (currentCanvas) {
                return choc::value::createFloat64(currentCanvas->width());
            }
            return choc::value::createFloat64(0);
        });

        jsContext.registerFunction("_canvas_getHeight", [this](choc::javascript::ArgumentList) {
#ifdef __EMSCRIPTEN__
            // Web: use SkCanvas dimensions (always current) divided by DPR
            if (currentCanvas && window) {
                float scale = window->displayScale();
                return choc::value::createFloat64(currentCanvas->height() / scale);
            }
#endif
            if (window) {
                return choc::value::createFloat64(window->height());
            }
            if (currentCanvas) {
                return choc::value::createFloat64(currentCanvas->height());
            }
            return choc::value::createFloat64(0);
        });
    }

    void registerWindowBindings()
    {
        jsContext.registerFunction("_window_setSize", [this](choc::javascript::ArgumentList args) {
            auto width = args.get<int>(0, 800);
            auto height = args.get<int>(1, 600);
            if (window) window->setSize(width, height);
            return choc::value::Value();
        });

        jsContext.registerFunction("_window_setTitle", [this](choc::javascript::ArgumentList args) {
            auto title = args.get<std::string>(0, "");
            if (window) window->setTitle(title.c_str());
            return choc::value::Value();
        });

        jsContext.registerFunction("_window_setAspectRatio", [this](choc::javascript::ArgumentList args) {
            auto num = args.get<int>(0, 0);
            auto den = args.get<int>(1, 0);
            if (window) window->setAspectRatio(num, den);
            return choc::value::Value();
        });

        jsContext.registerFunction("_window_close", [this](choc::javascript::ArgumentList) {
            if (window) window->close();
            return choc::value::Value();
        });

        jsContext.registerFunction("_window_setCursor", [this](choc::javascript::ArgumentList args) {
            auto cursor = args.get<std::string>(0, "default");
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
            return choc::value::Value();
        });
    }

    // Multi-window storage
    std::map<uint32_t, Window*> jsWindows;  // Window ID -> Window*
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
        // Create a new window
        jsContext.registerFunction("_mgfx_createWindow", [this](choc::javascript::ArgumentList args) {
            if (!context) {
                mgfx::log::error("[JS] mgfx.createWindow requires Context - use JsContext(ctx, window) constructor");
                return choc::value::Value(-1);
            }

            Config config;
            auto titleStr = args.get<std::string>(0, "Window");
            config.title = titleStr.c_str();
            config.width = args.get<int>(1, 400);
            config.height = args.get<int>(2, 300);

            // Optional config from object (4th arg)
            if (args.size() > 3 && args[3] && args[3]->isObject()) {
                auto& obj = *args[3];
                if (obj.hasObjectMember("popup")) config.popup = obj["popup"].getBool();
                if (obj.hasObjectMember("transparent")) config.transparent = obj["transparent"].getBool();
                if (obj.hasObjectMember("resizable")) config.resizable = obj["resizable"].getBool();
                if (obj.hasObjectMember("borderless")) config.borderless = obj["borderless"].getBool();
                if (obj.hasObjectMember("alwaysOnTop")) config.alwaysOnTop = obj["alwaysOnTop"].getBool();
                // Extended window options
                if (obj.hasObjectMember("hidden")) config.hidden = obj["hidden"].getBool();
                if (obj.hasObjectMember("minimized")) config.minimized = obj["minimized"].getBool();
                if (obj.hasObjectMember("maximized")) config.maximized = obj["maximized"].getBool();
                if (obj.hasObjectMember("fullscreen")) config.fullscreen = obj["fullscreen"].getBool();
                if (obj.hasObjectMember("utility")) config.utility = obj["utility"].getBool();
                if (obj.hasObjectMember("notFocusable")) config.notFocusable = obj["notFocusable"].getBool();
                if (obj.hasObjectMember("centered")) config.centered = obj["centered"].getBool();
                if (obj.hasObjectMember("x")) config.x = static_cast<int>(obj["x"].getFloat64());
                if (obj.hasObjectMember("y")) config.y = static_cast<int>(obj["y"].getFloat64());
            }

            Window* win = context->createWindow(config);
            if (!win) {
                return choc::value::Value(-1);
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
                        jsContext.evaluateExpression(code);
                    } catch (const choc::javascript::Error& e) {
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

                if (event.type == Event::Type::MouseButtonDown && event.button.button == 1) {
                    auto cbIt = windowClickCallbacks.find(id);
                    if (cbIt != windowClickCallbacks.end() && !cbIt->second.empty()) {
                        try {
                            std::string code = cbIt->second + "(" +
                                std::to_string(event.button.x) + ", " +
                                std::to_string(event.button.y) + ")";
                            jsContext.evaluateExpression(code);
                        } catch (const choc::javascript::Error& e) {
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
                            jsContext.evaluateExpression(code);
                        } catch (const choc::javascript::Error& e) {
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
                            jsContext.evaluateExpression(code);
                        } catch (const choc::javascript::Error& e) {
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
                            jsContext.evaluateExpression(code);
                        } catch (const choc::javascript::Error& e) {
                            reportError(e.what());
                        }
                    }
                } else if (event.type == Event::Type::WindowFocusGained) {
                    auto cbIt = windowFocusCallbacks.find(id);
                    if (cbIt != windowFocusCallbacks.end() && !cbIt->second.empty()) {
                        try {
                            jsContext.evaluateExpression(cbIt->second + "()");
                        } catch (const choc::javascript::Error& e) {
                            reportError(e.what());
                        }
                    }
                } else if (event.type == Event::Type::WindowFocusLost) {
                    auto cbIt = windowBlurCallbacks.find(id);
                    if (cbIt != windowBlurCallbacks.end() && !cbIt->second.empty()) {
                        try {
                            jsContext.evaluateExpression(cbIt->second + "()");
                        } catch (const choc::javascript::Error& e) {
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
                            jsContext.evaluateExpression(code);
                        } catch (const choc::javascript::Error& e) {
                            reportError(e.what());
                        }
                    }
                }
            });

            return choc::value::createInt32(static_cast<int32_t>(id));
        });

        // Destroy a window by ID
        jsContext.registerFunction("_mgfx_destroyWindow", [this](choc::javascript::ArgumentList args) {
            if (!context) return choc::value::Value();

            auto id = static_cast<uint32_t>(args.get<int>(0, 0));
            auto it = jsWindows.find(id);
            if (it != jsWindows.end()) {
                context->destroyWindow(it->second);
                cleanupWindowCallbacks(id);
                jsWindows.erase(it);
            }
            return choc::value::Value();
        });

        // Get window count
        jsContext.registerFunction("_mgfx_getWindowCount", [this](choc::javascript::ArgumentList) {
            if (!context) return choc::value::createInt32(0);
            return choc::value::createInt32(static_cast<int32_t>(context->windows().size()));
        });

        // Check if a window is still valid (not closed)
        jsContext.registerFunction("_mgfx_window_isValid", [this](choc::javascript::ArgumentList args) {
            auto id = static_cast<uint32_t>(args.get<int>(0, 0));
            auto it = jsWindows.find(id);
            if (it == jsWindows.end()) return choc::value::createBool(false);

            auto* win = it->second;
            if (!win) {
                cleanupWindowCallbacks(id);
                jsWindows.erase(it);
                return choc::value::createBool(false);
            }

            // IMPORTANT: Check if window is still in context's list BEFORE dereferencing
            // (the pointer may be dangling if window was destroyed via native close button)
            auto& ctxWindows = context->windows();
            bool found = std::find(ctxWindows.begin(), ctxWindows.end(), win) != ctxWindows.end();
            if (!found) {
                cleanupWindowCallbacks(id);
                jsWindows.erase(it);
                return choc::value::createBool(false);
            }

            // Now safe to check shouldClose since we know the pointer is valid
            if (win->shouldClose()) {
                cleanupWindowCallbacks(id);
                jsWindows.erase(it);
                return choc::value::createBool(false);
            }

            return choc::value::createBool(true);
        });

        // Window operations by ID
        jsContext.registerFunction("_mgfx_window_setPosition", [this](choc::javascript::ArgumentList args) {
            auto id = static_cast<uint32_t>(args.get<int>(0, 0));
            auto x = args.get<int>(1, 0);
            auto y = args.get<int>(2, 0);

            auto it = jsWindows.find(id);
            if (it != jsWindows.end() && it->second) {
                it->second->setPosition(x, y);
            }
            return choc::value::Value();
        });

        jsContext.registerFunction("_mgfx_window_getPosition", [this](choc::javascript::ArgumentList args) {
            auto id = static_cast<uint32_t>(args.get<int>(0, 0));

            auto it = jsWindows.find(id);
            if (it != jsWindows.end() && it->second) {
                int x, y;
                it->second->getPosition(x, y);
                auto result = choc::value::createObject("Position");
                result.setMember("x", choc::value::createInt32(x));
                result.setMember("y", choc::value::createInt32(y));
                return result;
            }
            return choc::value::Value();
        });

        jsContext.registerFunction("_mgfx_window_setSize", [this](choc::javascript::ArgumentList args) {
            auto id = static_cast<uint32_t>(args.get<int>(0, 0));
            auto width = args.get<int>(1, 400);
            auto height = args.get<int>(2, 300);

            auto it = jsWindows.find(id);
            if (it != jsWindows.end() && it->second) {
                it->second->setSize(width, height);
            }
            return choc::value::Value();
        });

        jsContext.registerFunction("_mgfx_window_getSize", [this](choc::javascript::ArgumentList args) {
            auto id = static_cast<uint32_t>(args.get<int>(0, 0));

            auto it = jsWindows.find(id);
            if (it != jsWindows.end() && it->second) {
                auto result = choc::value::createObject("Size");
                result.setMember("width", choc::value::createInt32(it->second->width()));
                result.setMember("height", choc::value::createInt32(it->second->height()));
                return result;
            }
            return choc::value::Value();
        });

        jsContext.registerFunction("_mgfx_window_getDisplayScale", [this](choc::javascript::ArgumentList args) {
            auto id = static_cast<uint32_t>(args.get<int>(0, 0));

            auto it = jsWindows.find(id);
            if (it != jsWindows.end() && it->second) {
                return choc::value::createFloat64(it->second->displayScale());
            }
            return choc::value::createFloat64(1.0);
        });

        jsContext.registerFunction("_mgfx_window_setTitle", [this](choc::javascript::ArgumentList args) {
            auto id = static_cast<uint32_t>(args.get<int>(0, 0));
            auto title = args.get<std::string>(1, "");

            auto it = jsWindows.find(id);
            if (it != jsWindows.end() && it->second) {
                it->second->setTitle(title.c_str());
            }
            return choc::value::Value();
        });

        jsContext.registerFunction("_mgfx_window_close", [this](choc::javascript::ArgumentList args) {
            auto id = static_cast<uint32_t>(args.get<int>(0, 0));

            auto it = jsWindows.find(id);
            if (it != jsWindows.end() && it->second) {
                it->second->close();
            }
            return choc::value::Value();
        });

        jsContext.registerFunction("_mgfx_window_invalidate", [this](choc::javascript::ArgumentList args) {
            auto id = static_cast<uint32_t>(args.get<int>(0, 0));

            auto it = jsWindows.find(id);
            if (it != jsWindows.end() && it->second) {
                it->second->invalidate();
            }
            return choc::value::Value();
        });

        // Set render callback for a window
        jsContext.registerFunction("_mgfx_window_setRenderCallback", [this](choc::javascript::ArgumentList args) {
            auto id = static_cast<uint32_t>(args.get<int>(0, 0));
            auto callbackName = args.get<std::string>(1, "");

            auto it = jsWindows.find(id);
            if (it != jsWindows.end() && it->second) {
                windowRenderCallbacks[id] = callbackName;
                it->second->invalidate();  // Trigger redraw
            }
            return choc::value::Value();
        });

        // Set click callback for a window
        jsContext.registerFunction("_mgfx_window_setClickCallback", [this](choc::javascript::ArgumentList args) {
            auto id = static_cast<uint32_t>(args.get<int>(0, 0));
            auto callbackName = args.get<std::string>(1, "");
            windowClickCallbacks[id] = callbackName;
            return choc::value::Value();
        });

        // Set mousemove callback for a window
        jsContext.registerFunction("_mgfx_window_setMouseMoveCallback", [this](choc::javascript::ArgumentList args) {
            auto id = static_cast<uint32_t>(args.get<int>(0, 0));
            auto callbackName = args.get<std::string>(1, "");
            windowMouseMoveCallbacks[id] = callbackName;
            return choc::value::Value();
        });

        // Visibility methods
        jsContext.registerFunction("_mgfx_window_show", [this](choc::javascript::ArgumentList args) {
            auto id = static_cast<uint32_t>(args.get<int>(0, 0));
            auto it = jsWindows.find(id);
            if (it != jsWindows.end() && it->second) {
                it->second->show();
            }
            return choc::value::Value();
        });

        jsContext.registerFunction("_mgfx_window_hide", [this](choc::javascript::ArgumentList args) {
            auto id = static_cast<uint32_t>(args.get<int>(0, 0));
            auto it = jsWindows.find(id);
            if (it != jsWindows.end() && it->second) {
                it->second->hide();
            }
            return choc::value::Value();
        });

        jsContext.registerFunction("_mgfx_window_isVisible", [this](choc::javascript::ArgumentList args) {
            auto id = static_cast<uint32_t>(args.get<int>(0, 0));
            auto it = jsWindows.find(id);
            if (it != jsWindows.end() && it->second) {
                return choc::value::Value(it->second->isVisible());
            }
            return choc::value::Value(false);
        });

        // Window state methods
        jsContext.registerFunction("_mgfx_window_minimize", [this](choc::javascript::ArgumentList args) {
            auto id = static_cast<uint32_t>(args.get<int>(0, 0));
            auto it = jsWindows.find(id);
            if (it != jsWindows.end() && it->second) {
                it->second->minimize();
            }
            return choc::value::Value();
        });

        jsContext.registerFunction("_mgfx_window_maximize", [this](choc::javascript::ArgumentList args) {
            auto id = static_cast<uint32_t>(args.get<int>(0, 0));
            auto it = jsWindows.find(id);
            if (it != jsWindows.end() && it->second) {
                it->second->maximize();
            }
            return choc::value::Value();
        });

        jsContext.registerFunction("_mgfx_window_restore", [this](choc::javascript::ArgumentList args) {
            auto id = static_cast<uint32_t>(args.get<int>(0, 0));
            auto it = jsWindows.find(id);
            if (it != jsWindows.end() && it->second) {
                it->second->restore();
            }
            return choc::value::Value();
        });

        jsContext.registerFunction("_mgfx_window_isMinimized", [this](choc::javascript::ArgumentList args) {
            auto id = static_cast<uint32_t>(args.get<int>(0, 0));
            auto it = jsWindows.find(id);
            if (it != jsWindows.end() && it->second) {
                return choc::value::Value(it->second->isMinimized());
            }
            return choc::value::Value(false);
        });

        jsContext.registerFunction("_mgfx_window_isMaximized", [this](choc::javascript::ArgumentList args) {
            auto id = static_cast<uint32_t>(args.get<int>(0, 0));
            auto it = jsWindows.find(id);
            if (it != jsWindows.end() && it->second) {
                return choc::value::Value(it->second->isMaximized());
            }
            return choc::value::Value(false);
        });

        // Fullscreen methods
        jsContext.registerFunction("_mgfx_window_setFullscreen", [this](choc::javascript::ArgumentList args) {
            auto id = static_cast<uint32_t>(args.get<int>(0, 0));
            auto fullscreen = args.get<bool>(1, false);
            auto it = jsWindows.find(id);
            if (it != jsWindows.end() && it->second) {
                it->second->setFullscreen(fullscreen);
            }
            return choc::value::Value();
        });

        jsContext.registerFunction("_mgfx_window_isFullscreen", [this](choc::javascript::ArgumentList args) {
            auto id = static_cast<uint32_t>(args.get<int>(0, 0));
            auto it = jsWindows.find(id);
            if (it != jsWindows.end() && it->second) {
                return choc::value::Value(it->second->isFullscreen());
            }
            return choc::value::Value(false);
        });

        // Focus methods
        jsContext.registerFunction("_mgfx_window_focus", [this](choc::javascript::ArgumentList args) {
            auto id = static_cast<uint32_t>(args.get<int>(0, 0));
            auto it = jsWindows.find(id);
            if (it != jsWindows.end() && it->second) {
                it->second->focus();
            }
            return choc::value::Value();
        });

        jsContext.registerFunction("_mgfx_window_raise", [this](choc::javascript::ArgumentList args) {
            auto id = static_cast<uint32_t>(args.get<int>(0, 0));
            auto it = jsWindows.find(id);
            if (it != jsWindows.end() && it->second) {
                it->second->raise();
            }
            return choc::value::Value();
        });

        jsContext.registerFunction("_mgfx_window_hasFocus", [this](choc::javascript::ArgumentList args) {
            auto id = static_cast<uint32_t>(args.get<int>(0, 0));
            auto it = jsWindows.find(id);
            if (it != jsWindows.end() && it->second) {
                return choc::value::Value(it->second->hasFocus());
            }
            return choc::value::Value(false);
        });

        // Keyboard callbacks
        jsContext.registerFunction("_mgfx_window_setKeyDownCallback", [this](choc::javascript::ArgumentList args) {
            auto id = static_cast<uint32_t>(args.get<int>(0, 0));
            auto callbackName = args.get<std::string>(1, "");
            windowKeyDownCallbacks[id] = callbackName;
            return choc::value::Value();
        });

        jsContext.registerFunction("_mgfx_window_setKeyUpCallback", [this](choc::javascript::ArgumentList args) {
            auto id = static_cast<uint32_t>(args.get<int>(0, 0));
            auto callbackName = args.get<std::string>(1, "");
            windowKeyUpCallbacks[id] = callbackName;
            return choc::value::Value();
        });

        // Focus callbacks
        jsContext.registerFunction("_mgfx_window_setFocusCallback", [this](choc::javascript::ArgumentList args) {
            auto id = static_cast<uint32_t>(args.get<int>(0, 0));
            auto callbackName = args.get<std::string>(1, "");
            windowFocusCallbacks[id] = callbackName;
            return choc::value::Value();
        });

        jsContext.registerFunction("_mgfx_window_setBlurCallback", [this](choc::javascript::ArgumentList args) {
            auto id = static_cast<uint32_t>(args.get<int>(0, 0));
            auto callbackName = args.get<std::string>(1, "");
            windowBlurCallbacks[id] = callbackName;
            return choc::value::Value();
        });

        jsContext.registerFunction("_mgfx_window_setResizeCallback", [this](choc::javascript::ArgumentList args) {
            auto id = static_cast<uint32_t>(args.get<int>(0, 0));
            auto callbackName = args.get<std::string>(1, "");
            windowResizeCallbacks[id] = callbackName;
            return choc::value::Value();
        });
    }

    void registerPath2DBindings()
    {
        jsContext.registerFunction("_path2d_create", [this](choc::javascript::ArgumentList args) {
            int id = nextPathId++;
            auto svgPath = args.get<std::string>(0, "");
            if (! svgPath.empty()) {
                paths[id] = Path2D(svgPath.c_str());
            } else {
                paths[id] = Path2D();
            }
            return choc::value::createInt32(id);
        });

        jsContext.registerFunction("_path2d_destroy", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, -1);
            paths.erase(id);
            return choc::value::Value();
        });

        jsContext.registerFunction("_path2d_moveTo", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, -1);
            if (paths.count(id)) {
                paths[id].moveTo(args.get<float>(1, 0.0f), args.get<float>(2, 0.0f));
            }
            return choc::value::Value();
        });

        jsContext.registerFunction("_path2d_lineTo", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, -1);
            if (paths.count(id)) {
                paths[id].lineTo(args.get<float>(1, 0.0f), args.get<float>(2, 0.0f));
            }
            return choc::value::Value();
        });

        jsContext.registerFunction("_path2d_arc", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, -1);
            if (paths.count(id)) {
                paths[id].arc(
                    args.get<float>(1, 0.0f), args.get<float>(2, 0.0f),
                    args.get<float>(3, 0.0f),
                    args.get<float>(4, 0.0f), args.get<float>(5, 0.0f),
                    args.get<bool>(6, false));
            }
            return choc::value::Value();
        });

        jsContext.registerFunction("_path2d_arcTo", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, -1);
            if (paths.count(id)) {
                paths[id].arcTo(
                    args.get<float>(1, 0.0f), args.get<float>(2, 0.0f),
                    args.get<float>(3, 0.0f), args.get<float>(4, 0.0f),
                    args.get<float>(5, 0.0f));
            }
            return choc::value::Value();
        });

        jsContext.registerFunction("_path2d_bezierCurveTo", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, -1);
            if (paths.count(id)) {
                paths[id].bezierCurveTo(
                    args.get<float>(1, 0.0f), args.get<float>(2, 0.0f),
                    args.get<float>(3, 0.0f), args.get<float>(4, 0.0f),
                    args.get<float>(5, 0.0f), args.get<float>(6, 0.0f));
            }
            return choc::value::Value();
        });

        jsContext.registerFunction("_path2d_quadraticCurveTo", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, -1);
            if (paths.count(id)) {
                paths[id].quadraticCurveTo(
                    args.get<float>(1, 0.0f), args.get<float>(2, 0.0f),
                    args.get<float>(3, 0.0f), args.get<float>(4, 0.0f));
            }
            return choc::value::Value();
        });

        jsContext.registerFunction("_path2d_rect", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, -1);
            if (paths.count(id)) {
                paths[id].rect(
                    args.get<float>(1, 0.0f), args.get<float>(2, 0.0f),
                    args.get<float>(3, 0.0f), args.get<float>(4, 0.0f));
            }
            return choc::value::Value();
        });

        jsContext.registerFunction("_path2d_roundRect", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, -1);
            if (paths.count(id)) {
                paths[id].roundRect(
                    args.get<float>(1, 0.0f), args.get<float>(2, 0.0f),
                    args.get<float>(3, 0.0f), args.get<float>(4, 0.0f),
                    args.get<float>(5, 0.0f));
            }
            return choc::value::Value();
        });

        jsContext.registerFunction("_path2d_ellipse", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, -1);
            if (paths.count(id)) {
                paths[id].ellipse(
                    args.get<float>(1, 0.0f), args.get<float>(2, 0.0f),
                    args.get<float>(3, 0.0f), args.get<float>(4, 0.0f),
                    args.get<float>(5, 0.0f),
                    args.get<float>(6, 0.0f), args.get<float>(7, 0.0f),
                    args.get<bool>(8, false));
            }
            return choc::value::Value();
        });

        jsContext.registerFunction("_path2d_closePath", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, -1);
            if (paths.count(id)) {
                paths[id].closePath();
            }
            return choc::value::Value();
        });

        jsContext.registerFunction("_path2d_addPath", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, -1);
            auto otherId = args.get<int>(1, -1);
            if (paths.count(id) && paths.count(otherId)) {
                paths[id].addPath(paths[otherId]);
            }
            return choc::value::Value();
        });

        // === Conic curves ===
        jsContext.registerFunction("_path2d_conicTo", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, -1);
            if (paths.count(id)) {
                paths[id].conicTo(
                    args.get<float>(1, 0.0f), args.get<float>(2, 0.0f),
                    args.get<float>(3, 0.0f), args.get<float>(4, 0.0f),
                    args.get<float>(5, 1.0f));
            }
            return choc::value::Value();
        });

        // === Relative path commands ===
        jsContext.registerFunction("_path2d_rMoveTo", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, -1);
            if (paths.count(id)) {
                paths[id].rMoveTo(args.get<float>(1, 0.0f), args.get<float>(2, 0.0f));
            }
            return choc::value::Value();
        });

        jsContext.registerFunction("_path2d_rLineTo", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, -1);
            if (paths.count(id)) {
                paths[id].rLineTo(args.get<float>(1, 0.0f), args.get<float>(2, 0.0f));
            }
            return choc::value::Value();
        });

        jsContext.registerFunction("_path2d_rQuadraticCurveTo", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, -1);
            if (paths.count(id)) {
                paths[id].rQuadraticCurveTo(
                    args.get<float>(1, 0.0f), args.get<float>(2, 0.0f),
                    args.get<float>(3, 0.0f), args.get<float>(4, 0.0f));
            }
            return choc::value::Value();
        });

        jsContext.registerFunction("_path2d_rBezierCurveTo", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, -1);
            if (paths.count(id)) {
                paths[id].rBezierCurveTo(
                    args.get<float>(1, 0.0f), args.get<float>(2, 0.0f),
                    args.get<float>(3, 0.0f), args.get<float>(4, 0.0f),
                    args.get<float>(5, 0.0f), args.get<float>(6, 0.0f));
            }
            return choc::value::Value();
        });

        jsContext.registerFunction("_path2d_rConicTo", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, -1);
            if (paths.count(id)) {
                paths[id].rConicTo(
                    args.get<float>(1, 0.0f), args.get<float>(2, 0.0f),
                    args.get<float>(3, 0.0f), args.get<float>(4, 0.0f),
                    args.get<float>(5, 1.0f));
            }
            return choc::value::Value();
        });

        // === Add primitives ===
        jsContext.registerFunction("_path2d_addCircle", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, -1);
            if (paths.count(id)) {
                paths[id].addCircle(
                    args.get<float>(1, 0.0f), args.get<float>(2, 0.0f),
                    args.get<float>(3, 0.0f));
            }
            return choc::value::Value();
        });

        jsContext.registerFunction("_path2d_addOval", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, -1);
            if (paths.count(id)) {
                paths[id].addOval(
                    args.get<float>(1, 0.0f), args.get<float>(2, 0.0f),
                    args.get<float>(3, 0.0f), args.get<float>(4, 0.0f));
            }
            return choc::value::Value();
        });

        jsContext.registerFunction("_path2d_addArc", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, -1);
            if (paths.count(id)) {
                paths[id].addArc(
                    args.get<float>(1, 0.0f), args.get<float>(2, 0.0f),
                    args.get<float>(3, 0.0f), args.get<float>(4, 0.0f),
                    args.get<float>(5, 0.0f), args.get<float>(6, 0.0f));
            }
            return choc::value::Value();
        });

        jsContext.registerFunction("_path2d_addPolygon", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, -1);
            if (paths.count(id)) {
                std::vector<float> points;
                if (auto* arr = args[1]) {
                    if (arr->isArray()) {
                        for (uint32_t i = 0; i < arr->size(); ++i) {
                            points.push_back(static_cast<float>((*arr)[i].getFloat64()));
                        }
                    }
                }
                bool close = args.get<bool>(2, true);
                if (points.size() >= 4) {
                    paths[id].addPolygon(points, close);
                }
            }
            return choc::value::Value();
        });

        // === Path queries ===
        jsContext.registerFunction("_path2d_isEmpty", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, -1);
            if (paths.count(id)) {
                return choc::value::createBool(paths[id].isEmpty());
            }
            return choc::value::createBool(true);
        });

        jsContext.registerFunction("_path2d_getBounds", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, -1);
            if (paths.count(id)) {
                auto bounds = paths[id].getBounds();
                auto result = choc::value::createObject("PathBounds");
                result.setMember("left", bounds.left);
                result.setMember("top", bounds.top);
                result.setMember("right", bounds.right);
                result.setMember("bottom", bounds.bottom);
                result.setMember("width", bounds.width());
                result.setMember("height", bounds.height());
                return result;
            }
            return choc::value::Value();
        });

        jsContext.registerFunction("_path2d_getTightBounds", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, -1);
            if (paths.count(id)) {
                auto bounds = paths[id].getTightBounds();
                auto result = choc::value::createObject("PathBounds");
                result.setMember("left", bounds.left);
                result.setMember("top", bounds.top);
                result.setMember("right", bounds.right);
                result.setMember("bottom", bounds.bottom);
                result.setMember("width", bounds.width());
                result.setMember("height", bounds.height());
                return result;
            }
            return choc::value::Value();
        });

        jsContext.registerFunction("_path2d_getLastPoint", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, -1);
            if (paths.count(id)) {
                float x, y;
                if (paths[id].getLastPoint(x, y)) {
                    auto result = choc::value::createObject("Point");
                    result.setMember("x", x);
                    result.setMember("y", y);
                    return result;
                }
            }
            return choc::value::Value();
        });

        jsContext.registerFunction("_path2d_countPoints", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, -1);
            if (paths.count(id)) {
                return choc::value::createInt32(paths[id].countPoints());
            }
            return choc::value::createInt32(0);
        });

        jsContext.registerFunction("_path2d_countVerbs", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, -1);
            if (paths.count(id)) {
                return choc::value::createInt32(paths[id].countVerbs());
            }
            return choc::value::createInt32(0);
        });

        jsContext.registerFunction("_path2d_contains", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, -1);
            if (paths.count(id)) {
                return choc::value::createBool(paths[id].contains(
                    args.get<float>(1, 0.0f), args.get<float>(2, 0.0f)));
            }
            return choc::value::createBool(false);
        });

        // === Fill type ===
        jsContext.registerFunction("_path2d_getFillType", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, -1);
            if (paths.count(id)) {
                auto fillType = paths[id].getFillType();
                switch (fillType) {
                    case PathFillType::Winding: return choc::value::createString("nonzero");
                    case PathFillType::EvenOdd: return choc::value::createString("evenodd");
                    case PathFillType::InverseWinding: return choc::value::createString("inverse-nonzero");
                    case PathFillType::InverseEvenOdd: return choc::value::createString("inverse-evenodd");
                }
            }
            return choc::value::createString("nonzero");
        });

        jsContext.registerFunction("_path2d_setFillType", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, -1);
            if (paths.count(id)) {
                auto fillType = args.get<std::string>(1, "nonzero");
                PathFillType ft = PathFillType::Winding;
                if (fillType == "evenodd") ft = PathFillType::EvenOdd;
                else if (fillType == "inverse-nonzero") ft = PathFillType::InverseWinding;
                else if (fillType == "inverse-evenodd") ft = PathFillType::InverseEvenOdd;
                paths[id].setFillType(ft);
            }
            return choc::value::Value();
        });

        // === Path modifications ===
        jsContext.registerFunction("_path2d_reset", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, -1);
            if (paths.count(id)) {
                paths[id].reset();
            }
            return choc::value::Value();
        });

        jsContext.registerFunction("_path2d_transform", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, -1);
            if (paths.count(id)) {
                TransformMatrix matrix;
                matrix.a = args.get<float>(1, 1.0f);
                matrix.b = args.get<float>(2, 0.0f);
                matrix.c = args.get<float>(3, 0.0f);
                matrix.d = args.get<float>(4, 1.0f);
                matrix.e = args.get<float>(5, 0.0f);
                matrix.f = args.get<float>(6, 0.0f);
                paths[id].transform(matrix);
            }
            return choc::value::Value();
        });

        jsContext.registerFunction("_path2d_offset", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, -1);
            if (paths.count(id)) {
                paths[id].offset(args.get<float>(1, 0.0f), args.get<float>(2, 0.0f));
            }
            return choc::value::Value();
        });

        jsContext.registerFunction("_path2d_reverse", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, -1);
            if (paths.count(id)) {
                paths[id].reverse();
            }
            return choc::value::Value();
        });

        // === Boolean operations ===
        jsContext.registerFunction("_path2d_op", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, -1);
            auto otherId = args.get<int>(1, -1);
            auto opName = args.get<std::string>(2, "union");
            if (paths.count(id) && paths.count(otherId)) {
                PathOp op = PathOp::Union;
                if (opName == "difference") op = PathOp::Difference;
                else if (opName == "intersect") op = PathOp::Intersect;
                else if (opName == "xor") op = PathOp::XOR;
                else if (opName == "reverseDifference") op = PathOp::ReverseDifference;
                return choc::value::createBool(paths[id].op(paths[otherId], op));
            }
            return choc::value::createBool(false);
        });

        jsContext.registerFunction("_path2d_unite", [this](choc::javascript::ArgumentList args) {
            auto id1 = args.get<int>(0, -1);
            auto id2 = args.get<int>(1, -1);
            if (paths.count(id1) && paths.count(id2)) {
                int newId = nextPathId++;
                paths[newId] = Path2D::unite(paths[id1], paths[id2]);
                return choc::value::createInt32(newId);
            }
            return choc::value::createInt32(-1);
        });

        jsContext.registerFunction("_path2d_intersect", [this](choc::javascript::ArgumentList args) {
            auto id1 = args.get<int>(0, -1);
            auto id2 = args.get<int>(1, -1);
            if (paths.count(id1) && paths.count(id2)) {
                int newId = nextPathId++;
                paths[newId] = Path2D::intersect(paths[id1], paths[id2]);
                return choc::value::createInt32(newId);
            }
            return choc::value::createInt32(-1);
        });

        jsContext.registerFunction("_path2d_subtract", [this](choc::javascript::ArgumentList args) {
            auto id1 = args.get<int>(0, -1);
            auto id2 = args.get<int>(1, -1);
            if (paths.count(id1) && paths.count(id2)) {
                int newId = nextPathId++;
                paths[newId] = Path2D::subtract(paths[id1], paths[id2]);
                return choc::value::createInt32(newId);
            }
            return choc::value::createInt32(-1);
        });

        jsContext.registerFunction("_path2d_exclude", [this](choc::javascript::ArgumentList args) {
            auto id1 = args.get<int>(0, -1);
            auto id2 = args.get<int>(1, -1);
            if (paths.count(id1) && paths.count(id2)) {
                int newId = nextPathId++;
                paths[newId] = Path2D::exclude(paths[id1], paths[id2]);
                return choc::value::createInt32(newId);
            }
            return choc::value::createInt32(-1);
        });

        // === Path simplification ===
        jsContext.registerFunction("_path2d_simplify", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, -1);
            if (paths.count(id)) {
                return choc::value::createBool(paths[id].simplify());
            }
            return choc::value::createBool(false);
        });

        // === Stroke to fill ===
        jsContext.registerFunction("_path2d_strokeToFill", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, -1);
            if (paths.count(id)) {
                float strokeWidth = args.get<float>(1, 1.0f);
                auto capStr = args.get<std::string>(2, "butt");
                auto joinStr = args.get<std::string>(3, "miter");
                float miterLimit = args.get<float>(4, 4.0f);

                LineCap cap = LineCap::Butt;
                if (capStr == "round") cap = LineCap::Round;
                else if (capStr == "square") cap = LineCap::Square;

                LineJoin join = LineJoin::Miter;
                if (joinStr == "round") join = LineJoin::Round;
                else if (joinStr == "bevel") join = LineJoin::Bevel;

                int newId = nextPathId++;
                paths[newId] = paths[id].strokeToFill(strokeWidth, cap, join, miterLimit);
                return choc::value::createInt32(newId);
            }
            return choc::value::createInt32(-1);
        });

        // === Export ===
        jsContext.registerFunction("_path2d_toSVGString", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, -1);
            if (paths.count(id)) {
                return choc::value::createString(paths[id].toSVGString());
            }
            return choc::value::createString("");
        });

        // === Raw data access ===
        jsContext.registerFunction("_path2d_getPoints", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, -1);
            if (paths.count(id)) {
                auto points = paths[id].getPoints();
                auto result = choc::value::createEmptyArray();
                for (const auto& [x, y] : points) {
                    auto pt = choc::value::createObject("Point");
                    pt.setMember("x", x);
                    pt.setMember("y", y);
                    result.addArrayElement(pt);
                }
                return result;
            }
            return choc::value::createEmptyArray();
        });
    }

    void registerGradientBindings()
    {
        jsContext.registerFunction("_gradient_createLinear", [this](choc::javascript::ArgumentList args) {
            int id = nextGradientId++;
            GradientInfo info;
            info.isLinear = true;
            info.x0 = args.get<float>(0, 0.0f);
            info.y0 = args.get<float>(1, 0.0f);
            info.x1 = args.get<float>(2, 0.0f);
            info.y1 = args.get<float>(3, 0.0f);
            info.r0 = 0;
            info.r1 = 0;
            gradients[id] = info;
            return choc::value::createInt32(id);
        });

        jsContext.registerFunction("_gradient_createRadial", [this](choc::javascript::ArgumentList args) {
            int id = nextGradientId++;
            GradientInfo info;
            info.isLinear = false;
            info.x0 = args.get<float>(0, 0.0f);
            info.y0 = args.get<float>(1, 0.0f);
            info.r0 = args.get<float>(2, 0.0f);
            info.x1 = args.get<float>(3, 0.0f);
            info.y1 = args.get<float>(4, 0.0f);
            info.r1 = args.get<float>(5, 0.0f);
            gradients[id] = info;
            return choc::value::createInt32(id);
        });

        jsContext.registerFunction("_gradient_addColorStop", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, -1);
            if (gradients.count(id)) {
                auto color = args.get<std::string>(2, "#000000");
                gradients[id].stops.push_back({
                    args.get<float>(1, 0.0f),
                    color
                });
            }
            return choc::value::Value();
        });

        jsContext.registerFunction("_gradient_destroy", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, -1);
            gradients.erase(id);
            return choc::value::Value();
        });
    }

    void registerShaderBindings()
    {
        // Compile shader from SkSL source
        // Returns shader ID on success, -1 on failure
        jsContext.registerFunction("_shader_compile", [this](choc::javascript::ArgumentList args) {
            auto skslSource = args.get<std::string>(0, "");
            auto shaderType = args.get<std::string>(1, "shader");

            Result<RuntimeShader> result;
            if (shaderType == "colorFilter") {
                result = RuntimeShader::MakeColorFilter(skslSource);
            } else if (shaderType == "blender") {
                result = RuntimeShader::MakeBlender(skslSource);
            } else {
                result = RuntimeShader::MakeShader(skslSource);
            }

            if (result.ok()) {
                int id = nextShaderId++;
                ShaderInfo info;
                info.shader = std::move(*result);
                shaders[id] = std::move(info);
                return choc::value::createInt32(id);
            } else {
                lastShaderError = result.error;
                return choc::value::createInt32(-1);
            }
        });

        // Load and compile shader from file
        jsContext.registerFunction("_shader_compileFromFile", [this](choc::javascript::ArgumentList args) {
            auto path = args.get<std::string>(0, "");
            auto shaderType = args.get<std::string>(1, "shader");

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
                int id = nextShaderId++;
                ShaderInfo info;
                info.shader = std::move(*result);
                shaders[id] = std::move(info);
                return choc::value::createInt32(id);
            } else {
                lastShaderError = result.error;
                return choc::value::createInt32(-1);
            }
        });

        // Load and compile shader from ResourceManager (supports res:// paths)
        jsContext.registerFunction("_shader_compileFromResource", [this](choc::javascript::ArgumentList args) {
            auto path = args.get<std::string>(0, "");
            auto shaderType = args.get<std::string>(1, "shader");

            if (!resourceManager) {
                lastShaderError = "No ResourceManager available";
                return choc::value::createInt32(-1);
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
                int id = nextShaderId++;
                ShaderInfo info;
                info.shader = std::move(*result);
                shaders[id] = std::move(info);
                return choc::value::createInt32(id);
            } else {
                lastShaderError = result.error;
                return choc::value::createInt32(-1);
            }
        });

        // Get last shader compilation error
        jsContext.registerFunction("_shader_getError", [this](choc::javascript::ArgumentList) {
            return choc::value::createString(lastShaderError);
        });

        // Get shader uniforms metadata
        jsContext.registerFunction("_shader_getUniforms", [this](choc::javascript::ArgumentList args) {
            int shaderId = args.get<int>(0, -1);
            if (shaders.count(shaderId)) {
                auto& shader = shaders[shaderId].shader;
                auto uniforms = shader.uniforms();

                return choc::value::createArray(static_cast<uint32_t>(uniforms.size()),
                    [&](uint32_t i) {
                        const auto& u = uniforms[i];
                        auto uniformObj = choc::value::createObject("Uniform");
                        uniformObj.setMember("name", u.name);
                        uniformObj.setMember("type", static_cast<int>(u.type));
                        uniformObj.setMember("count", u.count);
                        uniformObj.setMember("isColor", u.isColor);
                        return uniformObj;
                    });
            }
            return choc::value::createArray(std::vector<choc::value::Value>{});
        });

        // Set float uniform (1-4 components)
        jsContext.registerFunction("_shader_setUniformFloat", [this](choc::javascript::ArgumentList args) {
            int shaderId = args.get<int>(0, -1);
            auto name = args.get<std::string>(1, "");
            if (shaders.count(shaderId) && !name.empty()) {
                auto& uniforms = shaders[shaderId].uniforms;
                size_t numValues = args.size() - 2;
                if (numValues == 1) {
                    uniforms.set(name, args.get<float>(2, 0.0f));
                } else if (numValues == 2) {
                    uniforms.set(name, args.get<float>(2, 0.0f), args.get<float>(3, 0.0f));
                } else if (numValues == 3) {
                    uniforms.set(name, args.get<float>(2, 0.0f), args.get<float>(3, 0.0f),
                                args.get<float>(4, 0.0f));
                } else if (numValues >= 4) {
                    uniforms.set(name, args.get<float>(2, 0.0f), args.get<float>(3, 0.0f),
                                args.get<float>(4, 0.0f), args.get<float>(5, 0.0f));
                }
            }
            return choc::value::Value();
        });

        // Set int uniform (1-4 components)
        jsContext.registerFunction("_shader_setUniformInt", [this](choc::javascript::ArgumentList args) {
            int shaderId = args.get<int>(0, -1);
            auto name = args.get<std::string>(1, "");
            if (shaders.count(shaderId) && !name.empty()) {
                auto& uniforms = shaders[shaderId].uniforms;
                size_t numValues = args.size() - 2;
                if (numValues == 1) {
                    uniforms.set(name, args.get<int>(2, 0));
                } else if (numValues == 2) {
                    uniforms.setInt(name, args.get<int>(2, 0), args.get<int>(3, 0));
                } else if (numValues == 3) {
                    uniforms.setInt(name, args.get<int>(2, 0), args.get<int>(3, 0),
                                   args.get<int>(4, 0));
                } else if (numValues >= 4) {
                    uniforms.setInt(name, args.get<int>(2, 0), args.get<int>(3, 0),
                                   args.get<int>(4, 0), args.get<int>(5, 0));
                }
            }
            return choc::value::Value();
        });

        // Set color uniform (RGBA 0-1 range)
        jsContext.registerFunction("_shader_setUniformColor", [this](choc::javascript::ArgumentList args) {
            int shaderId = args.get<int>(0, -1);
            auto name = args.get<std::string>(1, "");
            if (shaders.count(shaderId) && !name.empty()) {
                auto& uniforms = shaders[shaderId].uniforms;
                uniforms.setColor(name,
                    args.get<float>(2, 0.0f),
                    args.get<float>(3, 0.0f),
                    args.get<float>(4, 0.0f),
                    args.get<float>(5, 1.0f));
            }
            return choc::value::Value();
        });

        // Clear all uniforms for a shader
        jsContext.registerFunction("_shader_clearUniforms", [this](choc::javascript::ArgumentList args) {
            int shaderId = args.get<int>(0, -1);
            if (shaders.count(shaderId)) {
                shaders[shaderId].uniforms.clear();
            }
            return choc::value::Value();
        });

        // Set child shader (for shaders with 'uniform shader' declarations)
        jsContext.registerFunction("_shader_setChildShader", [this](choc::javascript::ArgumentList args) {
            int shaderId = args.get<int>(0, -1);
            auto childName = args.get<std::string>(1, "");
            int childShaderId = args.get<int>(2, -1);

            if (!shaders.count(shaderId) || childName.empty()) {
                return choc::value::createBool(false);
            }

            // Look up the child shader in rawShaders (from camera/image)
            if (rawShaders.count(childShaderId)) {
                shaders[shaderId].childShaders[childName] = rawShaders[childShaderId];
                return choc::value::createBool(true);
            }

            return choc::value::createBool(false);
        });

        // Clear child shaders
        jsContext.registerFunction("_shader_clearChildShaders", [this](choc::javascript::ArgumentList args) {
            int shaderId = args.get<int>(0, -1);
            if (shaders.count(shaderId)) {
                shaders[shaderId].childShaders.clear();
            }
            return choc::value::Value();
        });

        // Destroy shader
        jsContext.registerFunction("_shader_destroy", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, -1);
            shaders.erase(id);
            return choc::value::Value();
        });

        // Check if shader is valid
        jsContext.registerFunction("_shader_isValid", [this](choc::javascript::ArgumentList args) {
            int shaderId = args.get<int>(0, -1);
            if (shaders.count(shaderId)) {
                return choc::value::createBool(shaders[shaderId].shader.isValid());
            }
            return choc::value::createBool(false);
        });

        // Get shader source
        jsContext.registerFunction("_shader_getSource", [this](choc::javascript::ArgumentList args) {
            int shaderId = args.get<int>(0, -1);
            if (shaders.count(shaderId)) {
                return choc::value::createString(shaders[shaderId].shader.source());
            }
            return choc::value::createString("");
        });

        // Draw shader to full canvas rect
        jsContext.registerFunction("_shader_draw", [this](choc::javascript::ArgumentList args) {
            int shaderId = args.get<int>(0, -1);
            float x = args.get<float>(1, 0.0f);
            float y = args.get<float>(2, 0.0f);
            float width = args.get<float>(3, -1.0f);
            float height = args.get<float>(4, -1.0f);

            if (currentCanvas && shaders.count(shaderId)) {
                auto& info = shaders[shaderId];
                if (info.shader.isValid()) {
                    // Use child shaders if any are set
                    sk_sp<SkShader> skShader;
                    if (!info.childShaders.empty()) {
                        skShader = info.shader.makeShader(info.uniforms, info.childShaders);
                    } else {
                        skShader = info.shader.makeShader(info.uniforms);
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
            }
            return choc::value::Value();
        });
    }

    void registerPopupMenuBindings()
    {
        // Create a new popup menu
        jsContext.registerFunction("_popupmenu_create", [this](choc::javascript::ArgumentList args) {
            int id = nextPopupMenuId++;
            auto title = args.get<std::string>(0, "");
            popupMenus[id] = std::make_unique<dialogs::PopupMenu>(title);
            return choc::value::createInt32(id);
        });

        // Destroy a popup menu
        jsContext.registerFunction("_popupmenu_destroy", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, -1);
            popupMenus.erase(id);
            return choc::value::Value();
        });

        // Add a regular item
        jsContext.registerFunction("_popupmenu_addItem", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, -1);
            if (popupMenus.count(id)) {
                auto text = args.get<std::string>(1, "");
                auto tag = args.get<int>(2, -1);
                auto flagsInt = args.get<int>(3, 0);
                auto flags = static_cast<dialogs::MenuItemFlags>(flagsInt);
                popupMenus[id]->addItem(text, flags, tag);
            }
            return choc::value::Value();
        });

        // Add a separator
        jsContext.registerFunction("_popupmenu_addSeparator", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, -1);
            if (popupMenus.count(id)) {
                popupMenus[id]->addSeparator();
            }
            return choc::value::Value();
        });

        // Add a title (section header)
        jsContext.registerFunction("_popupmenu_addTitle", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, -1);
            if (popupMenus.count(id)) {
                auto text = args.get<std::string>(1, "");
                popupMenus[id]->addTitle(text);
            }
            return choc::value::Value();
        });

        // Add a submenu
        jsContext.registerFunction("_popupmenu_addSubmenu", [this](choc::javascript::ArgumentList args) {
            auto menuId = args.get<int>(0, -1);
            auto submenuId = args.get<int>(1, -1);
            auto text = args.get<std::string>(2, "");
            auto tag = args.get<int>(3, -1);
            if (popupMenus.count(menuId) && popupMenus.count(submenuId)) {
                // Move the submenu into the parent menu
                popupMenus[menuId]->addSubmenu(text, std::move(popupMenus[submenuId]), tag);
                popupMenus.erase(submenuId);
            }
            return choc::value::Value();
        });

        // Show popup menu at position
        jsContext.registerFunction("_popupmenu_show", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, -1);
            auto x = args.get<float>(1, 0.0f);
            auto y = args.get<float>(2, 0.0f);

            if (!popupMenus.count(id) || !window) {
                auto result = choc::value::createObject("MenuSelection");
                result.setMember("index", -1);
                result.setMember("tag", -1);
                return result;
            }

            // Get native window handle from SDL window
            void* nativeHandle = getNativeWindowHandle(window->sdlWindow());
            dialogs::DialogContext dlg(nativeHandle);
            auto selection = dlg.showPopupMenu(*popupMenus[id], x, y);

            auto result = choc::value::createObject("MenuSelection");
            result.setMember("index", selection.index);
            result.setMember("tag", selection.tag);
            return result;
        });

        // Show popup menu anchored to a rectangle
        jsContext.registerFunction("_popupmenu_showAnchored", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, -1);
            auto anchorX = args.get<float>(1, 0.0f);
            auto anchorY = args.get<float>(2, 0.0f);
            auto anchorW = args.get<float>(3, 0.0f);
            auto anchorH = args.get<float>(4, 0.0f);
            auto preferBelow = args.get<bool>(5, true);

            if (!popupMenus.count(id) || !window) {
                auto result = choc::value::createObject("MenuSelection");
                result.setMember("index", -1);
                result.setMember("tag", -1);
                return result;
            }

            // Get native window handle from SDL window
            void* nativeHandle = getNativeWindowHandle(window->sdlWindow());
            dialogs::DialogContext dlg(nativeHandle);
            dialogs::Rect anchor(anchorX, anchorY, anchorW, anchorH);
            auto selection = dlg.showPopupMenuAnchored(*popupMenus[id], anchor, preferBelow);

            auto result = choc::value::createObject("MenuSelection");
            result.setMember("index", selection.index);
            result.setMember("tag", selection.tag);
            return result;
        });

        // Set checked state for an item by index
        jsContext.registerFunction("_popupmenu_setChecked", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, -1);
            auto index = args.get<int>(1, -1);
            auto checked = args.get<bool>(2, false);
            if (popupMenus.count(id)) {
                popupMenus[id]->setChecked(index, checked);
            }
            return choc::value::Value();
        });

        // Set disabled state for an item by index
        jsContext.registerFunction("_popupmenu_setDisabled", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, -1);
            auto index = args.get<int>(1, -1);
            auto disabled = args.get<bool>(2, false);
            if (popupMenus.count(id)) {
                popupMenus[id]->setDisabled(index, disabled);
            }
            return choc::value::Value();
        });

        // Set radio checked (check one, uncheck others)
        jsContext.registerFunction("_popupmenu_setRadioChecked", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, -1);
            auto index = args.get<int>(1, -1);
            if (popupMenus.count(id)) {
                popupMenus[id]->setRadioChecked(index);
            }
            return choc::value::Value();
        });

        // Get item count
        jsContext.registerFunction("_popupmenu_itemCount", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, -1);
            if (popupMenus.count(id)) {
                return choc::value::createInt32(static_cast<int>(popupMenus[id]->itemCount()));
            }
            return choc::value::createInt32(0);
        });

        // Clear all items
        jsContext.registerFunction("_popupmenu_clear", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, -1);
            if (popupMenus.count(id)) {
                popupMenus[id]->clear();
            }
            return choc::value::Value();
        });
    }

#ifdef MGFX_HAS_SVG
    void registerSVGBindings()
    {
        // Load SVG from string content
        jsContext.registerFunction("_svg_loadFromString", [this](choc::javascript::ArgumentList args) {
            auto svgContent = args.get<std::string>(0, "");
            if (svgContent.empty()) {
                return choc::value::createInt32(-1);
            }

            SVGDocument doc = SVGDocument::MakeFromString(svgContent);
            if (!doc) {
                return choc::value::createInt32(-1);
            }

            int id = nextSvgId++;
            svgDocuments.emplace(id, std::move(doc));
            return choc::value::createInt32(id);
        });

        // Load SVG from file path (relative to basePath)
        jsContext.registerFunction("_svg_loadFromFile", [this](choc::javascript::ArgumentList args) {
            auto path = args.get<std::string>(0, "");
            if (path.empty()) {
                return choc::value::createInt32(-1);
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
                return choc::value::createInt32(-1);
            }

            SVGDocument doc = SVGDocument::MakeFromString(*content);
            if (!doc) {
                return choc::value::createInt32(-1);
            }

            int id = nextSvgId++;
            svgDocuments.emplace(id, std::move(doc));
            return choc::value::createInt32(id);
        });

        // Get SVG intrinsic width
        jsContext.registerFunction("_svg_getWidth", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, -1);
            if (svgDocuments.count(id)) {
                return choc::value::createFloat64(svgDocuments.at(id).intrinsicWidth());
            }
            return choc::value::createFloat64(0);
        });

        // Get SVG intrinsic height
        jsContext.registerFunction("_svg_getHeight", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, -1);
            if (svgDocuments.count(id)) {
                return choc::value::createFloat64(svgDocuments.at(id).intrinsicHeight());
            }
            return choc::value::createFloat64(0);
        });

        // Set container size for responsive SVGs
        jsContext.registerFunction("_svg_setContainerSize", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, -1);
            if (svgDocuments.count(id)) {
                svgDocuments.at(id).setContainerSize(
                    args.get<float>(1, 0.0f),
                    args.get<float>(2, 0.0f));
            }
            return choc::value::Value();
        });

        // Destroy SVG document
        jsContext.registerFunction("_svg_destroy", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, -1);
            svgDocuments.erase(id);
            return choc::value::Value();
        });

        // Draw SVG on canvas (with optional size)
        jsContext.registerFunction("_canvas_drawSVG", [this](choc::javascript::ArgumentList args) {
            auto svgId = args.get<int>(0, -1);
            if (!currentCanvas || !svgDocuments.count(svgId)) {
                return choc::value::Value();
            }

            float dx = args.get<float>(1, 0.0f);
            float dy = args.get<float>(2, 0.0f);

            // Check if width and height are provided
            if (args.size() >= 5) {
                float dWidth = args.get<float>(3, 0.0f);
                float dHeight = args.get<float>(4, 0.0f);
                currentCanvas->drawSVG(svgDocuments.at(svgId), dx, dy, dWidth, dHeight);
            } else {
                currentCanvas->drawSVG(svgDocuments.at(svgId), dx, dy);
            }
            return choc::value::Value();
        });
    }
#endif

    void registerImageBindings()
    {
        // Create an image object and return its ID
        jsContext.registerFunction("_image_create", [this](choc::javascript::ArgumentList) {
            int id = nextImageId++;
            images[id] = ImageInfo();
            return choc::value::createInt32(id);
        });

        // Set image source (path) and trigger loading
        jsContext.registerFunction("_image_setSrc", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, -1);
            if (! images.count(id)) return choc::value::Value();

            auto path = args.get<std::string>(1, "");
            if (path.empty()) return choc::value::Value();

            auto& info = images[id];
            info.path = path;
            info.complete = false;
            info.image = nullptr;

            // Try to load the image
            if (resourceManager) {
                info.image = resourceManager->loadImage(path);
                if (info.image) {
                    info.width = info.image->width();
                    info.height = info.image->height();
                    info.complete = true;
                }
            }

            return choc::value::Value();
        });

        // Get image width
        jsContext.registerFunction("_image_getWidth", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, -1);
            if (images.count(id)) {
                return choc::value::createInt32(images[id].width);
            }
            return choc::value::createInt32(0);
        });

        // Get image height
        jsContext.registerFunction("_image_getHeight", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, -1);
            if (images.count(id)) {
                return choc::value::createInt32(images[id].height);
            }
            return choc::value::createInt32(0);
        });

        // Get image naturalWidth
        jsContext.registerFunction("_image_getNaturalWidth", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, -1);
            if (images.count(id)) {
                return choc::value::createInt32(images[id].width);
            }
            return choc::value::createInt32(0);
        });

        // Get image naturalHeight
        jsContext.registerFunction("_image_getNaturalHeight", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, -1);
            if (images.count(id)) {
                return choc::value::createInt32(images[id].height);
            }
            return choc::value::createInt32(0);
        });

        // Get image complete status
        jsContext.registerFunction("_image_isComplete", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, -1);
            if (images.count(id)) {
                return choc::value::createBool(images[id].complete);
            }
            return choc::value::createBool(false);
        });

        // Destroy image
        jsContext.registerFunction("_image_destroy", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, -1);
            images.erase(id);
            return choc::value::Value();
        });

        // Draw image - basic: drawImage(imgId, dx, dy)
        jsContext.registerFunction("_canvas_drawImage", [this](choc::javascript::ArgumentList args) {
            if (! currentCanvas) return choc::value::Value();

            auto imageId = args.get<int>(0, -1);
            if (! images.count(imageId) || ! images[imageId].image) {
                return choc::value::Value();
            }

            auto numArgs = args.size();
            auto* img = images[imageId].image.get();

            if (numArgs == 3) {
                // drawImage(img, dx, dy)
                auto dx = args.get<float>(1, 0.0f);
                auto dy = args.get<float>(2, 0.0f);
                currentCanvas->drawImage(img, dx, dy);
            } else if (numArgs == 5) {
                // drawImage(img, dx, dy, dWidth, dHeight)
                auto dx = args.get<float>(1, 0.0f);
                auto dy = args.get<float>(2, 0.0f);
                auto dw = args.get<float>(3, 0.0f);
                auto dh = args.get<float>(4, 0.0f);
                currentCanvas->drawImage(img, dx, dy, dw, dh);
            } else if (numArgs == 9) {
                // drawImage(img, sx, sy, sWidth, sHeight, dx, dy, dWidth, dHeight)
                auto sx = args.get<float>(1, 0.0f);
                auto sy = args.get<float>(2, 0.0f);
                auto sw = args.get<float>(3, 0.0f);
                auto sh = args.get<float>(4, 0.0f);
                auto dx = args.get<float>(5, 0.0f);
                auto dy = args.get<float>(6, 0.0f);
                auto dw = args.get<float>(7, 0.0f);
                auto dh = args.get<float>(8, 0.0f);
                currentCanvas->drawImage(img, sx, sy, sw, sh, dx, dy, dw, dh);
            }

            return choc::value::Value();
        });

        // Create pattern - returns pattern ID
        jsContext.registerFunction("_canvas_createPattern", [this](choc::javascript::ArgumentList args) {
            auto imageId = args.get<int>(0, -1);
            auto repeatStr = args.get<std::string>(1, "repeat");

            if (! images.count(imageId) || ! images[imageId].image) {
                return choc::value::createInt32(-1);
            }

            int id = nextPatternId++;
            PatternInfo patternInfo;
            patternInfo.imageId = imageId;
            patternInfo.repeat = repeatStr;
            patterns[id] = patternInfo;

            return choc::value::createInt32(id);
        });

        // Set fill style to pattern
        jsContext.registerFunction("_canvas_setFillStylePattern", [this](choc::javascript::ArgumentList args) {
            if (! currentCanvas) return choc::value::Value();

            auto patternId = args.get<int>(0, -1);
            if (! patterns.count(patternId)) return choc::value::Value();

            auto& patInfo = patterns[patternId];
            if (! images.count(patInfo.imageId) || ! images[patInfo.imageId].image) {
                return choc::value::Value();
            }

            PatternRepeat repeat = PatternRepeat::Repeat;
            if (patInfo.repeat == "repeat-x") repeat = PatternRepeat::RepeatX;
            else if (patInfo.repeat == "repeat-y") repeat = PatternRepeat::RepeatY;
            else if (patInfo.repeat == "no-repeat") repeat = PatternRepeat::NoRepeat;

            auto pattern = currentCanvas->createPattern(images[patInfo.imageId].image.get(), repeat);
            currentCanvas->setFillStyle(pattern);

            return choc::value::Value();
        });

        // Set stroke style to pattern
        jsContext.registerFunction("_canvas_setStrokeStylePattern", [this](choc::javascript::ArgumentList args) {
            if (! currentCanvas) return choc::value::Value();

            auto patternId = args.get<int>(0, -1);
            if (! patterns.count(patternId)) return choc::value::Value();

            auto& patInfo = patterns[patternId];
            if (! images.count(patInfo.imageId) || ! images[patInfo.imageId].image) {
                return choc::value::Value();
            }

            PatternRepeat repeat = PatternRepeat::Repeat;
            if (patInfo.repeat == "repeat-x") repeat = PatternRepeat::RepeatX;
            else if (patInfo.repeat == "repeat-y") repeat = PatternRepeat::RepeatY;
            else if (patInfo.repeat == "no-repeat") repeat = PatternRepeat::NoRepeat;

            auto pattern = currentCanvas->createPattern(images[patInfo.imageId].image.get(), repeat);
            currentCanvas->setStrokeStyle(pattern);

            return choc::value::Value();
        });

        // Destroy pattern
        jsContext.registerFunction("_pattern_destroy", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, -1);
            patterns.erase(id);
            return choc::value::Value();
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
        // === ParagraphBuilder ===

        // Create a new ParagraphBuilder with optional style config
        // Args: textAlign, textDirection, maxLines, ellipsis, lineHeightMultiplier
        jsContext.registerFunction("_paragraphBuilder_create", [this](choc::javascript::ArgumentList args) {
            ParagraphStyleConfig config;

            // Parse textAlign
            auto align = args.get<std::string>(0, "left");
            if (align == "left") config.textAlign = ParagraphAlign::Left;
            else if (align == "right") config.textAlign = ParagraphAlign::Right;
            else if (align == "center") config.textAlign = ParagraphAlign::Center;
            else if (align == "justify") config.textAlign = ParagraphAlign::Justify;
            else if (align == "start") config.textAlign = ParagraphAlign::Start;
            else if (align == "end") config.textAlign = ParagraphAlign::End;

            // Parse textDirection
            auto dir = args.get<std::string>(1, "ltr");
            config.textDirection = (dir == "rtl") ? TextDirection::RightToLeft : TextDirection::LeftToRight;

            // maxLines (0 or negative = unlimited)
            auto maxLines = args.get<int>(2, 0);
            config.maxLines = (maxLines > 0) ? static_cast<size_t>(maxLines) : SIZE_MAX;

            // ellipsis
            config.ellipsis = args.get<std::string>(3, "");

            // lineHeightMultiplier
            config.lineHeightMultiplier = args.get<float>(4, 1.0f);

            int id = nextParagraphBuilderId++;
            paragraphBuilders[id] = std::make_unique<ParagraphBuilder>(config);
            return choc::value::createInt32(id);
        });

        // Destroy a ParagraphBuilder
        jsContext.registerFunction("_paragraphBuilder_destroy", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, -1);
            paragraphBuilders.erase(id);
            return choc::value::Value();
        });

        // Push a text style onto the style stack
        // Args: id, fontFamily, fontSize, color, bold, italic, decoration, decorationColor,
        //       letterSpacing, wordSpacing, backgroundColor
        jsContext.registerFunction("_paragraphBuilder_pushStyle", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, -1);
            if (!paragraphBuilders.count(id))
                return choc::value::Value();

            TextStyleSpan style;
            style.fontFamily = args.get<std::string>(1, "sans-serif");
            style.fontSize = args.get<float>(2, 14.0f);
            style.color = parseColor(args.get<std::string>(3, "#FFFFFFFF"));
            style.bold = args.get<bool>(4, false);
            style.italic = args.get<bool>(5, false);

            // Parse decoration flags
            auto decStr = args.get<std::string>(6, "none");
            style.decoration = TextDecoration::None;
            if (decStr.find("underline") != std::string::npos)
                style.decoration = style.decoration | TextDecoration::Underline;
            if (decStr.find("overline") != std::string::npos)
                style.decoration = style.decoration | TextDecoration::Overline;
            if (decStr.find("line-through") != std::string::npos)
                style.decoration = style.decoration | TextDecoration::LineThrough;

            style.decorationColor = parseColor(args.get<std::string>(7, "#FFFFFFFF"));
            style.letterSpacing = args.get<float>(8, 0.0f);
            style.wordSpacing = args.get<float>(9, 0.0f);
            style.backgroundColor = parseColor(args.get<std::string>(10, "#00000000"), 0x00000000);

            paragraphBuilders[id]->pushStyle(style);
            return choc::value::Value();
        });

        // Pop the top style from the stack
        jsContext.registerFunction("_paragraphBuilder_pop", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, -1);
            if (paragraphBuilders.count(id)) {
                paragraphBuilders[id]->pop();
            }
            return choc::value::Value();
        });

        // Add text to the paragraph
        jsContext.registerFunction("_paragraphBuilder_addText", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, -1);
            if (paragraphBuilders.count(id)) {
                auto text = args.get<std::string>(1, "");
                paragraphBuilders[id]->addText(text);
            }
            return choc::value::Value();
        });

        // Build the paragraph (returns paragraph ID)
        jsContext.registerFunction("_paragraphBuilder_build", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, -1);
            if (!paragraphBuilders.count(id))
                return choc::value::createInt32(-1);

            auto paragraph = paragraphBuilders[id]->build();
            if (!paragraph)
                return choc::value::createInt32(-1);

            int paragraphId = nextParagraphId++;
            paragraphs[paragraphId] = std::move(paragraph);
            return choc::value::createInt32(paragraphId);
        });

        // Reset the builder for reuse
        jsContext.registerFunction("_paragraphBuilder_reset", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, -1);
            if (paragraphBuilders.count(id)) {
                paragraphBuilders[id]->reset();
            }
            return choc::value::Value();
        });

        // === Paragraph ===

        // Destroy a Paragraph
        jsContext.registerFunction("_paragraph_destroy", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, -1);
            paragraphs.erase(id);
            return choc::value::Value();
        });

        // Layout the paragraph for a given width
        jsContext.registerFunction("_paragraph_layout", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, -1);
            if (paragraphs.count(id)) {
                auto width = args.get<float>(1, 0.0f);
                paragraphs[id]->layout(width);
            }
            return choc::value::Value();
        });

        // Paint the paragraph at position (x, y)
        jsContext.registerFunction("_paragraph_paint", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, -1);
            if (paragraphs.count(id) && currentCanvas) {
                auto x = args.get<float>(1, 0.0f);
                auto y = args.get<float>(2, 0.0f);
                paragraphs[id]->paint(*currentCanvas, x, y);
            }
            return choc::value::Value();
        });

        // Get paragraph height (after layout)
        jsContext.registerFunction("_paragraph_getHeight", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, -1);
            if (paragraphs.count(id)) {
                return choc::value::createFloat64(paragraphs[id]->height());
            }
            return choc::value::createFloat64(0);
        });

        // Get paragraph width (after layout)
        jsContext.registerFunction("_paragraph_getWidth", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, -1);
            if (paragraphs.count(id)) {
                return choc::value::createFloat64(paragraphs[id]->width());
            }
            return choc::value::createFloat64(0);
        });

        // Get min intrinsic width
        jsContext.registerFunction("_paragraph_getMinIntrinsicWidth", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, -1);
            if (paragraphs.count(id)) {
                return choc::value::createFloat64(paragraphs[id]->minIntrinsicWidth());
            }
            return choc::value::createFloat64(0);
        });

        // Get max intrinsic width
        jsContext.registerFunction("_paragraph_getMaxIntrinsicWidth", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, -1);
            if (paragraphs.count(id)) {
                return choc::value::createFloat64(paragraphs[id]->maxIntrinsicWidth());
            }
            return choc::value::createFloat64(0);
        });

        // Get longest line width
        jsContext.registerFunction("_paragraph_getLongestLine", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, -1);
            if (paragraphs.count(id)) {
                return choc::value::createFloat64(paragraphs[id]->longestLine());
            }
            return choc::value::createFloat64(0);
        });

        // Get alphabetic baseline
        jsContext.registerFunction("_paragraph_getAlphabeticBaseline", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, -1);
            if (paragraphs.count(id)) {
                return choc::value::createFloat64(paragraphs[id]->alphabeticBaseline());
            }
            return choc::value::createFloat64(0);
        });

        // Get line count
        jsContext.registerFunction("_paragraph_getLineCount", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, -1);
            if (paragraphs.count(id)) {
                return choc::value::createInt32(static_cast<int>(paragraphs[id]->lineCount()));
            }
            return choc::value::createInt32(0);
        });

        // Get line metrics (returns array of objects)
        jsContext.registerFunction("_paragraph_getLineMetrics", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, -1);
            if (!paragraphs.count(id)) {
                return choc::value::createEmptyArray();
            }

            auto metrics = paragraphs[id]->getLineMetrics();
            auto result = choc::value::createEmptyArray();

            for (const auto& m : metrics) {
                auto lineObj = choc::value::createObject("LineMetrics");
                lineObj.setMember("ascent", m.ascent);
                lineObj.setMember("descent", m.descent);
                lineObj.setMember("height", m.height);
                lineObj.setMember("width", m.width);
                lineObj.setMember("left", m.left);
                lineObj.setMember("startIndex", static_cast<int>(m.startIndex));
                lineObj.setMember("endIndex", static_cast<int>(m.endIndex));
                result.addArrayElement(lineObj);
            }
            return result;
        });

        // Hit test - get character index at coordinate
        jsContext.registerFunction("_paragraph_getGlyphPositionAtCoordinate", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, -1);
            if (paragraphs.count(id)) {
                auto x = args.get<float>(1, 0.0f);
                auto y = args.get<float>(2, 0.0f);
                return choc::value::createInt32(static_cast<int>(paragraphs[id]->getGlyphPositionAtCoordinate(x, y)));
            }
            return choc::value::createInt32(0);
        });

        // Register a custom font file for use with ParagraphBuilder
        // Args: path (relative to script), familyName
        // Returns: true on success, false on failure
        jsContext.registerFunction("_font_register", [this](choc::javascript::ArgumentList args) {
            auto path = args.get<std::string>(0, "");
            auto familyName = args.get<std::string>(1, "");

            if (path.empty() || familyName.empty()) {
                return choc::value::createBool(false);
            }

            if (!resourceManager) {
                mgfx::log::warn("[JS] Font registration failed: no ResourceManager available");
                return choc::value::createBool(false);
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

            return choc::value::createBool(success);
        });
    }
#endif // MGFX_HAS_SKPARAGRAPH

#ifdef MGFX_HAS_CLAY
    void registerClayBindings()
    {
        // Initialize Clay
        jsContext.registerFunction("_clay_init", [this](choc::javascript::ArgumentList args) {
            float width = args.get<float>(0, 800.0f);
            float height = args.get<float>(1, 600.0f);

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
            return choc::value::Value();
        });

        jsContext.registerFunction("_clay_setDimensions", [this](choc::javascript::ArgumentList args) {
            if (clayContext) clayContext->setDimensions(args.get<float>(0, 800.0f), args.get<float>(1, 600.0f));
            return choc::value::Value();
        });

        jsContext.registerFunction("_clay_setPointerState", [this](choc::javascript::ArgumentList args) {
            if (clayContext) clayContext->setPointerState(args.get<float>(0, 0.0f), args.get<float>(1, 0.0f), args.get<bool>(2, false));
            return choc::value::Value();
        });

        jsContext.registerFunction("_clay_beginLayout", [this](choc::javascript::ArgumentList) {
            if (clayContext) clayContext->beginLayout();
            return choc::value::Value();
        });

        jsContext.registerFunction("_clay_endLayoutAndRender", [this](choc::javascript::ArgumentList) {
            if (clayContext && clayRenderer && currentCanvas) {
                clayContext->endLayout();
                clayContext->render(*currentCanvas, *clayRenderer);
            }
            return choc::value::Value();
        });

        jsContext.registerFunction("_clay_openElement", [this](choc::javascript::ArgumentList args) {
            if (!clayContext) return choc::value::createInt32(0);

            auto id = args.get<std::string>(0, "element");
            int index = args.get<int>(1, 0);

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
            return choc::value::createInt32(static_cast<int32_t>(elemId));
        });

        jsContext.registerFunction("_clay_closeElement", [this](choc::javascript::ArgumentList) {
            if (clayContext) clayContext->closeElement();
            return choc::value::Value();
        });

        jsContext.registerFunction("_clay_text", [this](choc::javascript::ArgumentList args) {
            if (!clayContext) return choc::value::Value();

            auto text = args.get<std::string>(0, "");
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
            return choc::value::Value();
        });

        jsContext.registerFunction("_clay_isHovered", [this](choc::javascript::ArgumentList) {
            return choc::value::createBool(clayContext ? clayContext->isHovered() : false);
        });

        jsContext.registerFunction("_clay_setDebugEnabled", [this](choc::javascript::ArgumentList args) {
            if (clayContext) clayContext->setDebugEnabled(args.get<bool>(0, false));
            return choc::value::Value();
        });
    }
#endif // MGFX_HAS_CLAY

#ifdef MGFX_HAS_CAMERA
    void registerCameraBindings()
    {
        // Enumerate available cameras
        jsContext.registerFunction("_camera_enumerate", [](choc::javascript::ArgumentList) {
            auto cameras = Camera::enumerate();
            auto result = choc::value::createEmptyArray();
            for (const auto& cam : cameras) {
                auto camObj = choc::value::createObject("camera");
                camObj.setMember("id", static_cast<int64_t>(cam.id));
                camObj.setMember("name", cam.name);
                result.addArrayElement(camObj);
            }
            return result;
        });

        // Create a camera object and return its ID
        jsContext.registerFunction("_camera_create", [this](choc::javascript::ArgumentList) {
            int id = nextCameraId++;
            cameras[id] = CameraInfo();
            cameras[id].camera = std::make_unique<Camera>();
            return choc::value::createInt32(id);
        });

        // Open camera by device ID
        jsContext.registerFunction("_camera_open", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, -1);
            auto deviceId = args.get<int64_t>(1, 0);
            if (!cameras.count(id) || !cameras[id].camera) {
                return choc::value::createBool(false);
            }
            return choc::value::createBool(cameras[id].camera->open(static_cast<SDL_CameraID>(deviceId)));
        });

        // Close camera
        jsContext.registerFunction("_camera_close", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, -1);
            if (cameras.count(id) && cameras[id].camera) {
                cameras[id].camera->close();
                cameras[id].currentFrame = nullptr;
                cameras[id].width = 0;
                cameras[id].height = 0;
            }
            return choc::value::Value();
        });

        // Destroy camera
        jsContext.registerFunction("_camera_destroy", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, -1);
            cameras.erase(id);
            return choc::value::Value();
        });

        // Check if camera permission is approved
        jsContext.registerFunction("_camera_isApproved", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, -1);
            if (!cameras.count(id) || !cameras[id].camera) {
                return choc::value::createBool(false);
            }
            return choc::value::createBool(
                cameras[id].camera->permissionState() == Camera::PermissionState::Approved
            );
        });

        // Get camera permission state
        jsContext.registerFunction("_camera_permissionState", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, -1);
            if (!cameras.count(id) || !cameras[id].camera) {
                return choc::value::createString("denied");
            }
            switch (cameras[id].camera->permissionState()) {
                case Camera::PermissionState::Pending: return choc::value::createString("pending");
                case Camera::PermissionState::Approved: return choc::value::createString("approved");
                case Camera::PermissionState::Denied:
                default: return choc::value::createString("denied");
            }
        });

        // Get camera width
        jsContext.registerFunction("_camera_getWidth", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, -1);
            if (cameras.count(id)) {
                return choc::value::createInt32(cameras[id].width);
            }
            return choc::value::createInt32(0);
        });

        // Get camera height
        jsContext.registerFunction("_camera_getHeight", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, -1);
            if (cameras.count(id)) {
                return choc::value::createInt32(cameras[id].height);
            }
            return choc::value::createInt32(0);
        });

        // Update camera frame - acquires frame and converts to SkImage
        // Returns true if we have valid frame data to draw (even if not new)
        jsContext.registerFunction("_camera_updateFrame", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, -1);
            if (!cameras.count(id) || !cameras[id].camera) {
                return choc::value::createBool(false);
            }

            auto& info = cameras[id];

            // Check permission
            if (info.camera->permissionState() != Camera::PermissionState::Approved) {
                return choc::value::createBool(false);
            }

            // Get device and queue from window
            WGPUDevice device = window->device();
            WGPUQueue queue = window->queue();
            if (!device || !queue) {
                return choc::value::createBool(false);
            }

            // Try to update WebGPU texture from camera (may fail if no new frame)
            info.camera->updateTexture(device, queue);

            // Check if we have a valid texture (from this or previous frame)
            WGPUTexture tex = info.camera->texture();
            if (!tex) {
                return choc::value::createBool(false);
            }

            // Always re-wrap the texture as SkImage each frame
            // (Graphite may invalidate the wrapper between frames)
            auto* recorder = window->graphiteRecorder();
            if (!recorder) {
                return choc::value::createBool(false);
            }

            auto backendTex = skgpu::graphite::BackendTextures::MakeDawn(tex);
            if (!backendTex.isValid()) {
                return choc::value::createBool(false);
            }

            info.currentFrame = SkImages::WrapTexture(
                recorder->recorder(),
                backendTex,
                kBGRA_8888_SkColorType,
                kPremul_SkAlphaType,
                SkColorSpace::MakeSRGB()
            );

            info.width = info.camera->width();
            info.height = info.camera->height();

            return choc::value::createBool(info.currentFrame != nullptr);
        });

        // Draw camera frame - draws to current canvas
        jsContext.registerFunction("_camera_drawImage", [this](choc::javascript::ArgumentList args) {
            if (!currentCanvas) return choc::value::Value();

            auto cameraId = args.get<int>(0, -1);
            if (!cameras.count(cameraId) || !cameras[cameraId].currentFrame) {
                return choc::value::Value();
            }

            auto* img = cameras[cameraId].currentFrame.get();
            auto numArgs = args.size();

            if (numArgs == 3) {
                // drawImage(camera, dx, dy)
                auto dx = args.get<float>(1, 0.0f);
                auto dy = args.get<float>(2, 0.0f);
                currentCanvas->drawImage(img, dx, dy);
            } else if (numArgs == 5) {
                // drawImage(camera, dx, dy, dWidth, dHeight)
                auto dx = args.get<float>(1, 0.0f);
                auto dy = args.get<float>(2, 0.0f);
                auto dw = args.get<float>(3, 0.0f);
                auto dh = args.get<float>(4, 0.0f);
                currentCanvas->drawImage(img, dx, dy, dw, dh);
            } else if (numArgs == 9) {
                // drawImage(camera, sx, sy, sWidth, sHeight, dx, dy, dWidth, dHeight)
                auto sx = args.get<float>(1, 0.0f);
                auto sy = args.get<float>(2, 0.0f);
                auto sw = args.get<float>(3, 0.0f);
                auto sh = args.get<float>(4, 0.0f);
                auto dx = args.get<float>(5, 0.0f);
                auto dy = args.get<float>(6, 0.0f);
                auto dw = args.get<float>(7, 0.0f);
                auto dh = args.get<float>(8, 0.0f);
                currentCanvas->drawImage(img, sx, sy, sw, sh, dx, dy, dw, dh);
            }

            return choc::value::Value();
        });

        // Get camera frame as shader for use with RuntimeShader
        // The shader is scaled so that 0-1 normalized coordinates map to the full image
        jsContext.registerFunction("_camera_makeShader", [this](choc::javascript::ArgumentList args) {
            auto cameraId = args.get<int>(0, -1);
            if (!cameras.count(cameraId) || !cameras[cameraId].currentFrame) {
                return choc::value::createInt64(-1);
            }

            auto& info = cameras[cameraId];

            // Create shader from the camera image (samples at pixel coordinates)
            auto imgShader = info.currentFrame->makeShader(
                SkTileMode::kClamp,
                SkTileMode::kClamp,
                SkSamplingOptions(SkFilterMode::kLinear)
            );

            if (!imgShader) {
                return choc::value::createInt64(-1);
            }

            // Store in rawShaders map for use as child shader
            int shaderId = nextRawShaderId++;
            rawShaders[shaderId] = imgShader;

            return choc::value::createInt64(shaderId);
        });
    }
#endif // MGFX_HAS_CAMERA

#ifdef MGFX_HAS_SFX
    void registerSfxBindings()
    {
        // Initialize the sound effects engine lazily
        jsContext.registerFunction("_sfx_init", [this](choc::javascript::ArgumentList) {
            if (!sfxEngine) {
                sfxEngine = std::make_unique<SfxEngine>();
            }
            return choc::value::createBool(sfxEngine && sfxEngine->isValid());
        });

        // Load a WAV file and return its ID
        // Supports res:// paths (via ResourceManager) and filesystem paths
        jsContext.registerFunction("_sfx_load", [this](choc::javascript::ArgumentList args) {
            auto path = args.get<std::string>(0, "");
            if (path.empty()) return choc::value::createInt32(-1);

            // Ensure engine is initialized
            if (!sfxEngine) {
                sfxEngine = std::make_unique<SfxEngine>();
            }
            if (!sfxEngine->isValid()) return choc::value::createInt32(-1);

            std::unique_ptr<SoundEffect> sfx;

            // Check for res:// prefix - use ResourceManager
            if (path.substr(0, 6) == "res://" && resourceManager) {
                sfx = sfxEngine->loadWAV(*resourceManager, path);
            } else {
                // Resolve path relative to script base path
                std::filesystem::path fullPath = path;
                if (!fullPath.is_absolute()) {
                    fullPath = basePath_ / path;
                }
                sfx = sfxEngine->loadWAV(fullPath.string());
            }

            if (!sfx || !sfx->isValid()) {
                return choc::value::createInt32(-1);
            }

            int id = nextSoundId++;
            sounds[id] = std::move(sfx);
            return choc::value::createInt32(id);
        });

        // Play a sound by ID
        jsContext.registerFunction("_sfx_play", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, -1);
            auto volume = args.get<double>(1, 1.0);
            if (sfxEngine && sounds.count(id)) {
                sfxEngine->play(sounds[id].get(), static_cast<float>(volume));
            }
            return choc::value::Value();
        });

        // Check if a sound is valid
        jsContext.registerFunction("_sfx_isValid", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, -1);
            if (sounds.count(id) && sounds[id]) {
                return choc::value::createBool(sounds[id]->isValid());
            }
            return choc::value::createBool(false);
        });

        // Get sound duration
        jsContext.registerFunction("_sfx_duration", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, -1);
            if (sounds.count(id) && sounds[id]) {
                return choc::value::createFloat64(sounds[id]->duration());
            }
            return choc::value::createFloat64(0);
        });

        // Set master volume
        jsContext.registerFunction("_sfx_setMasterVolume", [this](choc::javascript::ArgumentList args) {
            auto volume = args.get<double>(0, 1.0);
            if (sfxEngine) {
                sfxEngine->setMasterVolume(static_cast<float>(volume));
            }
            return choc::value::Value();
        });

        // Get master volume
        jsContext.registerFunction("_sfx_getMasterVolume", [this](choc::javascript::ArgumentList) {
            if (sfxEngine) {
                return choc::value::createFloat64(sfxEngine->masterVolume());
            }
            return choc::value::createFloat64(1.0);
        });

        // Stop all sounds
        jsContext.registerFunction("_sfx_stopAll", [this](choc::javascript::ArgumentList) {
            if (sfxEngine) {
                sfxEngine->stopAll();
            }
            return choc::value::Value();
        });

        // Unload a sound
        jsContext.registerFunction("_sfx_unload", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, -1);
            sounds.erase(id);
            return choc::value::Value();
        });

        // Get last error
        jsContext.registerFunction("_sfx_lastError", [this](choc::javascript::ArgumentList) {
            if (sfxEngine) {
                return choc::value::createString(sfxEngine->lastError());
            }
            return choc::value::createString("Not initialized");
        });
    }
#endif // MGFX_HAS_SFX

#ifdef MGFX_HAS_GRAPHITE
    void registerPostProcessBindings()
    {
        // Initialize/get post-processing pipeline
        // This creates the pipeline lazily on first use
        jsContext.registerFunction("_postprocess_init", [this](choc::javascript::ArgumentList) {
            if (!window) return choc::value::createBool(false);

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
            return choc::value::createBool(postProcessPipeline != nullptr);
        });

        // Check if post-processing is available
        jsContext.registerFunction("_postprocess_isAvailable", [this](choc::javascript::ArgumentList) {
            return choc::value::createBool(postProcessPipeline != nullptr);
        });

        // Enable/disable the entire pipeline
        jsContext.registerFunction("_postprocess_setEnabled", [this](choc::javascript::ArgumentList args) {
            auto enabled = args.get<bool>(0, true);
            if (postProcessPipeline) {
                postProcessPipeline->setEnabled(enabled);
            }
            return choc::value::Value();
        });

        // Get enabled state
        jsContext.registerFunction("_postprocess_isEnabled", [this](choc::javascript::ArgumentList) {
            if (postProcessPipeline) {
                return choc::value::createBool(postProcessPipeline->isEnabled());
            }
            return choc::value::createBool(false);
        });

        // Add effect by name with optional parameters
        jsContext.registerFunction("_postprocess_addEffect", [this](choc::javascript::ArgumentList args) {
            auto name = args.get<std::string>(0, "");
            if (name.empty()) return choc::value::createBool(false);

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

            if (!postProcessPipeline) return choc::value::createBool(false);

            // Check if effect already exists
            if (postProcessPipeline->getEffect(name)) {
                return choc::value::createBool(true); // Already exists
            }

            auto effect = createEffect(name);
            if (!effect) return choc::value::createBool(false);

            // Apply initial parameters if provided
            if (args.size() > 1 && args[1]) {
                auto& params = *args[1];
                // Iterate through the object members
                for (uint32_t i = 0; i < params.size(); i++) {
                    auto memberName = params.getObjectMemberAt(i).name;
                    auto value = params[memberName];
                    if (value.isFloat() || value.isInt()) {
                        effect->setFloat(memberName, static_cast<float>(value.getWithDefault(0.0)));
                    } else if (value.isBool()) {
                        effect->setFloat(memberName, value.getWithDefault(false) ? 1.0f : 0.0f);
                    }
                }
            }

            postProcessPipeline->addEffect(std::move(effect));
            return choc::value::createBool(true);
        });

        // Remove effect by name
        jsContext.registerFunction("_postprocess_removeEffect", [this](choc::javascript::ArgumentList args) {
            auto name = args.get<std::string>(0, "");
            if (!name.empty() && postProcessPipeline) {
                postProcessPipeline->removeEffect(name);
            }
            return choc::value::Value();
        });

        // Clear all effects
        jsContext.registerFunction("_postprocess_clearEffects", [this](choc::javascript::ArgumentList) {
            if (postProcessPipeline) {
                postProcessPipeline->clearEffects();
            }
            return choc::value::Value();
        });

        // Set effect parameter (float)
        jsContext.registerFunction("_postprocess_setEffectParam", [this](choc::javascript::ArgumentList args) {
            auto effectName = args.get<std::string>(0, "");
            auto paramName = args.get<std::string>(1, "");
            auto value = args.get<double>(2, 0.0);

            if (!effectName.empty() && !paramName.empty() && postProcessPipeline) {
                auto* effect = postProcessPipeline->getEffect(effectName);
                if (effect) {
                    effect->setFloat(paramName, static_cast<float>(value));
                }
            }
            return choc::value::Value();
        });

        // Enable/disable specific effect
        jsContext.registerFunction("_postprocess_setEffectEnabled", [this](choc::javascript::ArgumentList args) {
            auto effectName = args.get<std::string>(0, "");
            auto enabled = args.get<bool>(1, true);

            if (!effectName.empty() && postProcessPipeline) {
                auto* effect = postProcessPipeline->getEffect(effectName);
                if (effect) {
                    effect->setEnabled(enabled);
                }
            }
            return choc::value::Value();
        });

        // Check if effect is enabled
        jsContext.registerFunction("_postprocess_isEffectEnabled", [this](choc::javascript::ArgumentList args) {
            auto effectName = args.get<std::string>(0, "");

            if (!effectName.empty() && postProcessPipeline) {
                auto* effect = postProcessPipeline->getEffect(effectName);
                if (effect) {
                    return choc::value::createBool(effect->isEnabled());
                }
            }
            return choc::value::createBool(false);
        });

        // Set animation time (for animated effects like CRT flicker, film grain)
        jsContext.registerFunction("_postprocess_setTime", [this](choc::javascript::ArgumentList args) {
            auto time = args.get<double>(0, 0.0);
            if (window) {
                window->setPostProcessTime(static_cast<float>(time));
            }
            return choc::value::Value();
        });

        // Get list of available effect names
        jsContext.registerFunction("_postprocess_getAvailableEffects", [](choc::javascript::ArgumentList) {
            auto result = choc::value::createEmptyArray();
            result.addArrayElement(choc::value::createString("vignette"));
            result.addArrayElement(choc::value::createString("pixelate"));
            result.addArrayElement(choc::value::createString("chromatic"));
            result.addArrayElement(choc::value::createString("colorgrade"));
            result.addArrayElement(choc::value::createString("crt"));
            result.addArrayElement(choc::value::createString("filmgrain"));
            result.addArrayElement(choc::value::createString("bloom"));
            return result;
        });

        // Get list of active effects
        jsContext.registerFunction("_postprocess_getActiveEffects", [this](choc::javascript::ArgumentList) {
            auto result = choc::value::createEmptyArray();
            if (postProcessPipeline) {
                for (const auto& effect : postProcessPipeline->effects()) {
                    result.addArrayElement(choc::value::createString(effect->name()));
                }
            }
            return result;
        });

        // Set the effective resolution for effects (for when canvas is smaller than window)
        jsContext.registerFunction("_postprocess_setResolution", [this](choc::javascript::ArgumentList args) {
            auto width = args.get<int>(0, 0);
            auto height = args.get<int>(1, 0);
            if (postProcessPipeline && width > 0 && height > 0) {
                postProcessPipeline->setEffectResolution(width, height);
            }
            return choc::value::Value();
        });
    }

    // Overlay canvas bindings - mirrors Canvas2D API but renders after post-processing
    void registerOverlayCanvasBindings()
    {
        // State
        jsContext.registerFunction("_overlay_save", [this](choc::javascript::ArgumentList) {
            if (overlayCanvas) overlayCanvas->save();
            return choc::value::Value();
        });

        jsContext.registerFunction("_overlay_restore", [this](choc::javascript::ArgumentList) {
            if (overlayCanvas) overlayCanvas->restore();
            return choc::value::Value();
        });

        // Transform
        jsContext.registerFunction("_overlay_scale", [this](choc::javascript::ArgumentList args) {
            if (overlayCanvas) {
                overlayCanvas->scale(args.get<float>(0, 1.0f), args.get<float>(1, 1.0f));
            }
            return choc::value::Value();
        });

        jsContext.registerFunction("_overlay_rotate", [this](choc::javascript::ArgumentList args) {
            if (overlayCanvas) {
                overlayCanvas->rotate(args.get<float>(0, 0.0f));
            }
            return choc::value::Value();
        });

        jsContext.registerFunction("_overlay_translate", [this](choc::javascript::ArgumentList args) {
            if (overlayCanvas) {
                overlayCanvas->translate(args.get<float>(0, 0.0f), args.get<float>(1, 0.0f));
            }
            return choc::value::Value();
        });

        jsContext.registerFunction("_overlay_resetTransform", [this](choc::javascript::ArgumentList) {
            if (overlayCanvas) overlayCanvas->resetTransform();
            return choc::value::Value();
        });

        // Drawing rectangles
        jsContext.registerFunction("_overlay_clearRect", [this](choc::javascript::ArgumentList args) {
            if (overlayCanvas) {
                overlayCanvas->clearRect(
                    args.get<float>(0, 0.0f), args.get<float>(1, 0.0f),
                    args.get<float>(2, 0.0f), args.get<float>(3, 0.0f));
            }
            return choc::value::Value();
        });

        jsContext.registerFunction("_overlay_fillRect", [this](choc::javascript::ArgumentList args) {
            if (overlayCanvas) {
                overlayCanvas->fillRect(
                    args.get<float>(0, 0.0f), args.get<float>(1, 0.0f),
                    args.get<float>(2, 0.0f), args.get<float>(3, 0.0f));
            }
            return choc::value::Value();
        });

        jsContext.registerFunction("_overlay_strokeRect", [this](choc::javascript::ArgumentList args) {
            if (overlayCanvas) {
                overlayCanvas->strokeRect(
                    args.get<float>(0, 0.0f), args.get<float>(1, 0.0f),
                    args.get<float>(2, 0.0f), args.get<float>(3, 0.0f));
            }
            return choc::value::Value();
        });

        // Path operations
        jsContext.registerFunction("_overlay_beginPath", [this](choc::javascript::ArgumentList) {
            if (overlayCanvas) overlayCanvas->beginPath();
            return choc::value::Value();
        });

        jsContext.registerFunction("_overlay_closePath", [this](choc::javascript::ArgumentList) {
            if (overlayCanvas) overlayCanvas->closePath();
            return choc::value::Value();
        });

        jsContext.registerFunction("_overlay_moveTo", [this](choc::javascript::ArgumentList args) {
            if (overlayCanvas) {
                overlayCanvas->moveTo(args.get<float>(0, 0.0f), args.get<float>(1, 0.0f));
            }
            return choc::value::Value();
        });

        jsContext.registerFunction("_overlay_lineTo", [this](choc::javascript::ArgumentList args) {
            if (overlayCanvas) {
                overlayCanvas->lineTo(args.get<float>(0, 0.0f), args.get<float>(1, 0.0f));
            }
            return choc::value::Value();
        });

        jsContext.registerFunction("_overlay_arc", [this](choc::javascript::ArgumentList args) {
            if (overlayCanvas) {
                overlayCanvas->arc(
                    args.get<float>(0, 0.0f), args.get<float>(1, 0.0f),
                    args.get<float>(2, 0.0f),
                    args.get<float>(3, 0.0f), args.get<float>(4, 0.0f),
                    args.get<bool>(5, false));
            }
            return choc::value::Value();
        });

        jsContext.registerFunction("_overlay_rect", [this](choc::javascript::ArgumentList args) {
            if (overlayCanvas) {
                overlayCanvas->rect(
                    args.get<float>(0, 0.0f), args.get<float>(1, 0.0f),
                    args.get<float>(2, 0.0f), args.get<float>(3, 0.0f));
            }
            return choc::value::Value();
        });

        jsContext.registerFunction("_overlay_roundRect", [this](choc::javascript::ArgumentList args) {
            if (overlayCanvas) {
                overlayCanvas->roundRect(
                    args.get<float>(0, 0.0f), args.get<float>(1, 0.0f),
                    args.get<float>(2, 0.0f), args.get<float>(3, 0.0f),
                    args.get<float>(4, 0.0f));
            }
            return choc::value::Value();
        });

        // Fill and stroke
        jsContext.registerFunction("_overlay_fill", [this](choc::javascript::ArgumentList) {
            if (overlayCanvas) overlayCanvas->fill();
            return choc::value::Value();
        });

        jsContext.registerFunction("_overlay_stroke", [this](choc::javascript::ArgumentList) {
            if (overlayCanvas) overlayCanvas->stroke();
            return choc::value::Value();
        });

        // Text
        jsContext.registerFunction("_overlay_fillText", [this](choc::javascript::ArgumentList args) {
            if (overlayCanvas) {
                auto text = args.get<std::string>(0, "");
                overlayCanvas->fillText(
                    text.c_str(),
                    args.get<float>(1, 0.0f), args.get<float>(2, 0.0f));
            }
            return choc::value::Value();
        });

        jsContext.registerFunction("_overlay_strokeText", [this](choc::javascript::ArgumentList args) {
            if (overlayCanvas) {
                auto text = args.get<std::string>(0, "");
                overlayCanvas->strokeText(
                    text.c_str(),
                    args.get<float>(1, 0.0f), args.get<float>(2, 0.0f));
            }
            return choc::value::Value();
        });

        jsContext.registerFunction("_overlay_measureText", [this](choc::javascript::ArgumentList args) {
            if (overlayCanvas) {
                auto text = args.get<std::string>(0, "");
                auto metrics = overlayCanvas->measureText(text.c_str());
                auto result = choc::value::createObject("TextMetrics");
                result.setMember("width", metrics.width);
                return result;
            }
            return choc::value::Value();
        });

        // Style setters
        jsContext.registerFunction("_overlay_setFillStyle", [this](choc::javascript::ArgumentList args) {
            if (overlayCanvas) {
                auto color = args.get<std::string>(0, "#000000");
                overlayCanvas->setFillStyle(color.c_str());
            }
            return choc::value::Value();
        });

        jsContext.registerFunction("_overlay_setStrokeStyle", [this](choc::javascript::ArgumentList args) {
            if (overlayCanvas) {
                auto color = args.get<std::string>(0, "#000000");
                overlayCanvas->setStrokeStyle(color.c_str());
            }
            return choc::value::Value();
        });

        jsContext.registerFunction("_overlay_setLineWidth", [this](choc::javascript::ArgumentList args) {
            if (overlayCanvas) {
                overlayCanvas->setLineWidth(args.get<float>(0, 1.0f));
            }
            return choc::value::Value();
        });

        jsContext.registerFunction("_overlay_setLineCap", [this](choc::javascript::ArgumentList args) {
            if (overlayCanvas) {
                auto cap = args.get<std::string>(0, "butt");
                LineCap lineCap = LineCap::Butt;
                if (cap == "round") lineCap = LineCap::Round;
                else if (cap == "square") lineCap = LineCap::Square;
                overlayCanvas->setLineCap(lineCap);
            }
            return choc::value::Value();
        });

        jsContext.registerFunction("_overlay_setLineJoin", [this](choc::javascript::ArgumentList args) {
            if (overlayCanvas) {
                auto join = args.get<std::string>(0, "miter");
                LineJoin lineJoin = LineJoin::Miter;
                if (join == "round") lineJoin = LineJoin::Round;
                else if (join == "bevel") lineJoin = LineJoin::Bevel;
                overlayCanvas->setLineJoin(lineJoin);
            }
            return choc::value::Value();
        });

        jsContext.registerFunction("_overlay_setFont", [this](choc::javascript::ArgumentList args) {
            if (overlayCanvas) {
                auto font = args.get<std::string>(0, "10px sans-serif");
                overlayCanvas->setFont(font.c_str());
            }
            return choc::value::Value();
        });

        jsContext.registerFunction("_overlay_setTextAlign", [this](choc::javascript::ArgumentList args) {
            if (overlayCanvas) {
                auto align = args.get<std::string>(0, "start");
                TextAlign textAlign = TextAlign::Start;
                if (align == "left") textAlign = TextAlign::Left;
                else if (align == "right") textAlign = TextAlign::Right;
                else if (align == "center") textAlign = TextAlign::Center;
                else if (align == "end") textAlign = TextAlign::End;
                overlayCanvas->setTextAlign(textAlign);
            }
            return choc::value::Value();
        });

        jsContext.registerFunction("_overlay_setTextBaseline", [this](choc::javascript::ArgumentList args) {
            if (overlayCanvas) {
                auto baseline = args.get<std::string>(0, "alphabetic");
                TextBaseline textBaseline = TextBaseline::Alphabetic;
                if (baseline == "top") textBaseline = TextBaseline::Top;
                else if (baseline == "hanging") textBaseline = TextBaseline::Hanging;
                else if (baseline == "middle") textBaseline = TextBaseline::Middle;
                else if (baseline == "ideographic") textBaseline = TextBaseline::Ideographic;
                else if (baseline == "bottom") textBaseline = TextBaseline::Bottom;
                overlayCanvas->setTextBaseline(textBaseline);
            }
            return choc::value::Value();
        });

        jsContext.registerFunction("_overlay_setGlobalAlpha", [this](choc::javascript::ArgumentList args) {
            if (overlayCanvas) {
                overlayCanvas->setGlobalAlpha(args.get<float>(0, 1.0f));
            }
            return choc::value::Value();
        });

        jsContext.registerFunction("_overlay_setGlobalCompositeOperation", [this](choc::javascript::ArgumentList args) {
            if (overlayCanvas) {
                auto op = args.get<std::string>(0, "source-over");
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
            return choc::value::Value();
        });

        jsContext.registerFunction("_overlay_setShadowColor", [this](choc::javascript::ArgumentList args) {
            if (overlayCanvas) {
                auto color = args.get<std::string>(0, "transparent");
                overlayCanvas->setShadowColor(color.c_str());
            }
            return choc::value::Value();
        });

        jsContext.registerFunction("_overlay_setShadowBlur", [this](choc::javascript::ArgumentList args) {
            if (overlayCanvas) {
                overlayCanvas->setShadowBlur(args.get<float>(0, 0.0f));
            }
            return choc::value::Value();
        });

        jsContext.registerFunction("_overlay_setShadowOffsetX", [this](choc::javascript::ArgumentList args) {
            if (overlayCanvas) {
                overlayCanvas->setShadowOffsetX(args.get<float>(0, 0.0f));
            }
            return choc::value::Value();
        });

        jsContext.registerFunction("_overlay_setShadowOffsetY", [this](choc::javascript::ArgumentList args) {
            if (overlayCanvas) {
                overlayCanvas->setShadowOffsetY(args.get<float>(0, 0.0f));
            }
            return choc::value::Value();
        });
    }

    void registerFrameCaptureBindings()
    {
        // Create a FrameCapture object and return its ID
        jsContext.registerFunction("_framecapture_create", [this](choc::javascript::ArgumentList args) {
            auto windowId = args.get<int>(0, 0);
            (void)windowId;  // TODO: Support multi-window when context is available

            if (!window) return choc::value::createInt32(-1);

            int id = nextFrameCaptureId++;
            frameCaptures[id] = FrameCaptureInfo();
            if (context) {
                frameCaptures[id].capture = std::make_unique<FrameCapture>(*context, window);
            } else {
                frameCaptures[id].capture = std::make_unique<FrameCapture>(window);
            }
            return choc::value::createInt32(id);
        });

        // Destroy a FrameCapture object
        jsContext.registerFunction("_framecapture_destroy", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, -1);
            frameCaptures.erase(id);
            return choc::value::Value();
        });

        // Request a frame capture (async)
        jsContext.registerFunction("_framecapture_request", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, -1);
            if (!frameCaptures.count(id) || !frameCaptures[id].capture) {
                return choc::value::createBool(false);
            }

            // Parse optional region
            ScreenshotRegion region;
            if (args.size() > 1 && args[1] && args[1]->isObject()) {
                auto& regionObj = *args[1];
                if (regionObj["x"].isInt() || regionObj["x"].isFloat()) {
                    region.x = static_cast<int>(regionObj["x"].getWithDefault(0.0));
                    region.y = static_cast<int>(regionObj["y"].getWithDefault(0.0));
                    region.w = static_cast<int>(regionObj["w"].getWithDefault(0.0));
                    region.h = static_cast<int>(regionObj["h"].getWithDefault(0.0));
                    region.valid = region.w > 0 && region.h > 0;
                }
            }

            frameCaptures[id].capture->requestCapture(region);
            return choc::value::createBool(true);
        });

        // Check if capture is pending
        jsContext.registerFunction("_framecapture_isPending", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, -1);
            if (!frameCaptures.count(id) || !frameCaptures[id].capture) {
                return choc::value::createBool(false);
            }
            return choc::value::createBool(frameCaptures[id].capture->isPending());
        });

        // Check if captured data is ready
        jsContext.registerFunction("_framecapture_isReady", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, -1);
            if (!frameCaptures.count(id) || !frameCaptures[id].capture) {
                return choc::value::createBool(false);
            }
            return choc::value::createBool(frameCaptures[id].capture->isReady());
        });

        // Clear ready state (must call before next capture)
        jsContext.registerFunction("_framecapture_clearReady", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, -1);
            if (frameCaptures.count(id) && frameCaptures[id].capture) {
                frameCaptures[id].capture->clearReady();
            }
            return choc::value::Value();
        });

        // Get captured frame width
        jsContext.registerFunction("_framecapture_getWidth", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, -1);
            if (frameCaptures.count(id) && frameCaptures[id].capture) {
                return choc::value::createInt32(frameCaptures[id].capture->getWidth());
            }
            return choc::value::createInt32(0);
        });

        // Get captured frame height
        jsContext.registerFunction("_framecapture_getHeight", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, -1);
            if (frameCaptures.count(id) && frameCaptures[id].capture) {
                return choc::value::createInt32(frameCaptures[id].capture->getHeight());
            }
            return choc::value::createInt32(0);
        });

        // Get bytes per row (for manual buffer processing)
        jsContext.registerFunction("_framecapture_getBytesPerRow", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, -1);
            if (frameCaptures.count(id) && frameCaptures[id].capture) {
                return choc::value::createInt32(static_cast<int>(frameCaptures[id].capture->getBytesPerRow()));
            }
            return choc::value::createInt32(0);
        });

        // Save captured frame to file
        jsContext.registerFunction("_framecapture_saveToFile", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, -1);
            auto path = args.get<std::string>(1, "");
            auto quality = args.get<int>(2, 90);

            if (!frameCaptures.count(id) || !frameCaptures[id].capture || path.empty()) {
                return choc::value::createBool(false);
            }

            // Parse optional region
            ScreenshotRegion region;
            if (args.size() > 3 && args[3] && args[3]->isObject()) {
                auto& regionObj = *args[3];
                if (regionObj["x"].isInt() || regionObj["x"].isFloat()) {
                    region.x = static_cast<int>(regionObj["x"].getWithDefault(0.0));
                    region.y = static_cast<int>(regionObj["y"].getWithDefault(0.0));
                    region.w = static_cast<int>(regionObj["w"].getWithDefault(0.0));
                    region.h = static_cast<int>(regionObj["h"].getWithDefault(0.0));
                    region.valid = region.w > 0 && region.h > 0;
                }
            }

            frameCaptures[id].capture->captureToFile(path, quality, region);
            return choc::value::createBool(true);
        });

        // Get captured frame as base64 data URL (PNG or JPEG)
        // This returns null if not ready, or the data URL string if ready
        jsContext.registerFunction("_framecapture_getDataURL", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, -1);
            auto mimeType = args.get<std::string>(1, "image/png");
            auto quality = args.get<float>(2, 0.92f);

            if (!frameCaptures.count(id) || !frameCaptures[id].capture) {
                return choc::value::Value();  // null
            }

            auto& info = frameCaptures[id];
            if (!info.capture->isReady()) {
                return choc::value::Value();  // null - not ready yet
            }

            const void* data = info.capture->getBufferData();
            if (!data) {
                return choc::value::Value();  // null
            }

            int width = info.capture->getWidth();
            int height = info.capture->getHeight();
            uint32_t bytesPerRow = info.capture->getBytesPerRow();
            WGPUTextureFormat format = info.capture->getFormat();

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
                return choc::value::Value();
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
                return choc::value::Value();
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
            return choc::value::createString(dataUrl);
        });
    }

    // Offscreen 3D texture bindings - enables rendering WebGPU 3D content
    // and drawing it to Canvas 2D using Skia Graphite
    void registerOffscreen3DBindings()
    {
        // Create an offscreen 3D texture
        // Args: width, height, format, sampleCount, withDepth
        // Returns: offscreen ID or -1 on failure
        jsContext.registerFunction("_offscreen3d_create",
            [this](choc::javascript::ArgumentList args) {
                if (!window) return choc::value::createInt32(-1);

                int width = args.get<int>(0, 256);
                int height = args.get<int>(1, 256);
                auto formatStr = args.get<std::string>(2, "bgra8unorm");
                int sampleCount = args.get<int>(3, 1);
                bool withDepth = args.get<bool>(4, true);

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
                    return choc::value::createInt32(-1);
                }

                int id = nextOffscreen3DId++;
                auto& info = offscreen3DTextures[id];
                info.texture = std::move(texture);

                // Register texture views in WebGPU registry for JS access
                // Color view (resolve target)
                if (info.texture->textureView()) {
                    info.colorViewId = webgpuRegistry.nextId++;
                    webgpuRegistry.textureViews[info.colorViewId] = info.texture->textureView();
                }

                return choc::value::createInt32(id);
            });

        // Destroy an offscreen 3D texture
        jsContext.registerFunction("_offscreen3d_destroy",
            [this](choc::javascript::ArgumentList args) {
                int id = args.get<int>(0, -1);
                auto it = offscreen3DTextures.find(id);
                if (it != offscreen3DTextures.end()) {
                    auto& info = it->second;
                    // Remove views from registry (don't release - texture owns them)
                    if (info.colorViewId >= 0) {
                        webgpuRegistry.textureViews.erase(info.colorViewId);
                    }
                    if (info.depthViewId >= 0) {
                        webgpuRegistry.textureViews.erase(info.depthViewId);
                    }
                    if (info.msaaViewId >= 0) {
                        webgpuRegistry.textureViews.erase(info.msaaViewId);
                    }
                    offscreen3DTextures.erase(it);
                }
                return choc::value::Value();
            });

        // Resize an offscreen 3D texture
        jsContext.registerFunction("_offscreen3d_resize",
            [this](choc::javascript::ArgumentList args) {
                int id = args.get<int>(0, -1);
                int width = args.get<int>(1, 0);
                int height = args.get<int>(2, 0);

                auto it = offscreen3DTextures.find(id);
                if (it == offscreen3DTextures.end() || !it->second.texture) {
                    return choc::value::createBool(false);
                }

                auto& info = it->second;

                // Remove old views from registry before resize
                if (info.colorViewId >= 0) {
                    webgpuRegistry.textureViews.erase(info.colorViewId);
                    info.colorViewId = -1;
                }
                if (info.depthViewId >= 0) {
                    webgpuRegistry.textureViews.erase(info.depthViewId);
                    info.depthViewId = -1;
                }
                if (info.msaaViewId >= 0) {
                    webgpuRegistry.textureViews.erase(info.msaaViewId);
                    info.msaaViewId = -1;
                }

                // Clear cached image
                info.currentImage = nullptr;

                // Resize
                bool success = info.texture->resize(width, height);

                // Re-register views
                if (success && info.texture->textureView()) {
                    info.colorViewId = webgpuRegistry.nextId++;
                    webgpuRegistry.textureViews[info.colorViewId] = info.texture->textureView();
                }

                return choc::value::createBool(success);
            });

        // Get dimensions
        jsContext.registerFunction("_offscreen3d_getWidth",
            [this](choc::javascript::ArgumentList args) {
                int id = args.get<int>(0, -1);
                auto it = offscreen3DTextures.find(id);
                if (it != offscreen3DTextures.end() && it->second.texture) {
                    return choc::value::createInt32(it->second.texture->width());
                }
                return choc::value::createInt32(0);
            });

        jsContext.registerFunction("_offscreen3d_getHeight",
            [this](choc::javascript::ArgumentList args) {
                int id = args.get<int>(0, -1);
                auto it = offscreen3DTextures.find(id);
                if (it != offscreen3DTextures.end() && it->second.texture) {
                    return choc::value::createInt32(it->second.texture->height());
                }
                return choc::value::createInt32(0);
            });

        jsContext.registerFunction("_offscreen3d_getSampleCount",
            [this](choc::javascript::ArgumentList args) {
                int id = args.get<int>(0, -1);
                auto it = offscreen3DTextures.find(id);
                if (it != offscreen3DTextures.end() && it->second.texture) {
                    return choc::value::createInt32(it->second.texture->sampleCount());
                }
                return choc::value::createInt32(1);
            });

        // Get view IDs for WebGPU rendering
        jsContext.registerFunction("_offscreen3d_getColorViewId",
            [this](choc::javascript::ArgumentList args) {
                int id = args.get<int>(0, -1);
                auto it = offscreen3DTextures.find(id);
                if (it != offscreen3DTextures.end()) {
                    return choc::value::createInt32(it->second.colorViewId);
                }
                return choc::value::createInt32(-1);
            });

        // Begin a render pass targeting the offscreen texture
        // This is a convenience method that sets up the render pass correctly
        // Args: id, encoderId, clearR, clearG, clearB, clearA, loadOp, storeOp
        // Returns: render pass ID
        jsContext.registerFunction("_offscreen3d_beginRenderPass",
            [this](choc::javascript::ArgumentList args) {
                int id = args.get<int>(0, -1);
                int encoderId = args.get<int>(1, -1);
                double clearR = args.get<double>(2, 0.0);
                double clearG = args.get<double>(3, 0.0);
                double clearB = args.get<double>(4, 0.0);
                double clearA = args.get<double>(5, 1.0);
                auto loadOpStr = args.get<std::string>(6, "clear");
                auto storeOpStr = args.get<std::string>(7, "store");

                auto it = offscreen3DTextures.find(id);
                if (it == offscreen3DTextures.end() || !it->second.texture) {
                    log::error("[JS] offscreen3d_beginRenderPass: invalid offscreen ID");
                    return choc::value::createInt32(-1);
                }

                auto encIt = webgpuRegistry.commandEncoders.find(encoderId);
                if (encIt == webgpuRegistry.commandEncoders.end()) {
                    log::error("[JS] offscreen3d_beginRenderPass: encoder not found");
                    return choc::value::createInt32(-1);
                }

                auto& info = it->second;
                auto* tex = info.texture.get();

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
                    encIt->second, &passDesc);
                if (!pass) {
                    return choc::value::createInt32(-1);
                }

                // Set viewport to match texture size
                wgpuRenderPassEncoderSetViewport(pass, 0, 0,
                    static_cast<float>(tex->width()),
                    static_cast<float>(tex->height()),
                    0.0f, 1.0f);
                wgpuRenderPassEncoderSetScissorRect(pass, 0, 0,
                    static_cast<uint32_t>(tex->width()),
                    static_cast<uint32_t>(tex->height()));

                int passId = webgpuRegistry.nextId++;
                webgpuRegistry.renderPassEncoders[passId] = pass;
                return choc::value::createInt32(passId);
            });

        // Update the cached SkImage from the texture
        // Must be called before drawing to canvas
        jsContext.registerFunction("_offscreen3d_updateImage",
            [this](choc::javascript::ArgumentList args) {
                int id = args.get<int>(0, -1);

                auto it = offscreen3DTextures.find(id);
                if (it == offscreen3DTextures.end() || !it->second.texture) {
                    return choc::value::createBool(false);
                }

                auto* recorder = window->graphiteRecorder();
                if (!recorder) {
                    return choc::value::createBool(false);
                }

                auto& info = it->second;
                info.currentImage = info.texture->makeImage(recorder);
                return choc::value::createBool(info.currentImage != nullptr);
            });

        // Draw the offscreen texture to the current canvas
        // Args: id, dx, dy, [dw, dh] or [sx, sy, sw, sh, dx, dy, dw, dh]
        jsContext.registerFunction("_offscreen3d_drawImage",
            [this](choc::javascript::ArgumentList args) {
                if (!currentCanvas) return choc::value::Value();

                int id = args.get<int>(0, -1);
                auto it = offscreen3DTextures.find(id);
                if (it == offscreen3DTextures.end() || !it->second.currentImage) {
                    return choc::value::Value();
                }

                auto* img = it->second.currentImage.get();
                auto numArgs = args.size();

                if (numArgs == 3) {
                    // drawImage(id, dx, dy)
                    auto dx = args.get<float>(1, 0.0f);
                    auto dy = args.get<float>(2, 0.0f);
                    currentCanvas->drawImage(img, dx, dy);
                } else if (numArgs == 5) {
                    // drawImage(id, dx, dy, dWidth, dHeight)
                    auto dx = args.get<float>(1, 0.0f);
                    auto dy = args.get<float>(2, 0.0f);
                    auto dw = args.get<float>(3, 0.0f);
                    auto dh = args.get<float>(4, 0.0f);
                    currentCanvas->drawImage(img, dx, dy, dw, dh);
                } else if (numArgs == 9) {
                    // drawImage(id, sx, sy, sWidth, sHeight, dx, dy, dWidth, dHeight)
                    auto sx = args.get<float>(1, 0.0f);
                    auto sy = args.get<float>(2, 0.0f);
                    auto sw = args.get<float>(3, 0.0f);
                    auto sh = args.get<float>(4, 0.0f);
                    auto dx = args.get<float>(5, 0.0f);
                    auto dy = args.get<float>(6, 0.0f);
                    auto dw = args.get<float>(7, 0.0f);
                    auto dh = args.get<float>(8, 0.0f);
                    currentCanvas->drawImage(img, sx, sy, sw, sh, dx, dy, dw, dh);
                }

                return choc::value::Value();
            });
    }
#endif // MGFX_HAS_GRAPHITE

#ifdef MGFX_HAS_IMGUI
    void registerImGuiBindings()
    {
        // Window management
        jsContext.registerFunction("_imgui_begin", [](choc::javascript::ArgumentList args) {
            auto name = args.get<std::string>(0, "Window");
            auto flags = args.get<int>(1, 0);
            bool open = ImGui::Begin(name.c_str(), nullptr, flags);
            return choc::value::createBool(open);
        });

        jsContext.registerFunction("_imgui_end", [](choc::javascript::ArgumentList) {
            ImGui::End();
            return choc::value::Value();
        });

        // Text
        jsContext.registerFunction("_imgui_text", [](choc::javascript::ArgumentList args) {
            auto text = args.get<std::string>(0, "");
            ImGui::TextUnformatted(text.c_str());
            return choc::value::Value();
        });

        jsContext.registerFunction("_imgui_textColored", [](choc::javascript::ArgumentList args) {
            float r = args.get<float>(0, 1.0f);
            float g = args.get<float>(1, 1.0f);
            float b = args.get<float>(2, 1.0f);
            float a = args.get<float>(3, 1.0f);
            auto text = args.get<std::string>(4, "");
            ImGui::TextColored(ImVec4(r, g, b, a), "%s", text.c_str());
            return choc::value::Value();
        });

        jsContext.registerFunction("_imgui_textDisabled", [](choc::javascript::ArgumentList args) {
            auto text = args.get<std::string>(0, "");
            ImGui::TextDisabled("%s", text.c_str());
            return choc::value::Value();
        });

        // Buttons
        jsContext.registerFunction("_imgui_button", [](choc::javascript::ArgumentList args) {
            auto label = args.get<std::string>(0, "Button");
            float w = args.get<float>(1, 0.0f);
            float h = args.get<float>(2, 0.0f);
            bool clicked = ImGui::Button(label.c_str(), ImVec2(w, h));
            return choc::value::createBool(clicked);
        });

        jsContext.registerFunction("_imgui_smallButton", [](choc::javascript::ArgumentList args) {
            auto label = args.get<std::string>(0, "Button");
            bool clicked = ImGui::SmallButton(label.c_str());
            return choc::value::createBool(clicked);
        });

        // Checkbox
        jsContext.registerFunction("_imgui_checkbox", [](choc::javascript::ArgumentList args) {
            auto label = args.get<std::string>(0, "");
            bool value = args.get<bool>(1, false);
            ImGui::Checkbox(label.c_str(), &value);
            return choc::value::createBool(value);
        });

        // Sliders
        jsContext.registerFunction("_imgui_sliderFloat", [](choc::javascript::ArgumentList args) {
            auto label = args.get<std::string>(0, "");
            float value = args.get<float>(1, 0.0f);
            float min = args.get<float>(2, 0.0f);
            float max = args.get<float>(3, 1.0f);
            ImGui::SliderFloat(label.c_str(), &value, min, max);
            return choc::value::createFloat64(value);
        });

        jsContext.registerFunction("_imgui_sliderInt", [](choc::javascript::ArgumentList args) {
            auto label = args.get<std::string>(0, "");
            int value = args.get<int>(1, 0);
            int min = args.get<int>(2, 0);
            int max = args.get<int>(3, 100);
            ImGui::SliderInt(label.c_str(), &value, min, max);
            return choc::value::createInt32(value);
        });

        // Input text
        jsContext.registerFunction("_imgui_inputText", [](choc::javascript::ArgumentList args) {
            auto label = args.get<std::string>(0, "");
            auto value = args.get<std::string>(1, "");
            int maxLen = args.get<int>(2, 256);

            // Create buffer for editing
            std::vector<char> buffer(maxLen + 1);
            std::strncpy(buffer.data(), value.c_str(), maxLen);
            buffer[maxLen] = '\0';

            ImGui::InputText(label.c_str(), buffer.data(), maxLen);
            return choc::value::createString(buffer.data());
        });

        // Combo box
        jsContext.registerFunction("_imgui_combo", [](choc::javascript::ArgumentList args) {
            auto label = args.get<std::string>(0, "");
            int currentIndex = args.get<int>(1, 0);

            // Get items array
            std::vector<std::string> items;
            if (args.size() > 2 && args[2] && args[2]->isArray()) {
                for (uint32_t i = 0; i < args[2]->size(); ++i) {
                    items.push_back((*args[2])[i].toString());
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

            return choc::value::createInt32(currentIndex);
        });

        // Color picker
        jsContext.registerFunction("_imgui_colorEdit3", [](choc::javascript::ArgumentList args) {
            auto label = args.get<std::string>(0, "");
            float r = args.get<float>(1, 0.0f);
            float g = args.get<float>(2, 0.0f);
            float b = args.get<float>(3, 0.0f);

            float color[3] = {r, g, b};
            ImGui::ColorEdit3(label.c_str(), color);

            auto result = choc::value::createEmptyArray();
            result.addArrayElement(choc::value::createFloat64(color[0]));
            result.addArrayElement(choc::value::createFloat64(color[1]));
            result.addArrayElement(choc::value::createFloat64(color[2]));
            return result;
        });

        jsContext.registerFunction("_imgui_colorEdit4", [](choc::javascript::ArgumentList args) {
            auto label = args.get<std::string>(0, "");
            float r = args.get<float>(1, 0.0f);
            float g = args.get<float>(2, 0.0f);
            float b = args.get<float>(3, 0.0f);
            float a = args.get<float>(4, 1.0f);

            float color[4] = {r, g, b, a};
            ImGui::ColorEdit4(label.c_str(), color);

            auto result = choc::value::createEmptyArray();
            result.addArrayElement(choc::value::createFloat64(color[0]));
            result.addArrayElement(choc::value::createFloat64(color[1]));
            result.addArrayElement(choc::value::createFloat64(color[2]));
            result.addArrayElement(choc::value::createFloat64(color[3]));
            return result;
        });

        // Progress bar
        jsContext.registerFunction("_imgui_progressBar", [](choc::javascript::ArgumentList args) {
            float fraction = args.get<float>(0, 0.0f);
            float w = args.get<float>(1, -1.0f);
            float h = args.get<float>(2, 0.0f);
            auto overlay = args.get<std::string>(3, "");
            ImGui::ProgressBar(fraction, ImVec2(w, h), overlay.empty() ? nullptr : overlay.c_str());
            return choc::value::Value();
        });

        // Layout
        jsContext.registerFunction("_imgui_separator", [](choc::javascript::ArgumentList) {
            ImGui::Separator();
            return choc::value::Value();
        });

        jsContext.registerFunction("_imgui_sameLine", [](choc::javascript::ArgumentList args) {
            float offset = args.get<float>(0, 0.0f);
            float spacing = args.get<float>(1, -1.0f);
            ImGui::SameLine(offset, spacing);
            return choc::value::Value();
        });

        jsContext.registerFunction("_imgui_spacing", [](choc::javascript::ArgumentList) {
            ImGui::Spacing();
            return choc::value::Value();
        });

        jsContext.registerFunction("_imgui_newLine", [](choc::javascript::ArgumentList) {
            ImGui::NewLine();
            return choc::value::Value();
        });

        jsContext.registerFunction("_imgui_indent", [](choc::javascript::ArgumentList args) {
            float width = args.get<float>(0, 0.0f);
            ImGui::Indent(width);
            return choc::value::Value();
        });

        jsContext.registerFunction("_imgui_unindent", [](choc::javascript::ArgumentList args) {
            float width = args.get<float>(0, 0.0f);
            ImGui::Unindent(width);
            return choc::value::Value();
        });

        // Tree nodes
        jsContext.registerFunction("_imgui_treeNode", [](choc::javascript::ArgumentList args) {
            auto label = args.get<std::string>(0, "");
            bool open = ImGui::TreeNode(label.c_str());
            return choc::value::createBool(open);
        });

        jsContext.registerFunction("_imgui_treePop", [](choc::javascript::ArgumentList) {
            ImGui::TreePop();
            return choc::value::Value();
        });

        jsContext.registerFunction("_imgui_collapsingHeader", [](choc::javascript::ArgumentList args) {
            auto label = args.get<std::string>(0, "");
            auto flags = args.get<int>(1, 0);
            bool open = ImGui::CollapsingHeader(label.c_str(), flags);
            return choc::value::createBool(open);
        });

        // Window utilities
        jsContext.registerFunction("_imgui_setNextWindowPos", [](choc::javascript::ArgumentList args) {
            float x = args.get<float>(0, 0.0f);
            float y = args.get<float>(1, 0.0f);
            auto cond = args.get<int>(2, 0);
            ImGui::SetNextWindowPos(ImVec2(x, y), cond);
            return choc::value::Value();
        });

        jsContext.registerFunction("_imgui_setNextWindowSize", [](choc::javascript::ArgumentList args) {
            float w = args.get<float>(0, 0.0f);
            float h = args.get<float>(1, 0.0f);
            auto cond = args.get<int>(2, 0);
            ImGui::SetNextWindowSize(ImVec2(w, h), cond);
            return choc::value::Value();
        });

        // State queries
        jsContext.registerFunction("_imgui_isItemHovered", [](choc::javascript::ArgumentList) {
            return choc::value::createBool(ImGui::IsItemHovered());
        });

        jsContext.registerFunction("_imgui_isItemClicked", [](choc::javascript::ArgumentList args) {
            int button = args.get<int>(0, 0);
            return choc::value::createBool(ImGui::IsItemClicked(button));
        });

        jsContext.registerFunction("_imgui_isItemActive", [](choc::javascript::ArgumentList) {
            return choc::value::createBool(ImGui::IsItemActive());
        });

        // Tooltip
        jsContext.registerFunction("_imgui_beginTooltip", [](choc::javascript::ArgumentList) {
            return choc::value::createBool(ImGui::BeginTooltip());
        });

        jsContext.registerFunction("_imgui_endTooltip", [](choc::javascript::ArgumentList) {
            ImGui::EndTooltip();
            return choc::value::Value();
        });

        jsContext.registerFunction("_imgui_setTooltip", [](choc::javascript::ArgumentList args) {
            auto text = args.get<std::string>(0, "");
            ImGui::SetTooltip("%s", text.c_str());
            return choc::value::Value();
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
#else
        return nullptr;
#endif
    }

    void registerWebViewBindings()
    {
        // Create a WebView for a window
        // Args: windowId, opaque, enableDevTools, customUrlScheme, webRoot
        jsContext.registerFunction("_webview_create", [this](choc::javascript::ArgumentList args) {
            auto windowId = static_cast<uint32_t>(args.get<int>(0, 0));

            // Find the window
            auto winIt = jsWindows.find(windowId);
            if (winIt == jsWindows.end() || !winIt->second) {
                mgfx::log::error("[JS] WebView: invalid window ID {}", windowId);
                return choc::value::createBool(false);
            }

            // Check if webview already exists for this window
            if (jsWebViews.count(windowId)) {
                mgfx::log::warn("[JS] WebView already exists for window {}", windowId);
                return choc::value::createBool(true);
            }

            // Get config options from separate arguments
            WebViewConfig config;
            config.opaque = args.get<bool>(1, true);
            config.enableDevTools = args.get<bool>(2, false);
            config.customUrlScheme = args.get<std::string>(3, "mgfx");
            config.webRoot = args.get<std::string>(4, "");

            // Create WebView
            auto webView = std::make_unique<WebView>(config);
            auto* wv = webView.get();
            auto* win = winIt->second;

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
                        jsContext.evaluateExpression(code);
                    } catch (const choc::javascript::Error& e) {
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
                        jsContext.evaluateExpression(cbIt->second + "()");
                    } catch (const choc::javascript::Error& e) {
                        reportError(e.what());
                    }
                }
            });

            // Set up content loaded callback
            wv->setContentLoadedCallback([this, windowId]() {
                auto cbIt = webViewLoadedCallbacks.find(windowId);
                if (cbIt != webViewLoadedCallbacks.end() && !cbIt->second.empty()) {
                    try {
                        jsContext.evaluateExpression(cbIt->second + "()");
                    } catch (const choc::javascript::Error& e) {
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
            return choc::value::createBool(true);
        });

        // Destroy WebView for a window
        jsContext.registerFunction("_webview_destroy", [this](choc::javascript::ArgumentList args) {
            auto windowId = static_cast<uint32_t>(args.get<int>(0, 0));
            auto it = jsWebViews.find(windowId);
            if (it != jsWebViews.end()) {
                it->second->close();
                jsWebViews.erase(it);
                webViewMessageCallbacks.erase(windowId);
                webViewReadyCallbacks.erase(windowId);
                webViewLoadedCallbacks.erase(windowId);
                webViewReadyFired.erase(windowId);
            }
            return choc::value::Value();
        });

        // Load HTML content
        jsContext.registerFunction("_webview_loadHTML", [this](choc::javascript::ArgumentList args) {
            auto windowId = static_cast<uint32_t>(args.get<int>(0, 0));
            auto html = args.get<std::string>(1, "");
            auto it = jsWebViews.find(windowId);
            if (it != jsWebViews.end()) {
                it->second->loadHTML(html);
            }
            return choc::value::Value();
        });

        // Load URL
        jsContext.registerFunction("_webview_loadURL", [this](choc::javascript::ArgumentList args) {
            auto windowId = static_cast<uint32_t>(args.get<int>(0, 0));
            auto url = args.get<std::string>(1, "");
            auto it = jsWebViews.find(windowId);
            if (it != jsWebViews.end()) {
                it->second->loadURL(url);
            }
            return choc::value::Value();
        });

        // Load file (relative to webRoot)
        jsContext.registerFunction("_webview_loadFile", [this](choc::javascript::ArgumentList args) {
            auto windowId = static_cast<uint32_t>(args.get<int>(0, 0));
            auto path = args.get<std::string>(1, "");
            auto it = jsWebViews.find(windowId);
            if (it != jsWebViews.end()) {
                it->second->loadFile(path);
            }
            return choc::value::Value();
        });

        // Reload
        jsContext.registerFunction("_webview_reload", [this](choc::javascript::ArgumentList args) {
            auto windowId = static_cast<uint32_t>(args.get<int>(0, 0));
            auto it = jsWebViews.find(windowId);
            if (it != jsWebViews.end()) {
                it->second->reload();
            }
            return choc::value::Value();
        });

        // Evaluate JavaScript in WebView
        jsContext.registerFunction("_webview_evaluateJS", [this](choc::javascript::ArgumentList args) {
            auto windowId = static_cast<uint32_t>(args.get<int>(0, 0));
            auto script = args.get<std::string>(1, "");
            auto callbackName = args.get<std::string>(2, "");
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
                            jsContext.evaluateExpression(code);
                        } catch (const choc::javascript::Error& e) {
                            reportError(e.what());
                        }
                    });
                }
            }
            return choc::value::Value();
        });

        // Set bounds
        jsContext.registerFunction("_webview_setBounds", [this](choc::javascript::ArgumentList args) {
            auto windowId = static_cast<uint32_t>(args.get<int>(0, 0));
            auto x = args.get<float>(1, 0);
            auto y = args.get<float>(2, 0);
            auto w = args.get<float>(3, 0);
            auto h = args.get<float>(4, 0);
            auto scale = args.get<float>(5, 1.0f);
            auto it = jsWebViews.find(windowId);
            if (it != jsWebViews.end()) {
                it->second->setBounds(x, y, w, h, scale);
            }
            return choc::value::Value();
        });

        // Hide/show
        jsContext.registerFunction("_webview_hide", [this](choc::javascript::ArgumentList args) {
            auto windowId = static_cast<uint32_t>(args.get<int>(0, 0));
            auto hidden = args.get<bool>(1, true);
            auto it = jsWebViews.find(windowId);
            if (it != jsWebViews.end()) {
                it->second->hide(hidden);
            }
            return choc::value::Value();
        });

        // Set callbacks
        jsContext.registerFunction("_webview_setMessageCallback", [this](choc::javascript::ArgumentList args) {
            auto windowId = static_cast<uint32_t>(args.get<int>(0, 0));
            auto callbackName = args.get<std::string>(1, "");
            webViewMessageCallbacks[windowId] = callbackName;
            return choc::value::Value();
        });

        jsContext.registerFunction("_webview_setReadyCallback", [this](choc::javascript::ArgumentList args) {
            auto windowId = static_cast<uint32_t>(args.get<int>(0, 0));
            auto callbackName = args.get<std::string>(1, "");
            webViewReadyCallbacks[windowId] = callbackName;

            // If ready already fired (synchronous from open()), call the callback now
            if (webViewReadyFired.count(windowId) > 0 && !callbackName.empty()) {
                try {
                    jsContext.evaluateExpression(callbackName + "()");
                } catch (const choc::javascript::Error& e) {
                    reportError(e.what());
                }
            }

            return choc::value::Value();
        });

        jsContext.registerFunction("_webview_setLoadedCallback", [this](choc::javascript::ArgumentList args) {
            auto windowId = static_cast<uint32_t>(args.get<int>(0, 0));
            auto callbackName = args.get<std::string>(1, "");
            webViewLoadedCallbacks[windowId] = callbackName;
            return choc::value::Value();
        });

        // Check if WebView exists for window
        jsContext.registerFunction("_webview_exists", [this](choc::javascript::ArgumentList args) {
            auto windowId = static_cast<uint32_t>(args.get<int>(0, 0));
            return choc::value::createBool(jsWebViews.count(windowId) > 0);
        });
    }
#endif // MGFX_HAS_WEBVIEW

    void setupFontEnumerationBindings()
    {
        // Enumerate all font families on the system
        jsContext.registerFunction("_font_enumerateFamilies", [](choc::javascript::ArgumentList) {
            auto families = mgfx::enumerateFontFamilies();
            auto result = choc::value::createEmptyArray();
            for (const auto& family : families) {
                result.addArrayElement(choc::value::createString(family));
            }
            return result;
        });

        // Get available styles for a font family
        jsContext.registerFunction("_font_getStyles", [](choc::javascript::ArgumentList args) {
            auto family = args.get<std::string>(0, "");
            auto styles = mgfx::getFontStyles(family);
            auto result = choc::value::createEmptyArray();
            for (const auto& style : styles) {
                auto styleObj = choc::value::createObject("FontStyle");
                styleObj.setMember("name", style.name);
                styleObj.setMember("weight", style.weight);
                styleObj.setMember("width", style.width);
                styleObj.setMember("italic", style.italic);
                result.addArrayElement(styleObj);
            }
            return result;
        });
    }

    void setupTextInputBindings()
    {
        // Create a TextInput
        jsContext.registerFunction("_textInput_create", [this](choc::javascript::ArgumentList args) {
            TextInput::Options opts;
            if (args.size() > 0 && args[0]) {
                auto& options = *args[0];
                if (options.hasObjectMember("multiline"))
                    opts.multiline = options["multiline"].getWithDefault(false);
                if (options.hasObjectMember("fontFamily"))
                    opts.fontFamily = options["fontFamily"].getWithDefault(std::string(""));
                if (options.hasObjectMember("fontSize"))
                    opts.fontSize = static_cast<float>(options["fontSize"].getWithDefault(16.0));
                if (options.hasObjectMember("width"))
                    opts.width = static_cast<float>(options["width"].getWithDefault(200.0));
                if (options.hasObjectMember("placeholder"))
                    opts.placeholder = options["placeholder"].getWithDefault(std::string(""));
            }

            int id = nextTextInputId++;
            textInputs[id] = std::make_unique<TextInput>(opts);
            return choc::value::createInt32(id);
        });

        // Destroy a TextInput
        jsContext.registerFunction("_textInput_destroy", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, -1);
            textInputs.erase(id);
            return choc::value::Value();
        });

        // Get/set text
        jsContext.registerFunction("_textInput_getText", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, -1);
            if (textInputs.count(id))
                return choc::value::createString(textInputs[id]->text());
            return choc::value::createString("");
        });

        jsContext.registerFunction("_textInput_setText", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, -1);
            auto text = args.get<std::string>(1, "");
            if (textInputs.count(id))
                textInputs[id]->setText(text);
            return choc::value::Value();
        });

        // Focus - also controls SDL text input mode
        jsContext.registerFunction("_textInput_setFocused", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, -1);
            auto focused = args.get<bool>(1, false);
            if (textInputs.count(id)) {
                textInputs[id]->setFocused(focused);
                // Enable/disable SDL text input for proper character handling
                if (focused) {
                    SDL_StartTextInput(window->sdlWindow());
                } else {
                    SDL_StopTextInput(window->sdlWindow());
                }
            }
            return choc::value::Value();
        });

        jsContext.registerFunction("_textInput_isFocused", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, -1);
            if (textInputs.count(id))
                return choc::value::createBool(textInputs[id]->isFocused());
            return choc::value::createBool(false);
        });

        // Dimensions
        jsContext.registerFunction("_textInput_getWidth", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, -1);
            if (textInputs.count(id))
                return choc::value::createFloat64(textInputs[id]->width());
            return choc::value::createFloat64(0);
        });

        jsContext.registerFunction("_textInput_getHeight", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, -1);
            if (textInputs.count(id))
                return choc::value::createFloat64(textInputs[id]->height());
            return choc::value::createFloat64(0);
        });

        // Selection
        jsContext.registerFunction("_textInput_hasSelection", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, -1);
            if (textInputs.count(id))
                return choc::value::createBool(textInputs[id]->hasSelection());
            return choc::value::createBool(false);
        });

        jsContext.registerFunction("_textInput_selectAll", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, -1);
            if (textInputs.count(id))
                textInputs[id]->selectAll();
            return choc::value::Value();
        });

        // Mouse events
        jsContext.registerFunction("_textInput_onMouseDown", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, -1);
            auto x = static_cast<float>(args.get<double>(1, 0.0));
            auto y = static_cast<float>(args.get<double>(2, 0.0));
            if (textInputs.count(id))
                return choc::value::createBool(textInputs[id]->onMouseDown(x, y));
            return choc::value::createBool(false);
        });

        jsContext.registerFunction("_textInput_onMouseDrag", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, -1);
            auto x = static_cast<float>(args.get<double>(1, 0.0));
            auto y = static_cast<float>(args.get<double>(2, 0.0));
            if (textInputs.count(id))
                return choc::value::createBool(textInputs[id]->onMouseDrag(x, y));
            return choc::value::createBool(false);
        });

        jsContext.registerFunction("_textInput_onMouseUp", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, -1);
            auto x = static_cast<float>(args.get<double>(1, 0.0));
            auto y = static_cast<float>(args.get<double>(2, 0.0));
            if (textInputs.count(id))
                return choc::value::createBool(textInputs[id]->onMouseUp(x, y));
            return choc::value::createBool(false);
        });

        // Key events - map JS key names to KeyCode
        jsContext.registerFunction("_textInput_onKeyDown", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, -1);
            auto key = args.get<std::string>(1, "");
            auto shift = args.get<bool>(2, false);
            auto ctrl = args.get<bool>(3, false);
            auto alt = args.get<bool>(4, false);
            auto meta = args.get<bool>(5, false);

            if (!textInputs.count(id))
                return choc::value::createBool(false);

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

            return choc::value::createBool(textInputs[id]->onKeyDown(keyCode, mods));
        });

        // Text input event
        jsContext.registerFunction("_textInput_onTextInput", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, -1);
            auto text = args.get<std::string>(1, "");
            if (textInputs.count(id))
                return choc::value::createBool(textInputs[id]->onTextInput(text));
            return choc::value::createBool(false);
        });

        // Paint - uses current canvas context
        jsContext.registerFunction("_textInput_paint", [this](choc::javascript::ArgumentList args) {
            auto id = args.get<int>(0, -1);
            auto x = static_cast<float>(args.get<double>(1, 0.0));
            auto y = static_cast<float>(args.get<double>(2, 0.0));

            if (!currentCanvas || !textInputs.count(id))
                return choc::value::Value();

            SkCanvas* sk = currentCanvas->skCanvas();
            if (sk) {
                sk->save();
                sk->translate(x, y);
                textInputs[id]->paint(sk);
                sk->restore();
            }
            return choc::value::Value();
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
    error: (...args) => _console_error(...args.map(a => typeof a === 'object' ? JSON.stringify(a) : String(a))),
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
            if (cb) cb(event);
        };
        _addEventListener(type, fnName);
        return fnName;
    },
    removeEventListener: function(type, fnName) {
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
    constructor(id) {
        this._id = id;
    }
    addColorStop(offset, color) {
        _gradient_addColorStop(this._id, offset, color);
    }
}

// CanvasPattern class
class CanvasPattern {
    constructor(id) {
        this._id = id;
    }
    setTransform(transform) {
        // TODO: implement pattern transform
    }
}

// Image class (HTMLImageElement-like)
class Image {
    constructor(width, height) {
        this._id = _image_create();
        this._onload = null;
        this._onerror = null;
        this._src = '';
        if (width !== undefined) this._width = width;
        if (height !== undefined) this._height = height;
    }

    get src() { return this._src; }
    set src(value) {
        this._src = value;
        _image_setSrc(this._id, value);
        // Check if load was successful and call onload
        if (_image_isComplete(this._id)) {
            if (this._onload) {
                // Use setTimeout to make it async like in browser
                const cb = this._onload;
                setTimeout(() => cb(), 0);
            }
        } else {
            if (this._onerror) {
                const cb = this._onerror;
                setTimeout(() => cb(new Error('Failed to load image: ' + value)), 0);
            }
        }
    }

    get width() { return _image_getWidth(this._id); }
    set width(v) { this._width = v; }

    get height() { return _image_getHeight(this._id); }
    set height(v) { this._height = v; }

    get naturalWidth() { return _image_getNaturalWidth(this._id); }
    get naturalHeight() { return _image_getNaturalHeight(this._id); }

    get complete() { return _image_isComplete(this._id); }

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
        this._id = _framecapture_create(windowId);
        if (this._id < 0) {
            throw new Error('Failed to create FrameCapture');
        }
    }

    // Request a frame capture (async - must wait for isReady)
    // Optional region: {x, y, w, h} to capture a portion of the frame
    request(region = null) {
        return _framecapture_request(this._id, region);
    }

    // Check if a capture is pending (waiting for frame)
    get isPending() {
        return _framecapture_isPending(this._id);
    }

    // Check if captured data is ready to read
    get isReady() {
        return _framecapture_isReady(this._id);
    }

    // Get captured frame width
    get width() {
        return _framecapture_getWidth(this._id);
    }

    // Get captured frame height
    get height() {
        return _framecapture_getHeight(this._id);
    }

    // Get bytes per row (for raw buffer access)
    get bytesPerRow() {
        return _framecapture_getBytesPerRow(this._id);
    }

    // Clear ready state (must call before next capture)
    clearReady() {
        _framecapture_clearReady(this._id);
    }

    // Save captured frame to file (PNG or JPEG based on extension)
    // quality: 1-100 for JPEG (ignored for PNG)
    // region: optional {x, y, w, h} to save a portion
    saveToFile(path, quality = 90, region = null) {
        return _framecapture_saveToFile(this._id, path, quality, region);
    }

    // Get captured frame as base64 data URL
    // mimeType: 'image/png' or 'image/jpeg'
    // quality: 0.0-1.0 for JPEG (ignored for PNG)
    // Returns null if not ready, data URL string if ready
    getDataURL(mimeType = 'image/png', quality = 0.92) {
        return _framecapture_getDataURL(this._id, mimeType, quality);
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

    // Destroy the FrameCapture (cleanup resources)
    destroy() {
        _framecapture_destroy(this._id);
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
        this._id = _camera_create();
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
        return _camera_open(this._id, deviceId);
    }

    // Close the camera
    close() {
        _camera_close(this._id);
    }

    // Destroy the camera (cleanup resources)
    destroy() {
        _camera_destroy(this._id);
    }

    // Check if camera permission is approved
    get isApproved() {
        return _camera_isApproved(this._id);
    }

    // Get permission state: 'pending', 'approved', or 'denied'
    get permissionState() {
        return _camera_permissionState(this._id);
    }

    // Get current frame width (0 if no frame yet)
    get width() {
        return _camera_getWidth(this._id);
    }

    // Get current frame height (0 if no frame yet)
    get height() {
        return _camera_getHeight(this._id);
    }

    // Update frame from camera - returns true if new frame available
    // Must be called each frame before drawing
    updateFrame() {
        return _camera_updateFrame(this._id);
    }

    // Draw camera frame to canvas
    // Supports same signatures as drawImage:
    //   draw(dx, dy)
    //   draw(dx, dy, dWidth, dHeight)
    //   draw(sx, sy, sWidth, sHeight, dx, dy, dWidth, dHeight)
    draw(dx, dy, dw, dh, sx, sy, sw, sh) {
        if (arguments.length === 2) {
            _camera_drawImage(this._id, dx, dy);
        } else if (arguments.length === 4) {
            _camera_drawImage(this._id, dx, dy, dw, dh);
        } else if (arguments.length === 8) {
            _camera_drawImage(this._id, dx, dy, dw, dh, sx, sy, sw, sh);
        }
    }

    // Get camera frame as shader for use with RuntimeShader
    // Returns shader ID or -1 on failure
    makeShader() {
        return _camera_makeShader(this._id);
    }
}

// Audio class - Simple sound effects for games
// NOTE: Requires MGFX_HAS_SFX=ON
class Audio {
    constructor() {
        this._id = -1;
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
        audio._id = _sfx_load(path);
        if (audio._id < 0) {
            console.log('Audio: Failed to load ' + path);
        }
        return audio;
    }

    // Check if sound loaded successfully
    get isValid() {
        return this._id >= 0 && (typeof _sfx_isValid === 'function') && _sfx_isValid(this._id);
    }

    // Get duration in seconds
    get duration() {
        if (this._id < 0 || typeof _sfx_duration !== 'function') return 0;
        return _sfx_duration(this._id);
    }

    // Play the sound (fire-and-forget)
    // volume: 0.0 to 1.0 (default 1.0)
    play(volume = 1.0) {
        if (this._id >= 0 && typeof _sfx_play === 'function') {
            _sfx_play(this._id, volume);
        }
    }

    // Unload the sound to free memory
    unload() {
        if (this._id >= 0 && typeof _sfx_unload === 'function') {
            _sfx_unload(this._id);
            this._id = -1;
        }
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
        if (typeof pathOrSvg === 'string') {
            this._id = _path2d_create(pathOrSvg);
        } else if (pathOrSvg instanceof Path2D) {
            this._id = _path2d_create('');
            _path2d_addPath(this._id, pathOrSvg._id);
        } else {
            this._id = _path2d_create('');
        }
    }

    // === Basic path operations ===
    moveTo(x, y) { _path2d_moveTo(this._id, x, y); }
    lineTo(x, y) { _path2d_lineTo(this._id, x, y); }
    arc(x, y, radius, startAngle, endAngle, ccw = false) {
        _path2d_arc(this._id, x, y, radius, startAngle, endAngle, ccw);
    }
    arcTo(x1, y1, x2, y2, radius) { _path2d_arcTo(this._id, x1, y1, x2, y2, radius); }
    bezierCurveTo(cp1x, cp1y, cp2x, cp2y, x, y) {
        _path2d_bezierCurveTo(this._id, cp1x, cp1y, cp2x, cp2y, x, y);
    }
    quadraticCurveTo(cpx, cpy, x, y) { _path2d_quadraticCurveTo(this._id, cpx, cpy, x, y); }
    rect(x, y, w, h) { _path2d_rect(this._id, x, y, w, h); }
    roundRect(x, y, w, h, radii) { _path2d_roundRect(this._id, x, y, w, h, radii); }
    ellipse(x, y, rx, ry, rotation, startAngle, endAngle, ccw = false) {
        _path2d_ellipse(this._id, x, y, rx, ry, rotation, startAngle, endAngle, ccw);
    }
    closePath() { _path2d_closePath(this._id); }
    addPath(path) { _path2d_addPath(this._id, path._id); }

    // === Conic curves (weighted quadratic - precise circles/ellipses) ===
    // Weight of 1.0 is equivalent to quadraticCurveTo
    // Weight < 1.0 creates elliptical curves, weight > 1.0 creates hyperbolic curves
    conicTo(cpx, cpy, x, y, weight = 1.0) {
        _path2d_conicTo(this._id, cpx, cpy, x, y, weight);
    }

    // === Relative path commands (relative to current point) ===
    rMoveTo(dx, dy) { _path2d_rMoveTo(this._id, dx, dy); }
    rLineTo(dx, dy) { _path2d_rLineTo(this._id, dx, dy); }
    rQuadraticCurveTo(dcpx, dcpy, dx, dy) {
        _path2d_rQuadraticCurveTo(this._id, dcpx, dcpy, dx, dy);
    }
    rBezierCurveTo(dcp1x, dcp1y, dcp2x, dcp2y, dx, dy) {
        _path2d_rBezierCurveTo(this._id, dcp1x, dcp1y, dcp2x, dcp2y, dx, dy);
    }
    rConicTo(dcpx, dcpy, dx, dy, weight = 1.0) {
        _path2d_rConicTo(this._id, dcpx, dcpy, dx, dy, weight);
    }

    // === Add primitives directly ===
    addCircle(cx, cy, radius) { _path2d_addCircle(this._id, cx, cy, radius); }
    addOval(x, y, width, height) { _path2d_addOval(this._id, x, y, width, height); }
    addArc(x, y, width, height, startAngle, sweepAngle) {
        _path2d_addArc(this._id, x, y, width, height, startAngle, sweepAngle);
    }
    addPolygon(points, close = true) {
        // points can be [[x,y], [x,y], ...] or [x,y,x,y,...]
        let flat = points;
        if (points.length > 0 && Array.isArray(points[0])) {
            flat = points.flat();
        }
        _path2d_addPolygon(this._id, flat, close);
    }

    // === Path queries ===
    isEmpty() { return _path2d_isEmpty(this._id); }
    getBounds() { return _path2d_getBounds(this._id); }
    getTightBounds() { return _path2d_getTightBounds(this._id); }
    getLastPoint() { return _path2d_getLastPoint(this._id); }
    countPoints() { return _path2d_countPoints(this._id); }
    countVerbs() { return _path2d_countVerbs(this._id); }
    contains(x, y) { return _path2d_contains(this._id, x, y); }

    // === Fill type ===
    get fillType() { return _path2d_getFillType(this._id); }
    set fillType(value) { _path2d_setFillType(this._id, value); }

    // === Path modifications ===
    reset() { _path2d_reset(this._id); }
    transform(a, b, c, d, e, f) {
        _path2d_transform(this._id, a, b, c, d, e, f);
    }
    offset(dx, dy) { _path2d_offset(this._id, dx, dy); }
    reverse() { _path2d_reverse(this._id); }

    // === Boolean operations (modifies this path in place) ===
    op(otherPath, operation) {
        return _path2d_op(this._id, otherPath._id, operation);
    }

    // === Static boolean operations (return new paths) ===
    static unite(path1, path2) {
        const newId = _path2d_unite(path1._id, path2._id);
        if (newId < 0) return null;
        const result = new Path2D();
        result._id = newId;
        return result;
    }
    static intersect(path1, path2) {
        const newId = _path2d_intersect(path1._id, path2._id);
        if (newId < 0) return null;
        const result = new Path2D();
        result._id = newId;
        return result;
    }
    static subtract(path1, path2) {
        const newId = _path2d_subtract(path1._id, path2._id);
        if (newId < 0) return null;
        const result = new Path2D();
        result._id = newId;
        return result;
    }
    static exclude(path1, path2) {
        const newId = _path2d_exclude(path1._id, path2._id);
        if (newId < 0) return null;
        const result = new Path2D();
        result._id = newId;
        return result;
    }

    // === Path simplification ===
    simplify() { return _path2d_simplify(this._id); }

    // === Stroke to fill conversion ===
    strokeToFill(strokeWidth = 1, lineCap = 'butt', lineJoin = 'miter', miterLimit = 4) {
        const newId = _path2d_strokeToFill(this._id, strokeWidth, lineCap, lineJoin, miterLimit);
        if (newId < 0) return null;
        const result = new Path2D();
        result._id = newId;
        return result;
    }

    // === Export ===
    toSVGString() { return _path2d_toSVGString(this._id); }

    // === Raw data access ===
    getPoints() { return _path2d_getPoints(this._id); }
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
        if (typeof skslSource === 'number') {
            // Internal: create from existing ID
            this._id = skslSource;
        } else {
            this._id = _shader_compile(skslSource, type);
            if (this._id < 0) {
                this._error = _shader_getError();
                throw new Error('Shader compilation failed: ' + this._error);
            }
        }
        this._type = type;
        this._uniforms = null;
    }

    // Load shader from file
    static fromFile(path, type = 'shader') {
        const id = _shader_compileFromFile(path, type);
        if (id < 0) {
            const error = _shader_getError();
            throw new Error('Shader compilation failed: ' + error);
        }
        const shader = new RuntimeShader(id);
        shader._type = type;
        return shader;
    }

    // Load shader from ResourceManager (supports res:// paths and embedded resources)
    static fromResource(path, type = 'shader') {
        const id = _shader_compileFromResource(path, type);
        if (id < 0) {
            const error = _shader_getError();
            throw new Error('Shader compilation failed: ' + error);
        }
        const shader = new RuntimeShader(id);
        shader._type = type;
        return shader;
    }

    // Check if shader is valid
    get isValid() {
        return _shader_isValid(this._id);
    }

    // Get shader source code
    get source() {
        return _shader_getSource(this._id);
    }

    // Get uniform metadata
    getUniforms() {
        if (!this._uniforms) {
            this._uniforms = _shader_getUniforms(this._id);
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
        _shader_setUniformFloat(this._id, name, ...values);
        return this;
    }

    // Set integer uniform (for int/int2/int3/int4 uniforms)
    setUniformInt(name, ...values) {
        if (values.length === 0) return this;
        _shader_setUniformInt(this._id, name, ...values);
        return this;
    }

    // Set color uniform (RGBA, 0-1 range)
    setColor(name, r, g, b, a = 1.0) {
        _shader_setUniformColor(this._id, name, r, g, b, a);
        return this;
    }

    // Clear all uniform values
    clearUniforms() {
        _shader_clearUniforms(this._id);
        this._uniforms = null;
        return this;
    }

    // Set child shader (for shaders with 'uniform shader' declarations)
    // childShaderId is the ID returned from camera.makeShader() or image.makeShader()
    setChildShader(name, childShaderId) {
        _shader_setChildShader(this._id, name, childShaderId);
        return this;
    }

    // Clear all child shaders
    clearChildShaders() {
        _shader_clearChildShaders(this._id);
        return this;
    }

    // Draw shader to a rectangle
    // If no dimensions specified, fills the entire canvas
    draw(x = 0, y = 0, width = -1, height = -1) {
        _shader_draw(this._id, x, y, width, height);
        return this;
    }

    // Draw shader to full canvas
    drawFullscreen() {
        _shader_draw(this._id, 0, 0, -1, -1);
        return this;
    }

    // Get internal ID (for advanced use)
    get _shaderId() {
        return this._id;
    }

    // Destroy shader and free resources
    destroy() {
        if (this._id >= 0) {
            _shader_destroy(this._id);
            this._id = -1;
        }
    }
}

)JS" R"JS(// SVGImage class - similar to HTML Image but for SVG
class SVGImage {
    constructor() {
        this._id = -1;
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
            const id = _svg_loadFromFile(path);
            if (id < 0) {
                reject(new Error(`Failed to load SVG: ${path}`));
            } else {
                img._id = id;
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
        const id = _svg_loadFromString(svgContent);
        if (id < 0) {
            throw new Error('Failed to parse SVG content');
        }
        img._id = id;
        img._loaded = true;
        return img;
    }

    /**
     * Get intrinsic width of SVG
     */
    get width() {
        return this._id >= 0 ? _svg_getWidth(this._id) : 0;
    }

    /**
     * Get intrinsic height of SVG
     */
    get height() {
        return this._id >= 0 ? _svg_getHeight(this._id) : 0;
    }

    /**
     * Check if the SVG is loaded and valid
     */
    get loaded() {
        return this._loaded && this._id >= 0;
    }

    /**
     * Set container size for responsive SVGs (percentage dimensions)
     * @param {number} width - Container width
     * @param {number} height - Container height
     */
    setContainerSize(width, height) {
        if (this._id >= 0) {
            _svg_setContainerSize(this._id, width, height);
        }
    }

    /**
     * Clean up resources when done with the SVG
     */
    dispose() {
        if (this._id >= 0) {
            _svg_destroy(this._id);
            this._id = -1;
            this._loaded = false;
        }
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
            _canvas_fill(pathOrRule._id);
        } else {
            _canvas_fill(-1);
        }
    }
    stroke(path) {
        if (path instanceof Path2D) {
            _canvas_stroke(path._id);
        } else {
            _canvas_stroke(-1);
        }
    }
    clip(path) {
        if (path instanceof Path2D) {
            _canvas_clip(path._id);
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
            _canvas_drawSVG(svg._id, dx, dy, dWidth, dHeight);
        } else {
            _canvas_drawSVG(svg._id, dx, dy);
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
            _canvas_fillWithShader(shader._id, path._id);
        }
    }

    // Stroke a Path2D with a RuntimeShader
    strokeWithShader(shader, path) {
        if (shader instanceof RuntimeShader && path instanceof Path2D) {
            _canvas_strokeWithShader(shader._id, path._id, this._lineWidth);
        }
    }

    // Fill a rectangle with a RuntimeShader
    fillRectWithShader(shader, x, y, w, h) {
        if (shader instanceof RuntimeShader) {
            _canvas_fillRectWithShader(shader._id, x, y, w, h);
        }
    }

    // Images
    drawImage(image, ...args) {
        // Handle Offscreen3DTexture
        if (typeof Offscreen3DTexture !== 'undefined' && image instanceof Offscreen3DTexture) {
            // Update the SkImage wrapper before drawing
            image.updateImage();
            _offscreen3d_drawImage(image._id, ...args);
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
        // Pass image ID and remaining args
        _canvas_drawImage(image._id, ...args);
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
        const id = _canvas_createPattern(image._id, repetition);
        if (id < 0) return null;
        return new CanvasPattern(id);
    }

    // Style properties
    get fillStyle() { return this._fillStyle; }
    set fillStyle(v) {
        this._fillStyle = v;
        if (v instanceof CanvasGradient) {
            _canvas_setFillStyle('gradient', v._id);
        } else if (v instanceof CanvasPattern) {
            _canvas_setFillStylePattern(v._id);
        } else {
            _canvas_setFillStyle('color', v);
        }
    }

    get strokeStyle() { return this._strokeStyle; }
    set strokeStyle(v) {
        this._strokeStyle = v;
        if (v instanceof CanvasGradient) {
            _canvas_setStrokeStyle('gradient', v._id);
        } else if (v instanceof CanvasPattern) {
            _canvas_setStrokeStylePattern(v._id);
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
        this._id = _popupmenu_create(title);
        this._items = [];
    }

    // Add a regular menu item
    // Returns this for chaining
    addItem(text, tag = -1, options = {}) {
        let flags = 0;
        if (options.disabled) flags |= MenuItemFlags.Disabled;
        if (options.checked) flags |= MenuItemFlags.Checked;
        _popupmenu_addItem(this._id, text, tag, flags);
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
        _popupmenu_addSeparator(this._id);
        this._items.push({ type: 'separator' });
        return this;
    }

    // Add a section title (non-selectable header)
    addTitle(text) {
        _popupmenu_addTitle(this._id, text);
        this._items.push({ text, type: 'title' });
        return this;
    }

    // Add a submenu
    addSubmenu(text, submenu, tag = -1) {
        if (!(submenu instanceof PopupMenu)) {
            throw new Error('submenu must be a PopupMenu instance');
        }
        _popupmenu_addSubmenu(this._id, submenu._id, text, tag);
        submenu._id = -1; // Invalidate the submenu as it's now owned by the parent
        this._items.push({ text, tag, type: 'submenu', submenu });
        return this;
    }

    // Set checked state for an item by index
    setChecked(index, checked) {
        _popupmenu_setChecked(this._id, index, checked);
        return this;
    }

    // Set disabled state for an item by index
    setDisabled(index, disabled) {
        _popupmenu_setDisabled(this._id, index, disabled);
        return this;
    }

    // Set radio checked (check one item, uncheck all others)
    setRadioChecked(index) {
        _popupmenu_setRadioChecked(this._id, index);
        return this;
    }

    // Get the number of items
    get itemCount() {
        return _popupmenu_itemCount(this._id);
    }

    // Clear all items
    clear() {
        _popupmenu_clear(this._id);
        this._items = [];
        return this;
    }

    // Show the menu at a position (x, y)
    // Returns { index, tag } of selected item, or { index: -1, tag: -1 } if cancelled
    show(x, y) {
        return _popupmenu_show(this._id, x, y);
    }

    // Show the menu anchored to a rectangle (e.g., below a button)
    // anchor: { x, y, width, height }
    // preferBelow: if true, show below the anchor; if false, above
    // Returns { index, tag } of selected item, or { index: -1, tag: -1 } if cancelled
    showAnchored(anchor, preferBelow = true) {
        return _popupmenu_showAnchored(
            this._id,
            anchor.x, anchor.y, anchor.width, anchor.height,
            preferBelow
        );
    }

    // Destroy the native menu (called automatically if not already destroyed)
    destroy() {
        if (this._id >= 0) {
            _popupmenu_destroy(this._id);
            this._id = -1;
        }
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
    constructor(id) {
        this._id = id;
    }

    // Layout the paragraph for a given width
    layout(width) {
        _paragraph_layout(this._id, width);
    }

    // Paint the paragraph at position (x, y)
    paint(x, y) {
        _paragraph_paint(this._id, x, y);
    }

    // Get height after layout
    get height() {
        return _paragraph_getHeight(this._id);
    }

    // Get width (the constraint width passed to layout)
    get width() {
        return _paragraph_getWidth(this._id);
    }

    // Get the minimum width that would fit the content
    get minIntrinsicWidth() {
        return _paragraph_getMinIntrinsicWidth(this._id);
    }

    // Get the maximum width (if content had unlimited space)
    get maxIntrinsicWidth() {
        return _paragraph_getMaxIntrinsicWidth(this._id);
    }

    // Get the width of the longest line
    get longestLine() {
        return _paragraph_getLongestLine(this._id);
    }

    // Get alphabetic baseline
    get alphabeticBaseline() {
        return _paragraph_getAlphabeticBaseline(this._id);
    }

    // Get number of lines
    get lineCount() {
        return _paragraph_getLineCount(this._id);
    }

    // Get metrics for each line
    getLineMetrics() {
        return _paragraph_getLineMetrics(this._id);
    }

    // Hit test - get character index at coordinate (relative to paragraph origin)
    getGlyphPositionAtCoordinate(x, y) {
        return _paragraph_getGlyphPositionAtCoordinate(this._id, x, y);
    }

    // Clean up native resources
    dispose() {
        _paragraph_destroy(this._id);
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

        this._id = _paragraphBuilder_create(textAlign, textDirection, maxLines, ellipsis, lineHeight);
    }

    /**
     * Push a text style onto the style stack
     * @param {TextStyle|Object} style - Style to apply to subsequent text
     */
    pushStyle(style) {
        const s = style instanceof TextStyle ? style : new TextStyle(style);
        _paragraphBuilder_pushStyle(
            this._id,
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
        _paragraphBuilder_pop(this._id);
    }

    /**
     * Add text with the current style
     * @param {string} text - Text to add
     */
    addText(text) {
        _paragraphBuilder_addText(this._id, text);
    }

    /**
     * Build the paragraph (can be called multiple times)
     * @returns {Paragraph} The built paragraph
     */
    build() {
        const paragraphId = _paragraphBuilder_build(this._id);
        if (paragraphId < 0) {
            throw new Error('Failed to build paragraph');
        }
        return new Paragraph(paragraphId);
    }

    /**
     * Reset the builder for reuse
     */
    reset() {
        _paragraphBuilder_reset(this._id);
    }

    /**
     * Clean up native resources
     */
    dispose() {
        _paragraphBuilder_destroy(this._id);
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
        this._id = _textInput_create(options);
    }

    /** Get the current text content */
    get text() {
        return _textInput_getText(this._id);
    }

    /** Set the text content */
    set text(value) {
        _textInput_setText(this._id, value);
    }

    /** Check if input is focused */
    get focused() {
        return _textInput_isFocused(this._id);
    }

    /** Set focus state */
    set focused(value) {
        _textInput_setFocused(this._id, value);
    }

    /** Get width in pixels */
    get width() {
        return _textInput_getWidth(this._id);
    }

    /** Get height in pixels */
    get height() {
        return _textInput_getHeight(this._id);
    }

    /** Check if there's a text selection */
    hasSelection() {
        return _textInput_hasSelection(this._id);
    }

    /** Select all text */
    selectAll() {
        _textInput_selectAll(this._id);
    }

    /**
     * Handle mouse down event
     * @param {number} x - X coordinate relative to input
     * @param {number} y - Y coordinate relative to input
     */
    onMouseDown(x, y) {
        return _textInput_onMouseDown(this._id, x, y);
    }

    /**
     * Handle mouse drag event
     * @param {number} x - X coordinate relative to input
     * @param {number} y - Y coordinate relative to input
     */
    onMouseDrag(x, y) {
        return _textInput_onMouseDrag(this._id, x, y);
    }

    /**
     * Handle mouse up event
     * @param {number} x - X coordinate relative to input
     * @param {number} y - Y coordinate relative to input
     */
    onMouseUp(x, y) {
        return _textInput_onMouseUp(this._id, x, y);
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
        return _textInput_onKeyDown(this._id, key, shift, ctrl, alt, meta);
    }

    /**
     * Handle text input event (for printable characters)
     * @param {string} text - Text to insert
     */
    onTextInput(text) {
        return _textInput_onTextInput(this._id, text);
    }

    /**
     * Paint the text input at a position
     * @param {number} x - X position
     * @param {number} y - Y position
     */
    paint(x, y) {
        _textInput_paint(this._id, x, y);
    }

    /** Clean up native resources */
    dispose() {
        _textInput_destroy(this._id);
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
)JS";

        try {
            jsContext.evaluateExpression(preamble);
        } catch (const choc::javascript::Error& e) {
            mgfx::log::error("JS preamble error: {}", e.what());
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
    : impl_(std::make_unique<Impl>(window))
{
}

JsContext::JsContext(Context* context, Window* primaryWindow)
    : impl_(std::make_unique<Impl>(context, primaryWindow))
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
        impl_->jsContext.runModule(
            *content,
            [moduleDir](std::string_view specifier) -> std::optional<std::string> {
                std::filesystem::path importPath(specifier);
                std::filesystem::path resolvedPath;

                if (importPath.is_absolute()) {
                    resolvedPath = importPath;
                } else {
                    resolvedPath = moduleDir / importPath;
                }

                return readFile(resolvedPath);
            },
            [this](const std::string& error, const choc::value::ValueView& result) {
                (void)result;
                if (! error.empty()) {
                    impl_->reportError(error);
                }
            }
        );
        return true;
    } catch (const choc::javascript::Error& e) {
        impl_->reportError(e.what());
        return false;
    }
}

bool JsContext::executeScript(const std::string& code, const std::string& filename)
{
    (void)filename;
    try {
        impl_->jsContext.evaluateExpression(code);
        return true;
    } catch (const choc::javascript::Error& e) {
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
    impl_ = std::make_unique<Impl>(win);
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

        auto watchDir = impl_->basePath_;
        auto watchFile = std::filesystem::path(impl_->entryModulePath_).filename().string();

        impl_->fileWatcher = std::make_unique<choc::file::Watcher>(
            watchDir,
            [this, watchFile](const choc::file::Watcher::Event& event) {
                if (event.file.filename() == watchFile &&
                    event.eventType == choc::file::Watcher::EventType::modified) {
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
                            impl_->jsContext.evaluateExpression(code);
                        } catch (const choc::javascript::Error& e) {
                            impl_->reportError(e.what());
                        }
                    }
                }
            }
            break;
        case Event::Type::MouseWheel:
            eventType = "wheel";
            eventInit = std::format("{{ deltaX: {}, deltaY: {} }}",
                                    event.wheel.x, event.wheel.y);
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
        default:
            return;
    }

    // Dispatch to listeners
    if (impl_->eventListeners.count(eventType)) {
        for (const auto& listener : impl_->eventListeners[eventType]) {
            try {
                auto code = std::format("{}({})", listener, eventInit);
                impl_->jsContext.evaluateExpression(code);
            } catch (const choc::javascript::Error& e) {
                impl_->reportError(e.what());
            }
        }
    }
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
            impl_->jsContext.evaluateExpression(code);
        } catch (const choc::javascript::Error& e) {
            impl_->reportError(e.what());
        }
    }
}

void JsContext::processTimers()
{
    std::lock_guard<std::recursive_mutex> lock(impl_->jsMutex);

    double now = getCurrentTimeMs();

    // Process timers
    std::vector<Timer> remaining;
    for (auto& timer : impl_->timers) {
        if (timer.cancelled) continue;

        if (now >= timer.fireTime) {
            try {
                impl_->jsContext.evaluateExpression(timer.callback + "()");
            } catch (const choc::javascript::Error& e) {
                impl_->reportError(e.what());
            }

            // Re-schedule intervals
            if (timer.interval > 0) {
                timer.fireTime = now + timer.interval;
                remaining.push_back(timer);
            }
        } else {
            remaining.push_back(timer);
        }
    }
    impl_->timers = std::move(remaining);

    // Pump Promise job queue (resolves async/await)
    impl_->jsContext.pumpMessageLoop();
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
        impl_->jsContext.run(code);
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
        impl_->jsContext.evaluateExpression("_jsOverlayRender()");
    } catch (const choc::javascript::Error& e) {
        impl_->reportError(e.what());
    }
}

void JsContext::callImGuiRender()
{
    try {
        impl_->jsContext.evaluateExpression("_jsImGuiRender()");
    } catch (const choc::javascript::Error& e) {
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
    // Store pointer to bridge for use in native functions
    // We use a static map since QuickJS native functions can't capture context
    static std::map<std::string, AudioDataBridge*> bridges;
    bridges[name] = &bridge;

    // Access the internal choc context directly (friend function)
    auto& jsCtx = js.impl_->jsContext;
    std::string prefix = std::string("_audio_") + name + "_";

    // Register getter for FFT size
    jsCtx.registerFunction(prefix + "getFftSize", [name](choc::javascript::ArgumentList /*args*/) -> choc::value::Value {
        auto it = bridges.find(name);
        if (it == bridges.end()) return choc::value::Value(0);
        return choc::value::Value(static_cast<int32_t>(it->second->fftSize()));
    });

    // Register getter for waveform size
    jsCtx.registerFunction(prefix + "getWaveformSize", [name](choc::javascript::ArgumentList /*args*/) -> choc::value::Value {
        auto it = bridges.find(name);
        if (it == bridges.end()) return choc::value::Value(0);
        return choc::value::Value(static_cast<int32_t>(it->second->waveformSize()));
    });

    // Register getter for number of channels
    jsCtx.registerFunction(prefix + "getNumChannels", [name](choc::javascript::ArgumentList /*args*/) -> choc::value::Value {
        auto it = bridges.find(name);
        if (it == bridges.end()) return choc::value::Value(0);
        return choc::value::Value(static_cast<int32_t>(it->second->numChannels()));
    });

    // Register getter for custom data size
    jsCtx.registerFunction(prefix + "getCustomDataSize", [name](choc::javascript::ArgumentList /*args*/) -> choc::value::Value {
        auto it = bridges.find(name);
        if (it == bridges.end()) return choc::value::Value(0);
        return choc::value::Value(static_cast<int32_t>(it->second->customDataSize()));
    });

    // Register getter for frame counter (for change detection)
    jsCtx.registerFunction(prefix + "getFrameCounter", [name](choc::javascript::ArgumentList /*args*/) -> choc::value::Value {
        auto it = bridges.find(name);
        if (it == bridges.end()) return choc::value::Value(0);
        return choc::value::Value(static_cast<int32_t>(it->second->frameCounter()));
    });

    // Register getter for FFT data (returns array of floats)
    jsCtx.registerFunction(prefix + "getFFT", [name](choc::javascript::ArgumentList args) -> choc::value::Value {
        auto it = bridges.find(name);
        if (it == bridges.end()) return choc::value::Value();

        int channel = 0;
        if (args.size() > 0 && args[0]->isInt())
            channel = args[0]->getInt32();

        auto* bridgePtr = it->second;
        if (channel < 0 || static_cast<size_t>(channel) >= bridgePtr->numChannels())
            return choc::value::Value();

        // Get read buffer and extract FFT data
        const auto* buffer = bridgePtr->readBuffer();
        const auto* header = static_cast<const AudioDataHeader*>(buffer);
        const auto* base = static_cast<const uint8_t*>(buffer);
        const float* fftData = reinterpret_cast<const float*>(base + header->fftOffset) +
                               (channel * header->fftSize);

        // Create array of floats
        auto result = choc::value::createEmptyArray();
        for (uint32_t i = 0; i < header->fftSize; ++i)
            result.addArrayElement(choc::value::Value(fftData[i]));
        return result;
    });

    // Register getter for waveform data (returns array of floats)
    jsCtx.registerFunction(prefix + "getWaveform", [name](choc::javascript::ArgumentList args) -> choc::value::Value {
        auto it = bridges.find(name);
        if (it == bridges.end()) return choc::value::Value();

        int channel = 0;
        if (args.size() > 0 && args[0]->isInt())
            channel = args[0]->getInt32();

        auto* bridgePtr = it->second;
        if (channel < 0 || static_cast<size_t>(channel) >= bridgePtr->numChannels())
            return choc::value::Value();

        // Get read buffer and extract waveform data
        const auto* buffer = bridgePtr->readBuffer();
        const auto* header = static_cast<const AudioDataHeader*>(buffer);
        const auto* base = static_cast<const uint8_t*>(buffer);
        const float* waveData = reinterpret_cast<const float*>(base + header->waveformOffset) +
                                (channel * header->waveformSize);

        // Create array of floats
        auto result = choc::value::createEmptyArray();
        for (uint32_t i = 0; i < header->waveformSize; ++i)
            result.addArrayElement(choc::value::Value(waveData[i]));
        return result;
    });

    // Register getter for custom data (returns array of floats)
    jsCtx.registerFunction(prefix + "getCustomData", [name](choc::javascript::ArgumentList /*args*/) -> choc::value::Value {
        auto it = bridges.find(name);
        if (it == bridges.end()) return choc::value::Value();

        auto* bridgePtr = it->second;
        if (bridgePtr->customDataSize() == 0)
            return choc::value::Value();

        // Get read buffer and extract custom data
        const auto* buffer = bridgePtr->readBuffer();
        const auto* header = static_cast<const AudioDataHeader*>(buffer);
        const auto* base = static_cast<const uint8_t*>(buffer);
        const float* customData = reinterpret_cast<const float*>(base + header->customOffset);

        // Create array of floats
        auto result = choc::value::createEmptyArray();
        for (uint32_t i = 0; i < header->customDataSize; ++i)
            result.addArrayElement(choc::value::Value(customData[i]));
        return result;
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
                return )" + prefix + R"(getFFT(channel);
            },

            getWaveform(channel = 0) {
                return )" + prefix + R"(getWaveform(channel);
            },

            getCustomData() {
                return )" + prefix + R"(getCustomData();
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

void registerWidgetBindings(JsContext& js, WidgetContext& ctx)
{
    gCurrentWidgetContext = &ctx;
    gCurrentJsContext = &js;
    auto& jsCtx = js.impl_->jsContext;

    // Helper to get widget ID from JS argument (handles both int and float)
    // JavaScript numbers are always floats, so we need to accept both types
    auto getWidgetIdArg = [](const choc::value::Value& arg) -> int {
        if (arg.isInt()) return arg.getInt32();
        if (arg.isFloat()) return static_cast<int>(arg.getFloat64());
        return -1;
    };

    // Rect creation helper
    jsCtx.registerFunction("_mgfx_rect", [](choc::javascript::ArgumentList args) -> choc::value::Value {
        if (args.size() < 4) return {};
        float x = static_cast<float>(args[0]->getFloat64());
        float y = static_cast<float>(args[1]->getFloat64());
        float w = static_cast<float>(args[2]->getFloat64());
        float h = static_cast<float>(args[3]->getFloat64());

        auto result = choc::value::createObject("Rect");
        result.setMember("left", x);
        result.setMember("top", y);
        result.setMember("right", x + w);
        result.setMember("bottom", y + h);
        return result;
    });

    // Widget property accessors
    jsCtx.registerFunction("_widget_getBounds", [getWidgetIdArg](choc::javascript::ArgumentList args) -> choc::value::Value {
        if (args.size() < 1) return {};
        int id = getWidgetIdArg(*args[0]);
        Widget* widget = (id >= 0) ? getWidgetById(id) : nullptr;
        if (!widget) return {};

        const Rect& r = widget->bounds();
        auto result = choc::value::createObject("Rect");
        result.setMember("left", r.left);
        result.setMember("top", r.top);
        result.setMember("right", r.right);
        result.setMember("bottom", r.bottom);
        result.setMember("width", r.width());
        result.setMember("height", r.height());
        return result;
    });

    jsCtx.registerFunction("_widget_setBounds", [getWidgetIdArg](choc::javascript::ArgumentList args) -> choc::value::Value {
        if (args.size() < 5) return {};
        int id = getWidgetIdArg(*args[0]);
        Widget* widget = (id >= 0) ? getWidgetById(id) : nullptr;
        if (!widget) return {};

        float x = static_cast<float>(args[1]->getFloat64());
        float y = static_cast<float>(args[2]->getFloat64());
        float w = static_cast<float>(args[3]->getFloat64());
        float h = static_cast<float>(args[4]->getFloat64());
        widget->setBounds(Rect(x, y, x + w, y + h));
        return {};
    });

    jsCtx.registerFunction("_widget_getTag", [getWidgetIdArg](choc::javascript::ArgumentList args) -> choc::value::Value {
        if (args.size() < 1) return choc::value::Value(-1);
        int id = getWidgetIdArg(*args[0]);
        Widget* widget = (id >= 0) ? getWidgetById(id) : nullptr;
        if (!widget) return choc::value::Value(-1);
        return choc::value::Value(static_cast<int>(widget->tag()));
    });

    jsCtx.registerFunction("_widget_setTag", [getWidgetIdArg](choc::javascript::ArgumentList args) -> choc::value::Value {
        if (args.size() < 2) return {};
        int id = getWidgetIdArg(*args[0]);
        int tag = getWidgetIdArg(*args[1]);  // Tag is also a number
        Widget* widget = (id >= 0) ? getWidgetById(id) : nullptr;
        if (widget) widget->setTag(tag);
        return {};
    });

    jsCtx.registerFunction("_widget_getName", [getWidgetIdArg](choc::javascript::ArgumentList args) -> choc::value::Value {
        if (args.size() < 1) return choc::value::Value("");
        int id = getWidgetIdArg(*args[0]);
        Widget* widget = (id >= 0) ? getWidgetById(id) : nullptr;
        if (!widget) return choc::value::Value("");
        return choc::value::Value(std::string(widget->name()));
    });

    jsCtx.registerFunction("_widget_setName", [getWidgetIdArg](choc::javascript::ArgumentList args) -> choc::value::Value {
        if (args.size() < 2 || !args[1]->isString()) return {};
        int id = getWidgetIdArg(*args[0]);
        Widget* widget = (id >= 0) ? getWidgetById(id) : nullptr;
        if (widget) widget->setName(args[1]->getString());
        return {};
    });

    jsCtx.registerFunction("_widget_isHidden", [getWidgetIdArg](choc::javascript::ArgumentList args) -> choc::value::Value {
        if (args.size() < 1) return choc::value::Value(false);
        int id = getWidgetIdArg(*args[0]);
        Widget* widget = (id >= 0) ? getWidgetById(id) : nullptr;
        return choc::value::Value(widget ? widget->isHidden() : false);
    });

    jsCtx.registerFunction("_widget_setHidden", [getWidgetIdArg](choc::javascript::ArgumentList args) -> choc::value::Value {
        if (args.size() < 2) return {};
        int id = getWidgetIdArg(*args[0]);
        Widget* widget = (id >= 0) ? getWidgetById(id) : nullptr;
        if (widget) widget->setHidden(args[1]->getBool());
        return {};
    });

    jsCtx.registerFunction("_widget_isDisabled", [getWidgetIdArg](choc::javascript::ArgumentList args) -> choc::value::Value {
        if (args.size() < 1) return choc::value::Value(false);
        int id = getWidgetIdArg(*args[0]);
        Widget* widget = (id >= 0) ? getWidgetById(id) : nullptr;
        return choc::value::Value(widget ? widget->isDisabled() : false);
    });

    jsCtx.registerFunction("_widget_setDisabled", [getWidgetIdArg](choc::javascript::ArgumentList args) -> choc::value::Value {
        if (args.size() < 2) return {};
        int id = getWidgetIdArg(*args[0]);
        Widget* widget = (id >= 0) ? getWidgetById(id) : nullptr;
        if (widget) widget->setDisabled(args[1]->getBool());
        return {};
    });

    jsCtx.registerFunction("_widget_setDirty", [getWidgetIdArg](choc::javascript::ArgumentList args) -> choc::value::Value {
        if (args.size() < 1) return {};
        int id = getWidgetIdArg(*args[0]);
        Widget* widget = (id >= 0) ? getWidgetById(id) : nullptr;
        if (widget) widget->setDirty();
        return {};
    });

    // Parameter widget value access
    jsCtx.registerFunction("_widget_getValue", [getWidgetIdArg](choc::javascript::ArgumentList args) -> choc::value::Value {
        if (args.size() < 1) return choc::value::Value(0.0);
        int id = getWidgetIdArg(*args[0]);
        if (id < 0) return choc::value::Value(0.0);
        Widget* widget = getWidgetById(id);
        auto* paramWidget = dynamic_cast<ParameterWidget*>(widget);
        if (!paramWidget) return choc::value::Value(0.0);
        return choc::value::Value(paramWidget->value());
    });

    jsCtx.registerFunction("_widget_setValue", [getWidgetIdArg](choc::javascript::ArgumentList args) -> choc::value::Value {
        if (args.size() < 2) return {};
        int id = getWidgetIdArg(*args[0]);
        if (id < 0) return {};
        Widget* widget = getWidgetById(id);
        auto* paramWidget = dynamic_cast<ParameterWidget*>(widget);
        if (paramWidget) paramWidget->setValue(args[1]->getFloat64());
        return {};
    });

    jsCtx.registerFunction("_widget_getParamIndex", [getWidgetIdArg](choc::javascript::ArgumentList args) -> choc::value::Value {
        if (args.size() < 1) return choc::value::Value(-1);
        int id = getWidgetIdArg(*args[0]);
        Widget* widget = (id >= 0) ? getWidgetById(id) : nullptr;
        auto* paramWidget = dynamic_cast<ParameterWidget*>(widget);
        if (!paramWidget) return choc::value::Value(-1);
        return choc::value::Value(paramWidget->paramIndex());
    });

    // Style getter - returns object with fgColor, bgColor, frameColor, roundness
    jsCtx.registerFunction("_widget_getStyle", [getWidgetIdArg](choc::javascript::ArgumentList args) -> choc::value::Value {
        if (args.size() < 1) return {};
        int id = getWidgetIdArg(*args[0]);
        Widget* widget = (id >= 0) ? getWidgetById(id) : nullptr;
        if (!widget) return {};

        auto result = choc::value::createObject("Style");

        if (auto* knob = dynamic_cast<VectorKnob*>(widget)) {
            const auto& s = knob->style();
            result.setMember("fgColor", static_cast<int64_t>(s.fgColor));
            result.setMember("bgColor", static_cast<int64_t>(s.bgColor));
            result.setMember("frameColor", static_cast<int64_t>(s.frameColor));
            result.setMember("roundness", s.roundness);
        } else if (auto* slider = dynamic_cast<VectorSlider*>(widget)) {
            const auto& s = slider->style();
            result.setMember("fgColor", static_cast<int64_t>(s.fgColor));
            result.setMember("bgColor", static_cast<int64_t>(s.bgColor));
            result.setMember("frameColor", static_cast<int64_t>(s.frameColor));
            result.setMember("roundness", s.roundness);
        } else if (auto* button = dynamic_cast<VectorButton*>(widget)) {
            const auto& s = button->style();
            result.setMember("fgColor", static_cast<int64_t>(s.fgColor));
            result.setMember("bgColor", static_cast<int64_t>(s.bgColor));
            result.setMember("frameColor", static_cast<int64_t>(s.frameColor));
            result.setMember("roundness", s.roundness);
        } else if (auto* sw = dynamic_cast<VectorSwitch*>(widget)) {
            const auto& s = sw->style();
            result.setMember("fgColor", static_cast<int64_t>(s.fgColor));
            result.setMember("bgColor", static_cast<int64_t>(s.bgColor));
            result.setMember("frameColor", static_cast<int64_t>(s.frameColor));
            result.setMember("roundness", s.roundness);
        }

        return result;
    });

    // Style setter - accepts object with fgColor, bgColor, frameColor, roundness
    jsCtx.registerFunction("_widget_setStyle", [getWidgetIdArg](choc::javascript::ArgumentList args) -> choc::value::Value {
        if (args.size() < 2 || !args[1]->isObject()) return {};
        int id = getWidgetIdArg(*args[0]);
        Widget* widget = (id >= 0) ? getWidgetById(id) : nullptr;
        if (!widget) return {};

        auto styleObj = *args[1];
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
        }

        // Helper to get uint32 color from JS value (handles both int and float)
        auto getColorValue = [](const choc::value::ValueView& v) -> uint32_t {
            if (v.isInt64()) return static_cast<uint32_t>(v.getInt64());
            if (v.isInt()) return static_cast<uint32_t>(v.getInt32());
            if (v.isFloat()) return static_cast<uint32_t>(v.getFloat64());
            return 0;
        };

        // Update with provided values
        if (styleObj.hasObjectMember("fgColor")) {
            style.fgColor = getColorValue(styleObj["fgColor"]);
        }
        if (styleObj.hasObjectMember("bgColor")) {
            style.bgColor = getColorValue(styleObj["bgColor"]);
        }
        if (styleObj.hasObjectMember("frameColor")) {
            style.frameColor = getColorValue(styleObj["frameColor"]);
        }
        if (styleObj.hasObjectMember("roundness")) {
            style.roundness = static_cast<float>(styleObj["roundness"].getFloat64());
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
        }

        return {};
    });

    // Callback registration for onValueChange
    jsCtx.registerFunction("_widget_setOnValueChange", [getWidgetIdArg](choc::javascript::ArgumentList args) -> choc::value::Value {
        if (args.size() < 2) return {};
        int widgetId = getWidgetIdArg(*args[0]);
        if (widgetId < 0) return {};

        if (args[1]->isString()) {
            gWidgetCallbacks[widgetId] = args[1]->getString();
        } else {
            gWidgetCallbacks.erase(widgetId);
        }
        return {};
    });

    // Widget creation
    jsCtx.registerFunction("_widget_createVectorKnob", [](choc::javascript::ArgumentList args) -> choc::value::Value {
        if (!gCurrentWidgetContext || args.size() < 4) return choc::value::Value(-1);

        float x = static_cast<float>(args[0]->getFloat64());
        float y = static_cast<float>(args[1]->getFloat64());
        float w = static_cast<float>(args[2]->getFloat64());
        float h = static_cast<float>(args[3]->getFloat64());
        int paramIdx = args.size() > 4 && args[4]->isInt() ? args[4]->getInt32() : ParameterWidget::kNoParameter;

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

        return choc::value::Value(widgetId);
    });

    jsCtx.registerFunction("_widget_createVectorSlider", [](choc::javascript::ArgumentList args) -> choc::value::Value {
        if (!gCurrentWidgetContext || args.size() < 4) return choc::value::Value(-1);

        float x = static_cast<float>(args[0]->getFloat64());
        float y = static_cast<float>(args[1]->getFloat64());
        float w = static_cast<float>(args[2]->getFloat64());
        float h = static_cast<float>(args[3]->getFloat64());
        int paramIdx = args.size() > 4 && args[4]->isInt() ? args[4]->getInt32() : ParameterWidget::kNoParameter;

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

        return choc::value::Value(widgetId);
    });

    jsCtx.registerFunction("_widget_createVectorButton", [](choc::javascript::ArgumentList args) -> choc::value::Value {
        if (!gCurrentWidgetContext || args.size() < 4) return choc::value::Value(-1);

        float x = static_cast<float>(args[0]->getFloat64());
        float y = static_cast<float>(args[1]->getFloat64());
        float w = static_cast<float>(args[2]->getFloat64());
        float h = static_cast<float>(args[3]->getFloat64());
        std::string label;
        if (args.size() > 4 && args[4]->isString())
            label = args[4]->getString();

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

        return choc::value::Value(widgetId);
    });

    jsCtx.registerFunction("_widget_createVectorSwitch", [](choc::javascript::ArgumentList args) -> choc::value::Value {
        if (!gCurrentWidgetContext || args.size() < 4) return choc::value::Value(-1);

        float x = static_cast<float>(args[0]->getFloat64());
        float y = static_cast<float>(args[1]->getFloat64());
        float w = static_cast<float>(args[2]->getFloat64());
        float h = static_cast<float>(args[3]->getFloat64());
        int paramIdx = args.size() > 4 && args[4]->isInt() ? args[4]->getInt32() : ParameterWidget::kNoParameter;
        int numStates = args.size() > 5 && args[5]->isInt() ? args[5]->getInt32() : 2;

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

        return choc::value::Value(widgetId);
    });

    // Context access
    jsCtx.registerFunction("_widget_getRootId", []([[maybe_unused]] choc::javascript::ArgumentList args) -> choc::value::Value {
        if (!gCurrentWidgetContext) return choc::value::Value(-1);
        Container* root = gCurrentWidgetContext->root();

        // Check if root is already registered
        for (const auto& [id, widget] : gWidgetRegistry) {
            if (widget == root) return choc::value::Value(id);
        }

        return choc::value::Value(registerWidget(root));
    });

    jsCtx.registerFunction("_widget_getByTag", [getWidgetIdArg](choc::javascript::ArgumentList args) -> choc::value::Value {
        if (!gCurrentWidgetContext || args.size() < 1)
            return choc::value::Value(-1);
        int tag = getWidgetIdArg(*args[0]);
        if (tag < 0) return choc::value::Value(-1);

        Widget* widget = gCurrentWidgetContext->widgetWithTag(tag);
        if (!widget) return choc::value::Value(-1);

        // Check if widget is already registered
        for (const auto& [id, w] : gWidgetRegistry) {
            if (w == widget) return choc::value::Value(id);
        }

        return choc::value::Value(registerWidget(widget));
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

// Container wrapper with widget creation methods
class MgfxContainer extends MgfxWidget {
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
