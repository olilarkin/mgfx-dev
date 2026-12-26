#include "mgfx_js_internal.h"
#include "mgfx_motion.h"

#ifdef MGFX_HAS_JS

#include "mgfx_js_fetch.h"
#include "mgfx_js_modules.h"
#include <algorithm>
#include <chrono>
#include <fstream>
#include <format>
#include <iostream>
#include <sstream>

namespace mgfx {
using namespace js_detail;

#if defined(MGFX_HAS_LABSOUND) || defined(__EMSCRIPTEN__)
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

namespace js_detail {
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

} // namespace js_detail

JsContext::Impl::Impl(Window* win, JsEngineType type) : window(win), requestedEngineType(type)
{
    basePath_ = std::filesystem::current_path();
    initContext();
}

JsContext::Impl::Impl(Context* ctx, Window* win, JsEngineType type) : context(ctx), window(win), requestedEngineType(type)
{
    basePath_ = std::filesystem::current_path();
    initContext();
}

JsContext::Impl::~Impl() {
    // Secondary render/event callbacks capture this script instance. Retire
    // their windows before reload or destruction can leave stale callbacks.
    for (auto& entry : jsWindows) {
        if (auto* child = entry.second.get()) child->close();
    }
    if (motionAcquired) motion::release();
}

void JsContext::Impl::initContext()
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
    registerClockBindings();

    // WebGPU bindings (after main preamble so canvas object exists)
    // Pass pointer to resourceManager so it can be accessed when JS runs
    registerWebGPUBindings(*jsContext, window, webgpuRegistry, &resourceManager);
    injectWebGPUPreamble(*jsContext);
#ifdef MGFX_HAS_WEBGL
    if (window) registerWebGLBindings(*jsContext, &currentCanvas, presentWebGL);
#endif
    registerFetchBindings(*jsContext, &resourceManager, &basePath_);
#if defined(MGFX_HAS_LABSOUND) || defined(__EMSCRIPTEN__)
    registerWebAudioBindings(*jsContext);
#endif
}

void JsContext::Impl::registerBindings()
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

    auto consoleMessage = [](std::string_view severity, const char* prefix) {
        return [severity, prefix](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
            std::string message = log::diagnosticSink ? "" : prefix;
            for (size_t i = 0; i < args.size(); ++i) {
                if (i > 0) message += " ";
                if (!args[i].isNullOrUndefined()) message += args[i].toString();
            }
            log::diagnostic(severity, "console", message);
            return c.undefined();
        };
    };
    registerFunc(ctx, "_console_warn", consoleMessage("warning", "[WARN] "));
    registerFunc(ctx, "_console_error", consoleMessage("error", "[ERROR] "));

    // The clock behind performance.now(), where the engine has none of
    // its own. The same clock times the timers and stamps the gamepads.
    registerFunc(ctx, "_performance_now", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
        return c.number(timerNow());
    });

    // Timers - store callback as string to call later
    registerFunc(ctx, "_setTimeout", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value> args) {
        auto callbackName = getArgStr(args, 0);
        auto delay = getArg<double>(args, 1, 0.0);

        Timer timer;
        timer.id = nextTimerId++;
        timer.fireTime = timerNow() + delay;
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
        timer.fireTime = timerNow() + delay;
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

    registerInvalidationBinding();
    registerEventBindings();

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
#ifdef MGFX_HAS_MIDI
    js_detail::registerMidiBindings(*jsContext);
#endif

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

    // Post-processing bindings
    registerPostProcessBindings();

    // Overlay canvas bindings (renders after post-processing)
    registerOverlayCanvasBindings();

    // Frame capture bindings
    registerFrameCaptureBindings();

    // Offscreen 3D texture bindings (WebGPU 3D -> Canvas 2D)
    registerOffscreen3DBindings();

#ifdef MGFX_HAS_IMGUI
    // ImGui bindings for JavaScript
    registerImGuiBindings();
#endif

#ifdef MGFX_HAS_WEBVIEW
    // WebView bindings
    registerWebViewBindings();
#endif
}

