// MGFX browser runtime
//
// Runs MGFX JavaScript UIs (the same scripts js_canvas_demo runs natively) in a
// web page: Skia Graphite on the browser's WebGPU, drawing into a <canvas>.
// Built as mgfx.js + mgfx.wasm and driven from the page through embind:
//
//   const mgfx = await MgfxModule();            // resolves once a GPU device is ready
//   mgfx.init(800, 600, '#canvas');
//   mgfx.writeFile('logo.png', bytes);          // project files: scripts, images, fonts
//   mgfx.loadScript(source, 'main.js');         // entry module; may import other files
//   mgfx.run();
//
// Project files live under /project in the module's in-memory filesystem. As in
// js_canvas_demo, the entry module's directory is the base for its imports and
// for the resources (images, fonts, sounds, shaders) it loads.
//
// The page owns the main loop: run() registers a requestAnimationFrame callback
// that calls Context::runFrame(). Nothing here blocks, so no Asyncify is needed;
// the WebGPU device is acquired by tools/wasm/mgfx_pre.js before the module is ready.

#include <mgfx/mgfx.h>

#ifdef __EMSCRIPTEN__

#include <emscripten.h>
#include <emscripten/bind.h>
#include <emscripten/html5.h>

#include <mgfx/mgfx_canvas.h>
#include <mgfx/mgfx_js.h>
#include <mgfx/mgfx_resources.h>
#include <mgfx/mgfx_widget_context.h>

#include <SDL3/SDL_hints.h>
#include <SDL3/SDL_keycode.h>
#include <include/core/SkCanvas.h>

#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <system_error>

namespace {

const char* const kProjectDir = "/project";

struct WebState {
    std::unique_ptr<mgfx::Context> ctx;
    mgfx::WindowRef window;

    // Per-script state, rebuilt on every load so a reload starts clean
    std::unique_ptr<mgfx::JsContext> jsCtx;
    std::unique_ptr<mgfx::ResourceManager> resources;
    std::unique_ptr<mgfx::WidgetContext> widgets;

    std::string canvasSelector = "#canvas";  // must outlive Config::canvasSelector
    std::string entryModule;                 // path of the loaded entry module, relative to /project
    std::string lastError;
    emscripten::val errorCallback = emscripten::val::undefined();
    emscripten::val windowSizeCallback = emscripten::val::undefined();

    // The window size that was last looked at (see checkWindowSize)
    int knownWidth = 0;
    int knownHeight = 0;

