#pragma once

#include "mgfx_js.h"
#ifdef MGFX_HAS_JS

#include "mgfx_js_webgpu.h"
#include "mgfx_log.h"

#include "mgfx_context.h"
#include "mgfx_canvas.h"
#include "mgfx_dialogs.h"
#include "mgfx_resources.h"
#include "mgfx_textinput.h"
#include "mgfx_shader.h"
#include "mgfx_window.h"
#include "include/core/SkImage.h"
#include "include/core/SkShader.h"
#include "include/core/SkSurface.h"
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
#endif
#ifdef MGFX_HAS_SFX
#include "mgfx_sfx.h"
#endif

#include "mgfx_postprocess.h"
#include "mgfx_framecapture.h"
#include "mgfx_offscreen3d.h"
#ifdef MGFX_HAS_WEBVIEW
#include "mgfx_webview.h"
#endif

#include <jsengine/jsengine.h>
#ifdef MGFX_HAS_WEBGL
namespace mgfx { void registerWebGLBindings(jsengine::Context&, Canvas2D**, bool&); }
#endif
#ifdef MGFX_HAS_FILE_WATCHER
#include <choc/platform/choc_FileWatcher.h>
#endif

#include <algorithm>
#include <atomic>
#include <map>
#include <set>
#include <format>
#include <mutex>
#include <optional>
#include <unordered_map>

namespace mgfx {
namespace js_detail {

// Helper functions for extracting arguments from jsengine::Value with defaults
template<typename T>
T getArg(std::span<const jsengine::Value> args, size_t index, T defaultValue);

template<>
inline double getArg(std::span<const jsengine::Value> args, size_t index, double defaultValue) {
    if (index < args.size() && !args[index].isNullOrUndefined())
        return args[index].toNumber();
    return defaultValue;
}

template<>
inline float getArg(std::span<const jsengine::Value> args, size_t index, float defaultValue) {
    if (index < args.size() && !args[index].isNullOrUndefined())
        return static_cast<float>(args[index].toNumber());
    return defaultValue;
}

template<>
inline int getArg(std::span<const jsengine::Value> args, size_t index, int defaultValue) {
    if (index < args.size() && !args[index].isNullOrUndefined())
        return args[index].toInt32();
    return defaultValue;
}

template<>
inline bool getArg(std::span<const jsengine::Value> args, size_t index, bool defaultValue) {
    if (index < args.size() && !args[index].isNullOrUndefined())
        return args[index].toBoolean();
    return defaultValue;
}

template<>
inline std::string getArg(std::span<const jsengine::Value> args, size_t index, std::string defaultValue) {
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

double getCurrentTimeMs();
std::optional<std::string> readFile(const std::filesystem::path& path);

// Each binding module defines its wrappers. injectPreamble assembles them in order.
extern const char runtimeScript[];
extern const char invalidationScript[];
extern const char eventsScript[];
extern const char windowScript[];
extern const char stylesScript[];
extern const char imagesScript[];
extern const char audioScript[];
extern const char pathsScript[];
extern const char svgScript[];
extern const char canvasScript[];
extern const char menuScript[];
extern const char paragraphScript[];
extern const char fontsScript[];
extern const char inputScript[];
extern const char windowsScript[];
extern const char effectsScript[];
extern const char gamepadScript[];
extern const char motionScript[];
#ifdef MGFX_HAS_MIDI
extern const char midiScript[];
void registerMidiBindings(jsengine::Context& ctx);
#endif

} // namespace js_detail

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

// Shared per-context state. Keep destruction order intact when adding bindings.
struct JsContext::Impl {
    std::shared_ptr<BeatClock> clock;
    BeatClock& getBeatClock();
    void registerClockBindings();
    Context* context = nullptr;  // For multi-window support
    WindowRef window;
    Canvas2D* currentCanvas = nullptr;
#ifdef MGFX_HAS_WEBGL
    bool presentWebGL = false;
#endif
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
    std::vector<std::filesystem::path> moduleFiles_;

    // Mutex for thread-safe JS access (JS context is not thread-safe)
    std::recursive_mutex jsMutex;

    // Timer state
    std::optional<double> virtualTime;
    double timerNow() const { return virtualTime ? *virtualTime : js_detail::getCurrentTimeMs(); }
    std::vector<Timer> timers;
    int nextTimerId = 1;