const char js_detail::runtimeScript[] = R"JS(
// Logging a cyclic object (e.g. a p5.Table or p5.Image) must not abort a sketch.
const console = (() => {
    function format(value) {
        try {
            return typeof value === 'object' ? JSON.stringify(value) : String(value);
        } catch {
            return '[Unserializable value]';
        }
    }
    const log = (...args) => _console_log(...args.map(format));
    return {
        log, info: log, debug: log,
        warn: (...args) => _console_warn(...args.map(format)),
        error: (...args) => _console_error(...args.map(a => a instanceof Error
            ? String(a) + '\n' + (a.stack || '') : format(a)))
    };
})();

// Live sketch parameters. Presets are applied as each handle is created so
// initialisation and the first frame both observe the requested values.
globalThis.mgfx = globalThis.mgfx || {};
(() => {
    const registry = new Map();
    const states = new Map();
    let previous = new Map();
    let savedParams = new Map();
    let pending = Object.create(null);
    const object = values => {
        if (!values || typeof values !== "object" || Array.isArray(values))
            throw TypeError("Expected a parameter object");
        return values;
    };
    function check(spec, value) {
        if (!Number.isFinite(value) || value < spec.min || value > spec.max)
            throw RangeError("Out of range: " + spec.name);
        return value;
    }
    mgfx.param = (name, {default: initial, min = 0, max = 1}) => {
        if (typeof name !== "string" || !/^[a-zA-Z_][\w.-]*$/.test(name) ||
            registry.has(name) || !Number.isFinite(min) || !Number.isFinite(max) || max <= min)
            throw TypeError("Invalid or duplicate parameter: " + name);
        const spec = {name, min, max, default: initial};
        let current = check(spec, initial);
        if (Object.prototype.hasOwnProperty.call(pending, name)) {
            current = check(spec, pending[name]);
            delete pending[name];
        } else if (savedParams.has(name)) {
            current = Math.max(min, Math.min(max, savedParams.get(name)));
            savedParams.delete(name);
        }
        const handle = Object.freeze({...spec,
            get value() { return current; },
            set value(v) { current = check(spec, v); },
            valueOf() { return current; },
            toJSON() { return current; }
        });
        registry.set(name, handle);
        return handle;
    };
    mgfx.params = {
        visible: true,
        list: () => Array.from(registry.values(), p => ({...p, value: p.value})),
        values: () => Object.fromEntries(Array.from(registry, ([name, p]) => [name, p.value])),
        apply(values) {
            const updates = Object.entries(object(values)).map(([name, v]) => {
                const p = registry.get(name);
                if (!p) throw Error("Unknown parameter: " + name);
                return [p, check(p, v)];
            });
            for (const [p, v] of updates) p.value = v;
        },
        reset() { for (const p of registry.values()) p.value = p.default; }
    };
    globalThis._mgfxPreset = values => { pending = object(values); };
    globalThis._mgfxCheckPreset = () => {
        const unknown = Object.keys(pending);
        if (unknown.length) throw Error("Unknown parameter: " + unknown[0]);
    };
    mgfx.state = (name, init) => {
        if (typeof name !== "string" || !name.length || typeof init !== "function")
            throw TypeError("Expected mgfx.state(name, initializer)");
        if (!states.has(name)) {
            states.set(name, previous.has(name) ? unpack(previous.get(name)) : init());
            previous.delete(name);
        }
        return states.get(name);
    };

    // Only live reload copies data between engines. Use a table of references so
    // particles can share objects and typed views can share their backing store.
    function pack(value) {
        const ids = new Map(), nodes = [];
        function encode(v) {
            if (typeof v === "undefined") return ["undefined"];
            if (typeof v === "number" && (!Number.isFinite(v) || Object.is(v, -0)))
                return [Object.is(v, -0) ? "-0" : String(v)];
            if (v === null || typeof v === "string" || typeof v === "boolean" ||
                typeof v === "number") return v;
            if (ids.has(v)) return [ids.get(v)];
            const id = nodes.length;
            ids.set(v, id);
            nodes.push(null);
            if (v instanceof ArrayBuffer) {
                nodes[id] = ["buffer", _assetBase64(v)];
            } else if (ArrayBuffer.isView(v)) {
                const type = Object.prototype.toString.call(v).slice(8, -1);
                if (type !== "DataView" && !globalThis[type]?.BYTES_PER_ELEMENT)
                    throw TypeError("Unknown typed array");
                nodes[id] = ["view", type, encode(v.buffer), v.byteOffset,
                             v instanceof DataView ? v.byteLength : v.length];
            } else if (Array.isArray(v) || (typeof v === "object" &&
                       [Object.prototype, null].includes(Object.getPrototypeOf(v)))) {
                const kind = Array.isArray(v) ? "array" : Object.getPrototypeOf(v) ? "object" : "dict";
                nodes[id] = [kind, Object.keys(v).map(k => [k, encode(v[k])]),
                             kind === "array" ? v.length : 0];
            } else {
                throw TypeError("Expected plain data or a typed array");
            }
            return [id];
        }
        return [encode(value), nodes];
    }
    function unpack([root, nodes]) {
        const objects = [];
        function decode(v) {
            if (!Array.isArray(v)) return v;
            const [id] = v;
            if (typeof id === "string") return id === "undefined" ? undefined : Number(id);
            if (objects[id] !== undefined) return objects[id];
            const [kind, data, extra, offset, length] = nodes[id];
            if (kind === "buffer") return objects[id] = _assetBase64(data);
            if (kind === "view")
                return objects[id] = new globalThis[data](decode(extra), offset, length);
            const out = objects[id] = kind === "array" ? new Array(extra) :
                                      kind === "dict" ? Object.create(null) : {};
            for (const [k, item] of data) {
                Object.defineProperty(out, k, {value: decode(item), writable: true,
                                             enumerable: true, configurable: true});
            }
            return out;
        }
        return decode(root);
    }
    globalThis._mgfxSaveLive = () => {
        const saved = [];
        for (const [name, value] of states) {
            try { saved.push([name, pack(value)]); }
            catch (e) { console.warn("Resetting mgfx.state " + name + " on reload: " + e); }
        }
        return JSON.stringify({params: mgfx.params.values(), states: saved});
    };
    globalThis._mgfxRestoreLive = ({params, states}) => {
        savedParams = new Map(Object.entries(params));
        previous = new Map(states);
    };
)JS"
R"JS(
    globalThis._mgfxDrawParams = () => {
        if (!mgfx.params.visible || !registry.size || typeof imgui === "undefined") return;
        if (imgui.begin("Parameters")) {
            for (const p of registry.values()) {
                const v = imgui.sliderFloat(p.name, p.value, p.min, p.max);
                p.value = Math.max(p.min, Math.min(p.max, v));
            }
            if (imgui.button("Reset")) mgfx.params.reset();
        }
        imgui.end();
    };
})();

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

)JS";