    std::chrono::steady_clock::time_point startTime;
    bool running = false;
};

WebState g_state;

void reportError(const std::string& message, const std::string& stack = {}) {
    g_state.lastError = message;
    if (g_state.errorCallback.typeOf().as<std::string>() == "function") {
        g_state.errorCallback(message, stack);
    } else {
        emscripten_log(EM_LOG_ERROR, "MGFX: %s%s%s", message.c_str(), stack.empty() ? "" : "\n",
                       stack.c_str());
    }
}

// Resolve a project-relative path and refuse anything that escapes /project.
bool projectPath(const std::string& path, std::filesystem::path& out) {
    std::filesystem::path relative = std::filesystem::path(path).relative_path().lexically_normal();
    if (relative.empty() || *relative.begin() == "..") {
        reportError("Invalid project path: " + path);
        return false;
    }
    out = std::filesystem::path(kProjectDir) / relative;
    return true;
}

bool writeProjectFile(const std::string& path, const char* data, size_t size) {
    std::filesystem::path fullPath;
    if (!projectPath(path, fullPath)) return false;

    std::error_code ec;
    std::filesystem::create_directories(fullPath.parent_path(), ec);
    std::ofstream file(fullPath, std::ios::binary | std::ios::trunc);
    if (!file || !file.write(data, static_cast<std::streamsize>(size))) {
        reportError("Failed to write " + fullPath.string());
        return false;
    }
    file.close();

    // Drop any cached decode of the previous contents
    if (g_state.resources) {
        g_state.resources->clearCache();
    }
    return true;
}

mgfx::Modifiers modifiersOf(mgfx::KeyMod mod) {
    mgfx::Modifiers mods;
    mods.shift = !!(mod & mgfx::KeyMod::Shift);
    mods.ctrl = !!(mod & mgfx::KeyMod::Ctrl);
    mods.alt = !!(mod & mgfx::KeyMod::Alt);
    mods.gui = !!(mod & mgfx::KeyMod::Gui);
    return mods;
}

mgfx::WidgetKey widgetKeyOf(int32_t keycode) {
    switch (keycode) {
        case SDLK_TAB: return mgfx::WidgetKey::Tab;
        case SDLK_RETURN: return mgfx::WidgetKey::Enter;
        case SDLK_SPACE: return mgfx::WidgetKey::Space;
        case SDLK_ESCAPE: return mgfx::WidgetKey::Escape;
        case SDLK_UP: return mgfx::WidgetKey::Up;
        case SDLK_DOWN: return mgfx::WidgetKey::Down;
        case SDLK_LEFT: return mgfx::WidgetKey::Left;
        case SDLK_RIGHT: return mgfx::WidgetKey::Right;
        case SDLK_HOME: return mgfx::WidgetKey::Home;
        case SDLK_END: return mgfx::WidgetKey::End;
        case SDLK_PAGEUP: return mgfx::WidgetKey::PageUp;
        case SDLK_PAGEDOWN: return mgfx::WidgetKey::PageDown;
        default: return mgfx::WidgetKey::Unknown;
    }
}

void onEvent(const mgfx::Event& event) {
    if (g_state.widgets) {
        mgfx::WidgetContext& widgets = *g_state.widgets;
        switch (event.type) {
            case mgfx::Event::Type::MouseMotion:
                widgets.dispatchMouseMove(event.motion.x, event.motion.y, mgfx::Modifiers{});
                break;
            case mgfx::Event::Type::MouseButtonDown:
                widgets.dispatchMouseDown(
                    event.button.x, event.button.y,
                    static_cast<mgfx::MouseButton>(1 << (event.button.button - 1)), mgfx::Modifiers{});
                break;
            case mgfx::Event::Type::MouseButtonUp:
                widgets.dispatchMouseUp(
                    event.button.x, event.button.y,
                    static_cast<mgfx::MouseButton>(1 << (event.button.button - 1)), mgfx::Modifiers{});
                break;
            case mgfx::Event::Type::MouseWheel:
                widgets.dispatchMouseWheel(event.wheel.mouseX, event.wheel.mouseY, event.wheel.x,
                                           event.wheel.y, mgfx::Modifiers{});
                break;
            case mgfx::Event::Type::KeyDown:
                widgets.dispatchKeyDown(widgetKeyOf(event.key.keycode), modifiersOf(event.key.mod));
                break;
            case mgfx::Event::Type::KeyUp:
                widgets.dispatchKeyUp(widgetKeyOf(event.key.keycode), modifiersOf(event.key.mod));
                break;
            default:
                break;
        }
    }

    if (g_state.jsCtx) {
        g_state.jsCtx->dispatchEvent(event);
    }
}

double scriptTime() {
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() -
                                                     g_state.startTime).count();
}

void onRender(SkCanvas* skCanvas) {
    if (!g_state.jsCtx) {
        skCanvas->clear(SkColorSetRGB(0x1a, 0x1a, 0x2e));
        return;
    }
    mgfx::JsContext& js = *g_state.jsCtx;

    // A script drawing with the WebGPU bindings renders from its own callbacks
    if (js.isWebGPUModeActive()) {
        js.processTimers();
        js.processAnimationFrame(scriptTime());
        return;
    }

    // Scripts draw in logical (CSS) pixels; the surface is in device pixels
    const float scale = g_state.window->effectiveScale();
    skCanvas->save();
    skCanvas->scale(scale, scale);

    mgfx::Canvas2D canvas(skCanvas);
    js.setCurrentCanvas(&canvas);
    js.processTimers();
    js.processAnimationFrame(scriptTime());
    if (g_state.widgets) {
        g_state.widgets->drawAll(canvas);
    }
    js.setCurrentCanvas(nullptr);

    skCanvas->restore();
}

