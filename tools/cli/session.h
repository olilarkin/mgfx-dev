#pragma once
#include "raster.h"
#include "typescript.h"
#include "diagnostics.h"
#include "example_app.h"
#include "widget_input.h"
#include <mgfx/mgfx_js.h>
#include <SDL3/SDL_keycode.h>
#include <include/core/SkBitmap.h>
#include <include/core/SkCanvas.h>

#include <charconv>
#include <cmath>
#include <limits>
#include <iostream>
#include <span>
#include <fstream>
#include <sstream>
#include <vector>

namespace mgfx_cli {
struct Input {
    int frame = 0;
    mgfx::Event event{};
};

inline bool readEvent(std::istringstream& line, Input& input) {
    using Type = mgfx::Event::Type;
    auto& e = input.event;
    std::string type;
    if (!(line >> input.frame >> type)) return false;

    auto point = [&](float& x, float& y) {
        return (line >> x >> y) && std::isfinite(x) && std::isfinite(y);
    };
    if (type == "mousemove") {
        e.motion = {};
        e.type = Type::MouseMotion;
        return point(e.motion.x, e.motion.y);
    }
    if (type == "mousedown" || type == "mouseup") {
        e.button = {};
        e.type = type == "mousedown" ? Type::MouseButtonDown : Type::MouseButtonUp;
        int button;
        if (!point(e.button.x, e.button.y) || !(line >> button) || button < 0 || button > 2)
            return false;
        e.button.down = type == "mousedown";
        e.button.button = static_cast<uint8_t>(button + 1); // DOM to SDL
        return true;
    }
    if (type == "wheel") {
        e.wheel = {};
        e.type = Type::MouseWheel;
        return point(e.wheel.mouseX, e.wheel.mouseY) && point(e.wheel.x, e.wheel.y);
    }
    if (type == "keydown" || type == "keyup") {
        e.key = {};
        e.type = type == "keydown" ? Type::KeyDown : Type::KeyUp;
        e.key.down = type == "keydown";
        std::string key;
        if (!(line >> key)) return false;
        if (key == "ArrowLeft") e.key.keycode = SDLK_LEFT;
        else if (key == "ArrowRight") e.key.keycode = SDLK_RIGHT;
        else if (key == "ArrowUp") e.key.keycode = SDLK_UP;
        else if (key == "ArrowDown") e.key.keycode = SDLK_DOWN;
        else if (key == "Space") e.key.keycode = SDLK_SPACE;
        else if (key == "Enter") e.key.keycode = SDLK_RETURN;
        else if (key == "Escape") e.key.keycode = SDLK_ESCAPE;
        else if (key == "Tab") e.key.keycode = SDLK_TAB;
        else if (key == "Backspace") e.key.keycode = SDLK_BACKSPACE;
        else if (key.size() == 1 && key[0] >= '!' && key[0] <= '~') e.key.keycode = key[0];
        else return false;
        return true;
    }
    return false;
}

constexpr auto rasterGlobals = R"JS(
{
    delete navigator.gpu;
    Object.defineProperty(window, 'devicePixelRatio', {value: 1});
    canvas.getContext = type => type === '2d' ? ctx : null;
    const surface = document.querySelector('canvas');
    surface.width = canvas.width;
    surface.height = canvas.height;
    surface.getContext = canvas.getContext;
    globalThis.performance = {now: () => _performance_now(), timeOrigin: Date.now()};
}
)JS";

// Opt in for render jobs. Ordinary "run --backend raster" retains its
// ambient random stream and wall clock. Date arguments still parse normally.
constexpr auto deterministicGlobals = R"JS(
    const now = () => Math.floor(_performance_now());
    const NativeDate = Date;
    NativeDate.now = now;
    globalThis.Date = new Proxy(NativeDate, {
        apply() { return new NativeDate(now()).toString(); },
        construct(target, args, ctor) {
            return Reflect.construct(target, args.length ? args : [now()], ctor);
        }
    });
    performance.timeOrigin = 0;
    // Mulberry32 uses 32-bit integer operations on every engine.
    Math.random = () => {
        let n = state = (state + 0x6d2b79f5) | 0;
        n = Math.imul(n ^ (n >>> 15), n | 1);
        n ^= n + Math.imul(n ^ (n >>> 7), n | 61);
        return ((n ^ (n >>> 14)) >>> 0) / 4294967296;
    };
}
)JS";

class Session {
public:
    bool load(const std::filesystem::path& script, const RenderOptions& options) {
        if (!bitmap.tryAllocN32Pixels(options.width, options.height)) {
            report("render", "Failed to allocate raster canvas");
            return false;
        }
        bitmap.eraseColor(SK_ColorTRANSPARENT);
        surface = std::make_unique<SkCanvas>(bitmap);
        canvas = std::make_unique<mgfx::Canvas2D>(surface.get());
        const auto path = std::filesystem::absolute(script);
        resources = std::make_unique<mgfx::ResourceManager>(path.parent_path().string());
        widgets.root()->setBounds({0, 0, static_cast<float>(options.width), static_cast<float>(options.height)});
        js.setErrorCallback([this, entry = script.string()](const std::string& message, const std::string& stack) {
            failed = true;
            scriptError(message, stack, entry, frame);
        });
        js.setBasePath(path.parent_path());
        js.setResourceManager(resources.get());
        js.setCurrentCanvas(canvas.get());
        js.setVirtualTime(0);
        mgfx::registerWidgetBindings(js, widgets);
        if (!js.executeScript(rasterGlobals)) return false;
        if (options.seed && !js.executeScript("{ let state = " + std::to_string(*options.seed) + ";" +
                                               deterministicGlobals)) return false;
        return options.preset.prepare(js) && loadSketch(js, path) && options.preset.check(js) && !failed;
    }

    bool step(double time, std::span<const Input> inputs) {
        ++frame;
        js.setVirtualTime(time);
        for (const auto& input : inputs) {
            widgetInput.dispatch(&widgets, input.event);
            js.dispatchEvent(input.event);
            if (failed) return false;
        }
        js.processTimers();
        if (failed) return false;
        js.processAnimationFrame(time);
        if (failed) return false;
        // Keep the sketch's clip and transform off the UI.
        SkCanvas ui(bitmap);
        mgfx::Canvas2D overlay(&ui);
        widgets.drawAll(overlay);
        js.setOverlayCanvas(&overlay);
        js.callOverlayRender();
        js.setOverlayCanvas(nullptr);
        return !failed;
    }

    SkBitmap bitmap;
    int frame = 0;
    bool failed = false;
    std::unique_ptr<SkCanvas> surface;
    std::unique_ptr<mgfx::Canvas2D> canvas;
    std::unique_ptr<mgfx::ResourceManager> resources;
    mgfx::WidgetContext widgets{nullptr};
    js_canvas::WidgetInput widgetInput;
    mgfx::JsContext js{nullptr};
};

} // namespace mgfx_cli