void JsContext::Impl::injectPreamble()
{
    // Evaluate once so all wrappers share the same script scope and line numbers.
    static const std::string preamble = [] {
        std::string source;
        source.reserve(128 * 1024);
        source += js_detail::runtimeScript;
        source += js_detail::invalidationScript;
        source += js_detail::eventsScript;
        source += js_detail::windowScript;
        source += js_detail::stylesScript;
        source += js_detail::imagesScript;
        source += js_detail::audioScript;
        source += js_detail::pathsScript;
        source += js_detail::svgScript;
        source += js_detail::canvasScript;
        source += js_detail::menuScript;
        source += js_detail::paragraphScript;
        source += js_detail::fontsScript;
        source += js_detail::inputScript;
        source += js_detail::windowsScript;
        source += js_detail::effectsScript;
        source += js_detail::gamepadScript;
        source += js_detail::motionScript;
#ifdef MGFX_HAS_MIDI
        source += js_detail::midiScript;
#endif
        return source;
    }();

    try {
        jsContext->eval(preamble);
    } catch (const std::exception& e) {
        mgfx::log::error("JS preamble error: {}", e.what());
    }
}

// Runs a script callback. eval() does not throw for an error in the
// script: it leaves the exception on the context, to be reported here.
void JsContext::Impl::evalCallback(const std::string& code)
{
    jsContext->eval(code);
    if (jsContext->hasException()) {
        reportError(jsContext->getExceptionMessage());
        jsContext->clearException();
    }
}