// Drawn after post-processing: HUD elements the effects should not touch
void onOverlayRender(SkCanvas* skCanvas) {
    if (!g_state.jsCtx) return;

    const float scale = g_state.window->effectiveScale();
    skCanvas->save();
    skCanvas->scale(scale, scale);

    mgfx::Canvas2D canvas(skCanvas);
    g_state.jsCtx->setOverlayCanvas(&canvas);
    g_state.jsCtx->callOverlayRender();
    g_state.jsCtx->setOverlayCanvas(nullptr);

    skCanvas->restore();
}

void unloadScript() {
    if (g_state.window) {
        g_state.window->setAspectRatio(0, 0);
        g_state.window->setPostProcessPipeline(nullptr);
    }
    // The script context refers to the other two: destroy it first
    g_state.jsCtx.reset();
    g_state.widgets.reset();
    g_state.resources.reset();
}

// A script can give its window a size (window.width = ...), which resizes the
// canvas's drawing buffer. The page lays the canvas out, so unless it gives
// the canvas a box of that shape the drawing is stretched over the old one:
// tell it. A size that matches the box is the page's own doing, or SDL
// following the box when the browser window is resized.
void checkWindowSize() {
    if (!g_state.window) return;

    const int width = g_state.window->width();
    const int height = g_state.window->height();
    if (width == g_state.knownWidth && height == g_state.knownHeight) return;
    g_state.knownWidth = width;
    g_state.knownHeight = height;

    double boxWidth = 0.0;
    double boxHeight = 0.0;
    emscripten_get_element_css_size(g_state.canvasSelector.c_str(), &boxWidth, &boxHeight);
    if (std::abs(boxWidth - width) <= 1.0 && std::abs(boxHeight - height) <= 1.0) return;

    if (g_state.windowSizeCallback.typeOf().as<std::string>() == "function") {
        g_state.windowSizeCallback(width, height);
    }
}

bool loadEntryModule(const std::string& path) {
    if (!g_state.ctx || !g_state.window) {
        reportError("Not initialized");
        return false;
    }
    std::filesystem::path fullPath;
    if (!projectPath(path, fullPath)) return false;

    unloadScript();

    // As in js_canvas_demo, imports and resource paths are relative to the
    // entry module's directory
    const std::filesystem::path baseDir = fullPath.parent_path();
    g_state.jsCtx = std::make_unique<mgfx::JsContext>(g_state.ctx.get(), g_state.window);
    g_state.jsCtx->setBasePath(baseDir);
    g_state.resources = std::make_unique<mgfx::ResourceManager>(baseDir.string());
    g_state.jsCtx->setResourceManager(g_state.resources.get());
    g_state.widgets = std::make_unique<mgfx::WidgetContext>(g_state.window);
    mgfx::registerWidgetBindings(*g_state.jsCtx, *g_state.widgets);
    g_state.jsCtx->setErrorCallback(
        [](const std::string& message, const std::string& stack) { reportError(message, stack); });

    g_state.entryModule = path;
    g_state.startTime = std::chrono::steady_clock::now();
    g_state.lastError.clear();

    const bool loaded = g_state.jsCtx->loadModule(fullPath);

    // Before the first frame, for a script that sizes its window as it starts
    checkWindowSize();

    if (!loaded) {
        if (g_state.lastError.empty()) reportError("Failed to load " + path);
        return false;
    }
    return g_state.lastError.empty();
}

void mainLoop() {
    if (g_state.running && g_state.ctx) {
        g_state.ctx->runFrame();
        if (!g_state.window) {
            g_state.running = false;
            emscripten_cancel_main_loop();
            unloadScript();
            return;
        }
        checkWindowSize();
    }
}

// The canvas has to take the keyboard focus to get key events: make sure it
// can, and that pressing on it gives it the focus.
EM_JS_DEPS(mgfx_web_focus, "$UTF8ToString");
EM_JS(void, mgfxMakeCanvasFocusable, (const char* selector), {
    var canvas = document.querySelector(UTF8ToString(selector));
    if (!canvas || canvas.mgfxFocusOnPress) return;
    canvas.mgfxFocusOnPress = true;
    if (!canvas.hasAttribute('tabindex')) canvas.tabIndex = 0;
    canvas.addEventListener('pointerdown', () => canvas.focus());
});

} // namespace

