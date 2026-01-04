// MGFX Web Module
// Provides Emscripten bindings for browser-based MGFX editor
//
// This module exposes MGFX's JavaScript context to browser JavaScript via embind,
// allowing a React/web app to control the MGFX runtime.
//
// Supports both Graphite (WebGPU) and Ganesh (WebGL) backends.

#include <mgfx.h>
#include <mgfx_skia.h>
#include <SDL3/SDL.h>

#ifdef __EMSCRIPTEN__

#include <emscripten.h>
#include <emscripten/bind.h>
#include <emscripten/html5.h>

#ifdef MGFX_HAS_JS
#include <mgfx_js.h>
#include <mgfx_canvas.h>
#include <mgfx_resources.h>
#endif

#include <include/core/SkCanvas.h>

#include <memory>
#include <string>
#include <chrono>
#include <functional>

namespace {

// Global state for the web module
struct WebState {
    std::unique_ptr<mgfx::Context> ctx;
    mgfx::Window* window = nullptr;
    std::unique_ptr<mgfx::SkiaBackend> skiaBackend;

#ifdef MGFX_HAS_JS
    std::unique_ptr<mgfx::JsContext> jsCtx;
    std::unique_ptr<mgfx::ResourceManager> resources;
#endif

    std::string lastError;
    std::string canvasSelector;  // Store canvas selector for SDL hint
    std::function<void(const std::string&, const std::string&)> errorCallback;

    std::chrono::steady_clock::time_point startTime;
    bool initialized = false;
    bool running = false;
};

WebState g_state;

// Render callback for Skia
void renderCallback(SkCanvas* skCanvas) {
#ifdef MGFX_HAS_JS
    if (!g_state.jsCtx) return;

    // Apply display scale so JS draws in logical coordinates
    // but output is at physical pixel resolution (HiDPI sharp)
    float scale = g_state.window ? g_state.window->displayScale() : 1.0f;
    skCanvas->save();
    skCanvas->scale(scale, scale);

    mgfx::Canvas2D canvas(skCanvas);
    g_state.jsCtx->setCurrentCanvas(&canvas);

    auto now = std::chrono::steady_clock::now();
    double timestamp = std::chrono::duration<double, std::milli>(now - g_state.startTime).count();

    g_state.jsCtx->processTimers();
    g_state.jsCtx->processAnimationFrame(timestamp);

    g_state.jsCtx->setCurrentCanvas(nullptr);
    skCanvas->restore();
#endif
}

// Process SDL events and dispatch to JS
void processEvents() {
    if (!g_state.window) return;

    SDL_Event sdlEvent;
    while (SDL_PollEvent(&sdlEvent)) {
        mgfx::Event event = {};
        event.timestamp = sdlEvent.common.timestamp;
        bool shouldDispatch = true;

        // Note: SDL3 Emscripten already converts mouse coordinates from CSS space
        // to window/logical space (see SDL_emscriptenevents.c Emscripten_UpdateMouseFromEvent).
        // No additional scaling is needed here.

        switch (sdlEvent.type) {
            case SDL_EVENT_MOUSE_MOTION:
                event.type = mgfx::Event::Type::MouseMotion;
                event.motion.mouseID = sdlEvent.motion.which;
                event.motion.state = static_cast<mgfx::MouseButton>(sdlEvent.motion.state);
                event.motion.x = sdlEvent.motion.x;
                event.motion.y = sdlEvent.motion.y;
                event.motion.xrel = sdlEvent.motion.xrel;
                event.motion.yrel = sdlEvent.motion.yrel;
                break;

            case SDL_EVENT_MOUSE_BUTTON_DOWN:
            case SDL_EVENT_MOUSE_BUTTON_UP:
                event.type = (sdlEvent.type == SDL_EVENT_MOUSE_BUTTON_DOWN)
                    ? mgfx::Event::Type::MouseButtonDown
                    : mgfx::Event::Type::MouseButtonUp;
                event.button.mouseID = sdlEvent.button.which;
                event.button.button = sdlEvent.button.button;
                event.button.down = sdlEvent.button.down;
                event.button.clicks = sdlEvent.button.clicks;
                event.button.x = sdlEvent.button.x;
                event.button.y = sdlEvent.button.y;
                break;

            case SDL_EVENT_MOUSE_WHEEL:
                event.type = mgfx::Event::Type::MouseWheel;
                event.wheel.mouseID = sdlEvent.wheel.which;
                event.wheel.x = sdlEvent.wheel.x;
                event.wheel.y = sdlEvent.wheel.y;
                event.wheel.mouseX = sdlEvent.wheel.mouse_x;
                event.wheel.mouseY = sdlEvent.wheel.mouse_y;
                event.wheel.flipped = (sdlEvent.wheel.direction == SDL_MOUSEWHEEL_FLIPPED);
                break;

            case SDL_EVENT_KEY_DOWN:
            case SDL_EVENT_KEY_UP:
                event.type = (sdlEvent.type == SDL_EVENT_KEY_DOWN)
                    ? mgfx::Event::Type::KeyDown
                    : mgfx::Event::Type::KeyUp;
                event.key.keyboardID = sdlEvent.key.which;
                event.key.scancode = sdlEvent.key.scancode;
                event.key.keycode = sdlEvent.key.key;
                event.key.mod = static_cast<mgfx::KeyMod>(sdlEvent.key.mod);
                event.key.raw = sdlEvent.key.raw;
                event.key.down = sdlEvent.key.down;
                event.key.repeat = sdlEvent.key.repeat;
                break;

            case SDL_EVENT_WINDOW_MOUSE_ENTER:
                event.type = mgfx::Event::Type::WindowMouseEnter;
                break;

            case SDL_EVENT_WINDOW_MOUSE_LEAVE:
                event.type = mgfx::Event::Type::WindowMouseLeave;
                break;

            default:
                shouldDispatch = false;
                break;
        }

        // Dispatch to JS via window's event callback
        if (shouldDispatch) {
            g_state.window->dispatchEvent(event);
        }
    }
}

// Main loop callback for Emscripten
void mainLoop() {
    if (!g_state.initialized || !g_state.running) return;

    // Process SDL events and dispatch to JS
    processEvents();

    if (g_state.skiaBackend) {
        // Render one frame using the Skia backend
        g_state.skiaBackend->renderFrame(renderCallback);
    }
}

} // anonymous namespace