void JsContext::Impl::reportError(const std::string& message, const std::string& stack)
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
    if (impl_ && impl_->window && impl_->postProcessPipeline &&
        impl_->window->postProcessPipeline() == impl_->postProcessPipeline.get()) {
        impl_->window->setPostProcessPipeline(nullptr);
    }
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
    impl_->moduleFiles_ = {fullPath};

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
            [moduleDir, impl = impl_.get()](std::string_view specifier) {
                return resolveModule(moduleDir, specifier, [impl](const std::filesystem::path& file) {
                    impl->moduleFiles_.push_back(file);
                    return readFile(file);
                });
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

const std::vector<std::filesystem::path>& JsContext::moduleFiles() const
{
    return impl_->moduleFiles_;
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

bool JsContext::evaluateString(const std::string& code, std::string& result)
{
    try {
        auto value = impl_->jsContext->eval(code);
        if (!impl_->jsContext->hasException()) result = value.toString();
        if (!impl_->jsContext->hasException()) return true;
        impl_->reportError(impl_->jsContext->getExceptionMessage());
        impl_->jsContext->clearException();
    } catch (const std::exception& e) {
        impl_->reportError(e.what());
    }
    return false;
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
        win->setPostProcessPipeline(nullptr);
    }

    // Recreate context
    auto clock = impl_->clock;
    impl_ = std::make_unique<Impl>(context, win);
    impl_->clock = std::move(clock);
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

void JsContext::processAnimationFrame(double timestamp)
{
    std::lock_guard<std::recursive_mutex> lock(impl_->jsMutex);

    impl_->dispatchMotion();

    // Process all pending animation frame callbacks
    auto callbacks = std::move(impl_->animationFrameCallbacks);
    impl_->animationFrameCallbacks.clear();

    for (auto& cb : callbacks) {
        if (cb.cancelled) continue;

        try {
            auto code = std::format("{}({})", cb.callback, timestamp);
            impl_->evalCallback(code);
        } catch (const std::exception& e) {
            impl_->reportError(e.what());
        }
    }
    impl_->webgpuRegistry.finishFrame(impl_->window);
#ifdef MGFX_HAS_WEBGL
    if (impl_->presentWebGL && impl_->currentCanvas) impl_->evalCallback("_presentWebGL()");
#endif
}

void JsContext::setVirtualTime(double milliseconds)
{
    std::lock_guard<std::recursive_mutex> lock(impl_->jsMutex);
    impl_->virtualTime = milliseconds;
    impl_->updateMotionSensors();
}

void JsContext::processTimers()
{
    std::lock_guard<std::recursive_mutex> lock(impl_->jsMutex);

    double now = impl_->timerNow();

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

bool JsContext::isWebGPUModeActive() const
{
    const auto& registry = impl_->webgpuRegistry;
    return registry.surfaceConfigured || std::any_of(registry.canvasTargets.begin(), registry.canvasTargets.end(),
        [](const auto& target) { return !target.expired(); });
}

} // namespace mgfx

#endif // MGFX_HAS_JS