    // Animation frame state
    std::vector<AnimationFrameCallback> animationFrameCallbacks;
    int nextAnimationFrameId = 1;

    // Event listeners (type -> list of callback function names)
    std::map<std::string, std::vector<std::string>> eventListeners;

    // Motion sensors (devicemotion, deviceorientation)
    bool motionAcquired = false;
    bool motionUnavailableSent = false;
    uint64_t motionSequence = 0;
    void updateMotionSensors();
    void dispatchMotion();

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

    // WebGPU object registry (for WebGPU JS bindings)
    WebGPURegistry webgpuRegistry;

    // File watcher for hot reload (macOS only - requires FSEvents)
#ifdef MGFX_HAS_FILE_WATCHER
    std::unique_ptr<choc::file::Watcher> fileWatcher;
    std::atomic<bool> needsReload{false};
#endif

    // Per-instance engine type (avoids reading the process-global default)
    JsEngineType requestedEngineType;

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

#ifdef MGFX_HAS_CAMERA
    // Camera storage struct now used as private data
    struct CameraInfo {
        std::unique_ptr<Camera> camera;
        sk_sp<SkImage> currentFrame;
        int width = 0;
        int height = 0;
    };
#endif

    Impl(Window* win, JsEngineType type = JsEngineType::QuickJS);
    Impl(Context* ctx, Window* win, JsEngineType type = JsEngineType::QuickJS);
    ~Impl();

    void initContext();
    void registerBindings();
    void registerInvalidationBinding();
    void registerEventBindings();
    void registerWindowBindings();
    void cleanupWindowCallbacks(uint32_t id);
    void registerMultiWindowBindings();
    jsengine::Value createPopupMenuObject(jsengine::Context& c, dialogs::PopupMenu* menu);
    void registerPopupMenuBindings();
#ifdef MGFX_HAS_WEBVIEW
    void registerWebViewBindings();
#endif
    void registerCanvasBindings();
    jsengine::Value createPath2DObject(jsengine::Context& c, Path2D* path);
    jsengine::Value createGradientObject(jsengine::Context& c, GradientInfo* gradient);
    jsengine::Value createPatternObject(jsengine::Context& c, PatternInfo* pattern);
    jsengine::Value createShaderObject(jsengine::Context& c, ShaderInfo* shader);
    jsengine::Value createRawShaderObject(jsengine::Context& c, RawShaderInfo* rawShader);
    Path2D* getPath2D(std::span<const jsengine::Value> args);
    void registerPath2DBindings();
    void registerGradientBindings();
    void registerShaderBindings();
#ifdef MGFX_HAS_SKPARAGRAPH
    jsengine::Value createParagraphBuilderObject(jsengine::Context& c, ParagraphBuilder* builder);
    jsengine::Value createParagraphObject(jsengine::Context& c, Paragraph* paragraph);
    void registerParagraphBindings();
#endif
#ifdef MGFX_HAS_CLAY
    void registerClayBindings();
#endif
    jsengine::Value createFrameCaptureObject(jsengine::Context& c, FrameCaptureInfo* info);
    jsengine::Value createOffscreen3DObject(jsengine::Context& c, Offscreen3DInfo* info);
    void registerPostProcessBindings();
    void registerOverlayCanvasBindings();
    void registerOffscreen3DBindings();
#ifdef MGFX_HAS_IMGUI
    void registerImGuiBindings();
#endif
    jsengine::Value createTextInputObject(jsengine::Context& c, TextInput* input);
    void setupTextInputBindings();
    jsengine::Value createImageObject(jsengine::Context& c, ImageInfo* image);
    void registerImageBindings();
    void setupFontEnumerationBindings();
#ifdef MGFX_HAS_SVG
    jsengine::Value createSVGObject(jsengine::Context& c, SVGDocument* doc);
    void registerSVGBindings();
#endif
#ifdef MGFX_HAS_CAMERA
    jsengine::Value createCameraObject(jsengine::Context& c, CameraInfo* info);
    void registerCameraBindings();
#endif
    void registerFrameCaptureBindings();
#ifdef MGFX_HAS_SFX
    jsengine::Value createSoundObject(jsengine::Context& c, SoundEffect* sfx);
    void registerSfxBindings();
#endif
    void registerGamepadBindings();
    void injectPreamble();
    void evalCallback(const std::string& code);
    void reportError(const std::string& message, const std::string& stack = "");
};

} // namespace mgfx

#endif // MGFX_HAS_JS