// Initialize the MGFX context with a canvas
bool mgfx_init(int width, int height, const std::string& canvasSelector) {
    if (g_state.initialized) {
        g_state.lastError = "Already initialized";
        return false;
    }

    try {
        // Store canvas selector (must persist for SDL hint)
        g_state.canvasSelector = canvasSelector.empty() ? "#canvas" : canvasSelector;

        // Configure MGFX
        mgfx::Config config;
        config.title = "MGFX Web";
        config.width = width;
        config.height = height;
        config.resizable = true;
        config.canvasSelector = g_state.canvasSelector.c_str();

        // Create context (SDL will create canvas in Emscripten)
        g_state.ctx = std::make_unique<mgfx::Context>(config);
        g_state.window = g_state.ctx->windows()[0];

        // Create Skia backend (auto-selects Graphite or Ganesh based on build)
        g_state.skiaBackend = mgfx::SkiaBackend::Create(*g_state.ctx, g_state.window);
        if (!g_state.skiaBackend) {
            g_state.lastError = "Failed to create Skia backend";
            fprintf(stderr, "MGFX Web: %s\n", g_state.lastError.c_str());
            return false;
        }
        fprintf(stderr, "MGFX Web: Using %s backend\n", g_state.skiaBackend->backendName());

#ifdef MGFX_HAS_JS
        // Create JavaScript context
        g_state.jsCtx = std::make_unique<mgfx::JsContext>(g_state.window);

        // Create resource manager (empty base path - resources will be registered manually)
        g_state.resources = std::make_unique<mgfx::ResourceManager>("");
        g_state.jsCtx->setResourceManager(g_state.resources.get());

        // Set error callback
        g_state.jsCtx->setErrorCallback([](const std::string& message, const std::string& stack) {
            g_state.lastError = message;
            if (g_state.errorCallback) {
                g_state.errorCallback(message, stack);
            }
        });

        // Set up event forwarding
        g_state.window->setEventCallback([](const mgfx::Event& event) {
            if (g_state.jsCtx) {
                g_state.jsCtx->dispatchEvent(event);
            }
        });
#endif

        g_state.startTime = std::chrono::steady_clock::now();
        g_state.initialized = true;
        return true;

    } catch (const std::exception& e) {
        g_state.lastError = e.what();
        return false;
    }
}