// Create the context and attach it to a <canvas>. width/height are in CSS pixels.
bool mgfx_init(int width, int height, const std::string& canvasSelector) {
    if (g_state.ctx) {
        reportError("Already initialized");
        return false;
    }

    g_state.canvasSelector = canvasSelector.empty() ? "#canvas" : canvasSelector;

    // Key events are taken from the canvas, not from the whole window (SDL's
    // default, which also stops the browser acting on them): the rest of the
    // page, an editor next to the canvas for example, keeps its keyboard.
    SDL_SetHint(SDL_HINT_EMSCRIPTEN_KEYBOARD_ELEMENT, g_state.canvasSelector.c_str());
    mgfxMakeCanvasFocusable(g_state.canvasSelector.c_str());

    mgfx::Config config;
    config.title = "MGFX";
    config.width = width;
    config.height = height;
    config.resizable = true;
    config.canvasSelector = g_state.canvasSelector.c_str();
#ifdef MGFX_HAS_IMGUI
    config.enableImGui = true;  // for scripts that use the imgui.* API
#endif

    g_state.ctx = mgfx::Context::Create(config);
    if (!g_state.ctx || g_state.ctx->windows().empty()) {
        g_state.ctx.reset();
        reportError("Failed to create the MGFX context (is WebGPU available?)");
        return false;
    }
    g_state.window = g_state.ctx->windows()[0];
    g_state.knownWidth = g_state.window->width();
    g_state.knownHeight = g_state.window->height();
    g_state.window->setEventCallback(onEvent);
    g_state.window->setSkiaRenderCallback(onRender);
    g_state.window->setOverlayRenderCallback(onOverlayRender);
#ifdef MGFX_HAS_IMGUI
    g_state.window->setImGuiCallback([]() {
        if (g_state.jsCtx) {
            g_state.jsCtx->callImGuiRender();
        }
    });
#endif

    // The project directory is also the working directory, so res:// paths
    // that are not under the entry module's directory resolve against it.
    std::error_code ec;
    std::filesystem::create_directories(kProjectDir, ec);
    std::filesystem::current_path(kProjectDir, ec);

    g_state.startTime = std::chrono::steady_clock::now();
    g_state.lastError.clear();
    return true;
}

void mgfx_stop() {
    if (!g_state.running) return;
    g_state.running = false;
    emscripten_cancel_main_loop();
}

void mgfx_run() {
    if (!g_state.ctx || !g_state.window || g_state.running) return;
    g_state.running = true;
    // fps 0: requestAnimationFrame. No simulated infinite loop: return to the page.
    emscripten_set_main_loop(mainLoop, 0, false);
}

void mgfx_shutdown() {
    mgfx_stop();
    unloadScript();
    g_state.entryModule.clear();
    g_state.window = nullptr;
    g_state.ctx.reset();
}

// Write the source to /project/<filename> and load it as the entry module.
bool mgfx_loadScript(const std::string& code, const std::string& filename) {
    const std::string name = filename.empty() ? "main.js" : filename;
    if (!writeProjectFile(name, code.data(), code.size())) return false;
    return loadEntryModule(name);
}

// Load an entry module that is already in the project filesystem.
bool mgfx_loadModule(const std::string& path) {
    return loadEntryModule(path);
}

// Re-run the current entry module in a fresh script context.
bool mgfx_reload() {
    if (g_state.entryModule.empty()) return false;
    return loadEntryModule(std::string(g_state.entryModule));
}

// Add or replace a project file. `data` is a string, an ArrayBuffer or a typed array.
bool mgfx_writeFile(const std::string& path, emscripten::val data) {
    if (data.isString()) {
        const std::string text = data.as<std::string>();
        return writeProjectFile(path, text.data(), text.size());
    }

    // View the bytes themselves, whatever the element type of the view
    emscripten::val ArrayBuffer = emscripten::val::global("ArrayBuffer");
    emscripten::val Uint8Array = emscripten::val::global("Uint8Array");
    emscripten::val bytes = emscripten::val::undefined();
    if (data.instanceof(ArrayBuffer)) {
        bytes = Uint8Array.new_(data);
    } else if (ArrayBuffer.call<bool>("isView", data)) {
        bytes = Uint8Array.new_(data["buffer"], data["byteOffset"], data["byteLength"]);
    } else {
        reportError("writeFile: data must be a string, an ArrayBuffer or a typed array");
        return false;
    }

    const size_t size = bytes["length"].as<size_t>();
    std::string buffer(size, '\0');
    emscripten::val heapView(
        emscripten::typed_memory_view(size, reinterpret_cast<unsigned char*>(buffer.data())));
    heapView.call<void>("set", bytes);
    return writeProjectFile(path, buffer.data(), buffer.size());
}

