#include "mgfx_js_internal.h"

#ifdef MGFX_HAS_JS

#include "include/core/SkCanvas.h"
#include "include/core/SkFont.h"
#include "include/core/SkPaint.h"
#include <SDL3/SDL.h>

namespace mgfx {
using namespace js_detail;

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
#elif defined(__linux__)
    // Linux dialogs and WebViews use the owning SDL window.
    return sdlWindow;
#else
    return nullptr;
#endif
}
} // namespace

void JsContext::Impl::registerInvalidationBinding()
{
    auto& ctx = *jsContext;

    // Window invalidation (on-demand rendering)
    registerFunc(ctx, "_invalidate", [this](jsengine::Context& c, jsengine::Value, std::span<const jsengine::Value>) {
        if (window) {
            window->invalidate();
        }
        return c.undefined();
    });
}

void JsContext::Impl::registerWindowBindings()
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

// Helper to clean up all callbacks for a window
void JsContext::Impl::cleanupWindowCallbacks(uint32_t id) {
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

void JsContext::Impl::registerMultiWindowBindings()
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
        return c.number(static_cast<int32_t>(context->windowCount()));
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

// Helper to create a new PopupMenu JS object with private data
jsengine::Value JsContext::Impl::createPopupMenuObject(jsengine::Context& c, dialogs::PopupMenu* menu) {
    auto obj = c.newInstance(popupMenuClass);
    obj.setPrivateData(menu);
    return obj;
}

void JsContext::Impl::registerPopupMenuBindings()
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

#ifdef MGFX_HAS_WEBVIEW
void JsContext::Impl::registerWebViewBindings()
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

        // Windows completes initialization asynchronously.
        void* nativeHandle = getNativeWindowHandle(win->sdlWindow());
        if (!nativeHandle || !wv->open(nativeHandle, 0, 0,
                                      static_cast<float>(win->width()),
                                      static_cast<float>(win->height()),
                                      win->displayScale())) {
            return c.boolean(false);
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
#endif

const char js_detail::invalidationScript[] = R"JS(// Window invalidation - mark window as needing redraw
// Call this when state changes that should trigger a repaint
function invalidate() {
    _invalidate();
}

)JS";

const char js_detail::windowScript[] = R"JS(// Window object for controlling window properties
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

)JS";

const char js_detail::menuScript[] = R"JS(// MenuItemFlags enum (matches C++ MenuItemFlags)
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

)JS";

const char js_detail::windowsScript[] = R"JS(// Multi-window support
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

)JS";

Window* JsContext::window() const
{
    return impl_->window;
}

Context* JsContext::context() const
{
    return impl_->context;
}

} // namespace mgfx

#endif // MGFX_HAS_JS