// Shutdown MGFX
void mgfx_shutdown() {
    g_state.running = false;

#ifdef MGFX_HAS_JS
    g_state.jsCtx.reset();
    g_state.resources.reset();
#endif

    // Destroy Skia backend before context
    g_state.skiaBackend.reset();
    g_state.window = nullptr;
    g_state.ctx.reset();
    g_state.initialized = false;
}

// Start the main loop
void mgfx_run() {
    if (!g_state.initialized) return;

    g_state.running = true;

    // Use Emscripten's main loop
    emscripten_set_main_loop(mainLoop, 0, 0);
}

// Stop the main loop
void mgfx_stop() {
    g_state.running = false;
    emscripten_cancel_main_loop();
}

// Load a script from string
bool mgfx_loadScript(const std::string& code, const std::string& filename) {
#ifdef MGFX_HAS_JS
    if (!g_state.jsCtx) {
        g_state.lastError = "Not initialized";
        return false;
    }

    return g_state.jsCtx->executeScript(code, filename);
#else
    g_state.lastError = "JavaScript support not enabled";
    return false;
#endif
}

// Reload the JavaScript context (clears state, keeps resources)
void mgfx_reload() {
#ifdef MGFX_HAS_JS
    if (g_state.jsCtx) {
        g_state.jsCtx->reload();
    }
#endif
}

// Get the last error message
std::string mgfx_getLastError() {
    return g_state.lastError;
}

// Check if initialized
bool mgfx_isInitialized() {
    return g_state.initialized;
}

// Check if running
bool mgfx_isRunning() {
    return g_state.running;
}

// Get canvas dimensions
int mgfx_getWidth() {
    if (g_state.window) {
        return g_state.window->width();
    }
    return 0;
}

int mgfx_getHeight() {
    if (g_state.window) {
        return g_state.window->height();
    }
    return 0;
}

// Handle resize (call after changing canvas size via DOM/CSS)
void mgfx_resize(int width, int height) {
    if (!g_state.window) return;

    SDL_Window* sdlWindow = g_state.window->sdlWindow();
    if (sdlWindow) {
        // Notify SDL of the new size - this syncs SDL's internal state with the canvas
        SDL_SetWindowSize(sdlWindow, width, height);
    }

    // Notify the Skia backend to recreate surfaces
    if (g_state.skiaBackend) {
        g_state.skiaBackend->handleResize(width, height);
    }
}

// Register a resource (image/font) from browser memory
bool mgfx_registerResource(const std::string& path, uintptr_t dataPtr, size_t dataSize) {
#ifdef MGFX_HAS_JS
    if (!g_state.resources) {
        g_state.lastError = "Not initialized";
        return false;
    }

    // TODO: Implement resource registration from browser memory
    // This will need to copy data from browser ArrayBuffer to MGFX ResourceManager
    g_state.lastError = "Resource registration not yet implemented";
    return false;
#else
    g_state.lastError = "JavaScript support not enabled";
    return false;
#endif
}

// Unregister a resource
void mgfx_unregisterResource(const std::string& path) {
#ifdef MGFX_HAS_JS
    if (g_state.resources) {
        // TODO: Implement resource unregistration
    }
#endif
}

// Emscripten bindings
EMSCRIPTEN_BINDINGS(mgfx_web) {
    emscripten::function("init", &mgfx_init);
    emscripten::function("shutdown", &mgfx_shutdown);
    emscripten::function("run", &mgfx_run);
    emscripten::function("stop", &mgfx_stop);
    emscripten::function("loadScript", &mgfx_loadScript);
    emscripten::function("reload", &mgfx_reload);
    emscripten::function("getLastError", &mgfx_getLastError);
    emscripten::function("isInitialized", &mgfx_isInitialized);
    emscripten::function("isRunning", &mgfx_isRunning);
    emscripten::function("getWidth", &mgfx_getWidth);
    emscripten::function("getHeight", &mgfx_getHeight);
    emscripten::function("resize", &mgfx_resize);
    emscripten::function("registerResource", &mgfx_registerResource);
    emscripten::function("unregisterResource", &mgfx_unregisterResource);
}

#endif // __EMSCRIPTEN__