bool mgfx_removeFile(const std::string& path) {
    std::filesystem::path fullPath;
    if (!projectPath(path, fullPath)) return false;
    std::error_code ec;
    std::filesystem::remove_all(fullPath, ec);
    if (g_state.resources) {
        g_state.resources->clearCache();
    }
    return !ec;
}

// Same as writeFile for callers that already copied the bytes into the wasm heap.
bool mgfx_registerResource(const std::string& path, uintptr_t dataPtr, size_t dataSize) {
    return writeProjectFile(path, reinterpret_cast<const char*>(dataPtr), dataSize);
}

void mgfx_unregisterResource(const std::string& path) {
    mgfx_removeFile(path);
}

// Called with (message, stack) for script and runtime errors; pass null to clear.
void mgfx_setErrorCallback(emscripten::val callback) {
    g_state.errorCallback = callback;
}

std::string mgfx_getLastError() {
    return g_state.lastError;
}

bool mgfx_isInitialized() {
    return g_state.ctx != nullptr;
}

bool mgfx_isRunning() {
    return g_state.running;
}

// Logical (CSS pixel) size of the canvas
int mgfx_getWidth() {
    return g_state.window ? g_state.window->width() : 0;
}

int mgfx_getHeight() {
    return g_state.window ? g_state.window->height() : 0;
}

// Resize the canvas, in CSS pixels. Call when the page lays the canvas out at a new size.
void mgfx_resize(int width, int height) {
    if (g_state.window && width > 0 && height > 0) {
        // The page decides: an aspect ratio that the script locked
        // (window.keepAspectRatio) would have SDL alter the size
        g_state.window->setAspectRatio(0, 0);
        g_state.window->setSize(width, height);
        g_state.knownWidth = g_state.window->width();
        g_state.knownHeight = g_state.window->height();
    }
}

// Called with (width, height), in CSS pixels, when the script gives its window
// a size that is not the size of the canvas's box. The canvas's drawing buffer
// has that size already: give the canvas a box of the same shape, or the
// drawing is stretched. If the box cannot be that big, call resize() with the
// size it is. Pass null to clear.
void mgfx_setWindowSizeCallback(emscripten::val callback) {
    g_state.windowSizeCallback = callback;
}

EMSCRIPTEN_BINDINGS(mgfx_web) {
    emscripten::function("init", &mgfx_init);
    emscripten::function("shutdown", &mgfx_shutdown);
    emscripten::function("run", &mgfx_run);
    emscripten::function("stop", &mgfx_stop);
    emscripten::function("loadScript", &mgfx_loadScript);
    emscripten::function("loadModule", &mgfx_loadModule);
    emscripten::function("reload", &mgfx_reload);
    emscripten::function("writeFile", &mgfx_writeFile);
    emscripten::function("removeFile", &mgfx_removeFile);
    emscripten::function("registerResource", &mgfx_registerResource);
    emscripten::function("unregisterResource", &mgfx_unregisterResource);
    emscripten::function("setErrorCallback", &mgfx_setErrorCallback);
    emscripten::function("getLastError", &mgfx_getLastError);
    emscripten::function("isInitialized", &mgfx_isInitialized);
    emscripten::function("isRunning", &mgfx_isRunning);
    emscripten::function("getWidth", &mgfx_getWidth);
    emscripten::function("getHeight", &mgfx_getHeight);
    emscripten::function("resize", &mgfx_resize);
    emscripten::function("setWindowSizeCallback", &mgfx_setWindowSizeCallback);
}

#endif // __EMSCRIPTEN__
